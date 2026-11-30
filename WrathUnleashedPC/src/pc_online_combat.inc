/* Combat physics exposes a 64-byte matrix for every articulated body at
 * physics+0x138. Synchronizing only element zero leaves the rest of a creature
 * (and the model's current/previous pose) free to diverge on each client. */
#define COMBAT_POSE_CAPACITY 65536u
/* 0..28: health/motion/model; 29..36: freeze/control clocks and fade;
 * 37..50: the separate ice-shell renderer's matrix and opacity. No handles. */
#define COMBAT_POSE_HEADER 51u
static const unsigned combat_matrix_offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};
static const unsigned combat_motion_offsets[]={0x200,0x204,0x208,0x20C,0x230,0x234,0x238,0x2C0,0x2C4,0x2C8};
static int combat_span(uint32_t p,unsigned bytes){return guest_object(p)&&(uint64_t)p+bytes<=0x4000000u;}
static void combat_pose_error(const char *why){fprintf(stderr,"[COMBAT POSE] %s\n",why);ExitProcess(81);}
static int combat_freeze_capable(uint32_t actor){
    uint32_t table=MEM32(actor);return combat_span(actor,0x15B0)&&combat_span(table,0x838)&&MEM32(table+0x834)==0x00231190;
}
static uint32_t combat_freeze_shell(uint32_t actor){
    uint32_t shell=MEM32(actor+0x159C);
    return combat_span(shell,0x124)&&MEM32(shell)==0x54C778&&guest_object(MEM32(shell+4))&&combat_span(MEM32(shell+0x20),64)?shell:0;
}
static unsigned combat_pose_record(uint32_t actor,uint32_t *out,unsigned capacity){
    uint32_t physics=MEM32(actor+0x3C0),palette=guest_object(physics)?MEM32(physics+0x138):0;
    unsigned bones=guest_object(physics)?MEM32(physics+0x134):0;
    if(bones>256||!combat_span(palette,bones*64))bones=0;
    uint32_t model=MEM32(actor+0x57C),nodes=0,poses[2]={0};unsigned parts=0,model_present=0;
    if(guest_object(model)&&MEM32(model)==0x4F0130){
        model_present=1;parts=MEM32(model+0x1C8);nodes=MEM32(model+0x1CC);poses[0]=MEM32(model+0x1E8);poses[1]=MEM32(model+0x1F4);
        if(parts>256||MEM32(model+0x1E4)<parts||MEM32(model+0x1F0)<parts||!combat_span(nodes,parts*64)||!combat_span(poses[0],parts*48)||!combat_span(poses[1],parts*48))parts=0;
    }
    unsigned words=COMBAT_POSE_HEADER+bones*12+parts*24;if(words>capacity)combat_pose_error("snapshot exceeds bounded storage");
    out[0]=MEM32(actor);out[1]=wrath_online_fighter_identity(actor);out[2]=bones;out[3]=parts;out[4]=model_present;out[5]=words;out[6]=MEM32(actor+0x144);
    for(unsigned j=0;j<10;j++)out[7+j]=MEM32(actor+combat_motion_offsets[j]);
    for(unsigned j=0;j<12;j++)out[17+j]=model_present?MEM32(model+0x160+combat_matrix_offsets[j]):0;
    memset(out+29,0,(COMBAT_POSE_HEADER-29)*4);
    if((out[29]=combat_freeze_capable(actor))){
        out[30]=MEM32(actor+0x1534);out[31]=MEM32(actor+0x1538);out[32]=MEM32(actor+0x153C);out[33]=MEM32(actor+0x1540);
        out[34]=MEM8(actor+0x15A0);out[35]=MEM32(actor+0x15A4);
        int visible=out[34]||MEMF(actor+0x15A4)>=0;
        out[36]=visible?MEM32(actor+0x15A8):0; /* Inactive duration is native uninitialized padding. */
        uint32_t shell=visible?combat_freeze_shell(actor):0;out[37]=shell!=0;
        if(shell){uint32_t matrix=MEM32(shell+0x20);for(unsigned j=0;j<12;j++)out[38+j]=MEM32(matrix+combat_matrix_offsets[j]);out[50]=MEM32(shell+0x1C);}
    }
    unsigned at=COMBAT_POSE_HEADER;
    for(unsigned bone=0;bone<bones;bone++)for(unsigned j=0;j<12;j++)out[at++]=MEM32(palette+bone*64+combat_matrix_offsets[j]);
    for(unsigned part=0;part<parts;part++){
        uint32_t node=nodes+part*64;out[at++]=MEM32(node);out[at++]=MEM16(node+0xC);
        for(unsigned side=0;side<2;side++){
            uint32_t pose=poses[side]+part*48;
            /* +1C is the unused fourth lane of the native translation
             * vector, not an animation channel. It can contain allocator data
             * on untouched bones (notably Genie). Never send that padding. */
            for(unsigned j=0;j<9;j++)out[at++]=j==7?0:MEM32(pose+j*4);
            out[at++]=MEM8(pose+0x24)|((unsigned)MEM8(pose+0x25)<<8);out[at++]=MEM32(pose+0x28);
        }
    }
    return words;
}
static void combat_pose_float(uint32_t bits,uint32_t actor,unsigned word){float value;memcpy(&value,&bits,4);if(!isfinite(value)||fabsf(value)>1000000){
    fprintf(stderr,"[COMBAT POSE] actor=%08X type=%08X stream=%d word=%u bits=%08X value=%.9g\n",actor,MEM32(actor),(int)MEM32(actor+0x498),word,bits,(double)value);
    combat_pose_error("invalid pose component");
}}
static void combat_pose_adopt(uint32_t actor,const uint32_t *in,unsigned words){
    unsigned bones=in[2],parts=in[3],at=COMBAT_POSE_HEADER;
    if(words<COMBAT_POSE_HEADER||bones>256||parts>256||in[4]>1||in[5]!=words||words!=COMBAT_POSE_HEADER+bones*12+parts*24)combat_pose_error("invalid pose record size");
    if(MEM32(actor)!=in[0]||wrath_online_fighter_identity(actor)!=in[1])combat_pose_error("actor identity mismatch");
    combat_pose_float(in[6],actor,6);
    if(!(in[6]&0x80000000u))MEM32(actor+0x144)=in[6];
    else combat_pose_error("invalid maximum health");
    for(unsigned j=7;j<29;j++)combat_pose_float(in[j],actor,j);
    uint32_t physics=MEM32(actor+0x3C0),palette=guest_object(physics)?MEM32(physics+0x138):0;
    int physics_ready=guest_object(physics)&&MEM32(physics+0x134)==bones&&combat_span(palette,bones*64);
    for(unsigned bone=0;bone<bones;bone++)for(unsigned j=0;j<12;j++){combat_pose_float(in[at],actor,at);if(physics_ready)MEM32(palette+bone*64+combat_matrix_offsets[j])=in[at];at++;}
    uint32_t model=MEM32(actor+0x57C),nodes=0,poses[2]={0};int ready=0,changed=0;
    if(in[4]&&guest_object(model)&&MEM32(model)==0x4F0130){
        nodes=MEM32(model+0x1CC);poses[0]=MEM32(model+0x1E8);poses[1]=MEM32(model+0x1F4);
        ready=MEM32(model+0x1C8)==parts&&MEM32(model+0x1E4)>=parts&&MEM32(model+0x1F0)>=parts&&combat_span(nodes,parts*64)&&combat_span(poses[0],parts*48)&&combat_span(poses[1],parts*48);
    }
    for(unsigned part=0;part<parts;part++){
        unsigned index=in[at++],bone=in[at++];uint32_t node=nodes+part*64;
        if(ready&&(MEM32(node)!=index||MEM16(node+0xC)!=bone))combat_pose_error("skeleton topology mismatch");
        for(unsigned side=0;side<2;side++){
            uint32_t pose=poses[side]+part*48;
            for(unsigned j=0;j<9;j++){
                if(j==7){if(in[at])combat_pose_error("nonzero translation padding");}
                else{combat_pose_float(in[at],actor,at);if(ready){changed|=MEM32(pose+j*4)!=in[at];MEM32(pose+j*4)=in[at];}}
                at++;
            }
            unsigned flags=in[at++];if((flags&~0xFFFFu)!=0)combat_pose_error("invalid bone playback flags");
            if(ready){changed|=MEM8(pose+0x24)!=(flags&255)||MEM8(pose+0x25)!=(flags>>8);MEM8(pose+0x24)=(uint8_t)flags;MEM8(pose+0x25)=(uint8_t)(flags>>8);MEM32(pose+0x28)=in[at];}at++;
        }
    }
    /* Preserve local resources and camera culling. Only native value fields
     * cross the wire; notifications refresh the receiving model's own cache. */
    if(in[4]&&guest_object(model)&&MEM32(model)==0x4F0130){
        unsigned moved=0;for(unsigned j=0;j<12;j++)moved|=MEM32(model+0x160+combat_matrix_offsets[j])!=in[17+j];
        if(moved){OnlineGuest saved=online_guest_save();g_esp-=2048;uint32_t matrix=g_esp;memcpy((void *)XBOX_PTR(matrix),(void *)XBOX_PTR(model+0x160),64);
            for(unsigned j=0;j<12;j++)MEM32(matrix+combat_matrix_offsets[j])=in[17+j];
            recomp_func_t setter=recomp_lookup(MEM32(MEM32(model)+0x1FC));if(setter){g_ecx=model;PUSH32(g_esp,matrix);PUSH32(g_esp,0);setter();}online_guest_restore(&saved);
        }
        if(changed){extern void sub_0013A980(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=model;MEM8(model+0x201)=1;PUSH32(g_esp,0);sub_0013A980();online_guest_restore(&saved);}
    }
    for(unsigned j=0;j<10;j++)MEM32(actor+combat_motion_offsets[j])=in[7+j];
    if(in[29]>1||in[34]>1||in[37]>1)combat_pose_error("invalid freeze flags");
    if(in[29]){
        if(!combat_freeze_capable(actor))combat_pose_error("freeze layout mismatch");
        for(unsigned j=30;j<=36;j++)if(j!=31&&j!=33&&j!=34)combat_pose_float(in[j],actor,j);
        if(in[36]&0x80000000u)combat_pose_error("invalid freeze fade duration");
        if(MEM8(actor+0x15A0)!=in[34]){
            extern void sub_00238B40(void);float seconds;memcpy(&seconds,in+36,4);
            double ticks=(double)seconds*MEM32(0x5894F0);if(ticks>2147483647.0)combat_pose_error("freeze duration exceeds native clock");
            OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=actor;PUSH32(g_esp,(uint32_t)(ticks+.5));PUSH32(g_esp,in[34]);PUSH32(g_esp,0);sub_00238B40();online_guest_restore(&saved);
        }
        MEM32(actor+0x1534)=in[30];MEM32(actor+0x1538)=in[31];MEM32(actor+0x153C)=in[32];MEM32(actor+0x1540)=in[33];
        MEM8(actor+0x15A0)=(uint8_t)in[34];MEM32(actor+0x15A4)=in[35];MEM32(actor+0x15A8)=in[36];
        if(in[37]){
            for(unsigned j=38;j<51;j++)combat_pose_float(in[j],actor,j);
            uint32_t shell=combat_freeze_shell(actor);
            if(!shell){extern void sub_00235E20(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=actor;PUSH32(g_esp,0);sub_00235E20();online_guest_restore(&saved);shell=combat_freeze_shell(actor);}
            if(shell){
                uint32_t mesh=MEM32(shell+4),local_matrix=MEM32(shell+0x20);unsigned moved=0;
                for(unsigned j=0;j<12;j++)moved|=MEM32(local_matrix+combat_matrix_offsets[j])!=in[38+j];
                if(moved){OnlineGuest saved=online_guest_save();g_esp-=2048;uint32_t matrix=g_esp;memcpy((void *)XBOX_PTR(matrix),(void *)XBOX_PTR(local_matrix),64);
                    for(unsigned j=0;j<12;j++)MEM32(matrix+combat_matrix_offsets[j])=in[38+j];
                    recomp_func_t setter=recomp_lookup(MEM32(MEM32(mesh)+0x98));if(setter){g_ecx=mesh;PUSH32(g_esp,3);PUSH32(g_esp,0);PUSH32(g_esp,matrix);PUSH32(g_esp,0);setter();}online_guest_restore(&saved);
                }
                if(MEM32(shell+0x1C)!=in[50]){OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=mesh;recomp_func_t alpha=recomp_lookup(MEM32(MEM32(mesh)+0xB4));if(alpha){PUSH32(g_esp,in[50]);PUSH32(g_esp,0);alpha();}online_guest_restore(&saved);MEM32(shell+0x1C)=in[50];}
            }
        }
    }
}
/* Explicit regression fixture: apply the native freeze status only on host. */
static void combat_freeze_test(void){
    extern uint32_t wrath_netlab_frame(void);
    if(!getenv("WRATH_TEST_COMBAT_FREEZE")||!sync_character_count)return;
    unsigned f=wrath_netlab_frame();const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);
    uint32_t actor=sync_characters[0];
    if(client&&(f==210||f==390)){
        MEM32(actor+0x1534)=0xBF800000u;MEM32(actor+0x1538)=0;MEM8(actor+0x15A0)=0;MEM32(actor+0x15A4)=0xBF800000u;
        uint32_t shell=combat_freeze_shell(actor);if(shell){uint32_t matrix=MEM32(shell+0x20);MEMF(matrix+0x30)+=250;MEMF(matrix)=-MEMF(matrix);}
        fprintf(stderr,"[FREEZE TEST] client drift injected frame=%u\n",f);
    }
    if(!client&&(f==180||f==360)){
        OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=actor;
        recomp_func_t freeze=recomp_lookup(MEM32(MEM32(actor)+0x81C));
        if(freeze){PUSH32(g_esp,0);PUSH32(g_esp,1);PUSH32(g_esp,0);PUSH32(g_esp,0x40000000);PUSH32(g_esp,0);freeze();}
        online_guest_restore(&saved);
        fprintf(stderr,"[FREEZE TEST] native apply frame=%u actor=%08X timer=%.3f\n",f,actor,(double)MEMF(actor+0x1534));
    }
}
static void combat_freeze_trace(void){
    extern uint32_t wrath_netlab_frame(void);
    if(!getenv("WRATH_TEST_COMBAT_FREEZE")||!sync_character_count)return;
    unsigned f=wrath_netlab_frame();uint32_t actor=sync_characters[0];
    if(f%15==0)fprintf(stderr,"[FREEZE STATE] frame=%u timer=%08X ticks=%u active=%u fade=%08X total=%08X slow=%08X shell=%u\n",f,MEM32(actor+0x1534),MEM32(actor+0x1538),MEM8(actor+0x15A0),MEM32(actor+0x15A4),MEM32(actor+0x15A8),MEM32(actor+0x153C),guest_object(MEM32(actor+0x159C)));
}
/* Capture the shared board/arena camera after native interpolation. The
 * controller targets alone do not correct the camera already rendered. */
static __declspec(thread) uint32_t combat_camera_object,combat_camera_matrix[16];
static void wrath_combat_camera_update(void){
    extern void sub_0010D110(void);
    uint32_t camera=g_ecx;
    sub_0010D110();
    if(sync_frame_scope&&combat_span(camera,0x1A0)){
        combat_camera_object=camera;
        for(unsigned i=0;i<12;i++){unsigned offset=combat_matrix_offsets[i];combat_camera_matrix[offset/4]=MEM32(camera+0x160+offset);}
        if(getenv("WRATH_TEST_COMBAT_SYNC_AUDIT")){
            extern uint32_t wrath_netlab_frame(void);
            fprintf(stderr,"[COMBAT CAMERA AUDIT] frame=%u",wrath_netlab_frame());
            for(unsigned i=0;i<12;i++)fprintf(stderr,",%08X",combat_camera_matrix[combat_matrix_offsets[i]/4]);
            fputc('\n',stderr);
        }
    }
}
static void wrath_camera_prerender_probe(void){
    extern void sub_0010EBD0(void);extern uint32_t wrath_netlab_frame(void);
    uint32_t camera=g_ecx;
    sub_0010EBD0();
    if(getenv("WRATH_TEST_CAMERA_RENDER_AUDIT")&&combat_span(camera,0x1A0)){
        fprintf(stderr,"[CAMERA RENDER] frame=%u scope=%d",wrath_netlab_frame(),sync_frame_scope);
        for(unsigned i=0;i<12;i++)fprintf(stderr,",%08X",MEM32(camera+0x160+combat_matrix_offsets[i]));
        fputc('\n',stderr);
    }
}
static void combat_result_camera_adopt(const uint32_t *matrix){
    extern void sub_000DD270(void);
    if(!combat_camera_object)return;
    for(unsigned i=0;i<12;i++)combat_pose_float(matrix[combat_matrix_offsets[i]/4],combat_camera_object,combat_matrix_offsets[i]/4);
    OnlineGuest saved=online_guest_save();
    g_esp-=2048;
    uint32_t scratch=g_esp;
    memcpy((void *)XBOX_PTR(scratch),(const void *)XBOX_PTR(combat_camera_object+0x160),64);
    for(unsigned i=0;i<12;i++){unsigned offset=combat_matrix_offsets[i];MEM32(scratch+offset)=matrix[offset/4];}
    g_ecx=combat_camera_object;
    PUSH32(g_esp,scratch);PUSH32(g_esp,0);sub_000DD270();
    online_guest_restore(&saved);
}
#include "pc_online_hazards.inc"
static void wrath_sync_combat_pose(void){
    extern int wrath_netlab_combat_pose(uint32_t *,unsigned *,unsigned),wrath_netlab_fighter_host_index(unsigned);
    extern uint32_t wrath_netlab_frame(void);
    static uint32_t packet[COMBAT_POSE_CAPACITY],verify[COMBAT_POSE_CAPACITY];
    if(getenv("WRATH_TEST_SCRIPT_AUDIT"))for(unsigned i=0;i<sync_character_count;i++){
        uint32_t actor=sync_characters[i],state=MEM32(actor+0x490);
        if(!combat_span(state,0xD4)||MEM32(actor+0x498)>3)continue;
        uint32_t script=MEM32(state+4),sequence=MEM32(state+0x28),timer=MEM32(state+0xB0);
        uint32_t base=combat_span(script,0x370)?MEM32(script+0x36C):0;
        fprintf(stderr,"[SCRIPT AUDIT] frame=%u stream=%u seq=%u",wrath_netlab_frame(),MEM32(actor+0x498),base&&sequence>=base?(sequence-base)/0x68:0xffffffffu);
        static const unsigned offsets[]={0x44,0x48,0x4C,0x50,0x54,0x60,0x64,0x70,0x78,0x7C,0x88};
        for(unsigned j=0;j<sizeof offsets/sizeof offsets[0];j++)fprintf(stderr," %X=%08X",offsets[j],MEM32(state+offsets[j]));
        if(combat_span(timer,0x20))for(unsigned j=4;j<0x20;j+=4)fprintf(stderr," T%X=%08X",j,MEM32(timer+j));
        fputc('\n',stderr);
    }
    wrath_combat_impacts_test();
    wrath_attack_effects_test();
    combat_freeze_test();
    unsigned words=1;packet[0]=sync_character_count;
    uint32_t injected=0;const char *slot=getenv("WRATH_NET_SLOT");
    if(getenv("WRATH_TEST_COMBAT_POSE_DRIFT")&&slot&&atoi(slot)&&sync_character_count&&wrath_netlab_frame()==350){
        uint32_t actor=sync_characters[0],physics=MEM32(actor+0x3C0),model=MEM32(actor+0x57C);
        if(guest_object(physics)&&MEM32(physics+0x134)>1){uint32_t palette=MEM32(physics+0x138);MEMF(palette+64+0x30)+=350;injected=actor;}
        if(guest_object(model)&&MEM32(model)==0x4F0130&&MEM32(model+0x1C8)>1){MEMF(model+0x190)+=200;for(unsigned side=0;side<2;side++){uint32_t pose=MEM32(model+(side?0x1F4:0x1E8));if(guest_object(pose))MEMF(pose+48+0x10)+=100;}}
        MEMF(actor+0x2C0)=35;fprintf(stderr,"[COMBAT POSE TEST] injected non-root body and visible pose drift\n");
    }
    for(unsigned i=0;i<sync_character_count;i++)words+=combat_pose_record(sync_characters[i],packet+words,COMBAT_POSE_CAPACITY-words);
    /* Fixed camera record even at load/result boundaries: local menu state
     * can change on different ticks, but packet layout must never do so. */
    int result=1;
    if(result){
        if(words+17>COMBAT_POSE_CAPACITY)combat_pose_error("missing camera packet capacity");
        packet[words++]=combat_camera_object!=0;
        if(combat_camera_object)memcpy(packet+words,combat_camera_matrix,64);
        else memset(packet+words,0,64);
        words+=16;
    }
    words+=online_hazards_pack(packet+words,COMBAT_POSE_CAPACITY-words);
    words+=wrath_combat_impacts_pack(packet+words,COMBAT_POSE_CAPACITY-words);
    int client=wrath_netlab_combat_pose(packet,&words,COMBAT_POSE_CAPACITY);if(packet[0]>64)combat_pose_error("invalid pose actor count");
    unsigned start[64],sizes[64],at=1;
    for(unsigned i=0;i<packet[0];i++){if(at+COMBAT_POSE_HEADER>words)combat_pose_error("truncated actor pose");unsigned size=packet[at+5];if(size<COMBAT_POSE_HEADER||at+size>words)combat_pose_error("invalid actor pose span");start[i]=at;sizes[i]=size;at+=size;}
    const uint32_t *camera=NULL;
    if(result){
        if(at+17>words||packet[at]>1)combat_pose_error("invalid victory camera record");
        if(packet[at])camera=packet+at+1;
        at+=17;
    }
    at+=online_hazards_adopt(packet+at,words-at,client);
    wrath_sync_scenery();
    if(client&&!getenv("WRATH_TEST_COMBAT_POSE_BASELINE"))for(unsigned i=0;i<sync_character_count;i++){
        int index=wrath_netlab_fighter_host_index(i),confirmed=index>=0&&(unsigned)index<packet[0];
        if(confirmed)combat_pose_adopt(sync_characters[i],packet+start[index],sizes[index]);
    }
    /* Install the confirmed skeleton before spawning effects attached to it. */
    wrath_combat_impacts_adopt(packet+at,words-at,client);
    if(client&&camera)combat_result_camera_adopt(camera);
    if(camera&&combat_camera_object&&(getenv("WRATH_TEST_COMBAT_RESULT_CAMERA")||getenv("WRATH_TEST_COMBAT_SYNC_AUDIT"))&&wrath_netlab_frame()%15==0){
        int matched=1;
        for(unsigned i=0;i<12;i++){
            unsigned offset=combat_matrix_offsets[i];
            matched&=MEM32(combat_camera_object+0x160+offset)==camera[offset/4];
        }
        fprintf(stderr,"[COMBAT RESULT CAMERA] frame=%u matched=%d\n",wrath_netlab_frame(),matched);
    }
    combat_freeze_trace();
    const char *path=getenv("RECOMP_COMBAT_POSE_TRACE");
    if((path&&*path&&sync_character_count)||injected){
        uint32_t digest=2166136261u;unsigned compared=0,matched=1;
        for(unsigned h=0;h<packet[0];h++)for(unsigned i=0;i<sync_character_count;i++)if((!client&&i==h)||(client&&wrath_netlab_fighter_host_index(i)==(int)h)){
            unsigned n=combat_pose_record(sync_characters[i],verify,COMBAT_POSE_CAPACITY);matched&=n==sizes[h]&&!memcmp(verify,packet+start[h],n*4);
            for(unsigned j=0;j<n;j++)digest=(digest^verify[j])*16777619u;compared++;break;
        }
        static FILE *trace;static int checked;if(!checked){checked=1;if(path&&*path)trace=fopen(path,"w");}
        if(trace){fprintf(trace,"%u,%u,%08X,%u\n",wrath_netlab_frame(),compared,digest,matched);fflush(trace);}
        if(injected){fprintf(stderr,"[COMBAT POSE TEST] full skeleton recovered=%u actors=%u\n",matched,compared);if(!matched||compared!=packet[0])ExitProcess(85);}
    }
}
