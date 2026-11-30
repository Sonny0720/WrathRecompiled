/*
 * Memory regressions: the guest heap and address space, checked against the
 * bugs they had.
 *
 * Runs the real memory layout on the small synthetic XBE from
 * tools/conformance, so no title and no game files are needed. The bridge is
 * called through the thunk dispatcher, the path a title's kernel calls take.
 *
 * One process per mode, because the switches are read once:
 *
 *   default       No switch set. Pins what every title gets today, so a change
 *                 that alters the default shows up here.
 *   heap-reclaim  RECOMP_HEAP_RECLAIM=1. Each check fails without the fix:
 *
 *   1. A small request after a large free takes only what it needs. Reuse used
 *      to hand over the whole block, so a 16-byte request could take 2 MB.
 *   2. Freeing three neighbours in an awkward order merges all three. Merging
 *      left an empty slot behind that later frees did not step over, so the
 *      third block never joined the other two.
 *   3. NtFreeVirtualMemory(MEM_RELEASE) on memory NtAllocateVirtualMemory took
 *      from the heap gives it back. It handed the 32-bit guest slot to the host
 *      VirtualFree as a pointer, which failed, so none of it ever returned.
 *   5. MEM_DECOMMIT then MEM_COMMIT on heap memory gives zeroed pages, as on
 *      the console. Both were no-ops, so the old contents came back.
 *   6. MmFreeContiguousMemory gives a contiguous block back and the next
 *      request of that size reuses it; the default keeps the bump allocator.
 *
 *   ext-vma       RECOMP_EXT_VMA=1. A title that reserves a specific address
 *                 above the RAM mirrors gets it, can commit inside it and use
 *                 the memory, is told the truth when it asks, and is refused
 *                 cleanly for an address that would alias live memory.
 *   ext-vma-128   The same switch on a 128 MB map, where the mirrors already
 *                 reach past user space. The tracker must stay out of the way
 *                 rather than reserve a range of negative size.
 */
#include "kernel.h"
#include "xbox_memory_layout.h"
#include "guest_vmem.h"
#include "apu/apu_state.h"
#include "../../src/kernel/nv2a_vsh_interp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Provided by the generated title; this harness has none. */
typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t xbox_va);
static void regression_sync_callback(void);
recomp_func_t recomp_lookup(uint32_t xbox_va) { return xbox_va==0x00F00D00?regression_sync_callback:NULL; }
recomp_func_t recomp_lookup_manual(uint32_t xbox_va);
recomp_func_t recomp_lookup_manual(uint32_t xbox_va) { (void)xbox_va; return NULL; }

extern recomp_func_t recomp_lookup_kernel(uint32_t xbox_va);
extern RECOMP_TLS uint32_t g_eax, g_esp;

enum { S_ALLOC, S_FREE, S_QUERY, S_SYNC, N_SLOTS };
static const uint32_t ORD[N_SLOTS] = {
    184,   /* NtAllocateVirtualMemory */
    199,   /* NtFreeVirtualMemory */
    217,   /* NtQueryVirtualMemory */
    153,   /* KeSynchronizeExecution */
};

static int sync_callback_irql;
static void regression_sync_callback(void)
{
    KIRQL old=xbox_KfRaiseIrql(16);
    sync_callback_irql=old;
    xbox_KfLowerIrql(old);
    g_esp+=8;g_eax=1;
}
static uint32_t scratch;                 /* guest VA of a 64 KB block */
#define THUNK_VA (scratch)
#define STACK_VA (scratch + 0x1000)
#define OUT_VA   (scratch + 0x2000)

static uint32_t slot_va[N_SLOTS];
static int failures;
static DWORD WINAPI regression_irq_thread(void *event)
{
    int saved=xbox_IrqlEnterInterrupt(16);
    SetEvent((HANDLE)event);
    xbox_IrqlLeaveInterrupt(saved);
    return 0;
}

static uint32_t *G(uint32_t va)
{
    return (uint32_t *)((uintptr_t)va + xbox_GetMemoryOffset());
}

static void check(int ok, const char *what, const char *detail)
{
    printf("  %-66s %s", what, ok ? "PASS" : "FAIL");
    if (!ok && detail) printf(" -- %s", detail);
    putchar('\n');
    if (!ok) failures++;
}

static uint32_t call(int slot, int nargs, const uint32_t *args)
{
    uint32_t *sp = G(STACK_VA);
    int i;

    sp[0] = 0xBEEF0001u;
    for (i = 0; i < nargs; i++)
        sp[1 + i] = args[i];
    g_esp = STACK_VA;
    g_eax = 0xDEADBEEFu;
    recomp_lookup_kernel(slot_va[slot])();
    return g_eax;
}

/* NtAllocateVirtualMemory(&base, 0, &size, type, RW). On return *base and *size
 * hold what the kernel wrote back. */
static uint32_t nt_alloc_at(uint32_t *base, uint32_t *size, uint32_t type)
{
    uint32_t args[5], st;

    *G(OUT_VA) = *base;
    *G(OUT_VA + 4) = *size;
    args[0] = OUT_VA; args[1] = 0; args[2] = OUT_VA + 4;
    args[3] = type; args[4] = 0x04;
    st = call(S_ALLOC, 5, args);
    *base = *G(OUT_VA);
    *size = *G(OUT_VA + 4);
    return st;
}

/* Reserve and commit `size` bytes anywhere. */
static uint32_t nt_alloc(uint32_t size, uint32_t *out_base)
{
    uint32_t base = 0;
    uint32_t st = nt_alloc_at(&base, &size, 0x3000);

    *out_base = base;
    return st;
}

/* NtFreeVirtualMemory(&base, &size = 0, MEM_RELEASE). */
static uint32_t nt_release(uint32_t base)
{
    uint32_t args[3];

    *G(OUT_VA) = base;
    *G(OUT_VA + 4) = 0;
    args[0] = OUT_VA; args[1] = OUT_VA + 4; args[2] = 0x8000;
    return call(S_FREE, 3, args);
}

/* NtQueryVirtualMemory(base, &info); fills mbi[7] with the guest
 * MEMORY_BASIC_INFORMATION fields. */
static uint32_t nt_query(uint32_t base, uint32_t mbi[7])
{
    uint32_t args[2], st, i;

    args[0] = base; args[1] = OUT_VA + 0x100;
    st = call(S_QUERY, 2, args);
    for (i = 0; i < 7; i++)
        mbi[i] = *G(OUT_VA + 0x100 + 4 * i);
    return st;
}

static unsigned char *load_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    long n;

    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    buf = malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(buf);
        return NULL;
    }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "default";
    const char *path = argc > 2 ? argv[2] : "tools/conformance/test.xbe";
    int reclaim = !strcmp(mode, "heap-reclaim");
    int ext128 = !strcmp(mode, "ext-vma-128");
    int ext = ext128 || !strcmp(mode, "ext-vma");
    size_t xbe_len = 0;
    unsigned char *xbe;
    char d[160];
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (!reclaim && !ext && strcmp(mode, "default")) {
        printf("unknown mode '%s'\n", mode);
        return 2;
    }
    if (reclaim)
        set_env("RECOMP_HEAP_RECLAIM", "1");
    if (ext)
        set_env("RECOMP_EXT_VMA", "1");
    if (ext128)
        xbox_SetTotalRam(XBOX_DEVKIT_RAM);

    xbe = load_file(path, &xbe_len);
    if (!xbe) {
        printf("cannot read %s -- run: python tools/conformance/mkxbe.py\n", path);
        return 2;
    }
    if (!xbox_MemoryLayoutInit(xbe, xbe_len)) {
        puts("xbox_MemoryLayoutInit failed");
        return 2;
    }

    scratch = xbox_HeapAlloc(0x10000, 4096);
    for (i = 0; i < N_SLOTS; i++)
        *G(THUNK_VA + 4 * i) = 0x80000000u | ORD[i];
    xbox_kernel_set_thunk_address(THUNK_VA, N_SLOTS);
    xbox_kernel_bridge_init();
    for (i = 0; i < N_SLOTS; i++) {
        slot_va[i] = *G(THUNK_VA + 4 * i);
        if (!recomp_lookup_kernel(slot_va[i])) {
            printf("ordinal %u did not resolve to a bridge entry point\n", ORD[i]);
            return 2;
        }
    }
    printf("mode: %s\n", mode);

    /* 1. A small request after a large free. */
    if (!ext) {
        const uint32_t big = 2u * 1024 * 1024;
        uint32_t a = xbox_HeapAlloc(big, 4096);
        uint32_t guard = xbox_HeapAlloc(4096, 16);
        uint32_t s1, s2;

        (void)guard;
        xbox_HeapFree(a);
        s1 = xbox_HeapAlloc(16, 16);
        s2 = xbox_HeapAlloc(16, 16);

        if (reclaim) {
            snprintf(d, sizeof d, "block is %u bytes, expected 16", xbox_HeapBlockSize(s1));
            check(xbox_HeapBlockSize(s1) == 16, "16-byte request takes 16 bytes of a freed 2 MB", d);
            snprintf(d, sizeof d, "second request at 0x%08X, outside 0x%08X", s2, a);
            check(s2 >= a && s2 < a + big, "the rest of the block is still available", d);
        } else {
            snprintf(d, sizeof d, "block is %u bytes", xbox_HeapBlockSize(s1));
            check(s1 == a && xbox_HeapBlockSize(s1) == big,
                  "default: reuse hands over the whole freed block", d);
            check(s2 < a || s2 >= a + big,
                  "default: the second request cannot share it", NULL);
        }
    }

    /* 2. Three neighbours freed so that the third meets an empty slot. */
    if (reclaim) {
        uint32_t x = xbox_HeapAlloc(64, 16), y = xbox_HeapAlloc(64, 16);
        uint32_t z = xbox_HeapAlloc(64, 16), w = xbox_HeapAlloc(64, 16);
        uint32_t m;

        (void)w;
        xbox_HeapFree(x);
        xbox_HeapFree(y);        /* merges into x; y's slot is left empty */
        xbox_HeapFree(z);        /* must step over that slot to reach x */
        m = xbox_HeapAlloc(192, 16);
        snprintf(d, sizeof d, "got 0x%08X, expected 0x%08X", m, x);
        check(y == x + 64 && z == y + 64 && m == x,
              "three freed neighbours merge into one 192-byte block", d);
    }

    /* 3. Releasing NtAllocateVirtualMemory memory returns it. */
    if (reclaim) {
        const uint32_t size = 2u * 1024 * 1024;
        uint32_t b1, b2, st;

        st = nt_alloc(size, &b1);
        check(st == 0 && b1 != 0, "NtAllocateVirtualMemory takes 2 MB from the heap", NULL);
        st = nt_release(b1);
        snprintf(d, sizeof d, "status 0x%08X", st);
        check(st == 0, "NtFreeVirtualMemory(MEM_RELEASE) succeeds", d);
        check(xbox_HeapBlockSize(b1) == 0, "the block is no longer live", NULL);
        st = nt_alloc(size, &b2);
        snprintf(d, sizeof d, "got 0x%08X, expected 0x%08X", b2, b1);
        check(st == 0 && b2 == b1, "the next 2 MB request reuses it", d);
    }

    /* Native fallback still receives four-byte guest slots. A nonzero word
     * beside the base used to become its high half on a 64-bit host. */
    if (reclaim) {
        uint32_t va = 0x76010000u, args[3], st;
        PVOID native = VirtualAlloc(G(va), 0x10000,
                                    MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        check(native == G(va), "native fallback test allocation is at the guest VA", NULL);
        if (native == G(va)) {
            *G(OUT_VA) = va;
            *G(OUT_VA + 4) = 0x12345678u;
            *G(OUT_VA + 8) = 0x87654321u;
            args[0] = OUT_VA; args[1] = OUT_VA + 4; args[2] = MEM_RELEASE;
            st = call(S_FREE, 3, args);
            check(st == 0 && *G(OUT_VA) == 0 &&
                  *G(OUT_VA + 4) == 0x12345678u && *G(OUT_VA + 8) == 0x87654321u,
                  "native release marshals guest slots without touching neighbours", NULL);
            if (st != 0) VirtualFree(native, 0, MEM_RELEASE);
        } else if (native) VirtualFree(native, 0, MEM_RELEASE);
    }

    /* 5. Decommitted heap memory comes back zeroed. */
    if (reclaim) {
        const uint32_t size = 0x10000;
        uint32_t b1, base, sz, args[3], st;

        nt_alloc(size, &b1);
        memset(G(b1), 0xA5, size);
        *G(OUT_VA) = b1 + 0x1000;            /* decommit the second page only */
        *G(OUT_VA + 4) = 0x1000;
        args[0] = OUT_VA; args[1] = OUT_VA + 4; args[2] = 0x4000;   /* MEM_DECOMMIT */
        st = call(S_FREE, 3, args);
        base = b1 + 0x1000; sz = 0x1000;
        nt_alloc_at(&base, &sz, 0x1000);     /* MEM_COMMIT it again */
        snprintf(d, sizeof d, "status 0x%08X, page 0x%08X, neighbour 0x%08X",
                 st, *G(b1 + 0x1000), *G(b1 + 0x2000));
        check(st == 0 && *G(b1 + 0x1000) == 0 && *G(b1 + 0x1FFC) == 0 &&
              *G(b1) == 0xA5A5A5A5u && *G(b1 + 0x2000) == 0xA5A5A5A5u,
              "a decommitted page comes back zeroed, its neighbours kept", d);
    }

    /* 6. Contiguous memory can be given back. */
    if (!ext) {
        extern int xbox_ContiguousFree(uint32_t addr);
        uint32_t c1 = xbox_ContiguousAlloc(0x20000, 4096);
        uint32_t c2;

        snprintf(d, sizeof d, "free said %d", xbox_ContiguousFree(c1));
        c2 = xbox_ContiguousAlloc(0x20000, 4096);
        if (reclaim) {
            char d2[160];
            snprintf(d2, sizeof d2, "%s, got 0x%08X, expected 0x%08X", d, c2, c1);
            check(c1 && c2 == c1, "a freed contiguous block is reused", d2);
        } else {
            check(c1 && c2 != c1, "default: contiguous memory is never reused", d);
        }
    }

    /* 4. Above the RAM mirrors: [0x74000000, 0x7FFE0000) at 64 MB. */
    {
        const uint32_t hi = 0x76000000u;
        uint32_t base, size, st, mbi[7];

        if (ext128) {
            check(!guest_vmem_active(),
                  "128 MB: the mirrors reach past user space, tracker stays off", NULL);
        } else if (!ext && !reclaim) {
            base = hi; size = 0x100000;
            st = nt_alloc_at(&base, &size, 0x2000);
            snprintf(d, sizeof d, "status 0x%08X, base 0x%08X", st, base);
            check(base != hi, "default: an explicit high base is not honoured", d);
        } else if (ext) {
            /* Reserve the exact address. */
            base = hi; size = 0x100000;
            st = nt_alloc_at(&base, &size, 0x2000);
            snprintf(d, sizeof d, "status 0x%08X, base 0x%08X", st, base);
            check(st == 0 && base == hi && size == 0x100000,
                  "reserve at 0x76000000 returns that address", d);

            /* Commit the first 64 KB and use it. */
            base = hi; size = 0x10000;
            st = nt_alloc_at(&base, &size, 0x1000);
            check(st == 0 && base == hi, "commit inside the reservation succeeds", NULL);
            *G(hi) = 0xC0FFEE01u;
            *G(hi + 0xFFFC) = 0xC0FFEE02u;
            check(*G(hi) == 0xC0FFEE01u && *G(hi + 0xFFFC) == 0xC0FFEE02u,
                  "the committed memory is real", NULL);

            /* Ask about both halves. */
            st = nt_query(hi, mbi);
            snprintf(d, sizeof d, "state 0x%X size 0x%X base 0x%X", mbi[4], mbi[3], mbi[1]);
            check(st == 0 && mbi[0] == hi && mbi[1] == hi && mbi[3] == 0x10000 &&
                  mbi[4] == 0x1000, "query: the committed part is MEM_COMMIT, 64 KB", d);
            st = nt_query(hi + 0x10000, mbi);
            snprintf(d, sizeof d, "state 0x%X size 0x%X base 0x%X", mbi[4], mbi[3], mbi[1]);
            check(st == 0 && mbi[0] == hi + 0x10000 && mbi[1] == hi &&
                  mbi[3] == 0xF0000 && mbi[4] == 0x2000,
                  "query: the rest is MEM_RESERVE, 960 KB, same allocation base", d);

            /* The same range again is a conflict, not a second grant. */
            base = hi; size = 0x100000;
            st = nt_alloc_at(&base, &size, 0x2000);
            snprintf(d, sizeof d, "status 0x%08X", st);
            check(st == 0xC0000018u, "reserving it again is STATUS_CONFLICTING_ADDRESSES", d);

            /* An address inside the mirrors would alias live memory. */
            base = 0x10000000u; size = 0x100000;
            st = nt_alloc_at(&base, &size, 0x2000);
            snprintf(d, sizeof d, "status 0x%08X", st);
            check(st == 0xC0000018u, "an address inside the mirrors is refused", d);
            st = nt_query(0x10000000u, mbi);
            snprintf(d, sizeof d, "state 0x%X", mbi[4]);
            check(st == 0 && mbi[4] == 0x2000,
                  "query: the mirrors read as reserved, so a scanner moves on", d);

            /* base = 0 still comes from the heap, below the mirrors. */
            st = nt_alloc(0x10000, &base);
            snprintf(d, sizeof d, "status 0x%08X, base 0x%08X", st, base);
            check(st == 0 && base && base < 0x04000000u,
                  "base = 0 still comes from the heap", d);

            /* Release gives the range back. */
            st = nt_release(hi);
            snprintf(d, sizeof d, "status 0x%08X", st);
            check(st == 0, "release of the reservation succeeds", d);
            st = nt_query(hi, mbi);
            check(st == 0 && mbi[4] == 0x10000, "query: it reads as MEM_FREE again", NULL);
            base = hi; size = 0x100000;
            st = nt_alloc_at(&base, &size, 0x3000);
            check(st == 0 && base == hi && *G(hi) == 0,
                  "reserving it again works, and the memory is zero", NULL);
        }
    }

    if(reclaim) {
        XBOX_LAUNCH_DATA_PAGE launch={0};uint32_t launch_va;
        launch.TitleId=0x4C41000F;strcpy(launch.LaunchPath,"\\Device\\CdRom0;default.xbe");
        memset(launch.LaunchData,0xA7,sizeof launch.LaunchData);
        launch_va=xbox_RestoreGuestLaunchData(&launch);
        check(launch_va && !memcmp(G(launch_va),&launch,sizeof launch) &&
              !memcmp(xbox_LaunchDataPage,&launch,sizeof launch),
              "relaunch preserves the header and all 3072 launch-data bytes",NULL);
        {
            extern uint8_t *g_apu_ram_ptr;
            extern uint8_t *mcpx_apu_phys(uint64_t);
            uint32_t pool=xbox_ContiguousAlloc(0x20000,0x1000);
            g_apu_ram_ptr=(uint8_t *)xbox_GetMemoryOffset();
            check(pool && mcpx_apu_phys(0x10000)==(uint8_t *)G(0x80010000),
                  "audio DMA uses contiguous memory when it overlaps the XBE image",NULL);
            {
                extern ULONG_PTR __stdcall xbox_MmGetPhysicalAddress(PVOID);
                uint32_t ordinary=(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)0x10000);
                uint32_t contiguous=(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)0x80010000);
                check(ordinary!=contiguous && mcpx_apu_phys(ordinary)==(uint8_t *)G(0x10000) &&
                      mcpx_apu_phys(contiguous)==(uint8_t *)G(0x80010000),
                      "ordinary and contiguous audio pages keep distinct device addresses",NULL);
                xbox_ContiguousAlloc(0x40000,0x1000);
                check(mcpx_apu_phys(ordinary)==(uint8_t *)G(0x10000),
                      "loading more graphics memory cannot redirect a pinned audio page",NULL);
            }
        }
        {
            extern void nv2a_pb_exec_method(uint32_t,uint32_t,uint32_t);
            uint32_t get=*G(0xFD800044);

            *G(0xFD400B10)=0;
            nv2a_pb_exec_method(5,0x310,0x12340034);
            check(*G(0xFD400B10)==0x12340034 && *G(0xFD800044)==get,
                  "pattern progress marker updates in FIFO order without bypassing GET",NULL);
        }
        {
            uint32_t args[3]={0,0x00F00D00,0};
            check(call(S_SYNC,3,args)==1 && sync_callback_irql==16 && !xbox_IrqlBlocksInterrupts(),
                  "synchronized callback holds the interrupt gate and restores IRQL",NULL);
        }
        {
            extern void nv2a_pb_exec_method(uint32_t,uint32_t,uint32_t);
            extern ULONG_PTR __stdcall xbox_MmGetPhysicalAddress(PVOID);
            uint32_t color=xbox_HeapAlloc(4096,4096),vb=xbox_HeapAlloc(65539*16,16);
            uint32_t program[4]={0,(1u<<21)|0x1B,2u<<26,(15u<<12)|(1u<<11)|1};
            float (*vertices)[4]=(float (*)[4])G(vb);
            memset(G(color),0,4096);memset(vertices,0,65539*16);
            for(unsigned i=0;i<3;i++) {
                vertices[65536+i][0]=i==1?16:0;vertices[65536+i][1]=i==2?16:0;
                vertices[65536+i][2]=100;vertices[65536+i][3]=1;
            }
            memcpy(vertices[1],vertices[65536],16);memcpy(vertices[2],vertices[65537],16);
            nv2a_vsh_set_instruction(0,program);nv2a_vsh_set_start_slot(0);nv2a_vsh_set_cxt_write(0);
#define GPU_METHOD(m,v) nv2a_pb_exec_method(0,m,v)
            _putenv_s("RECOMP_HW_GPU","1");
            GPU_METHOD(0x200,16<<16);GPU_METHOD(0x204,16<<16);GPU_METHOD(0x208,0x128);GPU_METHOD(0x20C,64);
            GPU_METHOD(0x210,(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)color));
            GPU_METHOD(0x1720,(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)vb));GPU_METHOD(0x1760,(16<<8)|(4<<4)|2);
            GPU_METHOD(0x1E94,2);GPU_METHOD(0x1E60,0);GPU_METHOD(0x1E20,0xFFFFFFFF);GPU_METHOD(0x288,1);GPU_METHOD(0x28C,0x1180);
            GPU_METHOD(0x358,0x01010101);GPU_METHOD(0x30C,0);GPU_METHOD(0x35C,0);
            GPU_METHOD(0x1D90,0);
            for(unsigned mode=0;mode<3;mode++) {
                GPU_METHOD(0x1D94,0xF0);GPU_METHOD(0x17FC,5);
                if(mode==0){GPU_METHOD(0x1808,65536);GPU_METHOD(0x1808,65537);GPU_METHOD(0x1808,65538);}
                else if(mode==1)GPU_METHOD(0x1810,(2u<<24)|65536);
                else {GPU_METHOD(0x1800,1|(2<<16));GPU_METHOD(0x1808,65538);}
                GPU_METHOD(0x17FC,0);GPU_METHOD(0x130,0);
                check(*G(color+17*4)==0xFFFFFFFF,mode==0?"32-bit index commands draw vertices above index 65535":mode==1?"DRAW_ARRAYS preserves its full 24-bit start index":"mixed 16/32-bit indices preserve colliding vertex identities",NULL);
            }
            {
                const float positions[6][4]={{0,0,100,1},{4,0,100,1},{0,4,100,1},{12,12,100,1},{16,12,100,1},{12,16,100,1}};
                for(unsigned i=0;i<3;i++){memcpy(vertices[10+i],positions[i],16);memcpy(vertices[20+i],positions[3+i],16);}
                GPU_METHOD(0x1D94,0xF0);GPU_METHOD(0x17FC,6);
                GPU_METHOD(0x1810,(2u<<24)|10);GPU_METHOD(0x1810,(2u<<24)|20);
                GPU_METHOD(0x17FC,0);GPU_METHOD(0x130,0);
                check(*G(color+17*4)==0xFFFFFFFF && *G(color+(13*16+13)*4)==0xFFFFFFFF && !*G(color+(8*16+8)*4),
                      "separate array strips do not draw connecting triangles",NULL);
            }
            {
                uint32_t other=xbox_HeapAlloc(4096,4096);
                memset(G(other),0,4096);
                GPU_METHOD(0x210,(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)other));
                GPU_METHOD(0x17FC,5);GPU_METHOD(0x1810,(2u<<24)|65536);GPU_METHOD(0x17FC,0);GPU_METHOD(0x130,0);
                check(*G(other+17*4)==0xFFFFFFFF,
                      "render-target switch without a clear draws into the current target",NULL);
            }
            /* Real terrain streams exceed the bounded transform workspace.
             * Place the only visible primitive across/after its old limit. */
            {
                const uint32_t primitives[5]={5,6,7,8,9};
                const float shape[4][4]={{0,0,100,1},{16,0,100,1},{0,16,100,1},{16,16,100,1}};
                GPU_METHOD(0x210,(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)color));
                for(unsigned mode=0;mode<5;mode++)for(unsigned source=0;source<4;source++) {
                    for(unsigned v=0;v<4104;v++){memset(vertices[v],0,16);vertices[v][3]=1;}
                    unsigned first=mode==0?4095:mode==1||mode==4?4094:4096;
                    if(mode==2){memcpy(vertices[0],shape[0],16);memcpy(vertices[4095],shape[1],16);memcpy(vertices[4096],shape[2],16);}
                    else if(mode==3){memcpy(vertices[first],shape[0],16);memcpy(vertices[first+1],shape[1],16);memcpy(vertices[first+2],shape[3],16);memcpy(vertices[first+3],shape[2],16);}
                    else for(unsigned v=0;v<(mode==4?4u:3u);v++)memcpy(vertices[first+v],shape[v],16);
                    GPU_METHOD(0x1D94,0xF0);GPU_METHOD(0x17FC,primitives[mode]);
                    if(source==0)for(unsigned v=0;v<4104;v++)GPU_METHOD(0x1808,v);
                    else if(source==1)for(unsigned v=0;v<4104;v+=2)GPU_METHOD(0x1800,v|((v+1)<<16));
                    else if(source==2)for(unsigned v=0;v<4104;v+=256){unsigned n=4104-v;if(n>256)n=256;GPU_METHOD(0x1810,((n-1)<<24)|v);}
                    else for(unsigned v=0;v<4104;v++)for(unsigned c=0;c<4;c++)GPU_METHOD(0x1818,((uint32_t *)vertices[v])[c]);
                    GPU_METHOD(0x17FC,0);GPU_METHOD(0x130,0);
                    check(*G(color+17*4)==0xFFFFFFFF,
                          "large indexed/array meshes preserve primitives beyond 4096 indices",NULL);
                }
            }
#undef GPU_METHOD
        }
        HANDLE entered=CreateEventA(NULL,TRUE,FALSE,NULL),thread;
        KIRQL old=xbox_KfRaiseIrql(2);
        thread=CreateThread(NULL,0,regression_irq_thread,entered,0,NULL);
        check(entered && thread && WaitForSingleObject(entered,100)==WAIT_TIMEOUT,
              "device ISR waits until a raised-IRQL guest section finishes",NULL);
        xbox_KfLowerIrql(old);
        check(entered && thread && WaitForSingleObject(entered,3000)==WAIT_OBJECT_0,
              "deferred ISR runs after IRQL is lowered",NULL);
        if(thread){WaitForSingleObject(thread,3000);CloseHandle(thread);}
        if(entered)CloseHandle(entered);
        {
            extern uint8_t *g_apu_ram_ptr;
            MCPXAPUState *apu=calloc(1,sizeof *apu);
            float bins[NUM_MIXBINS][NUM_SAMPLES_PER_FRAME];
            uint32_t voices=xbox_HeapAlloc(256*NV_PAVS_SIZE,16);
            g_apu_ram_ptr=(uint8_t *)xbox_GetMemoryOffset();
            if(apu && voices) {
                extern void mcpx_apu_set_volume(int);
                extern void mcpx_apu_monitor_frame(MCPXAPUState *);
                extern volatile int g_audio_muted;
                for(unsigned sample=0;sample<256;sample++) {
                    apu->monitor.frame_buf[sample][0]=3000;
                    apu->monitor.frame_buf[sample][1]=-2000;
                }
                apu->ep_frame_div=7;mcpx_apu_set_volume(50);
                mcpx_apu_monitor_frame(apu);
                check(apu->monitor.frame_buf[0][0]==1500 && apu->monitor.frame_buf[255][1]==-1000,
                      "audio output preserves the VP mix and applies master volume",NULL);
                g_audio_muted=1;apu->ep_frame_div=15;mcpx_apu_monitor_frame(apu);
                check(apu->monitor.frame_buf[0][0]==0 && apu->monitor.frame_buf[255][1]==0,
                      "audio mute silences the produced samples",NULL);
                g_audio_muted=0;mcpx_apu_set_volume(100);
                {
                    extern void mcpx_apu_dsp_frame(MCPXAPUState *,float (*)[NUM_SAMPLES_PER_FRAME]);
                    memset(bins,0,sizeof bins);
                    for(unsigned i=0;i<NUM_SAMPLES_PER_FRAME;i++){bins[0][i]=2;bins[1][i]=1;}
                    apu->ep_frame_div=0;mcpx_apu_dsp_frame(apu,bins);
                    check(apu->monitor.frame_buf[0][0]>31000 && apu->monitor.frame_buf[0][0]<31200 &&
                          abs(apu->monitor.frame_buf[0][0]-2*apu->monitor.frame_buf[0][1])<=1,
                          "overlapping audio is limited without hard clipping or changing stereo balance",NULL);
                    memset(bins,0,sizeof bins);bins[0][0]=.25f;
                    apu->ep_frame_div=1;mcpx_apu_dsp_frame(apu,bins);
                    check(apu->monitor.limiter_gain>.475f && apu->monitor.limiter_gain<.49f,
                          "audio limiter releases smoothly after loud effects",NULL);
                }
                apu->regs[NV_PAPU_VPVADDR]=voices;
                {
                    extern int mcpx_apu_voice_resample(MCPXAPUState *,uint16_t,float (*)[2],int,float);
                    uint32_t table=xbox_HeapAlloc(16,16),pcm=xbox_HeapAlloc(2048,16);
                    float output[32][2];unsigned ok=1;
                    apu->regs[NV_PAPU_VPSSLADDR]=table;
                    *G(table)=pcm|0x04000000u;*G(table+4)=512|(1<<16);
                    for(unsigned i=0;i<512;i++)*(int16_t *)((uint8_t *)xbox_GetMemoryOffset()+pcm+i*2)=(int16_t)(i*32);
                    *G(voices+NV_PAVS_VOICE_CFG_FMT)=0x51800000;
                    *G(voices+NV_PAVS_VOICE_PAR_STATE)=NV_PAVS_VOICE_PAR_STATE_ACTIVE_VOICE;
                    apu->vp.ssl[0].count[0]=1;
                    for(unsigned frame=0;frame<2;frame++) {
                        if(mcpx_apu_voice_resample(apu,0,output,32,2)!=32)ok=0;
                        for(unsigned i=0;i<32;i++)if(fabsf(output[i][0]-(frame*512+i*16)/32768.0f)>0.00001f)ok=0;
                    }
                    check(ok,"voice resampling preserves half-rate pitch across frame boundaries",NULL);
                    memset(&apu->vp.linear[0],0,sizeof apu->vp.linear[0]);
                    *G(voices+NV_PAVS_VOICE_PAR_OFFSET)=0;
                    ok=mcpx_apu_voice_resample(apu,0,output,32,.5f)==32;
                    for(unsigned i=0;i<32;i++)if(fabsf(output[i][0]-i*64/32768.0f)>0.00001f)ok=0;
                    check(ok,"voice resampling advances double-rate sources correctly",NULL);
                }
                apu->regs[NV_PAPU_TVL2D]=7;
                apu->regs[NV_PAPU_TVL3D]=apu->regs[NV_PAPU_TVLMP]=0xFFFF;
                apu->regs[NV_PAPU_FETFORCE1]=NV_PAPU_FETFORCE1_SE2FE_IDLE_VOICE;
                *G(voices+7*NV_PAVS_SIZE+NV_PAVS_VOICE_TAR_PITCH_LINK)=11;
                *G(voices+11*NV_PAVS_SIZE+NV_PAVS_VOICE_TAR_PITCH_LINK)=0xFFFF;
                mcpx_apu_vp_frame(apu,bins);
                check((apu->regs[NV_PAPU_FECTL]&NV_PAPU_FECTL_FEMETHMODE_TRAPPED) &&
                      apu->regs[NV_PAPU_FEDECPARAM]==7 && apu->regs[NV_PAPU_CVL2D]==7,
                      "audio trap preserves the first idle voice for its ISR",NULL);
                {
                    extern void mcpx_apu_vp_write(void *,hwaddr,uint64_t,unsigned int);
                    mcpx_apu_vp_write(apu,NV1BA0_PIO_SET_HRTF_HEADROOM,0,4);
                    check(apu->regs[NV_PAPU_FEDECMETH]==SE2FE_IDLE_VOICE &&
                          apu->regs[NV_PAPU_FEDECPARAM]==7,
                          "other audio writes cannot overwrite a pending voice trap",NULL);
                }
                apu->regs[NV_PAPU_FECTL]=0;
                mcpx_apu_vp_frame(apu,bins);
                check(apu->regs[NV_PAPU_FEDECPARAM]==11 &&
                      apu->regs[NV_PAPU_CVL2D]==11,
                      "acknowledged idle trap resumes at the next voice",NULL);
            } else check(0,"audio trap test allocation",NULL);
            free(apu);
        }
    }
    xbox_MemoryLayoutShutdown();
    free(xbe);
    printf("\n%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
