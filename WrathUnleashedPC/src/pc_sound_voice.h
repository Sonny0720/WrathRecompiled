#ifndef WRATH_PC_SOUND_VOICE_H
#define WRATH_PC_SOUND_VOICE_H
#include <stdint.h>
#include <stddef.h>
static int wrath_sound_pointer(uint32_t p){return (p>=0x10000&&p<0x3fff000)||(p>=0x80000000u&&p<0x84000000u);}
static int wrath_sound_voice_links_valid(ptrdiff_t memory,uint32_t object){
    if(!wrath_sound_pointer(object))return 0;
    const uint32_t *links=(const uint32_t *)(memory+(uintptr_t)object+0x4C);
    return wrath_sound_pointer(links[0])&&wrath_sound_pointer(links[1]);
}
#endif
