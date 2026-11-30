/* Compile the uploaded NV2A instruction stream into a native vertex shader.
 * Instructions remain simultaneous: both units read before either writes.
 * Constants are supplied separately so animated matrices do not recompile. */
typedef struct {
    uint32_t words[NV2A_VSH_SLOTS][4],count;
    uint32_t inputs[16],input_count,stride;
    ID3D11VertexShader *shader;
    ID3D11InputLayout *layout;
} HwVertexProgram;
static HwVertexProgram vertex_programs[64];
static unsigned nvertex_programs;
static ID3D11Buffer *raw_vb,*raw_ib;
static float batch_vertex_constants[192][4];
static HwVertexProgram *batch_vertex_program;
static uint32_t raw_index_count;
static uint32_t raw_vertex_cursor,raw_index_cursor,raw_vertex_offset,raw_index_offset;
static unsigned vf(const uint32_t *w,int d,int b,int n) {return (w[d]>>b)&((1u<<n)-1);}
static void vsource(char *dst,const uint32_t *w,int which)
{
    unsigned neg,swz,mux,r;char base[96];const char *xyzw="xyzw";
    if(which==0){neg=vf(w,1,8,1);swz=vf(w,1,0,8);mux=vf(w,2,26,2);r=vf(w,2,28,4);}
    else if(which==1){neg=vf(w,2,25,1);swz=vf(w,2,17,8);mux=vf(w,2,11,2);r=vf(w,2,13,4);}
    else{neg=vf(w,2,10,1);swz=vf(w,2,2,8);mux=vf(w,3,28,2);r=(vf(w,2,0,2)<<2)|vf(w,3,30,2);}
    if(mux==1)snprintf(base,sizeof base,"r%u",r<=12?r:0);
    else if(mux==2)snprintf(base,sizeof base,"iv.a%u",vf(w,1,9,4));
    else if(vf(w,3,1,1))snprintf(base,sizeof base,"vc[safe_constant(a0+%u)]",vf(w,1,13,8));
    else snprintf(base,sizeof base,"vc[%u]",vf(w,1,13,8)<192?vf(w,1,13,8):0);
    snprintf(dst,160,"%s%s.%c%c%c%c",neg?"-":"",base,xyzw[(swz>>6)&3],xyzw[(swz>>4)&3],xyzw[(swz>>2)&3],xyzw[swz&3]);
}
static void vwrite(char *dst,int *used,const char *reg,unsigned mask,const char *src)
{
    const char *xyzw="xyzw";unsigned k;
    for(k=0;k<4;k++)if(mask&(8>>k))*used+=sprintf(dst+*used,"%s.%c=%s.%c;\n",reg,xyzw[k],src,xyzw[k]);
}
static HwVertexProgram *vertex_program(const uint32_t (*words)[4],unsigned count)
{
    unsigned p,s,k;char *source,*body;int used=0;ID3DBlob *code=NULL,*errors=NULL;HRESULT hr;
    D3D11_INPUT_ELEMENT_DESC elements[16];HwVertexProgram *entry;
    for(p=0;p<nvertex_programs;p++)if(vertex_programs[p].count==count && !memcmp(words,vertex_programs[p].words,count*16))return vertex_programs[p].shader?&vertex_programs[p]:NULL;
    if(nvertex_programs==64 || !count)return NULL;
    entry=&vertex_programs[nvertex_programs++];entry->count=count;memcpy(entry->words,words,count*16);
    body=calloc(1,128*1024);if(!body)return NULL;
    used+=sprintf(body+used,"int safe_constant(int i){return i>=0&&i<192?i:0;} struct RAWIN{");
    for(k=0;k<16;k++)used+=sprintf(body+used,"float4 a%u:ATTR%u;",k,k);
    used+=sprintf(body+used,"}; OUT VP(RAWIN iv){int a0=0;");
    for(k=0;k<13;k++)used+=sprintf(body+used,"precise float4 r%u=0;",k);
    for(k=1;k<13;k++)used+=sprintf(body+used,"precise float4 o%u=float4(0,0,0,%u);",k,(k==3||k==4||k>=9)?1:0);
    used+=sprintf(body+used,"precise float4 A,B,C,M,J;");
    for(s=0;s<count;s++) {
        const uint32_t *w=words[s];unsigned mac=vf(w,1,21,4),ilu=vf(w,1,25,3),td=vf(w,3,20,4),om=vf(w,3,12,4),oa=vf(w,3,3,8);
        char a[160],b[160],c[160],reg[16];vsource(a,w,0);vsource(b,w,1);vsource(c,w,2);
        used+=sprintf(body+used,"A=%s;B=%s;C=%s;M=%s;J=%s;",a,b,c,mac?"A":"0",ilu?"C":"0");
        switch(mac) {
        case 0:case 1:break;
        case 2:used+=sprintf(body+used,"M=A*B;");break;
        case 3:used+=sprintf(body+used,"M=A+C;");break;
        case 4:used+=sprintf(body+used,"M=A*B+C;");break;
        case 5:used+=sprintf(body+used,"M=(A.x*B.x+A.y*B.y+A.z*B.z).xxxx;");break;
        case 6:used+=sprintf(body+used,"M=(A.x*B.x+A.y*B.y+A.z*B.z+B.w).xxxx;");break;
        case 7:used+=sprintf(body+used,"M=(A.x*B.x+A.y*B.y+A.z*B.z+A.w*B.w).xxxx;");break;
        case 8:used+=sprintf(body+used,"M=float4(1,A.y*B.y,A.z,B.w);");break;
        case 9:used+=sprintf(body+used,"M=min(A,B);");break;
        case 10:used+=sprintf(body+used,"M=max(A,B);");break;
        case 11:used+=sprintf(body+used,"M=float4(A<B);");break;
        case 12:used+=sprintf(body+used,"M=float4(A>=B);");break;
        case 13:used+=sprintf(body+used,"a0=(int)floor(A.x+.001);");break;
        default:free(body);return NULL;
        }
        switch(ilu) {
        case 0:case 1:break;
        case 2:used+=sprintf(body+used,"J=(1/C.x).xxxx;");break;
        case 3:used+=sprintf(body+used,"{float f=1/C.x;J=((f<0?-1:1)*clamp(abs(f),5.42101e-20,1.884467e19)).xxxx;}");break;
        case 4:used+=sprintf(body+used,"J=(1/sqrt(abs(C.x))).xxxx;");break;
        case 5:used+=sprintf(body+used,"J=float4(exp2(floor(C.x)),C.x-floor(C.x),exp2(C.x),1);");break;
        case 6:used+=sprintf(body+used,"{float x=abs(C.x),e=floor(log2(x));J=x==0?float4(asfloat(0xff800000),1,asfloat(0xff800000),1):float4(e,x/exp2(e),log2(x),1);}");break;
        case 7:used+=sprintf(body+used,"J=float4(1,max(C.x,0),C.x>0?pow(max(C.y,0),clamp(C.w,-127.9961,127.9961)):0,1);");break;
        }
        if(mac && mac!=13 && td<=12){sprintf(reg,"r%u",td);vwrite(body,&used,reg,vf(w,3,24,4),"M");}
        if(ilu){unsigned it=mac?1:td;if(it<=12){sprintf(reg,"r%u",it);vwrite(body,&used,reg,vf(w,3,16,4),"J");}}
        if(om && vf(w,3,11,1) && oa<13){sprintf(reg,oa?"o%u":"r12",oa);vwrite(body,&used,reg,om,vf(w,3,2,1)?"J":"M");}
    }
    used+=sprintf(body+used,"IN result;result.p=r12;result.c=o3;result.d=o4;result.t=o9;result.t1=o10;result.t2=o11;result.t3=o12;result.fog=o5.x;return V(result);}");
    source=malloc(sizeof shader_source+used);if(!source){free(body);return NULL;}
    memcpy(source,shader_source,sizeof shader_source-1);memcpy(source+sizeof shader_source-1,body,used+1);free(body);
    if(getenv("RECOMP_HW_VERTEX_DUMP")){char name[64];FILE *file;sprintf(name,"vertex-program-%u.hlsl",nvertex_programs-1);file=fopen(name,"wb");if(file){fwrite(source,1,sizeof shader_source-1+used,file);fclose(file);}}
    hr=cached_compile(source,sizeof shader_source-1+used,interpreter_macros,"VP","vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_IEEE_STRICTNESS,&code,&errors);free(source);
    if(SUCCEEDED(hr))hr=ID3D11Device_CreateVertexShader(device,ID3D10Blob_GetBufferPointer(code),ID3D10Blob_GetBufferSize(code),NULL,&entry->shader);
    uint32_t input_mask=0;
    for(k=0;k<count;k++)if(((words[k][2]>>26)&3)==2 || ((words[k][2]>>11)&3)==2 || ((words[k][3]>>28)&3)==2)
        input_mask|=1u<<((words[k][1]>>9)&15);
    memset(elements,0,sizeof elements);
    for(k=0;k<16;k++){
        elements[k].SemanticName="ATTR";elements[k].SemanticIndex=k;elements[k].Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
        if(input_mask&(1u<<k)){elements[k].AlignedByteOffset=entry->input_count*16;entry->inputs[entry->input_count++]=k;}
    }
    entry->stride=entry->input_count?entry->input_count*16:16;
    if(SUCCEEDED(hr))hr=ID3D11Device_CreateInputLayout(device,elements,16,ID3D10Blob_GetBufferPointer(code),ID3D10Blob_GetBufferSize(code),&entry->layout);
    if(FAILED(hr)){fprintf(stderr,"[HWGPU] vertex compilation failed %08lX: %s\n",hr,errors?(char *)ID3D10Blob_GetBufferPointer(errors):"");RELEASE(entry->shader);RELEASE(entry->layout);}
    else fprintf(stderr,"[HWGPU] compiled vertex program %u (%u instructions)\n",nvertex_programs-1,count);
    RELEASE(code);RELEASE(errors);return entry->shader?entry:NULL;
}
