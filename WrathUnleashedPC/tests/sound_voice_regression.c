#include "../src/pc_sound_voice.h"
#include <stdio.h>
static unsigned char memory[0x20000];
int main(void){
 ptrdiff_t base=(ptrdiff_t)memory;uint32_t *links=(uint32_t *)(memory+0x1104C);
 if(wrath_sound_voice_links_valid(base,0))return 1;
 links[0]=0x12000;links[1]=0x13000;if(!wrath_sound_voice_links_valid(base,0x11000))return 2;
 links[1]=0;/* Recorded fault: subtracting 0x4c from this null backlink crashed. */
 if(wrath_sound_voice_links_valid(base,0x11000))return 3;
 links[1]=0x13000;links[0]=0;if(wrath_sound_voice_links_valid(base,0x11000))return 4;
 links[0]=0xffffffb4;if(wrath_sound_voice_links_valid(base,0x11000))return 5;
 if(!wrath_sound_pointer(0x800512d4)||wrath_sound_pointer(0xffffffbe))return 6;
 puts("PASS: valid user/kernel voices accepted; null and wrapped links rejected.");return 0;
}
