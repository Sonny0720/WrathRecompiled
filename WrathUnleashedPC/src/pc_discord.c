/* Optional Discord Rich Presence. Only the persistent desktop window connects;
 * title reloads therefore keep one presence. No tokens or session codes leave
 * the game. IPC failure never blocks the simulation or window thread. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static HANDLE stop_event,worker;
static int io(HANDLE pipe,void *data,DWORD size,int writing){
    char *at=data;while(size){OVERLAPPED ov={0};ov.hEvent=CreateEventA(NULL,TRUE,FALSE,NULL);if(!ov.hEvent)return 0;
        DWORD done=0;BOOL ok=writing?WriteFile(pipe,at,size,&done,&ov):ReadFile(pipe,at,size,&done,&ov);
        if(!ok&&GetLastError()==ERROR_IO_PENDING){HANDLE waits[]={stop_event,ov.hEvent};DWORD wait=WaitForMultipleObjects(2,waits,FALSE,1000);
            if(wait==WAIT_OBJECT_0+1)ok=GetOverlappedResult(pipe,&ov,&done,FALSE);else{CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&done,TRUE);ok=FALSE;}}
        CloseHandle(ov.hEvent);if(!ok||!done)return 0;at+=done;size-=done;
    }return 1;
}
static int send_frame(HANDLE pipe,uint32_t op,const char *json){uint32_t head[]={op,(uint32_t)strlen(json)};return io(pipe,head,8,1)&&io(pipe,(void *)json,head[1],1);}
static int receive_frame(HANDLE pipe,uint32_t *op,char *json,unsigned capacity){uint32_t head[2];if(!io(pipe,head,8,0)||head[1]>=capacity)return 0;*op=head[0];if(!io(pipe,json,head[1],0))return 0;json[head[1]]=0;return 1;}
static DWORD WINAPI run(void *unused){
    char id[32],path[MAX_PATH];GetFullPathNameA("settings.ini",sizeof path,path,NULL);GetPrivateProfileStringA("Discord","ApplicationId","",id,sizeof id,path);
    const char *override=getenv("WRATH_DISCORD_APP_ID");if(override)snprintf(id,sizeof id,"%s",override);
    if(strlen(id)<16||strlen(id)>22||strspn(id,"0123456789")!=strlen(id))return 0;
    while(WaitForSingleObject(stop_event,0)!=WAIT_OBJECT_0){
        HANDLE pipe=INVALID_HANDLE_VALUE;char pipe_name[100];const char *test=getenv("WRATH_DISCORD_TEST_PIPE");
        for(unsigned i=0;i<10;i++){snprintf(pipe_name,sizeof pipe_name,"\\\\?\\pipe\\discord-ipc-%u",i);if(test&&strspn(test,"abcdefghijklmnopqrstuvwxyz0123456789-")==strlen(test))snprintf(pipe_name,sizeof pipe_name,"\\\\.\\pipe\\%s",test);
            pipe=CreateFileA(pipe_name,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,NULL);if(pipe!=INVALID_HANDLE_VALUE||test)break;}
        if(pipe!=INVALID_HANDLE_VALUE){char json[16384];uint32_t op;snprintf(json,sizeof json,"{\"v\":1,\"client_id\":\"%s\"}",id);
            int ready=send_frame(pipe,0,json)&&receive_frame(pipe,&op,json,sizeof json)&&op==1&&strstr(json,"READY");
            if(ready){snprintf(json,sizeof json,"{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{\"type\":0,\"details\":\"Playing Wrath Unleashed\"}},\"nonce\":\"wrath-%lu\"}",GetCurrentProcessId(),GetTickCount());ready=send_frame(pipe,1,json);
                if(ready&&receive_frame(pipe,&op,json,sizeof json)&&op==1&&!strstr(json,"ERROR")){fprintf(stderr,"[DISCORD] Rich Presence connected\n");fflush(stderr);
                    while(WaitForSingleObject(stop_event,500)!=WAIT_OBJECT_0){DWORD available=0;if(!PeekNamedPipe(pipe,NULL,0,NULL,&available,NULL))break;if(available){if(!receive_frame(pipe,&op,json,sizeof json)||op==2)break;if(op==3&&!send_frame(pipe,4,json))break;}}
                    if(WaitForSingleObject(stop_event,0)==WAIT_OBJECT_0){snprintf(json,sizeof json,"{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":null},\"nonce\":\"wrath-clear\"}",GetCurrentProcessId());send_frame(pipe,1,json);}
                }else fprintf(stderr,"[DISCORD] Presence was not accepted; check ApplicationId in settings.ini\n");
            }CloseHandle(pipe);
        }if(WaitForSingleObject(stop_event,10000)==WAIT_OBJECT_0)break;
    }return 0;
}
void wrath_discord_start(void){stop_event=CreateEventA(NULL,TRUE,FALSE,NULL);if(stop_event)worker=CreateThread(NULL,0,run,NULL,0,NULL);}
void wrath_discord_stop(void){if(stop_event)SetEvent(stop_event);if(worker){WaitForSingleObject(worker,3000);CloseHandle(worker);worker=NULL;}if(stop_event){CloseHandle(stop_event);stop_event=NULL;}}
