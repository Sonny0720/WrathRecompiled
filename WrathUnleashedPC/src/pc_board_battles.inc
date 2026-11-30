/* Occupancy/pose snapshots cannot recreate battle-entry script callbacks.
 * Queue the host's committed pair and start the native sequence once on every
 * peer at the common board boundary, including AI-initiated battles. */
static SRWLOCK online_battle_lock=SRWLOCK_INIT;
static uint32_t online_battles[16][2],online_battle_count;
static unsigned online_battle_index(uint32_t manager,uint32_t unit){
    unsigned count=MEM32(manager+0x2F8);uint32_t list=MEM32(manager+0x2FC);
    if(count<=128&&guest_object(list))for(unsigned i=0;i<count;i++)if(MEM32(list+i*4)==unit)return i;
    return 128;
}
void sub_00277FD0(void){
    extern void original_board_battle_entry(void);extern int wrath_netlab_enabled(void);
    if(!wrath_netlab_enabled()||!getenv("WRATH_NET_PLAYERS")){original_board_battle_entry();return;}
    /* The synchronized summon script owns this temporary elemental. It is
     * embedded in the spell object and has no permanent board roster index. */
    if(MEM32(g_esp)==0x002D71C8u){
        original_board_battle_entry();
        fprintf(stderr,"[BOARD BATTLE] native elemental entry\n");
        return;
    }
    const char *slot=getenv("WRATH_NET_SLOT");
    if(!slot||!atoi(slot)){
        uint32_t manager=g_ecx;
        unsigned a=guest_object(manager)?online_battle_index(manager,MEM32(g_esp+4)):128;
        unsigned b=guest_object(manager)?online_battle_index(manager,MEM32(g_esp+8)):128;
        if(a>=128||b>=128||a==b){fprintf(stderr,"[BOARD BATTLE] invalid committed pair\n");ExitProcess(81);}
        AcquireSRWLockExclusive(&online_battle_lock);
        unsigned duplicate=0;for(unsigned i=0;i<online_battle_count;i++)if(online_battles[i][0]==a&&online_battles[i][1]==b)duplicate=1;
        if(!duplicate){if(online_battle_count==16){ReleaseSRWLockExclusive(&online_battle_lock);fprintf(stderr,"[BOARD BATTLE] entry queue overflow\n");ExitProcess(81);}
            online_battles[online_battle_count][0]=a;online_battles[online_battle_count++][1]=b;}
        ReleaseSRWLockExclusive(&online_battle_lock);
    }
    g_esp+=12;
}
static void wrath_online_board_battles(void){
    extern int wrath_netlab_board_battle_batch(uint32_t *,uint32_t *);extern void original_board_battle_entry(void);extern uint32_t wrath_netlab_frame(void);
    uint32_t pairs[16][2]={{0}},count;
    AcquireSRWLockExclusive(&online_battle_lock);count=online_battle_count;memcpy(pairs,online_battles,count*sizeof pairs[0]);online_battle_count=0;ReleaseSRWLockExclusive(&online_battle_lock);
    if(!wrath_netlab_board_battle_batch(&count,&pairs[0][0]))return;
    uint32_t manager=MEM32(0x5B3AC8),units=guest_object(manager)?MEM32(manager+0x2FC):0;
    unsigned units_count=guest_object(manager)?MEM32(manager+0x2F8):0;
    for(unsigned i=0;i<count;i++){
        unsigned ai=pairs[i][0],bi=pairs[i][1];
        if(!guest_object(units)||ai>=units_count||bi>=units_count){fprintf(stderr,"[BOARD BATTLE] missing committed unit\n");ExitProcess(81);}
        uint32_t a=MEM32(units+ai*4),b=MEM32(units+bi*4);
        if(!guest_object(a)||!guest_object(b)){fprintf(stderr,"[BOARD BATTLE] missing local actor\n");ExitProcess(81);}
        OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=manager;
        PUSH32(g_esp,b);PUSH32(g_esp,a);PUSH32(g_esp,0);original_board_battle_entry();online_guest_restore(&saved);
        fprintf(stderr,"[BOARD BATTLE] shared entry frame=%u pair=%u,%u entry=%u,%u action=%u,%u opponent=%u,%u\n",wrath_netlab_frame(),ai,bi,MEM8(a+0x27C),MEM8(b+0x27C),MEM32(a+0x630),MEM32(b+0x630),MEM32(a+0x280)==b,MEM32(b+0x280)==a);
    }
}
