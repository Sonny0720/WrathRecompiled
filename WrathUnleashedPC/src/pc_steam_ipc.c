#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "pc_steam_ipc.h"
static DWORD steam_owner(void){
    const char *parent=getenv("RECOMP_WINDOW_PARENT");DWORD pid=0;
    if(parent)GetWindowThreadProcessId((HWND)(uintptr_t)_strtoui64(parent,NULL,10),&pid);
    return pid?pid:GetCurrentProcessId();
}
static int helper_path(char *path){
    if(!GetModuleFileNameA(NULL,path,MAX_PATH))return 0;char *end=strrchr(path,'\\');if(!end)return 0;
    if((size_t)(end-path)+25>=MAX_PATH)return 0;strcpy(end+1,"WrathSteam.exe");return GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES;
}
int wrath_steam_available(void){char path[MAX_PATH];const char *disabled=getenv("WRATH_STEAM_DISABLE");return (!disabled||strcmp(disabled,"1"))&&helper_path(path);}
int wrath_steam_request(const char *command,char *reply,unsigned capacity){
    if(!reply||capacity<64||!command||strlen(command)>4095)return 0;reply[0]=0;
    if(!wrath_steam_available()){snprintf(reply,capacity,"ERR Steam support is unavailable.");return 0;}
    DWORD owner=steam_owner();char pipe[100];snprintf(pipe,sizeof pipe,"\\\\.\\pipe\\WrathSteam-%lu",owner);
    HANDLE stream=INVALID_HANDLE_VALUE;int started=0;ULONGLONG deadline=GetTickCount64()+12000;
    do{
        stream=CreateFileA(pipe,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,0,NULL);if(stream!=INVALID_HANDLE_VALUE)break;
        DWORD error=GetLastError();if(!started&&error==ERROR_FILE_NOT_FOUND){
            char path[MAX_PATH],args[MAX_PATH+80];if(!helper_path(path))break;
            char mutex_name[100];snprintf(mutex_name,sizeof mutex_name,"Local\\WrathSteamStart-%lu",owner);HANDLE guard=CreateMutexA(NULL,FALSE,mutex_name);
            if(guard&&WaitForSingleObject(guard,5000)==WAIT_OBJECT_0){
                HANDLE existing=CreateFileA(pipe,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,0,NULL);
                if(existing!=INVALID_HANDLE_VALUE){stream=existing;ReleaseMutex(guard);CloseHandle(guard);break;}
                if(GetLastError()==ERROR_FILE_NOT_FOUND){
                    STARTUPINFOA si={sizeof si};PROCESS_INFORMATION pi={0};snprintf(args,sizeof args,"\"%s\" --parent %lu",path,owner);
                    si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
                    if(CreateProcessA(path,args,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)){CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
                }
                ReleaseMutex(guard);
            }if(guard)CloseHandle(guard);started=1;
        }
        Sleep(50);
    }while(GetTickCount64()<deadline);
    if(stream==INVALID_HANDLE_VALUE){snprintf(reply,capacity,"ERR Steam helper could not start.");return 0;}
    DWORD mode=PIPE_READMODE_MESSAGE;SetNamedPipeHandleState(stream,&mode,NULL,NULL);DWORD read=0;
    BOOL ok=TransactNamedPipe(stream,(void *)command,(DWORD)strlen(command),reply,capacity-1,&read,NULL);CloseHandle(stream);
    if(!ok){snprintf(reply,capacity,"ERR Steam helper connection ended.");return 0;}reply[read]=0;return strncmp(reply,"ERR",3)!=0;
}
