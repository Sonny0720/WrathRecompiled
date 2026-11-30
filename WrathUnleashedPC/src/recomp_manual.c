/**
 * Manual function overrides and ICALL diagnostics
 *
 * This file provides:
 *   - recomp_lookup_manual()  : intercept specific Xbox VAs with hand-written code
 *   - recomp_icall_fail_log() : log when an indirect call target can't be resolved
 *   - ICALL trace ring buffer  : globals used by the RECOMP_ICALL macro
 *
 * The recomp pipeline generates an auto-dispatch table (recomp_lookup) that
 * resolves most function addresses. recomp_lookup_manual() is called FIRST,
 * giving you a chance to override any function with a custom implementation.
 *
 * Common reasons to add manual overrides:
 *   - Trace a function to understand call flow (wrap the generated version)
 *   - Fix a function the lifter translated incorrectly
 *   - Stub out a function that crashes (return early, set eax to a safe value)
 *   - Redirect a function to a native implementation (e.g., skip CRT init)
 *   - Intercept D3D/audio calls for custom rendering or sound
 */

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "recomp/gen/recomp_types.h"

void wrath_hud_probe(uint32_t kind,uint32_t object)
{
    static int enabled=-1;static unsigned hits[14];
    if(enabled<0)enabled=getenv("RECOMP_HUD_TRACE")!=NULL;
    if(!enabled || kind>13)return;
    if(kind==2 && object && !MEM8(object+0x370))return;
    if(hits[kind]++>=24)return;
    fprintf(stderr,"[HUD] kind=%u object=%08X game-mode=%u enabled=%u controller=%08X",kind,object,MEM32(0x5A9A64),MEM8(0x568CEC),MEM32(0x5B3AC8));
    if((kind==2 || kind==5 || kind==6 || kind==11) && object)fprintf(stderr," visible=%u mesh=%08X,%08X",MEM8(object+0x370),MEM32(object+0x478),MEM32(object+0x47C));
    if(kind==2 && object)fprintf(stderr," geometry-ready=%u health=%g field1E0=%g resource=%08X",MEM8(object+0x430),MEMF(object+0x45C),MEMF(object+0x1E0),MEM32(object+0x484));
    if((kind==7 || kind==8 || kind==9) && object)fprintf(stderr," logic count=%u selected=%08X fighter=%08X input=%08X",MEM32(object+0x1E0),MEM32(object+0x230),MEM32(object+0x224),MEM32(object+0x258));
    if(kind==8 && object && MEM32(object+0x230)){uint32_t st=MEM32(object+0x230),vt=MEM32(st);fprintf(stderr," state-vtable=%08X enter=%08X tick=%08X",vt,MEM32(vt),MEM32(vt+8));}
    if(kind==12)fprintf(stderr," renderer-ready=%u caller=%08X hud-space=%u opacity=%g",g_eax&255,MEM32(object+4),MEM8(object+8),MEMF(object+20));
    if(kind==13)fprintf(stderr," vertices=%u indices=%u buffer=%08X primitive=%u",MEM32(object+0x20),MEM32(object+0x28),MEM32(object+0x5C),MEM8(object+0x2F));
    if(kind==13){uint32_t b=MEM32(object+0x5C),r=MEM32(MEM32(0x58E424)+0xC),v=MEM32(r);fprintf(stderr," vb-kind=%u words=%08X,%08X,%08X,%08X renderer=%08X drawfn=%08X",MEM8(object+0x30),MEM32(b),MEM32(b+4),MEM32(b+8),MEM32(b+12),r,MEM32(v+0x13C));}
    if(kind==11)fprintf(stderr," requested=%u from=%08X",MEM32(g_esp+4),MEM32(g_esp));
    fprintf(stderr,"\n");
}

void wrath_gpu_context_wait(uint32_t aperture,uint32_t channel)
{
    static DWORD last;
    DWORD now=GetTickCount();
    if(now-last>2000) {
        fprintf(stderr,"[GPU WAIT] register=%08X expected=%08X address=%08X channel=%08X\n",
            MEM32(aperture+0x400B10),MEM32(channel)<<2,aperture+0x400B10,channel);
        last=now;
    }
    Sleep(1);
}


/* ── ICALL trace ring buffer ───────────────────────────────── */

/*
 * These globals are written by the RECOMP_ICALL macro (defined in
 * recomp_types.h) every time an indirect call is dispatched. When a
 * crash occurs, the VEH handler or recomp_icall_fail_log() can dump
 * the last 16 call targets to help you trace what happened.
 *
 * The runtime owns them: xbox_kernel defines all three in
 * src/kernel/xbox_memory_layout.c, and recomp_types.h declares them extern.
 * Declare, do not define -- a definition here as well is a duplicate symbol,
 * and a project copied from this template failed to link on all three:
 *
 *   xbox_memory_layout.obj : error LNK2005: g_icall_count already defined
 *                            in recomp_manual.obj
 */
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;
extern volatile uint64_t g_icall_count;

typedef void (*recomp_func_t)(void);
void wrath_audio_stop_poll_yield(void)
{
    /* Only the teardown wait polls here. Let the emulated device and DPC
     * threads finish the stop; regular per-frame status checks stay fast. */
    if(!getenv("WRATH_AUDIO_POLL_NO_YIELD"))Sleep(1);
}

/* ── Register state (defined in xbox_memory_layout.c) ──────── */

extern uint32_t g_eax;
extern ptrdiff_t g_xbox_mem_offset;

/* ── Manual function overrides ─────────────────────────────── */

/*
 * Return a function pointer to override the given Xbox VA, or NULL
 * to fall through to the auto-generated dispatch table.
 *
 * This is called on every indirect call (RECOMP_ICALL) and every
 * direct call through the dispatch table, so keep it fast. A chain
 * of if-statements on uint32_t compiles to a simple comparison
 * sequence; for large override tables, consider a sorted array
 * with binary search.
 *
 * Examples of common override patterns:
 *
 *   // Trace wrapper: log entry/exit around the generated function
 *   extern void sub_00012345(void);
 *   static void traced_sub_00012345(void) {
 *       fprintf(stderr, "[TRACE] sub_00012345 entered, eax=0x%08X\n", g_eax);
 *       sub_00012345();
 *       fprintf(stderr, "[TRACE] sub_00012345 returned, eax=0x%08X\n", g_eax);
 *   }
 *
 *   // Stub: skip a function entirely (return 0 in eax)
 *   static void stub_00067890(void) {
 *       g_eax = 0;
 *   }
 *
 *   // Fix: replace a broken lifted function with correct C
 *   static void fixed_sub_000ABCDE(void) {
 *       // Read arguments from stack/registers per calling convention
 *       uint32_t arg1 = g_ecx;
 *       uint32_t arg2 = MEM32(g_esp + 4);
 *       // ... correct implementation ...
 *       g_eax = result;
 *   }
 */
static void fixed_sub_00411BF0(void)
{
    g_eax = MEM32(g_esp + 4);
    g_ecx = MEM32(g_esp + 8);

    MEM32(0x61B358) = g_eax;
    MEM32(0x589590) = g_ecx;

    g_esp += 4;
}

extern void sub_003F9080(void);
extern void sub_001B35F0(void);
extern void sub_00404150(void);
extern void sub_00082620(void);
static void wrath_disc_error(void)
{
    uint32_t tls_end = MEM32(g_fs_base + 4);
    uint32_t tls = MEM32(tls_end + MEM32(0x621B30) * 4u);
    fprintf(stderr, "[DISC ERROR] kind=%u check=%u last_error=%u install_error=%u\n",
            MEM32(g_esp + 4), MEM32(g_esp + 8), MEM32(tls + 4), MEM32(0x5A0534));
    for (unsigned i = 0; i < 96; i++) {
        uint32_t va = MEM32(g_esp + i * 4);
        if (va >= 0x11000 && va < 0x4C65A0)
            fprintf(stderr, "  [esp+%u] %08X\n", i * 4, va);
    }
    sub_00082620();
}
static void wrath_queue_movie(void)
{
    const char *setting = getenv("WRATH_SKIP_INTROS");
    uint32_t path_va = MEM32(g_esp + 4);
    if (path_va >= 0x10000u && path_va < 0x04000000u) {
        /* Wrath's path object stores basename at +0xA and extension at
         * +0x4A; conversion is performed by sub_004201A0. */
        const char *name = (const char *)XBOX_PTR(path_va + 0xA);
        const char *extension = (const char *)XBOX_PTR(path_va + 0x4A);
        if (setting && *setting == '1' && MEM32(path_va) == 5 && !_stricmp(extension, ".xmv") &&
            (!_stricmp(name, "logo_legal") || !_stricmp(name, "logo_lucas") ||
             !_stricmp(name, "logo_collective") || !_stricmp(name, "installing") ||
             !_stricmp(name, "intro"))) {
            fprintf(stderr, "[BOOT] skipping startup video %s\n", name);
            g_eax = 0;             /* no queued movie; caller's wait finishes */
            g_esp += 24;           /* guest return address plus five arguments */
            return;
        }
        if(MEM32(path_va)==5 && !_stricmp(extension,".xmv") &&
           !strchr(name,'\\') && !strchr(name,'/') && !strstr(name,"..")) {
            char host[MAX_PATH];snprintf(host,sizeof host,"MoviesPC\\%.64s.mp4",name);
            if(GetFileAttributesA(host)!=INVALID_FILE_ATTRIBUTES){
                extern int xbox_VideoPlayEmbedded(const char *,int);
                {extern void nvhw_prewarm(void);nvhw_prewarm();}
                xbox_VideoPlayEmbedded(host,1);
                g_eax=0;g_esp+=24;return;
            }
        }
    }
    sub_003F9080();
}

/* Opt-in synchronization probes and laboratory overrides. Normal runs retain
 * their original clocks, random sequence and local controller reports. */
static __declspec(thread) int sync_frame_scope,sync_frame_finalized;
void sub_0012F380(void){
    extern void original_character_health(void);extern int wrath_netlab_enabled(void);extern uint32_t wrath_netlab_frame(void);
    extern int wrath_netlab_authoritative_client(void);
    /* Client-side collision prediction must not cause a premature death or
     * critical-health script. The host supplies health after the frame. */
    if(wrath_netlab_authoritative_client()){g_esp+=16;return;}
    uint32_t object=g_ecx,caller=MEM32(g_esp),parent=MEM32(g_esp+28),source=MEM32(g_esp+12);float before=MEMF(object+0x140),delta=MEMF(g_esp+4);
    original_character_health();
    if(wrath_netlab_enabled()&&getenv("RECOMP_NET_DETAIL_TRACE")&&before!=MEMF(object+0x140))fprintf(stderr,"[NET HEALTH] frame=%u stream=%d caller=%08X parent=%08X source-type=%08X before=%.9g delta=%.9g after=%.9g scope=%d\n",wrath_netlab_frame(),(int)MEM32(object+0x498),caller,parent,source>=0x10000&&source<0x3fff000?MEM32(source):0,(double)before,(double)delta,(double)MEMF(object+0x140),sync_frame_scope);
}
void sub_004323FB(void){
    extern void original_crt_rand(void);extern uint32_t wrath_netlab_frame(void),wrath_netlab_random_seed(void);
    /* Arena spikes choose their initial delay in the constructor, before
     * the synchronized Tick scope. Do not let a local CRT seed choose it. */
    extern int wrath_netlab_enabled(void);
    int hazard_initial=MEM32(g_esp)==0x000B5026u&&MEM32(g_esp+8)==0x00254D24u;
    if(hazard_initial&&wrath_netlab_enabled()&&getenv("WRATH_NET_LAB_STABLE_RNG")){
        static unsigned sequence;uint32_t v=wrath_netlab_random_seed()^(++sequence*0x85EBCA6Bu)^0x254D24u;
        v^=v>>16;v*=0x7FEB352Du;v^=v>>15;v*=0x846CA68Bu;v^=v>>16;g_eax=v&0x7FFF;g_esp+=4;
        fprintf(stderr,"[ONLINE HAZARD INIT] spike=%u delay-random=%u\n",sequence,g_eax);return;
    }
    if(sync_frame_scope && getenv("WRATH_NET_LAB_STABLE_RNG")){
        static __declspec(thread) uint32_t last_frame,sites[1024],calls[1024],used;
        uint32_t frame=wrath_netlab_frame(),site=MEM32(g_esp);
        /* Math Rand/RandomNormal helpers share one CRT call site between arena
         * logic, particles and sound. Include the helper's real guest caller so
         * a cosmetic draw cannot advance the hazard's random sequence. These
         * offsets follow the original helpers' pushes/local stack frames. */
        unsigned outer=0;
        switch(site){
        case 0x000B5026:case 0x000B5046:case 0x000B5072:case 0x000B50BC:case 0x000B50E6:case 0x000B539B:case 0x000B53B7:outer=8;break;
        case 0x000B517C:case 0x000B5196:outer=20;break;
        case 0x000B5225:case 0x000B5241:case 0x000B525D:outer=40;break;
        case 0x000B530C:case 0x000B532E:outer=16;break;
        }
        if(outer)site=site*16777619u^MEM32(g_esp+outer);
        if(last_frame!=frame){last_frame=frame;used=0;}
        uint32_t i;for(i=0;i<used;i++)if(sites[i]==site)break;
        if(i==used&&used<1024){sites[i]=site;calls[i]=0;used++;}
        if(i>=1024){fprintf(stderr,"[NET LAB] FAILED: simulation RNG site capacity\n");ExitProcess(81);}
        if(i<1024){uint32_t v=wrath_netlab_random_seed()^frame*0x9E3779B9u^site^++calls[i]*0x85EBCA6Bu;
            v^=v>>16;v*=0x7FEB352Du;v^=v>>15;v*=0x846CA68Bu;v^=v>>16;g_eax=v&0x7FFF;g_esp+=4;return;}
    }
    /* Constructors and scripted arena callbacks can run outside the world
     * Tick. Keep an independent counter per real callsite, so loading/audio
     * scheduling cannot consume a different hazard random stream. */
    if(wrath_netlab_enabled()&&getenv("WRATH_NET_LAB_STABLE_RNG")){
        static __declspec(thread) uint32_t sites[2048],calls[2048],used;
        uint32_t site=MEM32(g_esp);unsigned outer=0;
        switch(site){case 0xB5026:case 0xB5046:case 0xB5072:case 0xB50BC:case 0xB50E6:case 0xB539B:case 0xB53B7:outer=8;break;
        case 0xB517C:case 0xB5196:outer=20;break;case 0xB5225:case 0xB5241:case 0xB525D:outer=40;break;case 0xB530C:case 0xB532E:outer=16;break;}
        if(outer)site=site*16777619u^MEM32(g_esp+outer);
        unsigned i;for(i=0;i<used;i++)if(sites[i]==site)break;
        if(i==used){if(used==2048){fprintf(stderr,"[NET LAB] FAILED: initialization RNG capacity\n");ExitProcess(81);}sites[used++]=site;}
        uint32_t v=wrath_netlab_random_seed()^site^++calls[i]*0x85EBCA6Bu^0xC01157u;
        v^=v>>16;v*=0x7FEB352Du;v^=v>>15;v*=0x846CA68Bu;v^=v>>16;g_eax=v&0x7FFF;g_esp+=4;return;
    }
    {uint32_t site=MEM32(g_esp);original_crt_rand();extern int wrath_netlab_enabled(void);
     if(wrath_netlab_enabled()&&wrath_netlab_frame()>1){static uint32_t seen[128],count;unsigned i;for(i=0;i<count;i++)if(seen[i]==site)break;if(i==count&&count<128){seen[count++]=site;fprintf(stderr,"[NET RNG] outside-frame site=%08X frame=%u thread=%lu\n",site,wrath_netlab_frame(),GetCurrentThreadId());}}}
}
/* Board cursors are gameplay input: screen/camera-dependent nearest-hex
 * calculations must not make each peer confirm a different destination. */
static int online_victory_active;
static int guest_object(uint32_t p){return p>=0x10000&&p<0x3fff000;}
static uint32_t online_restore_captions[16],online_restore_latest_caption;
static unsigned online_restore_announced_slot=4;
static unsigned online_restore_voice_slot=4;
static int online_restore_voice_played;
static void online_restore_play_voice(unsigned player_id);
void sub_001C6330(void){
    extern void original_board_turn_voice(void);
    const char *resume=getenv("WRATH_ONLINE_RESUME");
    if(resume&&*resume){
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[TURN VOICE] suppressed while restoring\n");
        g_esp+=12;return;
    }
    if(online_restore_voice_slot<4){
        uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
        uint32_t turns=guest_object(config)?MEM32(config+0x274):0;
        if(guest_object(turns)&&MEM32(turns+4)!=online_restore_voice_slot)online_restore_voice_slot=4;
        else if(online_restore_voice_played){g_esp+=12;return;}
        else{
            uint32_t players=guest_object(config)?MEM32(config+0x280):0;
            if(guest_object(players))MEM32(g_esp+4)=MEM32(players+online_restore_voice_slot*0x68+8);
            online_restore_voice_played=1;
            fprintf(stderr,"[ONLINE RESTORE] queued restored turn voice slot=%u\n",online_restore_voice_slot);
        }
    }
    if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[TURN VOICE] player-id=%u\n",MEM32(g_esp+4));
    original_board_turn_voice();
}
void sub_001E5DF0(void){
    extern void original_board_turn_caption_new(void);original_board_turn_caption_new();
    uint32_t object=g_eax;const char *resume=getenv("WRATH_ONLINE_RESUME");
    for(unsigned i=0;i<16;i++)if(online_restore_captions[i]==object)online_restore_captions[i]=0;
    if(resume&&*resume){
        online_restore_latest_caption=object;
        for(unsigned i=0;i<16;i++)if(!online_restore_captions[i]){online_restore_captions[i]=object;break;}
        fprintf(stderr,"[ONLINE RESTORE] queued temporary turn caption object=%08X\n",object);
    }
}
void sub_001E5E40(void){
    extern void original_board_turn_caption_play(void);uint32_t object=g_ecx;
    /* Tick can call Play again after a suppressed event, or when the audio
     * queue becomes idle. A constructed caption is a one-shot event. */
    if(guest_object(object)&&MEM8(object+4)){g_esp+=4;return;}
    if(online_restore_announced_slot<4){
        uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
        uint32_t turns=guest_object(config)?MEM32(config+0x274):0;
        if(guest_object(turns)&&MEM32(turns+4)!=online_restore_announced_slot)online_restore_announced_slot=4;
    }
    if(online_restore_announced_slot<4){
        MEM8(object+4)=1;MEM32(object+8)=0x3F800000;g_esp+=4;
        fprintf(stderr,"[ONLINE RESTORE] suppressed repeated restored-turn caption\n");return;
    }
    for(unsigned i=0;i<16;i++)if(object&&online_restore_captions[i]==object){
        const char *resume=getenv("WRATH_ONLINE_RESUME");
        if(resume&&*resume){g_esp+=4;return;}
        online_restore_captions[i]=0;
        if(object!=online_restore_latest_caption){
            MEM8(object+4)=1;MEM32(object+8)=0x3F800000;g_esp+=4;
            fprintf(stderr,"[ONLINE RESTORE] suppressed temporary turn caption\n");return;
        }
        uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
        uint32_t turns=guest_object(config)?MEM32(config+0x274):0,players=guest_object(config)?MEM32(config+0x280):0;
        unsigned slot=guest_object(turns)?MEM32(turns+4):4;
        if(slot<4&&guest_object(players))MEM32(object+0xC)=MEM32(players+slot*0x68+8);
        online_restore_announced_slot=slot;
        if(slot<4&&guest_object(players))online_restore_play_voice(MEM32(object+0xC));
        fprintf(stderr,"[ONLINE RESTORE] emitted restored turn caption slot=%u\n",slot);break;
    }
    if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[TURN ANNOUNCE] object=%08X player-id=%u\n",object,MEM32(object+0xC));
    original_board_turn_caption_play();
}
typedef struct{uint32_t r[9];double fp[8];unsigned top,cmp,cc;uint16_t cw;} OnlineGuest;
static OnlineGuest online_guest_save(void){OnlineGuest s={{g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp,g_seh_ebp}};memcpy(s.fp,g_fp_stack,sizeof s.fp);s.top=g_fp_top;s.cmp=g_fp_cmp;s.cc=g_fp_cc;s.cw=g_fp_control_word;return s;}
static void online_guest_restore(const OnlineGuest *s){g_eax=s->r[0];g_ecx=s->r[1];g_edx=s->r[2];g_esp=s->r[3];g_ebx=s->r[4];g_esi=s->r[5];g_edi=s->r[6];g_ebp=s->r[7];g_seh_ebp=s->r[8];memcpy(g_fp_stack,s->fp,sizeof s->fp);g_fp_top=s->top;g_fp_cmp=s->cmp;g_fp_cc=s->cc;g_fp_control_word=s->cw;}
static void online_restore_play_voice(unsigned player_id){
    uint32_t dialogue=MEM32(0x5A99F4);
    if(online_restore_voice_played||!guest_object(dialogue)||!(MEM32(dialogue+0xC)&0x40000u))return;
    OnlineGuest saved=online_guest_save();
    g_esp-=2048;g_ecx=dialogue;
    PUSH32(g_esp,0);PUSH32(g_esp,player_id);PUSH32(g_esp,0);
    sub_001C6330();
    online_guest_restore(&saved);
}
/* A host loading intent can retire the client before the retail combat-launch
 * routine reaches SaveBoard. Keep that native side effect on both launch paths;
 * otherwise returning from combat reads an older board into the current roster. */
static int online_transition_board_saved;
void sub_001E1E40(void){
    extern void original_board_transition_save(void);
    if(getenv("WRATH_TEST_SKIP_BOARD_ARCHIVE")&&getenv("WRATH_NET_SLOT")){
        fprintf(stderr,"[ONLINE LOAD TEST] skipped ordinary board archive write\n");g_esp+=4;return;
    }
    original_board_transition_save();online_transition_board_saved=1;
}
void wrath_online_ensure_transition_board(void){
    extern void original_board_transition_save(void);
    if(!getenv("WRATH_NET_SLOT")||MEM32(0x5A9A64)!=2||online_transition_board_saved)return;
    OnlineGuest saved=online_guest_save();g_esp-=4096;PUSH32(g_esp,0);
    original_board_transition_save();online_transition_board_saved=1;online_guest_restore(&saved);
    fprintf(stderr,"[ONLINE LOAD] saved current board before combat transition\n");
}
/* Retail constructor leaves the saved camera player index uninitialized.
 * A return archive can consequently restore a heap pattern as an array index.
 * Initialize it and reject invalid archived indices before any camera callback. */
void sub_001C0E00(void){
    extern void original_strat_camera_construct(void);uint32_t camera=g_ecx;
    original_strat_camera_construct();MEM32(camera+0x78)=0xffffffffu;
}
void sub_001C1680(void){
    extern void original_strat_camera_serialize(void);uint32_t camera=g_ecx;
    original_strat_camera_serialize();
    if(MEM32(camera+0x78)!=0xffffffffu&&MEM32(camera+0x78)>=4){
        fprintf(stderr,"[BOARD CAMERA] discarded invalid archived player index=%08X\n",MEM32(camera+0x78));
        MEM32(camera+0x78)=0xffffffffu;
    }
}
void sub_001C5E10(void){
    extern void original_wrath_dialog_play(void);
    if(getenv("WRATH_TEST_VICTORY_VOICE")){uint32_t name=MEM32(g_esp+4);fprintf(stderr,"[VOICE REQUEST] caller=%08X id=%.32s\n",MEM32(g_esp),guest_object(name)?(char *)XBOX_PTR(name):"invalid");}
    original_wrath_dialog_play();
}
#include "pc_board_sound.inc"
#include "pc_online_board_popups.inc"
static uint32_t online_board_selector_object,online_board_selector_vtable;
void sub_002975A0(void){
    extern void original_board_selector_tick(void);
    uint32_t object=g_ecx;original_board_selector_tick();
    if(sync_frame_scope&&guest_object(object)){
        online_board_selector_object=object;online_board_selector_vtable=MEM32(object);
    }
}
/* Native AI/arrival stages may tick the cursor on only one peer. Consume its
 * authority record once at the common board frame boundary, never from that
 * optional callback. A peer without a local cursor still consumes the record. */
static void wrath_online_board_selector(void){
    extern int wrath_netlab_board_selector(uint32_t *);extern uint32_t wrath_netlab_frame(void);
    uint32_t object=online_board_selector_object,state[147]={0};
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
    uint32_t turns=guest_object(config)?MEM32(config+0x274):0;
    uint32_t players=guest_object(config)?MEM32(config+0x27C):0;
    const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);
    int turn_test=getenv("WRATH_TEST_BOARD_TURN_DRIFT")&&(wrath_netlab_frame()==1||wrath_netlab_frame()==650);
    if(turn_test&&client&&guest_object(turns)&&players>1&&players<=4)MEM32(turns+4)=(MEM32(turns+4)+1)%players;
    state[19]=guest_object(turns)?MEM32(turns+4):0xffffffffu;
    uint32_t hud=guest_object(config)?MEM32(config+0x26C):0;state[20]=guest_object(hud)&&MEM32(hud)==0x549260?MEM32(hud+0x4C8):0xffffffffu;
    uint32_t manager=MEM32(0x5B3AC8),map=guest_object(manager)?MEM32(manager+0x2A4):0;
    /* AI cursor callbacks are optional on spectators. Resolve the scene's live
     * selector even when this peer has not ticked it (or the previous scene's
     * cached selector has been retired). */
    uint32_t live_selector=guest_object(manager)?MEM32(manager+0x2A0):0;
    if(guest_object(live_selector))object=live_selector;
    else if(!guest_object(object)||MEM32(object)!=online_board_selector_vtable)object=0;
    uint32_t camera=0;
    extern unsigned wrath_netlab_live_players(void);
    if(wrath_netlab_live_players()){
        extern void sub_00272EB0(void);OnlineGuest saved=online_guest_save();
        g_esp-=2048;g_ecx=manager;PUSH32(g_esp,0);sub_00272EB0();camera=g_eax;online_guest_restore(&saved);
        if(!guest_object(camera))camera=0;
    }
    /* Human turns need the same camera interpolation authority as AI turns.
     * Selecting immediately after a handoff can otherwise retain the previous
     * player's camera target while the selector already belongs to the new one. */
    static const unsigned camera_fields[]={0x70,0x74,0x78,
        0x80,0x84,0x88,0x8C,0x90,0x94,0x98,0x9C,
        0xA0,0xA4,0xA8,0xAC,0xB0,0xB4,0xB8,0xBC,
        0xC0,0xC4,0xC8,0xCC,0xD0,0xD4,0xD8,0xDC,
        0xE0,0xE4,0xE8,0xEC,0xF0,0xF4,0xF8,0xFC,
        0x180,0x184,0x188,0x18C,0x190,0x194};
    if(camera&&(state[19]<4||online_victory_active)){state[105]=1;for(unsigned i=0;i<41;i++)state[106+i]=MEM32(camera+camera_fields[i]);}
    if(client&&state[105]&&(getenv("WRATH_TEST_AI_PRESENTATION")||getenv("WRATH_TEST_BOARD_SELECTION")))MEMF(camera+0xC0)+=123.0f;
    if(client&&online_victory_active&&camera&&getenv("WRATH_TEST_VICTORY_SYNC"))MEMF(camera+0xC0)+=123.0f;
    uint32_t base=guest_object(map)?MEM32(map+0x134):0,count=guest_object(map)?MEM32(map+0x114):0;
    if(guest_object(object)&&guest_object(map)){

        uint32_t hex=MEM32(object+0x340);state[18]=1;
        static const unsigned offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};
        state[0]=guest_object(hex)?MEM8(hex+0x18):255;
        for(unsigned i=0;i<12;i++)state[i+1]=MEM32(object+0x160+offsets[i]);
        state[21]=MEM32(object+0x35C); /* Native hover/range refresh clock. */
        state[13]=MEM8(object+0x33C);state[14]=MEM32(object+0x34C);
        state[15]=MEM8(object+0x330);state[16]=MEM8(object+0x331);state[17]=MEM8(object+0x333);state[22]=MEM8(object+0x334);state[23]=MEM8(object+0x360);
    }
    if(client&&getenv("WRATH_TEST_BOARD_HUD_DRIFT")&&wrath_netlab_frame()==650&&guest_object(hud)&&MEM32(hud)==0x549260){
        extern void sub_002CD3B0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=hud;PUSH32(g_esp,0);sub_002CD3B0();online_guest_restore(&saved);
        fprintf(stderr,"[BOARD HUD TEST] injected extra native HUD window depth=%u\n",MEM32(hud+0x4C8));
    }
    if(client&&guest_object(object)&&getenv("WRATH_TEST_BOARD_SELECTION"))MEMF(object+0x35C)=123.0f;
    wrath_online_board_popups_capture(state+24,hud,manager);
    int authoritative=wrath_netlab_board_selector(state);
    if(authoritative&&state[105]&&camera){
        if(state[108]!=0xffffffffu&&state[108]>=4){fprintf(stderr,"[BOARD CAMERA] invalid AI camera seat\n");ExitProcess(81);}
        for(unsigned i=0;i<41;i++)MEM32(camera+camera_fields[i])=state[106+i];
    }
    if(getenv("WRATH_TEST_BOARD_CAMERA_FOLLOW")&&state[105]&&camera){
        fprintf(stderr,"[BOARD CAMERA FOLLOW] frame=%u turn=%u target=%.6f,%.6f controller=%.6f,%.6f\n",wrath_netlab_frame(),state[19],(double)MEMF(camera+0xC0),(double)MEMF(camera+0xC8),(double)MEMF(camera+0x40),(double)MEMF(camera+0x48));
    }
    if((getenv("WRATH_TEST_AI_PRESENTATION")||getenv("WRATH_TEST_BOARD_SELECTION"))&&state[105]&&camera&&wrath_netlab_frame()%15==0){
        int matched=1;for(unsigned i=0;i<41;i++)matched&=MEM32(camera+camera_fields[i])==state[106+i];
        fprintf(stderr,"[AI PRESENTATION] frame=%u turn=%u camera=%d selector=%d range=%u target=%.3f,%.3f\n",wrath_netlab_frame(),state[19],matched,guest_object(object),state[23],(double)MEMF(camera+0xC0),(double)MEMF(camera+0xC8));
        if(!matched||!guest_object(object))ExitProcess(82);
    }
    if(getenv("WRATH_TEST_VICTORY_SYNC")&&online_victory_active&&state[105]&&camera&&wrath_netlab_frame()%15==0){
        int matched=1;for(unsigned i=0;i<41;i++)matched&=MEM32(camera+camera_fields[i])==state[106+i];
        fprintf(stderr,"[VICTORY CAMERA] frame=%u matched=%d\n",wrath_netlab_frame(),matched);
        if(!matched)ExitProcess(82);
    }
    /* The native return archive may retain a peer's previous turn. Adopt the
     * host's turn before AI, moves, end-turn decisions or state verification.
     * Do not call BeginTurn here: it would repeat healing and announcements. */
    if(authoritative&&guest_object(turns)&&state[19]!=0xffffffffu){
        if(state[19]>=players||players>4){fprintf(stderr,"[BOARD TURN] invalid authoritative player=%u count=%u\n",state[19],players);ExitProcess(81);}
        if(MEM32(turns+4)!=state[19])fprintf(stderr,"[BOARD TURN] corrected current player frame=%u from=%u to=%u\n",wrath_netlab_frame(),MEM32(turns+4),state[19]);
        MEM32(turns+4)=state[19];
    }
    if(turn_test){int ok=guest_object(turns)&&MEM32(turns+4)==state[19];fprintf(stderr,"[BOARD TURN TEST] frame=%u matched=%d\n",wrath_netlab_frame(),ok);if(!ok)ExitProcess(81);}
    /* Native restore can enqueue another BeginTurn caption after loading has
     * finished. Keep this one restored turn quiet until play advances. */
    if(online_restore_announced_slot<4&&guest_object(turns)&&MEM32(turns+4)!=online_restore_announced_slot)online_restore_announced_slot=4;
    if(authoritative&&state[18]&&guest_object(object)&&guest_object(map)){
        uint32_t old_hex=MEM32(object+0x340);unsigned old_mode=MEM32(object+0x34C);
        static const unsigned offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};
        if(state[0]<count&&guest_object(base)&&!MEM8(base+state[0]*0x70))MEM32(object+0x340)=base+state[0]*0x70;
        for(unsigned i=0;i<12;i++)MEM32(object+0x160+offsets[i])=state[i+1];
        MEM32(object+0x35C)=state[21];
        MEM8(object+0x33C)=(uint8_t)state[13];MEM32(object+0x34C)=state[14];MEM8(object+0x330)=(uint8_t)state[15];MEM8(object+0x331)=(uint8_t)state[16];MEM8(object+0x333)=(uint8_t)state[17];MEM8(object+0x334)=(uint8_t)state[22];
        if(!state[23]&&MEM8(object+0x360)){
            uint32_t hull=MEM32(map+0x1D8);if(guest_object(hull)){extern void sub_002B59C0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=hull;PUSH32(g_esp,0);sub_002B59C0();online_guest_restore(&saved);}MEM8(object+0x360)=0;
        }
        if(state[23]&&(!MEM8(object+0x360)||old_hex!=MEM32(object+0x340)||old_mode!=state[14])){
            extern void sub_00295CB0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=object;MEM8(object+0x360)=0;PUSH32(g_esp,0);sub_00295CB0();online_guest_restore(&saved);
        }
    }
    if(authoritative){
        if(state[20]<=64&&guest_object(hud)&&MEM32(hud)==0x549260&&MEM32(hud+0x4C8)>state[20]&&MEM32(hud+0x4C8)<=64){
            extern void sub_002CCB90(void);OnlineGuest saved=online_guest_save();unsigned budget=64;while(budget--&&MEM32(hud+0x4C8)>state[20]){g_esp=saved.r[3]-2048;g_ecx=hud;PUSH32(g_esp,0);sub_002CCB90();}online_guest_restore(&saved);
        }
    }
    wrath_online_board_popups_apply(state+24,hud,manager,authoritative);
    if(getenv("WRATH_TEST_BOARD_SELECTION")&&state[18]&&guest_object(object)&&wrath_netlab_frame()%15==0){
        int matched=MEM32(object+0x35C)==state[21];
        fprintf(stderr,"[BOARD SELECTOR CLOCK] frame=%u turn=%u matched=%d\n",wrath_netlab_frame(),state[19],matched);
        if(!matched)ExitProcess(82);
    }
    if(client&&getenv("WRATH_TEST_BOARD_HUD_DRIFT")&&wrath_netlab_frame()==650){int ok=guest_object(hud)&&MEM32(hud+0x4C8)==state[20];fprintf(stderr,"[BOARD HUD TEST] recovered native HUD depth=%u expected=%u matched=%d\n",MEM32(hud+0x4C8),state[20],ok);if(!ok)ExitProcess(81);}

}

#include "pc_board_moves.inc"
#include "pc_board_battles.inc"
/* Pause callbacks can run during asynchronous menu processing. Queue them,
 * then apply the host's decision before any peer begins the next game tick. */
static volatile LONG online_pause_pending,online_board_pause_pending,online_pause_render_pending;
static int online_pause_opening,online_board_pause_sync;
static int online_host_paused;
static volatile LONG online_pause_menu_seen;
/* Board confirmations (including Pass Turn) pause through the same native
 * path as combat. The live board HUD identifies the active player's menu. */
unsigned wrath_online_pause_input_owner(void){
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
    uint32_t hud=guest_object(config)?MEM32(config+0x26C):0,state=guest_object(config)?MEM32(config+0x274):0;
    if(MEM32(0x5A9A64)==2&&guest_object(hud)&&MEM32(hud)==0x549260&&guest_object(state)){
        unsigned turn=MEM32(state+4);extern unsigned wrath_netlab_live_players(void);
        if(turn<4&&(wrath_netlab_live_players()&(1u<<turn)))return turn;
        return 4; /* No human owns an AI board turn. */
    }
    return 5; /* Combat: permission comes from the primary fighter roster. */
}
/* Online combat uses the shared, fighter-authorized Start edge instead of
 * profile-specific Pause bindings. Keep native menu creation and teardown. */
void sub_000B7140(void){
    extern unsigned wrath_netlab_live_players(void);extern void original_pause_button_query(void);
    if(wrath_netlab_live_players()&&MEM32(0x5A9A64)==4&&MEM32(g_esp+4)==0xF){g_eax=0;g_esp+=4;return;}
    original_pause_button_query();
}
void sub_001D44E0(void){
    extern void original_combat_pause_tick(void),sub_001D3F60(void);extern unsigned wrath_netlab_live_players(void);extern int wrath_netlab_combat_pause_button(unsigned);
    if(wrath_netlab_live_players()&&MEM32(0x5A9A64)==4){
        uint32_t menu=g_ecx;extern uint32_t wrath_netlab_frame(void);static uint32_t handled=0xffffffffu;
        for(unsigned stream=0;stream<4;stream++)if(handled!=wrath_netlab_frame()&&wrath_netlab_combat_pause_button(stream)){
            handled=wrath_netlab_frame();
            if(getenv("WRATH_TEST_COMBAT_PAUSE_TRACE"))fprintf(stderr,"[PAUSE NATIVE TEST] stream=%u menu=%X active=%u cooldown=%f\n",stream,menu,MEM8(menu+5),MEMF(menu+0x5C));
            OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=menu;PUSH32(g_esp,stream);PUSH32(g_esp,0);sub_001D3F60();if(MEM8(menu+5))online_host_paused=1;online_guest_restore(&saved);break;
        }
    }
    original_combat_pause_tick();
}
void wrath_online_pause_menu_open(void){
    if(InterlockedExchange(&online_pause_render_pending,0))fprintf(stderr,"[ONLINE PAUSE UI] rendered on local peer\n");
    uint32_t context=MEM32(0x5A5FF0),manager=guest_object(context)?MEM32(context+0x50):0;
    if(guest_object(manager)&&MEM8(manager+0x48))InterlockedExchange(&online_pause_menu_seen,1);
}
int wrath_online_is_paused(void){return online_host_paused;}
/* Opening the board menu and stopping its simulation are one shared operation.
 * A delayed local Start callback must not be gated by an earlier pause flag. */
void sub_001E8E10(void){
    extern unsigned wrath_netlab_live_players(void);extern void original_board_pause_open(void);
    if(!wrath_netlab_live_players()||online_pause_opening){original_board_pause_open();return;}
    const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);
    if(getenv("WRATH_TEST_LEGACY_PAUSE_OPEN")){
        InterlockedExchange(&online_pause_render_pending,1);
        if(client&&getenv("WRATH_TEST_SKIP_CLIENT_PAUSE_EVENT")){fprintf(stderr,"[ONLINE PAUSE UI TEST] skipped client local Start event\n");g_esp+=4;return;}
        original_board_pause_open();return;
    }
    if(!client&&wrath_online_pause_input_owner()<4)InterlockedExchange(&online_board_pause_pending,1);
    g_esp+=4;
}
void sub_001C7B50(void){
    extern unsigned wrath_netlab_live_players(void);extern void original_pause_game(void);
    if(online_pause_opening){g_esp+=20;return;}
    if(!wrath_netlab_live_players()){original_pause_game();return;}
    const char *slot=getenv("WRATH_NET_SLOT");if(slot&&atoi(slot)!=0){g_esp+=20;return;}
    unsigned request=0x100;for(unsigned i=0;i<4;i++)request|=(MEM8(g_esp+4+i*4)!=0)<<i;
    InterlockedExchange(&online_pause_pending,(LONG)request);g_esp+=20;
}
/* A replica may not schedule the board overlay through the active player's
 * controller. Tick the synchronized pause overlay once from the shared frame,
 * using the shared UI clock even while the world clock is stopped. */
void sub_001E9760(void){
    extern void original_board_pause_update(void);
    if(online_board_pause_sync){g_esp+=8;return;}
    original_board_pause_update();
}
/* Settings are local profile data. Share only their dirty flags on the
 * network tick, never from an asynchronous native menu callback. */
static unsigned online_settings_flags;
void wrath_online_pause_settings_frame(void){
    extern unsigned wrath_netlab_settings_flags(unsigned);
    extern void sub_002082D0(void),original_settings_profile_dirty(void),original_settings_visual_dirty(void),original_settings_display_dirty(void);
    unsigned flags=0;
    const char *slot=getenv("WRATH_NET_SLOT");
    if(online_board_pause_sync&&online_host_paused&&(!slot||!atoi(slot))){
        OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-2048;
        g_esp=scratch;PUSH32(g_esp,0);sub_002082D0();uint32_t profile=g_eax;
        if(guest_object(profile)){
            g_esp=scratch;g_ecx=profile+0x1CC;PUSH32(g_esp,profile+0x1B8);PUSH32(g_esp,0);original_settings_profile_dirty();flags=(g_eax&255u)?1u:0u;
            g_esp=scratch;g_ecx=profile+0x1CC;PUSH32(g_esp,profile+0x1B8);PUSH32(g_esp,0);original_settings_visual_dirty();if(g_eax&255u)flags|=2u;
            g_esp=scratch;g_ecx=0x574730;PUSH32(g_esp,0);original_settings_display_dirty();if(g_eax&255u)flags|=4u;
            flags|=8u;
        }
        online_guest_restore(&saved);
    }
    online_settings_flags=wrath_netlab_settings_flags(flags);
}
static void online_settings_compare(void (*original)(void),unsigned site){
    original();
    extern unsigned wrath_netlab_live_players(void);
    if(wrath_netlab_live_players()&&online_board_pause_sync&&online_host_paused&&(online_settings_flags&8u)){
        unsigned changed=g_eax&255u,authoritative=(online_settings_flags>>site)&1u;
        const char *slot=getenv("WRATH_NET_SLOT");
        if(getenv("WRATH_TEST_PAUSE_SETTINGS_DRIFT")&&slot&&atoi(slot))changed=!changed;
        if(getenv("WRATH_TEST_PAUSE_CHOICES")&&changed!=authoritative)fprintf(stderr,"[PAUSE SETTINGS] host decision=%u local=%u site=%u\n",authoritative,changed,site);
        g_eax=(g_eax&~255u)|authoritative;
    }
}
void sub_00208240(void){extern void original_settings_profile_dirty(void);online_settings_compare(original_settings_profile_dirty,0);}
void sub_00208270(void){extern void original_settings_visual_dirty(void);online_settings_compare(original_settings_visual_dirty,1);}
void sub_002080D0(void){extern void original_settings_display_dirty(void);online_settings_compare(original_settings_display_dirty,2);}
void wrath_online_pause_ui_frame(void){
    if(!online_board_pause_sync)return;
    uint32_t hud=MEM32(0x5AAAF8);
    if(!guest_object(hud)||MEM32(hud)!=0x50BA88){online_board_pause_sync=0;return;}
    extern void original_board_pause_update(void);extern double wrath_netlab_delta(double);
    OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=hud;
    float delta=(float)wrath_netlab_delta(1.0/60.0);uint32_t bits;memcpy(&bits,&delta,4);
    /* A board popup can leave the local HUD gate set as the shared pause
     * starts. Let the native pause menu finish opening without changing
     * the gate that belongs to the popup or to an already open menu. */
    uint32_t stage=MEM32(hud+0x1DC);
    uint8_t gate=MEM8(hud+0x1D0);
    int opening=online_host_paused&&(stage==1||stage==2)&&
        InterlockedCompareExchange(&online_pause_render_pending,0,0);
    if(opening&&gate)MEM8(hud+0x1D0)=0;
    PUSH32(g_esp,bits);PUSH32(g_esp,0);original_board_pause_update();
    if(opening&&gate&&MEM32(0x5AAAF8)==hud&&!MEM8(hud+0x1D0))
        MEM8(hud+0x1D0)=gate;
    online_guest_restore(&saved);
    if(getenv("WRATH_TEST_PAUSE_CHOICES")){
        static uint32_t last_menu,last_pending,last_stage;uint32_t menu=MEM32(hud+0x1A8),pending=MEM32(hud+0x1B0),stage=MEM32(hud+0x1DC);
        if(menu!=last_menu||pending!=last_pending||stage!=last_stage){last_menu=menu;last_pending=pending;last_stage=stage;
            fprintf(stderr,"[PAUSE UI STATE] stage=%u gate=%u menu=%08X callback=%08X state=%u hidden=%u pending=%08X\n",stage,MEM8(hud+0x1D0),menu,guest_object(menu)?MEM32(menu+0x60):0,guest_object(menu)?MEM32(menu+0x64):0,guest_object(menu)?MEM8(menu+0x41):0,pending);
        }
    }
    if(!online_host_paused&&!MEM32(hud+0x1DC))online_board_pause_sync=0;
}
void wrath_online_pause_frame(void){
    extern unsigned wrath_netlab_pause_request(unsigned);extern void original_pause_game(void),sub_001C7670(void);
    unsigned local=(unsigned)InterlockedExchange(&online_pause_pending,0);if(InterlockedExchange(&online_board_pause_pending,0))local|=0x400;if(InterlockedCompareExchange(&online_pause_menu_seen,0,0))local|=0x200;
    /* Owned loopback regression: exercise the native pause at combat startup. */
    if(getenv("WRATH_TEST_COMBAT_PAUSE")){extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");unsigned frame=wrath_netlab_frame();if((!slot||!atoi(slot))&&(frame==49||frame==149))local=frame==49?0x103:0x100;}
    unsigned request=wrath_netlab_pause_request(local);
    if(request&0x400){
        uint32_t hud=MEM32(0x5AAAF8);
        if(guest_object(hud)&&MEM32(hud)==0x50BA88){
            extern void original_board_pause_open(void);OnlineGuest state=online_guest_save();
            online_board_pause_sync=1;online_pause_opening=1;
            uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
            uint32_t owner=guest_object(config)?MEM32(config+0x26C):0;int attached=0;
            if(guest_object(owner)&&MEM32(owner)==0x549260){
                uint32_t n=MEM32(owner+0x4C8),windows=MEM32(owner+0x4CC);
                if(n<=64&&guest_object(windows))for(unsigned i=0;i<n;i++)attached|=MEM32(windows+i*4)==hud;
            }
            g_esp-=2048;
            if(!attached&&guest_object(owner)&&MEM32(owner)==0x549260){
                /* Enter through the parent window stack: opening only the
                 * child leaves it outside native update/render traversal. */
                extern void sub_002CD2A0(void);g_ecx=owner;PUSH32(g_esp,hud);PUSH32(g_esp,0);sub_002CD2A0();
            }else{g_ecx=hud;PUSH32(g_esp,0);original_board_pause_open();}
            online_pause_opening=0;online_guest_restore(&state);
            online_host_paused=1;InterlockedExchange(&online_pause_menu_seen,1);InterlockedExchange(&online_pause_render_pending,1);
            fprintf(stderr,"[ONLINE PAUSE UI] board opened on shared frame\n");
            request=0x507;
        }
    }
    if(request&0x100)online_host_paused=(request&1)!=0;else if(request&0x200)online_host_paused=1;
    if(!(request&0x100))return;
    if(request&1)InterlockedExchange(&online_pause_render_pending,1);
    if(!(request&1)){online_host_paused=0;InterlockedExchange(&online_pause_menu_seen,0);InterlockedExchange(&online_pause_render_pending,0);}
    OnlineGuest saved=online_guest_save();g_esp-=1024;PUSH32(g_esp,0);sub_001C7670();uint32_t manager=g_eax;
    if(guest_object(manager)){g_esp=saved.r[3]-1024;for(int i=3;i>=0;i--)PUSH32(g_esp,(request>>i)&1);PUSH32(g_esp,0);g_ecx=manager;original_pause_game();}
    online_guest_restore(&saved);fprintf(stderr,"[ONLINE PAUSE] synchronized request=%X\n",request);
}
static uint32_t online_end_turn_pending;
static uint32_t online_victory_pending=0xffffffffu;
static volatile LONG online_victory_transition_pending;
static void online_victory_transition_request(unsigned event,recomp_func_t original){
    extern unsigned wrath_netlab_live_players(void);
    if(online_victory_active&&wrath_netlab_live_players()){
        const char *slot=getenv("WRATH_NET_SLOT");
        if(!slot||!atoi(slot))InterlockedExchange(&online_victory_transition_pending,event);
        g_esp+=4;return;
    }
    original();
}
void sub_002A9C50(void){extern void original_victory_announce_end(void);online_victory_transition_request(1,original_victory_announce_end);}
void sub_002A9CF0(void){extern void original_victory_dialog_end(void);online_victory_transition_request(2,original_victory_dialog_end);}
void sub_002A9D80(void){extern void original_victory_cinematic_end(void);online_victory_transition_request(3,original_victory_cinematic_end);}
static void wrath_online_victory_transition_frame(void){
    extern int wrath_netlab_victory_transition(uint32_t *);extern uint32_t wrath_netlab_frame(void);
    if(!online_victory_active)return;
    uint32_t event=(uint32_t)InterlockedExchange(&online_victory_transition_pending,0);
    if(!wrath_netlab_victory_transition(&event)||!event)return;
    uint32_t manager=MEM32(0x5B3AC8),stage=guest_object(manager)?MEM32(manager+0x1338):0;
    if(!guest_object(stage)){fprintf(stderr,"[ONLINE VICTORY] missing cinematic stage\n");ExitProcess(81);}
    extern void original_victory_announce_end(void),original_victory_dialog_end(void),original_victory_cinematic_end(void);
    recomp_func_t transition=event==1?original_victory_announce_end:event==2?original_victory_dialog_end:original_victory_cinematic_end;
    /* Keep camera, animation, input and clock authority through the final
     * cinematic. Only results and subsequent shell menus become private. */
    if(event==2){extern void wrath_netlab_complete_match(void);online_victory_active=0;wrath_netlab_complete_match();}
    OnlineGuest saved=online_guest_save();int scope=sync_frame_scope;sync_frame_scope=event!=2;
    g_esp-=2048;g_ecx=stage;PUSH32(g_esp,0);transition();online_guest_restore(&saved);sync_frame_scope=scope;
    fprintf(stderr,"[ONLINE VICTORY] transition=%u frame=%u\n",event,wrath_netlab_frame());
}
void sub_00276BE0(void){
    extern unsigned wrath_netlab_live_players(void);extern void original_board_victory(void);
    uint32_t winner=MEM32(g_esp+4);
    if(wrath_netlab_live_players()&&winner<4){
        const char *slot=getenv("WRATH_NET_SLOT");
        if(!slot||!atoi(slot))online_victory_pending=winner;
        fprintf(stderr,"[ONLINE VICTORY] queued winner=%u\n",winner+1);g_esp+=8;return;
    }
    original_board_victory();
}
static void wrath_online_victory_frame(void){
    extern int wrath_netlab_victory(uint32_t *);extern void original_board_victory(void);
    uint32_t winner=online_victory_pending;online_victory_pending=0xffffffffu;
    if(!wrath_netlab_victory(&winner)||winner>=4)return;
    uint32_t manager=MEM32(0x5B3AC8);if(!guest_object(manager))return;
    online_victory_active=1;
    extern void wrath_online_complete_saves(void);wrath_online_complete_saves();
    OnlineGuest saved=online_guest_save();int scope=sync_frame_scope;sync_frame_scope=1;g_esp-=1024;PUSH32(g_esp,winner);PUSH32(g_esp,0);g_ecx=manager;original_board_victory();online_guest_restore(&saved);sync_frame_scope=scope;
    if(getenv("WRATH_TEST_MATCH_WINNER")){uint32_t config=MEM32(MEM32(0x5A5FF0)+0x50),players=MEM32(config+0x280),n=MEM32(config+0x27C);for(unsigned i=0;i<n&&i<4;i++){extern void sub_002B0160(void);OnlineGuest result_saved=online_guest_save();g_esp-=2048;g_ecx=players+i*0x68;PUSH32(g_esp,0);sub_002B0160();unsigned score=g_eax;online_guest_restore(&result_saved);fprintf(stderr,"[ONLINE RESULT TEST] player=%u score=%u mana=%u wins=%u losses=%u\n",i,score,MEM32(players+i*0x68+0x44),MEM32(players+i*0x68+0x54),MEM32(players+i*0x68+0x58));}}
    fprintf(stderr,"[ONLINE VICTORY] synchronized winner=%u\n",winner+1);
}
static void wrath_test_temple_victory(void){
    extern uint32_t wrath_netlab_frame(void);
    static int tested;
    if(getenv("WRATH_TEST_VICTORY_VOICE_FIXTURE")&&wrath_netlab_frame()==100){
        uint32_t voice=MEM32(0x5A99F4);OnlineGuest saved=online_guest_save();
        g_esp-=4096;uint32_t name=g_esp+256;memcpy((void *)XBOX_PTR(name),"198",4);
        g_ecx=voice;PUSH32(g_esp,name);PUSH32(g_esp,0);sub_001C5E10();online_guest_restore(&saved);
    }
    if(getenv("WRATH_TEST_VICTORY_VOICE_FIXTURE")&&wrath_netlab_frame()==300){
        extern void sub_001C64F0(void);uint32_t voice=MEM32(0x5A99F4);OnlineGuest saved=online_guest_save();
        g_esp-=4096;g_ecx=voice;PUSH32(g_esp,1);PUSH32(g_esp,0);sub_001C64F0();online_guest_restore(&saved);
    }
    const char *test_frame=getenv("WRATH_TEST_MATCH_WIN_FRAME");
    if(tested||!getenv("WRATH_TEST_TEMPLE_VICTORY")||wrath_netlab_frame()!=(test_frame?(unsigned)atoi(test_frame):600u))return;
    tested=1;
    uint32_t manager=MEM32(0x5B3AC8);if(!guest_object(manager))return;
    uint32_t count=MEM32(manager+0x304),structures=MEM32(manager+0x308);unsigned temples=0;
    if(count>256||!guest_object(structures))return;
    for(unsigned i=0;i<count;i++){
        uint32_t structure=MEM32(structures+i*4),kind=MEM32(structure+0x34C);
        if(kind==2||kind==3){const char *winner=getenv("WRATH_TEST_MATCH_WINNER");MEM32(structure+0x344)=winner?(unsigned)atoi(winner):0;MEM8(structure+0x331)=0;MEM8(structure+0x332)=1;temples++;}
    }
    OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-1024;
    g_esp=scratch;PUSH32(g_esp,scratch+128);PUSH32(g_esp,0);g_ecx=manager;sub_00276CA0();
    unsigned won=g_eax&255,winner=MEM32(scratch+128);online_guest_restore(&saved);
    /* An explicit diagnostic winner exercises match completion independently
     * of the selected map's native victory condition. */
    const char *forced=getenv("WRATH_TEST_MATCH_WINNER");if(forced&&*forced){winner=(unsigned)atoi(forced);won=winner<4;}
    fprintf(stderr,"[TEMPLE VICTORY TEST] temples=%u native-check=%u winner=%u\n",temples,won,winner);
    if(won&&winner<4){g_esp=saved.r[3]-1024;PUSH32(g_esp,winner);PUSH32(g_esp,0);g_ecx=manager;sub_00276BE0();online_guest_restore(&saved);}
}
/* Diagnostic-only asymmetric completion of the native end-turn animation. */
uint32_t wrath_test_turn_animation_ready(uint32_t busy){
    extern uint32_t wrath_netlab_frame(void);
    if(!getenv("WRATH_TEST_TURN_ANIMATION_SKEW"))return busy;
    const char *slot=getenv("WRATH_NET_SLOT");unsigned local=slot?(unsigned)atoi(slot):0;
    unsigned host_late=!strcmp(getenv("WRATH_TEST_TURN_ANIMATION_SKEW"),"host-late");
    return wrath_netlab_frame()<(local?(host_late?500u:560u):(host_late?560u:500u));
}
static volatile LONG online_turn_ready_pending;
int wrath_online_turn_ready(void){
    extern unsigned wrath_netlab_live_players(void);
    if(!wrath_netlab_live_players())return 0;
    const char *slot=getenv("WRATH_NET_SLOT");
    if(!slot||!atoi(slot))InterlockedExchange(&online_turn_ready_pending,1);
    return 1;
}
static void wrath_online_turn_transition(void){
    extern int wrath_netlab_board_turn_ready(uint32_t *);extern uint32_t wrath_netlab_frame(void);
    uint32_t ready=(uint32_t)InterlockedExchange(&online_turn_ready_pending,0);
    if(!wrath_netlab_board_turn_ready(&ready)||!ready)return;
    uint32_t manager=MEM32(0x5B3AC8),stage=guest_object(manager)?MEM32(manager+0x1338):0;
    if(!guest_object(stage)||!guest_object(MEM32(stage))){fprintf(stderr,"[BOARD TURN] missing end-turn stage\n");ExitProcess(81);}
    OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=stage;PUSH32(g_esp,0);
    recomp_func_t kind=recomp_lookup(MEM32(MEM32(stage)));if(!kind){fprintf(stderr,"[BOARD TURN] missing stage identity\n");ExitProcess(81);}kind();
    if(g_eax!=4){fprintf(stderr,"[BOARD TURN] unexpected stage=%u frame=%u\n",g_eax,wrath_netlab_frame());ExitProcess(81);}
    extern void sub_002A9AD0(void),sub_00277E40(void);
    uint32_t context=MEM32(0x5A5FF0),config=MEM32(context+0x50),state=MEM32(config+0x274),before=MEM32(state+4);
    g_ecx=stage;PUSH32(g_esp,0);sub_002A9AD0();
    g_ecx=manager;PUSH32(g_esp,0);sub_00277E40();
    fprintf(stderr,"[BOARD TURN] shared transition frame=%u from=%u to=%u\n",wrath_netlab_frame(),before,MEM32(state+4));
    online_guest_restore(&saved);
}
static unsigned online_ai_continue_pending;
void sub_00272C40(void){
    extern void original_board_end_turn(void);extern unsigned wrath_netlab_live_players(void);
    if(wrath_netlab_live_players()){
        online_end_turn_pending=1;g_esp+=4;return;
    }
    original_board_end_turn();
}
static void wrath_online_end_turn(void){
    extern int wrath_netlab_board_end_turn(uint32_t *,unsigned);extern void original_board_end_turn(void);
    uint32_t requested=online_end_turn_pending;online_end_turn_pending=0;
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0,state=guest_object(config)?MEM32(config+0x274):0;unsigned turn=guest_object(state)?MEM32(state+4):255;
    if(wrath_netlab_board_end_turn(&requested,turn)&&requested){
        OnlineGuest saved=online_guest_save();g_esp-=1024;g_ecx=MEM32(0x5B3AC8);PUSH32(g_esp,0);original_board_end_turn();online_guest_restore(&saved);
    }
}
static unsigned online_pending_membership;
void wrath_online_membership(unsigned live){online_pending_membership=live;
    {static unsigned previous; if(live!=previous){previous=live;const char *parent=getenv("RECOMP_WINDOW_PARENT"),*count=getenv("WRATH_NET_PLAYERS");if(parent&&count)PostMessageA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_APP+64,live,atoi(count));}}
}
static void wrath_online_apply_membership(unsigned live){
    if(!live)return;uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
    if(!guest_object(config))return;uint32_t players=MEM32(config+0x280),count=MEM32(config+0x27C),state=MEM32(config+0x274);
    if(!guest_object(players)||count>4)return;
    OnlineGuest saved=online_guest_save();uint32_t scratch=saved.r[3]-1024;
    for(unsigned slot=1;slot<count;slot++)if(!(live&(1u<<slot))){
        uint32_t player=players+slot*0x68,old=MEM32(player+0x28);if(!guest_object(old)||MEM8(old+4))continue;
        extern void sub_002AF100(void),sub_002AF0D0(void),sub_002AF660(void),sub_002AE320(void),sub_00272C40(void);
        uint32_t allocator=MEM32(0x58958C);recomp_func_t allocate=guest_object(allocator)?recomp_lookup(MEM32(allocator+0x4C)):NULL;if(!allocate)continue;
        g_esp=scratch;PUSH32(g_esp,0x280);PUSH32(g_esp,0);allocate();uint32_t ai=g_eax;if(!guest_object(ai))continue;
        g_esp=scratch;g_ecx=ai;PUSH32(g_esp,0);sub_002AF100();g_esp=scratch;g_ecx=ai;PUSH32(g_esp,0);sub_002AF0D0();
        int current=guest_object(state)&&MEM32(state+4)==slot;
        if(current){g_esp=scratch;g_ecx=old;PUSH32(g_esp,0);sub_002AE320();}
        MEM32(player+0x28)=ai;MEM8(player+0x2D)=1;MEM32(config+0x58+0x84+slot*4)=0xffffffffu;
        /* All-human boards skip the native strategy planner's Init. Creating
         * an AI controller alone leaves it idle forever. Initialize the same
         * planner used by ordinary offline bots before its first request. */
        extern void sub_0027A750(void),sub_0027ACE0(void);
        g_esp=scratch;PUSH32(g_esp,0);sub_0027A750();uint32_t planner=g_eax;
        if(guest_object(planner)&&!MEM8(planner)){g_esp=scratch;g_ecx=planner;PUSH32(g_esp,0);sub_0027ACE0();}
        MEM8(MEM32(0x5B3AC8)+0x27C)=1;
        /* Continue this turn through the native planner once board movement
         * settles. Do not call Game_BeginTurn: it would heal a second time. */
        if(current)online_ai_continue_pending|=1u<<slot;
        fprintf(stderr,"[ONLINE AI] player=%u native strategy AI active; current=%d\n",slot+1,current);
    }
    online_guest_restore(&saved);
}
static void wrath_online_continue_ai(void){
    if(!online_ai_continue_pending)return;
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
    uint32_t state=guest_object(config)?MEM32(config+0x274):0,manager=MEM32(0x5B3AC8);
    if(!guest_object(state)||!guest_object(manager))return;
    unsigned slot=MEM32(state+4);online_ai_continue_pending&=slot<4?1u<<slot:0;
    if(!online_ai_continue_pending)return;
    uint32_t phase=MEM32(manager+0x1338);
    /* PreBeginTurn already invokes the controller's ordinary BeginTurn. */
    if(phase==0x5828D8){online_ai_continue_pending=0;return;}
    if(phase!=0x582900)return;
    uint32_t players=MEM32(config+0x280),ai=guest_object(players)?MEM32(players+slot*0x68+0x28):0;
    if(!guest_object(ai)||!MEM8(ai+4))return;
    extern void sub_002AF660(void);OnlineGuest saved=online_guest_save();
    online_ai_continue_pending=0;g_esp-=1024;g_ecx=ai;PUSH32(g_esp,0);sub_002AF660();online_guest_restore(&saved);
    fprintf(stderr,"[ONLINE AI] player=%u continuing current turn with native planner\n",slot+1);
}
/* A controller's input stream becomes -1 when a human leaves. Keep the
 * arena identity for that actor, while native AI still receives stream -1.
 * Only a disconnected seat may make this transition; other identity changes
 * remain visible to the strict primary-fighter verification. */
static uint32_t summon_identity(uint32_t object);
static uint32_t wrath_online_fighter_identity(uint32_t object){
    extern unsigned wrath_netlab_live_players(void);extern uint32_t wrath_netlab_frame(void);
    uint32_t actual=MEM32(object+0x498),scene=MEM32(0x5A793C),type=MEM32(object);
    static struct {uint32_t object,type,stream;} identities[64];static unsigned used;
    static uint32_t old_scene,last_frame;uint32_t frame=wrath_netlab_frame();unsigned live=wrath_netlab_live_players();
    if(!live)return actual;
    uint32_t spirit=summon_identity(object);if(spirit)return 0x40000000u|spirit;
    if(scene!=old_scene||frame<last_frame){used=0;old_scene=scene;}last_frame=frame;
    for(unsigned i=0;i<used;i++)if(identities[i].object==object&&identities[i].type==type){
        if(actual==0xffffffffu&&!(live&(1u<<(identities[i].stream^2u))))return identities[i].stream;
        return actual;
    }
    if(actual<4&&used<64){identities[used].object=object;identities[used].type=type;identities[used++].stream=actual;}
    /* Two AI fighters may share both class and stream -1. Their native arena
     * seats distinguish them and also identify the owner of a summoned spirit. */
    uint32_t arena=MEM32(0x5AD9FC);
    if(actual==0xffffffffu&&guest_object(arena)&&(MEM32(arena+0xC)&0x40000u)){
        for(unsigned side=0;side<2;side++)if(MEM32(arena+0x4F4+side*4)==object)return 0x20000000u|side;
    }
    return actual;
}
static void wrath_online_fighter_ai(uint32_t object){
    extern unsigned wrath_netlab_live_players(void);unsigned live=wrath_netlab_live_players();int stream=(int)MEM32(object+0x498);if(!live||stream<0||stream>3||(live&(1u<<(stream^2))))return;
    extern void sub_0012D530(void),sub_0012F200(void),sub_0012F2D0(void);OnlineGuest saved=online_guest_save();
    if(!MEM32(object+0x1184)){g_esp=saved.r[3]-512;g_ecx=object;PUSH32(g_esp,0);sub_0012F2D0();}
    g_esp=saved.r[3]-512;PUSH32(g_esp,0xffffffffu);PUSH32(g_esp,0);g_ecx=object;sub_0012D530();g_esp=saved.r[3]-512;PUSH32(g_esp,1);PUSH32(g_esp,0);g_ecx=object;sub_0012F200();
    fprintf(stderr,"[ONLINE AI] combat stream=%d native controller=%08X\n",stream,MEM32(object+0x1184));online_guest_restore(&saved);
}
static uint32_t sync_pad_handles[4];
void sub_004BF876(void)
{
    extern void original_xinput_open(void);extern int wrath_netlab_enabled(void);
    uint32_t port=MEM32(g_esp+8);original_xinput_open();
    /* The laboratory uses OHCI0: its physical ports enumerate as guest slots
     * 2 and 3. Report-provider slots remain the physical pad indices 0 and 1. */
    if(wrath_netlab_enabled()&&port<4&&g_eax){sync_pad_handles[port^2u]=g_eax;fprintf(stderr,"[NET LAB] guest pad open port=%u report=%u handle=%08X\n",port,port^2u,g_eax);}
}
void sub_004BF8D8(void)
{
    extern void original_xinput_state(void);extern int wrath_netlab_state(int,uint8_t *);
    uint32_t handle=MEM32(g_esp+4),output=MEM32(g_esp+8);
    original_xinput_state();
    /* Sample the agreed report at the guest API boundary, rather than at an
     * asynchronous USB interrupt whose timing differs between host processes. */
    if(output)for(int i=0;i<4;i++)if(handle&&sync_pad_handles[i]==handle){if(wrath_netlab_state(i,(uint8_t *)XBOX_PTR(output)))g_eax=0;break;}
}
static uint32_t sync_characters[64],sync_character_count;
static uint32_t sync_board_characters[128],sync_board_count;
void wrath_sync_board_character(uint32_t object){
    extern int wrath_netlab_verify(void);
    if(!wrath_netlab_verify()&&!getenv("RECOMP_BOARD_STATE_TRACE"))return;
    for(uint32_t i=0;i<sync_board_count;i++)if(sync_board_characters[i]==object)return;
    if(sync_board_count<128)sync_board_characters[sync_board_count++]=object;
}
void wrath_sync_character(uint32_t object)
{
    if(getenv("WRATH_TEST_AUX_CENSUS_DELAY")&&(int)MEM32(object+0x498)==-1){
        extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");
        static uint32_t delayed_until;
        if(slot&&atoi(slot)){
            if(!delayed_until){delayed_until=wrath_netlab_frame()+3;fprintf(stderr,"[FIGHTER TEST] delaying helper census until frame %u\n",delayed_until);}
            if(wrath_netlab_frame()<delayed_until)return;
        }
    }
    wrath_online_fighter_identity(object);
    wrath_online_fighter_ai(object);
    static int enabled=-1;
    extern int wrath_netlab_verify(void);
    if(enabled<0)enabled=getenv("RECOMP_STATE_TRACE")!=NULL||wrath_netlab_verify();
    if(!enabled)return;
    for(uint32_t i=0;i<sync_character_count;i++)if(sync_characters[i]==object)return;
    if(sync_character_count<64)sync_characters[sync_character_count++]=object;
}
/* Isolated regression driver: never enabled by the normal launcher. It sends
 * ordinary native board move commands on a live board, including both turns. */
static void wrath_test_board_moves(void){
    if(getenv("WRATH_TEST_SPELL_KIND"))return;
    extern uint32_t wrath_netlab_frame(void);uint32_t frame=wrath_netlab_frame();
    if(!getenv("WRATH_TEST_BOARD_MOVES")||frame<300||frame>2400||frame%300)return;
    uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0,state=guest_object(config)?MEM32(config+0x274):0;
    uint32_t turn=guest_object(state)?MEM32(state+4):255,manager=MEM32(0x5B3AC8),map=guest_object(manager)?MEM32(manager+0x2A4):0;
    if(!guest_object(map)||turn>3)return;const char *hold=getenv("WRATH_TEST_HOLD_SLOT");if(hold&&turn==(unsigned)atoi(hold))return;uint32_t player_base=MEM32(config+0x280),control=guest_object(player_base)?MEM32(player_base+turn*0x68+0x28):0;if(guest_object(control)&&MEM8(control+4))return;uint32_t count=MEM32(manager+0x2F8),units=MEM32(manager+0x2FC),base=MEM32(map+0x134),hexcount=MEM32(map+0x114);
    for(uint32_t i=0;i<count;i++){
        uint32_t unit=MEM32(units+i*4),hex=guest_object(unit)?MEM32(unit+0x228):0;
        if(!guest_object(hex)||MEM32(unit+0x518)!=turn)continue;
        for(unsigned j=0;j<6;j++){
            uint32_t id=MEM8(hex+0x19+j),target=base+id*0x70;if(id>=hexcount||MEM8(target)||MEM8(target+4)!=255)continue;
            uint32_t regs[]={g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp,g_seh_ebp};double fp[8];memcpy(fp,g_fp_stack,sizeof fp);int top=g_fp_top,cmp=g_fp_cmp,cc=g_fp_cc;uint16_t cw=g_fp_control_word;
            int saved_scope=sync_frame_scope;sync_frame_scope=1;
            g_esp-=512;PUSH32(g_esp,target);PUSH32(g_esp,unit);PUSH32(g_esp,0);g_ecx=manager;sub_00278350();
            extern void sub_00272C40(void);const char *local_slot=getenv("WRATH_NET_SLOT");if(!local_slot||(unsigned)atoi(local_slot)==turn){g_ecx=manager;PUSH32(g_esp,0);sub_00272C40();}sync_frame_scope=saved_scope;
            g_eax=regs[0];g_ecx=regs[1];g_edx=regs[2];g_esp=regs[3];g_ebx=regs[4];g_esi=regs[5];g_edi=regs[6];g_ebp=regs[7];g_seh_ebp=regs[8];memcpy(g_fp_stack,fp,sizeof fp);g_fp_top=top;g_fp_cmp=cmp;g_fp_cc=cc;g_fp_control_word=cw;
            fprintf(stderr,"[BOARD TEST] native move player=%u frame=%u from=%u to=%u\n",turn,frame,MEM8(hex+0x18),id);return;
        }
    }
    fprintf(stderr,"[BOARD TEST] no available adjacent move turn=%u frame=%u\n",turn,frame);
}
static void wrath_test_board_collision(void){
    extern uint32_t wrath_netlab_frame(void);uint32_t frame=wrath_netlab_frame();if(!getenv("WRATH_TEST_BOARD_COLLISION")||!sync_board_count)return;
    const char *bot=getenv("WRATH_TEST_BOT_COLLISION");static int bot_committed;
    if(bot){const char *local=getenv("WRATH_NET_SLOT");if(local&&atoi(local)&&frame<610)return;uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0,state=guest_object(config)?MEM32(config+0x274):0;if(getenv("WRATH_TEST_BOT_DEFENDER")&&frame>=610&&guest_object(state))MEM32(state+4)=(unsigned)atoi(bot);if(bot_committed||frame<(getenv("WRATH_TEST_BOT_DEFENDER")?610:300)||!guest_object(state)||MEM32(state+4)!=(unsigned)atoi(bot))return;bot_committed=1;}
    else if(frame!=199&&frame!=300)return;
    unsigned attacking_slot=bot?(unsigned)atoi(bot):0,defending_slot=bot?(getenv("WRATH_TEST_BOT_DEFENDER")?(unsigned)atoi(getenv("WRATH_TEST_BOT_DEFENDER")):0):1;
    uint32_t manager=MEM32(0x5B3AC8),count=MEM32(manager+0x2F8),units=MEM32(manager+0x2FC),attacker=0,defender=0;
    for(unsigned i=0;i<count;i++){uint32_t unit=MEM32(units+i*4);if(!guest_object(unit))continue;if(getenv("WRATH_TEST_COLLISION_CREATURE")&&MEM32(unit+0x51C)!=(unsigned)atoi(getenv("WRATH_TEST_COLLISION_CREATURE")))continue;if(MEM32(unit+0x518)==attacking_slot&&!attacker)attacker=unit;if(MEM32(unit+0x518)==defending_slot&&!defender)defender=unit;if(attacker&&defender)break;}
    if(!attacker||!defender)return;uint32_t target=MEM32(defender+0x228);
    if(!bot&&frame==199){if(getenv("WRATH_NET_SLOT")&&atoi(getenv("WRATH_NET_SLOT"))){MEM32(attacker+0x228)=target;fprintf(stderr,"[COLLISION TEST] injected early arrival onto occupied tile\n");}return;}
    fprintf(stderr,"[COLLISION TEST] committing occupied tile; attacker=%08X defender=%08X types=%u,%u\n",attacker,defender,MEM32(attacker+0x51C),MEM32(defender+0x51C));
    OnlineGuest saved=online_guest_save();g_esp-=512;if(bot){extern void sub_00277FD0(void);PUSH32(g_esp,defender);PUSH32(g_esp,attacker);PUSH32(g_esp,0);g_ecx=manager;sub_00277FD0();}else{PUSH32(g_esp,target);PUSH32(g_esp,attacker);PUSH32(g_esp,0);g_ecx=manager;sub_00278350();}online_guest_restore(&saved);
}
#include "pc_board_teleport_test.inc"
/* Raw matrix writes bypass the native spatial index and the model's cached
 * geometry. Preserve those notifications when adopting the host's pose. */
static void wrath_board_adopt_pose(uint32_t unit,const uint32_t *pose,int wake){
    static const unsigned offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};
    unsigned active=MEM8(unit+0x1D2);
    int changed=0;for(unsigned j=0;j<12;j++)changed|=MEM32(unit+0x160+offsets[j])!=pose[j];
    if(!changed)return;
    uint32_t vtable=MEM32(unit);recomp_func_t setter=guest_object(vtable)?recomp_lookup(MEM32(vtable+0x1FC)):NULL;
    if(!setter){fprintf(stderr,"[BOARD MOTION] missing native pose setter\n");ExitProcess(81);}
    OnlineGuest saved=online_guest_save();g_esp-=2048;uint32_t matrix=g_esp;
    memcpy((void *)XBOX_PTR(matrix),(const void *)XBOX_PTR(unit+0x160),64);
    for(unsigned j=0;j<12;j++)MEM32(matrix+offsets[j])=pose[j];
    g_ecx=unit;PUSH32(g_esp,matrix);PUSH32(g_esp,0);setter();
    uint32_t model=MEM32(unit+0x334);
    if(wake&&active&&guest_object(model)){
        extern void sub_002DFC50(void);
        g_esp=matrix-512;g_ecx=model;PUSH32(g_esp,0);sub_002DFC50();
    }
    MEM8(unit+0x1D2)=(uint8_t)active;
    online_guest_restore(&saved);
}
static void wrath_board_model_hidden(uint32_t unit,int hidden){
    uint32_t model=MEM32(unit+0x334);if(!guest_object(model)||(MEM8(model+0x1C5)!=0)==hidden)return;
    extern void sub_002DFB10(void),sub_002DFC50(void);
    OnlineGuest saved=online_guest_save();g_esp-=512;g_ecx=model;PUSH32(g_esp,0);
    if(hidden)sub_002DFB10();else sub_002DFC50();
    MEM8(unit+0x1D2)=!hidden;online_guest_restore(&saved);
}
#include "pc_board_visuals.inc"
/* The optional probe displaces only the isolated client's first unit. Its
 * logical tile stays unchanged, exercising the gap missed by tile-only tests. */
static uint32_t wrath_test_board_visual_drift(uint32_t count,uint32_t units){
    extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");
    if(!getenv("WRATH_TEST_BOARD_VISUAL_DRIFT")||!slot||!atoi(slot)||!count||wrath_netlab_frame()!=599)return 0;
    uint32_t unit=MEM32(units),pose[12];static const unsigned offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};
    for(unsigned j=0;j<12;j++)pose[j]=MEM32(unit+0x160+offsets[j]);
    float x=MEMF(unit+0x190)+3000.0f;memcpy(pose+9,&x,4);wrath_board_adopt_pose(unit,pose,1);MEM32(unit+0x4E4)=0xFFFFFFFF;MEM8(unit+0x4DA)=0;MEM8(unit+0x1D2)=0;MEM32(unit+0x630)=5;MEMF(unit+0x634)=0.0f;for(unsigned j=0;j<3;j++)MEMF(unit+0x620+j*4)=3000.0f+j;
    fprintf(stderr,"[BOARD VISUAL TEST] injected client pose drift without changing its tile\n");return unit;
}
static uint32_t wrath_test_board_visibility(uint32_t count,uint32_t units){
    extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame();
    if(!getenv("WRATH_TEST_BOARD_VISIBILITY")||!count||(frame!=650&&frame!=651))return 0;
    const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);
    uint32_t unit=MEM32(units+(count-1)*4),model=guest_object(unit)?MEM32(unit+0x334):0;
    if(!guest_object(model))return 0;
    wrath_board_model_hidden(unit,(frame==650)^client);
    if(client&&frame==650){
        static const unsigned offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};uint32_t pose[12];
        for(unsigned j=0;j<12;j++)pose[j]=MEM32(unit+0x160+offsets[j]);
        float x=MEMF(unit+0x190)+3000.0f;memcpy(pose+9,&x,4);wrath_board_adopt_pose(unit,pose,1);
    }
    return unit;
}
static void wrath_sync_board_motion(void){
    extern int wrath_netlab_board_motion(uint32_t,uint32_t *,unsigned char *,unsigned);
    uint32_t manager=MEM32(0x5B3AC8);if(!sync_board_count||!guest_object(manager))return;
    uint32_t count=MEM32(manager+0x2F8),units=MEM32(manager+0x2FC),map=MEM32(manager+0x2A4);
    if(count>128||!guest_object(units)||!guest_object(map))return;
    uint32_t base=MEM32(map+0x134),hexes=MEM32(map+0x114);if(hexes>256||!guest_object(base))return;
    uint32_t visual_probe=wrath_test_unit_visuals(units,count);
    uint32_t injected=wrath_test_board_visual_drift(count,units);unsigned injected_active=0;
    uint32_t visibility_test=wrath_test_board_visibility(count,units);
    uint32_t playback_probe=0;
    {extern uint32_t wrath_netlab_frame(void);const char *slot=getenv("WRATH_NET_SLOT");
     if(getenv("WRATH_TEST_BOARD_PLAYBACK")&&slot&&atoi(slot)&&count&&wrath_netlab_frame()==650){
        playback_probe=MEM32(units);uint32_t model=MEM32(playback_probe+0x334);
        if(guest_object(model)){wrath_board_model_hidden(playback_probe,1);MEM8(playback_probe+0x1D2)=1;MEMF(model+0x19C)=300.0f;MEMF(model+0x1A4)=7.0f;MEM8(model+0x1A0)^=1;MEM8(model+0x1C4)^=1;}
        MEM8(playback_probe+0x4E0)=1;MEMF(playback_probe+0x588)=9.0f;MEMF(playback_probe+0x600)=0.0f;
        fprintf(stderr,"[BOARD PLAYBACK TEST] injected stale same-action animation and fade\n");
     }}
    uint32_t camera_test=0;{extern uint32_t wrath_netlab_frame(void);if(getenv("WRATH_TEST_BOARD_CAMERA_CULL")&&wrath_netlab_frame()==650&&count){camera_test=MEM32(units);const char *slot=getenv("WRATH_NET_SLOT");int client=slot&&atoi(slot);wrath_board_model_hidden(camera_test,!client);if(client)MEM8(camera_test+0x1D2)=1;}}

    uint32_t absent_test=0;
    {extern uint32_t wrath_netlab_frame(void);static uint32_t saved_tiles[2];
     unsigned frame=wrath_netlab_frame();const char *slot=getenv("WRATH_NET_SLOT");
     if(getenv("WRATH_TEST_BOARD_ABSENT_TILE")&&count&&(frame==650||frame==651)){
         absent_test=MEM32(units+(count-1)*4);
         if(!slot||!atoi(slot))for(unsigned j=0;j<2;j++){
             if(frame==650){saved_tiles[j]=MEM32(absent_test+0x228+j*4);MEM32(absent_test+0x228+j*4)=0;}
             else MEM32(absent_test+0x228+j*4)=saved_tiles[j];
         }
     }}
    static const unsigned pose[]={0,4,8,16,20,24,32,36,40,48,52,56};uint32_t states[128][55]={{0}},old_hex[128]={0};unsigned char occupancy[256];
    for(unsigned i=0;i<hexes;i++)occupancy[i]=MEM8(base+i*0x70+4);
    for(unsigned i=0;i<count;i++){
        uint32_t unit=MEM32(units+i*4);if(!guest_object(unit))continue;
        states[i][37]=MEM32(unit+0x514);states[i][38]=MEM8(unit+0x4DC)|(MEM8(unit+0x4DE)<<8)|(MEM8(unit+0x4DF)<<16)|((uint32_t)MEM8(unit+0x1D4)<<24);states[i][40]=255;{uint32_t gates=MEM32(unit+0x240),gate_list=MEM32(unit+0x244),focus=MEM32(unit+0x264);if(MEM8(unit+0x1D4)&&gates<=256&&focus<gates&&guest_object(gate_list))states[i][40]=MEM8(gate_list+focus*12+2);}states[i][39]=MEM32(unit+0x500);states[i][33]=MEM8(unit+0x4DA);states[i][34]=MEM8(unit+0x4DB);states[i][35]=MEM32(unit+0x510);states[i][36]=MEM32(unit+0x518);states[i][32]=MEM32(unit+0x4E4);states[i][0]=MEM32(unit);states[i][1]=MEM32(unit+0x504);states[i][2]=MEM32(unit+0x508);
        for(unsigned j=0;j<2;j++){uint32_t hex=MEM32(unit+0x228+j*4);states[i][3+j]=guest_object(hex)?MEM8(hex+0x18):255;}
        for(unsigned j=0;j<12;j++)states[i][5+j]=MEM32(unit+0x160+pose[j]);
        /* Native archive restore leaves the destination vector uninitialized
         * while idle. Only move/arrival/lerp actions (3,4,6) consume it. */
        uint32_t action=MEM32(unit+0x630);states[i][25]=action==3||action==4||action==6;
        for(unsigned j=0;j<3;j++){if(states[i][25])states[i][17+j]=MEM32(unit+0x610+j*4);states[i][20+j]=MEM32(unit+0x1F0+j*4);}
        /* A corrected matrix must not leave a different local action/facing
         * controller to pull the creature back on the next native tick. */
        states[i][26]=action;states[i][27]=MEM32(unit+0x634);states[i][28]=3|((uint32_t)MEM8(unit+0x1D0)<<8)|((uint32_t)MEM8(unit+0x4DD)<<16); /* explicit hide/animation lock, not camera culling */
        uint32_t model=MEM32(unit+0x334);/* The model hidden bit is camera/fade state, not unit existence.
         * Never impose the host camera's culling result on a guest. */
        if(!guest_object(model)||states[i][3]==255||!states[i][33])states[i][28]|=4;
        if(getenv("WRATH_TEST_BOARD_VISIBILITY")){if(guest_object(model)&&MEM8(model+0x1C5))states[i][28]|=4;else states[i][28]&=~4u;}
        for(unsigned j=0;j<3;j++){float v=MEMF(unit+0x620+j*4);if(!isfinite(v)||fabsf(v)>1000000)states[i][28]&=~1u;}
        if(states[i][28]&1)for(unsigned j=0;j<3;j++)states[i][29+j]=MEM32(unit+0x620+j*4);
        states[i][48]=MEM16(unit+0x4E8);states[i][49]=MEM8(unit+0x4E0);
        states[i][50]=MEM32(unit+0x580);states[i][51]=MEM32(unit+0x584);states[i][52]=MEM32(unit+0x588);states[i][53]=MEM32(unit+0x600);states[i][54]=MEM32(unit+0x604);
        if(guest_object(model)){
            states[i][41]=1;states[i][42]=MEM16(model+0x1B4)|(MEM8(model+0x1A0)<<16)|((uint32_t)MEM8(model+0x1C4)<<24);
            states[i][43]=MEM32(model+0x19C);states[i][44]=MEM32(model+0x1A4);
            states[i][45]=MEM32(model+0x1BC);states[i][46]=MEM32(model+0x1C0);states[i][47]=MEM32(model+0x1B8);
        }
        old_hex[i]=states[i][3];states[i][23]=MEM32(unit+0x1E0);states[i][24]=MEM32(unit+0x1E4);
    }
    if(wrath_netlab_board_motion(count,&states[0][0],occupancy,hexes)){
        for(unsigned i=0;i<hexes;i++)MEM8(base+i*0x70+4)=occupancy[i];
        for(unsigned i=0;i<count;i++){
            uint32_t unit=MEM32(units+i*4);if(!guest_object(unit))continue;
            int revived=online_board_visual_unit[i]==unit?!online_board_visual_alive[i]&&states[i][33]:!MEM8(unit+0x4DA)&&states[i][33];
            int shown=MEM8(unit+0x1D0)&&!(states[i][28]&0x100);
            if(!getenv("WRATH_TEST_LEGACY_UNIT_VISUALS")){MEM8(unit+0x1D0)=(uint8_t)(states[i][28]>>8);MEM8(unit+0x4DD)=(uint8_t)(states[i][28]>>16);}
            if(old_hex[i]!=states[i][3])fprintf(stderr,"[BOARD MOTION] corrected unit=%u tile=%u to=%u\n",i,old_hex[i],states[i][3]);
            if(states[i][33]&&!MEM8(unit+0x4DA)&&states[i][3]<hexes){
                extern void sub_0028EA30(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;PUSH32(g_esp,base+states[i][3]*0x70);PUSH32(g_esp,0);sub_0028EA30();online_guest_restore(&saved);
            }
            MEM8(unit+0x4DA)=(uint8_t)states[i][33];MEM8(unit+0x4DB)=(uint8_t)states[i][34];MEM32(unit+0x510)=states[i][35];MEM32(unit+0x518)=states[i][36];MEM32(unit+0x514)=states[i][37];MEM8(unit+0x4DC)=(uint8_t)states[i][38];MEM8(unit+0x4DE)=(uint8_t)(states[i][38]>>8);MEM8(unit+0x4DF)=(uint8_t)(states[i][38]>>16);MEM32(unit+0x500)=states[i][39];
            MEM32(unit+0x504)=states[i][1];MEM32(unit+0x508)=states[i][2];
            /* 255 is the authoritative absence of a tile (including defeated
             * actors restored after combat), not a request to keep our tile. */
            for(unsigned j=0;j<2;j++)MEM32(unit+0x228+j*4)=states[i][3+j]<hexes?base+states[i][3+j]*0x70:0;
            int hidden=(states[i][28]&6)==6;
            if(unit==injected)injected_active=MEM8(unit+0x1D2);
            wrath_board_adopt_pose(unit,&states[i][5],!hidden);
            if(states[i][28]&2){
                if(hidden)wrath_board_model_hidden(unit,1);
                else if(getenv("WRATH_TEST_BOARD_VISIBILITY")||MEM8(unit+0x1D2))wrath_board_model_hidden(unit,0);
            }
            for(unsigned j=0;j<3;j++){if(states[i][25])MEM32(unit+0x610+j*4)=states[i][17+j];MEM32(unit+0x1F0+j*4)=states[i][20+j];}
            unsigned gate_open=states[i][38]>>24;
            if(gate_open&&!MEM8(unit+0x1D4)&&states[i][3]<hexes){extern void sub_00292F30(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;PUSH32(g_esp,0);sub_00292F30();online_guest_restore(&saved);}
            if(!gate_open&&MEM8(unit+0x1D4)){unsigned structure=old_hex[i]<hexes?MEM8(base+old_hex[i]*0x70+3):255;uint32_t list=MEM32(manager+0x308);if(structure<MEM32(manager+0x304)&&guest_object(list)){uint32_t gate=MEM32(list+structure*4);if(guest_object(gate)&&MEM32(gate)==0x541F18){extern void sub_0029B220(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=gate;PUSH32(g_esp,0);PUSH32(g_esp,0);sub_0029B220();online_guest_restore(&saved);}}MEM8(unit+0x1D4)=0;}
            if(gate_open&&states[i][40]<hexes){uint32_t list=MEM32(unit+0x244),n=MEM32(unit+0x240),focus=MEM32(unit+0x264);unsigned local=guest_object(list)&&focus<n&&n<=256?MEM8(list+focus*12+2):255;if(local!=states[i][40]){extern void sub_00290780(void),sub_0028F590(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;PUSH32(g_esp,states[i][40]);PUSH32(g_esp,0);sub_00290780();g_esp=saved.r[3]-2048;g_ecx=unit;PUSH32(g_esp,0);sub_0028F590();online_guest_restore(&saved);}}
            /* The action may already match even though this peer never built its
             * model. Let the native animation entry recreate local resources. */
            if(states[i][32]<32&&(MEM32(unit+0x4E4)!=states[i][32]||(states[i][41]&&!guest_object(MEM32(unit+0x334))))){
                extern void sub_00291C50(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=unit;
                PUSH32(g_esp,0x3F800000);PUSH32(g_esp,0);PUSH32(g_esp,0x3F800000);PUSH32(g_esp,1);PUSH32(g_esp,states[i][32]);PUSH32(g_esp,0);sub_00291C50();online_guest_restore(&saved);
            }
            /* Reconcile the native player, not just the board action ID. A client
             * can already have the right ID while its one-shot still loops. */
            uint32_t model=MEM32(unit+0x334);
            if(states[i][41]&&guest_object(model)){
                unsigned clip=states[i][42]&65535,loop=(states[i][42]>>16)&255;
                float phase;memcpy(&phase,&states[i][43],4);
                int seek=MEM16(model+0x1B4)!=clip||MEM8(model+0x1A0)!=loop||fabsf(MEMF(model+0x19C)-phase)>2.0f;
                if(MEM16(model+0x1B4)!=clip||MEM8(model+0x1A0)!=loop){
                    extern void sub_002DFCC0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=model;
                    PUSH32(g_esp,states[i][47]);PUSH32(g_esp,states[i][46]);PUSH32(g_esp,0);PUSH32(g_esp,loop);PUSH32(g_esp,clip);PUSH32(g_esp,0);sub_002DFCC0();online_guest_restore(&saved);
                }
                MEM32(model+0x19C)=states[i][43];MEM32(model+0x1A4)=states[i][44];
                MEM32(model+0x1BC)=states[i][45];MEM32(model+0x1C0)=states[i][46];MEM32(model+0x1B8)=states[i][47];MEM8(model+0x1C4)=(uint8_t)(states[i][42]>>24);
                if(seek&&clip!=65535&&guest_object(MEM32(model+0x124))){
                    extern void sub_000937C0(void);OnlineGuest saved=online_guest_save();g_esp-=2048;g_ecx=MEM32(model+0x124);
                    PUSH32(g_esp,(uint32_t)(int32_t)floorf(phase+0.5f));PUSH32(g_esp,clip);PUSH32(g_esp,0);sub_000937C0();online_guest_restore(&saved);
                }
            }
            MEM16(unit+0x4E8)=(uint16_t)states[i][48];MEM8(unit+0x4E0)=(uint8_t)states[i][49];
            MEM32(unit+0x580)=states[i][50];MEM32(unit+0x584)=states[i][51];MEM32(unit+0x588)=states[i][52];MEM32(unit+0x600)=states[i][53];MEM32(unit+0x604)=states[i][54];
            MEM32(unit+0x630)=states[i][26];MEM32(unit+0x634)=states[i][27];
            if(states[i][28]&1)for(unsigned j=0;j<3;j++)MEM32(unit+0x620+j*4)=states[i][29+j];
            MEM32(unit+0x1E0)=states[i][23];MEM32(unit+0x1E4)=states[i][24];
            if(!getenv("WRATH_TEST_LEGACY_UNIT_VISUALS"))wrath_board_restore_visuals(unit,revived||shown,i);
            online_board_visual_unit[i]=unit;online_board_visual_alive[i]=(uint8_t)states[i][33];

        }
    }
    if(getenv("WRATH_TEST_GATE_BROWSER")){extern uint32_t wrath_netlab_frame(void);unsigned frame=wrath_netlab_frame();if(frame==950||frame==1050){unsigned open=0;for(unsigned i=0;i<count;i++)open+=MEM8(MEM32(units+i*4)+0x1D4)!=0;int ok=frame==950?open>0:open==0;fprintf(stderr,"[GATE TEST] frame=%u open=%u matched=%d\n",frame,open,ok);if(!ok)ExitProcess(83);}}
    if(visual_probe){
        const char *test=getenv("WRATH_TEST_UNIT_VISUALS");uint32_t model=MEM32(visual_probe+0x334);
        int ok=!strcmp(test,"resurrect")?guest_object(model)&&!MEM8(model+0x1C5)&&!MEM8(visual_probe+0x1D0)&&!MEM8(visual_probe+0x4DD):MEM8(visual_probe+0x4DE)&&wrath_board_script_playing(MEM32(visual_probe+0x4BC));
        fprintf(stderr,"[UNIT VISUAL TEST] %s matched=%d kind=%u\n",test,ok,MEM32(visual_probe+0x51C));if(!ok)ExitProcess(83);
    }
    if(playback_probe){
        uint32_t model=MEM32(playback_probe+0x334);int ok=guest_object(model);
        if(ok)ok=MEM32(model+0x19C)==states[0][43]&&MEM32(model+0x1A4)==states[0][44]&&MEM8(model+0x1A0)==((states[0][42]>>16)&255)&&MEM8(model+0x1C4)==(states[0][42]>>24);
        ok&=guest_object(model)&&!MEM8(model+0x1C5);
        ok&=MEM8(playback_probe+0x4E0)==states[0][49]&&MEM32(playback_probe+0x588)==states[0][52]&&MEM32(playback_probe+0x600)==states[0][53];
        fprintf(stderr,"[BOARD PLAYBACK TEST] native playback and fade recovered=%d\n",ok);if(!ok)ExitProcess(84);
    }
    if(injected){
        int hidden=(states[0][28]&6)==6;
        int ok=MEM8(injected+0x1D2)==injected_active; /* pose adoption preserves native sleep/wake state */
        for(unsigned j=0;j<12;j++)ok&=MEM32(injected+0x160+pose[j])==states[0][5+j];
        ok&=MEM32(injected+0x4E4)==states[0][32]&&MEM8(injected+0x4DA)==states[0][33];
        ok&=MEM32(injected+0x630)==states[0][26]&&MEM32(injected+0x634)==states[0][27];
        if(states[0][28]&1)for(unsigned j=0;j<3;j++)ok&=MEM32(injected+0x620+j*4)==states[0][29+j];
        uint32_t model=MEM32(injected+0x334);if(guest_object(model)&& (hidden||injected_active))ok&=(MEM8(model+0x1C5)!=0)==hidden;
        fprintf(stderr,"[BOARD VISUAL TEST] recovered pose, host model visibility and render notification=%d\n",ok);
        if(!ok)ExitProcess(81);
    }
    if(absent_test){extern uint32_t wrath_netlab_frame(void);
        unsigned index=count-1;int ok=1;
        for(unsigned j=0;j<2;j++)ok&=MEM32(absent_test+0x228+j*4)==(states[index][3+j]<hexes?base+states[index][3+j]*0x70:0);
        fprintf(stderr,"[BOARD ABSENT TILE TEST] frame=%u matched=%d\n",wrath_netlab_frame(),ok);
        if(!ok)ExitProcess(81);
    }
    if(camera_test){const char *slot=getenv("WRATH_NET_SLOT");if(slot&&atoi(slot)){uint32_t model=MEM32(camera_test+0x334);int visible=guest_object(model)&&!MEM8(model+0x1C5);fprintf(stderr,"[BOARD CAMERA TEST] client retained local visibility=%d\n",visible);if(!visible)ExitProcess(82);}}
    if(visibility_test){
        extern uint32_t wrath_netlab_frame(void);uint32_t model=MEM32(visibility_test+0x334);
        int hidden=wrath_netlab_frame()==650,ok=guest_object(model)&&(MEM8(model+0x1C5)!=0)==hidden;
        fprintf(stderr,"[BOARD VISIBILITY TEST] frame=%u host-hidden=%d local-hidden=%u matched=%d\n",wrath_netlab_frame(),hidden,guest_object(model)?MEM8(model+0x1C5):255,ok);
        if(!ok)ExitProcess(81);
    }
    {static FILE *trace;static int checked;if(!checked){const char *path=getenv("RECOMP_BOARD_RENDER_TRACE");checked=1;if(path&&*path)trace=fopen(path,"w");}
     if(trace){extern uint32_t wrath_netlab_frame(void);fprintf(trace,"%u",wrath_netlab_frame());
        for(unsigned i=0;i<count;i++){uint32_t unit=MEM32(units+i*4);for(unsigned j=0;j<12;j++)fprintf(trace,",%08X",MEM32(unit+0x160+pose[j]));fprintf(trace,",%u,%08X",MEM32(unit+0x630),MEM32(unit+0x634));for(unsigned j=0;j<3;j++)fprintf(trace,",%08X",(states[i][28]&1)?MEM32(unit+0x620+j*4):0);}
        fputc('\n',trace);fflush(trace);}}
}
void sub_002D5FF0(void){
    extern void original_spell_target_message(void);
    if(getenv("WRATH_TEST_TELEPORT_MESSAGE")){
        extern uint32_t wrath_netlab_frame(void);
        uint32_t text=MEM32(g_esp+4),spell=g_ecx,kind=MEM32(spell+0x1D0);
        uint32_t effect=kind<8?MEM32(spell+0x1D8+kind*4):0,caster=guest_object(effect)?MEM32(effect+8):0;
        fprintf(stderr,"[SPELL MESSAGE] frame=%u kind=%u phase=%u caster=%u tile=%u enabled=%u text=%.160s\n",wrath_netlab_frame(),kind,kind==4&&guest_object(effect)?MEM32(effect+0x4C):255,guest_object(caster)?MEM32(caster+0x518):255,MEM32(g_esp+8),MEM8(spell+0x215),guest_object(text)?(const char *)XBOX_PTR(text):"invalid");
    }
    original_spell_target_message();
}
#include "pc_online_spells.inc"
#include "pc_online_world.inc"
#include "pc_combat_impacts.inc"
#include "pc_combat_hud.inc"
#include "pc_online_scenery.inc"
#include "pc_online_combat.inc"
#include "pc_online_summons.inc"
/* Online seats have independently selected profiles. The retail name refresh
 * reads the same local profile slot on every machine and overwrites w_nameN.
 * Keep its ordinary setup, then publish the negotiated seat name to both the
 * player record and native HUD name table without changing any saved profile. */
void sub_002AFF60(void){
    extern void original_player_profile_name(void);
    uint32_t player=g_ecx;original_player_profile_name();
    online_player_profile_name(player);
}

#include "pc_online_save.inc"
static void wrath_sync_state_end(void)
{
    /* Combat setup can suspend native board actor ticks before XLaunch.
     * The board still exists: derive phase membership from its live registry,
     * rather than whether an optional actor callback ran on this peer. */
    {
        extern int wrath_netlab_verify(void);
        uint32_t manager=MEM32(0x5B3AC8);
        if(wrath_netlab_verify()&&guest_object(manager)){
            uint32_t count=MEM32(manager+0x2F8),units=MEM32(manager+0x2FC);
            if(count&&count<=128&&guest_object(units)){
                sync_board_count=0;
                for(uint32_t i=0;i<count;i++){
                    uint32_t unit=MEM32(units+i*4);
                    if(guest_object(unit))wrath_sync_board_character(unit);
                }
            }
        }
    }
    if(getenv("RECOMP_FIGHTER_LIFECYCLE_TRACE")){
        static unsigned last=~0u;extern uint32_t wrath_netlab_frame(void);
        if(last!=sync_character_count){fprintf(stderr,"[FIGHTER LIFECYCLE] frame=%u count=%u",wrath_netlab_frame(),sync_character_count);
            for(unsigned i=0;i<sync_character_count;i++)fprintf(stderr," %08X/type=%08X/stream=%d/hp=%.3f",sync_characters[i],MEM32(sync_characters[i]),(int)MEM32(sync_characters[i]+0x498),(double)MEMF(sync_characters[i]+0x140));fputc('\n',stderr);last=sync_character_count;}
    }
    wrath_test_temple_victory();
    if(sync_character_count>=2&&getenv("WRATH_TEST_COMBAT_FINISH")){
        static int finished;extern uint32_t wrath_netlab_frame(void);
        if(!finished&&wrath_netlab_frame()>=(getenv("WRATH_TEST_FINISH_FRAME")?(unsigned)atoi(getenv("WRATH_TEST_FINISH_FRAME")):1500u)&&wrath_netlab_frame()%120==0){const char *slot=getenv("WRATH_NET_SLOT");if(slot&&!atoi(slot)){
            extern void original_character_health(void);OnlineGuest saved=online_guest_save();uint32_t fighter=sync_characters[1];for(unsigned i=0;i<sync_character_count;i++)if(MEM32(sync_characters[i]+0x498)==(getenv("WRATH_TEST_LOSER_STREAM")?(unsigned)atoi(getenv("WRATH_TEST_LOSER_STREAM")):3u))fighter=sync_characters[i];float damage=-(MEMF(fighter+0x140)+1.0f);uint32_t damage_bits;memcpy(&damage_bits,&damage,4);
            g_esp-=1024;PUSH32(g_esp,0);PUSH32(g_esp,0);PUSH32(g_esp,damage_bits);PUSH32(g_esp,0);g_ecx=fighter;original_character_health();online_guest_restore(&saved);
            finished=MEMF(fighter+0x140)<=0;fprintf(stderr,"[FINISH TEST] native damage fighter=%08X stream=%u health=%.3f frame=%u\n",fighter,MEM32(fighter+0x498),(double)MEMF(fighter+0x140),wrath_netlab_frame());
        }}
    }
    /* Startup membership arrives before restored board data finishes loading.
     * Initialize its native AI only after real world actors have ticked. */
    if(sync_board_count)wrath_test_online_spell();
    if(sync_board_count)wrath_online_checkpoint();
    if(sync_board_count)wrath_online_board_world();
    if(sync_board_count)wrath_online_board_selector();
    if(sync_board_count)wrath_online_board_overlay();
    if(sync_board_count)online_spells_frame();
    if(sync_board_count&&online_pending_membership)wrath_online_apply_membership(online_pending_membership);
    if(sync_board_count)wrath_online_continue_ai();
    wrath_test_board_moves();
    wrath_test_board_teleport();
    static FILE *detail;static int detail_checked;
    if(!detail_checked){const char *path=getenv("RECOMP_NET_DETAIL_TRACE");detail_checked=1;if(path&&*path)detail=fopen(path,"w");}
    static FILE *trace;static int checked;static unsigned frame;
    if(!checked){const char *path=getenv("RECOMP_STATE_TRACE");checked=1;if(path&&*path){trace=fopen(path,"w");if(trace)fputs("frame,characters,state_hash,states\n",trace);}}
    extern int wrath_netlab_verify(void);extern void wrath_netlab_verify_state(uint32_t,uint32_t);
    if(!trace&&!wrath_netlab_verify()&&!getenv("RECOMP_BOARD_STATE_TRACE"))return;
    if(wrath_netlab_verify()&&getenv("WRATH_NET_LAB_RECONCILE"))wrath_sync_summons();
    wrath_combat_hud_test_damage();
    if(wrath_netlab_verify()&&getenv("WRATH_NET_LAB_RECONCILE")){
        static const unsigned offsets[]={0,4,8,16,20,24,32,36,40,48,52,56};
        uint32_t snapshots[64][39]={{0}},bodies[64]={0},velocities[64]={0};
        static const unsigned velocity_offsets[]={0,4,8,0x10,0x14,0x18,0x20,0x24,0x28};
        for(uint32_t i=0;i<sync_character_count;i++){
            uint32_t object=sync_characters[i],physics=MEM32(object+0x3C0);
            snapshots[i][0]=MEM32(object);snapshots[i][1]=MEM32(object+0x140);snapshots[i][2]=wrath_online_fighter_identity(object);
            if(physics>=0x10000&&physics<0x3fff000)bodies[i]=MEM32(physics+0x138);
            if(bodies[i]>=0x10000&&bodies[i]<0x3fff000)for(unsigned j=0;j<12;j++)snapshots[i][j+3]=MEM32(bodies[i]+offsets[j]);
            for(unsigned j=0;j<12;j++)snapshots[i][j+15]=MEM32(object+0x160+offsets[j]); /* IObject::GetWorldMatrix */
            for(unsigned j=0;j<3;j++)snapshots[i][j+27]=MEM32(object+0x80+j*4); /* queued motion in TickPhysics */
            velocities[i]=MEM32(object+0x90); /* instantaneous/average velocity history */
            if(velocities[i]>=0x10000&&velocities[i]<0x3fff000)for(unsigned j=0;j<9;j++)snapshots[i][j+30]=MEM32(velocities[i]+velocity_offsets[j]);
        }
        extern int wrath_netlab_reconcile(uint32_t,uint32_t *);
        if(wrath_netlab_reconcile(sync_character_count,&snapshots[0][0]))for(uint32_t i=0;i<sync_character_count;i++){
            MEM32(sync_characters[i]+0x140)=snapshots[i][1];
            if(bodies[i]>=0x10000&&bodies[i]<0x3fff000)for(unsigned j=0;j<12;j++)MEM32(bodies[i]+offsets[j])=snapshots[i][j+3];
            uint32_t object=sync_characters[i],vtable=MEM32(object);recomp_func_t setter=guest_object(vtable)?recomp_lookup(MEM32(vtable+0x1FC)):NULL;
            int moved=0;
            for(unsigned j=0;j<12;j++)moved|=MEM32(object+0x160+offsets[j])!=snapshots[i][j+15];
            if(setter&&moved){
                OnlineGuest saved=online_guest_save();g_esp-=2048;uint32_t matrix=g_esp;
                memcpy((void *)XBOX_PTR(matrix),(const void *)XBOX_PTR(object+0x160),64);
                for(unsigned j=0;j<12;j++)MEM32(matrix+offsets[j])=snapshots[i][j+15];
                g_ecx=object;PUSH32(g_esp,matrix);PUSH32(g_esp,0);setter();online_guest_restore(&saved);
            }

            for(unsigned j=0;j<3;j++)MEM32(sync_characters[i]+0x80+j*4)=snapshots[i][j+27];
            if(velocities[i]>=0x10000&&velocities[i]<0x3fff000)for(unsigned j=0;j<9;j++)MEM32(velocities[i]+velocity_offsets[j])=snapshots[i][j+30];
        }
    }
    if(wrath_netlab_verify()&&getenv("WRATH_NET_LAB_RECONCILE"))wrath_sync_combat_pose();
    wrath_combat_hud_flush();
    wrath_test_board_collision();
    if(sync_board_count)wrath_online_board_moves();
    if(sync_board_count)wrath_online_board_battles();
    if(sync_board_count)wrath_online_end_turn();
    if(sync_board_count)wrath_online_turn_transition();
    if(sync_board_count)wrath_test_gate_browser();
    wrath_sync_board_motion();
    if(sync_board_count)online_gate_effects_finish();
    if(sync_board_count)wrath_online_board_sounds();
    uint32_t digest=2166136261u;
    uint32_t board_values[128][4];
    for(uint32_t i=0;i<sync_board_count;i++){
        uint32_t object=sync_board_characters[i],hex=MEM32(object+0x228);
        board_values[i][0]=hex>=0x10000&&hex<0x3fff000?MEM8(hex+0x18):255;
        board_values[i][1]=MEM32(object+0x504);board_values[i][2]=MEM32(object+0x508);board_values[i][3]=MEM32(object);
    }
    for(uint32_t i=1;i<sync_board_count;i++){uint32_t row[4];memcpy(row,board_values[i],sizeof row);uint32_t j=i;while(j&&memcmp(board_values[j-1],row,sizeof row)>0){memcpy(board_values[j],board_values[j-1],sizeof row);j--;}memcpy(board_values[j],row,sizeof row);}
    uint32_t context=MEM32(0x5A5FF0),board=context>=0x10000&&context<0x3fff000?MEM32(context+0x50):0;
    uint32_t turn=0xffffffffu;
    if(sync_board_count&&board>=0x10000&&board<0x3fff000){uint32_t state=MEM32(board+0x274);if(state>=0x10000&&state<0x3fff000)turn=MEM32(state+4);}
    if(sync_board_count)digest=(digest^online_board_world_digest)*16777619u;
    if(sync_board_count){for(uint32_t i=0;i<sync_board_count;i++)for(unsigned j=0;j<4;j++)for(unsigned b=0;b<4;b++)digest=(digest^((board_values[i][j]>>(b*8))&255))*16777619u;for(unsigned b=0;b<4;b++)digest=(digest^((turn>>(b*8))&255))*16777619u;}
    {extern uint32_t wrath_netlab_frame(void);if(sync_board_count&&wrath_netlab_frame()==1){
        fprintf(stderr,"[BOARD INITIAL] turn=%u count=%u digest=%08X",turn,sync_board_count,digest);
        for(unsigned i=0;i<sync_board_count;i++)fprintf(stderr," %u:%u:%u:%08X",board_values[i][0],board_values[i][1],board_values[i][2],board_values[i][3]);
        fputc('\n',stderr);
    }}
    {static FILE *board_trace;static int checked;if(!checked&&sync_board_count){const char *path=getenv("RECOMP_BOARD_STATE_TRACE");checked=1;if(path&&*path)board_trace=fopen(path,"w");}
     if(board_trace&&sync_board_count){extern uint32_t wrath_netlab_frame(void);fprintf(board_trace,"%u,%u,%u,%08X",wrath_netlab_frame(),sync_board_count,turn,digest);for(uint32_t i=0;i<sync_board_count;i++)fprintf(board_trace,",%u:%u:%u",board_values[i][0],board_values[i][1],board_values[i][2]);fputc('\n',board_trace);fflush(board_trace);}}
    if(trace)fprintf(trace,"%u,%u,",frame++,sync_character_count);
    uint32_t values[64][6]={0};
    for(uint32_t i=0;i<sync_character_count;i++){
        uint32_t object=sync_characters[i];
        values[i][0]=MEM32(object);values[i][1]=MEM32(object+0x140);
        values[i][5]=MEM32(object+0x498); /* Actual guest input stream, -1 for AI. */
        uint32_t physics=MEM32(object+0x3C0),body=0;
        if(physics>=0x10000 && physics<0x3FFF000)body=MEM32(physics+0x138);
        if(body>=0x10000 && body<0x3FFF000)for(unsigned j=0;j<3;j++)values[i][2+j]=MEM32(body+0x30+j*4);
        if(detail){extern uint32_t wrath_netlab_frame(void);fprintf(detail,"%u,%u",wrath_netlab_frame(),i);for(unsigned j=0;j<16;j++)fprintf(detail,",%08X",body>=0x10000&&body<0x3fff000?MEM32(body+j*4):0);fputc('\n',detail);fflush(detail);}
        for(unsigned j=0;j<6;j++)for(unsigned b=0;b<4;b++)digest=(digest^((values[i][j]>>(b*8))&255))*16777619u;
    }
    if(trace){fprintf(trace,"%08X,",digest);
        for(uint32_t i=0;i<sync_character_count;i++)for(unsigned j=0;j<6;j++)fprintf(trace,"%08X%c",values[i][j],j==5?';':':');
        fputc('\n',trace);fflush(trace);}
    uint32_t verification_count=sync_character_count+sync_board_count;
    if(!sync_board_count){extern int wrath_netlab_fighter_verification(uint32_t *,uint32_t *);wrath_netlab_fighter_verification(&verification_count,&digest);}
    wrath_netlab_verify_state(verification_count,digest);
    wrath_online_victory_transition_frame();
    wrath_online_victory_frame();
    sync_character_count=0;
    sync_board_count=0;
}
/* Native ScriptUpdate includes both simulation and rendering. The former
 * outer-frame reconciliation ran AFTER the predicted camera, poses and FX
 * had already been drawn. Commit once after PreRender and before view setup.
 * The outer fallback covers loading/non-rendered ticks without adding an
 * optional network phase to individual camera/object callbacks. */
void sub_000BC820(void){
    extern void original_world_prerender(void);
    original_world_prerender();
    if(sync_frame_scope&&!sync_frame_finalized&&!getenv("WRATH_TEST_POSTDRAW_SYNC")){
        OnlineGuest saved=online_guest_save();sync_frame_scope=0;sync_frame_finalized=1;
        wrath_sync_state_end();online_guest_restore(&saved);
    }
    if(getenv("WRATH_TEST_CAMERA_RENDER_AUDIT")&&combat_camera_object){
        char line[256];int used=snprintf(line,sizeof line,"[CAMERA DRAW] frame=%u finalized=%d",wrath_netlab_frame(),sync_frame_finalized);
        for(unsigned i=0;i<12;i++)used+=snprintf(line+used,sizeof line-used,",%08X",MEM32(combat_camera_object+0x160+combat_matrix_offsets[i]));
        fprintf(stderr,"%s\n",line);
    }
}
static void wrath_sync_frame_probe(void)
{
    extern void sub_000177A0(void);
    uint32_t object=g_ecx;
    extern int wrath_netlab_enabled(void);sync_frame_scope=wrath_netlab_enabled();
    combat_camera_object=0;
    sync_frame_finalized=0;
    online_hazard_count=0;
    sub_000177A0();
    sync_frame_scope=0;
    if(!sync_frame_finalized)wrath_sync_state_end();
    if(getenv("WRATH_TEST_FRAME_CADENCE")){
        static LARGE_INTEGER frequency,previous;LARGE_INTEGER now;
        if(!frequency.QuadPart)QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&now);
        if(previous.QuadPart)fprintf(stderr,"[PRESENT CADENCE] frame=%u ms=%.3f\n",wrath_netlab_frame(),(double)(now.QuadPart-previous.QuadPart)*1000.0/frequency.QuadPart);
        previous=now;
    }
    static FILE *trace;static int checked;static unsigned frame;
    if(!checked){const char *path=getenv("RECOMP_SYNC_TRACE");checked=1;if(path&&*path){trace=fopen(path,"w");if(trace)fputs("frame,delta_bits,delta_seconds,remainder_bits\n",trace);}}
    if(trace && frame<12000){
        fprintf(trace,"%u,%08X,%.9g,%08X\n",frame++,MEM32(object+0x54),(double)MEMF(object+0x54),MEM32(object+0x58));
        fflush(trace);
    }
}

static void wrath_briefing_command(recomp_func_t original){
    static DWORD map_opened;
    uint32_t entry=g_esp,event=MEM32(entry+4),menu=MEM32(entry+8),data=MEM32(entry+12),control=menu?MEM32(menu+0x50):0;
    /* Briefing's control mapping consumes Select before the menu sees it.
     * Deliver that one action through the title's original menu handler. */
    if(event==9&&data&&MEM32(data)==26&&control&&!strcmp((char *)XBOX_PTR(MEM32(control+0x34)),"Briefing")){
        extern void sub_0022ABA0(void);
        uint32_t shell=MEM32(0x5AABF0);
        if(original==sub_0022ABA0 && shell && !MEM8(shell+0xC60)){
            extern void sub_001B1280(void);
            MEM8(shell+0xC60)=1;MEM32(shell+0xC64)=0;map_opened=GetTickCount();
            /* Play the title's original briefing sound after enabling its
             * scrolling text. */
            PUSH32(g_esp,shell+0x61C);PUSH32(g_esp,0);sub_001B1280();
            g_esp=entry+4;MEM8(data+0x14)=1;g_eax=1;
            if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[BRIEFING] opened native map briefing\n");return;
        }
        MEM32(entry+4)=2;original();MEM32(entry+4)=event;
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[BRIEFING] Select delivered to native handler\n");return;
    }
    if(event==2&&data&&MEM32(data)==26&&GetTickCount()-map_opened<400){g_esp=entry+4;g_eax=1;MEM8(data+0x14)=1;return;}
    original();
}
static void wrath_map_command(void){extern void sub_0022ABA0(void);wrath_briefing_command(sub_0022ABA0);}
static void wrath_campaign_command(void){extern void sub_00222500(void);wrath_briefing_command(sub_00222500);}
int wrath_shell_preview_guard(uint32_t shell){
    extern int wrath_online_active(void);int active=wrath_online_active();
    static int test=-1,injected;if(test<0)test=getenv("WRATH_TEST_INVALID_PREVIEW")!=NULL;
    if(test&&active&&!injected){injected=1;MEM8(shell+0x3E8)=1;MEM32(shell+0x480)=0xC033C300u;fprintf(stderr,"[PREVIEW TEST] injected recorded lobby fault pointer\n");}
    if(MEM8(shell+0x3E8)&&(MEM32(shell+0x480)<0x10000||MEM32(shell+0x480)>0x3fff000)){
        fprintf(stderr,"[SHELL PREVIEW] discarded invalid map preview %08X\n",MEM32(shell+0x480));MEM8(shell+0x3E8)=0;MEM32(shell+0x480)=0;
    }
    return active;
}
static void wrath_spike_tick(void){
    extern void sub_00254DE0(void);extern uint32_t wrath_netlab_frame(void);uint32_t object=g_ecx;sub_00254DE0();
    if(getenv("WRATH_HAZARD_TRACE")&&wrath_netlab_frame()%120==0)fprintf(stderr,"[HAZARD STATE] frame=%u xyz=%08X,%08X,%08X phase=%u timer=%08X\n",wrath_netlab_frame(),MEM32(object+0x190),MEM32(object+0x194),MEM32(object+0x198),MEM32(object+0x5A4),MEM32(object+0x5A0));
}
/* Preserve the full-resolution scene through pause and idle-movie transitions.
 * The retail interface effect repeatedly shrinks and magnifies the image. */
static void wrath_combat_interface_blur(void){
    extern int wrath_combat_pause_visible(void);
    extern void sub_003F1C20(void);
    uint32_t context=MEM32(0x5A2C20);
    if(!getenv("WRATH_ORIGINAL_INTERFACE_BLUR")){
        g_esp+=12;return;
    }
    sub_003F1C20();
}
#include "pc_arena_audit.inc"
/* The delete overlay owns input until it closes. Native Profiles commands
 * can also arrive from keyboard/controller bindings without a mouse click. */
static void wrath_profiles_menu_command(void){
    extern int wrath_saved_data_open(void);
    extern void sub_0020F880(void);
    unsigned event=MEM32(g_esp+4);
    if(wrath_saved_data_open()&&event==9){
        g_eax=1;
        g_esp+=4; /* cdecl callback; the caller clears its arguments. */
        return;
    }
    sub_0020F880();
}
recomp_func_t recomp_lookup_manual(uint32_t xbox_va)
{
    static int audit=-1;if(audit<0)audit=getenv("WRATH_HAZARD_AUDIT")!=NULL;
    if(audit){
    if(xbox_va==0x000DE1F0u)return audit_000DE1F0;
    if(xbox_va==0x00254DE0u)return audit_00254DE0;
    if(xbox_va==0x00255760u)return audit_00255760;
    if(xbox_va==0x00256BD0u)return audit_00256BD0;
    if(xbox_va==0x002572D0u)return audit_002572D0;
    if(xbox_va==0x002594B0u)return audit_002594B0;
    if(xbox_va==0x002598E0u)return audit_002598E0;
    if(xbox_va==0x00259C40u)return audit_00259C40;
    if(xbox_va==0x0025B1C0u)return audit_0025B1C0;
    if(xbox_va==0x0025B830u)return audit_0025B830;
    if(xbox_va==0x0025C0F0u)return audit_0025C0F0;
    if(xbox_va==0x0025C3A0u)return audit_0025C3A0;
    if(xbox_va==0x0025D490u)return audit_0025D490;
    if(xbox_va==0x0025E470u)return audit_0025E470;
    if(xbox_va==0x0025EDA0u)return audit_0025EDA0;
    if(xbox_va==0x0025FD20u)return audit_0025FD20;
    if(xbox_va==0x00260200u)return audit_00260200;
    if(xbox_va==0x00260E80u)return audit_00260E80;
    if(xbox_va==0x00261CF0u)return audit_00261CF0;
    if(xbox_va==0x00262800u)return audit_00262800;
    if(xbox_va==0x00263280u)return audit_00263280;
    if(xbox_va==0x00264040u)return audit_00264040;
    }
    if(xbox_va==0x003F1C20u)return wrath_combat_interface_blur;
    if(xbox_va==0x00261CF0u)return wrath_whirlwind_tick;
    if(xbox_va==0x0025B830u)return wrath_mana_mass_tick;
    if(xbox_va==0x00254DE0u)return wrath_spike_tick;
    extern void wrath_keyboard_render(void);
    extern void sub_0021A0D0(void);
    if(xbox_va==0x0021A0D0u)return sub_0021A0D0;
    if(xbox_va==0x001F8FE0u)return wrath_keyboard_render;
#include "recomp_character_lookup.inc"
    if(xbox_va==0x0022ABA0u)return wrath_map_command;
    extern void wrath_board_pause_command(void),wrath_combat_pause_command(void);
    if(xbox_va==0x001EC130u)return wrath_board_pause_command;
    if(xbox_va==0x001D4A10u)return wrath_combat_pause_command;
    extern void wrath_title_command(void);
    if(xbox_va==0x001F5E80u)return wrath_title_command;
    extern void wrath_army_menu_command(void);
    if(xbox_va==0x00204870u)return wrath_army_menu_command;
    extern void wrath_teamfighter_ok_command(void);
    if(xbox_va==0x00214CD0u)return wrath_teamfighter_ok_command;
    extern void wrath_teamfighter_build_command(void);
    if(xbox_va==0x00213D10u)return wrath_teamfighter_build_command;
    extern void wrath_main_menu_command(void);
    if(xbox_va==0x001FABC0u)return wrath_main_menu_command;
    if(xbox_va==0x0020F880u)return wrath_profiles_menu_command;
    extern void sub_001F7FB0(void);
    if(xbox_va==0x001F7FB0u)return sub_001F7FB0;
    extern void sub_001FAF70(void);
    if(xbox_va==0x001FAF70u)return sub_001FAF70;
    extern void sub_002237A0(void),sub_00223900(void);
    if(xbox_va==0x002237A0u)return sub_002237A0;
    if(xbox_va==0x00223900u)return sub_00223900;
    extern void sub_00222500(void);
    if(xbox_va==0x00222500u)return wrath_campaign_command;
    if(xbox_va==0x0010D110u)return wrath_combat_camera_update;
    if(xbox_va==0x0010EBD0u)return wrath_camera_prerender_probe;
    if(xbox_va==0x000177A0u){static int trace=-1;if(trace<0)trace=getenv("RECOMP_SYNC_TRACE")!=NULL||getenv("RECOMP_STATE_TRACE")!=NULL||getenv("WRATH_NET_LAB_ROLE")!=NULL;if(trace)return wrath_sync_frame_probe;}
    extern void wrath_device_hud_render(void);
    if(xbox_va==0x001171E0u)return wrath_device_hud_render;
    extern void fixed_002F97B0(void);
    if(xbox_va==0x002F97B0u)return fixed_002F97B0;
    extern void fixed_002F98F0(void);
    if(xbox_va==0x002F98F0u)return fixed_002F98F0;
    extern void fixed_002F9C00(void);
    if(xbox_va==0x002F9C00u)return fixed_002F9C00;
    extern void sub_00211970(void),sub_002F9E80(void),sub_002FB440(void),sub_002FCD10(void);
    extern void sub_001EC8C0(void),sub_001ECC20(void);
    if(xbox_va==0x001EC8C0u)return sub_001EC8C0;
    if(xbox_va==0x001ECC20u)return sub_001ECC20;
    if(xbox_va==0x00211970u)return sub_00211970;
    if(xbox_va==0x002F9E80u)return sub_002F9E80;
    if(xbox_va==0x002FB440u)return sub_002FB440;
    if(xbox_va==0x002FCD10u)return sub_002FCD10;
    extern void sub_00205930(void);
    if(xbox_va==0x00205930u)return sub_00205930;
    extern void sub_00334BD0(void);
    if(xbox_va==0x00334BD0u)return sub_00334BD0;
    extern void sub_002C20D0(void);
    if (xbox_va == 0x002C20D0u) return sub_002C20D0;
    extern void sub_001F48E0(void);
    if (xbox_va == 0x001F48E0u) return sub_001F48E0;
    extern void sub_001176F0(void);
    if (xbox_va == 0x001176F0u) return sub_001176F0;
    extern void sub_004BEAC0(void), sub_004BF4C7(void);
    if (xbox_va == 0x004BEAC0u) return sub_004BEAC0;
    if (xbox_va == 0x004BF4C7u) return sub_004BF4C7;
    extern void sub_004C0ED8(void);
    if (xbox_va == 0x004C0ED8u) return sub_004C0ED8;
    extern void sub_004C0484(void);
    if (xbox_va == 0x004C0484u) return sub_004C0484;
    extern void sub_00227B20(void);
    extern void sub_00228730(void);
    if (xbox_va == 0x00227B20u) return sub_00227B20;
    if (xbox_va == 0x00228730u) return sub_00228730;
    extern void sub_00220F10(void), sub_00220F60(void);
    if (xbox_va == 0x00220F10u) return sub_00220F10;
    if (xbox_va == 0x00220F60u) return sub_00220F60;
    extern void sub_002246C0(void);
    if (xbox_va == 0x002246C0u) return sub_002246C0;
    if (xbox_va == 0x001B35F0u) return sub_001B35F0;
    if (xbox_va == 0x00404150u) return sub_00404150;
    if (xbox_va == 0x00082620u)
        return wrath_disc_error;
    if (xbox_va == 0x003F9080u)
        return wrath_queue_movie;
    if (xbox_va == 0x00411BF0u)
        return fixed_sub_00411BF0;

    return (recomp_func_t)0;
}

/* ── ICALL failure logging ─────────────────────────────────── */

/*
 * Called when RECOMP_ICALL cannot resolve a target address.
 * This usually means one of:
 *   - A vtable dispatch to an address not in the dispatch table
 *   - A function pointer loaded from uninitialized or corrupt memory
 *   - A kernel thunk address that the bridge doesn't handle
 *
 * During early bring-up you will see many of these. Most are harmless
 * (the ICALL macro pops the dummy return address and continues).
 * Focus on the ones that cause crashes or incorrect behavior.
 */
void recomp_icall_fail_log(uint32_t va)
{
    fprintf(stderr, "[ICALL] Failed to resolve VA 0x%08X (total calls: %llu)\n",
            va, (unsigned long long)g_icall_count);

    /* Dump last 16 call targets from the ring buffer */
    fprintf(stderr, "  Recent ICALL targets:\n");
    for (int i = 0; i < 16; i++) {
        int idx = (g_icall_trace_idx - 16 + i) & 15;
        if (g_icall_trace[idx])
            fprintf(stderr, "    [%2d] 0x%08X\n", i, g_icall_trace[idx]);
    }
    fflush(stderr);
}

/* An indirect call whose target is not code: a null or wild function pointer.
 *
 * Skipping these is right -- calling a data address is worse -- but skipping
 * them *silently* is not. They almost always arrive inside a loop, so the
 * symptom is a hang with no output rather than a diagnosable null vtable call.
 *
 * Rate-limited per address: a spin can produce millions of these, and the
 * useful information is which addresses occur, not how often.
 */
void recomp_icall_not_code_log(uint32_t va)
{
    enum { SLOTS = 16 };
    static uint32_t seen[SLOTS];
    static uint64_t hits[SLOTS];
    static int count;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == va)
            break;
    if (i == count) {
        if (count == SLOTS)
            return;
        seen[count] = va;
        hits[count] = 0;
        count++;
    }
    hits[i]++;
    /* Report at 1, 10, 100, 1000 ... rather than once. A single line says a
     * wild pointer was skipped; the progression says it is being skipped in a
     * loop, which is the difference between a curiosity and the reason the
     * title is hung. */
    {
        uint64_t n = hits[i];
        while (n >= 10 && n % 10 == 0)
            n /= 10;
        if (n != 1)
            return;
    }
    fprintf(stderr, "[ICALL] target 0x%08X is not code -- skipped %llu time(s) "
                    "(null or wild function pointer, at call #%llu)\n",
            va, (unsigned long long)hits[i],
            (unsigned long long)g_icall_count);
    fprintf(stderr,"[BAD CALL] return=%08X eax=%08X ecx=%08X edx=%08X esi=%08X edi=%08X\n",MEM32(g_esp),g_eax,g_ecx,g_edx,g_esi,g_edi);
    if(getenv("WRATH_BAD_CALL_TRACE")) {
        fprintf(stderr,"[BAD CALL] esp=%08X ecx=%08X esi=%08X edi=%08X stack=",g_esp,g_ecx,g_esi,g_edi);
        for(unsigned j=0;j<12;j++)fprintf(stderr,"%08X ",MEM32(g_esp+j*4));
        fprintf(stderr,"\n");
        uint32_t addresses[]={g_ecx,g_eax,g_edi};
        for(unsigned n=0;n<3;n++){
            uintptr_t at=(uintptr_t)addresses[n]+g_xbox_mem_offset;MEMORY_BASIC_INFORMATION info;
            if(VirtualQuery((void *)at,&info,sizeof info) && info.State==MEM_COMMIT && !(info.Protect&(PAGE_NOACCESS|PAGE_GUARD)) && at+64<=(uintptr_t)info.BaseAddress+info.RegionSize){
                fprintf(stderr,"[BAD MEMORY] %08X:",addresses[n]);
                for(unsigned j=0;j<16;j++)fprintf(stderr," %08X",*(uint32_t *)(at+j*4));
                fprintf(stderr,"\n");
            }
        }
    }
    fflush(stderr);
}

/* ── Untranslated instructions ───────────────────────────────────────────
 *
 * The lifter emits RECOMP_UNIMPL(text, va) at every instruction it has no
 * translation for, in place of the bare comment it used to leave. The
 * instruction is still a no-op; this only stops the omission being silent.
 * RECOMP_UNIMPL_TRAP=1 aborts at the first hit, at the guest address of the
 * cause rather than wherever the damage surfaces. */
#include <stdlib.h>

void recomp_unimpl(const char *text, uint32_t va)
{
    static int printed;
    const char *trap = getenv("RECOMP_UNIMPL_TRAP");
    int stop = trap && *trap && *trap != '0';

    if (printed < 50 || stop) {
        printed++;
        fprintf(stderr,
                "[UNIMPL] untranslated instruction REACHED: `%s` at 0x%08X"
                " (a no-op; set RECOMP_UNIMPL_TRAP=1 to stop here)\n",
                text, va);
        fflush(stderr);
    }
    if (stop) abort();
}


/* Record the actual icon codes/positions used by the original UI. */
void wrath_record_button_prompt(uint32_t letter,uint32_t position)
{
    static unsigned seen[256];
    unsigned code=MEM8(letter);
    if(getenv("RECOMP_PROMPT_TRACE") && !seen[code]++)
        fprintf(stderr,"[PROMPT] code=%02X (%c) x=%.2f y=%.2f\n",code,code>=32&&code<127?code:'.',MEMF(position),MEMF(position+4));
}

void wrath_trace_gui_text(uint32_t string)
{
    static unsigned n;
    if(getenv("RECOMP_PROMPT_TRACE") && n++<100)
        fprintf(stderr,"[GUI TEXT] %.200s\n",(const char *)&MEM8(string));
}

void wrath_record_ui_image(uint32_t texture,uint32_t name)
{
    extern void wrath_register_button_image(uint32_t,uint32_t);
    wrath_register_button_image(texture,name);
    static unsigned n;
    if(getenv("RECOMP_PROMPT_TRACE") && n++<150)fprintf(stderr,"[UI IMAGE] %08X %.120s\n",texture,(const char *)&MEM8(name));
}
void wrath_append_port_credit(uint32_t control)
{
    static struct {uint32_t object,rows;} credited[32];static unsigned credited_count;
    for(unsigned i=0;i<credited_count;i++)if(credited[i].object==control&&credited[i].rows==MEM32(control+0xA0))return;
    if(credited_count>=32)return;
    static const char credit[]="{cr}{cr}Native Porting By:{cr}Steven Kollar (Sonny678){cr}Using ChatGPT{cr}";
    extern void sub_001BA9A0(void);
    unsigned before=MEM32(control+0xA0);
    OnlineGuest saved=online_guest_save();uint32_t text=g_esp-1024;
    memcpy((void *)XBOX_PTR(text),credit,sizeof credit);
    g_esp=text-1024;PUSH32(g_esp,text);PUSH32(g_esp,0);g_ecx=control;sub_001BA9A0();
    online_guest_restore(&saved);
    if(credited_count<32){credited[credited_count].object=control;credited[credited_count++].rows=MEM32(control+0xA0);}
    fprintf(stderr,"[CREDITS] control=%08X rows=%u->%u height=%u lineheight=%u appended native port credit\n",control,before,MEM32(control+0xA0),MEM32(control+0x20),MEM32(control+0x94));
}
/* The native HUD hides ownership when a campaign has no temple victory
 * target. Use the map's temple points only for this display argument. */
void wrath_temple_ui_stats(uint32_t object)
{
    uint32_t requested=MEM32(g_esp+12),total=requested;
    if(!total){
        uint32_t board=MEM32(0x5B3AC8);
        if(guest_object(board)){
            uint32_t count=MEM32(board+0x304),list=MEM32(board+0x308);
            if(count<=256&&guest_object(list))for(unsigned i=0;i<count;i++){
                uint32_t structure=MEM32(list+i*4);
                if(!guest_object(structure))continue;
                uint32_t kind=MEM32(structure+0x34C);
                if(kind==2)total++;else if(kind==3)total+=2;
            }
        }
        MEM32(g_esp+12)=total;
    }
    static struct {uint32_t object,owned,total;} seen[32];static unsigned count;
    if(!getenv("WRATH_TEMPLE_UI_TRACE"))return;
    unsigned owned=MEM32(g_esp+8);
    for(unsigned i=0;i<count;i++)if(seen[i].object==object&&seen[i].owned==owned&&seen[i].total==total)return;
    if(count>=32)return;seen[count].object=object;seen[count].owned=owned;seen[count++].total=total;
    fprintf(stderr,"[TEMPLE UI] object=%08X mana=%u owned=%u target=%u display-total=%u state=%u\n",object,MEM32(g_esp+4),owned,requested,total,MEM32(object+0x30));
}
void wrath_trace_hud_create(uint32_t object,uint32_t name,uint32_t file,uint32_t caller){
    if(!getenv("RECOMP_HUD_TEXTURE_TRACE"))return;
    fprintf(stderr,"[HUD CREATE] object=%08X caller=%08X name=%.120s file=%.120s\n",object,caller,guest_object(name)?(char *)XBOX_PTR(name):"",guest_object(file)?(char *)XBOX_PTR(file):"");
}
/* Missing alternate portraits resolve to the engine's small checker texture.
 * Retry only 128px character portraits, leaving genuine variant art intact. */
void wrath_fix_hud_portrait(uint32_t object,uint32_t resource)
{
    if(!guest_object(object))return;
    char *name=(char *)XBOX_PTR(object+0x28);
    uint32_t file=MEM32(object+0x68),w=MEM32(object+8),h=MEM32(object+12);
    if(getenv("RECOMP_HUD_TEXTURE_TRACE") && !strncmp(name,"c_128_",6))
        fprintf(stderr,"[HUD SIZE] %.63s %ux%u\n",name,w,h);
    if(!guest_object(file)||_stricmp((char *)XBOX_PTR(file),"HUD_Characters")||
       strncmp(name,"c_128_",6)||w>=128||h>=128)return;
    size_t len=strnlen(name,64);
    if(len<5||len>=64||strncmp(name+len-4,"_v0",3)||name[len-1]<'2'||name[len-1]>'4')return;
    char variant=name[len-1];name[len-1]='1';
    extern void sub_000B3DA0(void),sub_0041FEB0(void);
    OnlineGuest saved=online_guest_save();g_esp-=2048;
    PUSH32(g_esp,object+0x28);PUSH32(g_esp,0);g_ecx=resource;sub_0041FEB0();
    PUSH32(g_esp,0);PUSH32(g_esp,resource);PUSH32(g_esp,0);g_ecx=object;
    sub_000B3DA0();online_guest_restore(&saved);
    fprintf(stderr,"[HUD PORTRAIT] variant %c unavailable; %.63s fallback %ux%u\n",variant,name,MEM32(object+8),MEM32(object+12));
}
void wrath_trace_ui_picture(uint32_t texture)
{
    static uint32_t seen[40];static unsigned n;
    if(!getenv("RECOMP_PROMPT_TRACE"))return;
    for(unsigned i=0;i<n;i++)if(seen[i]==texture)return;
    if(n<40){seen[n++]=texture;fprintf(stderr,"[UI PICTURE] %08X\n",texture);}
}

/* Optional ordering trace for pending DirectSound voice callbacks. */
void wrath_trace_sound_lifetime(uint32_t object,uint32_t site,int kind)
{
    static int enabled=-1;static SRWLOCK lock=SRWLOCK_INIT;
    static struct {uint32_t object;int pending,dead;} tracked[512];static unsigned count;
    if(enabled<0)enabled=getenv("WRATH_SOUND_LIFETIME_TRACE")!=NULL;
    if(!enabled||!object)return;
    AcquireSRWLockExclusive(&lock);
    unsigned i;for(i=0;i<count;i++)if(tracked[i].object==object)break;
    if(kind==1 && i==count && count<512){tracked[count++].object=object;}
    if(i<count){
        fprintf(stderr,"[SOUND LIFE] kind=%d site=%08X object=%08X vtable=%08X pending=%d dead=%d return=%08X\n",kind,site,object,MEM32(object),tracked[i].pending,tracked[i].dead,MEM32(g_esp));
        if(kind==1){tracked[i].pending=1;tracked[i].dead=0;}
        if(kind==2||kind==4)tracked[i].pending=0;
        if(kind==3)tracked[i].dead=1;
    }
    ReleaseSRWLockExclusive(&lock);
}

#include "pc_sound_queue.h"
extern int xbox_IrqlEnterInterrupt(int);
extern void xbox_IrqlLeaveInterrupt(int);
void wrath_sound_claim_pending(uint32_t object)
{
    static int enabled=-1;
    if(enabled<0){const char *setting=getenv("WRATH_SOUND_PENDING_FIX");enabled=!setting||strcmp(setting,"0");}
    if(!enabled)return;
    int previous=xbox_IrqlEnterInterrupt(2);
    int removed=wrath_sound_detach_pending(g_xbox_mem_offset,object+0x54);
    xbox_IrqlLeaveInterrupt(previous);
    if(removed && getenv("WRATH_SOUND_LIFETIME_TRACE")){
        fprintf(stderr,"[SOUND OWNERSHIP] claimed pending notification object=%08X\n",object);
        wrath_trace_sound_lifetime(object,0,4);
    }
}

/* Sound voices share their active list with emulated APU notifications. A
 * stopped/detached voice is not an owner-list sentinel; never subtract 0x4c
 * from its null links (the recorded 2026-10-17 focus-switch fault). */
#include "pc_sound_voice.h"
void sub_004665EF(void){
    extern void original_voice_unlink(void);
    uint32_t object=g_ecx;
    uint32_t next=wrath_sound_pointer(object)?MEM32(object+0x4C):0;
    uint32_t back=wrath_sound_pointer(object)?MEM32(object+0x50):0;
    if(!wrath_sound_voice_links_valid(g_xbox_mem_offset,object)){
        fprintf(stderr,"[SOUND OWNERSHIP] ignored detached voice=%08X links=%08X,%08X\n",object,next,back);
        g_esp+=8;
    }else original_voice_unlink();
}
void wrath_online_shell_return(void){
    extern int wrath_netlab_enabled(void);extern uint32_t wrath_netlab_frame(void);
    const char *completed=getenv("WRATH_ONLINE_MATCH_COMPLETE");
    if(!(completed&&*completed)&&(!wrath_netlab_enabled()||!wrath_netlab_frame()))return;
    const char *parent=getenv("RECOMP_WINDOW_PARENT");
    if(parent){PostMessageA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_APP+63,0,0);
        fprintf(stderr,"[ONLINE] native quit reached shell; discarding session worker\n");fflush(stderr);ExitProcess(0);}
}

void wrath_online_leave_match(void);
static void wrath_pause_quit_command(void){
    uint32_t event=MEM32(g_esp+4),menu=MEM32(g_esp+8),data=MEM32(g_esp+12);
    if((event==2||event==9)&&data&&getenv("RECOMP_MENU_TRACE")){uint32_t c=MEM32(menu+0x50);fprintf(stderr,"[PAUSE COMMAND] command=%u selected=%s\n",MEM32(data),c?(char *)XBOX_PTR(MEM32(c+0x34)):"none");}
    if((event==2||event==9)&&data&&MEM32(data)==26&&!MEM8(menu+0x41)){
        uint32_t selected=MEM32(menu+0x50);
        if(selected&&!strcmp((char *)XBOX_PTR(MEM32(selected+0x34)),"Quit"))wrath_online_leave_match();
    }
}
static int wrath_client_pause_command_blocked(void){
    extern int wrath_netlab_pause_host_controls(void);
    if(!getenv("WRATH_NET_LAB_ROLE")||wrath_netlab_pause_host_controls())return 0;
    uint32_t event=MEM32(g_esp+4),menu=MEM32(g_esp+8),data=MEM32(g_esp+12);
    if((event!=2&&event!=9)||!guest_object(menu)||!guest_object(data)||MEM32(data)!=26)return 0;
    uint32_t selected=MEM32(menu+0x50);if(!guest_object(selected))return 0;
    const char *id=(const char *)XBOX_PTR(MEM32(selected+0x34));
    return !strcmp(id,"Quit")||!strcmp(id,"Options");
}
void wrath_board_pause_command(void){extern void sub_001EC130(void);if(wrath_client_pause_command_blocked()){g_eax=0;return;}wrath_pause_quit_command();sub_001EC130();}
void wrath_combat_pause_command(void){extern void sub_001D4A10(void);if(wrath_client_pause_command_blocked()){g_eax=0;return;}wrath_pause_quit_command();sub_001D4A10();}
void wrath_title_command(void){
    extern void sub_001F5E80(void);wrath_online_shell_return();sub_001F5E80();
}

void wrath_online_leave_match(void){
    extern unsigned wrath_netlab_live_players(void);if(!wrath_netlab_live_players())return;
    const char *parent=getenv("RECOMP_WINDOW_PARENT");if(!parent)return;
    {extern int wrath_steam_available(void),wrath_steam_request(const char *,char *,unsigned);
     if(wrath_steam_available()){char reply[512];wrath_steam_request("LEAVE",reply,sizeof reply);}}
    fprintf(stderr,"[ONLINE] local player chose Quit; ending this session worker\n");fflush(stderr);
    PostMessageA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_APP+63,0,0);ExitProcess(0);
}

