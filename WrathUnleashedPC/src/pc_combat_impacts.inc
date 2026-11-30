/* Impact particles are presentation, not damage. Replicate confirmed native
 * strike/block effect messages with a resource ID and matrix, never pointers. */
#define COMBAT_IMPACT_LIMIT 256u
static const char *const combat_effect_names[]={NULL,"GLOBAL_STRIKE_IMPACT","GLOBAL_BLOCK_IMPACT",
    "IDS_FX_FIRE_BLAST_LARGE","IDS_FX_FIRE_BLAST","IDS_FX_FIREGIANT_CHESTBLAST",
    "IDS_FX_FIREGIANT_LAVASTOMP","IDS_FX_FIREGIANT_LAVASTOMP_PRE",
    "IDS_FX_FIREGIANT_CANNONBALL","IDS_FX_FIREGIANT_CANNONBALL_PRE",
    "IDS_FX_GIAN_HAMMERSTRIKE_IMPACT","IDS_FX_GIAN_LC_HAMMER_FIRE",
    "IDS_FX_BOULDER_THROW","IDS_FX_BOULDER_MAGIC"
#include "pc_combat_effect_catalog.inc"
};
#define COMBAT_EFFECT_KINDS (sizeof combat_effect_names/sizeof combat_effect_names[0])
enum { COMBAT_FX_POSITION=256, COMBAT_FX_RELEASE=257, COMBAT_FX_WORDS=22 };
static int combat_effect_event(unsigned event){return event==4||event==5||event==8||event==12||event==15||event==16||event==19;}
static int combat_effect_start(unsigned event){return event==4||event==8||event==12||event==15;}
static const unsigned combat_impact_matrix[]={0,4,8,16,20,24,32,36,40,48,52,56};
typedef struct {uint32_t script,owner,kind,serial,remote;} CombatImpactResource;
typedef struct {uint32_t owner,kind,message,serial,matrix[12],argument,parameters[5];} CombatImpactEvent;
static CombatImpactResource combat_impact_resources[512];
static CombatImpactEvent combat_impact_events[COMBAT_IMPACT_LIMIT];
static unsigned combat_impact_resource_count,combat_impact_event_count;
static uint32_t combat_impact_scene,combat_impact_serial;
static void combat_impact_reset_scene(void){
    uint32_t scene=MEM32(0x5A793C);
    if(scene!=combat_impact_scene){if(getenv("WRATH_TEST_COMBAT_SYNC_AUDIT"))fprintf(stderr,"[FX SCENE] old=%08X new=%08X cleared=%u\n",combat_impact_scene,scene,combat_impact_resource_count);combat_impact_scene=scene;combat_impact_resource_count=0;combat_impact_event_count=0;combat_impact_serial=0;}
}
static unsigned combat_impact_kind(uint32_t name){
    if(!guest_object(name))return 0;
    const char *text=(const char *)XBOX_PTR(name);
    for(unsigned i=1;i<COMBAT_EFFECT_KINDS;i++){size_t n=strlen(combat_effect_names[i]);
        if((uint64_t)name+n<0x4000000u&&!_strnicmp(text,combat_effect_names[i],n)&&!text[n])return i;
    }
    return 0;
}
static void combat_impact_register(uint32_t script,uint32_t owner,unsigned kind,uint32_t serial,int remote){
    if(!kind||!guest_object(script))return;
    combat_impact_reset_scene();
    unsigned i=0;while(i<combat_impact_resource_count&&combat_impact_resources[i].script!=script)i++;
    if(i==combat_impact_resource_count){
        for(unsigned j=0;j<combat_impact_resource_count;j++)if(!combat_impact_resources[j].script){i=j;break;}
        if(i==combat_impact_resource_count){
            if(i==512){fprintf(stderr,"[COMBAT IMPACT] live effect registry exhausted\n");ExitProcess(81);}
            combat_impact_resource_count++;
        }
    }
    combat_impact_resources[i]=(CombatImpactResource){script,owner,kind,remote?serial:++combat_impact_serial,remote};
}
void sub_0011CEB0(void){
    extern void original_combat_effect_lookup(void);original_combat_effect_lookup();
}
/* Animation scripts also allocate directly through the manager. Observing
 * only the convenience lookup misses the Fire Giant's preloaded attacks. */
void sub_00188C40(void){
    extern void original_combat_effect_allocate(void);
    uint32_t owner=MEM32(g_esp+4),path=MEM32(g_esp+8),name=MEM32(g_esp+12);unsigned kind=combat_impact_kind(name);
    original_combat_effect_allocate();
    if(!getenv("WRATH_NET_PLAYERS"))return;
    if(getenv("WRATH_TEST_COMBAT_SYNC_AUDIT")&&guest_object(name)){
        extern uint32_t wrath_netlab_frame(void);
        fprintf(stderr,"[COMBAT EFFECT AUDIT] frame=%u owner=%u name=%.120s\n",wrath_netlab_frame(),owner?1:0,(const char *)XBOX_PTR(name));
        if(guest_object(path))fprintf(stderr,"[FX TEMPLATE] kind=%u path=%.240s\n",kind,(const char *)XBOX_PTR(path));
    }
    if(kind)combat_impact_register(g_eax,owner,kind,0,0);
    else for(unsigned i=0;i<combat_impact_resource_count;i++)if(combat_impact_resources[i].script==g_eax)combat_impact_resources[i].script=0;
}
void sub_001915E0(void){
    extern void original_combat_effect_message(void);
    extern int wrath_netlab_verify(void),wrath_netlab_authoritative_client(void);
    uint32_t script=g_ecx,event=MEM32(g_esp+4);
    if(getenv("WRATH_TEST_COMBAT_SYNC_AUDIT")&&guest_object(event))for(unsigned i=0;i<combat_impact_resource_count;i++)if(combat_impact_resources[i].script==script&&combat_impact_resources[i].kind>=3){
        extern uint32_t wrath_netlab_frame(void);fprintf(stderr,"[FX SCOPE] frame=%u kind=%u message=%u scope=%d mode=%u\n",wrath_netlab_frame(),combat_impact_resources[i].kind,MEM32(event),sync_frame_scope,MEM32(0x5A9A64));break;
    }
    if(sync_frame_scope&&wrath_netlab_verify()&&getenv("WRATH_NET_LAB_RECONCILE")&&MEM32(0x5A9A64)==4&&guest_object(event)){
        combat_impact_reset_scene();unsigned message=MEM32(event);
        if(getenv("WRATH_TEST_COMBAT_SYNC_AUDIT"))for(unsigned i=0;i<combat_impact_resource_count;i++)if(combat_impact_resources[i].script==script){
            extern uint32_t wrath_netlab_frame(void);fprintf(stderr,"[COMBAT FX MESSAGE] frame=%u kind=%u message=%u\n",wrath_netlab_frame(),combat_impact_resources[i].kind,message);break;
        }
        for(unsigned i=0;i<combat_impact_resource_count;i++)if(combat_impact_resources[i].script==script&&combat_effect_event(message)){
            if(wrath_netlab_authoritative_client()){MEM32(script+0x14)=message;g_esp+=8;return;}
            if(combat_impact_event_count==COMBAT_IMPACT_LIMIT){fprintf(stderr,"[COMBAT IMPACT] excessive impact events\n");ExitProcess(81);}
            uint32_t effect=MEM32(script+0x18);
            if(guest_object(effect)){
                if(getenv("WRATH_TEST_FX_PARAMETERS"))fprintf(stderr,"[FX PARAMETERS HOST] frame=%u kind=%u message=%u initialized=%u positioned=%u scale=%08X mods=%08X,%08X,%08X,%08X mode=%u\n",wrath_netlab_frame(),combat_impact_resources[i].kind,message,MEM8(effect+0x2F5),MEM8(effect+0x230),MEM32(effect+0x300),MEM32(effect+0x304),MEM32(effect+0x308),MEM32(effect+0x30C),MEM32(effect+0x310),MEM32(effect+0x2F8));
                CombatImpactEvent *out=&combat_impact_events[combat_impact_event_count++];
                out->owner=combat_impact_resources[i].owner;out->kind=combat_impact_resources[i].kind;out->message=message;out->serial=combat_impact_resources[i].serial;out->argument=message==12?MEM32(event+4):0;
                for(unsigned j=0;j<12;j++)out->matrix[j]=MEM32(effect+0x160+combat_impact_matrix[j]);
                for(unsigned j=0;j<5;j++)out->parameters[j]=MEM32(effect+0x300+j*4);
                if(getenv("RECOMP_NET_DETAIL_TRACE")){extern uint32_t wrath_netlab_frame(void);fprintf(stderr,"[COMBAT IMPACT HOST] frame=%u kind=%u message=%u instance=%u\n",wrath_netlab_frame(),out->kind,out->message,out->serial);}
            }
            break;
        }
    }
    original_combat_effect_message();
}
void sub_001915C0(void){
    extern void original_combat_effect_release(void);extern int wrath_netlab_authoritative_client(void);
    uint32_t script=g_ecx;
    for(unsigned i=0;i<combat_impact_resource_count;i++)if(combat_impact_resources[i].script==script){
        CombatImpactResource *r=&combat_impact_resources[i];
        if(!r->remote&&sync_frame_scope&&MEM32(0x5A9A64)==4&&!wrath_netlab_authoritative_client()&&getenv("WRATH_NET_LAB_RECONCILE")){
            if(combat_impact_event_count==COMBAT_IMPACT_LIMIT){fprintf(stderr,"[COMBAT IMPACT] excessive release events\n");ExitProcess(81);}
            CombatImpactEvent *event=&combat_impact_events[combat_impact_event_count++];
            memset(event,0,sizeof *event);event->owner=r->owner;event->kind=r->kind;event->serial=r->serial;event->message=COMBAT_FX_RELEASE;
        }
        r->script=0;
    }
    original_combat_effect_release();
}
static unsigned wrath_combat_impacts_pack(uint32_t *out,unsigned capacity){
    extern int wrath_netlab_authoritative_client(void);
    /* Strike/block flashes and attack emitters need the host transform for their entire life,
     * not just the initial burst. Released processors are removed by the hook. */
    if(!wrath_netlab_authoritative_client())for(unsigned i=0;i<combat_impact_resource_count;i++){
        CombatImpactResource *r=&combat_impact_resources[i];
        if(r->remote||!guest_object(r->script)||!combat_effect_start(MEM32(r->script+0x14)))continue;
        uint32_t effect=MEM32(r->script+0x18);if(!guest_object(effect))continue;
        if(combat_impact_event_count==COMBAT_IMPACT_LIMIT){fprintf(stderr,"[COMBAT IMPACT] excessive emitter updates\n");ExitProcess(81);}
        CombatImpactEvent *event=&combat_impact_events[combat_impact_event_count++];
        event->owner=r->owner;event->kind=r->kind;event->serial=r->serial;event->message=COMBAT_FX_POSITION;event->argument=0;
        for(unsigned j=0;j<12;j++)event->matrix[j]=MEM32(effect+0x160+combat_impact_matrix[j]);
        for(unsigned j=0;j<5;j++)event->parameters[j]=MEM32(effect+0x300+j*4);
    }

    unsigned count=combat_impact_event_count,words=1+count*COMBAT_FX_WORDS;combat_impact_event_count=0;
    if(words>capacity){fprintf(stderr,"[COMBAT IMPACT] snapshot capacity exceeded\n");ExitProcess(81);}
    out[0]=count;
    for(unsigned i=0;i<count;i++){
        CombatImpactEvent *event=&combat_impact_events[i];uint32_t *row=out+1+i*COMBAT_FX_WORDS;unsigned owner=64;
        if(event->owner)for(unsigned j=0;j<sync_character_count;j++)if(sync_characters[j]==event->owner){owner=j;break;}
        row[0]=event->kind;row[1]=owner;row[2]=event->message;row[3]=event->serial;memcpy(row+4,event->matrix,48);row[16]=event->argument;memcpy(row+17,event->parameters,20);
    }
    return words;
}
static void wrath_combat_impacts_adopt(const uint32_t *in,unsigned words,int client){
    extern void original_combat_effect_lookup(void),original_combat_effect_message(void);
    extern int wrath_netlab_fighter_host_index(unsigned);extern uint32_t wrath_netlab_frame(void);
    if(!words||in[0]>COMBAT_IMPACT_LIMIT||words!=1+in[0]*COMBAT_FX_WORDS){fprintf(stderr,"[COMBAT IMPACT] invalid event snapshot\n");ExitProcess(81);}
    combat_impact_reset_scene();
    for(unsigned i=0;i<in[0];i++){
        const uint32_t *row=in+1+i*COMBAT_FX_WORDS;
        if(row[0]<1||row[0]>=COMBAT_EFFECT_KINDS||row[1]>64||(!combat_effect_event(row[2])&&row[2]!=COMBAT_FX_POSITION&&row[2]!=COMBAT_FX_RELEASE)||!row[3]){fprintf(stderr,"[COMBAT IMPACT] invalid event identity\n");ExitProcess(81);}
        for(unsigned j=0;j<12;j++){float value;memcpy(&value,row+4+j,4);if(!isfinite(value)||fabsf(value)>1000000){fprintf(stderr,"[COMBAT IMPACT] invalid matrix\n");ExitProcess(81);}}
        if(row[2]!=COMBAT_FX_RELEASE)for(unsigned j=17;j<22;j++){
            float value;memcpy(&value,row+j,4);
            if(!isfinite(value)||fabsf(value)>1000000){fprintf(stderr,"[COMBAT IMPACT] invalid effect parameter\n");ExitProcess(81);}
        }
        if(!client)continue;
        uint32_t owner=0,script=0;
        if(row[1]<64){for(unsigned j=0;j<sync_character_count;j++)if(wrath_netlab_fighter_host_index(j)==(int)row[1]){owner=sync_characters[j];break;}if(!owner)continue;}
        for(unsigned j=0;j<combat_impact_resource_count;j++)if(combat_impact_resources[j].remote&&combat_impact_resources[j].serial==row[3]&&combat_impact_resources[j].owner==owner&&combat_impact_resources[j].kind==row[0]){script=combat_impact_resources[j].script;break;}
        OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096;g_esp=scratch;
        if(!guest_object(script)&&combat_effect_start(row[2])){
            strcpy((char *)XBOX_PTR(scratch+128),combat_effect_names[row[0]]);
            PUSH32(g_esp,scratch+128);PUSH32(g_esp,owner);PUSH32(g_esp,0);original_combat_effect_lookup();script=g_eax;combat_impact_register(script,owner,row[0],row[3],1);
        }
        if(guest_object(script)&&row[2]==COMBAT_FX_RELEASE){
            extern void sub_00188D20(void);g_ecx=MEM32(0x5A793C);PUSH32(g_esp,1);PUSH32(g_esp,script);PUSH32(g_esp,0);sub_00188D20();
            for(unsigned j=0;j<combat_impact_resource_count;j++)if(combat_impact_resources[j].script==script)combat_impact_resources[j].script=0;
        }else if(guest_object(script)){
            uint32_t effect=MEM32(script+0x18);
            if(guest_object(effect)){
                memcpy((void *)XBOX_PTR(scratch),(void *)XBOX_PTR(effect+0x160),64);
                for(unsigned j=0;j<12;j++)MEM32(scratch+combat_impact_matrix[j])=row[4+j];
                /* Use the particle-group position API: the generic TGO setter
                 * leaves emission history uninitialized, producing long trails
                 * from stale/origin positions on replicated client effects. */
                extern void sub_00193180(void);
                g_esp=scratch;g_ecx=effect;PUSH32(g_esp,scratch);PUSH32(g_esp,0);sub_00193180();
                /* ScaleParticles propagates size into existing instances;
                 * modulators are value fields read on the next native Tick. */
                extern void sub_001932E0(void);
                if(MEM32(effect+0x300)!=row[17]){g_esp=scratch;g_ecx=effect;PUSH32(g_esp,row[17]);PUSH32(g_esp,0);sub_001932E0();}
                for(unsigned j=0;j<4;j++)MEM32(effect+0x304+j*4)=row[18+j];
                if(row[2]!=COMBAT_FX_POSITION&&getenv("WRATH_TEST_FX_PARAMETERS"))fprintf(stderr,"[FX PARAMETERS CLIENT] frame=%u kind=%u message=%u initialized=%u positioned=%u scale=%08X mods=%08X,%08X,%08X,%08X mode=%u\n",wrath_netlab_frame(),row[0],row[2],MEM8(effect+0x2F5),MEM8(effect+0x230),MEM32(effect+0x300),MEM32(effect+0x304),MEM32(effect+0x308),MEM32(effect+0x30C),MEM32(effect+0x310),MEM32(effect+0x2F8));
                if(row[2]!=COMBAT_FX_POSITION){memset((void *)XBOX_PTR(scratch),0,48);MEM32(scratch)=row[2];MEM32(scratch+4)=row[16];g_esp=scratch;g_ecx=script;PUSH32(g_esp,scratch);PUSH32(g_esp,0);original_combat_effect_message();}
                if(getenv("RECOMP_NET_DETAIL_TRACE")){
                    unsigned matched=row[2]==COMBAT_FX_POSITION||MEM32(script+0x14)==row[2];for(unsigned j=0;j<12;j++)matched&=MEM32(effect+0x160+combat_impact_matrix[j])==row[4+j];
                    for(unsigned j=0;j<5;j++)matched&=MEM32(effect+0x300+j*4)==row[17+j];
                    if(getenv("WRATH_TEST_FX_PARAMETERS"))fprintf(stderr,"[FX PARAMETER CHECK] frame=%u instance=%u message=%u matched=%u\n",wrath_netlab_frame(),row[3],row[2],matched);
                    fprintf(stderr,"[COMBAT IMPACT] confirmed frame=%u kind=%u message=%u owner=%u matched=%u instance=%u\n",wrath_netlab_frame(),row[0],row[2],row[1],matched,row[3]);
                }
            }
        }
        online_guest_restore(&saved);
    }
}
static void wrath_attack_effects_test(void){
    extern uint32_t wrath_netlab_frame(void);extern int wrath_netlab_authoritative_client(void);
    extern void sub_00191630(void),sub_00188D20(void);
    static uint32_t script;
    unsigned frame=wrath_netlab_frame();
    if(!getenv("WRATH_TEST_ATTACK_FX")||!sync_character_count||wrath_netlab_authoritative_client()||frame<180)return;
    unsigned index=(frame-180)/36+3,phase=(frame-180)%36;
    if(index>=14)return; /* Dedicated Fire Giant fixture, independent of catalog growth. */
    OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096;g_esp=scratch;
    int scope=sync_frame_scope;sync_frame_scope=1;
    if(phase==0){
        strcpy((char *)XBOX_PTR(scratch+128),combat_effect_names[index]);
        PUSH32(g_esp,scratch+128);PUSH32(g_esp,0);PUSH32(g_esp,0);sub_0011CEB0();script=g_eax;
    }
    if(guest_object(script)){
        memcpy((void *)XBOX_PTR(scratch),(void *)XBOX_PTR(sync_characters[0]+0x190),12);MEMF(scratch)+=(float)phase*2;
        g_esp=scratch;g_ecx=script;PUSH32(g_esp,scratch);PUSH32(g_esp,0);sub_00191630();
        if(getenv("WRATH_TEST_FX_PARAMETERS")){
            uint32_t effect=MEM32(script+0x18);
            if(guest_object(effect)){
                extern void sub_001932E0(void);
                float scale=.5f+(float)phase/40.0f;uint32_t bits;memcpy(&bits,&scale,4);
                g_esp=scratch;g_ecx=effect;PUSH32(g_esp,bits);PUSH32(g_esp,0);sub_001932E0();
                for(unsigned j=0;j<4;j++)MEMF(effect+0x304+j*4)=.25f+(float)(phase+j)/48.0f;
            }
        }
        unsigned message=phase==0?8:phase==1?12:phase==2?4:phase==30?5:phase==31?16:0;
        if(message){memset((void *)XBOX_PTR(scratch),0,48);MEM32(scratch)=message;MEM32(scratch+4)=0xffffffffu;
            g_esp=scratch;g_ecx=script;PUSH32(g_esp,scratch);PUSH32(g_esp,0);sub_001915E0();
        }
        if(phase==32){g_esp=scratch;g_ecx=MEM32(0x5A793C);PUSH32(g_esp,1);PUSH32(g_esp,script);PUSH32(g_esp,0);sub_00188D20();script=0;}
    }
    sync_frame_scope=scope;online_guest_restore(&saved);
}
static void wrath_combat_impacts_test(void){
    extern uint32_t wrath_netlab_frame(void);extern int wrath_netlab_authoritative_client(void);
    extern void sub_00191630(void);
    unsigned frame=wrath_netlab_frame();static uint32_t first_script;
    if(!getenv("WRATH_TEST_COMBAT_HUD_DRIFT")||((frame<400||frame>410)&&frame!=420)||!sync_character_count||wrath_netlab_authoritative_client())return;
    OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096;g_esp=scratch;
    uint32_t script=first_script;
    if(frame==400||frame==401||frame==420){PUSH32(g_esp,frame==420?0x54DC0C:0x54DBF4);PUSH32(g_esp,0);PUSH32(g_esp,0);sub_0011CEB0();script=g_eax;if(frame==400)first_script=script;}
    if(guest_object(script)){
        uint32_t actor=sync_characters[0];memcpy((void *)XBOX_PTR(scratch),(void *)XBOX_PTR(actor+0x190),16);
        MEMF(scratch)+=(float)(frame-400)*12.0f;
        g_esp=scratch;g_ecx=script;PUSH32(g_esp,scratch);PUSH32(g_esp,0);sub_00191630();
        if(frame>401&&frame<410){online_guest_restore(&saved);return;}
        MEM32(scratch)=frame==410?5:4;g_esp=scratch;g_ecx=script;PUSH32(g_esp,scratch);PUSH32(g_esp,0);
        int scope=sync_frame_scope;sync_frame_scope=1;sub_001915E0();sync_frame_scope=scope;
        fprintf(stderr,"[COMBAT IMPACT TEST] host-only impact emitted\n");
    }
    online_guest_restore(&saved);
}
