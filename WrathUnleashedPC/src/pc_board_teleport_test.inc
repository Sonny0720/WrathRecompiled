/* Diagnostic-only native teleport completion, deliberately skewed by a tick. */
static void wrath_test_board_teleport(void){
    extern uint32_t wrath_netlab_frame(void);uint32_t frame=wrath_netlab_frame();
    if(!getenv("WRATH_TEST_BOARD_TELEPORT"))return;
    const char *slot=getenv("WRATH_NET_SLOT");unsigned local=slot?(unsigned)atoi(slot):0;
    const char *skew=getenv("WRATH_TEST_TELEPORT_SKEW");
    if(skew&&!strcmp(skew,"host-only")&&local)return;
    unsigned prepare=getenv("WRATH_TEST_TELEPORT_PREPARE")!=NULL;
    if(!(prepare&&frame==290)&&frame!=(local?(skew&&!strcmp(skew,"client-late")?303u:300u):301u))return;
    uint32_t manager=MEM32(0x5B3AC8),map=guest_object(manager)?MEM32(manager+0x2A4):0;
    if(!guest_object(map))return;
    uint32_t base=MEM32(map+0x134),hexes=MEM32(map+0x114),units=MEM32(manager+0x2FC),count=MEM32(manager+0x2F8),unit=0,index=0;
    for(unsigned i=0;i<count&&i<128;i++){uint32_t candidate=MEM32(units+i*4);if(!guest_object(candidate)||MEM32(candidate+0x518)!=0)continue;
        fprintf(stderr,"[TELEPORT TEST] army unit=%u type=%u\n",i,MEM32(candidate+0x51C));
        if(!unit||MEM32(candidate+0x51C)>MEM32(unit+0x51C)){unit=candidate;index=i;}
    }
    if(!unit||!guest_object(base)||!hexes||hexes>256)return;
    if(prepare&&frame==290){
        extern void sub_00290AB0(void),sub_0028CB40(void);
        OnlineGuest saved=online_guest_save();g_esp-=2048;
        g_ecx=unit;PUSH32(g_esp,0);sub_00290AB0();
        PUSH32(g_esp,0x3F800000);PUSH32(g_esp,1);PUSH32(g_esp,0);g_ecx=unit;sub_0028CB40();online_guest_restore(&saved);
        fprintf(stderr,"[TELEPORT TEST] native departure frame=%u slot=%u unit=%u\n",frame,local,index);return;
    }
    uint32_t target=0;
    for(unsigned distance=0;distance<hexes&&!target;distance++)for(unsigned side=0;side<2;side++){
        int id=(int)(hexes/2)+(side?-(int)distance:(int)distance);if(id<0||(unsigned)id>=hexes)continue;
        uint32_t hex=base+id*0x70;if(!MEM8(hex)&&MEM8(hex+4)==255){target=hex;break;}
    }
    const char *fixed_hex=getenv("WRATH_TEST_TELEPORT_HEX");
    if(fixed_hex){unsigned id=(unsigned)atoi(fixed_hex);if(id<hexes&&!MEM8(base+id*0x70))target=base+id*0x70;}
    if(!target)return;
    OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-2048;g_esp=scratch;
    uint32_t script=scratch+512;memset((void *)XBOX_PTR(script),0,0x80);MEM32(script+0x3C)=target;MEM32(script+0x48)=unit;
    fprintf(stderr,"[TELEPORT TEST] callback frame=%u slot=%u unit=%u type=%u from=%u to=%u\n",frame,local,index,MEM32(unit+0x51C),MEM8(MEM32(unit+0x228)+0x18),MEM8(target+0x18));
    unsigned fade_before=MEM8(unit+0x4E0),same_arrival=MEM32(unit+0x228)==target;
    extern void sub_002D7E20(void);g_ecx=script;PUSH32(g_esp,0);sub_002D7E20();online_guest_restore(&saved);
    fprintf(stderr,"[TELEPORT TEST] callback result=%u already_arrived=%u\n",MEM8(script+4),same_arrival);
    if(same_arrival&&!MEM8(script+4)){fprintf(stderr,"[TELEPORT TEST] FAILED: own arrival mistaken for occupied target\n");ExitProcess(81);}
    if(prepare&&MEM8(unit+0x4E0)!=fade_before){fprintf(stderr,"[TELEPORT TEST] FAILED: callback restored visibility before shared arrival\n");ExitProcess(81);}

}
