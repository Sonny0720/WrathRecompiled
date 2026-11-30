/**
 * YOUR_GAME_NAME - Recompiled Game Entry Point
 *
 * This is the Windows executable that hosts the recompiled game code.
 * It performs the following initialization sequence:
 *
 * 1. Load the original XBE file from disk
 * 2. Initialize the Xbox memory layout (map data sections to original VAs)
 * 3. Initialize the Xbox kernel replacement layer
 * 4. Initialize the kernel bridge (thunk table in Xbox memory)
 * 5. Set up game file paths for I/O redirection
 * 6. Initialize the stack pointer
 * 7. Install VEH crash handler for diagnostics
 * 8. Call the game's original entry point (recompiled)
 *
 * Customize this file for your game:
 *   - Set YOUR_GAME_ENTRY_POINT to the XBE entry point address
 *   - Set YOUR_GAME_XBE_PATH to where the XBE file lives
 *   - Set YOUR_GAME_DIR to the game data directory
 *   - Add any CRT global pre-initialization your game needs
 *   - Customize the VEH handler for game-specific crash diagnosis
 *
 * XBE Details (fill in from xbe_parser output):
 *   Title:       YOUR_GAME_NAME
 *   Title ID:    0x00000000
 *   Base addr:   0x00010000
 *   Entry point: 0x00000000
 *   Code size:   ~??? KB (.text)
 *   Sections:    ?? (list them)
 *   Kernel imports: ??
 */

#include <windows.h>
#include <mmsystem.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

/* xboxrecomp runtime headers */
#include <xbox/xboxrecomp.h>

/*
 * If xboxrecomp.h is not an umbrella header in your setup, include
 * the individual headers directly:
 *
 * #include "kernel.h"
 * #include "xbox_memory_layout.h"
 * #include "d3d8_xbox.h"
 * #include "dsound_xbox.h"
 * #include "xinput_xbox.h"
 */

/* â”€â”€ Global register state (defined in xbox_memory_layout.c) â”€â”€ */

/* RECOMP_TLS is not optional here. The runtime defines these thread-local, and
 * a plain `extern` referencing a __declspec(thread) variable does not resolve
 * to the calling thread's copy -- it resolves to the image's TLS template. The
 * host side then writes g_esp somewhere the generated code never reads, so the
 * guest starts with every register at zero and faults immediately, having
 * apparently ignored the setup that visibly ran. */
extern RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
extern RECOMP_TLS uint32_t g_ebx, g_esi, g_edi;
extern RECOMP_TLS uint32_t g_seh_ebp;
/* x87 and SSE state. Global for the same reason the volatile GPRs are: one
 * guest routine can lift to several C functions, so a value written in one
 * body is read in the next. Defined in xbox_memory_layout.c like the rest of
 * the register file. */
extern RECOMP_TLS double g_fp_stack[8];
extern RECOMP_TLS int g_fp_top;
extern RECOMP_TLS uint16_t g_fp_control_word;
extern RECOMP_TLS int g_fp_cmp;
extern RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3;
extern RECOMP_TLS RecompXmm g_xmm4, g_xmm5, g_xmm6, g_xmm7;
extern ptrdiff_t g_xbox_mem_offset;

/* â”€â”€ XBE Constants â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€ */

/*
 * TODO: Set these from your xbe_parser output.
 * Run: py -3 -m tools.xbe_parser game/default.xbe
 */
#define YOUR_GAME_ENTRY_POINT   0x0042CFB6  /* XBE entry point VA */
#define YOUR_GAME_XBE_PATH      game_xbe_path
#define YOUR_GAME_DIR            game_data_path

static const char *game_xbe_path="..\\OriginalGame\\Wrath Unleashed Xbox\\default.xbe";
static const char *game_data_path="..\\OriginalGame\\Wrath Unleashed Xbox";

static void set_project_working_directory(void)
{
    char path[MAX_PATH], candidate[MAX_PATH];
    if (!GetModuleFileNameA(NULL, path, MAX_PATH)) return;
    char *slash = strrchr(path, '\\');
    if (!slash) return;
    *slash = 0;
    snprintf(candidate,sizeof candidate,"%s\\GameData\\default.xbe",path);
    if(GetFileAttributesA(candidate)!=INVALID_FILE_ATTRIBUTES){
        SetCurrentDirectoryA(path);game_xbe_path="GameData\\default.xbe";game_data_path="GameData";
        CreateDirectoryA("Logs",NULL);
        if(!getenv("RECOMP_KERNEL_LOG_PATH"))_putenv_s("RECOMP_KERNEL_LOG_PATH","Logs\\xbox_kernel.log");
        if(!getenv("RECOMP_WINDOW_PARENT")){
            SECURITY_ATTRIBUTES security={sizeof security,NULL,TRUE};
            HANDLE log=CreateFileA("Logs\\last-run.log",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
            if(log!=INVALID_HANDLE_VALUE){SetStdHandle(STD_OUTPUT_HANDLE,log);SetStdHandle(STD_ERROR_HANDLE,log);}
        }
        return;
    }
    for (unsigned i = 0; i < 5; i++) {
        snprintf(candidate, sizeof candidate, "%s\\..\\OriginalGame\\Wrath Unleashed Xbox\\default.xbe", path);
        if (GetFileAttributesA(candidate) != INVALID_FILE_ATTRIBUTES) {
            SetCurrentDirectoryA(path);
            return;
        }
        slash = strrchr(path, '\\');
        if (!slash) break;
        *slash = 0;
    }
}

/* â”€â”€ Forward declarations â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€ */

static BOOL load_xbe(const char *path, void **out_data, size_t *out_size);

/* Recompiled entry point (generated by recomp pipeline) */
extern void xbe_entry_point(void);

/* â”€â”€ VEH crash handler â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€ */

/*
 * Vectored Exception Handler for crash diagnostics.
 *
 * When the recompiled game hits an access violation, this handler prints
 * the faulting address, all Xbox register values, and a native stack trace.
 * This is your primary debugging tool during bring-up.
 *
 * Customize this for your game:
 *   - Add game-specific address checks (GPU register probes, etc.)
 *   - Add dumps of game-specific globals (heap handles, state flags)
 *   - Add SEH simulation if your game uses __try/__except
 */
/* Name the guest function a fault happened in, and recover the call chain.
 *
 * Recompiled code faults as ordinary native code, so the exception record
 * carries a host RIP and nothing else -- there is no guest program counter to
 * report, and the host address changes every build. Two things recover the
 * guest view:
 *
 *   - every generated function is a real symbol in the image (sub_005A03C0
 *     and so on), so the linker's PDB already maps host address back to guest
 *     function. dbghelp turns an anonymous RIP into that name.
 *
 *   - every lifted call pushes its guest return address onto the guest stack
 *     before jumping, so the stack still holds the chain. Scanning up from esp
 *     for values inside the code sections recovers it.
 *
 * ponytail: the stack scan is a scan, not a frame walk -- these are FPO frames
 * with no reliable ebp chain, so there is nothing to walk. It over-reports,
 * since addresses from returned-from calls linger below esp, but naming the
 * guest function is the whole question at a fault.
 *
 * Requires linking dbghelp and keeping the .pdb beside the .exe.
 */
static void print_guest_context(void *rip)
{
    /* SYMBOL_INFO is variable-length: the name is written past the struct, so
     * it must be over-allocated with MaxNameLen set to the slack. */
    char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *sym = (SYMBOL_INFO *)buf;
    DWORD64 disp = 0;

    memset(buf, 0, sizeof(buf));
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    if (SymFromAddr(GetCurrentProcess(), (DWORD64)(uintptr_t)rip, &disp, sym))
        fprintf(stderr, "  in %s+0x%llX\n",
                sym->Name, (unsigned long long)disp);

    if (g_xbox_mem_offset && g_esp) {
        const uint32_t *sp =
            (const uint32_t *)((uintptr_t)g_xbox_mem_offset + g_esp);
        int shown = 0, i;
        fprintf(stderr, "  guest stack (return addresses, innermost first):\n");
        for (i = 0; i < 256 && shown < 24; i++) {
            uint32_t v = sp[i];
            if (v > g_xbox_code_lo && v < g_xbox_code_hi) {
                fprintf(stderr, "    [esp+%-4d] 0x%08X\n", i * 4, v);
                shown++;
            }
        }
        /* When the frame is gone, say so, and fall back on what is left.
         *
         * A fault inside a block copy leaves no return address in range: the
         * copy is a host memmove and its caller's frame is further up than
         * this reaches. Worse, a copy that ran past its buffer overwrites the
         * stack itself, so the list comes out empty exactly when it is most
         * needed -- and an empty list under a promising heading reads like
         * "nothing to see" rather than "the evidence is destroyed". */
        if (!shown)
            fprintf(stderr, "    (no return addresses in range)\n");

        /* Everything below only pays for itself when the scan came back
         * empty. A crash where the chain was recovered already says what
         * happened, and burying that under another twenty lines makes the
         * common report worse to read. */
        if (!shown) {
            uint32_t k;

            /* The indirect-call history, which the stack cannot overwrite.
             * recomp_manual.c prints this too, but only from
             * recomp_icall_fail_log -- a page fault inside a block copy
             * never reaches that path, and this is the same information by
             * the route the fault actually took.
             *
             * Declared here rather than included: main.c does not pull in
             * recomp_types.h, and recomp_manual.c spells it the same way. */
            extern volatile uint32_t g_icall_trace[16];
            extern volatile uint32_t g_icall_trace_idx;

            fprintf(stderr, "  recent ICALL targets:");
            for (k = 0; k < 16; k++)
                fprintf(stderr, " %08X",
                        g_icall_trace[(g_icall_trace_idx + k) & 15]);
            fprintf(stderr, "\n");

            /* The frame unfiltered. The pointers and lengths handed to
             * whatever faulted live here and look nothing like code, so the
             * filter above drops exactly what is wanted. On the crash this
             * was written for, one of these words was the end of the mapped
             * RAM mirror -- which is what identified the fault as a copy
             * running off its buffer rather than a stray pointer. */
            for (i = 0; i < 20; i++)
                fprintf(stderr, "    raw[esp+%-4d] 0x%08X\n", i * 4, sp[i]);
        }
    }
}

/* The emulated APU.
 *
 * Two entry points that had no callers anywhere in the tree. apu_mmio_hook.c
 * documents apu_hook_handle_mmio as "called from VEH in main.c" and no main.c
 * called it; apu_decode_and_handle's first line is `if (!g_apu_state) return
 * false` and nothing assigned g_apu_state. So with RECOMP_AC97_READY set the
 * APU's registers were unmapped to be trapped, and every trap was then
 * declined and surfaced as an access violation on the first register
 * DirectSound touched.
 *
 * Declared rather than included so this does not depend on src/apu being on
 * the include path. */
typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern MCPXAPUState *g_apu_state;
extern void xbox_OhciInit(void);
extern int xbox_OhciOwnsAddress(uint32_t xbox_va);
extern int xbox_OhciHandleMmio(void *ctx, uint32_t xbox_va);
extern bool apu_hook_handle_mmio(PCONTEXT ctx, uintptr_t fault_addr,
                                 uint32_t fault_xbox_va, int is_write);

/* The trapped span, matching what MemoryLayoutInit unmaps: the APU's own
 * 512 KB, not the whole MCPX aperture. AC'97 above it stays plain memory,
 * which is what the codec-ready bit needs. */
#define APU_TRAP_BASE 0xFE800000u
#define APU_TRAP_END  0xFE880000u

static LONG CALLBACK veh_handler(PEXCEPTION_POINTERS ep)
{
    if (ep->ExceptionRecord->ExceptionCode == 0xC0000008u) {
        fprintf(stderr, "[CRASH] invalid host handle at RIP=%p\n",
                ep->ExceptionRecord->ExceptionAddress);
        print_guest_context(ep->ExceptionRecord->ExceptionAddress);
        void *frames[16];
        USHORT n = CaptureStackBackTrace(0, 16, frames, NULL);
        for (USHORT i = 0; i < n; i++) {
            char storage[sizeof(SYMBOL_INFO) + 256] = {0};
            SYMBOL_INFO *sym = (SYMBOL_INFO *)storage;
            DWORD64 displacement = 0;
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = 255;
            if (SymFromAddr(GetCurrentProcess(), (DWORD64)(uintptr_t)frames[i], &displacement, sym))
                fprintf(stderr, "  host[%u] %s+0x%llX\n", i, sym->Name, displacement);
        }
        fflush(stderr);
    }
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        uintptr_t fault_addr = ep->ExceptionRecord->ExceptionInformation[1];

        /*
         * GPU register probe at 0xFD000000 range.
         * Some games probe NV2A registers directly. On real hardware this
         * returns GPU state; here we just skip the instruction.
         * TODO: Implement mini x86-64 decoder for instruction skipping,
         * or connect to the xbox_nv2a library for proper handling.
         */
        if (fault_addr >= 0xFD000000 && fault_addr < 0xFE000000) {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        /* APU registers -> the emulated APU.
         *
         * The other half of RECOMP_AC97_READY: reporting the codec ready is
         * what lets DirectSoundCreate past its first gate, and from there it
         * drives the APU directly, so the registers have to fault to be seen.
         * "Handled" means the access was decoded and the instruction stepped
         * over, so execution resumes instead of unwinding. */
        {
            uint32_t xbox_va =
                (uint32_t)(fault_addr - (uintptr_t)g_xbox_mem_offset);

            if (xbox_OhciOwnsAddress(xbox_va) &&
                xbox_OhciHandleMmio(ep->ContextRecord, xbox_va))
                return EXCEPTION_CONTINUE_EXECUTION;

            if (xbox_va >= APU_TRAP_BASE && xbox_va < APU_TRAP_END
                    && apu_hook_handle_mmio(
                           ep->ContextRecord, fault_addr, xbox_va,
                           ep->ExceptionRecord->ExceptionInformation[0]
                               ? 1 : 0)) {
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }

        fprintf(stderr, "[CRASH] Access violation at RIP=0x%llX, fault addr=0x%llX (%s)\n",
            (unsigned long long)ep->ContextRecord->Rip,
            (unsigned long long)fault_addr,
            ep->ExceptionRecord->ExceptionInformation[0] ? "write" : "read");
        fprintf(stderr, "  Xbox regs: eax=0x%08X ecx=0x%08X edx=0x%08X esp=0x%08X\n",
            g_eax, g_ecx, g_edx, g_esp);
        fprintf(stderr, "  Xbox regs: ebx=0x%08X esi=0x%08X edi=0x%08X\n",
            g_ebx, g_esi, g_edi);
        fprintf(stderr, "  Xbox VA of fault: 0x%08X\n",
            (uint32_t)(fault_addr - (uintptr_t)g_xbox_mem_offset));
        print_guest_context((void *)ep->ContextRecord->Rip);

        /*
         * TODO: Add game-specific diagnostics here. Examples:
         *
         * Dump CRT heap handle:
         *   uint32_t heap = *(uint32_t *)((uint8_t *)g_xbox_mem_offset + HEAP_HANDLE_VA);
         *   fprintf(stderr, "  CRT heap handle: 0x%08X\n", heap);
         *
         * Dump game state:
         *   uint32_t state = *(uint32_t *)((uint8_t *)g_xbox_mem_offset + GAME_STATE_VA);
         *   fprintf(stderr, "  Game state: %u\n", state);
         */

        /* Print native stack return addresses for debugging */
        {
            uintptr_t *sp = (uintptr_t *)ep->ContextRecord->Rsp;
            fprintf(stderr, "  Native stack (first 8 return addrs):\n");
            for (int i = 0; i < 64 && sp[i]; i++) {
                if (sp[i] >= 0x140000000ULL && sp[i] < 0x150000000ULL) {
                    fprintf(stderr, "    [%d] 0x%llX\n", i, (unsigned long long)sp[i]);
                }
            }
        }
        fflush(stderr);
    }

    return EXCEPTION_CONTINUE_SEARCH;
}

/* â”€â”€ WinMain â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€ */

static XBOX_LAUNCH_DATA_PAGE s_relaunch_data;
static void wrath_release_timer(void){timeEndPeriod(1);}
static int s_have_relaunch;
static char s_relaunch_file[MAX_PATH];

static int wrath_relaunch(const XBOX_LAUNCH_DATA_PAGE *page)
{
    XBOX_LAUNCH_DATA_PAGE agreed;
    char exe[MAX_PATH],relative[MAX_PATH],path[MAX_PATH],command[MAX_PATH*3];
    STARTUPINFOA startup={0};PROCESS_INFORMATION child={0};FILE *file;
    const char *live;
    if(page->LaunchDataType!=0 || page->TitleId!=0x4C41000Fu ||
       memchr(page->LaunchPath,0,sizeof page->LaunchPath)==NULL ||
       _stricmp(page->LaunchPath,"\\Device\\CdRom0;default.xbe"))return 0;
    if((getenv("WRATH_TEST_NIGHTMARE_GENIE")||getenv("WRATH_TEST_JUGGER_NIGHTMARE")||getenv("WRATH_TEST_DURLOCK_FIREGIANT")||getenv("WRATH_TEST_EPOTHOS_CENTAUR")||getenv("WRATH_TEST_FIREGIANT_AENNA"))&&strstr((char *)page+1024,"w_p1:")){
        agreed=*page;char source[3072],result[3072]={0};memcpy(source,(char *)&agreed+1024,sizeof source);size_t used=0;char *ctx=NULL;
        for(char *part=strtok_s(source," ",&ctx);part;part=strtok_s(NULL," ",&ctx)){
            const char *v=part;
            if(getenv("WRATH_TEST_FIREGIANT_AENNA")&&!strncmp(part,"w_p1:",5))v="w_p1:IFireGian(LC_FireGian)";
            else if(getenv("WRATH_TEST_FIREGIANT_AENNA")&&!strncmp(part,"w_p2:",5))v="w_p2:ILOgod";
            else if(getenv("WRATH_TEST_EPOTHOS_CENTAUR")&&!strncmp(part,"w_p1:",5))v="w_p1:ILCgod";
            else if(getenv("WRATH_TEST_EPOTHOS_CENTAUR")&&!strncmp(part,"w_p2:",5))v="w_p2:ICentaur(LC_Centaur)";
            else if(!strncmp(part,"w_p1:",5))v=getenv("WRATH_TEST_DURLOCK_FIREGIANT")?"w_p1:IDOgod":getenv("WRATH_TEST_JUGGER_NIGHTMARE")?"w_p1:IJuggerna(LC_Juggerna)":"w_p1:IGenie(LC_Genie)";
            else if(!strncmp(part,"w_p2:",5))v=getenv("WRATH_TEST_DURLOCK_FIREGIANT")?"w_p2:IFireGian(LC_FireGian)":"w_p2:INightmar(DO_Nightmar)";
            else if(!strncmp(part,"map:",4))v=getenv("WRATH_TEST_JUGGER_NIGHTMARE")?"map:E_Ethereal_2":"map:E_Mountain_2";
            else if(!strncmp(part,"loadparams:",11))v=getenv("WRATH_TEST_JUGGER_NIGHTMARE")?"loadparams:type;5|at;Ethereal_arena|an;2|pt;LC|r1;1|r2;2|a1;1|a2;0|snd;0.750":"loadparams:type;5|at;Mountain_arena|an;2|pt;LC|r1;1|r2;2|a1;1|a2;0|snd;0.750";
            size_t n=strlen(v);if(used+n+2>=sizeof result)return 0;memcpy(result+used,v,n);used+=n;result[used++]=' ';
        }
        memset((char *)&agreed+1024,0,3072);memcpy((char *)&agreed+1024,result,used);page=&agreed;
        if(getenv("WRATH_TEST_FIREGIANT_AENNA"))fprintf(stderr,"[COMBAT FIXTURE] Fire Giant versus Aenna\n");else if(getenv("WRATH_TEST_EPOTHOS_CENTAUR"))fprintf(stderr,"[COMBAT FIXTURE] Epothos versus Centaur\n");else if(getenv("WRATH_TEST_DURLOCK_FIREGIANT"))fprintf(stderr,"[COMBAT FIXTURE] Durlock versus Fire Giant\n");else fprintf(stderr,"[COMBAT FIXTURE] Epothos %s versus Durlock Nightmare Adept, %s\n",getenv("WRATH_TEST_JUGGER_NIGHTMARE")?"Juggernaut":"Genie",getenv("WRATH_TEST_JUGGER_NIGHTMARE")?"Ethereal 2":"Mountain 2");
    }
    if(memchr((const char *)page+1024,0,3072)&&strstr((const char *)page+1024,"w_p1:")){extern void wrath_online_ensure_transition_board(void);wrath_online_ensure_transition_board();}
    {extern void wrath_netlab_prepare_relaunch(void *,unsigned);agreed=*page;wrath_netlab_prepare_relaunch(&agreed,sizeof agreed);page=&agreed;}
    {extern uint32_t wrath_netlab_frame(void);const char *duel=getenv("WRATH_ONLINE_DUEL");
     if(duel&&duel[0]=='1'&&wrath_netlab_frame()>0){
        const char *parent=getenv("RECOMP_WINDOW_PARENT");if(parent)PostMessageA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_APP+63,0,0);
        fprintf(stderr,"[ONLINE] stand-alone duel complete; returning to title\n");fflush(stderr);return 1;
     }}
    if(!GetModuleFileNameA(NULL,exe,sizeof exe))return 0;
    const char *save_directory=getenv("WRATH_SAVE_DIR");
    if(!save_directory||!*save_directory)save_directory=".\\SaveData";
    if(snprintf(relative,sizeof relative,"%s\\relaunch-%lu.bin",save_directory,(unsigned long)GetCurrentProcessId())>=sizeof relative)return 0;
    if(!GetFullPathNameA(relative,sizeof path,path,NULL))return 0;
    file=fopen(path,"wb");if(!file)return 0;
    if(fwrite(page,1,sizeof *page,file)!=sizeof *page){fclose(file);DeleteFileA(path);return 0;}
    fclose(file);
    if(getenv("RECOMP_WATCHDOG_SECS")) {
        char last[MAX_PATH];
        if(snprintf(last,sizeof last,"%s\\relaunch-last.bin",save_directory)<sizeof last)CopyFileA(path,last,FALSE);
    }
    snprintf(command,sizeof command,"\"%s\" --wrath-relaunch \"%s\"",exe,path);
    /* A diagnostic menu timeline must not start again during gameplay. */
    _putenv_s("RECOMP_PAD_SCRIPT","");
    live=getenv("RECOMP_PAD_LIVE");
    if(live && *live) {
        char next[MAX_PATH];snprintf(next,sizeof next,"%s.next",live);
        _putenv_s("RECOMP_PAD_LIVE",next);
        fprintf(stderr,"[RELAUNCH] gameplay live input: %s\n",next);
    }
    { extern int xbox_InputPromptStyle(void);char style[16];
      snprintf(style,sizeof style,"%d",xbox_InputPromptStyle());
      _putenv_s("RECOMP_LAST_INPUT_STYLE",style); }
    startup.cb=sizeof startup;startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    if(!CreateProcessA(exe,command,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&startup,&child)) {
        fprintf(stderr,"[RELAUNCH] failed to start gameplay instance: Windows error %lu\n",GetLastError());
        DeleteFileA(path);return 0;
    }
    fprintf(stderr,"[RELAUNCH] preserved 4096-byte launch page; new instance PID %lu\n",child.dwProcessId);
    CloseHandle(child.hThread);CloseHandle(child.hProcess);fflush(stderr);
    return 1;
}

/* A host may leave the terminal result scene before this PC's fade finishes.
 * Join the normal shared-page relaunch path and retire this entire old worker. */
static void wrath_remote_result_relaunch(const void *data,unsigned size){
    if(size!=sizeof(XBOX_LAUNCH_DATA_PAGE)){fprintf(stderr,"[ONLINE LOAD] invalid forced page size\n");ExitProcess(81);}
    XBOX_LAUNCH_DATA_PAGE page;memcpy(&page,data,sizeof page);
    if(!wrath_relaunch(&page)){fprintf(stderr,"[ONLINE LOAD] forced relaunch failed\n");ExitProcess(81);}
    fflush(stderr);ExitProcess(0);
}

static int wrath_copy_online_cache(const char *source,const char *target,unsigned depth)
{
    if(depth>16)return 0;
    if(!CreateDirectoryA(target,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    char pattern[MAX_PATH];if(snprintf(pattern,sizeof pattern,"%s/*",source)>=(int)sizeof pattern)return 0;
    WIN32_FIND_DATAA entry;HANDLE search=FindFirstFileA(pattern,&entry);if(search==INVALID_HANDLE_VALUE)return 0;
    int ok=1;do{
        if(!strcmp(entry.cFileName,".")||!strcmp(entry.cFileName,".."))continue;
        if(entry.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT){ok=0;break;}
        char from[MAX_PATH],to[MAX_PATH];
        if(snprintf(from,sizeof from,"%s/%s",source,entry.cFileName)>=(int)sizeof from||snprintf(to,sizeof to,"%s/%s",target,entry.cFileName)>=(int)sizeof to){ok=0;break;}
        if(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)ok=wrath_copy_online_cache(from,to,depth+1);
        else {
            WIN32_FILE_ATTRIBUTE_DATA existing;
            /* Repeated lobby starts reuse immutable disc-cache files. Changed
             * profiles/configuration still copy, as do missing or stale files. */
            int same=GetFileAttributesExA(to,GetFileExInfoStandard,&existing)&&
                !(existing.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
                entry.nFileSizeHigh==existing.nFileSizeHigh&&entry.nFileSizeLow==existing.nFileSizeLow&&
                CompareFileTime(&entry.ftLastWriteTime,&existing.ftLastWriteTime)==0;
            ok=same||CopyFileA(from,to,FALSE)!=0;
        }
        if(!ok)break;
    }while(FindNextFileA(search,&entry));FindClose(search);return ok;
}

#include "pc_online_session.h"
#include "pc_online_options.h"
int wrath_start_online_test(const char *role,const char *address,unsigned port,const char *token,const char *build,unsigned selection,unsigned players,unsigned slot,const unsigned *factions,const unsigned *armies,const unsigned *colors,const char (*names)[64])
{
    {extern void wrath_online_shell_return(void);wrath_online_shell_return();}
    if(!wrath_online_map_supported(selection,players)||slot>=players)return 0;
    for(unsigned i=0;i<players;i++){if(factions[i]>3||colors[i]>3||armies[i]>0x7fffff)return 0;}
    const char *bots_text=getenv("WRATH_NET_BOTS"),*difficulty_text=getenv("WRATH_NET_BOT_DIFFICULTY");
    unsigned bots=bots_text?(unsigned)strtoul(bots_text,NULL,10):0,difficulty=difficulty_text?(unsigned)atoi(difficulty_text):2;
    if(bots&1||bots>>players||difficulty<1||difficulty>3)return 0;
    unsigned bot_levels[4]={difficulty,difficulty,difficulty,difficulty},rules[6]={0,0,0,1,0,0};const char *opts=getenv("WRATH_NET_BOT_LEVELS");if(opts&&sscanf(opts,"%u,%u,%u,%u",bot_levels,bot_levels+1,bot_levels+2,bot_levels+3)!=4)return 0;opts=getenv("WRATH_ONLINE_RULES");if(opts&&sscanf(opts,"%u,%u,%u,%u,%u,%u",rules,rules+1,rules+2,rules+3,rules+4,rules+5)!=6)return 0;if(!wrath_options_valid(bot_levels,rules))return 0;
    unsigned teams[4]={0,1,2,3};const char *team_text=getenv("WRATH_ONLINE_TEAMS");if(team_text&&sscanf(team_text,"%u,%u,%u,%u",teams,teams+1,teams+2,teams+3)!=4)return 0;
    unsigned opponents=0;for(unsigned i=0;i<4;i++){if(teams[i]>3)return 0;if(i<players)opponents|=1u<<teams[i];}if(!(opponents&(opponents-1)))return 0;
    XBOX_LAUNCH_DATA_PAGE page;FILE *file=fopen(selection==WRATH_ONLINE_DUEL?"assets/online-duel.bin":"assets/online-board.bin","rb");
    if(!file)return 0;size_t bytes=fread(&page,1,sizeof page,file);fclose(file);if(bytes!=sizeof page)return 0;
    if(wrath_online_is_board(selection)){
        char source[3072],result[3072]={0};memcpy(source,(char *)&page+1024,sizeof source);if(!memchr(source,0,sizeof source))return 0;
        char map[32];snprintf(map,sizeof map,"%s",wrath_online_maps[selection]);if(selection<WRATH_ONLINE_DUEL)map[9]=(char)('0'+players);
        size_t used=0;char *context=NULL;
        for(char *part=strtok_s(source," ",&context);part;part=strtok_s(NULL," ",&context)){
            char replacement[128];const char *value=part;
            if(!strncmp(part,"w_stratmap:",11)){snprintf(replacement,sizeof replacement,"w_stratmap:%s",map);value=replacement;}
            else if(!strncmp(part,"packfilename:",13)){snprintf(replacement,sizeof replacement,"packfilename:strat_%s",map);value=replacement;}
            else for(unsigned i=0;i<4;i++){
                char key[40];snprintf(key,sizeof key,"w_stream%u:",i+1);
                if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%d",key,i<players?((bots&(1u<<i))?-1:(int)(i^2u)):-2);value=replacement;break;}
                snprintf(key,sizeof key,"w_color%u:",i+1);if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%u",key,colors[i]);value=replacement;break;}
                snprintf(key,sizeof key,"w_team%u:",i+1);if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%u",key,teams[i]);value=replacement;break;}
                snprintf(key,sizeof key,"w_realm%u:",i+1);if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%s",key,wrath_online_realms[factions[i]]);value=replacement;break;}
                snprintf(key,sizeof key,"w_name%u:",i+1);if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%s",key,i<players?names[i]:"");value=replacement;break;}
                snprintf(key,sizeof key,"w_customArmy%u:",i+1);if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%u",key,armies[i]);value=replacement;break;}
                snprintf(key,sizeof key,"w_AILevel%u:",i+1);if(!strncmp(part,key,strlen(key))){snprintf(replacement,sizeof replacement,"%s%u",key,(bots&(1u<<i))?bot_levels[i]:0);value=replacement;break;}
            }
            for(unsigned r=0;r<6;r++)if(!_strnicmp(part,wrath_rule_keys[r],strlen(wrath_rule_keys[r]))){snprintf(replacement,sizeof replacement,"%s%s",wrath_rule_keys[r],wrath_rule_values[r][rules[r]]);value=replacement;break;}
            size_t length=strlen(value);if(used+length+2>sizeof result)return 0;memcpy(result+used,value,length);used+=length;result[used++]=' ';
        }
        int color_length=snprintf(result+used,sizeof result-used,"w_color1:%u w_color2:%u w_color3:%u w_color4:%u ",colors[0],colors[1],colors[2],colors[3]);if(color_length<0||color_length>=(int)(sizeof result-used))return 0;used+=color_length;
        memset((char *)&page+1024,0,3072);memcpy((char *)&page+1024,result,used);
    }
    char number[16];snprintf(number,sizeof number,"%u",port);
    const char *current_saves=getenv("WRATH_SAVE_DIR");char saves[MAX_PATH];
    if(!current_saves||!*current_saves)current_saves="SaveData";
    if(snprintf(saves,sizeof saves,"%s/OnlineTestData-%s-p%u",current_saves,role,slot+1)>=(int)sizeof saves)return 0;
    if(!CreateDirectoryA(saves,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    /* A gameplay relaunch assumes the shell has already populated partition 5.
     * Seed its private copy; an empty cache stalls before the network frame loop. */
    char source_cache[MAX_PATH],target_cache[MAX_PATH];
    if(snprintf(source_cache,sizeof source_cache,"%s/Cache",current_saves)>=(int)sizeof source_cache||
       snprintf(target_cache,sizeof target_cache,"%s/Cache",saves)>=(int)sizeof target_cache||
       !wrath_copy_online_cache(source_cache,target_cache,0))return 0;
    _putenv_s("WRATH_ONLINE_DUEL",selection==WRATH_ONLINE_DUEL?"1":"");
    _putenv_s("WRATH_ONLINE_BASE_SAVES",current_saves);
    char names_text[260];snprintf(names_text,sizeof names_text,"%s|%s|%s|%s",names[0],names[1],names[2],names[3]);_putenv_s("WRATH_ONLINE_NAMES",names_text);
    char color_text[32];snprintf(color_text,sizeof color_text,"%u,%u,%u,%u",colors[0],colors[1],colors[2],colors[3]);_putenv_s("WRATH_ONLINE_COLORS",color_text);
    char room[256];snprintf(room,sizeof room,"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",selection,players,factions[0],factions[1],factions[2],factions[3],armies[0],armies[1],armies[2],armies[3]);_putenv_s("WRATH_ONLINE_SETTINGS",room);
    _putenv_s("WRATH_SAVE_DIR",saves);
    /* Per-unit CSV traces are diagnostic-only: formatting/flushing them on
     * every board frame adds disk stalls to normal online play. */
    _putenv_s("WRATH_NET_LAB_ROLE",role);_putenv_s("WRATH_NET_LAB_ADDRESS",address);
    _putenv_s("WRATH_NET_LAB_PORT",number);_putenv_s("WRATH_NET_LAB_TOKEN",token);_putenv_s("WRATH_NET_LAB_BUILD",build);
    _putenv_s("WRATH_NET_LAB_INPUT","live");_putenv_s("WRATH_NET_LAB_STABLE_RNG","1");
    _putenv_s("WRATH_NET_LAB_RECONCILE","2");
    _putenv_s("WRATH_NET_LAB_VERIFY_STATE","1");
    char count_text[8],slot_text[8];snprintf(count_text,sizeof count_text,"%u",players);snprintf(slot_text,sizeof slot_text,"%u",slot);
    _putenv_s("WRATH_NET_PLAYERS",count_text);_putenv_s("WRATH_NET_SLOT",slot_text);_putenv_s("RECOMP_USB_PADS",count_text);
    fprintf(stderr,"[ONLINE] Starting %u players; local slot %u; factions %u,%u,%u,%u\n",players,slot+1,factions[0],factions[1],factions[2],factions[3]);
    fprintf(stderr,"[ONLINE] gameplay port=%u colors=%u,%u,%u,%u\n",port,colors[0],colors[1],colors[2],colors[3]);
    fprintf(stderr,"[ONLINE OPTIONS] levels=%u,%u,%u,%u rules=%u,%u,%u,%u,%u,%u\n",bot_levels[0],bot_levels[1],bot_levels[2],bot_levels[3],rules[0],rules[1],rules[2],rules[3],rules[4],rules[5]);
    fprintf(stderr,"[ONLINE TEAMS] %u,%u,%u,%u\n",teams[0],teams[1],teams[2],teams[3]);
    if(!wrath_relaunch(&page))return 0;
    /* The persistent window owns the replacement process as well. */
    ExitProcess(0);return 1;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow)
{
    extern void wrath_netlab_membership_callback(void (*)(unsigned));extern void wrath_online_membership(unsigned);wrath_netlab_membership_callback(wrath_online_membership);
    void *xbe_data = NULL;
    size_t xbe_size = 0;

    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    set_project_working_directory();
    {extern void wrath_netlab_set_pointer_source(int (*)(float *,float *,uint32_t *));extern int xbox_MenuPointer(float *,float *,uint32_t *);wrath_netlab_set_pointer_source(xbox_MenuPointer);}
    if(timeBeginPeriod(1)==TIMERR_NOERROR)atexit(wrath_release_timer);
    {
        char settings[MAX_PATH],value[32];int height,window_height;
        extern void mcpx_apu_set_volume(int);
        const char *settings_override=getenv("WRATH_SETTINGS_FILE");GetFullPathNameA(settings_override&&*settings_override?settings_override:"settings.ini",sizeof settings,settings,NULL);
        if(!getenv("RECOMP_WIDESCREEN"))_putenv_s("RECOMP_WIDESCREEN",GetPrivateProfileIntA("Video","Widescreen",0,settings)?"1":"0");
        height=GetPrivateProfileIntA("Video","RenderHeight",1080,settings);
        if(height!=480&&height!=720&&height!=1080&&height!=1440)height=480;
        snprintf(value,sizeof value,"%d",height);
        if(!getenv("RECOMP_RENDER_HEIGHT"))_putenv_s("RECOMP_RENDER_HEIGHT",value);
        window_height=GetPrivateProfileIntA("Video","WindowHeight",720,settings);
        snprintf(value,sizeof value,"%d",window_height);
        if(!getenv("RECOMP_WINDOW_HEIGHT"))_putenv_s("RECOMP_WINDOW_HEIGHT",value);
        if(GetPrivateProfileIntA("Video","Fullscreen",0,settings))_putenv_s("RECOMP_FULLSCREEN","1");
        {const char *volume=getenv("RECOMP_AUDIO_VOLUME");
         mcpx_apu_set_volume(volume?atoi(volume):GetPrivateProfileIntA("Audio","Volume",100,settings));}
    }

    /* Unbuffered output for immediate visibility during debugging */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    /* This title uses raw XDK GPU/APU code rather than host API calls.
     * Enable the existing device models and title-built dispatcher events.
     * Preserve explicit environment settings for diagnostic comparisons. */
    if (!getenv("RECOMP_PB_EXEC")) _putenv_s("RECOMP_PB_EXEC", "1");
    if (!getenv("RECOMP_FB_WINDOW")) _putenv_s("RECOMP_FB_WINDOW", "1");
    if (!getenv("RECOMP_HW_GPU")) _putenv_s("RECOMP_HW_GPU", "1");
    if (!getenv("RECOMP_GPU_PRESENT")) _putenv_s("RECOMP_GPU_PRESENT", "1");
    if (!getenv("RECOMP_RENDER_STEP")) _putenv_s("RECOMP_RENDER_STEP", "1");
    if (!getenv("RECOMP_HEAP_RECLAIM")) _putenv_s("RECOMP_HEAP_RECLAIM", "1");
    if (!getenv("RECOMP_TITLE_KEVENTS")) _putenv_s("RECOMP_TITLE_KEVENTS", "1");
    if (!getenv("RECOMP_VBLANK")) _putenv_s("RECOMP_VBLANK", "1");
    if (!getenv("RECOMP_AC97_READY")) _putenv_s("RECOMP_AC97_READY", "1");
    if (!getenv("RECOMP_USB")) _putenv_s("RECOMP_USB", "1");
    if (!getenv("RECOMP_KEYBOARD")) _putenv_s("RECOMP_KEYBOARD", "1");
    if (!getenv("RECOMP_PC_CONTROLS")) _putenv_s("RECOMP_PC_CONTROLS", "1");
    if (!getenv("RECOMP_CLOSE_EXITS")) _putenv_s("RECOMP_CLOSE_EXITS", "1");
    /* GP DSP effects are currently a passthrough stub. Follow its allocated
     * scratch buffer to acknowledge commands, rather than hardcoding a VA. */
    if (!getenv("RECOMP_DSP_ACK")) _putenv_s("RECOMP_DSP_ACK", "[0x47D9A8]+0x810");
    if(!getenv("RECOMP_WINDOW_PARENT") && !s_have_relaunch && !getenv("RECOMP_SEPARATE_WINDOWS")) {
        extern int wrath_persistent_window(void);
        return wrath_persistent_window();
    }
    {const char *parent=getenv("RECOMP_WINDOW_PARENT"),*role=getenv("WRATH_NET_LAB_ROLE");
     if(parent)PostMessageA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_APP+65,role&&!strcmp(role,"join"),0);}
    printf("=== Wrath Unleashed - Static Recompilation ===\n");
    printf("Loading XBE...\n");

    /* Install VEH handler (first handler in chain) */
    /* Load symbols up front rather than from inside the handler: at fault
     * time the process is already in a bad way, and SymInitialize
     * allocates. Failure is not fatal -- the handler prints no name. */
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    AddVectoredExceptionHandler(1, veh_handler);

    /* Step 1: Load XBE */
    if (!load_xbe(YOUR_GAME_XBE_PATH, &xbe_data, &xbe_size)) {
        MessageBoxA(NULL, "Failed to load default.xbe.\n"
                    "Place the game files in the 'game' subdirectory.",
                    "Recomp", MB_ICONERROR);
        return 1;
    }
    printf("XBE loaded: %zu bytes\n", xbe_size);

    /* Step 2: Initialize Xbox memory layout */
    printf("Initializing Xbox memory layout...\n");
    if (!xbox_MemoryLayoutInit(xbe_data, xbe_size)) {
        MessageBoxA(NULL, "Failed to initialize Xbox memory layout.\n"
                    "The required virtual address range may be unavailable.",
                    "Recomp", MB_ICONERROR);
        free(xbe_data);
        return 1;
    }

    g_xbox_mem_offset = xbox_GetMemoryOffset();
    printf("Xbox memory mapped. Offset: 0x%llX\n", (unsigned long long)g_xbox_mem_offset);

    /* Bring up the emulated APU.
     *
     * Gated on the same variable that unmaps its registers, because the two
     * halves are useless apart: a trap with no model declines every access,
     * and a model nothing traps into never sees a register. The APU walks
     * Xbox physical RAM to find voice buffers, so it gets the guest RAM
     * base. */
    if (getenv("RECOMP_AC97_READY")) {
        g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
        fprintf(stderr, "[BOOT] emulated APU %s\n",
                g_apu_state ? "up" : "FAILED to initialise");
    }

    /* Step 3: Initialize Xbox kernel */
    printf("Initializing Xbox kernel replacement...\n");
    xbox_kernel_init();

    /* Step 4: Set game directory for file I/O path translation */
    {
        extern void xbox_path_init(const char *game_dir, const char *save_dir);
        const char *save_dir = getenv("WRATH_SAVE_DIR");
        xbox_path_init(YOUR_GAME_DIR, save_dir && *save_dir ? save_dir : ".\\SaveData");
    }

    /* Step 5: Initialize kernel bridge (thunk table in Xbox memory) */
    printf("Initializing kernel bridge...\n");
    xbox_kernel_bridge_init();
    xbox_SetGuestRelaunchHandler(wrath_relaunch);
    {extern void wrath_netlab_set_remote_relaunch(void (*)(const void *,unsigned));wrath_netlab_set_remote_relaunch(wrath_remote_result_relaunch);}
    /* D3D index-buffer fence: NOP tag 5 completes device+0x1DCC. */
    xbox_Nv2aBindNotifyEvent(0x004528F8u,0x1DCCu,5);
    if(s_have_relaunch) {
        uint32_t va=xbox_RestoreGuestLaunchData(&s_relaunch_data);
        if(!va){fprintf(stderr,"[RELAUNCH] cannot restore launch page\n");return 1;}
        fprintf(stderr,"[RELAUNCH] restored launch page at %08X for gameplay startup\n",va);
        DeleteFileA(s_relaunch_file);
    }

    /* Step 6: Initialize stack */
    g_esp = XBOX_STACK_TOP;

    /*
     * TODO: Pre-initialize CRT globals if needed.
     *
     * Many Xbox games use the MSVC CRT. The CRT's __heap_init sets up a
     * heap descriptor at a game-specific address. You may need to
     * pre-initialize __active_heap to avoid small-block heap issues:
     *
     *   uint32_t *active_heap = (uint32_t *)((uint8_t *)g_xbox_mem_offset + ACTIVE_HEAP_VA);
     *   *active_heap = 1;  // 1 = system heap (HeapAlloc), avoids SBH init
     *
     * Find ACTIVE_HEAP_VA by searching the disassembly for __heap_init
     * or by looking for the CRT's __active_heap global in the data section.
     */

    printf("\n=== Initialization complete ===\n");
    printf("Entry point: 0x%08X\n", YOUR_GAME_ENTRY_POINT);
    printf("ESP: 0x%08X\n", g_esp);

    /* Build the flat dispatch table before the guest runs.
     *
     * Without this recomp_lookup falls back to a binary search over the
     * whole function table -- roughly log2(n) branches on *every*
     * indirect call, which for a 45,000-function C++ title is about 16
     * every time the game goes through a vtable. Half-Life 2 spent most
     * of its static initialisation inside recomp_lookup for exactly this
     * reason, and it read as a hang.
     *
     * Optional by design: if the allocation fails the search still works,
     * so a failure is worth one line and not a fatal error. */
    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch unavailable; "
                        "indirect calls will use the binary search\n");

    xbox_OhciInit();

    /* Arm the hang watchdog. Does nothing unless RECOMP_WATCHDOG_SECS is set,
     * and must be called from this thread -- the guest registers it samples are
     * thread-local, so it has to be handed the copies belonging to the thread
     * that runs guest code.
     *
     * Not optional boilerplate: without this call RECOMP_WATCHDOG_SECS is
     * silently inert, and the one diagnostic that tells a hang from slowness
     * does nothing while appearing to be set. */
    xbox_WatchdogStart();

    /* Step 7: Call the recompiled entry point */
    printf("\nStarting game...\n");
    fflush(stdout);

    xbe_entry_point();

    printf("\nGame returned. Cleaning up...\n");

    /* Cleanup */
    xbox_kernel_shutdown();
    xbox_MemoryLayoutShutdown();
    free(xbe_data);

    return 0;
}

/* â”€â”€ XBE Loading â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€ */

static BOOL load_xbe(const char *path, void **out_data, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Cannot open XBE: %s\n", path);
        return FALSE;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size <= 0) {
        fclose(f);
        return FALSE;
    }

    void *data = malloc((size_t)size);
    if (!data) {
        fclose(f);
        return FALSE;
    }

    if (fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        fclose(f);
        return FALSE;
    }

    fclose(f);
    *out_data = data;
    *out_size = (size_t)size;
    return TRUE;
}

/* Console entry point (for debugging -- lets you see printf output) */
int main(int argc, char **argv)
{
    if(argc==3 && !strcmp(argv[1],"--wrath-save-dir"))_putenv_s("WRATH_SAVE_DIR",argv[2]);
    if(argc==3 && !strcmp(argv[1],"--wrath-relaunch")) {
        FILE *file=fopen(argv[2],"rb");
        if(!file || fread(&s_relaunch_data,1,sizeof s_relaunch_data,file)!=sizeof s_relaunch_data) {
            if(file)fclose(file);fprintf(stderr,"[RELAUNCH] missing or incomplete launch page\n");return 1;
        }
        fclose(file);
        if(s_relaunch_data.LaunchDataType!=0 || s_relaunch_data.TitleId!=0x4C41000Fu)return 1;
        strncpy(s_relaunch_file,argv[2],sizeof s_relaunch_file-1);
        s_have_relaunch=1;
    }
    return WinMain(GetModuleHandle(NULL), NULL, GetCommandLineA(), SW_SHOW);
}


