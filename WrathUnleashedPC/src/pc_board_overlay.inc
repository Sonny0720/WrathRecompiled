/* Movement range is rendered from native tile masks and hull fade state.
 * The selector's "visible" bit alone does not describe those resources. */
static const unsigned fields[]={0x24,0x50,0x51,0x52,0x53,0x54,0x55};
static const unsigned overlay_bytes[]={0x46F0,0x46F1,0x46F2,0x47B5,0x47B6,0x47C4};
static const unsigned overlay_words[]={0x46F4,0x478C,0x4790,0x4794,0x47B8,0x47BC,0x47C0,0x47C8,0x47CC,0x47D0,0x47D4,0x47D8};
static uint32_t overlay_tiles[256][ONLINE_TILE_WORDS],overlay_state[20];
static unsigned overlay_count;static int overlay_adopt;
/* Selection outlines have their own triangle-list resource. Tile membership
 * and fade flags do not recreate it on spectator clients. Keep only vertex,
 * index and origin values on the wire; every peer owns its GPU handle. */
/* Native _OutlineInsertSide advances by 0x18 bytes per CPU vertex.
 * The renderer's 0x2C metadata must not be used as the CPU vertex stride. */
enum {OUTLINE_MAX_WORDS=32768,OUTLINE_HEADER=7,OUTLINE_VERTEX_BYTES=24,OUTLINE_VERTEX_WORDS=6,OUTLINE_MAX_VERTICES=4000,OUTLINE_MAX_INDICES=8000};
static SRWLOCK outline_lock=SRWLOCK_INIT;
static uint32_t outline_host[OUTLINE_MAX_WORDS],outline_render[OUTLINE_MAX_WORDS];
static unsigned outline_host_words=OUTLINE_HEADER,outline_render_words;
static uint32_t outline_host_hull,outline_render_hash,outline_upload_hull,outline_upload_hash,outline_upload_handle;
static int outline_upload_valid;
static uint32_t online_outline_hash(const uint32_t *data,unsigned words){
    uint32_t hash=2166136261u;for(unsigned i=0;i<words;i++)hash=(hash^data[i])*16777619u;return hash;
}
void wrath_online_outline_capture(uint32_t hull,unsigned vertices,unsigned indices,uint32_t origin){
    const char *slot=getenv("WRATH_NET_SLOT");if(!slot)return;
    if(atoi(slot)){outline_upload_valid=0;return;}
    if(!guest_object(hull)||vertices>OUTLINE_MAX_VERTICES||indices>OUTLINE_MAX_INDICES||!guest_object(origin)){
        fprintf(stderr,"[ONLINE OUTLINE] invalid native geometry counts %u/%u\n",vertices,indices);ExitProcess(81);
    }
    unsigned words=OUTLINE_HEADER+vertices*OUTLINE_VERTEX_WORDS+(indices+1)/2;
    AcquireSRWLockExclusive(&outline_lock);
    outline_host_hull=hull;outline_host_words=words;outline_host[0]=1;outline_host[1]=vertices;outline_host[2]=indices;
    memcpy(outline_host+3,(void *)XBOX_PTR(origin),16);
    memcpy(outline_host+OUTLINE_HEADER,(void *)XBOX_PTR(hull+0x4A50),vertices*OUTLINE_VERTEX_BYTES);
    if(indices&1)outline_host[words-1]=0;
    memcpy(outline_host+OUTLINE_HEADER+vertices*OUTLINE_VERTEX_WORDS,(void *)XBOX_PTR(hull+0x1C150),indices*2);
    ReleaseSRWLockExclusive(&outline_lock);
}
static void online_outline_upload(uint32_t hull,unsigned vertices,unsigned indices){
    uint32_t manager=MEM32(0x58958C),scene=guest_object(manager)?MEM32(manager+0x38):0;
    uint32_t triangles=guest_object(scene)?MEM32(scene+0x6C):0,vt=guest_object(triangles)?MEM32(triangles):0;
    recomp_func_t upload=guest_object(vt)?recomp_lookup(MEM32(vt+8)):NULL;
    if(!upload){fprintf(stderr,"[ONLINE OUTLINE] missing local triangle-list renderer\n");ExitProcess(81);}
    OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=triangles;
    PUSH32(g_esp,MEM32(hull+0x4788));PUSH32(g_esp,indices);PUSH32(g_esp,hull+0x1C150);
    PUSH32(g_esp,vertices);PUSH32(g_esp,hull+0x4A50);PUSH32(g_esp,0);upload();
    uint32_t handle=g_eax;online_guest_restore(&saved);MEM32(hull+0x4788)=handle;
}
static void online_outline_apply(uint32_t hull){
    if(!overlay_adopt||!outline_render_words||!outline_render[0])return;
    unsigned vertices=outline_render[1],indices=outline_render[2];
    if(!outline_upload_valid||outline_upload_hull!=hull||outline_upload_hash!=outline_render_hash||outline_upload_handle!=MEM32(hull+0x4788)){
        memcpy((void *)XBOX_PTR(hull+0x4A50),outline_render+OUTLINE_HEADER,vertices*OUTLINE_VERTEX_BYTES);
        memcpy((void *)XBOX_PTR(hull+0x1C150),outline_render+OUTLINE_HEADER+vertices*OUTLINE_VERTEX_WORDS,indices*2);
        online_outline_upload(hull,vertices,indices);
        outline_upload_valid=1;outline_upload_hull=hull;outline_upload_hash=outline_render_hash;outline_upload_handle=MEM32(hull+0x4788);
    }
    memcpy((void *)XBOX_PTR(hull+0x47A0),outline_render+3,16);
}
/* Explicit diagnostic: exercise the reported outline and both native buffer
 * boundaries through the real capture, wire and GPU-upload paths. */
static void online_outline_capacity_test(uint32_t hull){
    extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");unsigned frame=wrath_netlab_frame();
    if(!getenv("WRATH_TEST_LARGE_OUTLINE")||!slot||atoi(slot)||(frame!=30&&frame!=60))return;
    unsigned vertices=frame==30?2304:OUTLINE_MAX_VERTICES,indices=frame==30?4608:OUTLINE_MAX_INDICES;
    uint32_t guard[3];memcpy(guard,(void *)XBOX_PTR(hull+0x1FFD0),sizeof guard);
    for(unsigned i=0;i<vertices;i++){
        uint32_t vertex=hull+0x4A50+i*OUTLINE_VERTEX_BYTES;
        MEMF(vertex)=(float)(i%48);MEMF(vertex+4)=0.25f;MEMF(vertex+8)=(float)(i/48);
        MEM32(vertex+12)=0;MEMF(vertex+16)=0.5f;MEMF(vertex+20)=0.1f;
    }
    for(unsigned i=0;i<indices;i++)MEM16(hull+0x1C150+i*2)=(uint16_t)(i%vertices);
    wrath_online_outline_capture(hull,vertices,indices,hull+0x47A0);online_outline_upload(hull,vertices,indices);
    int intact=!memcmp(guard,(void *)XBOX_PTR(hull+0x1FFD0),sizeof guard);
    fprintf(stderr,"[OUTLINE CAPACITY TEST] frame=%u vertices=%u indices=%u stride=%u guard=%d\n",frame,vertices,indices,OUTLINE_VERTEX_BYTES,intact);
    if(!intact)ExitProcess(82);
}
static void online_outline_frame(uint32_t hull){
    extern int wrath_netlab_board_outline(uint32_t *,unsigned *,unsigned);extern uint32_t wrath_netlab_frame(void);
    online_outline_capacity_test(hull);
    static uint32_t state[OUTLINE_MAX_WORDS];unsigned words=OUTLINE_HEADER;
    AcquireSRWLockShared(&outline_lock);
    if(outline_host_hull==hull){words=outline_host_words;memcpy(state,outline_host,words*4);}else memset(state,0,OUTLINE_HEADER*4);
    ReleaseSRWLockShared(&outline_lock);
    int adopt=wrath_netlab_board_outline(state,&words,OUTLINE_MAX_WORDS);
    if(words<OUTLINE_HEADER||state[0]>1||state[1]>OUTLINE_MAX_VERTICES||state[2]>OUTLINE_MAX_INDICES||words!=OUTLINE_HEADER+state[1]*OUTLINE_VERTEX_WORDS+(state[2]+1)/2){fprintf(stderr,"[ONLINE OUTLINE] invalid shared geometry\n");ExitProcess(81);}
    const uint16_t *indices=(const uint16_t *)(state+OUTLINE_HEADER+state[1]*OUTLINE_VERTEX_WORDS);
    for(unsigned i=0;i<state[2];i++)if(indices[i]>=state[1]){fprintf(stderr,"[ONLINE OUTLINE] invalid vertex index\n");ExitProcess(81);}
    for(unsigned i=0;i<state[1];i++)for(unsigned j=0;j<3;j++){float value;memcpy(&value,state+OUTLINE_HEADER+i*OUTLINE_VERTEX_WORDS+j,4);if(!isfinite(value)||fabsf(value)>1000000){fprintf(stderr,"[ONLINE OUTLINE] invalid vertex position\n");ExitProcess(81);}}
    if(adopt){outline_render_words=words;memcpy(outline_render,state,words*4);outline_render_hash=online_outline_hash(state,words);}
    static unsigned tested_frame=~0u;unsigned frame=wrath_netlab_frame();
    int probe=adopt&&getenv("WRATH_TEST_AI_RANGE_PREPARE")&&state[0]&&state[1]&&frame%15==0&&tested_frame!=frame;
    if(probe){online_outline_upload(hull,0,0);outline_upload_valid=0;tested_frame=frame;}
    online_outline_apply(hull);
    if(probe){int matched=MEM32(hull+0x4788)!=0xffffffffu&&outline_upload_valid&&outline_upload_hash==outline_render_hash&&
        !memcmp((void *)XBOX_PTR(hull+0x4A50),state+OUTLINE_HEADER,state[1]*OUTLINE_VERTEX_BYTES)&&!memcmp((void *)XBOX_PTR(hull+0x1C150),indices,state[2]*2);
        fprintf(stderr,"[AI OUTLINE REPAIR] frame=%u matched=%d vertices=%u indices=%u\n",frame,matched,state[1],state[2]);if(!matched)ExitProcess(82);}
}
static void online_overlay_test_selection(uint32_t map){
    extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");
    if(!getenv("WRATH_TEST_BOARD_OVERLAY")||!slot||atoi(slot)||wrath_netlab_frame()!=650)return;
    uint32_t manager=MEM32(0x5B3AC8),units=MEM32(manager+0x2FC),count=MEM32(manager+0x2F8),unit=0;
    unsigned owner=0;
    if(getenv("WRATH_TEST_BOARD_SELECTION")){uint32_t context=MEM32(0x5A5FF0),config=MEM32(context+0x50),turns=MEM32(config+0x274);owner=MEM32(turns+4);}
    for(unsigned i=0;i<count;i++){uint32_t candidate=MEM32(units+i*4);if(guest_object(candidate)&&guest_object(MEM32(candidate+0x228))&&MEM32(candidate+0x518)==owner){unit=candidate;break;}}
    if(!unit){fprintf(stderr,"[BOARD OVERLAY TEST] no host creature\n");ExitProcess(82);}
    /* Use the same native range query as hovering a movable creature. */
    extern void sub_0027B3C0(void),sub_0028E900(void),sub_002B5900(void);
    OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096,query=scratch+256;
    g_esp=scratch;g_ecx=query;PUSH32(g_esp,0);sub_0027B3C0();
    g_esp=scratch;g_ecx=unit;PUSH32(g_esp,query);PUSH32(g_esp,0);sub_0028E900();
    MEM32(query+0x54)=0x3DCCCCCD;MEM8(query+0xE)=1;
    g_esp=scratch;g_ecx=map;PUSH32(g_esp,query);PUSH32(g_esp,0);sub_002B5900();online_guest_restore(&saved);
    fprintf(stderr,"[BOARD OVERLAY TEST] native host movement range generated\n");
}
static void online_overlay_capture(uint32_t *state,uint32_t map){
    uint32_t hull=guest_object(map)?MEM32(map+0x1D8):0;if(!guest_object(hull))return;
    state[0]=1;state[15]=MEM32(hull+0x1FFD4);
    for(unsigned i=0;i<6;i++)state[1+i/4]|=(uint32_t)MEM8(hull+overlay_bytes[i])<<((i%4)*8);
    for(unsigned i=0;i<12;i++)state[3+i]=MEM32(hull+overlay_words[i]);
}
static void online_overlay_received(const uint32_t *tiles,const uint32_t *state,unsigned count,int adopt){
    overlay_count=count;overlay_adopt=adopt;memcpy(overlay_tiles,tiles,count*sizeof overlay_tiles[0]);memcpy(overlay_state,state,sizeof overlay_state);
}
/* Track what the native vertex buffer was actually built from. Equal vertex
 * counts do not imply equal tile membership (opposite borders often match). */
static uint32_t overlay_mesh_hull,overlay_mesh_hash,overlay_mesh_buffer;
static uint32_t online_overlay_mesh_hash(uint32_t base,unsigned count){
    uint32_t hash=2166136261u;
    for(unsigned i=0;i<count;i++){
        uint32_t tile=base+i*0x70;
        hash=(hash^MEM8(tile))*16777619u;
        hash=(hash^MEM8(tile+0x50))*16777619u;
        for(unsigned j=0;j<6;j++)hash=(hash^MEM8(tile+0x19+j))*16777619u;
    }
    return hash;
}
void sub_002B80C0(void){
    extern void original_board_border_build(void);uint32_t hull=g_ecx;
    original_board_border_build();
    if(guest_object(hull)){
        uint32_t map=MEM32(hull+0x4A48),base=guest_object(map)?MEM32(map+0x134):0;
        unsigned count=guest_object(map)?MEM32(map+0x114):0;
        if(guest_object(base)&&count<=256){overlay_mesh_hull=hull;overlay_mesh_hash=online_overlay_mesh_hash(base,count);overlay_mesh_buffer=MEM32(hull+0x1FFD0);}
    }
}
static void online_overlay_apply(uint32_t base,uint32_t hull){
    if(overlay_adopt){
        int rebuild=overlay_state[0]&&MEM32(hull+0x1FFD4)!=overlay_state[15];
        for(unsigned i=0;i<overlay_count;i++){
            const unsigned char *row=(const unsigned char *)overlay_tiles[i];uint32_t tile=base+i*0x70;
            for(unsigned j=0;j<7;j++)rebuild|=MEM8(tile+fields[j])!=row[14+j];
            for(unsigned j=0;j<7;j++)MEM8(tile+fields[j])=row[14+j];
        }
        if(overlay_state[0])rebuild|=overlay_mesh_hull!=hull||overlay_mesh_buffer!=MEM32(hull+0x1FFD0)||overlay_mesh_hash!=online_overlay_mesh_hash(base,overlay_count);
        /* Rebuild the local border mesh from the adopted tile membership.
         * GPU/resource pointers remain local to this process. */
        if(rebuild){extern void sub_002B80C0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=hull;PUSH32(g_esp,0);sub_002B80C0();online_guest_restore(&saved);}
        if(overlay_state[0]){
            for(unsigned i=0;i<6;i++)MEM8(hull+overlay_bytes[i])=(unsigned char)(overlay_state[1+i/4]>>((i%4)*8));
            for(unsigned i=0;i<12;i++)MEM32(hull+overlay_words[i])=overlay_state[3+i];
        }else{MEM8(hull+0x47B5)=0;MEM8(hull+0x47C4)=0;}
    }
}
static void wrath_online_board_overlay(void){
    uint32_t manager=MEM32(0x5B3AC8),map=guest_object(manager)?MEM32(manager+0x2A4):0;
    uint32_t base=guest_object(map)?MEM32(map+0x134):0,hull=guest_object(map)?MEM32(map+0x1D8):0;
    if(!guest_object(base)||!guest_object(hull)||overlay_count!=MEM32(map+0x114))return;
    online_outline_frame(hull);
    extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame();
    int probe=getenv("WRATH_TEST_BOARD_OVERLAY")&&frame==650;
    if(probe&&overlay_adopt){
        for(unsigned i=0;i<overlay_count;i++)for(unsigned j=0;j<7;j++)MEM8(base+i*0x70+fields[j])^=1;
        MEM8(hull+0x47B5)^=1;MEM32(hull+0x47BC)=0;
        fprintf(stderr,"[BOARD OVERLAY TEST] injected missing/stale client movement masks and fade\n");
    }
    /* A new player's first selection must not inherit a previous turn's
     * cached border, even when its masks/vertex count happen to match. */
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
    uint32_t turns=guest_object(config)?MEM32(config+0x274):0,turn=guest_object(turns)?MEM32(turns+4):4;
    static uint32_t previous_hull,previous_turn=4;
    if(overlay_adopt&&(previous_hull!=hull||previous_turn!=turn))overlay_mesh_hull=0;
    previous_hull=hull;previous_turn=turn;
    online_overlay_apply(base,hull);
    uint32_t digest=2166136261u;int matched=1;unsigned visible=0;
    for(unsigned i=0;i<overlay_count;i++)for(unsigned j=0;j<7;j++){
        unsigned value=MEM8(base+i*0x70+fields[j]);matched&=value==((unsigned char *)overlay_tiles[i])[14+j];digest=(digest^value)*16777619u;if(j==1&&value)visible++;
    }
    if(overlay_state[0]){
        for(unsigned i=0;i<6;i++){unsigned value=MEM8(hull+overlay_bytes[i]);matched&=value==((overlay_state[1+i/4]>>((i%4)*8))&255);digest=(digest^value)*16777619u;}
        for(unsigned i=0;i<12;i++){uint32_t value=MEM32(hull+overlay_words[i]);matched&=value==overlay_state[3+i];digest=(digest^value)*16777619u;}
    }
    if((getenv("WRATH_TEST_AI_PRESENTATION")||getenv("WRATH_TEST_BOARD_SELECTION"))&&frame%15==0){
        uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0,turns=guest_object(config)?MEM32(config+0x274):0;
        extern unsigned wrath_netlab_live_players(void);unsigned turn=guest_object(turns)?MEM32(turns+4):4;
        if(turn<4&&(getenv("WRATH_TEST_BOARD_SELECTION")||!(wrath_netlab_live_players()&(1u<<turn))))fprintf(stderr,"[AI RANGE] frame=%u turn=%u matched=%d visible=%u active=%u\n",frame,turn,matched,visible,MEM8(hull+0x47B5));
    }
    online_board_world_digest^=digest;
    if(probe){fprintf(stderr,"[BOARD OVERLAY TEST] matched=%d tiles=%u visible=%u active=%u\n",matched,overlay_count,visible,MEM8(hull+0x47B5));if(!visible||!MEM8(hull+0x47B5)||MEM32(hull+0x1FFD4)!=overlay_state[15])ExitProcess(82);}
    if(!matched){fprintf(stderr,"[ONLINE OVERLAY] movement tile adoption failed\n");ExitProcess(81);}
}

/* Native cursor ticks can hide the hull after the last common snapshot.
 * Reapply only cached render data immediately before its local draw. */
void sub_002C1500(void){
    extern void original_board_hull_render(void);uint32_t hull=g_ecx;
    if(overlay_adopt&&overlay_count&&guest_object(hull)){
        uint32_t map=MEM32(hull+0x4A48),base=guest_object(map)?MEM32(map+0x134):0;
        if(guest_object(base)&&MEM32(map+0x1D8)==hull&&MEM32(map+0x114)==overlay_count){
            static int draw_probed;extern uint32_t wrath_netlab_frame(void);
            int probe=!draw_probed&&getenv("WRATH_TEST_BOARD_OVERLAY")&&wrath_netlab_frame()>=650&&(overlay_state[1]>>24)&&overlay_state[15];
            if(probe){
                /* Build stale geometry, then restore the scalars and vertex count.
                 * The old count/mask-only comparison cannot detect this case. */
                for(unsigned i=0;i<overlay_count;i++)MEM8(base+i*0x70+0x50)=0;
                OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=hull;PUSH32(g_esp,0);sub_002B80C0();online_guest_restore(&saved);
                for(unsigned i=0;i<overlay_count;i++)MEM8(base+i*0x70+0x50)=((unsigned char *)overlay_tiles[i])[15];
                MEM32(hull+0x1FFD4)=overlay_state[15];
                fprintf(stderr,"[BOARD OVERLAY DRAW TEST] injected stale mesh with matching masks/count\n");
            }
            online_overlay_apply(base,hull);
            online_outline_apply(hull);
            if(probe){draw_probed=1;int matched=MEM8(hull+0x47B5)==(overlay_state[1]>>24)&&MEM32(hull+0x1FFD4)==overlay_state[15]&&guest_object(MEM32(hull+0x1FFD0))&&overlay_mesh_hash==online_overlay_mesh_hash(base,overlay_count);fprintf(stderr,"[BOARD OVERLAY DRAW TEST] matched=%d vertices=%u\n",matched,MEM32(hull+0x1FFD4));if(!matched)ExitProcess(82);}
        }
    }
    original_board_hull_render();
}

/* The synchronized cast now owns the hull visibility for this frame. Do not
 * redraw its pre-cast movement border over the newly started cinematic.
 * The next shared world snapshot installs the host's updated render cache. */
static void online_overlay_cast_started(void){overlay_adopt=0;}
