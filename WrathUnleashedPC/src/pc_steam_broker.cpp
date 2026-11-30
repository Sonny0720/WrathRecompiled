/* Steam owns discovery and reliable P2P; local TCP adapters preserve the
 * existing game protocol across title reboots. No external directory needed. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <steam/steam_api.h>
#include <steam/isteamnetworkingsockets.h>
#include <steam/isteamnetworkingutils.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "pc_online_ports.h"
#include "pc_online_session.h"

/* Timer resolution is per process on current Windows. The game requests it
 * separately; its helper also needs it for short network-pump waits. */
struct PumpTimer {bool active=timeBeginPeriod(1)==TIMERR_NOERROR;~PumpTimer(){if(active)timeEndPeriod(1);}};
static const char *game_tag="wrath-unleashed-static-recomp-v1";
static constexpr unsigned pump_wait_ms=1;
static void steam_network_warning(ESteamNetworkingSocketsDebugOutputType,const char *text){
    fprintf(stderr,"[STEAM NETWORK] %s\n",text);fflush(stderr);
}
static constexpr unsigned stream_window=256*1024;
static constexpr unsigned stream_chunk=32768;
static SOCKET listen_local(unsigned port){
    SOCKET s=wrath_online_socket();if(s==INVALID_SOCKET)return s;
    BOOL exclusive=TRUE;setsockopt(s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char *)&exclusive,sizeof exclusive);
    sockaddr_in a={};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons((u_short)port);
    if(bind(s,(sockaddr *)&a,sizeof a)||listen(s,4)){closesocket(s);return INVALID_SOCKET;}
    u_long nb=1;ioctlsocket(s,FIONBIO,&nb);return s;
}
static void nonblocking(SOCKET s){u_long nb=1;ioctlsocket(s,FIONBIO,&nb);BOOL yes=TRUE;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(char *)&yes,sizeof yes);}
static bool text_ok(const std::string &s,size_t max){return !s.empty()&&s.size()<=max&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c<127;});}
static std::vector<std::string> fields(const std::string &s){std::vector<std::string> f;size_t start=0,end;while((end=s.find('\t',start))!=std::string::npos){f.push_back(s.substr(start,end-start));start=end+1;}f.push_back(s.substr(start));return f;}
static bool hex(const std::string &s,size_t size){return s.size()==size&&s.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos;}
static bool number(const std::string &s,uint64_t &out){if(s.empty()||s.size()>20||s.find_first_not_of("0123456789")!=std::string::npos)return false;char *e=nullptr;errno=0;out=_strtoui64(s.c_str(),&e,10);return !errno&&!*e;}
struct Tunnel {
    HSteamNetConnection connection=k_HSteamNetConnection_Invalid;SOCKET tcp=INVALID_SOCKET;
    bool incoming=false,accepted=false,header=false,connected=false,closed=false,tcp_connecting=false,eof=false,remote_eof=false,fin_sent=false;
    unsigned lane=0;uint64_t created=GetTickCount64(),retry=0,closed_at=0,last_received=created;
    bool recovery_rate=false;
    uint64_t route_checked=0;int route_flags=-1;SteamNetworkingPOPID route_relay=0;
    unsigned credit=stream_window,credit_pending=0;
    std::vector<char> to_tcp,to_steam;
};
static void tunnel_failure(Tunnel &t,const char *reason,int code=0){
    if(!t.closed)fprintf(stderr,"[STEAM BRIDGE] lane=%u connection=%u age=%llu queued=%zu pending=%zu credit=%u failure=%s code=%d\n",t.lane,t.connection,(unsigned long long)(GetTickCount64()-t.created),t.to_tcp.size(),t.to_steam.size(),t.credit,reason,code);
    t.closed=true;
}
class Broker {
public:
    bool initialized=false,hosting=false;CSteamID lobby,remote;unsigned room_port=0,local_port=0;bool test_proxy=false;
    std::string build,token,error;HSteamListenSocket listener=k_HSteamListenSocket_Invalid;
    SOCKET local[2]={INVALID_SOCKET,INVALID_SOCKET};std::vector<Tunnel> tunnels;
    Broker():callback(this,&Broker::changed){}
    CCallback<Broker,SteamNetConnectionStatusChangedCallback_t> callback;
    bool member(CSteamID id){if(!lobby.IsValid())return false;for(int i=0;i<SteamMatchmaking()->GetNumLobbyMembers(lobby);i++)if(SteamMatchmaking()->GetLobbyMemberByIndex(lobby,i)==id)return true;return false;}
    void changed(SteamNetConnectionStatusChangedCallback_t *event){
        auto state=event->m_info.m_eState;
        if(state==k_ESteamNetworkingConnectionState_Connecting&&event->m_info.m_hListenSocket){
            if(!hosting||tunnels.size()>=12){SteamNetworkingSockets()->CloseConnection(event->m_hConn,1,"Room membership required",false);return;}
            Tunnel t;t.incoming=true;t.connection=event->m_hConn;tunnels.push_back(t);
            SteamNetworkingSockets()->SetConnectionPollGroup(event->m_hConn,poll_group);
            /* Lobby membership can reach the owner after the P2P request.
             * Wait briefly for the authenticated membership event in pump(). */
        }
        for(auto &t:tunnels)if(t.connection==event->m_hConn){
            if(state==k_ESteamNetworkingConnectionState_Connected){
                t.connected=true;
                if(!t.incoming){char header[108]={};memcpy(header,"WUSTEAM3",8);memcpy(header+8,&t.lane,4);memcpy(header+12,token.data(),32);memcpy(header+44,build.data(),64);
                    if(SteamNetworkingSockets()->SendMessageToConnection(t.connection,header,sizeof header,k_nSteamNetworkingSend_ReliableNoNagle,nullptr)!=k_EResultOK)t.closed=true;}
            }
            if(state==k_ESteamNetworkingConnectionState_ClosedByPeer||state==k_ESteamNetworkingConnectionState_ProblemDetectedLocally){
                if(event->m_info.m_eEndReason)fprintf(stderr,"[STEAM BRIDGE] lane=%u state=%d reason=%d detail=%s\n",t.lane,(int)state,event->m_info.m_eEndReason,event->m_info.m_szEndDebug);
                t.closed=true;
            }
        }
    }
    HSteamNetPollGroup poll_group=k_HSteamNetPollGroup_Invalid;
    bool init(){
        if(initialized)return true;SteamErrMsg message={};if(SteamAPI_InitEx(&message)!=k_ESteamAPIInitResult_OK){error="Open Steam and sign in, then retry. ";error+=message;return false;}
        if(!SteamUser()->BLoggedOn()){error="Steam is offline. Sign in and retry.";SteamAPI_Shutdown();return false;}
        initialized=true;SteamNetworkingUtils()->SetDebugOutputFunction(k_ESteamNetworkingSocketsDebugOutputType_Warning,steam_network_warning);SteamNetworkingUtils()->InitRelayNetworkAccess();SteamNetworkingSockets()->InitAuthentication();poll_group=SteamNetworkingSockets()->CreatePollGroup();
        // The host log shows an SDR session failing to forward valid packets.
        // Do not disable every alternative because ICE previously logged an
        // error. Let Steam select viable routes under the user's preferences.
        if(!SteamNetworkingUtils()->SetGlobalConfigValueInt32(
                k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable,
                k_nSteamNetworkingConfig_P2P_Transport_ICE_Enable_Default)){
            fprintf(stderr,"[STEAM BRIDGE] Could not restore default ICE transport selection\n");
        }
        fprintf(stderr,"[STEAM ROUTE] automatic selection; ICE follows Steam user defaults\n");
        /* This SDK uses a manually configured send rate: min/max must match.
         * Unequal clamps left real connections at 128 KiB/s, throttling skeletal
         * combat snapshots to single-digit FPS. Keep bounded stream credit, but
         * allow the data rate needed by the existing authoritative pose stream. */
        constexpr int stream_send_rate=2*1024*1024;
        // Allow route recovery beyond the observed 25-second Steam disconnect.
        // The game waits 75 seconds, so transport recovery expires first.
        if(!SteamNetworkingUtils()->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_TimeoutConnected,60000))
            fprintf(stderr,"[STEAM BRIDGE] Could not configure the connected timeout\n");
        SteamNetworkingUtils()->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_SendRateMin,stream_send_rate);
        SteamNetworkingUtils()->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_SendRateMax,stream_send_rate);
        SteamNetworkingUtils()->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_RecvBufferSize,stream_window+65536);
        SteamNetworkingUtils()->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_RecvBufferMessages,32768);
        SteamNetworkingUtils()->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_RecvMaxMessageSize,stream_chunk+1);return true;
    }
    template<class T> bool await(SteamAPICall_t call,int callback_id,T &result){
        if(call==k_uAPICallInvalid)return false;uint64_t until=GetTickCount64()+15000;bool failed=false;
        while(GetTickCount64()<until){SteamAPI_RunCallbacks();if(SteamUtils()->IsAPICallCompleted(call,&failed))return !failed&&SteamUtils()->GetAPICallResult(call,&result,sizeof result,callback_id,&failed)&&!failed;Sleep(5);}return false;
    }
    void leave(){
        if(!initialized)return;test_proxy=false;
        for(auto &t:tunnels){SteamNetworkingSockets()->CloseConnection(t.connection,0,"Session ended",false);if(t.tcp!=INVALID_SOCKET)closesocket(t.tcp);}tunnels.clear();
        for(auto &s:local){if(s!=INVALID_SOCKET)closesocket(s);s=INVALID_SOCKET;}
        if(listener){SteamNetworkingSockets()->CloseListenSocket(listener);listener=k_HSteamListenSocket_Invalid;}
        if(lobby.IsValid()){if(hosting){SteamMatchmaking()->SetLobbyJoinable(lobby,false);SteamMatchmaking()->SetLobbyData(lobby,"state","closed");}SteamMatchmaking()->LeaveLobby(lobby);}lobby.Clear();remote.Clear();hosting=false;local_port=room_port=0;token.clear();build.clear();
    }
    std::string test_transport(bool stalled=false){
        leave();token=std::string(32,'b');build=std::string(64,'a');
        SOCKET echo_listener=listen_local(0),adapter=listen_local(0),application=INVALID_SOCKET,echo=INVALID_SOCKET;
        auto port=[](SOCKET socket){sockaddr_in a={};int n=sizeof a;return getsockname(socket,(sockaddr *)&a,&n)?0u:(unsigned)ntohs(a.sin_port);};
        unsigned echo_port=port(echo_listener),adapter_port=port(adapter);room_port=echo_port;
        bool ok=false;const size_t bytes=(stalled?8:2)*1024*1024;bool pressure=false;size_t high_water=0;std::vector<char> source(bytes),received,echo_pending;
        for(size_t i=0;i<bytes;i++)source[i]=(char)((i*73+(i>>8)*11)&255);
        if(echo_listener!=INVALID_SOCKET&&adapter!=INVALID_SOCKET){
            application=wrath_online_socket();sockaddr_in address={};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=htons((u_short)adapter_port);
            if(application!=INVALID_SOCKET&&!connect(application,(sockaddr *)&address,sizeof address)){
                SOCKET client=wrath_online_accept(adapter);HSteamNetConnection a=0,b=0;
                if(client!=INVALID_SOCKET&&SteamNetworkingSockets()->CreateSocketPair(&a,&b,true,nullptr,nullptr)){
                    nonblocking(application);nonblocking(client);Tunnel outgoing;outgoing.connection=a;outgoing.tcp=client;outgoing.connected=true;
                    Tunnel incoming;incoming.connection=b;incoming.incoming=incoming.accepted=incoming.connected=true;
                    tunnels.push_back(outgoing);tunnels.push_back(incoming);
                    SteamNetworkingSockets()->SetConnectionPollGroup(a,poll_group);SteamNetworkingSockets()->SetConnectionPollGroup(b,poll_group);
                    char header[108]={};memcpy(header,"WUSTEAM3",8);memcpy(header+12,token.data(),32);memcpy(header+44,build.data(),64);
                    SteamNetworkingSockets()->SendMessageToConnection(a,header,sizeof header,k_nSteamNetworkingSend_ReliableNoNagle,nullptr);
                    if(stalled){int receive_size=65536,send_size=16384;setsockopt(application,SOL_SOCKET,SO_RCVBUF,(char *)&receive_size,sizeof receive_size);setsockopt(client,SOL_SOCKET,SO_SNDBUF,(char *)&send_size,sizeof send_size);}
                    bool resumed=false;size_t sent=0;uint64_t began_stream=GetTickCount64(),deadline=began_stream+(stalled?120000:30000);
                    while(GetTickCount64()<deadline&&received.size()<bytes){
                        if(stalled&&!resumed&&GetTickCount64()-began_stream>=4000){int size=1024*1024;setsockopt(application,SOL_SOCKET,SO_RCVBUF,(char *)&size,sizeof size);setsockopt(client,SOL_SOCKET,SO_SNDBUF,(char *)&size,sizeof size);resumed=true;}
                        pump();for(auto &t:tunnels){pressure|=t.credit==0;high_water=std::max(high_water,t.to_tcp.size());}if(echo==INVALID_SOCKET){echo=wrath_online_accept(echo_listener);if(echo!=INVALID_SOCKET)nonblocking(echo);}
                        if(sent<bytes){int n=send(application,source.data()+sent,(int)std::min(bytes-sent,(size_t)8191),0);if(n>0)sent+=n;}
                        char buffer[65536];if(echo!=INVALID_SOCKET){int n=recv(echo,buffer,sizeof buffer,0);if(n>0)echo_pending.insert(echo_pending.end(),buffer,buffer+n);
                            if(!echo_pending.empty()){n=send(echo,echo_pending.data(),(int)std::min(echo_pending.size(),(size_t)4093),0);if(n>0)echo_pending.erase(echo_pending.begin(),echo_pending.begin()+n);}}
                        int n=(!stalled||GetTickCount64()-began_stream>=4000)?recv(application,buffer,sizeof buffer,0):-1;if(n>0)received.insert(received.end(),buffer,buffer+n);Sleep(1);
                    }
                    uint64_t bulk_ms=GetTickCount64()-began_stream;
                    SteamNetConnectionRealTimeStatus_t bulk_status={};
                    SteamNetworkingSockets()->GetConnectionRealTimeStatus(a,&bulk_status,0,nullptr);
                    ok=received==source&&(!stalled||pressure&&high_water<=stream_window);
                    if(!ok)fprintf(stderr,"[STEAM TEST] received=%zu expected=%zu sent=%zu pressure=%d high-water=%zu elapsed=%llu\n",received.size(),bytes,sent,pressure,high_water,(unsigned long long)(GetTickCount64()-began_stream));
                    if(ok){
                        unsigned sent_rounds=0,done=0;uint64_t began=GetTickCount64();deadline=began+10000;
                        while(done<64&&GetTickCount64()<deadline){
                            pump();char value=(char)sent_rounds;
                            if(sent_rounds==done&&send(application,&value,1,0)==1)++sent_rounds;
                            char byte;if(recv(echo,&byte,1,0)==1)echo_pending.push_back(byte);
                            if(!echo_pending.empty()&&send(echo,echo_pending.data(),1,0)==1)echo_pending.erase(echo_pending.begin());
                            if(recv(application,&byte,1,0)==1){if((unsigned char)byte!=done)break;++done;}
                            Sleep(pump_wait_ms);
                        }
                        ok=done==64;
                        if(ok){
                            /* A peer may half-close and still need its final reply. */
                            shutdown(application,SD_SEND);bool echo_fin=false,app_fin=false;size_t tail=0;const char final_reply[]="final battle result";
                            deadline=GetTickCount64()+10000;
                            while(GetTickCount64()<deadline&&!app_fin){pump();char data[128];int n=recv(echo,data,sizeof data,0);if(!n&&!echo_fin){echo_fin=true;send(echo,final_reply,sizeof final_reply,0);shutdown(echo,SD_SEND);}n=recv(application,data,sizeof data,0);if(n>0){if(tail+(size_t)n>sizeof final_reply||memcmp(data,final_reply+tail,n)){ok=false;break;}tail+=n;}else if(!n)app_fin=true;Sleep(1);}
                            ok=ok&&echo_fin&&app_fin&&tail==sizeof final_reply;
                        }
                        char timing[128];snprintf(timing,sizeof timing,"%u rounds in %llu ms",done,(unsigned long long)(GetTickCount64()-began));error=timing;error+="; bulk_ms="+std::to_string(bulk_ms)+" send_rate="+std::to_string(bulk_status.m_nSendRateBytesPerSecond);error+="; half-close final reply verified";if(stalled)error+="; stalled receiver recovered; bounded queue="+std::to_string(high_water);
                    }
                }else if(client!=INVALID_SOCKET)closesocket(client);
            }
        }
        if(application!=INVALID_SOCKET)closesocket(application);if(echo!=INVALID_SOCKET)closesocket(echo);if(echo_listener!=INVALID_SOCKET)closesocket(echo_listener);if(adapter!=INVALID_SOCKET)closesocket(adapter);
        leave();return ok?"OK "+std::to_string(bytes)+" bytes verified through TCP adapters and actual Steam network-loopback sockets; "+error:"ERR Steam adapter stream integrity test failed";
    }
    std::string command(const std::string &request){
        auto f=fields(request);if(f.empty())return "ERR Invalid command";
        if(!init())return "ERR "+error;
        if(f[0]=="TEST"&&getenv("WRATH_STEAM_TEST"))return test_transport();
        if(f[0]=="TEST_STALL"&&getenv("WRATH_STEAM_TEST"))return test_transport(true);
        if(f[0]=="TEST_PROXY"&&f.size()==3&&getenv("WRATH_STEAM_TEST")){
            uint64_t backend,front;if(!number(f[1],backend)||!number(f[2],front)||backend<1024||backend>65534||front<1024||front>65534||backend==front)return "ERR Invalid proxy ports";
            leave();room_port=(unsigned)backend;token=std::string(32,'b');build=std::string(64,'a');
            local[0]=listen_local((unsigned)front);local[1]=listen_local((unsigned)front+1);if(local[0]==INVALID_SOCKET||local[1]==INVALID_SOCKET){leave();return "ERR Proxy bind";}test_proxy=true;return "OK";
        }
        if(f[0]=="PING")return "OK\t"+std::to_string(SteamUser()->GetSteamID().ConvertToUint64());
        if(f[0]=="LEAVE"){leave();return "OK";}
        if(f[0]=="LOCK"){if(hosting&&lobby.IsValid()){SteamMatchmaking()->SetLobbyJoinable(lobby,false);SteamMatchmaking()->SetLobbyData(lobby,"state","playing");}return "OK";}
        if(f[0]=="HOST"&&f.size()==8){
            uint64_t port,capacity,map;if(!number(f[1],port)||port<1024||port>65534||!number(f[2],capacity)||capacity<2||capacity>4||!number(f[3],map)||map>=WRATH_ONLINE_CHOICES||!wrath_online_map_supported((unsigned)map,(unsigned)capacity)||!hex(f[4],64)||!hex(f[5],32)||!text_ok(f[6],63)||(f[7]!="0"&&f[7]!="1"))return "ERR Invalid room settings";
            leave();build=f[4];token=f[5];room_port=(unsigned)port;bool public_room=f[7]=="1";
            LobbyCreated_t result={};if(!await(SteamMatchmaking()->CreateLobby(public_room?k_ELobbyTypePublic:k_ELobbyTypeFriendsOnly,(int)capacity),LobbyCreated_t::k_iCallback,result)||result.m_eResult!=k_EResultOK){leave();return "ERR Steam could not create the lobby";}
            lobby=CSteamID(result.m_ulSteamIDLobby);hosting=true;listener=SteamNetworkingSockets()->CreateListenSocketP2P(0,0,nullptr);
            if(!listener){leave();return "ERR Steam relay listener failed";}
            const char *keys[]={"game","build","token","name","map","capacity","members","state"};
            std::string values[]={game_tag,build,token,f[6],f[3],f[2],"1","waiting"};
            for(unsigned i=0;i<8;i++)if(!SteamMatchmaking()->SetLobbyData(lobby,keys[i],values[i].c_str())){leave();return "ERR Steam lobby metadata failed";}
            SteamMatchmaking()->SetLobbyData(lobby,"steam_name",SteamFriends()->GetPersonaName());
            return "OK\t"+std::to_string(lobby.ConvertToUint64());
        }
        if(f[0]=="UPDATE"&&f.size()==3){uint64_t members;if(!hosting||!number(f[1],members)||members<1||members>4||(f[2]!="0"&&f[2]!="1"))return "ERR Invalid room update";
            if(!SteamMatchmaking()->SetLobbyType(lobby,f[2]=="1"?k_ELobbyTypePublic:k_ELobbyTypeFriendsOnly))return "ERR Steam lobby visibility failed";
            SteamMatchmaking()->SetLobbyData(lobby,"members",f[1].c_str());SteamMatchmaking()->SetLobbyData(lobby,"steam_name",SteamFriends()->GetPersonaName());return "OK";}
        if(f[0]=="LIST"&&(f.size()==2||f.size()==4)&&hex(f[1],64)){
            if(f.size()==4){uint64_t map,players;
                if(f[2]!="any"&&(!number(f[2],map)||map>=WRATH_ONLINE_CHOICES||!wrath_online_is_board((unsigned)map)))return "ERR Invalid map filter";
                if(f[3]!="any"&&(!number(f[3],players)||players<2||players>4))return "ERR Invalid player filter";
                if(f[2]!="any")SteamMatchmaking()->AddRequestLobbyListStringFilter("map",f[2].c_str(),k_ELobbyComparisonEqual);
                if(f[3]!="any")SteamMatchmaking()->AddRequestLobbyListStringFilter("capacity",f[3].c_str(),k_ELobbyComparisonEqual);
            }
            SteamMatchmaking()->AddRequestLobbyListStringFilter("game",game_tag,k_ELobbyComparisonEqual);SteamMatchmaking()->AddRequestLobbyListStringFilter("build",f[1].c_str(),k_ELobbyComparisonEqual);SteamMatchmaking()->AddRequestLobbyListStringFilter("state","waiting",k_ELobbyComparisonEqual);
            SteamMatchmaking()->AddRequestLobbyListDistanceFilter(k_ELobbyDistanceFilterWorldwide);SteamMatchmaking()->AddRequestLobbyListResultCountFilter(64);
            LobbyMatchList_t result={};if(!await(SteamMatchmaking()->RequestLobbyList(),LobbyMatchList_t::k_iCallback,result))return "ERR Steam lobby search timed out";
            std::string reply;
            for(unsigned i=0;i<result.m_nLobbiesMatching&&i<64;i++){
                CSteamID id=SteamMatchmaking()->GetLobbyByIndex(i);auto get=[&](const char *key){return std::string(SteamMatchmaking()->GetLobbyData(id,key));};
                auto name=get("name"),version=get("build"),code=get("token"),members=get("members"),capacity=get("capacity"),map=get("map");uint64_t n,c,m;
                if(!text_ok(name,63)||version!=f[1]||!hex(code,32)||!number(members,n)||!number(capacity,c)||!number(map,m)||c<2||c>4||n>c||m>=WRATH_ONLINE_CHOICES||!wrath_online_is_board((unsigned)m)||!wrath_online_map_supported((unsigned)m,(unsigned)c))continue;
                std::string account=SteamMatchmaking()->GetLobbyData(id,"steam_name");
                if(account.empty())account="Steam host";for(char &c:account)if((unsigned char)c<32||c==127)c=' ';
                std::string sid=std::to_string(id.ConvertToUint64());reply+=sid+"\tsteam:"+sid+"\t27880\t"+name+"\t"+version+"\t"+members+"\t"+capacity+"\t"+map+"\t"+code+"\t"+account+"\n";
            }return reply;
        }
        if(f[0]=="JOIN"&&f.size()==3){
            uint64_t id;if(!number(f[1],id)||!hex(f[2],64)||!CSteamID(id).IsLobby())return "ERR Invalid Steam lobby code";
            if(hosting&&lobby.ConvertToUint64()==id)return "ERR Join from a different Steam account on another PC";
            leave();LobbyEnter_t result={};if(!await(SteamMatchmaking()->JoinLobby(CSteamID(id)),LobbyEnter_t::k_iCallback,result)||result.m_EChatRoomEnterResponse!=k_EChatRoomEnterResponseSuccess){leave();return "ERR Steam lobby is unavailable or full";}
            lobby=CSteamID(id);auto get=[&](const char *key){return std::string(SteamMatchmaking()->GetLobbyData(lobby,key));};build=get("build");token=get("token");
            if(get("game")!=game_tag||build!=f[2]||!hex(token,32)||get("state")!="waiting"){leave();return "ERR Steam lobby belongs to another game/build or has already started";}
            remote=SteamMatchmaking()->GetLobbyOwner(lobby);if(remote==SteamUser()->GetSteamID()){leave();return "ERR Join from a different Steam account on another PC";}
            for(unsigned port=30000;port<40000;port+=2){local[0]=listen_local(port);if(local[0]==INVALID_SOCKET)continue;local[1]=listen_local(port+1);if(local[1]!=INVALID_SOCKET){local_port=port;break;}closesocket(local[0]);local[0]=INVALID_SOCKET;}
            if(!local_port){leave();return "ERR Local Steam adapter ports unavailable";}
            return "OK\t"+std::to_string(local_port)+"\t"+token;
        }
        return "ERR Unknown Steam command";
    }
    void pump(){
        if(!initialized)return;SteamAPI_RunCallbacks();
        /* Owned proxy regression only: interrupt actual Steam packets, not the
         * game socket, to exercise route recovery without changing inputs. */
        if(test_proxy&&getenv("WRATH_STEAM_TEST")){
            static uint64_t loss_started=0;static bool restored=false;
            const char *setting=getenv("WRATH_TEST_STEAM_OUTAGE_MS");
            unsigned duration=setting?std::min(90000u,(unsigned)strtoul(setting,nullptr,10)):0;
            uint64_t now=GetTickCount64();
            if(duration&&!loss_started&&!tunnels.empty()&&now-tunnels.front().created>=5000){
                loss_started=now;
                SteamNetworkingUtils()->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,100.0f);
                fprintf(stderr,"[STEAM TEST] packet outage started duration=%u ms\n",duration);fflush(stderr);
            }
            if(loss_started&&!restored&&now-loss_started>=duration){
                restored=true;SteamNetworkingUtils()->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,0.0f);
                fprintf(stderr,"[STEAM TEST] packet outage ended\n");fflush(stderr);
            }
        }
        for(unsigned lane=0;lane<2;lane++)if(local[lane]!=INVALID_SOCKET){
            SOCKET s=wrath_online_accept(local[lane]);if(s!=INVALID_SOCKET){nonblocking(s);if(tunnels.size()>=12){closesocket(s);continue;}
                if(test_proxy){HSteamNetConnection a=0,b=0;if(!SteamNetworkingSockets()->CreateSocketPair(&a,&b,true,nullptr,nullptr)){closesocket(s);continue;}
                    Tunnel out;out.tcp=s;out.connection=a;out.connected=true;out.lane=lane;Tunnel in;in.connection=b;in.incoming=in.accepted=in.connected=true;
                    tunnels.push_back(out);tunnels.push_back(in);SteamNetworkingSockets()->SetConnectionPollGroup(a,poll_group);SteamNetworkingSockets()->SetConnectionPollGroup(b,poll_group);
                    char header[108]={};memcpy(header,"WUSTEAM3",8);memcpy(header+8,&lane,4);memcpy(header+12,token.data(),32);memcpy(header+44,build.data(),64);SteamNetworkingSockets()->SendMessageToConnection(a,header,sizeof header,k_nSteamNetworkingSend_ReliableNoNagle,nullptr);continue;
                }
                SteamNetworkingIdentity id;id.Clear();id.SetSteamID(remote);
                Tunnel t;t.tcp=s;t.lane=lane;t.connection=SteamNetworkingSockets()->ConnectP2P(id,0,0,nullptr);
                if(!t.connection){closesocket(s);continue;}SteamNetworkingSockets()->SetConnectionPollGroup(t.connection,poll_group);tunnels.push_back(t);}
        }
        SteamNetworkingMessage_t *messages[32];int count;
        for(unsigned batch=0;batch<4&&(count=SteamNetworkingSockets()->ReceiveMessagesOnPollGroup(poll_group,messages,32))>0;batch++)for(int i=0;i<count;i++){
            auto *msg=messages[i];for(auto &t:tunnels)if(t.connection==msg->m_conn){
                t.last_received=GetTickCount64();
                if(t.incoming&&!t.header){
                    unsigned lane=2;if(msg->m_cbSize==108)memcpy(&lane,(char *)msg->m_pData+8,4);
                    if(msg->m_cbSize!=108||memcmp(msg->m_pData,"WUSTEAM3",8)||lane>1||memcmp((char *)msg->m_pData+12,token.data(),32)||memcmp((char *)msg->m_pData+44,build.data(),64))tunnel_failure(t,"invalid stream header");
                    else{t.header=true;t.lane=lane;}
                }else if(msg->m_cbSize==1&&((unsigned char *)msg->m_pData)[0]==3){t.remote_eof=true;
                }else if(msg->m_cbSize==5&&((unsigned char *)msg->m_pData)[0]==2){
                    uint32_t grant=0;memcpy(&grant,(char *)msg->m_pData+1,4);
                    if(!grant||grant>stream_window||t.credit>stream_window-grant)tunnel_failure(t,"invalid stream credit");else t.credit+=grant;
                }else if(msg->m_cbSize>1&&msg->m_cbSize<=1+(int)stream_chunk&&((unsigned char *)msg->m_pData)[0]==1){
                    size_t bytes=(size_t)msg->m_cbSize-1;
                    if(t.to_tcp.size()+bytes>stream_window)tunnel_failure(t,"stream credit exceeded");
                    else t.to_tcp.insert(t.to_tcp.end(),(char *)msg->m_pData+1,(char *)msg->m_pData+msg->m_cbSize);
                }else tunnel_failure(t,"invalid stream message");
                break;
            }msg->Release();
        }
        uint64_t now=GetTickCount64();
        for(auto &t:tunnels){
            if(t.connected&&!t.closed){
                if(now-t.route_checked>=1000){
                    t.route_checked=now;SteamNetConnectionInfo_t info={};
                    if(SteamNetworkingSockets()->GetConnectionInfo(t.connection,&info)&&
                       (t.route_flags!=info.m_nFlags||t.route_relay!=info.m_idPOPRelay)){
                        t.route_flags=info.m_nFlags;t.route_relay=info.m_idPOPRelay;
                        fprintf(stderr,"[STEAM ROUTE] lane=%u connection=%u transport=%s relay=%u flags=%d\n",
                            t.lane,t.connection,(info.m_nFlags&k_nSteamNetworkConnectionInfoFlags_Relayed)?"relayed":"direct/local",
                            (unsigned)info.m_idPOPRelay,info.m_nFlags);
                    }
                }
                SteamNetConnectionRealTimeStatus_t status={};
                if(SteamNetworkingSockets()->GetConnectionRealTimeStatus(t.connection,&status,0,nullptr)==k_EResultOK){
                    /* At the normal fixed 2 MiB/s rate, a blackholed connection
                     * retransmits tens of thousands of packets. The SDK then
                     * rejects wrapped ACK numbers when traffic resumes. Keep
                     * both rate clamps equal, but back off while a busy stream
                     * receives neither data nor credit; restore on progress. */
                    bool recovering=now-t.last_received>=2000&&
                        (status.m_cbPendingReliable||status.m_cbSentUnackedReliable||t.recovery_rate);
                    if(recovering!=t.recovery_rate){
                        int rate=recovering?64*1024:2*1024*1024;
                        bool low=SteamNetworkingUtils()->SetConnectionConfigValueInt32(t.connection,k_ESteamNetworkingConfig_SendRateMin,rate);
                        bool high=SteamNetworkingUtils()->SetConnectionConfigValueInt32(t.connection,k_ESteamNetworkingConfig_SendRateMax,rate);
                        if(low&&high){t.recovery_rate=recovering;fprintf(stderr,"[STEAM RECOVERY] lane=%u rate=%d bytes/s quiet=%llu ms\n",t.lane,rate,(unsigned long long)(now-t.last_received));}
                    }
                }
            }
            if(t.incoming&&!t.accepted&&!t.closed){SteamNetConnectionInfo_t info={};
                if(SteamNetworkingSockets()->GetConnectionInfo(t.connection,&info)&&member(info.m_identityRemote.GetSteamID())){
                    EResult result=SteamNetworkingSockets()->AcceptConnection(t.connection);
                    if(result==k_EResultOK)t.accepted=true;else tunnel_failure(t,"accept Steam stream",result);
                }else if(now-t.created>5000)tunnel_failure(t,"Steam lobby membership check timed out");
            }

            if(t.incoming&&t.header&&t.tcp==INVALID_SOCKET&&!t.closed&&now>=t.retry){
                t.retry=now+50;SOCKET s=wrath_online_outbound_socket(room_port,room_port+1);if(s==INVALID_SOCKET)continue;nonblocking(s);sockaddr_in a={};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons((u_short)(room_port+t.lane));
                int r=connect(s,(sockaddr *)&a,sizeof a);if(!r||WSAGetLastError()==WSAEWOULDBLOCK){t.tcp=s;t.tcp_connecting=r!=0;}else closesocket(s);
            }
            if(t.tcp_connecting){fd_set writable,errors;FD_ZERO(&writable);FD_ZERO(&errors);FD_SET(t.tcp,&writable);FD_SET(t.tcp,&errors);timeval wait={};
                if(select(0,nullptr,&writable,&errors,&wait)>0){int err=0,len=sizeof err;getsockopt(t.tcp,SOL_SOCKET,SO_ERROR,(char *)&err,&len);if(err||FD_ISSET(t.tcp,&errors)){closesocket(t.tcp);t.tcp=INVALID_SOCKET;}t.tcp_connecting=false;}
            }
            if(now-t.created>60000&&(!t.connected||(t.incoming&&!t.header)))tunnel_failure(t,"Steam connection startup timeout");
            /* Match the game's five-minute scene-loading barrier. An authenticated
             * new stream can arrive before the replacement worker is listening. */
            if(now-t.created>300000&&t.incoming&&t.header&&t.tcp==INVALID_SOCKET)tunnel_failure(t,"local game loading timeout");
            if(t.tcp!=INVALID_SOCKET&&!t.tcp_connecting){
                if(!t.to_tcp.empty()){int n=send(t.tcp,t.to_tcp.data(),(int)t.to_tcp.size(),0);if(n>0){t.to_tcp.erase(t.to_tcp.begin(),t.to_tcp.begin()+n);t.credit_pending+=(unsigned)n;}else if(n==SOCKET_ERROR&&WSAGetLastError()!=WSAEWOULDBLOCK){tunnel_failure(t,"local game send",WSAGetLastError());t.to_tcp.clear();}}
                /* Credit is returned only after the local game accepts bytes.
                 * A stalled renderer therefore applies bounded backpressure,
                 * rather than overflowing a queue and disconnecting both PCs. */
                if(!t.closed&&t.connected&&t.credit_pending){unsigned char grant[5]={2};memcpy(grant+1,&t.credit_pending,4);EResult r=SteamNetworkingSockets()->SendMessageToConnection(t.connection,grant,sizeof grant,k_nSteamNetworkingSend_ReliableNoNagle,nullptr);if(r==k_EResultOK)t.credit_pending=0;else if(r!=k_EResultLimitExceeded)tunnel_failure(t,"send stream credit",r);}
                if(!t.closed&&!t.eof&&t.connected&&t.credit&&t.to_steam.empty()){
                    SteamNetConnectionRealTimeStatus_t state={};SteamNetworkingSockets()->GetConnectionRealTimeStatus(t.connection,&state,0,nullptr);
                    if(state.m_cbPendingReliable<512*1024){char data[stream_chunk];int n=recv(t.tcp,data,(int)std::min((unsigned)sizeof data,t.credit),0);if(n>0){t.to_steam.assign(1,1);t.to_steam.insert(t.to_steam.end(),data,data+n);t.credit-=(unsigned)n;}else if(!n)t.eof=true;else if(WSAGetLastError()!=WSAEWOULDBLOCK)tunnel_failure(t,"local game receive",WSAGetLastError());}
                }
            }
            if(!t.closed&&!t.to_steam.empty()){EResult r=SteamNetworkingSockets()->SendMessageToConnection(t.connection,t.to_steam.data(),(uint32)t.to_steam.size(),k_nSteamNetworkingSend_ReliableNoNagle,nullptr);if(r==k_EResultOK)t.to_steam.clear();else if(r!=k_EResultLimitExceeded)tunnel_failure(t,"send stream data",r);}
            /* EOF is directional: preserve the peer's final replies before closing. */
            if(t.eof&&t.to_steam.empty()&&!t.fin_sent&&!t.closed){unsigned char fin=3;EResult r=SteamNetworkingSockets()->SendMessageToConnection(t.connection,&fin,1,k_nSteamNetworkingSend_ReliableNoNagle,nullptr);if(r==k_EResultOK)t.fin_sent=true;else if(r!=k_EResultLimitExceeded)tunnel_failure(t,"send stream EOF",r);}
            if(t.remote_eof&&t.to_tcp.empty()&&t.tcp!=INVALID_SOCKET&&!t.tcp_connecting)shutdown(t.tcp,SD_SEND);
            if(t.fin_sent&&t.remote_eof&&t.to_tcp.empty()&&!t.closed){SteamNetworkingSockets()->CloseConnection(t.connection,0,"TCP stream drained",true);t.connection=k_HSteamNetConnection_Invalid;t.closed=true;}
            if(t.closed){if(!t.closed_at)t.closed_at=now;if(now-t.closed_at>300000){fprintf(stderr,"[STEAM BRIDGE] closed stream drain timed out: %zu bytes\n",t.to_tcp.size());t.to_tcp.clear();}}
        }
        tunnels.erase(std::remove_if(tunnels.begin(),tunnels.end(),[](Tunnel &t){if(!t.closed||!t.to_tcp.empty())return false;SteamNetworkingSockets()->CloseConnection(t.connection,0,"Stream closed",false);if(t.tcp!=INVALID_SOCKET)closesocket(t.tcp);return true;}),tunnels.end());
    }
};
int main(int argc,char **argv){
    if(argc!=3||strcmp(argv[1],"--parent"))return 2;DWORD pid=strtoul(argv[2],nullptr,10);HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!parent)return 2;
    char path[MAX_PATH];GetModuleFileNameA(nullptr,path,sizeof path);char *slash=strrchr(path,'\\');if(slash){*slash=0;SetCurrentDirectoryA(path);}
    _putenv_s("SteamAppId","480");WSADATA wsa;if(WSAStartup(MAKEWORD(2,2),&wsa)){CloseHandle(parent);return 2;}
    char pipe_name[100];snprintf(pipe_name,sizeof pipe_name,"\\\\.\\pipe\\WrathSteam-%lu",pid);
    HANDLE pipe=CreateNamedPipeA(pipe_name,PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,1,65536,4096,0,nullptr);
    if(pipe==INVALID_HANDLE_VALUE){CloseHandle(parent);WSACleanup();return 2;}
    PumpTimer timer;
    {Broker broker;bool connected=false;uint64_t connected_at=0;while(WaitForSingleObject(parent,0)==WAIT_TIMEOUT){
        broker.pump();
        if(!connected){if(ConnectNamedPipe(pipe,nullptr)||GetLastError()==ERROR_PIPE_CONNECTED){connected=true;connected_at=GetTickCount64();}}
        if(connected){char request[4096];DWORD n=0;if(ReadFile(pipe,request,sizeof request-1,&n,nullptr)&&n){request[n]=0;std::string response=broker.command(std::string(request,n));if(response.empty())response="\n";DWORD written;WriteFile(pipe,response.data(),(DWORD)response.size(),&written,nullptr);DisconnectNamedPipe(pipe);connected=false;}
            else if(GetLastError()==ERROR_BROKEN_PIPE||(GetLastError()==ERROR_NO_DATA&&GetTickCount64()-connected_at>5000)){DisconnectNamedPipe(pipe);connected=false;}}
        Sleep(pump_wait_ms);
    }broker.leave();if(broker.initialized){SteamNetworkingSockets()->DestroyPollGroup(broker.poll_group);SteamAPI_Shutdown();}}
    CloseHandle(pipe);CloseHandle(parent);WSACleanup();return 0;
}
