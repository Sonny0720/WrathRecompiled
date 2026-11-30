/* Board cues, including rejection feedback, follow the authoritative action.
 * Predictive or reconciliation-only client calls must not produce false errors. */
enum { BOARD_SOUND_LIMIT=32, BOARD_SOUND_WORDS=11 };
static uint32_t online_board_sounds[BOARD_SOUND_LIMIT][BOARD_SOUND_WORDS];
static unsigned online_board_sound_count;
static int online_board_sound_known(uint32_t offset){return offset==0x137C||offset==0x1358||
    (offset>=0x191C&&offset<=0x1988&&(offset-0x191C)%0x24==0)||
    (offset>=0x1A3C&&offset<=0x1AA8&&(offset-0x1A3C)%0x24==0);}
void sub_000DA0A0(void){
    extern void original_native_sound_set_play(void);
    const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot)>0;
    uint32_t offset=g_ecx-MEM32(0x5B3AC8),event[BOARD_SOUND_WORDS]={0};
    extern unsigned wrath_netlab_live_players(void);
    int board=slot&&wrath_netlab_live_players()&&MEM32(0x5A9A64)==2&&guest_object(MEM32(0x5B3AC8));
    int replicate=board&&online_board_sound_known(offset);
    int quiet=client&&replicate;
    if(replicate&&!client){
        event[0]=offset;
        for(unsigned i=0;i<6;i++)event[1+i]=MEM32(g_esp+4+i*4);
        uint32_t vector=MEM32(g_esp+28);event[7]=guest_object(vector);
        if(event[7])for(unsigned i=0;i<3;i++)event[8+i]=MEM32(vector+i*4);
    }
    if(getenv("WRATH_TEST_BOARD_SOUND")){
        extern uint32_t wrath_netlab_frame(void);
        uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
        uint32_t turns=guest_object(config)?MEM32(config+0x274):0,manager=MEM32(0x5B3AC8);
        fprintf(stderr,"[BOARD SOUND] frame=%u turn=%u caller=%08X set=%08X quiet=%d\n",wrath_netlab_frame(),guest_object(turns)?MEM32(turns+4):255,MEM32(g_esp),g_ecx-manager,quiet);
    }
    if(quiet){g_eax=0xffffffffu;g_esp+=32;return;} /* TSoundSet::PlaySound: ret 0x1c. */
    original_native_sound_set_play();
    if(replicate&&!client&&g_eax!=0xffffffffu){
        if(online_board_sound_count>=BOARD_SOUND_LIMIT){fprintf(stderr,"[BOARD SOUND] event queue overflow\n");ExitProcess(86);}
        event[1]=g_eax; /* Replay the host's chosen sample, without rolling RNG. */
        memcpy(online_board_sounds[online_board_sound_count++],event,sizeof event);
    }
}
/* Send discrete host-confirmed cues, never guest pointers. */
static void wrath_online_board_sounds(void){
    extern int wrath_netlab_board_sounds(uint32_t *,unsigned *);
    extern void original_native_sound_set_play(void);
    extern uint32_t wrath_netlab_frame(void);
    int client=wrath_netlab_board_sounds(&online_board_sounds[0][0],&online_board_sound_count);
    for(unsigned n=0;n<online_board_sound_count;n++){
        uint32_t *e=online_board_sounds[n],manager=MEM32(0x5B3AC8);
        if(!guest_object(manager)||!online_board_sound_known(e[0])||e[7]>1){fprintf(stderr,"[BOARD SOUND] invalid event\n");ExitProcess(86);}
        if(client){
            OnlineGuest saved=online_guest_save();g_esp-=2048;uint32_t vector=g_esp;
            for(unsigned i=0;i<3;i++)MEM32(vector+i*4)=e[8+i];
            g_esp-=16;PUSH32(g_esp,e[7]?vector:0);
            for(int i=6;i>=1;i--)PUSH32(g_esp,e[i]);
            PUSH32(g_esp,0);g_ecx=manager+e[0];original_native_sound_set_play();
            online_guest_restore(&saved);
        }
        if(getenv("WRATH_TEST_BOARD_SOUND"))fprintf(stderr,"[BOARD SOUND CONFIRMED] frame=%u event=%u set=%08X sample=%u\n",wrath_netlab_frame(),n,e[0],e[1]);
    }
    online_board_sound_count=0;
}
