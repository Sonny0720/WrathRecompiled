#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char memory[0x600000];
#define MEM32(a) (*(uint32_t *)(memory+(a)))
#define MEM8(a) memory[(a)]
static uint32_t g_ecx,g_eax,g_esp;
static unsigned live=3,calls;
static int guest_object(uint32_t p){return p>=0x10000&&p<sizeof(memory)-0x1000;}
unsigned wrath_netlab_live_players(void){return live;}
uint32_t wrath_netlab_frame(void){return 0;}
void original_native_sound_set_play(void){calls++;g_eax=7;g_esp+=32;}
#define XBOX_PTR(a) (memory+(a))
#define PUSH32(sp,value) ((sp)-=4,MEM32(sp)=(value))
typedef struct {uint32_t ecx,eax,esp;} OnlineGuest;
static OnlineGuest online_guest_save(void){OnlineGuest s={g_ecx,g_eax,g_esp};return s;}
static void online_guest_restore(const OnlineGuest *s){g_ecx=s->ecx;g_eax=s->eax;g_esp=s->esp;}
static void ExitProcess(unsigned code){exit(code);}
static unsigned replay_count;static uint32_t replay[32*11];
int wrath_netlab_board_sounds(uint32_t *events,unsigned *count){
    if(atoi(getenv("WRATH_NET_SLOT"))){*count=replay_count;memcpy(events,replay,replay_count*11*4);return 1;}
    replay_count=*count;memcpy(replay,events,*count*11*4);return 0;
}
#include "../src/pc_board_sound.inc"
static void check(const char *name,int quiet){
    unsigned before=calls;g_esp=0x20000;g_eax=123;
    sub_000DA0A0();
    if(calls!=before+!quiet||g_esp!=0x20020||g_eax!=(quiet?0xffffffffu:7u)){
        fprintf(stderr,"FAIL %s: calls=%u stack=%x result=%x\n",name,calls-before,g_esp,g_eax);exit(1);
    }
    printf("PASS %s\n",name);
}
int main(void){
    _putenv_s("WRATH_TEST_BOARD_SOUND","");_putenv_s("WRATH_NET_SLOT","1");
    MEM32(0x5A9A64)=2;MEM32(0x5B3AC8)=0x30000;MEM32(0x5A5FF0)=0x40000;
    MEM32(0x40050)=0x41000;MEM32(0x41274)=0x42000;MEM32(0x41280)=0x43000;MEM32(0x4127C)=3;
    MEM32(0x42004)=2;MEM32(0x43000+2*0x68+0x28)=0x44000;MEM8(0x44004)=1;g_ecx=0x3137C;
    check("client AI rejection is quiet",1);
    g_ecx=0x31358;check("predicted selection waits for host",1);
    g_ecx=0x316B8;check("range cue preserved",0);
    g_ecx=0x3137C;MEM8(0x44004)=0;check("predicted human rejection is quiet",1);MEM8(0x44004)=1;
    _putenv_s("WRATH_NET_SLOT","0");check("host preserved",0);
    _putenv_s("WRATH_NET_SLOT","");check("offline preserved",0);
    _putenv_s("WRATH_NET_SLOT","1");live=0;check("inactive network preserved",0);live=3;
    MEM32(0x5A9A64)=4;check("combat preserved",0);MEM32(0x5A9A64)=2;
    MEM32(0x42004)=4;check("transition rejection waits for host",1);MEM32(0x42004)=2;
    MEM32(0x43000+2*0x68+0x28)=0;check("missing controller cannot emit local rejection",1);
    _putenv_s("WRATH_NET_SLOT","0");online_board_sound_count=0;g_ecx=0x3137C;check("genuine host rejection remains audible",0);
    wrath_online_board_sounds();if(replay_count!=1||replay[0]!=0x137C||replay[1]!=7)return 2;
    unsigned before=calls;_putenv_s("WRATH_NET_SLOT","1");g_esp=0x25000;wrath_online_board_sounds();
    if(calls!=before+1||g_esp!=0x25000||online_board_sound_count)return 3;
    puts("PASS confirmed host rejection replays exactly once on client");
    return 0;
}
