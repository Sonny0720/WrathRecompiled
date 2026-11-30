#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t memory[0x200000];
static uint32_t eax,ecx,edx,esp,esi,edi,ebx,g_ebp,g_seh_ebp;
#define MEM8(a) (*(uint8_t *)(memory+(uint32_t)(a)))
#define MEM32(a) (*(uint32_t *)(memory+(uint32_t)(a)))
#define PUSH32(s,v) do{(s)-=4;MEM32(s)=(v);}while(0)
#define POP32(s,v) do{(v)=MEM32(s);(s)+=4;}while(0)
#define LO8(v) ((uint8_t)(v))
#define SET_LO8(v,b) ((v)=((v)&0xffffff00u)|(uint8_t)(b))
#define CMP_EQ(a,b) ((a)==(b))
#define CMP_NE(a,b) ((a)!=(b))
#define CMP_GE(a,b) ((a)>=(b))
#define CMP_LE(a,b) ((a)<=(b))
#define RECOMP_ABI_CALL(address,fn) fn()
static void sub_001C7670(void){esp+=4;}
static void sub_001C7680(void){eax=0x20000;esp+=4;}
static void sub_000DCC40(void){abort();}
static void sub_00191630(void){abort();}
static void sub_001915E0(void){abort();}
#include "temple_healing_guest.inc"
int main(void){
    const struct {int health,maximum,kind,magic,expected;} cases[]={
        {40,100,2,1,65},{80,100,2,1,100},{100,100,2,1,100},
        {40,100,3,1,90},{80,100,3,1,100},{40,100,2,0,40},
        {40,100,3,0,90},{40,100,1,1,40},{0,100,2,1,25}
    };
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        memset(memory,0,sizeof memory);ecx=0x10000;esp=0x100000;
        MEM32(ecx+0x504)=cases[i].health;MEM32(ecx+0x508)=cases[i].maximum;
        MEM8(0x20149)=cases[i].magic;MEM32(esp+4)=cases[i].kind;
        sub_0028CC10();int result=(int)MEM32(0x10504);
        if(result!=cases[i].expected||esp!=0x100008){fprintf(stderr,"healing case %u: %d expected %d\n",i,result,cases[i].expected);return 1;}
    }
    puts("Temple healing: 9 native guest cases passed.");return 0;
}
