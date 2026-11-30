/* Experimental online sessions: host-routed 2..4-player rooms use the group
 * transport below. The original paired laboratory remains for regression probes.
 * Neither path serializes a complete match or certifies remote play. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "pc_online_ports.h"
#include "../../xboxrecomp/src/usb/usb_gamepad.h"
static int group_count,group_slot,group_ready;
static int group_initialize(void);static void group_step(void);static int group_reconcile(uint32_t,uint32_t *);static void group_verify(uint32_t,uint32_t);static void group_close(void);static void group_relaunch(void *,unsigned);
static int enabled=-1,role;static SOCKET peer=INVALID_SOCKET;
static uint32_t frame,random_seed;static FILE *trace;
static int completed_match;
static int completed_report(int pad,uint8_t *out,int max){return usb_gamepad_local_report(0,out,max);}
static double online_frame_delta=1.0/60.0;
uint32_t wrath_netlab_frame(void){return frame;}
uint32_t wrath_netlab_random_seed(void){if(!random_seed){const char *token=getenv("WRATH_NET_LAB_TOKEN");if(token&&strlen(token)==32){random_seed=2166136261u;for(unsigned i=0;i<32;i++)random_seed=(random_seed^(unsigned char)token[i])*16777619u;}}return random_seed;}
static SRWLOCK inputs_lock=SRWLOCK_INIT;
static uint8_t inputs[4][20];
int wrath_netlab_enabled(void);
int wrath_netlab_authoritative_client(void){const char *mode=getenv("WRATH_NET_LAB_RECONCILE");return wrath_netlab_enabled()&&role&&peer!=INVALID_SOCKET&&mode&&!strcmp(mode,"2");}
static int (*pointer_source)(float *,float *,uint32_t *);
static uint32_t pointer_seen,pointer_serial;static float pointer_x,pointer_y;static int pointer_valid,pointer_owner;
void wrath_netlab_set_pointer_source(int (*source)(float *,float *,uint32_t *)){pointer_source=source;}
int wrath_netlab_pointer(float *x,float *y,uint32_t *serial){
    if(!wrath_netlab_enabled()||!getenv("WRATH_NET_LAB_RECONCILE")||strcmp(getenv("WRATH_NET_LAB_RECONCILE"),"2"))return 0;
    if(!pointer_valid)return -1;*x=pointer_x;*y=pointer_y;*serial=pointer_serial;return 1;
}
int wrath_netlab_enabled(void){if(enabled<0){const char *r=getenv("WRATH_NET_LAB_ROLE");enabled=r && (!strcmp(r,"host")||!strcmp(r,"join"));role=r&&!strcmp(r,"join");}return enabled;}
static void fail(const char *why){
    fprintf(stderr,"[NET LAB] FAILED: %s socket-error=%d frame=%u\n",why,WSAGetLastError(),frame);fflush(stderr);
    if(getenv("WRATH_NET_LAB_ADDRESS")){
        const char *parent=getenv("RECOMP_WINDOW_PARENT");HWND window=parent?(HWND)(uintptr_t)_strtoui64(parent,NULL,10):NULL;
        char message[512];snprintf(message,sizeof message,"The online session stopped: %s.\n\nDetails are saved in last-run.log. Returning to the title screen.",why);
        if(!getenv("RECOMP_WATCHDOG_SECS"))MessageBoxA(window,message,"Wrath Unleashed - Online Session",MB_OK|MB_ICONERROR);
        if(window&&IsWindow(window))PostMessageA(window,WM_APP+63,0,0);
    }
    ExitProcess(81);
}
static void transfer(void *bytes,int n,int sending){char *p=bytes;while(n){int r=sending?send(peer,p,n,0):recv(peer,p,n,0);if(r<=0)fail(sending?"send/disconnect":"receive/disconnect");p+=r;n-=r;}}
static uint32_t load32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void store32(uint8_t *p,uint32_t v){for(int i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static uint32_t hash(const uint8_t *p,int n){uint32_t v=2166136261u;for(int i=0;i<n;i++)v=(v^p[i])*16777619u;return v;}
static int report(int pad,uint8_t *out,int max){if(max<20||pad<0||pad>=4)return 0;AcquireSRWLockShared(&inputs_lock);memcpy(out,inputs[pad],20);ReleaseSRWLockShared(&inputs_lock);return 1;}
static void initialize(void){
    if(getenv("WRATH_NET_PLAYERS")){group_initialize();return;}
    WSADATA data;const char *token=getenv("WRATH_NET_LAB_TOKEN"),*build=getenv("WRATH_NET_LAB_BUILD");
    const char *port_text=getenv("WRATH_NET_LAB_PORT"),*path=getenv("WRATH_NET_LAB_TRACE");
    if(!token||strlen(token)!=32||!build||strlen(build)!=64)fail("missing session identity");
    random_seed=hash((const uint8_t *)token,32);
    int port=port_text?atoi(port_text):0;if(port<1024||port>65535)fail("invalid lab port");
    if(WSAStartup(MAKEWORD(2,2),&data))fail("Winsock startup");
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_port=htons((u_short)port);address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    const char *direct=getenv("WRATH_NET_LAB_ADDRESS");
    if(direct&&*direct){if(!role)address.sin_addr.s_addr=htonl(INADDR_ANY);else if(InetPtonA(AF_INET,direct,&address.sin_addr)!=1)fail("invalid host IPv4 address");}
    if(!role){
        SOCKET listener=wrath_online_socket();BOOL exclusive=TRUE;
        setsockopt(listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char *)&exclusive,sizeof exclusive);
        if(bind(listener,(struct sockaddr *)&address,sizeof address)||listen(listener,1))fail("loopback bind/listen");
        fprintf(stderr,"[NET LAB] waiting on %s port %d\n",direct?"direct-IP":"loopback",port);fflush(stderr);
        fd_set ready;FD_ZERO(&ready);FD_SET(listener,&ready);struct timeval timeout={60,0};
        if(select(0,&ready,NULL,NULL,&timeout)!=1)fail("peer connection timeout");
        peer=wrath_online_accept(listener);closesocket(listener);
    }else{
        DWORD start=GetTickCount();do{peer=wrath_online_socket();
            if(!connect(peer,(struct sockaddr *)&address,sizeof address))break;
            closesocket(peer);peer=INVALID_SOCKET;Sleep(100);
        }while(GetTickCount()-start<12000);
    }
    if(peer==INVALID_SOCKET)fail("connect/accept");
    DWORD timeout=5000;BOOL nodelay=TRUE;
    setsockopt(peer,SOL_SOCKET,SO_RCVTIMEO,(char *)&timeout,sizeof timeout);
    setsockopt(peer,SOL_SOCKET,SO_SNDTIMEO,(char *)&timeout,sizeof timeout);
    setsockopt(peer,IPPROTO_TCP,TCP_NODELAY,(char *)&nodelay,sizeof nodelay);
    uint8_t hello[108]={0},other[108];memcpy(hello,"WULAB001",8);memcpy(hello+8,token,32);memcpy(hello+40,build,64);store32(hello+104,(uint32_t)role);
    transfer(hello,sizeof hello,1);transfer(other,sizeof other,0);
    if(memcmp(hello,other,104)||load32(other+104)!=(uint32_t)(1-role))fail("session/build/role mismatch");
    for(int i=0;i<4;i++)inputs[i][1]=20;
    usb_gamepad_report_provider(report);
    if(path){trace=fopen(path,"w");if(!trace)fail("trace open");fputs("frame,input_hash\n",trace);}
    fprintf(stderr,"[NET LAB] session verified; role=%d; fixed step 1/60\n",role);
}
void wrath_netlab_step(void){
    if(!wrath_netlab_enabled())return;
    if(peer==INVALID_SOCKET&&!group_ready)initialize();
    if(group_ready){group_step();return;}
    uint8_t packet[52]={0},other[52],local[20]={0};local[1]=20;
    const char *reconcile=getenv("WRATH_NET_LAB_RECONCILE");int mouse=reconcile&&!strcmp(reconcile,"2"),size=mouse?52:36;
    /* Scripted reports prove both endpoints' inputs are transferred, independent
     * of USB polling rate and whichever diagnostic window currently has focus. */
    const char *mode=getenv("WRATH_NET_LAB_INPUT");
    if(mode&&!strcmp(mode,"live")){if(usb_gamepad_local_report(0,local,sizeof local)!=20)fail("local input sampling");}
    else if(frame>=120 && frame<1080){int16_t axis=role?-12000:12000;memcpy(local+12,&axis,2);if(frame%30<6)local[role?5:4]=255;}
    memcpy(packet,mouse?"WUF2":"WUF1",4);store32(packet+4,frame);store32(packet+8,(uint32_t)role);memcpy(packet+12,local,20);
    if(mouse&&pointer_source){float x=0,y=0;uint32_t serial=0;if(pointer_source(&x,&y,&serial)){memcpy(packet+32,&x,4);memcpy(packet+36,&y,4);store32(packet+40,serial!=pointer_seen);store32(packet+44,1);pointer_seen=serial;}}
    store32(packet+size-4,hash(packet,size-4));
    transfer(packet,size,1);transfer(other,size,0);
    if(memcmp(other,mouse?"WUF2":"WUF1",4)||load32(other+4)!=frame||load32(other+8)!=(uint32_t)(1-role)||load32(other+size-4)!=hash(other,size-4)||other[13]!=20)fail("invalid/out-of-order input frame");
    if(mouse){
        const uint8_t *host=role?other:packet,*join=role?packet:other;
        if(load32(host+40)&&load32(host+44))pointer_owner=0;else if(load32(join+40)&&load32(join+44))pointer_owner=1;
        const uint8_t *chosen=pointer_owner?join:host;float x,y;memcpy(&x,chosen+32,4);memcpy(&y,chosen+36,4);
        if(!isfinite(x)||!isfinite(y)||fabsf(x)>100000||fabsf(y)>100000)fail("invalid menu pointer");
        if(load32(chosen+44)){if(!pointer_valid||x!=pointer_x||y!=pointer_y||load32(chosen+40))pointer_serial++;pointer_valid=1;pointer_x=x;pointer_y=y;}
    }
    AcquireSRWLockExclusive(&inputs_lock);memcpy(inputs[role],local,20);memcpy(inputs[1-role],other+12,20);uint32_t digest=hash(&inputs[0][0],40);ReleaseSRWLockExclusive(&inputs_lock);
    if(trace){fprintf(trace,"%u,%08X\n",frame,digest);fflush(trace);}frame++;
}
double wrath_netlab_delta(double original){return wrath_netlab_enabled()?online_frame_delta:original;}

int wrath_netlab_state(int pad,uint8_t *state){
    if(completed_match&&pad>=0&&pad<4){uint8_t local[20];if(completed_report(pad,local,sizeof local)!=20)return 0;store32(state,GetTickCount());memcpy(state+4,local+2,18);return 1;}
    if(!wrath_netlab_enabled()||peer==INVALID_SOCKET||pad<0||pad>=4)return 0;
    uint8_t bytes[20];if(!report(pad,bytes,sizeof bytes))return 0;
    store32(state,frame);memcpy(state+4,bytes+2,18);return 1;
}
int wrath_netlab_verify(void){return wrath_netlab_enabled()&&getenv("WRATH_NET_LAB_VERIFY_STATE")!=NULL;}
/* Mode 1 studies bounded numeric drift. Mode 2 uses the host's authoritative
 * fighter health/motion; the client predicts effects but adopts valid host
 * transforms. Identity, finite values, arena-coordinate bounds and the final
 * state digest remain checked. Packets never contain guest pointers. */
int wrath_netlab_reconcile(uint32_t count,uint32_t *states){
    if(!wrath_netlab_enabled()||!getenv("WRATH_NET_LAB_RECONCILE"))return 0;
    if(group_ready)return group_reconcile(count,states);
    if(peer==INVALID_SOCKET||count>64)fail("invalid fighter snapshot");
    uint8_t header[12],other_header[12];memcpy(header,"WUPS",4);store32(header+4,frame);store32(header+8,count);
    transfer(header,12,1);transfer(other_header,12,0);if(memcmp(header,other_header,12))fail("fighter snapshot count/frame mismatch");
    uint32_t other[64*39];int bytes=(int)(count*39*4);transfer(states,bytes,1);transfer(other,bytes,0);
    if(!role)return 0;
    for(uint32_t i=0;i<count;i++){
        uint32_t *local=states+i*39,*host=other+i*39;
        if(local[0]!=host[0]||local[2]!=host[2])fail("fighter snapshot identity mismatch");
        float health;memcpy(&health,host+1,4);if(!isfinite(health)||health < -10000 || health>10000)fail("invalid authoritative health");
        for(unsigned j=3;j<39;j++){
            float a,b;memcpy(&a,local+j,4);memcpy(&b,host+j,4);
            int authoritative=!strcmp(getenv("WRATH_NET_LAB_RECONCILE"),"2");
            int position=(j>=12&&j<15)||(j>=24&&j<27);
            float limit=j>=27?1000000.0f:(position?(authoritative?2000000.0f:0.5f):(authoritative?2.1f:0.002f));
            if(authoritative&&position&&fabsf(b)>1000000.0f)fail("authoritative position outside world bounds");
            if(!isfinite(a)||!isfinite(b)||fabsf(a-b)>limit){fprintf(stderr,"[NET SNAPSHOT] actor=%u field=%u client=%.9g host=%.9g limit=%.9g\n",i,j,(double)a,(double)b,(double)limit);fail("fighter pose diverged beyond correction limit");}
        }
    }
    memcpy(states,other,(size_t)bytes);return 1;
}
void wrath_netlab_verify_state(uint32_t count,uint32_t digest){
    if(!wrath_netlab_verify())return;
    if(group_ready){group_verify(count,digest);return;}
    uint8_t state[16],other[16];memcpy(state,"WUST",4);store32(state+4,frame-1);store32(state+8,count);store32(state+12,digest);
    transfer(state,sizeof state,1);transfer(other,sizeof other,0);
    if(memcmp(state,other,sizeof state))fail("character-state divergence");
}

void wrath_netlab_finish(void){
    if(peer==INVALID_SOCKET)return;
    if(group_ready){group_close();return;}
    uint8_t done[8],other[8];memcpy(done,"WEND",4);store32(done+4,frame);
    transfer(done,sizeof done,1);transfer(other,sizeof other,0);
    if(memcmp(done,other,sizeof done))fail("completion frame mismatch");
    shutdown(peer,SD_SEND);
    char trailing;int n=recv(peer,&trailing,1,0);
    if(n!=0)fail("unexpected data or failed graceful close");
    closesocket(peer);peer=INVALID_SOCKET;
    if(trace){fclose(trace);trace=NULL;}
    usb_gamepad_report_provider(NULL);
}

/* Both guests arrive here before a board/combat title reload. Agree on the
 * host's launch data and release the old socket before their replacement
 * processes reconnect. Never carry a stale duel socket into a new board. */
void wrath_netlab_prepare_relaunch(void *page,unsigned size){
    if(peer==INVALID_SOCKET||!wrath_netlab_enabled())return;
    if(group_ready){group_relaunch(page,size);return;}
    if(size!=4096)fail("invalid relaunch data size");
    uint8_t barrier[12],other[12];memcpy(barrier,"WURL",4);store32(barrier+4,frame);store32(barrier+8,size);
    transfer(barrier,12,1);transfer(other,12,0);
    if(memcmp(barrier,other,12))fail("board/combat loading barrier mismatch");
    transfer(page,(int)size,!role);
    uint8_t ack[8],ack_other[8];memcpy(ack,"WACK",4);store32(ack+4,hash(page,(int)size));
    transfer(ack,8,1);transfer(ack_other,8,0);if(memcmp(ack,ack_other,8))fail("relaunch data mismatch");
    shutdown(peer,SD_SEND);char trailing;if(recv(peer,&trailing,1,0)!=0)fail("relaunch close failed");
    closesocket(peer);peer=INVALID_SOCKET;usb_gamepad_report_provider(NULL);
    fprintf(stderr,"[NET LAB] synchronized board/combat reload at frame %u\n",frame);fflush(stderr);
}

#include "pc_netgroup.inc"

/* Called after the shared victory cinematic, immediately before results.
 * Results and shell controls belong to each local player from here onward. */
void wrath_netlab_complete_match(void){
    if(group_ready)group_close();
    else if(peer!=INVALID_SOCKET){shutdown(peer,SD_BOTH);closesocket(peer);peer=INVALID_SOCKET;usb_gamepad_report_provider(NULL);}
    enabled=0;
    completed_match=1;usb_gamepad_report_provider(completed_report);
    _putenv_s("WRATH_ONLINE_MATCH_COMPLETE","1");
    const char *clear[]={"WRATH_NET_LAB_ROLE","WRATH_NET_PLAYERS","WRATH_NET_SLOT","WRATH_NET_BOTS","WRATH_NET_LAB_RECONCILE","WRATH_NET_LAB_VERIFY_STATE"};
    for(unsigned i=0;i<sizeof clear/sizeof clear[0];i++)_putenv_s(clear[i],"");
    const char *parent=getenv("RECOMP_WINDOW_PARENT");if(parent){HWND window=(HWND)(uintptr_t)_strtoui64(parent,NULL,10);PostMessageA(window,WM_APP+65,0,0);PostMessageA(window,WM_APP+64,0,0);}
    fprintf(stderr,"[ONLINE] match complete; results and menus are local\n");fflush(stderr);
}
