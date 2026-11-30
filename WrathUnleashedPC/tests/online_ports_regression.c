#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include "../src/pc_online_ports.h"
#include "../src/pc_steam_ipc.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d error=%d\n",__LINE__,WSAGetLastError());return 1;}}while(0)
static struct sockaddr_in address(unsigned port,unsigned ip){struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(ip);a.sin_port=htons((u_short)port);return a;}
static SOCKET bind_exclusive(unsigned port,unsigned ip){SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);BOOL yes=TRUE;struct sockaddr_in a=address(port,ip);if(s==INVALID_SOCKET)return s;if(setsockopt(s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char *)&yes,sizeof yes)||bind(s,(struct sockaddr *)&a,sizeof a)){closesocket(s);return INVALID_SOCKET;}return s;}
static int inheritance_case(int legacy){
 struct sockaddr_in a=address(0,INADDR_LOOPBACK);SOCKET reserved=INVALID_SOCKET;
 SOCKET listener=wrath_online_host_ports(&a,&reserved,GetTickCount());if(listener==INVALID_SOCKET)return 0;
 unsigned port=ntohs(a.sin_port)+1;closesocket(listener);
 if(legacy){closesocket(reserved);reserved=bind_exclusive(port,INADDR_LOOPBACK);if(reserved==INVALID_SOCKET)return 0;}
 DWORD flags=0;if(!GetHandleInformation((HANDLE)reserved,&flags)||(!!(flags&HANDLE_FLAG_INHERIT))!=legacy)return 0;
 SECURITY_ATTRIBUTES security={sizeof security,NULL,TRUE};HANDLE stop=CreateEventA(&security,TRUE,FALSE,NULL);
 char exe[MAX_PATH],command[MAX_PATH+100];GetModuleFileNameA(NULL,exe,sizeof exe);
 snprintf(command,sizeof command,"\"%s\" --hold %llu",exe,(unsigned long long)(uintptr_t)stop);
 STARTUPINFOA startup={sizeof startup};PROCESS_INFORMATION child={0};
 if(!CreateProcessA(exe,command,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&startup,&child)){CloseHandle(stop);closesocket(reserved);return 0;}
 closesocket(reserved);SOCKET game=bind_exclusive(port,INADDR_LOOPBACK);
 int passed=legacy?(game==INVALID_SOCKET):(game!=INVALID_SOCKET);
 if(game!=INVALID_SOCKET)closesocket(game);
 SetEvent(stop);if(WaitForSingleObject(child.hProcess,10000)!=WAIT_OBJECT_0){TerminateProcess(child.hProcess,1);WaitForSingleObject(child.hProcess,1000);passed=0;}
 CloseHandle(child.hThread);CloseHandle(child.hProcess);CloseHandle(stop);
 game=bind_exclusive(port,INADDR_LOOPBACK);if(game==INVALID_SOCKET)passed=0;else closesocket(game);
 return passed;
}
int main(int argc,char **argv){
 if(argc==3&&!strcmp(argv[1],"--hold")){WaitForSingleObject((HANDLE)(uintptr_t)_strtoui64(argv[2],NULL,10),10000);return 0;}
 WSADATA data;CHECK(!WSAStartup(MAKEWORD(2,2),&data));
 struct sockaddr_in a=address(0,INADDR_LOOPBACK);SOCKET held=INVALID_SOCKET;
 SOCKET room=wrath_online_host_ports(&a,&held,0);CHECK(room!=INVALID_SOCKET&&held!=INVALID_SOCKET);
 unsigned first=ntohs(a.sin_port);CHECK(first>=20000&&first<30000&&!(first&1));closesocket(room);
 /* Reproduce the old bug: room is free but room+1 is already occupied. */
 struct sockaddr_in fixed=address(first,INADDR_LOOPBACK);SOCKET bad=INVALID_SOCKET;
 CHECK(wrath_online_host_ports(&fixed,&bad,0)==INVALID_SOCKET&&bad==INVALID_SOCKET);
 SOCKET free_room=bind_exclusive(first,INADDR_LOOPBACK);CHECK(free_room!=INVALID_SOCKET);closesocket(free_room);
 a=address(0,INADDR_LOOPBACK);SOCKET game=INVALID_SOCKET;
 room=wrath_online_host_ports(&a,&game,(first-20000)/2);CHECK(room!=INVALID_SOCKET&&ntohs(a.sin_port)!=first);
 unsigned chosen=ntohs(a.sin_port);CHECK(bind_exclusive(chosen+1,INADDR_ANY)==INVALID_SOCKET);
 /* Early adapter retries cannot consume either backend lane. */
 for(unsigned i=0;i<8;i++){
  SOCKET c=wrath_online_outbound_socket(chosen,chosen+1);CHECK(c!=INVALID_SOCKET);
  struct sockaddr_in local={0};int size=sizeof local;CHECK(!getsockname(c,(struct sockaddr *)&local,&size));CHECK(ntohs(local.sin_port)!=chosen&&ntohs(local.sin_port)!=chosen+1);
  u_long nonblocking=1;CHECK(!ioctlsocket(c,FIONBIO,&nonblocking));struct sockaddr_in target=address(chosen+1,INADDR_LOOPBACK);CHECK(connect(c,(struct sockaddr *)&target,sizeof target)==SOCKET_ERROR);closesocket(c);
 }
 /* Release at handoff; the real game can bind and accept immediately. */
 closesocket(game);game=bind_exclusive(chosen+1,INADDR_ANY);CHECK(game!=INVALID_SOCKET&&!listen(game,3));
 SOCKET client=wrath_online_outbound_socket(chosen,chosen+1);CHECK(client!=INVALID_SOCKET);struct sockaddr_in target=address(chosen+1,INADDR_LOOPBACK);CHECK(!connect(client,(struct sockaddr *)&target,sizeof target));
 SOCKET accepted=accept(game,NULL,NULL);CHECK(accepted!=INVALID_SOCKET);CHECK(send(client,"ready",5,0)==5);char payload[5];CHECK(recv(accepted,payload,5,MSG_WAITALL)==5&&!memcmp(payload,"ready",5));
 shutdown(client,SD_SEND);CHECK(recv(accepted,payload,1,0)==0);closesocket(accepted);closesocket(client);closesocket(game);closesocket(room);closesocket(held);
 /* Multiple rooms and repeated close/reopen retain separate complete pairs. */
 SOCKET rooms[16],games[16];unsigned ports[16];
 for(unsigned i=0;i<16;i++){a=address(0,INADDR_LOOPBACK);rooms[i]=wrath_online_host_ports(&a,&games[i],0);CHECK(rooms[i]!=INVALID_SOCKET);ports[i]=ntohs(a.sin_port);for(unsigned j=0;j<i;j++)CHECK(ports[i]!=ports[j]);}
 for(unsigned i=0;i<16;i++){closesocket(rooms[i]);closesocket(games[i]);a=address(ports[i],INADDR_ANY);rooms[i]=wrath_online_host_ports(&a,&games[i],0);CHECK(rooms[i]!=INVALID_SOCKET);closesocket(rooms[i]);closesocket(games[i]);}
 a=address(65535,INADDR_LOOPBACK);CHECK(wrath_online_host_ports(&a,&game,0)==INVALID_SOCKET&&game==INVALID_SOCKET);
 CHECK(inheritance_case(1));CHECK(inheritance_case(0));
 if(argc>1&&!strcmp(argv[1],"--steam")){
  a=address(0,INADDR_LOOPBACK);SOCKET reservation=INVALID_SOCKET;SOCKET lobby=wrath_online_host_ports(&a,&reservation,GetTickCount());CHECK(lobby!=INVALID_SOCKET);
  unsigned port=ntohs(a.sin_port)+1;char reply[512];_putenv_s("WRATH_STEAM_DISABLE","0");
  CHECK(wrath_steam_request("PING",reply,sizeof reply));
  closesocket(lobby);closesocket(reservation);SOCKET game=bind_exclusive(port,INADDR_ANY);CHECK(game!=INVALID_SOCKET&&!listen(game,3));
  CHECK(wrath_steam_request("PING",reply,sizeof reply));closesocket(game);
  puts("PASS: actual Steam helper remains alive while the reserved gameplay port is rebound");
 }
 WSACleanup();puts("PASS: occupied adjacent port, paired reservation, early adapter retry, native handoff, concurrent rooms, reuse and live-child socket inheritance");return 0;
}
