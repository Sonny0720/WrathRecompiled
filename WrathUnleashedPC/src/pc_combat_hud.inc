/* The arena HUD has its own health target and state machine. Running it
 * before host health arrives can lose the damage edge and its hit flash.
 * Defer its single normal tick, rather than ticking it a second time or
 * replaying damage (which would run death/gameplay callbacks on clients). */
typedef struct {uint32_t object,delta[4];} CombatHudTick;
static CombatHudTick combat_hud_ticks[8];
static unsigned combat_hud_count;
void sub_00266E20(void){
    extern void original_combat_hud_tick(void);
    extern int wrath_netlab_verify(void);
    if(!sync_frame_scope||!wrath_netlab_verify()||!getenv("WRATH_NET_LAB_RECONCILE")){
        original_combat_hud_tick();return;
    }
    uint32_t object=g_ecx,delta=MEM32(g_esp+4);
    if(guest_object(object)&&guest_object(delta)){
        unsigned i=0;while(i<combat_hud_count&&combat_hud_ticks[i].object!=object)i++;
        if(i==combat_hud_count){if(i==8){fprintf(stderr,"[COMBAT HUD] excessive HUD tick count\n");ExitProcess(81);}combat_hud_count++;}
        combat_hud_ticks[i].object=object;
        memcpy(combat_hud_ticks[i].delta,(void *)XBOX_PTR(delta),16);
    }
    if(getenv("WRATH_TEST_COMBAT_HUD_DRIFT")){
        extern uint32_t wrath_netlab_frame(void);extern int wrath_netlab_authoritative_client(void);
        unsigned frame=wrath_netlab_frame();uint32_t actor=MEM32(object+0x224);
        if((frame==350||frame==500||frame==650)&&wrath_netlab_authoritative_client()&&guest_object(actor))MEMF(actor+0x140)=17;
    }
    if(getenv("WRATH_TEST_LEGACY_COMBAT_HUD")){original_combat_hud_tick();return;}
    g_esp+=8;
}
static void wrath_combat_hud_test_damage(void){
    extern uint32_t wrath_netlab_frame(void);
    extern int wrath_netlab_authoritative_client(void);
    if(!getenv("WRATH_TEST_COMBAT_HUD_DRIFT")||!sync_character_count)return;
    unsigned frame=wrath_netlab_frame();
    /* Damage, healing and a second hit after the normal HUD tick would have
     * sampled health. These exercise an authoritative-only damage edge. */
    if(frame!=350&&frame!=500&&frame!=650)return;
    uint32_t actor=sync_characters[0];
    if(!wrath_netlab_authoritative_client()){
        MEMF(actor+0x140)=frame==350?63.0f:frame==500?87.0f:41.0f;
        MEMF(actor+0x144)=125.0f;
    }
    fprintf(stderr,"[COMBAT HUD TEST] frame=%u health=%g max=%g queued=%u\n",frame,(double)MEMF(actor+0x140),(double)MEMF(actor+0x144),combat_hud_count);
}
static void wrath_combat_hud_flush(void){
    extern void original_combat_hud_tick(void);
    extern uint32_t wrath_netlab_frame(void);
    unsigned count=combat_hud_count;combat_hud_count=0;
    for(unsigned i=0;i<count;i++){
        uint32_t object=combat_hud_ticks[i].object;
        if(!guest_object(object)||MEM32(0x5A9A64)!=4)continue;
        OnlineGuest saved=online_guest_save();g_esp-=4096;uint32_t delta=g_esp;
        memcpy((void *)XBOX_PTR(delta),combat_hud_ticks[i].delta,16);
        g_ecx=object;if(!getenv("WRATH_TEST_LEGACY_COMBAT_HUD")){PUSH32(g_esp,delta);PUSH32(g_esp,0);original_combat_hud_tick();}online_guest_restore(&saved);
        if(getenv("WRATH_TEST_COMBAT_HUD_DRIFT")){
            uint32_t actor=MEM32(object+0x224),state=MEM32(object+0x230),items=MEM32(object+0x1D8);
            uint32_t bar=guest_object(items)?MEM32(items+8):0;
            if(guest_object(actor)&&guest_object(bar)){
                fprintf(stderr,"[COMBAT HUD TEST STATE] %u,%u,%08X,%08X,%08X,%08X,%08X,%08X\n",wrath_netlab_frame(),MEM32(actor+0x498),MEM32(actor+0x140),MEM32(actor+0x144),MEM32(bar+0x45C),MEM32(bar+0x460),MEM32(bar+0x464),guest_object(state)?MEM32(state):0);
            }
        }
    }
}
