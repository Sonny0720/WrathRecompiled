#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_steam_ipc.h"
static char reply[65536];
static int request(const char *command){int ok=wrath_steam_request(command,reply,sizeof reply);printf("%s: %s\n",command,reply);fflush(stdout);return ok;}
int main(int argc,char **argv){
    _putenv_s("WRATH_STEAM_TEST","1");
    if(argc>1)return request(argv[1])?0:1;
    const char *build="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    if(!request("PING"))return 2;
    if(!request("TEST"))return 5;
    char command[512],id[33];
    snprintf(command,sizeof command,"HOST\t27880\t2\t0\t%s\tbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\tWrath Steam connectivity test\t1",build);
    if(!request(command))return 3;snprintf(id,sizeof id,"%s",reply+3);int passed=0;
    for(unsigned i=0;i<10;i++){snprintf(command,sizeof command,"LIST\t%s",build);if(request(command)&&strstr(reply,id)){passed=1;break;}Sleep(1000);}
    if(passed){
        snprintf(command,sizeof command,"LIST\t%s\t0\t2",build);
        if(!request(command)||!strstr(reply,id))passed=0;
        char *row=strstr(reply,id);unsigned tabs=0;if(row){for(char *p=row;*p&&*p!='\n';p++)tabs+=*p=='\t';}if(tabs<9)passed=0;
        snprintf(command,sizeof command,"LIST\t%s\t1\t2",build);
        if(!request(command)||strstr(reply,id))passed=0;
        snprintf(command,sizeof command,"LIST\t%s\t0\t3",build);
        if(!request(command)||strstr(reply,id))passed=0;
        snprintf(command,sizeof command,"LIST\t%s\tany\tany",build);
        if(!request(command)||!strstr(reply,id))passed=0;
    }
    if(passed&&!request("UPDATE\t1\t0"))passed=0;
    if(passed){snprintf(command,sizeof command,"JOIN\t%s\t%s",id,build);if(request(command)||!strstr(reply,"different Steam account"))passed=0;}
    request("LEAVE");puts(passed?"PASS: Steam initialized, public listing and map/player filters verified, Steam host name present, private toggle accepted, same-account join rejected.":"FAIL: Steam lobby checks.");return passed?0:4;
}

