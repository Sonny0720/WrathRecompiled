#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t ram[1024];
static unsigned count;
static uint32_t methods[8], values[8];
ptrdiff_t xbox_GetMemoryOffset(void) { return (ptrdiff_t)(uintptr_t)ram - 0x80000000u; }
uint32_t xbox_ContiguousAllocatedBytes(void) { return sizeof ram; }
void nv2a_pb_exec_report(void) {}
void nv2a_pb_exec_method(uint32_t subch, uint32_t method, uint32_t value)
{
    (void)subch;
    if (count < 8) { methods[count] = method; values[count] = value; }
    count++;
}
void nv2a_pb_scan(uint32_t start, uint32_t end);
static void command(unsigned offset, uint32_t method, uint32_t value)
{
    ram[offset / 4] = (1u << 18) | method;
    ram[offset / 4 + 1] = value;
}
int main(void)
{
    _putenv_s("RECOMP_PB_EXEC", "1");
    command(0x100, 0x1D6C, 0);
    command(0x108, 0x1D70, 7);
    nv2a_pb_scan(0x80000100, 0x80000110);
    if (count != 2 || methods[1] != 0x1D70 || values[1] != 7) return 1;
    count = 0;
    command(0x200, 0x1D6C, 4);
    ram[0x208 / 4] = 0x101; /* FIFO jump to physical 0x100 */
    command(0x100, 0x1D70, 8);
    nv2a_pb_scan(0x80000200, 0x80000108);
    if (count != 2 || methods[0] != 0x1D6C || values[0] != 4 ||
        methods[1] != 0x1D70 || values[1] != 8) return 2;
    count = 0;
    ram[0x200 / 4] = 0xFFF00001; /* invalid destination must stop safely */
    nv2a_pb_scan(0x80000200, 0x80000108);
    if (count) return 3;
    puts("FIFO regression passed: forward, wrapped completion, invalid jump.");
    return 0;
}
