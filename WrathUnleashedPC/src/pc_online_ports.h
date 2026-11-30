/* Shared local TCP port ownership for the lobby, game and Steam adapter. */
#ifndef WRATH_PC_ONLINE_PORTS_H
#define WRATH_PC_ONLINE_PORTS_H
#include <winsock2.h>
#include <windows.h>
/* Steam/helper and worker launches inherit log handles. Sockets must remain
 * private, or a helper can silently retain the gameplay reservation forever. */
static SOCKET wrath_online_socket(void){return WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,NULL,0,WSA_FLAG_OVERLAPPED|WSA_FLAG_NO_HANDLE_INHERIT);}
static SOCKET wrath_online_accept(SOCKET listener){
    SOCKET s=accept(listener,NULL,NULL);
    if(s!=INVALID_SOCKET&&!SetHandleInformation((HANDLE)s,HANDLE_FLAG_INHERIT,0)){int error=(int)GetLastError();closesocket(s);WSASetLastError(error);return INVALID_SOCKET;}
    return s;
}
/* Reserve both lanes before publishing a room. Automatic Steam backends use
 * paired ports below Windows' default ephemeral range, rather than bind(0)
 * plus an unchecked adjacent port. Keep the second socket bound until launch. */
static SOCKET wrath_online_host_ports(struct sockaddr_in *address,SOCKET *game_reservation,unsigned seed){
    unsigned requested=ntohs(address->sin_port),attempts=requested?1:5000;
    *game_reservation=INVALID_SOCKET;
    if(requested>65534){WSASetLastError(WSAEINVAL);return INVALID_SOCKET;}
    for(unsigned attempt=0;attempt<attempts;attempt++){
        struct sockaddr_in room=*address,game;BOOL exclusive=TRUE;
        unsigned port=requested?requested:20000+2*((seed+attempt)%5000);
        room.sin_port=htons((u_short)port);game=room;game.sin_port=htons((u_short)(port+1));
        SOCKET listener=wrath_online_socket(),reserved=wrath_online_socket();
        if(listener==INVALID_SOCKET||reserved==INVALID_SOCKET){int error=WSAGetLastError();if(listener!=INVALID_SOCKET)closesocket(listener);if(reserved!=INVALID_SOCKET)closesocket(reserved);WSASetLastError(error);return INVALID_SOCKET;}
        int failed=setsockopt(listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char *)&exclusive,sizeof exclusive)||
            setsockopt(reserved,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char *)&exclusive,sizeof exclusive)||
            bind(listener,(struct sockaddr *)&room,sizeof room)||bind(reserved,(struct sockaddr *)&game,sizeof game)||listen(listener,3);
        if(!failed){*address=room;*game_reservation=reserved;return listener;}
        int error=WSAGetLastError();closesocket(listener);closesocket(reserved);WSASetLastError(error);
    }
    return INVALID_SOCKET;
}
/* A local outgoing connection must never claim either backend lane before
 * the replacement worker starts listening, including during Steam retries. */
static SOCKET wrath_online_outbound_socket(unsigned first,unsigned second){
    for(unsigned attempt=0;attempt<32;attempt++){
        SOCKET s=wrath_online_socket();if(s==INVALID_SOCKET)return s;
        struct sockaddr_in local={0};local.sin_family=AF_INET;int size=sizeof local;
        if(bind(s,(struct sockaddr *)&local,sizeof local)||getsockname(s,(struct sockaddr *)&local,&size)){int error=WSAGetLastError();closesocket(s);WSASetLastError(error);return INVALID_SOCKET;}
        unsigned port=ntohs(local.sin_port);if(port!=first&&port!=second)return s;closesocket(s);
    }
    WSASetLastError(WSAEADDRINUSE);return INVALID_SOCKET;
}
#endif
