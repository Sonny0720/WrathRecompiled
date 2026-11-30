/* Native serialized scalar fields only: never copy peer pointers or resources. */
static uint32_t online_board_world_digest;
static unsigned online_gate_effect_flags(uint32_t object){
    uint32_t ambient=MEM32(object+0x418),selection=MEM32(object+0x41C);
    return (guest_object(ambient)?1u|(MEM32(ambient+0x14)==4?4u:0u):0u)|
        (guest_object(selection)?2u|(MEM32(selection+0x14)==4?8u:0u):0u)|
        (MEM32(object+0x424)?16u:0u);
}
/* Run after unit/browser reconciliation: a teleported unit may already be on
 * a different tile, but its old gate still owns the ribbons and selection beam. */
static void online_gate_effects_finish(void){
    uint32_t manager=MEM32(0x5B3AC8);if(!guest_object(manager))return;
    uint32_t list=MEM32(manager+0x308);unsigned count=MEM32(manager+0x304);
    if(count>256||!guest_object(list))return;
    if(getenv("WRATH_TEST_GATE_BROWSER")){
        extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");
        if(slot&&atoi(slot)&&wrath_netlab_frame()==1100)for(unsigned i=0;i<count;i++){
            uint32_t gate=MEM32(list+i*4);if(!guest_object(gate)||MEM32(gate)!=0x541F18)continue;
            extern void sub_0029B220(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=gate;
            PUSH32(g_esp,1);PUSH32(g_esp,0);sub_0029B220();online_guest_restore(&saved);
            fprintf(stderr,"[GATE EFFECT TEST] injected stale client selection beam and ribbons\n");break;
        }
    }
    uint32_t online_gate_flags[256]={0};
    for(unsigned i=0;i<count;i++){uint32_t object=MEM32(list+i*4);if(guest_object(object)&&MEM32(object)==0x541F18)online_gate_flags[i]=online_gate_effect_flags(object);}
    extern int wrath_netlab_gate_effects(uint32_t *,unsigned);
    int client=wrath_netlab_gate_effects(online_gate_flags,count);
    for(unsigned i=0;i<count;i++){
        uint32_t object=MEM32(list+i*4);if(!guest_object(object)||MEM32(object)!=0x541F18)continue;
        unsigned flags=online_gate_flags[i],local=online_gate_effect_flags(object);
        OnlineGuest saved=online_guest_save();
        if(client&&((flags^local)&(8u|16u))){
            extern void sub_0029B220(void);g_esp=saved.r[3]-2048;g_ecx=object;
            PUSH32(g_esp,(flags&8u)!=0);PUSH32(g_esp,0);sub_0029B220();online_guest_restore(&saved);
        }
        for(unsigned j=0;j<2;j++){
            uint32_t fx=MEM32(object+0x418+j*4);unsigned playing=(flags>>(2+j))&1u;
            if(client&&guest_object(fx)&&(MEM32(fx+0x14)==4)!=playing){
                extern void sub_001915E0(void);g_esp=saved.r[3]-2048;uint32_t event=g_esp;
                memset((void *)XBOX_PTR(event),0,32);MEM32(event)=playing?4:5;g_esp-=16;
                g_ecx=fx;PUSH32(g_esp,event);PUSH32(g_esp,0);sub_001915E0();online_guest_restore(&saved);
            }
        }
        if(getenv("WRATH_TEST_GATE_BROWSER")){
            extern uint32_t wrath_netlab_frame(void);
            unsigned actual=online_gate_effect_flags(object);
            if((actual^flags)&28u){fprintf(stderr,"[GATE EFFECT] frame=%u tile=%u expected=%u actual=%u matched=0\n",wrath_netlab_frame(),MEM8(object+0x333),flags,actual);ExitProcess(83);}
            if(wrath_netlab_frame()%30==0)fprintf(stderr,"[GATE EFFECT] frame=%u tile=%u flags=%u matched=1\n",wrath_netlab_frame(),MEM8(object+0x333),actual);
        }
    }
}
enum {ONLINE_TILE_WORDS=6,ONLINE_TILE_FIELDS=21,ONLINE_HULL_WORD=2196+256*ONLINE_TILE_WORDS,ONLINE_SPELL_EVENTS=ONLINE_HULL_WORD+20,ONLINE_SPELL_MESSAGE=ONLINE_SPELL_EVENTS+81,ONLINE_WORLD_WORDS=ONLINE_SPELL_MESSAGE+132};
#include "pc_board_overlay.inc"
static void online_assign_name(uint32_t string,const char *name){
    uint32_t current=MEM32(string);if(guest_object(current)&&!strncmp((const char *)XBOX_PTR(current),name,64))return;
    extern void sub_004135A0(void);OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096;
    memset((void *)XBOX_PTR(scratch+256),0,65);memcpy((void *)XBOX_PTR(scratch+256),name,64);
    g_esp=scratch;g_ecx=string;PUSH32(g_esp,scratch+256);PUSH32(g_esp,0);sub_004135A0();online_guest_restore(&saved);
}
/* The lobby/save roster, not local disk profiles, owns online seat names. */
static void online_player_profile_name(uint32_t player){
    const char *names=getenv("WRATH_ONLINE_NAMES");
    if(!getenv("WRATH_NET_SLOT")||!names||!guest_object(player))return;
    unsigned slot=MEM32(player+8);if(slot>=4)return;
    for(unsigned i=0;i<slot;i++){names=strchr(names,'|');if(!names)return;names++;}
    char name[64]={0};unsigned n=0;while(n<63&&names[n]&&names[n]!='|'){name[n]=names[n];n++;}
    if(!n)return; /* Keep the native faction name for bots with no profile. */
    online_assign_name(player+0x3C,name);
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
    if(guest_object(config))online_assign_name(config+0x58+0xBC+slot*4,name);
}
#include "pc_spell_message.inc"
static void wrath_online_board_world(void){
    extern int wrath_netlab_board_world(uint32_t *,unsigned);extern uint32_t wrath_netlab_frame(void);
    enum {PLAYER=4,STRUCTURES=132,SPELL=2180,TILES=2196,WORDS=ONLINE_WORLD_WORDS};
    uint32_t state[WORDS]={0},manager=MEM32(0x5B3AC8),config=MEM32(MEM32(0x5A5FF0)+0x50);
    if(!guest_object(manager)||!guest_object(config))return;
    unsigned players=MEM32(config+0x27C),structures=MEM32(manager+0x304);uint32_t profiles=MEM32(config+0x280),list=MEM32(manager+0x308),map=MEM32(manager+0x2A4);
    unsigned hexes=guest_object(map)?MEM32(map+0x114):0;uint32_t tiles=guest_object(map)?MEM32(map+0x134):0;
    if(players>4||structures>256||hexes>256||!guest_object(profiles)||(structures&&!guest_object(list))||!guest_object(tiles)){fprintf(stderr,"[ONLINE WORLD] invalid native registry\n");ExitProcess(81);}
    const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot),probe=getenv("WRATH_TEST_BOARD_WORLD_DRIFT")&&wrath_netlab_frame()==650;
    static const unsigned fields[]={0x04,0x38,0x40,0x44,0x48,0x4C,0x50,0x54,0x58};
    static const unsigned hex_fields[]={0,1,2,3,4,5,6,8,9,10,11,12,13,16,0x24,0x50,0x51,0x52,0x53,0x54,0x55};
    uint32_t spell=MEM32(manager+0x2A8);if(!guest_object(spell)||MEM32(spell)!=0x54A400)spell=0;
    if(probe&&client){for(unsigned i=0;i<players;i++){online_assign_name(profiles+i*0x68+0x3C,"CLIENT_DRIFT");MEM32(profiles+i*0x68+0x40)+=17;MEM32(profiles+i*0x68+0x50)+=125;MEM32(profiles+i*0x68+0x54)+=7;MEM32(profiles+i*0x68+0x58)+=9;}
        if(structures){uint32_t object=MEM32(list);if(guest_object(object))MEM8(object+0x331)=!MEM8(object+0x331);}
        if(spell){MEM32(spell+0x200)=0x3F800000;MEM8(spell+0x214)=1;MEM32(spell+0x20C)=6;}
        fprintf(stderr,"[BOARD WORLD TEST] injected client mana, scores, results, structure visibility and spell caption drift\n");}
    /* Restored boards can skip BeginTurn. Repair old cached names before the
     * first snapshot too, then preserve them across later combat returns. */
    for(unsigned i=0;i<players;i++)online_player_profile_name(profiles+i*0x68);
    online_overlay_test_selection(map);
    state[0]=players;state[1]=structures;state[2]=hexes;
    for(unsigned i=0;i<players;i++){uint32_t p=profiles+i*0x68,*row=state+PLAYER+i*32;
        row[0]=MEM32(p+8);for(unsigned j=0;j<9;j++)row[1+j]=MEM32(p+fields[j]);row[10]=MEM8(p)|(MEM8(p+0x18)<<8)|(MEM8(p+0x19)<<16)|(MEM8(p+0x1A)<<24);
        uint32_t name=MEM32(p+0x3C);if(guest_object(name))for(unsigned j=0;j<63&&MEM8(name+j);j++)((char *)(row+12))[j]=(char)MEM8(name+j);
    }
    for(unsigned i=0;i<structures;i++){uint32_t object=MEM32(list+i*4),*row=state+STRUCTURES+i*8;if(!guest_object(object))continue;
        row[0]=MEM32(object);row[1]=MEM32(object+0x34C);row[2]=MEM8(object+0x333);row[3]=MEM8(object+0x330)|(MEM8(object+0x331)<<8)|(MEM8(object+0x332)<<16);row[4]=MEM32(object+0x344);row[5]=MEM32(object+0x348);
        if(MEM32(object)==0x541F18){row[6]=MEM32(object+0x414);row[7]=online_gate_effect_flags(object);}
    }
    if(spell){state[SPELL]=1;state[SPELL+1]=MEM32(spell+0x1D0);state[SPELL+2]=MEM32(spell+0x200);state[SPELL+3]=MEM32(spell+0x204);state[SPELL+4]=MEM32(spell+0x20C);state[SPELL+5]=MEM32(spell+0x210);state[SPELL+6]=MEM8(spell+0x214);}
    for(unsigned i=0;i<hexes;i++)for(unsigned j=0;j<ONLINE_TILE_FIELDS;j++)((unsigned char *)(state+TILES+i*ONLINE_TILE_WORDS))[j]=MEM8(tiles+i*0x70+hex_fields[j]);
    online_overlay_capture(state+ONLINE_HULL_WORD,map);
    if(!client&&spell&&getenv("WRATH_TEST_SPELL_ERROR_DRIFT")){
        unsigned f=wrath_netlab_frame();
        if(f==500){
            extern void sub_002D5FF0(void);OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096;
            strcpy((char *)XBOX_PTR(scratch+256),"TEST authoritative target warning");g_esp=scratch;g_ecx=spell;
            PUSH32(g_esp,1);PUSH32(g_esp,255);PUSH32(g_esp,scratch+256);PUSH32(g_esp,0);sub_002D5FF0();online_guest_restore(&saved);
        }
        if(f==550){extern void sub_002D6040(void);OnlineGuest saved=online_guest_save();g_esp-=4096;g_ecx=spell;PUSH32(g_esp,0);sub_002D6040();online_guest_restore(&saved);}
    }
    if(client&&spell&&getenv("WRATH_TEST_SPELL_ERROR_DRIFT")&&MEM32(spell+0x1D0)==4){
        static int injected;
        if(!injected){online_assign_name(spell+0x220,"TEST stale client rejection");MEM8(spell+0x216)=1;MEM32(spell+0x218)=0;MEM32(spell+0x21C)=0x3F800000;MEM8(spell+0x224)=255;injected=1;fprintf(stderr,"[SPELL MESSAGE TEST] injected stale client warning\n");}
    }
    online_spell_message(spell,state+ONLINE_SPELL_MESSAGE,0);
    online_spells_capture(state+ONLINE_SPELL_EVENTS);
    int adopt=wrath_netlab_board_world(state,WORDS);
    online_overlay_received(state+TILES,state+ONLINE_HULL_WORD,hexes,adopt);
    if(state[0]!=players||state[1]!=structures||state[2]!=hexes){fprintf(stderr,"[ONLINE WORLD] registry count mismatch\n");ExitProcess(81);}
    if(adopt){
        if(spell&&state[SPELL])online_spell_message(spell,state+ONLINE_SPELL_MESSAGE,1);
        if(spell&&state[SPELL]){
            /* SetActive(false) releases only the stale spell's local FX/state;
             * EndCast would repeat the turn/mana gameplay side effects. */
            unsigned active=MEM32(spell+0x1D0);if(state[SPELL+1]==255&&active<8){uint32_t effect=MEM32(spell+0x1D8+active*4);if(guest_object(effect)){extern void sub_002D6DB0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=effect;PUSH32(g_esp,0);PUSH32(g_esp,0);sub_002D6DB0();online_guest_restore(&saved);}MEM32(spell+0x1D0)=255;}
            MEM32(spell+0x200)=state[SPELL+2];MEM32(spell+0x204)=state[SPELL+3];MEM32(spell+0x20C)=state[SPELL+4];MEM32(spell+0x210)=state[SPELL+5];MEM8(spell+0x214)=(uint8_t)state[SPELL+6];
        }
        for(unsigned i=0;i<players;i++){uint32_t p=profiles+i*0x68,*row=state+PLAYER+i*32;if(MEM32(p+8)!=row[0]){fprintf(stderr,"[ONLINE WORLD] player identity mismatch\n");ExitProcess(81);}
            for(unsigned j=0;j<9;j++)MEM32(p+fields[j])=row[1+j];MEM8(p)=(uint8_t)row[10];MEM8(p+0x18)=(uint8_t)(row[10]>>8);MEM8(p+0x19)=(uint8_t)(row[10]>>16);MEM8(p+0x1A)=(uint8_t)(row[10]>>24);
            ((char *)(row+12))[63]=0;online_assign_name(p+0x3C,(const char *)(row+12));
        }
        for(unsigned i=0;i<structures;i++){uint32_t object=MEM32(list+i*4),*row=state+STRUCTURES+i*8;if(!guest_object(object)||MEM32(object)!=row[0]||MEM32(object+0x34C)!=row[1]||MEM8(object+0x333)!=row[2]){fprintf(stderr,"[ONLINE WORLD] structure identity mismatch\n");ExitProcess(81);}
            unsigned ghost=(row[3]>>8)&255;int gate=MEM32(object)==0x541F18;
            if(MEM8(object+0x331)!=ghost){OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=object;PUSH32(g_esp,ghost);PUSH32(g_esp,0);if(gate){extern void sub_00298A40(void);sub_00298A40();}else{extern void sub_002987C0(void);sub_002987C0();}online_guest_restore(&saved);}
            MEM8(object+0x330)=(uint8_t)row[3];MEM8(object+0x332)=(uint8_t)(row[3]>>16);MEM32(object+0x344)=row[4];MEM32(object+0x348)=row[5];
            if(gate){MEM32(object+0x414)=row[6];if((row[7]&3u)&&!guest_object(MEM32(object+0x418))&&!guest_object(MEM32(object+0x41C))){extern void sub_002988A0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=object;PUSH32(g_esp,0);sub_002988A0();online_guest_restore(&saved);}}
        }
        for(unsigned i=0;i<hexes;i++){
            unsigned char *row=(unsigned char *)(state+TILES+i*ONLINE_TILE_WORDS);uint32_t tile=tiles+i*0x70;
            if(!MEM8(tile)&&row[1]<=8&&row[2]<4&&(MEM8(tile+1)!=row[1]||MEM8(tile+2)!=row[2])){extern void sub_00272540(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=manager;PUSH32(g_esp,row[2]);PUSH32(g_esp,row[1]);PUSH32(g_esp,MEM8(tile+0x18));PUSH32(g_esp,0);sub_00272540();online_guest_restore(&saved);}
            for(unsigned j=0;j<14;j++)MEM8(tile+hex_fields[j])=row[j];
        }
    }
    /* Verify the adopted scalar data, not the received packet's digest. */
    uint32_t digest=2166136261u;int matched=1;
    for(unsigned i=0;i<players;i++){uint32_t p=profiles+i*0x68,*row=state+PLAYER+i*32;for(unsigned j=0;j<9;j++){uint32_t value=MEM32(p+fields[j]);matched&=value==row[1+j];digest=(digest^value)*16777619u;}}
    for(unsigned i=0;i<structures;i++){uint32_t object=MEM32(list+i*4),*row=state+STRUCTURES+i*8;uint32_t flags=MEM8(object+0x330)|(MEM8(object+0x331)<<8)|(MEM8(object+0x332)<<16);matched&=flags==row[3]&&MEM32(object+0x344)==row[4]&&MEM32(object+0x348)==row[5];digest=(digest^flags^MEM32(object+0x344)^MEM32(object+0x348))*16777619u;}
    for(unsigned i=0;i<hexes;i++)for(unsigned j=0;j<14;j++){unsigned value=MEM8(tiles+i*0x70+hex_fields[j]);matched&=value==((unsigned char *)(state+TILES+i*ONLINE_TILE_WORDS))[j];digest=(digest^value)*16777619u;}
    if(spell&&state[SPELL])matched&=MEM32(spell+0x200)==state[SPELL+2]&&MEM8(spell+0x214)==state[SPELL+6];
    for(unsigned i=0;i<players;i++){uint32_t p=profiles+i*0x68,*row=state+PLAYER+i*32,name=MEM32(p+0x3C);matched&=guest_object(name)&&!strncmp((const char *)XBOX_PTR(name),(const char *)(row+12),64);}
    if(spell&&getenv("WRATH_TEST_TELEPORT_MESSAGE")&&wrath_netlab_frame()%15==0){
        uint32_t actual[132]={0};online_spell_message(spell,actual,0);
        int equal=!memcmp(actual,state+ONLINE_SPELL_MESSAGE,sizeof actual);
        uint32_t hash=2166136261u;for(unsigned i=0;i<132;i++)hash=(hash^actual[i])*16777619u;
        fprintf(stderr,"[SPELL MESSAGE STATE] frame=%u matched=%d hash=%08X text=%.160s\n",wrath_netlab_frame(),equal,hash,(char *)(actual+4));
        if(!equal)ExitProcess(82);
    }
    online_board_world_digest=digest;
    if(probe){fprintf(stderr,"[BOARD WORLD TEST] matched=%d players=%u structures=%u hexes=%u spell=%u\n",matched,players,structures,hexes,spell!=0);if(!matched)ExitProcess(81);}
    if(!matched){fprintf(stderr,"[ONLINE WORLD] native adoption failed\n");ExitProcess(81);}
    /* Apply after selector/hull reconciliation too: those snapshots describe
     * the board immediately before the shared cast command. */
    online_spells_received(state+ONLINE_SPELL_EVENTS,adopt);
}

/* Isolated gate regression: open/close only on the host, then check native
 * client ribbons/browser state after snapshot reconciliation. */
static void wrath_test_gate_browser(void){
    extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame();if(!getenv("WRATH_TEST_GATE_BROWSER")||(frame!=900&&frame!=1000))return;
    const char *slot=getenv("WRATH_NET_SLOT");if(slot&&atoi(slot))return;
    uint32_t manager=MEM32(0x5B3AC8),map=MEM32(manager+0x2A4),base=MEM32(map+0x134),units=MEM32(manager+0x2FC),structures=MEM32(manager+0x308);unsigned count=MEM32(manager+0x2F8),n=MEM32(manager+0x304);
    static uint32_t chosen;OnlineGuest saved=online_guest_save();
    if(frame==900){uint32_t gate=0;for(unsigned i=0;i<n;i++){uint32_t p=MEM32(structures+i*4);if(guest_object(p)&&MEM32(p)==0x541F18&&!MEM8(p+0x331)){gate=p;break;}}
        if(gate)for(unsigned i=0;i<count;i++){uint32_t p=MEM32(units+i*4);if(guest_object(p)&&MEM8(p+0x4DA)){chosen=p;break;}}
        if(gate&&chosen){uint32_t old=MEM32(chosen+0x228),tile=base+MEM8(gate+0x333)*0x70;unsigned hp=MEM32(chosen+0x504);if(guest_object(old))MEM8(old+4)=255;
            extern void sub_0028EA30(void),sub_00292F30(void);g_esp=saved.r[3]-4096;g_ecx=chosen;PUSH32(g_esp,tile);PUSH32(g_esp,0);sub_0028EA30();MEM32(chosen+0x504)=hp;
            g_esp=saved.r[3]-4096;g_ecx=chosen;PUSH32(g_esp,0);sub_00292F30();fprintf(stderr,"[GATE TEST] host opened native browser tile=%u open=%u\n",MEM8(gate+0x333),MEM8(chosen+0x1D4));
        }else{fprintf(stderr,"[GATE TEST] missing gate or unit\n");ExitProcess(83);}
    }else if(chosen){uint32_t tile=MEM32(chosen+0x228);unsigned i=MEM8(tile+3);if(i<n){extern void sub_0029B220(void);g_esp=saved.r[3]-4096;g_ecx=MEM32(structures+i*4);PUSH32(g_esp,0);PUSH32(g_esp,0);sub_0029B220();}
        if(getenv("WRATH_TEST_GATE_RELOCATE"))for(unsigned h=0;h<MEM32(map+0x114);h++){
            uint32_t target=base+h*0x70;if(target==tile||MEM8(target)||MEM8(target+4)!=255)continue;
            extern void sub_0028EA30(void);unsigned hp=MEM32(chosen+0x504);MEM8(tile+4)=255;
            g_esp=saved.r[3]-4096;g_ecx=chosen;PUSH32(g_esp,target);PUSH32(g_esp,0);sub_0028EA30();MEM32(chosen+0x504)=hp;
            fprintf(stderr,"[GATE TEST] host left gate tile=%u destination=%u\n",MEM8(tile+0x18),h);break;
        }
        MEM8(chosen+0x1D4)=0;fprintf(stderr,"[GATE TEST] host closed native browser\n");}
    online_guest_restore(&saved);
}
