/* Teleport/script callbacks are asynchronous: only the frame-end phase may
 * exchange their confirmations. The host queues IDs, never guest pointers. */
static SRWLOCK online_board_move_lock=SRWLOCK_INIT;
static __declspec(thread) unsigned online_board_teleport_call;
static uint32_t online_board_move_queue[128][2],online_board_move_count;
static int wrath_board_move_valid(uint32_t manager,uint32_t unit,uint32_t target){
    uint32_t map=guest_object(manager)?MEM32(manager+0x2A4):0;
    uint32_t base=guest_object(map)?MEM32(map+0x134):0,count=guest_object(map)?MEM32(map+0x114):0;
    return guest_object(unit)&&guest_object(base)&&guest_object(MEM32(unit+0x228))&&target>=base&&
        (target-base)%0x70==0&&(target-base)/0x70<count&&!MEM8(target);
}
void sub_00278350(void){
    extern void original_board_move(void);extern uint32_t wrath_netlab_frame(void);extern int wrath_netlab_enabled(void);
    uint32_t manager=g_ecx,unit=MEM32(g_esp+4),target=MEM32(g_esp+8);
    /* Reject invalid tiles before the retail routine clears old occupancy. */
    if(!wrath_board_move_valid(manager,unit,target)){
        fprintf(stderr,"[BOARD MOVE] rejected missing tile at frame %u\n",wrath_netlab_frame());g_esp+=12;return;
    }
    if(wrath_netlab_enabled()&&getenv("WRATH_NET_PLAYERS")){
        const char *slot=getenv("WRATH_NET_SLOT");
        if(!slot||!atoi(slot)){
            uint32_t map=MEM32(manager+0x2A4),base=MEM32(map+0x134),count=MEM32(manager+0x2F8),units=MEM32(manager+0x2FC),index=128;
            if(guest_object(units)&&count<=128)for(unsigned i=0;i<count;i++)if(MEM32(units+i*4)==unit){index=i;break;}
            if(index<128&&(online_board_teleport_call||MEM32(unit+0x228)!=target)){
                uint32_t hex=(target-base)/0x70 | (online_board_teleport_call?0x10000u:0);
                AcquireSRWLockExclusive(&online_board_move_lock);
                unsigned duplicate=0;for(unsigned i=0;i<online_board_move_count;i++)if(online_board_move_queue[i][0]==index&&online_board_move_queue[i][1]==hex)duplicate=1;
                if(!duplicate){
                    if(online_board_move_count>=128){ReleaseSRWLockExclusive(&online_board_move_lock);fprintf(stderr,"[BOARD MOVE] confirmation queue overflow\n");ExitProcess(81);}
                    online_board_move_queue[online_board_move_count][0]=index;online_board_move_queue[online_board_move_count++][1]=hex;
                }
                ReleaseSRWLockExclusive(&online_board_move_lock);
            }
        }
        /* The host's batch applies even when no local callback has fired yet. */
        g_esp+=12;return;
    }
    original_board_move();
}
/* Keep retail arrival order: move first, then restore visibility and apply
 * tile/temple effects. Running the latter before a deferred move applies them
 * to the departure tile, independently on each peer. */
int wrath_online_teleport_commit(uint32_t script){
    extern int wrath_netlab_enabled(void);
    if(!wrath_netlab_enabled()||!getenv("WRATH_NET_PLAYERS"))return 0;
    OnlineGuest saved=online_guest_save();g_esp-=2048;
    PUSH32(g_esp,MEM32(script+0x3C));PUSH32(g_esp,MEM32(script+0x48));PUSH32(g_esp,0);g_ecx=MEM32(0x5B3AC8);
    online_board_teleport_call=1;sub_00278350();online_board_teleport_call=0;online_guest_restore(&saved);return 1;
}
static void wrath_online_board_moves(void){
    extern int wrath_netlab_board_move_batch(uint32_t *,uint32_t *);extern void original_board_move(void);extern uint32_t wrath_netlab_frame(void);
    uint32_t moves[128][2]={{0}},count;
    AcquireSRWLockExclusive(&online_board_move_lock);count=online_board_move_count;memcpy(moves,online_board_move_queue,count*sizeof moves[0]);online_board_move_count=0;ReleaseSRWLockExclusive(&online_board_move_lock);
    if(!wrath_netlab_board_move_batch(&count,&moves[0][0]))return;
    uint32_t manager=MEM32(0x5B3AC8),map=guest_object(manager)?MEM32(manager+0x2A4):0;
    if(!guest_object(map))return;
    uint32_t base=MEM32(map+0x134),hexes=MEM32(map+0x114),unit_count=MEM32(manager+0x2F8),units=MEM32(manager+0x2FC);
    for(unsigned i=0;i<count;i++){
        uint32_t index=moves[i][0],hex=moves[i][1]&255u,teleport=moves[i][1]&0x10000u,unit=index<unit_count&&guest_object(units)?MEM32(units+index*4):0,target=base+hex*0x70;
        if(hex>=hexes||!wrath_board_move_valid(manager,unit,target)){fprintf(stderr,"[BOARD MOVE] invalid authoritative confirmation frame=%u unit=%u hex=%u\n",wrath_netlab_frame(),index,hex);ExitProcess(81);}
        fprintf(stderr,"[BOARD MOVE] frame=%u unit=%u from=%u to=%u (shared boundary)\n",wrath_netlab_frame(),index,MEM8(MEM32(unit+0x228)+0x18),hex);
        OnlineGuest saved=online_guest_save();g_esp-=2048;PUSH32(g_esp,target);PUSH32(g_esp,unit);PUSH32(g_esp,0);g_ecx=manager;original_board_move();
        if(teleport){
            extern void sub_0028CB40(void),sub_0028C200(void);
            PUSH32(g_esp,0x3F800000);PUSH32(g_esp,0);PUSH32(g_esp,0);g_ecx=unit;sub_0028CB40();
            PUSH32(g_esp,0);g_ecx=unit;sub_0028C200();
            fprintf(stderr,"[BOARD TELEPORT] arrival effects committed frame=%u unit=%u hex=%u\n",wrath_netlab_frame(),index,hex);
        }
        online_guest_restore(&saved);
    }
}

/* A late local completion can observe the already-applied host arrival.
 * The arriving creature is not an enemy occupying the destination. */
uint32_t wrath_online_teleport_occupant(uint32_t script,uint32_t occupant){
    extern int wrath_netlab_enabled(void);
    if(wrath_netlab_enabled()&&getenv("WRATH_NET_PLAYERS")&&occupant==MEM32(script+0x48))return 0;
    return occupant;
}
