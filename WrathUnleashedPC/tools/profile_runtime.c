#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {char name[256];unsigned count;} Sample;
static Sample samples[1024];
int main(int argc,char **argv)
{
    HANDLE process,threads[8]={0};DWORD pid;unsigned n=0,i,j,t,used=0;
    if(argc<3)return 1;
    pid=strtoul(argv[1],NULL,10);
    process=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
    if(!process)return 2;
    SymSetOptions(SYMOPT_DEFERRED_LOADS|SYMOPT_UNDNAME);
    if(!SymInitialize(process,NULL,TRUE))return 3;
    for(i=2;i<(unsigned)argc && n<8;i++)threads[n++]=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT,FALSE,strtoul(argv[i],NULL,10));
    for(t=0;t<500;t++) {
        for(i=0;i<n;i++)if(threads[i]) {
            CONTEXT context={0};DWORD64 address=0,displacement;char storage[sizeof(SYMBOL_INFO)+MAX_SYM_NAME],name[256];
            SYMBOL_INFO *symbol=(SYMBOL_INFO *)storage;
            context.ContextFlags=CONTEXT_CONTROL;
            if(SuspendThread(threads[i])==(DWORD)-1)continue;
            if(GetThreadContext(threads[i],&context))address=context.Rip;
            ResumeThread(threads[i]);
            if(!address)continue;
            memset(storage,0,sizeof storage);symbol->SizeOfStruct=sizeof *symbol;symbol->MaxNameLen=MAX_SYM_NAME;
            if(SymFromAddr(process,address,&displacement,symbol))snprintf(name,sizeof name,"%s",symbol->Name);
            else {IMAGEHLP_MODULE64 module={0};module.SizeOfStruct=sizeof module;
                if(SymGetModuleInfo64(process,address,&module))snprintf(name,sizeof name,"%s + %llX",module.ModuleName,address-module.BaseOfImage);
                else snprintf(name,sizeof name,"unknown %llX",address);
            }
            for(j=0;j<used;j++)if(!strcmp(samples[j].name,name))break;
            if(j==used && used<1024){snprintf(samples[j].name,sizeof samples[j].name,"%s",name);used++;}
            if(j<1024)samples[j].count++;
        }
        Sleep(1);
    }
    for(i=0;i<40 && i<used;i++) {
        unsigned best=i;Sample swap;
        for(j=i+1;j<used;j++)if(samples[j].count>samples[best].count)best=j;
        swap=samples[i];samples[i]=samples[best];samples[best]=swap;
        printf("%5u %s\n",samples[i].count,samples[i].name);
    }
    for(i=0;i<n;i++)if(threads[i])CloseHandle(threads[i]);
    SymCleanup(process);CloseHandle(process);return 0;
}
