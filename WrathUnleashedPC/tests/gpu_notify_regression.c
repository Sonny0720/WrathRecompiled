#include "kernel.h"
#include "xbox_memory_layout.h"
#include <stdio.h>
#include <stdlib.h>
typedef void (*GuestFunction)(void);
GuestFunction recomp_lookup(uint32_t va){(void)va;return NULL;}
GuestFunction recomp_lookup_manual(uint32_t va){(void)va;return NULL;}
extern ptrdiff_t g_xbox_mem_offset;
#define M(a) (*(uint32_t *)(g_xbox_mem_offset+(uintptr_t)(a)))
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
 _putenv_s("RECOMP_TITLE_KEVENTS","1");
 FILE *f=fopen("../OriginalGame/Wrath Unleashed Xbox/default.xbe","rb");CHECK(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);void *b=malloc(n);CHECK(b);CHECK(fread(b,1,n,f)==n);fclose(f);
 CHECK(xbox_MemoryLayoutInit(b,n));free(b);g_xbox_mem_offset=xbox_GetMemoryOffset();xbox_kernel_bridge_init();
 uint32_t base=xbox_HeapAlloc(0x5000,16),device=base+0x100,event=device+0x1DCC,other=base+0x3000;
 M(base)=device;M(event)=0x00040001;M(event+4)=0;M(other)=0x00040001;M(other+4)=0;
 CHECK(xbox_Nv2aBindNotifyEvent(base,0x1DCC,5)>=0);
 xbox_Nv2aQueueNotifyEvent(1,5);xbox_Nv2aCompleteNotifyEvents();CHECK(!M(event+4));
 xbox_Nv2aQueueNotifyEvent(0,4);xbox_Nv2aCompleteNotifyEvents();CHECK(!M(event+4));
 xbox_Nv2aQueueNotifyEvent(0,5);CHECK(!M(event+4));/* Execution alone cannot wake the waiter before GET publication. */
 M(base+4)=0x2000;CHECK(!M(event+4));xbox_Nv2aCompleteNotifyEvents();CHECK(M(event+4)==1);CHECK(M(base+4)==0x2000);
 M(event+4)=0;xbox_Nv2aCompleteNotifyEvents();CHECK(!M(event+4));
 xbox_Nv2aQueueNotifyEvent(0,5);M(base)=other-0x1DCC;xbox_Nv2aCompleteNotifyEvents();CHECK(M(event+4)==1&&!M(other+4));
 xbox_MemoryLayoutShutdown();puts("PASS: matching executed notifications wake the original device event only after completion publication.");return 0;
}
