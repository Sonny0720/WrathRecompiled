/* Host-owned summoned spirit lifetimes. Local attack scripts can disagree
 * about a transition after collision correction; they must not create or
 * retire independent gameplay actors on the receiving PC. Commands use stable
 * serials, owner identity and sequence indices, never cross-process pointers. */
extern void original_spirit_spawn(void),original_spirit_replant(void),original_spirit_destroy(void);
static struct {uint32_t id,actor,serial;} summon_live[64];
static uint32_t summon_events[16][32],summon_count,summon_serial,summon_scene;
static int summon_replay;
static uint32_t summon_identity(uint32_t object){
    if(summon_scene!=MEM32(0x5A793C))return 0;
    for(unsigned i=0;i<64;i++)if(summon_live[i].id&&summon_live[i].actor==object)return summon_live[i].serial;
    return 0;
}

static int summon_enabled(void){
    extern int wrath_netlab_verify(void);
    return !summon_replay&&getenv("WRATH_NET_PLAYERS")&&getenv("WRATH_NET_LAB_RECONCILE")&&wrath_netlab_verify()&&MEM32(0x5A9A64)==4;
}
static void summon_reset(void){
    uint32_t scene=MEM32(0x5A793C);
    if(scene!=summon_scene){summon_scene=scene;memset(summon_live,0,sizeof summon_live);summon_count=summon_serial=0;}
}
static uint32_t summon_actor(uint32_t id){
    extern void sub_000B5CF0(void);
    OnlineGuest saved=online_guest_save();g_esp-=1024;PUSH32(g_esp,id);PUSH32(g_esp,0);sub_000B5CF0();uint32_t actor=g_eax;online_guest_restore(&saved);return guest_object(actor)?actor:0;
}
static unsigned summon_register(uint32_t id,uint32_t serial){
    for(unsigned i=0;i<64;i++)if(!summon_live[i].id){summon_live[i].id=id;summon_live[i].serial=serial;summon_live[i].actor=summon_actor(id);return i;}
    combat_pose_error("spirit registry full");return 0;
}
static uint32_t *summon_event(unsigned kind,uint32_t serial){
    if(summon_count>=16)combat_pose_error("too many spirit commands");
    uint32_t *row=summon_events[summon_count++];memset(row,0,128);row[0]=kind;row[1]=serial;return row;
}
void sub_002462B0(void){
    extern int wrath_netlab_authoritative_client(void);
    if(!summon_enabled()){original_spirit_spawn();return;}
    summon_reset();
    if(wrath_netlab_authoritative_client()){g_eax=0;g_esp+=4;return;}
    uint32_t args[6];for(unsigned j=0;j<6;j++)args[j]=MEM32(g_esp+4+j*4);
    uint32_t context=MEM32(0x5A6DB8),owner=guest_object(context)?MEM32(context+0x68):0;
    if(!guest_object(owner))combat_pose_error("missing spirit owner");
    uint32_t state=MEM32(owner+0x490),script=MEM32(state+4),base=MEM32(script+0x36C);
    if(args[5]<base||(args[5]-base)%0x68||(args[5]-base)/0x68>=1024)combat_pose_error("invalid spirit return sequence");
    unsigned kind=!strcmp((char *)XBOX_PTR(args[0]),(char *)XBOX_PTR(0x5125C4))?1:!strcmp((char *)XBOX_PTR(args[0]),(char *)XBOX_PTR(0x5125DC))?2:0;
    if(!kind)combat_pose_error("unknown spirit resource");
    original_spirit_spawn();
    if(!g_eax)return;
    unsigned slot=summon_register(g_eax,++summon_serial);uint32_t actor=summon_live[slot].actor;
    if(!actor)combat_pose_error("missing newly spawned spirit");
    uint32_t *row=summon_event(1,summon_serial);row[2]=MEM32(owner);row[3]=wrath_online_fighter_identity(owner);row[4]=kind;row[5]=(args[5]-base)/0x68;
    memcpy(row+6,args+1,16);for(unsigned j=0;j<12;j++)row[10+j]=MEM32(actor+0x160+combat_matrix_offsets[j]);row[30]=actor;
}
void sub_00245F60(void){
    extern int wrath_netlab_authoritative_client(void);
    if(!summon_enabled()){original_spirit_replant();return;}
    summon_reset();
    if(wrath_netlab_authoritative_client()){g_eax=0;g_esp+=4;return;}
    uint32_t id=MEM32(g_esp+4);
    for(unsigned i=0;i<64;i++)if(summon_live[i].id==id&&id){summon_event(2,summon_live[i].serial);break;}
    original_spirit_replant();
}
void sub_00245F90(void){
    extern int wrath_netlab_authoritative_client(void);
    if(!summon_enabled()){original_spirit_destroy();return;}
    summon_reset();uint32_t context=MEM32(0x5A6DB8),actor=guest_object(context)?MEM32(context+0x68):0;
    if(wrath_netlab_authoritative_client()){g_esp+=4;return;}
    for(unsigned i=0;i<64;i++)if(summon_live[i].id&&summon_live[i].actor==actor){uint32_t *row=summon_event(3,summon_live[i].serial);row[30]=actor;summon_live[i].id=0;break;}
    original_spirit_destroy();
}
static void wrath_sync_summons(void){
    extern int wrath_netlab_summons(uint32_t *,unsigned *);extern uint32_t wrath_netlab_frame(void);
    summon_reset();
    for(unsigned i=0;i<summon_count;i++){
        uint32_t *row=summon_events[i],actor=row[30];
        for(unsigned j=0;j<sync_character_count;j++)if(actor&&sync_characters[j]==actor)row[31]=j+1;
        row[30]=0; /* Local bookkeeping only; guest pointers never leave the process. */
    }
    unsigned count=summon_count;summon_count=0;
    int client=wrath_netlab_summons(&summon_events[0][0],&count);
    for(unsigned i=0;i<count;i++){
        const uint32_t *row=summon_events[i];
        if(row[0]<1||row[0]>3||!row[1]||row[30]||row[31]>64)combat_pose_error("invalid spirit command");
        if(!client){if(getenv("WRATH_TEST_SCRIPT_AUDIT"))fprintf(stderr,"[SPIRIT HOST] frame=%u event=%u serial=%u\n",wrath_netlab_frame(),row[0],row[1]);continue;}
        OnlineGuest saved=online_guest_save();g_esp-=8192;uint32_t scratch=g_esp,previous_context=MEM32(0x5A6DB8);summon_replay=1;
        unsigned slot=64;for(unsigned j=0;j<64;j++)if(summon_live[j].id&&summon_live[j].serial==row[1]){slot=j;break;}
        if(row[0]==1){
            if(slot<64||row[4]<1||row[4]>2||row[5]>=1024)combat_pose_error("invalid spirit spawn");
            uint32_t owner=0;
            for(unsigned j=0;j<sync_character_count;j++)if(MEM32(sync_characters[j])==row[2]&&wrath_online_fighter_identity(sync_characters[j])==row[3]){owner=sync_characters[j];break;}
            if(!owner)combat_pose_error("spirit owner unavailable");
            uint32_t state=MEM32(owner+0x490),script=MEM32(state+4),base=MEM32(script+0x36C),context=MEM32(state+0xEC);
            if(!guest_object(context)||MEM32(context+0x68)!=owner)combat_pose_error("invalid spirit script context");
            for(unsigned j=6;j<22;j++)combat_pose_float(row[j],owner,j);
            MEM32(0x5A6DB8)=context;
            PUSH32(g_esp,base+row[5]*0x68);for(int j=9;j>=6;j--)PUSH32(g_esp,row[j]);PUSH32(g_esp,row[4]==1?0x5125C4:0x5125DC);PUSH32(g_esp,0);original_spirit_spawn();
            if(!g_eax)combat_pose_error("client spirit spawn failed");
            slot=summon_register(g_eax,row[1]);uint32_t actor=summon_live[slot].actor;
            if(!actor)combat_pose_error("client spirit not registered");
            g_esp=scratch;memcpy((void *)XBOX_PTR(scratch),(void *)XBOX_PTR(actor+0x160),64);
            for(unsigned j=0;j<12;j++)MEM32(scratch+combat_matrix_offsets[j])=row[10+j];
            recomp_func_t setter=recomp_lookup(MEM32(MEM32(actor)+0x1FC));g_ecx=actor;PUSH32(g_esp,scratch);PUSH32(g_esp,0);if(setter)setter();
            if(row[31])wrath_sync_character(actor);
        }else{
            if(slot==64)combat_pose_error("unknown spirit command identity");
            g_esp=scratch;
            if(row[0]==2){PUSH32(g_esp,summon_live[slot].id);PUSH32(g_esp,0);original_spirit_replant();}
            else{
                extern void sub_000B5B30(void);uint32_t actor=summon_live[slot].actor;
                PUSH32(g_esp,actor);PUSH32(g_esp,0);sub_000B5B30();summon_live[slot].id=0;
                if(!row[31])for(unsigned j=0;j<sync_character_count;j++)if(sync_characters[j]==actor){memmove(sync_characters+j,sync_characters+j+1,(sync_character_count-j-1)*4);sync_character_count--;break;}
            }
        }
        summon_replay=0;MEM32(0x5A6DB8)=previous_context;online_guest_restore(&saved);
        if(getenv("WRATH_TEST_SCRIPT_AUDIT"))fprintf(stderr,"[SPIRIT SYNC] frame=%u event=%u serial=%u matched=1\n",wrath_netlab_frame(),row[0],row[1]);
    }
    /* Newly created objects can be ticked by the host later in the same frame.
     * Put their census entries in the host order after all spawn commands;
     * do not perturb the receiving world's actual ownership/tick container. */
    if(client)for(unsigned target=0;target<sync_character_count;target++)for(unsigned i=0;i<count;i++){
        const uint32_t *row=summon_events[i];if(row[0]!=1||row[31]!=target+1)continue;
        uint32_t actor=0;for(unsigned j=0;j<64;j++)if(summon_live[j].id&&summon_live[j].serial==row[1]){actor=summon_live[j].actor;break;}
        if(!actor)continue;
        for(unsigned j=0;j<sync_character_count;j++)if(sync_characters[j]==actor){
            if(j>target)memmove(sync_characters+target+1,sync_characters+target,(j-target)*4);
            else if(j<target)memmove(sync_characters+j,sync_characters+j+1,(target-j)*4);
            sync_characters[target]=actor;break;
        }
    }

    /* Stable birth identities prevent nearby spirits of the same class from
     * trading snapshots or targets when native allocation/tick order differs. */
    for(unsigned i=1;i<sync_character_count;i++){
        uint32_t actor=sync_characters[i],identity=wrath_online_fighter_identity(actor);unsigned j=i;
        while(j){uint32_t previous=sync_characters[j-1],other=wrath_online_fighter_identity(previous);
            if(other<identity||(other==identity&&MEM32(previous)<=MEM32(actor)))break;
            sync_characters[j]=previous;j--;
        }
        sync_characters[j]=actor;
    }

}
