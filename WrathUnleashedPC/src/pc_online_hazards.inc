/* Census the live arena registry, including temporarily inactive hazards.
 * Optional Tick callbacks are not object lifetimes. Static map object IDs,
 * not callback order or guest pointers, identify matching arena objects. */
#define ONLINE_HAZARD_LIMIT 64u
#define ONLINE_HAZARD_WORDS 28u
static const unsigned online_crystal_fields[]={0x520,0x524,0x52C,0x538,0x544,0x548,0x54C};
static uint32_t online_hazards[ONLINE_HAZARD_LIMIT],online_hazard_count;
static uint32_t online_hazard_test_object,online_hazard_test_identity;
/* Lava projectiles are transient. Their allocation IDs are local to each PC;
 * pair them by birth order within their class, never with static map IDs. */
static int online_hazard_type(uint32_t type){return type==0x52F020||type==0x52B128||type==0x52A740||type==0x529468;}
static void online_hazard_tick_record(uint32_t object){(void)object;}
static void online_hazard_census(void){
    online_hazard_count=0;
    if(MEM32(0x5A9A64)!=4)return;
    uint32_t game=MEM32(0x5A2C20),registry=guest_object(game)?MEM32(game+0x54):0;
    if(!guest_object(registry))return;
    /* TGO::List_GetAllObjects (0xBB850) copies this native TArray. */
    unsigned count=MEM32(registry+0x274);uint32_t list=MEM32(registry+0x278);
    if(count>32768||(count&&!combat_span(list,count*4)))combat_pose_error("invalid arena object registry");
    for(unsigned i=0;i<count;i++){
        uint32_t object=MEM32(list+i*4);
        if(!guest_object(object)||!online_hazard_type(MEM32(object)))continue;
        if(online_hazard_count==ONLINE_HAZARD_LIMIT)combat_pose_error("too many arena hazards");
        unsigned j=online_hazard_count++;
        while(j&&MEM32(online_hazards[j-1]+4)>MEM32(object+4)){online_hazards[j]=online_hazards[j-1];j--;}
        online_hazards[j]=object;
    }
}
static void wrath_whirlwind_tick(void){extern void sub_00261CF0(void);uint32_t object=g_ecx;sub_00261CF0();online_hazard_tick_record(object);}
static void wrath_mana_mass_tick(void){extern void sub_0025B830(void);uint32_t object=g_ecx;sub_0025B830();online_hazard_tick_record(object);}
static unsigned online_hazards_pack(uint32_t *out,unsigned capacity){
    online_hazard_census();
    if(getenv("WRATH_TEST_LAVA_IDENTITY")&&wrath_netlab_authoritative_client()){
        unsigned frame=wrath_netlab_frame();
        if(frame==350||frame==351)for(unsigned i=0;i<online_hazard_count;i++)if(MEM32(online_hazards[i])==0x529468){
            if(frame==350){
                online_hazard_test_object=online_hazards[i];online_hazard_test_identity=MEM32(online_hazard_test_object+4);
                MEM32(online_hazard_test_object+4)^=0x40000000u;online_hazard_census();
                fprintf(stderr,"[LAVA ID TEST] changed client allocation ID and census order\n");
            }else{
                memmove(online_hazards+i,online_hazards+i+1,(online_hazard_count-i-1)*sizeof *online_hazards);online_hazard_count--;
                fprintf(stderr,"[LAVA ID TEST] omitted client projectile for one frame\n");
            }
            break;
        }
    }
    if(getenv("WRATH_TEST_HAZARD_LIFECYCLE")){
        extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame();
        const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);
        if(online_hazard_count&&(frame==350||frame==450)){
            uint32_t object=online_hazards[0];
            /* Keep this fixture on a mana mass/whirlwind after adding crystals
             * to the shared census, so it still exercises activation effects. */
            for(unsigned i=0;i<online_hazard_count;i++)if(MEM32(online_hazards[i])==0x52B128||MEM32(online_hazards[i])==0x52F020){object=online_hazards[i];break;}
            OnlineGuest saved=online_guest_save();
            extern void sub_000DDA70(void),sub_000DDAD0(void);
            g_esp-=2048;g_ecx=object;PUSH32(g_esp,0);
            if((frame==350)!=client)sub_000DDA70();else sub_000DDAD0();online_guest_restore(&saved);
            if(client&&MEM32(object)==0x52B128){MEMF(object+0x690)+=9;MEMF(object+0x190)+=123;}
            if(!client&&frame==450&&MEM32(object)==0x52B128){MEMF(object+0x690)=-1;MEM32(object+0x698)=1;}
            fprintf(stderr,"[HAZARD LIFECYCLE TEST] frame=%u client=%d id=%08X ghost=%u count=%u\n",frame,client,MEM32(object+4),MEM8(object+0x12E),online_hazard_count);
        }
    }
    if(getenv("WRATH_TEST_CRYSTAL_DRIFT")){
        extern int wrath_netlab_authoritative_client(void);
        extern uint32_t wrath_netlab_frame(void);
        if(wrath_netlab_authoritative_client()&&wrath_netlab_frame()==600)
            for(unsigned i=0;i<online_hazard_count;i++)if(MEM32(online_hazards[i])==0x52A740){
                MEMF(online_hazards[i]+0x54C)+=7;
                fprintf(stderr,"[CRYSTAL TEST] injected charge drift id=%08X\n",MEM32(online_hazards[i]+4));
            }
    }
    unsigned words=1+online_hazard_count*ONLINE_HAZARD_WORDS;
    if(words>capacity)combat_pose_error("missing hazard packet capacity");
    out[0]=online_hazard_count;
    unsigned lava_ordinal=0;
    for(unsigned i=0;i<online_hazard_count;i++){
        uint32_t object=online_hazards[i],*row=out+1+i*ONLINE_HAZARD_WORDS;
        row[0]=MEM32(object);row[13]=row[0]==0x529468?lava_ordinal++:MEM32(object+4);
        row[14]=MEM8(object+0x12E);
        uint32_t visual=MEM32(object+0x1A0);row[15]=guest_object(visual)?MEM8(visual+0x10):0;
        memset(row+16,0,(ONLINE_HAZARD_WORDS-16)*4);
        if(row[0]==0x52B128){row[16]=MEM32(object+0x690);row[17]=MEM32(object+0x698);row[18]=MEM8(object+0x694);}
        if(row[0]==0x52A740){
            for(unsigned j=0;j<7;j++)row[19+j]=MEM32(object+online_crystal_fields[j]);
            row[26]=MEM8(object+0x540);row[27]=MEM8(object+0x541);
        }
        for(unsigned j=0;j<12;j++)row[j+1]=MEM32(object+0x160+combat_matrix_offsets[j]);
    }
    return words;
}
static unsigned online_hazards_adopt(const uint32_t *in,unsigned words,int client){
    if(!words||in[0]>ONLINE_HAZARD_LIMIT||1+in[0]*ONLINE_HAZARD_WORDS>words)combat_pose_error("invalid hazard packet");
    /* Result teardown may retire objects before the peer finishes its result UI. */
    extern int wrath_netlab_combat_result(void);
    unsigned host_static=0,local_static=0;
    for(unsigned i=0;i<in[0];i++)host_static+=in[1+i*ONLINE_HAZARD_WORDS]!=0x529468;
    for(unsigned i=0;i<online_hazard_count;i++)local_static+=MEM32(online_hazards[i])!=0x529468;
    if(host_static!=local_static&&!wrath_netlab_combat_result())combat_pose_error("arena hazard membership mismatch");
    uint64_t used=0;
    for(unsigned i=0;i<in[0];i++){
        const uint32_t *row=in+1+i*ONLINE_HAZARD_WORDS;
        if(!online_hazard_type(row[0]))combat_pose_error("unknown hazard type");
        for(unsigned j=1;j<=12;j++)combat_pose_float(row[j],0,j);
        uint32_t object=0;unsigned ordinal=0;
        if(row[0]==0x529468&&row[13]>=ONLINE_HAZARD_LIMIT)combat_pose_error("invalid lava projectile ordinal");
        for(unsigned j=0;j<online_hazard_count;j++){
            uint32_t candidate=online_hazards[j];if(MEM32(candidate)!=row[0])continue;
            unsigned key=row[0]==0x529468?ordinal++:MEM32(candidate+4);
            if(key==row[13]){
                if(used&((uint64_t)1<<j))combat_pose_error("duplicate hazard identity");
                used|=(uint64_t)1<<j;object=candidate;break;
            }
        }
        if(!object){
            /* A projectile can expire or spawn during native collision handling
             * before its peer. Do not terminate a match for that local lifetime
             * difference; the next census can pair its replacement. */
            if(row[0]==0x529468||wrath_netlab_combat_result()){
                if(getenv("WRATH_TEST_LAVA_IDENTITY"))fprintf(stderr,"[LAVA ID TEST] tolerated local lifetime difference frame=%u\n",wrath_netlab_frame());
                continue;
            }
            fprintf(stderr,"[ARENA IDENTITY] frame=%u type=%08X host-id=%08X local-count=%u\n",wrath_netlab_frame(),row[0],row[13],online_hazard_count);
            combat_pose_error("hazard identity mismatch");
        }
        if(client){
            if(row[14]>1||row[15]>1||row[18]>1)combat_pose_error("invalid hazard flags");
            OnlineGuest saved=online_guest_save();g_esp-=2048;uint32_t matrix=g_esp;
            memcpy((void *)XBOX_PTR(matrix),(void *)XBOX_PTR(object+0x160),64);
            for(unsigned j=0;j<12;j++)MEM32(matrix+combat_matrix_offsets[j])=row[j+1];
            recomp_func_t setter=recomp_lookup(MEM32(MEM32(object)+0x1FC));
            if(!setter)combat_pose_error("missing hazard transform setter");
            g_ecx=object;PUSH32(g_esp,matrix);PUSH32(g_esp,0);setter();online_guest_restore(&saved);
            if(MEM8(object+0x12E)!=row[14]){
                extern void sub_000DDA70(void),sub_000DDAD0(void);
                g_esp=saved.r[3]-2048;g_ecx=object;PUSH32(g_esp,0);
                if(row[14])sub_000DDA70();else sub_000DDAD0();online_guest_restore(&saved);
            }
            uint32_t visual=MEM32(object+0x1A0);
            if(guest_object(visual)&&MEM8(visual+0x10)!=row[15]){
                extern void sub_000C0660(void);g_esp=saved.r[3]-2048;g_ecx=visual;
                PUSH32(g_esp,row[15]);PUSH32(g_esp,0);sub_000C0660();online_guest_restore(&saved);
            }
            if(row[0]==0x52A740){
                if(row[26]>1||row[27]>1)combat_pose_error("invalid crystal flags");
                for(unsigned j=0;j<7;j++){combat_pose_float(row[19+j],0,19+j);MEM32(object+online_crystal_fields[j])=row[19+j];}
                MEM8(object+0x540)=(uint8_t)row[26];MEM8(object+0x541)=(uint8_t)row[27];
            }
            if(row[0]==0x52B128){
                combat_pose_float(row[16],0,16);MEM32(object+0x690)=row[16];MEM32(object+0x698)=row[17];MEM8(object+0x694)=(uint8_t)row[18];

            }
        }
        if(getenv("WRATH_HAZARD_AUDIT")){
            extern uint32_t wrath_netlab_frame(void);
            if(wrath_netlab_frame()%120==0||(getenv("WRATH_TEST_LAVA_IDENTITY")&&wrath_netlab_frame()==350)||(getenv("WRATH_TEST_HAZARD_LIFECYCLE")&&(wrath_netlab_frame()==350||wrath_netlab_frame()==450))){
                unsigned matched=1;for(unsigned j=0;j<12;j++)matched&=MEM32(object+0x160+combat_matrix_offsets[j])==row[j+1];
                matched&=MEM8(object+0x12E)==row[14];
                uint32_t visual=MEM32(object+0x1A0);matched&=!guest_object(visual)||MEM8(visual+0x10)==row[15];
                if(row[0]==0x52B128)matched&=MEM32(object+0x690)==row[16]&&MEM32(object+0x698)==row[17]&&MEM8(object+0x694)==row[18];
                if(row[0]==0x52A740){
                    for(unsigned j=0;j<7;j++)matched&=MEM32(object+online_crystal_fields[j])==row[19+j];
                    matched&=MEM8(object+0x540)==row[26]&&MEM8(object+0x541)==row[27];
                }
                if(!matched)combat_pose_error("hazard presentation adoption failed");
                fprintf(stderr,"[ARENA SYNC] frame=%u index=%u type=%08X matched=%u xyz=%08X,%08X,%08X\n",wrath_netlab_frame(),i,row[0],matched,MEM32(object+0x190),MEM32(object+0x194),MEM32(object+0x198));
            }
        }
    }
    if(online_hazard_test_object){
        MEM32(online_hazard_test_object+4)=online_hazard_test_identity;online_hazard_test_object=0;
        fprintf(stderr,"[LAVA ID TEST] allocation mismatch survived and identity restored\n");
    }
    return 1+in[0]*ONLINE_HAZARD_WORDS;
}
