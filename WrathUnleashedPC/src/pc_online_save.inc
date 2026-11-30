/* Called only at a synchronized board frame boundary. Native archives retain
 * the original board, spell, player and creature save formats, never pointers. */
#include "pc_online_save.h"
static volatile LONG online_save_requested;
void wrath_online_save_request(void){InterlockedExchange(&online_save_requested,1);}
static void online_save_status(const char *message){fprintf(stderr,"[ONLINE SAVE] %s\n",message);extern void wrath_online_notice(const char *);wrath_online_notice(message);}
static int online_native_archive(unsigned char *bytes,int reading){
    OnlineGuest saved=online_guest_save();uint32_t scratch=saved.r[3]-4096,file=scratch+256,archive=scratch+512,buffer=scratch+1024;
    /* The TFileMemory constructor owns its allocation. Supply a separate guest
     * buffer below the stack; attach copies it, then release both normally. */
    uint32_t allocator=MEM32(0x58958C);recomp_func_t alloc=recomp_lookup(MEM32(allocator+0x4C)),release=recomp_lookup(MEM32(allocator+0x50));if(!alloc||!release)return 0;
    g_esp=scratch;PUSH32(g_esp,WRATH_ONLINE_ARCHIVE_SIZE);PUSH32(g_esp,0);alloc();uint32_t data=g_eax;if(!guest_object(data)){online_guest_restore(&saved);return 0;}
    memcpy((void *)XBOX_PTR(data),bytes,WRATH_ONLINE_ARCHIVE_SIZE);
    g_esp=scratch;g_ecx=file;PUSH32(g_esp,0);sub_0041F620();
    g_esp=scratch;g_ecx=file;PUSH32(g_esp,WRATH_ONLINE_ARCHIVE_SIZE);PUSH32(g_esp,data);PUSH32(g_esp,0);sub_0041E550();
    g_esp=scratch;PUSH32(g_esp,data);PUSH32(g_esp,0);release();
    g_esp=scratch;g_ecx=archive;PUSH32(g_esp,0);PUSH32(g_esp,file);PUSH32(g_esp,0);if(reading)sub_0041F890();else sub_0041F930();
    uint32_t config=MEM32(MEM32(0x5A5FF0)+0x50)+0x58;
    g_esp=scratch;g_ecx=config;PUSH32(g_esp,archive);PUSH32(g_esp,0);sub_001DBCB0();
    g_esp=scratch;g_ecx=MEM32(0x5B3AC8);PUSH32(g_esp,0);PUSH32(g_esp,archive);PUSH32(g_esp,0);sub_00278830();
    int ok=!MEM8(archive+0xC)&&MEM32(file+0xC)<WRATH_ONLINE_ARCHIVE_SIZE;
    if(!reading)memcpy(bytes,(void *)XBOX_PTR(MEM32(file+8)),WRATH_ONLINE_ARCHIVE_SIZE);
    fprintf(stderr,"[ONLINE SAVE] native %s bytes=%u error=%u\n",reading?"load":"save",MEM32(file+0xC),MEM8(archive+0xC));
    g_esp=scratch;g_ecx=archive;PUSH32(g_esp,0);if(reading)sub_0041F8D0();else sub_0041F980();
    g_esp=scratch;g_ecx=file;PUSH32(g_esp,0);sub_0041EF00();online_guest_restore(&saved);return ok;
}
void wrath_online_complete_saves(void){
    const char *directory=getenv("WRATH_ONLINE_BASE_SAVES");if(!directory||!*directory)return;
    char base[MAX_PATH];if(snprintf(base,sizeof base,"%s",directory)>=sizeof base)return;
    uint32_t expected[3]={0};unsigned tracked=0;
    for(unsigned i=0;i<3;i++){char key[64];snprintf(key,sizeof key,"WRATH_ONLINE_SLOT%u_CHECKSUM",i+1);const char *value=getenv(key);if(value&&strlen(value)==8){expected[i]=(uint32_t)strtoul(value,NULL,16);tracked|=1u<<i;}}
    unsigned removed=online_save_remove_finished(base,expected,tracked);
    for(unsigned i=0;i<3;i++){char key[64];snprintf(key,sizeof key,"WRATH_ONLINE_SLOT%u_CHECKSUM",i+1);_putenv_s(key,"");if(removed&(1u<<i))fprintf(stderr,"[ONLINE SAVE] completed match removed from slot %u\n",i+1);}
    char resume[MAX_PATH];if(snprintf(resume,sizeof resume,"%s/%s",base,WRATH_ONLINE_CHECKPOINT)<sizeof resume)DeleteFileA(resume);
    if(tracked&&removed!=tracked)online_save_status("Match finished. A saved slot changed or could not be deleted; it was left intact.");
}
static void wrath_online_checkpoint(void){
    extern unsigned wrath_netlab_live_players(void);extern uint32_t wrath_netlab_frame(void);
    if(!wrath_netlab_live_players())return;
    static int restored;const char *resume=getenv("WRATH_ONLINE_RESUME");
    if(!restored&&wrath_netlab_frame()>=3){restored=1;if(resume&&*resume){
        WrathOnlineSave *s=calloc(1,sizeof *s);int ok=s&&online_save_read(resume,s)&&online_native_archive(s->archive,1);
        if(ok){OnlineGuest saved=online_guest_save();g_esp-=1024;g_ecx=MEM32(0x5B3AC8);PUSH32(g_esp,0);sub_002767E0();online_guest_restore(&saved);ok=online_native_archive(s->archive,1);}
        if(ok){
            uint32_t context=MEM32(0x5A5FF0),config=guest_object(context)?MEM32(context+0x50):0;
            uint32_t turns=guest_object(config)?MEM32(config+0x274):0;
            online_restore_voice_slot=guest_object(turns)?MEM32(turns+4):4;
            online_restore_voice_played=0;
        }
        free(s);online_save_status(ok?"Online match restored.":"Online save could not be restored.");_putenv_s("WRATH_ONLINE_RESUME","");
    }}
    if(getenv("WRATH_TEST_ONLINE_TEAMS")&&wrath_netlab_frame()==4){
        unsigned teams[4]={0,1,2,3};const char *expected=getenv("WRATH_ONLINE_TEAMS");
        uint32_t context=MEM32(0x5A5FF0),config=MEM32(context+0x50);int matched=expected&&sscanf(expected,"%u,%u,%u,%u",teams,teams+1,teams+2,teams+3)==4;
        for(unsigned i=0;i<4;i++)if(MEM32(config+0x1A8+i*4)!=teams[i])matched=0;
        fprintf(stderr,"[ONLINE TEAMS TEST] frame=4 matched=%d native=%u,%u,%u,%u\n",matched,MEM32(config+0x1A8),MEM32(config+0x1AC),MEM32(config+0x1B0),MEM32(config+0x1B4));if(!matched)ExitProcess(82);
    }
    if(getenv("WRATH_TEST_ONLINE_OPTIONS")&&wrath_netlab_frame()==4){
        unsigned rules[6]={0,0,0,1,0,0},levels[4]={2,2,2,2};const char *r=getenv("WRATH_ONLINE_RULES"),*d=getenv("WRATH_NET_BOT_LEVELS"),*b=getenv("WRATH_NET_BOTS");
        if(r)sscanf(r,"%u,%u,%u,%u,%u,%u",rules,rules+1,rules+2,rules+3,rules+4,rules+5);if(d)sscanf(d,"%u,%u,%u,%u",levels,levels+1,levels+2,levels+3);
        uint32_t config=MEM32(MEM32(0x5A5FF0)+0x50);unsigned offsets[6]={0x1D8,0x1DC,0x238,0x1F4,0x1F0,0x19F},bots=b?(unsigned)atoi(b):0;int ok=1;
        for(unsigned i=0;i<6;i++){float value=(float)atof(wrath_rule_values[i][rules[i]]);unsigned actual=i==5?MEM8(config+offsets[i]):MEM32(config+offsets[i]);if(i==3){uint32_t bits;memcpy(&bits,&value,4);ok&=actual==bits;}else ok&=actual==(unsigned)value;fprintf(stderr,"[ONLINE OPTIONS TEST] rule=%u native=%08X\n",i,actual);}
        for(unsigned i=0;i<4;i++)ok&=MEM32(config+0x220+i*4)==((bots&(1u<<i))?levels[i]:0);
        fprintf(stderr,"[ONLINE OPTIONS TEST] frame=4 matched=%d\n",ok);if(!ok)ExitProcess(82);
    }
    {const char *base=getenv("WRATH_ONLINE_BASE_SAVES"),*parent=getenv("RECOMP_WINDOW_PARENT");char request[MAX_PATH];if(base&&parent&&snprintf(request,sizeof request,"%s/OnlineMatches/request-%s",base,parent)<sizeof request&&GetFileAttributesA(request)!=INVALID_FILE_ATTRIBUTES){unsigned selected=1;FILE *f=fopen(request,"r");if(f){fscanf(f,"%u",&selected);fclose(f);}DeleteFileA(request);if(selected<1||selected>3)selected=1;InterlockedExchange(&online_save_requested,(LONG)selected);}}
    if(getenv("WRATH_TEST_ONLINE_SAVE")&&wrath_netlab_frame()==650&&atoi(getenv("WRATH_NET_SLOT"))==0){uint32_t manager=MEM32(0x5B3AC8),units=MEM32(manager+0x2FC),unit=MEM32(units);if(guest_object(unit)&&MEM32(unit+0x504)>37){MEM32(unit+0x504)-=37;fprintf(stderr,"[ONLINE SAVE TEST] injured first creature by 37 HP\n");}}
    if(getenv("WRATH_TEST_ONLINE_SAVE")&&wrath_netlab_frame()==650){const char *player=getenv("WRATH_TEST_SAVE_PLAYER");uint32_t context=MEM32(0x5A5FF0),config=MEM32(context+0x50),state=MEM32(config+0x274);if(player&&guest_object(state)&&(unsigned)atoi(player)<MEM32(config+0x27C))MEM32(state+4)=(unsigned)atoi(player);}
    if(getenv("WRATH_TEST_ONLINE_SAVE")&&wrath_netlab_frame()==700){const char *slot=getenv("WRATH_TEST_ONLINE_SAVE_SLOT");InterlockedExchange(&online_save_requested,slot?atoi(slot):1);}
    unsigned save_slot=(unsigned)InterlockedExchange(&online_save_requested,0);if(!save_slot)return;if(save_slot>3)save_slot=1;
    const char *slot=getenv("WRATH_NET_SLOT"),*base=getenv("WRATH_ONLINE_BASE_SAVES"),*settings=getenv("WRATH_ONLINE_SETTINGS"),*build=getenv("WRATH_NET_LAB_BUILD");
    if(!slot||atoi(slot)){online_save_status("Only the host can save the online match.");return;}
    uint32_t manager=MEM32(0x5B3AC8),fsm=MEM32(manager+0x1338);
    if(!guest_object(fsm)||(fsm!=0x5828EC&&fsm!=0x582900)){online_save_status("Save when the strategy board is waiting for a move.");return;}
    WrathOnlineSave *s=calloc(1,sizeof *s);if(!s)return;memcpy(s->magic,"WUOSAVE1",8);s->version=5;const char *difficulty=getenv("WRATH_NET_BOT_DIFFICULTY");s->bot_difficulty=difficulty?(unsigned)atoi(difficulty):2;if(s->bot_difficulty<1||s->bot_difficulty>3)s->bot_difficulty=2;
    if(!settings||sscanf(settings,"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",&s->selection,&s->players,s->factions,s->factions+1,s->factions+2,s->factions+3,s->armies,s->armies+1,s->armies+2,s->armies+3)!=10){free(s);return;}
    for(unsigned i=0;i<4;i++)s->bot_levels[i]=s->bot_difficulty;s->rules[3]=1;
    {const char *v=getenv("WRATH_NET_BOT_LEVELS");if(v)sscanf(v,"%u,%u,%u,%u",s->bot_levels,s->bot_levels+1,s->bot_levels+2,s->bot_levels+3);v=getenv("WRATH_ONLINE_RULES");if(v)sscanf(v,"%u,%u,%u,%u,%u,%u",s->rules,s->rules+1,s->rules+2,s->rules+3,s->rules+4,s->rules+5);}
    {const char *names=getenv("WRATH_ONLINE_NAMES");char buffer[260];snprintf(buffer,sizeof buffer,"%s",names?names:"");char *cursor=buffer;for(unsigned i=0;i<4;i++){char *end=strchr(cursor,'|');if(end)*end=0;snprintf(s->names[i],64,"%s",cursor);if(!end)break;cursor=end+1;}}
    {const char *colors=getenv("WRATH_ONLINE_COLORS");for(unsigned i=0;i<4;i++)s->colors[i]=i;if(colors)sscanf(colors,"%u,%u,%u,%u",s->colors,s->colors+1,s->colors+2,s->colors+3);}
    {const char *teams=getenv("WRATH_ONLINE_TEAMS");for(unsigned i=0;i<4;i++)s->teams[i]=i;if(teams)sscanf(teams,"%u,%u,%u,%u",s->teams,s->teams+1,s->teams+2,s->teams+3);}
    const char *configured_bots=getenv("WRATH_NET_CONFIGURED_BOTS");s->bots=configured_bots?((unsigned)atoi(configured_bots)&((1u<<s->players)-2u)):0;if(build)snprintf(s->build,sizeof s->build,"%s",build);
    int ok=online_native_archive(s->archive,0);s->checksum=online_save_hash(s);
    char path[MAX_PATH],temp[MAX_PATH],backup[MAX_PATH];if(!base)base="SaveData";
    if(snprintf(path,sizeof path,"%s/OnlineMatches",base)>=sizeof path)ok=0;else CreateDirectoryA(path,NULL);
    if(snprintf(path,sizeof path,"%s/OnlineMatches/slot%u.wuon",base,save_slot)>=sizeof path||snprintf(temp,sizeof temp,"%s.tmp",path)>=sizeof temp||snprintf(backup,sizeof backup,"%s.bak",path)>=sizeof backup)ok=0;
    if(ok&&save_slot==1&&GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES){char legacy[MAX_PATH];snprintf(legacy,sizeof legacy,"%s/OnlineMatches/latest.wuon",base);CopyFileA(legacy,path,TRUE);}
    if(ok){FILE *f=fopen(temp,"wb");ok=f&&fwrite(s,1,sizeof *s,f)==sizeof *s;if(f){ok&=!ferror(f);ok&=fclose(f)==0;}if(ok){CopyFileA(path,backup,FALSE);ok=MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;}}
    if(ok&&save_slot==1){char legacy[MAX_PATH];snprintf(legacy,sizeof legacy,"%s/OnlineMatches/latest.wuon",base);CopyFileA(path,legacy,FALSE);}
    if(ok){char key[64],value[16];snprintf(key,sizeof key,"WRATH_ONLINE_SLOT%u_CHECKSUM",save_slot);snprintf(value,sizeof value,"%08X",s->checksum);_putenv_s(key,value);}
    free(s);char message[160];snprintf(message,sizeof message,ok?"Online match saved to slot %u. Resume this slot in Host Online.":"Could not save online match to slot %u.",save_slot);online_save_status(message);
}

