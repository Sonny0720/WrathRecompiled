/* A spell result snapshot cannot start a cutscene. Relay the native committed
 * cast request too, rebuilding local tile/unit references on each client.
 * Commit once on every peer at the common frame, keeping script timelines
 * aligned and avoiding duplicate effects, mana charges or turn advancement. */
enum {ONLINE_CAST_LIMIT=16,ONLINE_CAST_WORDS=5};
static SRWLOCK online_cast_lock=SRWLOCK_INIT;
static uint32_t online_cast_pending[ONLINE_CAST_LIMIT][ONLINE_CAST_WORDS],online_cast_count;
static __declspec(thread) int online_cast_replaying;
static uint32_t online_cast_authoritative[81];static int online_cast_adopt;
static void online_overlay_cast_started(void);
static void online_spells_received(const uint32_t *state,int adopt){memcpy(online_cast_authoritative,state,sizeof online_cast_authoritative);online_cast_adopt=adopt;}

static unsigned online_cast_unit_index(uint32_t manager,uint32_t unit){
    unsigned count=MEM32(manager+0x2F8);uint32_t list=MEM32(manager+0x2FC);
    if(count<=128&&guest_object(list))for(unsigned i=0;i<count;i++)if(MEM32(list+i*4)==unit)return i;
    return 128;
}
static int online_cast_request(uint32_t effect,uint32_t request,uint32_t *row){
    uint32_t manager=MEM32(0x5B3AC8);
    if(!guest_object(effect)||!guest_object(request)||!guest_object(manager))return 0;
    unsigned spell=MEM32(effect+0x10);if(spell>=8)return 0;
    uint32_t spells=MEM32(manager+0x2A8);
    if(!guest_object(spells)||MEM32(spells+0x1D8+spell*4)!=effect)return 0;
    uint32_t map=MEM32(manager+0x2A4),tile=MEM32(request+4);
    if(!guest_object(map))return 0;
    uint32_t base=MEM32(map+0x134);unsigned hexes=MEM32(map+0x114);
    if(!guest_object(base)||(tile&&(tile<base||(tile-base)%0x70||(tile-base)/0x70>=hexes)))return 0;
    unsigned caster=online_cast_unit_index(manager,MEM32(effect+8));if(caster>=128)return 0;
    row[0]=spell;row[1]=caster;row[2]=tile?(tile-base)/0x70:256;row[3]=MEM32(request+8);row[4]=MEM32(request+12);return 1;
}
static void online_cast_call(void (*native)(void)){
    extern int wrath_netlab_enabled(void);
    uint32_t row[ONLINE_CAST_WORDS],effect=g_ecx,request=MEM32(g_esp+4);
    int capture=!online_cast_replaying&&wrath_netlab_enabled()&&getenv("WRATH_NET_PLAYERS")&&online_cast_request(effect,request,row);
    if(!capture){native();return;}
    const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);
    if(!client){
        AcquireSRWLockExclusive(&online_cast_lock);
        if(online_cast_count>=ONLINE_CAST_LIMIT){ReleaseSRWLockExclusive(&online_cast_lock);fprintf(stderr,"[ONLINE SPELL] cast queue overflow\n");ExitProcess(81);}
        memcpy(online_cast_pending[online_cast_count++],row,sizeof row);
        ReleaseSRWLockExclusive(&online_cast_lock);
    }
    /* Both host and replicas defer the native effect until the common frame
     * boundary. The input caller must not EndCast while that request waits. */
    MEM8(effect+5)=1;g_esp+=8;g_eax=1;

}
#define ONLINE_CAST_WRAPPER(addr) extern void original_online_spell_##addr(void); void sub_##addr(void){online_cast_call(original_online_spell_##addr);}
ONLINE_CAST_WRAPPER(002D7250)
ONLINE_CAST_WRAPPER(002D77D0)
ONLINE_CAST_WRAPPER(002D7900)
ONLINE_CAST_WRAPPER(002D8F70)
ONLINE_CAST_WRAPPER(002D7BE0)
ONLINE_CAST_WRAPPER(002D8060)
ONLINE_CAST_WRAPPER(002D83A0)
ONLINE_CAST_WRAPPER(002D8790)
#undef ONLINE_CAST_WRAPPER
static void online_spells_capture(uint32_t *state){
    AcquireSRWLockExclusive(&online_cast_lock);
    state[0]=online_cast_count;memcpy(state+1,online_cast_pending,online_cast_count*sizeof online_cast_pending[0]);online_cast_count=0;
    ReleaseSRWLockExclusive(&online_cast_lock);
}
static void online_spells_apply(const uint32_t *state,int adopt){
    if(!state[0])return;
    if(state[0]>ONLINE_CAST_LIMIT){fprintf(stderr,"[ONLINE SPELL] invalid cast batch\n");ExitProcess(81);}
    if(adopt&&getenv("WRATH_TEST_LEGACY_SPELL_REPLAY"))return;
    uint32_t manager=MEM32(0x5B3AC8),spell=MEM32(manager+0x2A8),map=MEM32(manager+0x2A4);
    if(!guest_object(spell)||!guest_object(map))return;
    uint32_t roster=MEM32(manager+0x2FC),tiles=MEM32(map+0x134);unsigned units=MEM32(manager+0x2F8),hexes=MEM32(map+0x114);
    if(!guest_object(roster)||!guest_object(tiles))return;
    OnlineGuest saved=online_guest_save();uint32_t scratch=saved.r[3]-4096;online_cast_replaying=1;
    for(unsigned i=0;i<state[0];i++){
        const uint32_t *row=state+1+i*ONLINE_CAST_WORDS;
        if(row[0]>=8||row[1]>=units||(row[2]!=256&&row[2]>=hexes)){fprintf(stderr,"[ONLINE SPELL] invalid caster/target\n");ExitProcess(81);}
        uint32_t caster=MEM32(roster+row[1]*4),effect=MEM32(spell+0x1D8+row[0]*4);
        if(!guest_object(caster)||!guest_object(effect))continue;
        /* Initialize through the retail BeginCast before its commit callback,
         * retaining each peer's own script/model/effect allocations. */
        if(MEM32(spell+0x1D0)!=row[0]||MEM32(effect+8)!=caster){
            extern void sub_002D6950(void);g_esp=scratch;g_ecx=spell;PUSH32(g_esp,row[0]);PUSH32(g_esp,caster);PUSH32(g_esp,0);sub_002D6950();
        }
        uint32_t request=scratch+256;MEM32(request)=manager;MEM32(request+4)=row[2]==256?0:tiles+row[2]*0x70;MEM32(request+8)=row[3];MEM32(request+12)=row[4];
        recomp_func_t commit=recomp_lookup(MEM32(MEM32(effect)+0x30));
        if(commit){
            /* A replica can skip the render tick that normally caches the
             * spell name before EndCast clears the active spell index. */
            MEM32(spell+0x20C)=row[0];
            g_esp=scratch;g_ecx=effect;PUSH32(g_esp,request);PUSH32(g_esp,0);commit();fprintf(stderr,"[ONLINE SPELL] shared native cast spell=%u caster=%u tile=%u active=%u script=%u camera=%u\n",row[0],row[1],row[2],MEM8(effect+5),guest_object(MEM32(effect+0x14)),MEM32(0x57FF7C));}
    }
    online_cast_replaying=0;online_guest_restore(&saved);
    if(adopt)online_overlay_cast_started();
}
static void online_spells_frame(void){online_spells_apply(online_cast_authoritative,online_cast_adopt);online_cast_authoritative[0]=0;}

/* Owned fixture: commit through the retail effect callback on the host only.
 * Clients must reconstruct the missing BeginCast and native presentation. */
static void wrath_test_online_spell(void){
    const char *test=getenv("WRATH_TEST_SPELL_KIND"),*slot=getenv("WRATH_NET_SLOT");
    if(!test||!slot)return;
    extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame(),kind=(unsigned)atoi(test);int teleport=kind==4&&getenv("WRATH_TEST_TELEPORT_COMPLETE");if(kind>=8||(frame!=420&&!(kind==3&&(frame==400||frame==650))&&!(teleport&&frame==650)))return;
    uint32_t manager=MEM32(0x5B3AC8),spell=MEM32(manager+0x2A8),roster=MEM32(manager+0x2FC);
    unsigned owner=getenv("WRATH_TEST_SPELL_OWNER")?(unsigned)atoi(getenv("WRATH_TEST_SPELL_OWNER")):0;
    uint32_t config=MEM32(MEM32(0x5A5FF0)+0x50),turns=MEM32(config+0x274);if(owner<4&&guest_object(turns))MEM32(turns+4)=owner;
    unsigned n=MEM32(manager+0x2F8);uint32_t caster=0,target=0;
    for(unsigned i=0;i<n;i++){uint32_t u=MEM32(roster+i*4);if(MEM32(u+0x518)==owner&&MEM8(u+0x4DA)){caster=u;break;}}
    for(unsigned i=0;i<n;i++){uint32_t u=MEM32(roster+i*4);if(u!=caster&&((kind<=2)?MEM32(u+0x518)!=owner:MEM32(u+0x518)==owner)&&(!getenv("WRATH_TEST_SPELL_TARGET_NAME")||online_board_unit_named(u,getenv("WRATH_TEST_SPELL_TARGET_NAME")))){target=u;break;}}
    if(!caster||!target){fprintf(stderr,"[SPELL TEST] missing fixture caster/target\n");ExitProcess(83);}
    if(kind==3&&frame==400){
        MEM8(target+0x4DA)=0;MEM32(target+0x504)=0;uint32_t tile=MEM32(target+0x228);if(guest_object(tile))MEM8(tile+4)=255;return;
    }
    if(atoi(slot)&&!getenv("WRATH_TEST_SPELL_ALL_PEERS"))return;
    OnlineGuest saved=online_guest_save();uint32_t scratch=saved.r[3]-4096;
    extern void sub_002D6950(void);g_esp=scratch;g_ecx=spell;PUSH32(g_esp,kind);PUSH32(g_esp,caster);PUSH32(g_esp,0);if((kind!=3&&!teleport)||frame==420)sub_002D6950();
    uint32_t effect=MEM32(spell+0x1D8+kind*4),request=scratch+256;
    MEM32(request)=manager;MEM32(request+4)=kind==3&&frame==420?0:MEM32(target+0x228);MEM32(request+8)=255;MEM32(request+12)=kind==3&&frame==420?MEM32(target+0x51C):0xffffffffu;
    if(teleport){
        /* Validate both source and empty destination through retail target rules. */
        extern void sub_002D9680(void);uint32_t map=MEM32(manager+0x2A4),base=MEM32(map+0x134),query=scratch+512;
        unsigned count=MEM32(map+0x114);int found=0;
        memset((void *)XBOX_PTR(query),0,32);MEM32(query)=4;
        for(unsigned i=0;i<count;i++){
            uint32_t tile=base+i*0x70;if(MEM8(tile)||(frame==650&&MEM8(tile+4)!=255))continue;
            MEM32(query+8)=tile;g_esp=scratch;g_ecx=effect;PUSH32(g_esp,query);PUSH32(g_esp,0);sub_002D9680();
            if(g_eax==3){MEM32(request+4)=tile;found=1;break;}
        }
        if(!found){fprintf(stderr,"[TELEPORT SELECT TEST] no valid native target\n");ExitProcess(83);}
        fprintf(stderr,"[TELEPORT SELECT TEST] phase=%u tile=%u native_valid=1\n",MEM32(effect+0x4C),MEM8(MEM32(request+4)+0x18));
    }
    recomp_func_t commit=recomp_lookup(MEM32(MEM32(effect)+0x30));
    if(commit){g_esp=scratch;g_ecx=effect;PUSH32(g_esp,request);PUSH32(g_esp,0);commit();}
    online_guest_restore(&saved);
}
