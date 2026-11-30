/* The selector depth alone cannot recover a client that missed Cast. Rebuild
 * only the two native Move/Cast list classes, using local strings/resources and
 * a roster index instead of a host pointer. Opening these lists has no spell,
 * mana or turn side effects; never invoke their selection callbacks here. */
static unsigned online_popup_kind(uint32_t w){
    if(!guest_object(w))return 0;
    return MEM32(w)==0x549F40?1:MEM32(w)==0x549FA0?2:0;
}
static void wrath_online_board_popups_capture(uint32_t *state,uint32_t hud,uint32_t manager){
    unsigned depth=guest_object(hud)&&MEM32(hud)==0x549260?MEM32(hud+0x4C8):0;
    uint32_t stack=guest_object(hud)?MEM32(hud+0x4CC):0;
    unsigned units=guest_object(manager)?MEM32(manager+0x2F8):0;
    uint32_t roster=guest_object(manager)?MEM32(manager+0x2FC):0;
    if(depth&&depth<=2&&guest_object(stack)&&units<=128&&guest_object(roster)){
        state[0]=depth;
        for(unsigned i=0;i<depth;i++){
            uint32_t w=MEM32(stack+i*4),*r=state+1+i*40;unsigned kind=online_popup_kind(w),unit=128;
            if(kind)for(unsigned j=0;j<units;j++)if(MEM32(roster+j*4)==MEM32(w+0x5F0)){unit=j;break;}
            if(!kind||unit==128||MEM32(w+0xE8)>8){state[0]=0;break;}
            r[0]=kind;r[1]=unit;
            for(unsigned j=0;j<22;j++)r[2+j]=MEM32(w+4+j*4);
            r[24]=MEM32(w+0xE4);r[25]=MEM32(w+0xE8);r[26]=MEM32(w+0xEC);
            for(unsigned j=0;j<r[25];j++)r[27+j]=MEM8(w+0xF0+j*0x28);
        }
    }
}
static void wrath_online_board_popups_apply(uint32_t *state,uint32_t hud,uint32_t manager,int authoritative){
    unsigned depth=guest_object(hud)&&MEM32(hud)==0x549260?MEM32(hud+0x4C8):0;
    uint32_t stack=guest_object(hud)?MEM32(hud+0x4CC):0;
    unsigned units=guest_object(manager)?MEM32(manager+0x2F8):0;
    uint32_t roster=guest_object(manager)?MEM32(manager+0x2FC):0;
    /* Owned regression: reproduce a lost submenu after native Cast creation. */
    if(getenv("WRATH_TEST_CAST_MENU_DRIFT")){
        const char *slot=getenv("WRATH_NET_SLOT");static int injected;
        if(slot&&atoi(slot)&&!injected&&depth==2&&online_popup_kind(MEM32(stack+4))==2){
            extern void sub_002CCB90(void);OnlineGuest saved=online_guest_save();
            g_esp-=4096;g_ecx=hud;PUSH32(g_esp,0);sub_002CCB90();online_guest_restore(&saved);
            injected=1;fprintf(stderr,"[BOARD MENU TEST] removed client spell submenu\n");
        }
    }
    if(!authoritative||!state[0]||state[0]>2||!guest_object(hud)||MEM32(hud)!=0x549260)return;
    if(getenv("WRATH_TEST_LEGACY_BOARD_POPUPS"))return;
    extern void sub_002CCB90(void),sub_002CD2A0(void),sub_002D44F0(void),sub_002D45A0(void);
    OnlineGuest saved=online_guest_save();uint32_t scratch=saved.r[3]-4096;
    for(unsigned i=0;i<state[0];i++){
        uint32_t *r=state+1+i*40;
        if(r[0]<1||r[0]>2||r[1]>=units||r[25]>8)break;
        stack=MEM32(hud+0x4CC);depth=MEM32(hud+0x4C8);
        uint32_t w=depth>i&&guest_object(stack)?MEM32(stack+i*4):0;
        uint32_t unit=MEM32(roster+r[1]*4);
        if(!guest_object(unit))break;
        if(online_popup_kind(w)!=r[0]||MEM32(w+0x5F0)!=unit){
            if(depth>64)break;
            while(MEM32(hud+0x4C8)>i){g_esp=scratch;g_ecx=hud;PUSH32(g_esp,0);sub_002CCB90();}
            uint32_t allocator=MEM32(0x58958C);
            recomp_func_t allocate=guest_object(allocator)?recomp_lookup(MEM32(allocator+0x4C)):NULL;
            if(!allocate)break;
            g_esp=scratch;PUSH32(g_esp,0x5F8);PUSH32(g_esp,0);allocate();w=g_eax;
            if(!guest_object(w))break;
            g_esp=scratch;g_ecx=w;PUSH32(g_esp,unit);PUSH32(g_esp,0);
            if(r[0]==1)sub_002D44F0();else sub_002D45A0();
            g_esp=scratch;g_ecx=hud;PUSH32(g_esp,w);PUSH32(g_esp,0);sub_002CD2A0();
            fprintf(stderr,"[BOARD MENU] restored native %s list\n",r[0]==1?"action":"spell");
        }
        if(MEM32(w+0xE8)!=r[25]){
            recomp_func_t populate=recomp_lookup(MEM32(MEM32(w)+0x20));
            if(populate){g_esp=scratch;g_ecx=w;PUSH32(g_esp,0);populate();}
        }
        /* Geometry, transition/visibility flags and selection are scalars.
         * Retain the local text allocations and native ownership pointers. */
        for(unsigned j=0;j<22;j++)MEM32(w+4+j*4)=r[2+j];
        if(MEM32(w+0xE8)==r[25]){
            MEM32(w+0xE4)=r[24];MEM32(w+0xEC)=r[26];
            for(unsigned j=0;j<r[25];j++)MEM8(w+0xF0+j*0x28)=(uint8_t)r[27+j];
        }
    }
    online_guest_restore(&saved);
}
