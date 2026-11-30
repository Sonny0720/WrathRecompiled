#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t memory[0x800000];static uint32_t g_ecx,g_esp;static int calls;
#define MEM8(a) (*(uint8_t *)(memory+(uint32_t)(a)))
#define MEM32(a) (*(uint32_t *)(memory+(uint32_t)(a)))
static int guest_object(uint32_t p){return p>=0x10000&&p<0x3fff000;}
static uint32_t wrath_netlab_frame(void){return 10;}
static int wrath_netlab_board_move(uint32_t *unit,uint32_t *hex){(void)unit;(void)hex;return 0;}
static void original_board_move(void){calls++;MEM8(0x50004)=255;g_esp+=12;}
#include "../src/pc_board_moves.inc"
int main(void){
 const struct{uint32_t target;int present,expected;} cases[]={{0x50070,0,1},{0x50070,1,0},{0x4fff0,0,0},{0x50071,0,0},{0x50150,0,1},{0x501c0,0,0},{0xffffffff,0,0}};
 for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
  memset(memory,0,sizeof memory);calls=0;g_ecx=0x10000;g_esp=0x700000;MEM32(g_ecx+0x2a4)=0x20000;MEM32(0x20134)=0x50000;MEM32(0x20114)=4;
  MEM32(g_esp+4)=0x30000;MEM32(g_esp+8)=cases[i].target;MEM32(0x30228)=0x50000;MEM8(0x50018)=1;MEM8(0x50004)=7;
  if(cases[i].target<sizeof memory)MEM8(cases[i].target)=cases[i].present;
  sub_00278350();if(calls!=cases[i].expected||g_esp!=0x70000c||(!calls&&MEM8(0x50004)!=7)){fprintf(stderr,"guard case %u failed\n",i);return 1;}
 }
 puts("PASS: 7 board move cases; invalid destinations preserve occupancy.");return 0;
}
