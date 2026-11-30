/* Logical unit state does not restore native render/script resources. Keep
 * explicit hide and animation locks authoritative, but leave camera culling
 * local. Waking once on resurrection also covers an unchanged idle action. */
static uint32_t online_board_visual_unit[128],online_board_bound_retry[128];
static uint8_t online_board_visual_alive[128],online_board_visual_bound[128],online_board_visual_visible[128];
static uint32_t online_board_bind_script[128];
static int wrath_board_script_playing(uint32_t script){
    if(!guest_object(script))return 0;
    extern void sub_001916C0(void);OnlineGuest saved=online_guest_save();g_esp-=1024;g_ecx=script;PUSH32(g_esp,0);sub_001916C0();int playing=(g_eax&255)!=0;online_guest_restore(&saved);return playing;
}
static int online_board_unit_named(uint32_t unit,const char *name){
    uint32_t text=MEM32(unit+0x288);return guest_object(text)&&strstr((const char *)XBOX_PTR(text),name)!=NULL;
}
static uint32_t wrath_test_unit_visuals(uint32_t units,unsigned count){
    const char *test=getenv("WRATH_TEST_UNIT_VISUALS"),*slot=getenv("WRATH_NET_SLOT");
    extern uint32_t wrath_netlab_frame(void);if(!test||!slot||!atoi(slot)||wrath_netlab_frame()!=651)return 0;
    for(unsigned i=0;i<count;i++){
        uint32_t unit=MEM32(units+i*4);if(!online_board_unit_named(unit,"FireGian"))continue;
        if(!strcmp(test,"resurrect")){
            wrath_board_model_hidden(unit,1);MEM8(unit+0x1D2)=0;MEM8(unit+0x1D0)=1;MEM8(unit+0x4DD)=1;
        }else if(MEM8(unit+0x4DE)){
            extern void sub_0028C5F0(void);unsigned moves=MEM32(unit+0x500);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;PUSH32(g_esp,0);sub_0028C5F0();online_guest_restore(&saved);MEM8(unit+0x4DE)=1;MEM32(unit+0x500)=moves;MEM32(unit+0x4BC)=0;wrath_board_model_hidden(unit,0);MEM8(unit+0x1D2)=1;
        }else continue;
        fprintf(stderr,"[UNIT VISUAL TEST] injected %s presentation drift kind=%u\n",test,MEM32(unit+0x51C));return unit;
    }
    fprintf(stderr,"[UNIT VISUAL TEST] target not found\n");ExitProcess(83);return 0;
}
static void wrath_board_restore_visuals(uint32_t unit,int wake,unsigned index){
    extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame();
    uint32_t model=MEM32(unit+0x334);int alive=MEM8(unit+0x4DA)&&guest_object(MEM32(unit+0x228));
    if(wake&&alive&&!MEM8(unit+0x1D0)&&guest_object(model)){
        wrath_board_model_hidden(unit,0);MEM8(unit+0x1D2)=1;
        fprintf(stderr,"[BOARD VISUAL] woke restored creature mesh kind=%u\n",MEM32(unit+0x51C));
    }
    if(online_host_paused)return;
    int bound=MEM8(unit+0x4DE);
    if(!bound&&!online_board_visual_bound[index])return;
    int was_bound=online_board_visual_unit[index]==unit&&online_board_visual_bound[index];
    int was_visible=online_board_visual_unit[index]==unit&&online_board_visual_visible[index];
    online_board_visual_bound[index]=(uint8_t)bound;
    int visible=alive&&!MEM8(unit+0x1D0)&&!MEM8(unit+0x4E0)&&guest_object(model)&&!MEM8(model+0x1C5);
    online_board_visual_visible[index]=(uint8_t)visible;
    uint32_t effect=MEM32(unit+0x4BC);int reacquired=0;
    if(!guest_object(effect)&&bound&&visible){
        /* Reacquire IDS_FX_BIND through the same local property/script factory
         * used by native creature construction. Never adopt a peer pointer. */
        extern void sub_0011CDF0(void),sub_0011CEB0(void);OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-2048;
        g_esp=scratch;PUSH32(g_esp,0x53E41C);PUSH32(g_esp,unit);PUSH32(g_esp,0);sub_0011CDF0();
        if(guest_object(g_eax)){g_ecx=g_eax;PUSH32(g_esp,0);sub_0011CEB0();if(guest_object(g_eax))MEM32(unit+0x4BC)=g_eax;}
        online_guest_restore(&saved);effect=MEM32(unit+0x4BC);reacquired=guest_object(effect);
    }
    if(!guest_object(effect))return;
    int playing=wrath_board_script_playing(effect);
    int changed=reacquired||!was_bound||!was_visible||online_board_bind_script[index]!=effect;
    online_board_bind_script[index]=effect;
    if(bound&&visible&&(changed||!playing)&&(!online_board_bound_retry[index]||changed||frame-online_board_bound_retry[index]>=30)){
        /* Native Bind starts the local effect but also derives movement points.
         * Preserve the already adopted host value across that visual repair. */
        extern void sub_00290C70(void);unsigned moves=MEM32(unit+0x500);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;PUSH32(g_esp,0);sub_00290C70();online_guest_restore(&saved);MEM32(unit+0x500)=moves;
        online_board_bound_retry[index]=frame;fprintf(stderr,"[BOARD VISUAL] restored bound effect kind=%u\n",MEM32(unit+0x51C));
    }else if(!bound&&playing){
        extern void sub_0028C5F0(void);unsigned moves=MEM32(unit+0x500);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;PUSH32(g_esp,0);sub_0028C5F0();online_guest_restore(&saved);MEM32(unit+0x500)=moves;online_board_bound_retry[index]=0;
    }else if(playing||!bound)online_board_bound_retry[index]=0;
}
