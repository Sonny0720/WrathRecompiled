#include "../src/pc_sound_queue.h"
#include <stdio.h>
#include <string.h>
static uint32_t memory[128];
static ptrdiff_t offset;
static unsigned calls[3];
static void init(void){memset(memory,0,sizeof memory);memset(calls,0,sizeof calls);offset=(ptrdiff_t)memory-0x1000;memory[0]=memory[1]=0x1000;for(int i=1;i<=3;i++){memory[i*8]=memory[i*8+1]=0x1000+i*32;}}
static void append(int i){uint32_t node=0x1000+i*32,tail=memory[1];memory[i*8]=0x1000;memory[i*8+1]=tail;*(uint32_t *)(offset+tail)=node;memory[1]=node;}
static void drain(void){while(memory[0]!=0x1000){uint32_t node=memory[0];int i=(node-0x1000)/32;wrath_sound_detach_pending(offset,node);calls[i-1]++;}}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
 init();CHECK(!wrath_sound_detach_pending(offset,0x1020));drain();CHECK(!calls[0]);
 init();append(1);CHECK(wrath_sound_detach_pending(offset,0x1020));calls[0]++;drain();CHECK(calls[0]==1);CHECK(memory[0]==0x1000&&memory[1]==0x1000);
 init();append(1);append(2);append(3);CHECK(wrath_sound_detach_pending(offset,0x1040));calls[1]++;drain();CHECK(calls[0]==1&&calls[1]==1&&calls[2]==1);
 init();append(1);append(2);CHECK(wrath_sound_detach_pending(offset,0x1020));/* Voice 1 destroyed: its notification must never run. */drain();CHECK(!calls[0]&&calls[1]==1);CHECK(!wrath_sound_detach_pending(offset,0x1020));
 init();append(1);wrath_sound_detach_pending(offset,0x1020);append(1);drain();CHECK(calls[0]==1);
 puts("PASS: immediate completion is delivered once, destroyed voices are detached, remaining notifications retain queue order.");return 0;
}
