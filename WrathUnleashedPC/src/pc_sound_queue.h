#ifndef WRATH_PC_SOUND_QUEUE_H
#define WRATH_PC_SOUND_QUEUE_H
#include <stdint.h>
#include <stddef.h>
/* Caller owns the emulated interrupt gate. A self-linked entry is idle.
 * Claiming a pending notification leaves every other voice in queue order. */
static int wrath_sound_detach_pending(ptrdiff_t memory_offset,uint32_t node)
{
    uint32_t *entry=(uint32_t *)(memory_offset+(uintptr_t)node);
    uint32_t next=entry[0],previous=entry[1];
    if(next==node)return 0;
    *(uint32_t *)(memory_offset+(uintptr_t)next+4)=previous;
    *(uint32_t *)(memory_offset+(uintptr_t)previous)=next;
    entry[0]=entry[1]=node;
    return 1;
}
#endif
