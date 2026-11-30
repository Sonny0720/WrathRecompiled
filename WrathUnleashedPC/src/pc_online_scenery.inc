/* The mesh break component is embedded in the scenery object. Track its
 * lifetime locally and match stationary props by class and world position. */
enum { SCENERY_LIMIT=4096, SCENERY_BATCH=32, SCENERY_WORDS=18 };
static SRWLOCK scenery_lock=SRWLOCK_INIT;
static __declspec(thread) int scenery_replica;
int wrath_scenery_replica(void){return scenery_replica;}
static uint32_t scenery_props[SCENERY_LIMIT],scenery_count;
static uint32_t scenery_events[SCENERY_BATCH][SCENERY_WORDS],scenery_event_count;
extern void original_scenery_construct(void),original_scenery_destroy(void),original_scenery_break(void);
extern int wrath_netlab_enabled(void),wrath_netlab_authoritative_client(void);
extern uint32_t wrath_netlab_frame(void);

void sub_000EBB60(void){
    uint32_t prop=g_ecx;
    original_scenery_construct();
    if(!getenv("WRATH_NET_PLAYERS")||!wrath_netlab_enabled())return;
    AcquireSRWLockExclusive(&scenery_lock);
    if(scenery_count<SCENERY_LIMIT)scenery_props[scenery_count++]=prop;
    ReleaseSRWLockExclusive(&scenery_lock);
}

void sub_000EBCE0(void){
    if(scenery_count){
        AcquireSRWLockExclusive(&scenery_lock);
        for(unsigned i=0;i<scenery_count;i++)if(scenery_props[i]==g_ecx){
            scenery_props[i]=scenery_props[--scenery_count];break;
        }
        ReleaseSRWLockExclusive(&scenery_lock);
    }
    original_scenery_destroy();
}

static void scenery_key(uint32_t prop,uint32_t *key){
    key[0]=MEM32(prop);
    /* This arena prop can move when hit. Its original placement stays
     * the same on both peers even when the live positions diverge. */
    uint32_t position_offset=key[0]==0x00528438u?0x5A0:0x190;
    for(unsigned i=0;i<3;i++)key[i+1]=MEM32(prop+position_offset+4*i);
}

void sub_00105910(void){
    uint32_t component=g_ecx,hit=MEM32(g_esp+4);
    /* The base mesh handler passes its embedded break component here.
     * Other callers may use a different object layout. */
    if(MEM32(g_esp)!=0x000EB0DFu||!sync_frame_scope||!getenv("WRATH_NET_PLAYERS")){
        original_scenery_break();return;
    }
    if(wrath_netlab_authoritative_client()){original_scenery_break();return;}
    uint32_t row[SCENERY_WORDS],prop=component-0x1D0;
    scenery_key(prop,row);
    memcpy(row+4,(const void *)XBOX_PTR(hit+4),14*4);
    int broken=MEM8(component+0x68);
    original_scenery_break();
    if(!broken&&MEM8(component+0x68)&&scenery_event_count<SCENERY_BATCH)
        memcpy(scenery_events[scenery_event_count++],row,sizeof row);
}

static void wrath_sync_scenery(void){
    extern int wrath_netlab_scenery(uint32_t *,unsigned *,unsigned,unsigned);
    if(getenv("WRATH_TEST_SCENERY_BREAK")&&!wrath_netlab_authoritative_client()&&
       sync_character_count&&wrath_netlab_frame()>=120){
        extern void sub_00105530(void);
        for(unsigned i=0;i<scenery_count;i++){
            uint32_t prop=scenery_props[i];
            if(!MEM8(prop+0x2E5)||!MEM32(prop+0x1D4)||MEM8(prop+0x238))continue;
            OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=prop+0x1D0;
            PUSH32(g_esp,0);sub_00105530();int can_break=(g_eax&255)!=0;
            if(can_break){
                uint32_t hit=saved.r[3]-1800;
                memset((void *)XBOX_PTR(hit),0,60);MEM32(hit)=sync_characters[0];MEMF(hit+0x20)=100;
                g_ecx=prop+0x1D0;PUSH32(g_esp,hit);PUSH32(g_esp,0x000EB0DFu);
                sync_frame_scope=1;scenery_replica=1;sub_00105910();scenery_replica=0;sync_frame_scope=0;
            }
            online_guest_restore(&saved);
            if(can_break){
                uint32_t key[4];scenery_key(prop,key);
                fprintf(stderr,"[SCENERY AUDIT] host %08X:%08X:%08X:%08X break=%u\n",
                        key[0],key[1],key[2],key[3],MEM8(prop+0x238));
                break;
            }
        }
    }
    unsigned count=scenery_event_count;scenery_event_count=0;
    if(!wrath_netlab_scenery(&scenery_events[0][0],&count,SCENERY_BATCH,SCENERY_WORDS))return;
    for(unsigned i=0;i<count;i++){
        const uint32_t *row=scenery_events[i];uint32_t prop=0;
        AcquireSRWLockShared(&scenery_lock);
        for(unsigned j=0;j<scenery_count;j++){
            uint32_t key[4],candidate=scenery_props[j];
            scenery_key(candidate,key);
            if(memcmp(key,row,sizeof key))continue;
            if(prop){prop=0;break;}
            prop=candidate;
        }
        ReleaseSRWLockShared(&scenery_lock);
        if(!prop||!MEM32(prop+0x1D4)||MEM8(prop+0x238))continue;
        /* The first hit word is a guest pointer. Rebuild it locally.
         * The remaining words are the native hit's numeric parameters. */
        OnlineGuest saved=online_guest_save();g_esp-=2048;
        uint32_t hit=g_esp+128;MEM32(hit)=sync_character_count?sync_characters[0]:prop;
        memcpy((void *)XBOX_PTR(hit+4),row+4,14*4);
        g_ecx=prop+0x1D0;PUSH32(g_esp,hit);PUSH32(g_esp,0);
        scenery_replica=1;original_scenery_break();scenery_replica=0;online_guest_restore(&saved);
        if(getenv("WRATH_TEST_SCENERY_BREAK"))fprintf(stderr,"[SCENERY AUDIT] client %08X:%08X:%08X:%08X break=%u\n",row[0],row[1],row[2],row[3],MEM8(prop+0x238));
    }
}
