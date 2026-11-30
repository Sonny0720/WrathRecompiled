/* Stringize HLSL at compile time; no shader files are required at launch. */
#define NV_HW_HLSL(...) #__VA_ARGS__
static const char shader_source[]=NV_HW_HLSL(
cbuffer C:register(b0) {
    float4 size;uint4 shader;float4 texsize;float4 constant0,constant1;
    float4 factors0[8],factors1[8];uint4 raw_words[8];uint4 raw_rc;
    float4 final0,final1,fogcolor,fogparams;uint4 fogflags;
    float4 vc[192];
    float4 stage_size[4];uint4 stage_flags[4];uint4 texture_control;
}
Texture2DArray tex:register(t0);SamplerState smp:register(s0);
Texture2DArray tex1:register(t1),tex2:register(t2),tex3:register(t3);
SamplerState smp1:register(s1),smp2:register(s2),smp3:register(s3);
struct IN {float4 p:POSITION;float4 c:COLOR0;float4 d:COLOR1;float4 t:TEXCOORD0;float4 t1:TEXCOORD1;float4 t2:TEXCOORD2;float4 t3:TEXCOORD3;float fog:FOG;};
struct OUT {float4 p:SV_POSITION;noperspective float4 c:COLOR0;noperspective float4 d:COLOR1;float4 t:TEXCOORD0;float4 t1:TEXCOORD1;float4 t2:TEXCOORD2;float4 t3:TEXCOORD3;noperspective float fog:FOG;};
float fogfactor(float d) {
    if(!fogflags.x)return 1;
    float f;uint m=fogflags.y;
    if(m==0x800 || m==0x802)f=fogparams.x+exp2(d*fogparams.y*16)-1.5;
    else if(m==0x801 || m==0x803)f=fogparams.x+exp2(-d*d*fogparams.y*fogparams.y*32)-1.5;
    else f=fogparams.x+d*fogparams.y-1;
    if(m==0x802 || m==0x803 || m==0x804)f=abs(f);
    return f==f?saturate(f):1;
}
OUT V(IN i) {
    OUT o;o.p=float4(i.p.x/size.x*2-1,1-i.p.y/size.y*2,i.p.z/size.z,1)*i.p.w;
    /* NV2A color outputs clamp before interpolation, not after texturing.
     * Excess lighting must not multiply an otherwise dark texture to white. */
    o.c=saturate(float4(i.c.x==i.c.x?i.c.x:1,i.c.y==i.c.y?i.c.y:1,i.c.z==i.c.z?i.c.z:1,i.c.w==i.c.w?i.c.w:1));
    o.d=saturate(float4(i.d.x==i.d.x?i.d.x:1,i.d.y==i.d.y?i.d.y:1,i.d.z==i.d.z?i.d.z:1,i.d.w==i.d.w?i.d.w:1));
    o.t=i.t;o.t1=i.t1;o.t2=i.t2;o.t3=i.t3;o.fog=fogfactor(i.fog);return o;
}
float3 mapping(float3 x,uint b) {
    uint m=(b>>5)&7;float3 p=max(x,0);
    if(m==0)return p;if(m==1)return 1-saturate(x);if(m==2)return 2*p-1;
    if(m==3)return 1-2*p;if(m==4)return p-.5;if(m==5)return .5-p;
    return m==6?x:-x;
}
float3 readrgb(float4 r[16],uint b) {
    float4 v=r[b&15];return mapping((b&16)?v.aaa:v.rgb,b);
}
float reada(float4 r[16],uint b) {
    float4 v=r[b&15];float x=(b&16)?v.a:v.b;return mapping(x.xxx,b).x;
}
float3 outputmap(float3 x,uint m) {
    if(m==8)return x-.5;if(m==16)return 2*x;if(m==24)return (x-.5)*2;
    if(m==32)return x*4;if(m==48)return x*.5;return x;
}
float4 combiners(OUT input,float4 t0,float4 t1,float4 t2,float4 t3) {
    uint4 rc=HW_RC;
    float4 r[16];[unroll]for(uint k=0;k<16;k++)r[k]=0;
    r[3]=float4(fogcolor.rgb,input.fog);r[4]=input.c;r[5]=input.d;
    r[8]=t0;r[9]=t1;r[10]=t2;r[11]=t3;r[12].a=(rc.y&31)?t0.a:1;
    uint flags=rc.x>>8;
    [unroll(8)]for(uint s=0;s<min(rc.x&255,8);s++) {
        uint4 word=HW_WORDS[s];
        uint icw=word.x,aicw=word.y,ocw=word.z,aocw=word.w;
        uint fl=ocw>>12,afl=aocw>>12;
        r[1]=factors0[(flags&16)?s:0];r[2]=factors1[(flags&256)?s:0];
        bool mux=(flags&1)?r[12].a>=.5:(((int)(r[12].a*255)&1)!=0);
        float3 A=readrgb(r,icw>>24),B=readrgb(r,icw>>16),C0=readrgb(r,icw>>8),D=readrgb(r,icw);
        float aA=reada(r,aicw>>24),aB=reada(r,aicw>>16),aC=reada(r,aicw>>8),aD=reada(r,aicw);
        float3 pab=(fl&2)?dot(A,B).xxx:A*B,pcd=(fl&1)?dot(C0,D).xxx:C0*D;
        float3 sum=(fl&4)?(mux?pcd:pab):pab+pcd;
        float3 ab=clamp(outputmap(pab,fl&56),-1,1),cd=clamp(outputmap(pcd,fl&56),-1,1),ms=clamp(outputmap(sum,fl&56),-1,1);
        float apab=aA*aB,apcd=aC*aD,asum=(afl&4)?(mux?apcd:apab):apab+apcd;
        float aab=clamp(outputmap(apab.xxx,afl&56).x,-1,1),acd=clamp(outputmap(apcd.xxx,afl&56).x,-1,1),ams=clamp(outputmap(asum.xxx,afl&56).x,-1,1);
        uint dst=(ocw>>4)&15;if(dst){r[dst].rgb=ab;if(fl&128)r[dst].a=ab.b;}
        dst=ocw&15;if(dst){r[dst].rgb=cd;if(fl&64)r[dst].a=cd.b;}
        dst=(ocw>>8)&15;if(dst)r[dst].rgb=ms;
        dst=(aocw>>4)&15;if(dst)r[dst].a=aab;
        dst=aocw&15;if(dst)r[dst].a=acd;
        dst=(aocw>>8)&15;if(dst)r[dst].a=ams;
        r[0]=0;
    }
    float4 result=r[12];
    if(rc.z || rc.w) {
        uint f=rc.w&255;r[1]=final0;r[2]=final1;
        float3 a=(f&64)?1-r[5].rgb:r[5].rgb,b=(f&32)?1-r[12].rgb:r[12].rgb;
        r[14]=float4((f&128)?saturate(a+b):a+b,0);
        r[15]=float4(readrgb(r,rc.w>>24)*readrgb(r,rc.w>>16),0);
        float3 A=readrgb(r,rc.z>>24),B=readrgb(r,rc.z>>16),C0=readrgb(r,rc.z>>8),D=readrgb(r,rc.z);
        result=float4(D+C0*(1-A)+B*A,reada(r,rc.w>>8));
    }
    return saturate(result);
}
float4 inputval(uint r,float4 diffuse,float4 t) {
    return max(r==1?constant0:r==2?constant1:r==4?diffuse:r==8?t:float4(1,1,1,1),0);
}
float4 stage_raw_sample(uint st,float3 uv) {
    if(st==0)return tex.SampleLevel(smp,uv,0);
    if(st==1)return tex1.SampleLevel(smp1,uv,0);
    if(st==2)return tex2.SampleLevel(smp2,uv,0);
    return tex3.SampleLevel(smp3,uv,0);
}
float4 stage_sample(uint st,float3 uv) {
    if(!stage_flags[st].x)return 1;
    float4 result;
    if(stage_flags[st].w) {
        /* Cubic B-spline reconstruction, factored into four linear samples. */
        float2 step=stage_size[st].zw,p=uv.xy/step-.5,f=frac(p),base=floor(p);
        float2 w0=(1-f)*(1-f)*(1-f)/6;
        float2 w1=(3*f*f*f-6*f*f+4)/6;
        float2 w2=(-3*f*f*f+3*f*f+3*f+1)/6;
        float2 w3=f*f*f/6,g0=w0+w1,g1=w2+w3;
        float2 lo=(base-1+w1/g0+.5)*step,hi=(base+1+w3/g1+.5)*step;
        result=stage_raw_sample(st,float3(lo,uv.z))*(g0.x*g0.y)
              +stage_raw_sample(st,float3(hi.x,lo.y,uv.z))*(g1.x*g0.y)
              +stage_raw_sample(st,float3(lo.x,hi.y,uv.z))*(g0.x*g1.y)
              +stage_raw_sample(st,float3(hi,uv.z))*(g1.x*g1.y);
    } else result=stage_raw_sample(st,uv);
    if(stage_flags[st].z)result.a=1;
    return result;
}
float4 stage_fetch(uint st,float4 coord,uint mode) {
    float3 uv=float3(coord.xy*stage_size[st].xy,0);
    if(mode==0)return float4(0,0,0,1);
    if(mode==4)return saturate(coord);
    if(mode==5) {
        [unroll]for(uint j=0;j<4;j++) {
            bool ge=((fogflags.z>>(st*4+j))&1)!=0;
            if(ge?coord[j]>=0:coord[j]<0)discard;
        }
        return 0;
    }
    if(mode==1 || mode==2)uv.xy/=coord.w==0?1:coord.w;
    if(mode==3 && stage_flags[st].y) {
        float3 a=abs(coord.xyz);float major;float2 faceuv;uint face;
        if(a.x>=a.y && a.x>=a.z){major=a.x;face=coord.x>0?0:1;faceuv=float2(coord.x>0?-coord.z:coord.z,-coord.y);}
        else if(a.y>=a.z){major=a.y;face=coord.y>0?2:3;faceuv=float2(coord.x,coord.y>0?coord.z:-coord.z);}
        else{major=a.z;face=coord.z>0?4:5;faceuv=float2(coord.z>0?coord.x:-coord.x,-coord.y);}
        uv=float3((faceuv/(major==0?1:major)+1)*.5,face);
    }
    return stage_sample(st,uv);
}
float4 P(OUT i):SV_TARGET {
    uint4 rc=HW_RC;
    uint aReg=(shader.x>>4)&15,bReg=shader.x&15;
    float4 coords[4]={i.t,i.t1,i.t2,i.t3};float4 ts[4]={float4(0,0,0,1),float4(0,0,0,1),float4(0,0,0,1),float4(0,0,0,1)};float dots[4]={0,0,0,0};
    [unroll]for(uint st=0;st<4;st++) {
        uint mode=shader.x==0x20000?((rc.y>>(st*5))&31):(st==0?1:0);
        float4 coord=coords[st];
        if(mode==9 || mode==17) {
            uint src=st<2?0:((texture_control.y>>(st==2?16:20))&3);
            float3 v=ts[min(src,st?st-1:0)].rgb;uint mapping=(texture_control.x>>((st-1)*4))&15;
            if(mapping==1)v=(v*255-128)/127;
            else if(mapping==2)v=float3(v.x>=128.0/255?(v.x*255-255.5)/127.5:(v.x*255+.5)/127.5,v.y>=128.0/255?(v.y*255-255.5)/127.5:(v.y*255+.5)/127.5,v.z>=128.0/255?(v.z*255-255.5)/127.5:(v.z*255+.5)/127.5);
            else if(mapping==3)v=float3(v.x>=128.0/255?(v.x*255-256)/127:v.x*255/127,v.y>=128.0/255?(v.y*255-256)/127:v.y*255/127,v.z>=128.0/255?(v.z*255-256)/127:v.z*255/127);
            dots[st]=dot(coord.xyz,v);
            ts[st]=mode==17?float4(0,0,0,0):stage_sample(st,float3(float2(dots[st?st-1:0],dots[st])*stage_size[st].xy,0));
        } else ts[st]=stage_fetch(st,coord,mode);
    }
    float4 t=ts[0],t1=ts[1],t2=ts[2],t3=ts[3];
    float4 c=shader.x==0x20000?combiners(i,t,t1,t2,t3):saturate(inputval(aReg,i.c,t)*inputval(bReg,i.c,t));
    if(shader.y) {
        uint a=(uint)(c.a*255+.5),r=shader.w,f=shader.z;
        bool keep=f==0x201?a<r:f==0x202?a==r:f==0x203?a<=r:f==0x204?a>r:f==0x205?a!=r:f==0x206?a>=r:f==0x200?false:true;
        if(!keep)discard;
    }
    return c;
}
float4 P_simple(OUT i):SV_TARGET {
    uint aReg=(shader.x>>4)&15,bReg=shader.x&15;
    float4 t=1;
    if(aReg==8 || bReg==8) {
        float q=i.t.w==0?1:i.t.w;
        t=stage_flags[0].w?stage_sample(0,float3(i.t.xy/q*texsize.xy,0)):tex.SampleLevel(smp,float3(i.t.xy/q*texsize.xy,0),0);
        if(stage_flags[0].z)t.a=1;
    }
    float4 c=saturate(inputval(aReg,i.c,t)*inputval(bReg,i.c,t));
    if(shader.y) {
        uint a=(uint)(c.a*255+.5),r=shader.w,f=shader.z;
        bool keep=f==0x201?a<r:f==0x202?a==r:f==0x203?a<=r:f==0x204?a>r:f==0x205?a!=r:f==0x206?a>=r:f==0x200?false:true;
        if(!keep)discard;
    }
    return c;
}
);
#undef NV_HW_HLSL
