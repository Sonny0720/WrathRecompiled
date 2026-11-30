#include <stdint.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <setjmp.h>
extern uint32_t wrath_netlab_frame(void);
unsigned wrath_online_pause_input_owner(void){unsigned f=wrath_netlab_frame();if(getenv("WRATH_GROUP_TEST_COMBAT_PAUSE"))return 5;if(getenv("WRATH_GROUP_TEST_PAUSE_FILTER")&&f>=125&&f<140)return 4;if(getenv("WRATH_GROUP_TEST_PAUSE_FILTER")&&f>=25&&f<50)return 1;return getenv("WRATH_GROUP_TEST_PAUSE_FILTER")&&f>=100&&f<125?2:f>=75&&f<100?1:0;}
int wrath_online_is_paused(void){return (getenv("WRATH_GROUP_TEST_COMBAT_PAUSE")&&((wrath_netlab_frame()>=40&&wrath_netlab_frame()<80)||(wrath_netlab_frame()>=120&&wrath_netlab_frame()<140)))||(getenv("WRATH_GROUP_TEST_PAUSE_FILTER")&&wrath_netlab_frame()>=50&&wrath_netlab_frame()<125);}
static int (*read_report)(int,uint8_t *,int);
int usb_gamepad_local_report(int pad,uint8_t *out,int max){(void)pad;if(max<20)return 0;memset(out,0,20);out[1]=20;if(getenv("WRATH_GROUP_TEST_INPUT_LATENCY")){uint16_t stamp=(uint16_t)GetTickCount();memcpy(out+12,&stamp,2);}if(getenv("WRATH_GROUP_TEST_PAUSE_FILTER")||getenv("WRATH_GROUP_TEST_COMBAT_PAUSE")){out[2]=0x10;out[4]=255;if(getenv("WRATH_GROUP_TEST_COMBAT_PAUSE")&&atoi(getenv("WRATH_NET_SLOT"))==1&&wrath_netlab_frame()>=80)out[2]=0;}return 20;}
void usb_gamepad_report_provider(int (*provider)(int,uint8_t *,int)){read_report=provider;}
extern void wrath_netlab_step(void);
extern double wrath_netlab_delta(double);
extern void wrath_netlab_finish(void);
extern int wrath_netlab_verify(void);
extern void wrath_netlab_verify_state(uint32_t,uint32_t);
extern void wrath_netlab_prepare_relaunch(void *,unsigned);
extern int wrath_netlab_reconcile(uint32_t,uint32_t *);
extern unsigned wrath_netlab_live_players(void);
extern int wrath_netlab_board_move(uint32_t *,uint32_t *);
extern int wrath_netlab_board_selector(uint32_t *);
extern int wrath_netlab_board_motion(uint32_t,uint32_t *,unsigned char *,unsigned);
extern int wrath_netlab_board_end_turn(uint32_t *,unsigned);
extern unsigned wrath_netlab_pause_request(unsigned);
void wrath_online_pause_ui_frame(void){}
void wrath_online_pause_settings_frame(void){
    extern unsigned wrath_netlab_settings_flags(unsigned);
    unsigned expected=8u|(wrath_netlab_frame()%8u);
    unsigned local=atoi(getenv("WRATH_NET_SLOT"))?0u:expected;
    if(wrath_netlab_settings_flags(local)!=expected)ExitProcess(23);
}
void wrath_online_pause_frame(void){
    unsigned expected=0x100|((getenv("WRATH_GROUP_TEST_PAUSED_CENSUS")&&wrath_netlab_frame()>=50&&wrath_netlab_frame()<100)?1:0),slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));
    if(getenv("WRATH_GROUP_TEST_PAUSE_UI")){
        unsigned f=wrath_netlab_frame();expected=(f==50||f==150)?0x507:(f==100||f==200)?0x106:0;
        unsigned local=slot?0x400:(expected&0x400)?0x400:expected;
        if(wrath_netlab_pause_request(local)!=expected)ExitProcess(19);
    }else if(wrath_netlab_pause_request(slot?0x100:expected)!=expected)ExitProcess(19);
}
static int group_test(void){
    int count=atoi(getenv("WRATH_NET_PLAYERS")),slot=atoi(getenv("WRATH_NET_SLOT"));
    for(unsigned frame=0;frame<1200;frame++){
        wrath_netlab_step();if(!read_report)return 10;
        if(getenv("WRATH_GROUP_MISSING_START")&&wrath_netlab_live_players()!=7)return 20;
        if(getenv("WRATH_GROUP_TEST_DROP")&&slot==count-1&&frame==10)return 17;
        if(getenv("WRATH_GROUP_TEST_DROP_HOST")&&!slot&&frame==10)return 17;
        if(getenv("WRATH_GROUP_TEST_SILENT")&&slot==count-1&&frame==10){Sleep(35000);return 17;}
        for(int i=0;i<4;i++){uint8_t report[20];read_report(i,report,20);int16_t x;memcpy(&x,report+12,2);int active=frame>=120&&frame<1080&&i<count&&(wrath_netlab_live_players()&(1u<<i));
            if(x!=(active?(i+1)*3000:0)||report[4+i]!=(active&&frame%30<6?255:0))return 11;}
        uint32_t states[78]={0};for(int i=0;i<2;i++){states[i*39]=0x519570;states[i*39+2]=i+2;float health=100.0f-slot;memcpy(states+i*39+1,&health,4);}
        unsigned n=(getenv("WRATH_GROUP_TEST_PAUSED_CENSUS")&&frame>=50&&frame<100)?(slot?0:1):2;if(getenv("WRATH_GROUP_TEST_PAUSE_UI")&&((frame>=50&&frame<100)||(frame>=150&&frame<200)))n=0;wrath_netlab_reconcile(n,states);if(n!=2)continue;float health;memcpy(&health,states+1,4);if(health!=100)return 12;
        uint32_t selector[147]={0};selector[0]=slot;selector[21]=0x3E800000u+slot;selector[24]=slot?0:2;selector[104]=0xCA570000u+slot;selector[105]=1;selector[106]=0xCA4E0000u+slot;wrath_netlab_board_selector(selector);if(selector[0]||selector[21]!=0x3E800000u||selector[24]!=2||selector[104]!=0xCA570000u||selector[105]!=1||selector[106]!=0xCA4E0000u)return 14;
        uint32_t world[3965]={0};world[0]=slot?17:frame/100;world[131]=slot?19:frame;world[2180]=slot?21:1;world[3219]=slot?23:frame%3;
        extern int wrath_netlab_board_world(uint32_t *,unsigned);world[3752]=slot?7:2;world[3832]=slot?23:frame;world[3833]=slot?29:frame%2;world[3964]=slot?31:frame;wrath_netlab_board_world(world,3965);
        if(world[0]!=frame/100||world[131]!=frame||world[2180]!=1||world[3219]!=frame%3||world[3752]!=2||world[3832]!=frame||world[3833]!=frame%2||world[3964]!=frame)return 21;
        uint32_t unit=(uint32_t)slot,hex=(uint32_t)slot+5;wrath_netlab_board_move(&unit,&hex);if(unit||hex!=5)return 15;
        extern int wrath_netlab_board_battle_batch(uint32_t *,uint32_t *);
        uint32_t battle_count=frame%3,pairs[32]={0,1,2,3};if(slot){pairs[0]=7;pairs[1]=9;}
        wrath_netlab_board_battle_batch(&battle_count,pairs);
        if(battle_count!=frame%3||(battle_count&&pairs[0]!=0)||(battle_count&&pairs[1]!=1)||(battle_count==2&&(pairs[2]!=2||pairs[3]!=3)))return 24;
        uint32_t board[55]={0x519570,100,100,5,255};unsigned char tiles[8]={255,255,255,255,255,0,255,255};
        board[26]=slot?5:3;board[27]=slot?0:0x3f000000;board[28]=slot?3:((frame%2?7u:3u)|(frame%3?0x100u:0)|(frame%5?0x10000u:0));board[29]=slot?0:0x447A0000;
        board[3]+=slot;tiles[5]=(unsigned char)slot;wrath_netlab_board_motion(1,board,tiles,8);if(board[28]!=((frame%2?7u:3u)|(frame%3?0x100u:0)|(frame%5?0x10000u:0))||board[3]!=5||tiles[5]||board[26]!=3||board[27]!=0x3f000000||board[29]!=0x447A0000)return 16;
        uint32_t end_turn=slot?0:frame%30==0;wrath_netlab_board_end_turn(&end_turn,0);if(end_turn!=(frame%30==0))return 18;
        const char *omit=getenv("WRATH_GROUP_FINAL_CHECK_OMIT");
        if(!(frame==1199&&omit&&(!strcmp(omit,"all")||atoi(omit)==slot)))wrath_netlab_verify_state(count,frame^((getenv("WRATH_GROUP_TEST_BAD_STATE")&&slot==count-1)?1u:0u));
    }
    unsigned char page[4096];memset(page,slot?0:123,sizeof page);wrath_netlab_prepare_relaunch(page,4096);for(int i=0;i<4096;i++)if(page[i]!=123)return 13;
    wrath_netlab_step();wrath_netlab_finish();puts("PASS: group input, authority, digest, reload and reconnect.");return 0;
}
static jmp_buf remote_load_jump;
static unsigned char remote_load_page[4096];
static void test_remote_load(const void *page,unsigned size){if(size!=4096)ExitProcess(40);memcpy(remote_load_page,page,size);longjmp(remote_load_jump,1);}
int main(void){
    if(getenv("WRATH_GROUP_TEST_INTRO_SKIP")){
        extern int wrath_netlab_combat_intro_stream_allowed(unsigned);
        const char *kind=getenv("WRATH_GROUP_TEST_INTRO_SKIP");
        unsigned expected=!strcmp(kind,"ai")?0:!strcmp(kind,"mixed")?(1u<<3):((1u<<3)|(1u<<0));
        if(!wrath_netlab_combat_intro_stream_allowed(0))return 90; /* Offline path. */
        for(unsigned f=0;f<20;f++){
            wrath_netlab_step();uint32_t fighters[2*39]={0};
            for(unsigned i=0;i<2;i++){
                fighters[i*39]=0x519570+i;float hp=100.0f;memcpy(fighters+i*39+1,&hp,4);
                fighters[i*39+2]=!strcmp(kind,"ai")||(!strcmp(kind,"mixed")&&i)?0xffffffffu:i?0:3;
            }
            wrath_netlab_reconcile(2,fighters);
            for(unsigned stream=0;stream<6;stream++)if(wrath_netlab_combat_intro_stream_allowed(stream)!=(int)(stream<4&&((expected>>stream)&1)))return 91;
            wrath_netlab_verify_state(2,f);
        }
        wrath_netlab_finish();puts("PASS: only connected human combatants may skip intros, including a spectating host and AI battles.");return 0;
    }

    if(getenv("WRATH_GROUP_TEST_COMBAT_POSE")){
        extern int wrath_netlab_combat_pose(uint32_t *,unsigned *,unsigned);
        static uint32_t state[20000];unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));
        for(unsigned f=0;f<120;f++){
            wrath_netlab_step();
            uint32_t fighters[4*39]={0};
            for(unsigned i=0;i<4;i++){
                unsigned id=slot&&i>=2?5-i:i;fighters[i*39]=id<2?0x519570+id:0x519580;fighters[i*39+2]=id<2?id+2:0xffffffffu;
                float hp=slot?50.0f:(float)(id+1)*100.0f,x=(float)id*100.0f;memcpy(fighters+i*39+1,&hp,4);memcpy(fighters+i*39+12,&x,4);
            }
            wrath_netlab_reconcile(4,fighters);
            for(unsigned i=0;i<4;i++){unsigned id=slot&&i>=2?5-i:i;float hp;memcpy(&hp,fighters+i*39+1,4);if(hp!=(float)(id+1)*100.0f)return 88;}
            unsigned expected=f==80?0:f==81?1:f>=50&&f<80?9000:17000,words=slot?7:expected;
            for(unsigned i=0;i<words;i++)state[i]=slot?0xDEADBEEFu:(i*2654435761u)^((f/20)*0x85EBCA6Bu);
            if(!slot&&words)state[f%words]=f;
            if(getenv("WRATH_GROUP_TEST_BOARD_OUTLINE")){extern int wrath_netlab_board_outline(uint32_t *,unsigned *,unsigned);wrath_netlab_board_outline(state,&words,20000);}else wrath_netlab_combat_pose(state,&words,20000);if(words!=expected)return 86;
            for(unsigned i=0;i<words;i++){uint32_t value=i==f%words?f:(i*2654435761u)^((f/20)*0x85EBCA6Bu);if(state[i]!=value)return 87;}
            wrath_netlab_verify_state(3,f);
        }
        wrath_netlab_step();wrath_netlab_finish();puts("PASS: full/sparse/chunked/resized combat poses");return 0;
    }

    if(getenv("WRATH_GROUP_TEST_HOST_LOAD")){
        extern void wrath_netlab_set_remote_relaunch(void (*)(const void *,unsigned));wrath_netlab_set_remote_relaunch(test_remote_load);
        unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));int forced=setjmp(remote_load_jump);
        if(!forced){
            for(unsigned f=0;f<40;f++){
                wrath_netlab_step();uint32_t fighters[78]={0};
                for(unsigned i=0;i<2;i++){fighters[i*39]=0x519570+i;fighters[i*39+2]=i+2;float health=f>=20&&i==1?-1.0f:100.0f;memcpy(fighters+i*39+1,&health,4);}
                if(getenv("WRATH_GROUP_TEST_BOARD_LOAD")){extern int wrath_netlab_board_move_batch(uint32_t *,uint32_t *);uint32_t n=0,moves[256]={0};wrath_netlab_board_move_batch(&n,moves);}else wrath_netlab_reconcile(2,fighters);if(!slot&&f==30){if(getenv("WRATH_GROUP_TEST_RESIDUAL_LOAD")){extern int wrath_netlab_board_selector(uint32_t *);uint32_t selector[147]={0};wrath_netlab_board_selector(selector);if(getenv("WRATH_GROUP_TEST_NO_LOAD")){Sleep(4000);return 0;}}break;}wrath_netlab_verify_state(2,f);
            }
            memset(remote_load_page,slot?0:123,sizeof remote_load_page);
        }
        if(slot&&forced&&getenv("WRATH_GROUP_TEST_SLOW_LOAD")){puts("Delaying load acknowledgement by 35 seconds");fflush(stdout);Sleep(35000);}
        wrath_netlab_prepare_relaunch(remote_load_page,sizeof remote_load_page);
        for(unsigned i=0;i<sizeof remote_load_page;i++)if(remote_load_page[i]!=123)return 41;
        if(slot&&!forced)return 42;
        wrath_netlab_step();wrath_netlab_finish();puts("PASS: host-first result transition interrupts client tick and resumes normally.");return 0;
    }

    if(getenv("WRATH_GROUP_TEST_EARLY_LOAD")){
        unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));
        unsigned exit_tick=slot?30:(getenv("WRATH_GROUP_TEST_LONG_RESULT")?101:34);
        for(unsigned f=0;f<=exit_tick;f++){
            wrath_netlab_step();uint32_t fighters[78]={0};
            for(unsigned i=0;i<2;i++){fighters[i*39]=0x519570+i;fighters[i*39+2]=i+2;float health=f>=20&&i==1?-1.0f:100.0f;memcpy(fighters+i*39+1,&health,4);}
            if(getenv("WRATH_GROUP_TEST_BOARD_LOAD")){extern int wrath_netlab_board_move_batch(uint32_t *,uint32_t *);uint32_t n=0,moves[256]={0};wrath_netlab_board_move_batch(&n,moves);}else wrath_netlab_reconcile(2,fighters);
            if(f==exit_tick)break;
            wrath_netlab_verify_state(2,f);
        }
        unsigned char page[4096];memset(page,slot?0:123,sizeof page);wrath_netlab_prepare_relaunch(page,sizeof page);
        for(unsigned i=0;i<sizeof page;i++)if(page[i]!=123)return 39;
        wrath_netlab_step();wrath_netlab_finish();puts("PASS: early terminal client loading stays live and resumes with host frame/page.");return 0;
    }

    if(getenv("WRATH_GROUP_TEST_MOVE_BATCH")){
        extern int wrath_netlab_board_move_batch(uint32_t *,uint32_t *);
        unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));
        for(unsigned f=0;f<100;f++){
            wrath_netlab_step();uint32_t count=0,moves[256]={0};
            if((!slot&&f==20)||(slot&&f==19)){count=1;moves[0]=slot?9:3;moves[1]=slot?74:73;}
            if(f==50){count=slot?1:3;for(unsigned i=0;i<count;i++){moves[i*2]=2+i;moves[i*2+1]=(12+i)|(i==1?0x10000u:0);}}
            wrath_netlab_board_move_batch(&count,moves);
            if(count!=(f==20?1u:f==50?3u:0u))return 35;
            if(f==20&&(moves[0]!=3||moves[1]!=73))return 36;
            if(f==50)for(unsigned i=0;i<3;i++)if(moves[i*2]!=2+i||moves[i*2+1]!=((12+i)|(i==1?0x10000u:0)))return 37;
            extern int wrath_netlab_board_turn_ready(uint32_t *);
            uint32_t ready=slot?(f==59):(f==60);wrath_netlab_board_turn_ready(&ready);
            if(ready!=(f==60))return 38;
            wrath_netlab_verify_state(count,f);
        }wrath_netlab_finish();puts("PASS: empty frames and host move batches ignore skewed client callbacks.");return 0;
    }
    if(getenv("WRATH_GROUP_TEST_AUXILIARY")){
        unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));
        const char *mode=getenv("WRATH_GROUP_TEST_AUXILIARY");
        extern int wrath_netlab_fighter_verification(uint32_t *,uint32_t *);
        for(unsigned f=0;f<180;f++){
            wrath_netlab_step();uint32_t states[117]={0};
            unsigned count=(f>=10&&f<(slot?43u:40u))?3:2;
            if(slot&&f<13)count=2;
            if(!strcmp(mode,"persistent")){count=slot?2:(f>=10?3:2);}
            if(!strcmp(mode,"primary")&&slot&&f>=10)count=1;
            for(unsigned i=0;i<count;i++){
                unsigned id=slot&&count==3?((i+2)%3):i;
                states[i*39]=0x519570+id;states[i*39+2]=id<2?id+2:0xffffffffu;
                float hp=slot?50.0f:100.0f;memcpy(states+i*39+1,&hp,4);
            }
            wrath_netlab_reconcile(count,states);
            for(unsigned i=0;i<count;i++)if(states[i*39]<0x519572){float hp;memcpy(&hp,states+i*39+1,4);if(hp!=100)return 39;}
            uint32_t canonical=count,digest=2166136261u;
            for(unsigned i=0;i<count;i++){uint32_t values[6]={states[i*39],states[i*39+1],0,0,0,states[i*39+2]};for(unsigned j=0;j<6;j++)for(unsigned b=0;b<4;b++)digest=(digest^((values[j]>>(b*8))&255))*16777619u;}
            wrath_netlab_fighter_verification(&canonical,&digest);
            wrath_netlab_verify_state(canonical,digest);
        }
        wrath_netlab_finish();puts("PASS: bounded helper registration/retirement and reordered primary fighters.");return 0;
    }
    if(getenv("WRATH_GROUP_TEST_TERMINAL")){
        unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT"));
        extern int wrath_netlab_fighter_verification(uint32_t *,uint32_t *);
        for(unsigned f=0;f<100;f++){
            wrath_netlab_step();uint32_t states[3*39]={0};unsigned count=f<20?3:2;
            if((slot&&f>=50&&f<54)||(!slot&&f>=60&&f<64))count=0;
            for(unsigned i=0;i<count;i++){states[i*39]=0x519570+i;states[i*39+2]=i<2?i+2:0xffffffffu;if(getenv("WRATH_GROUP_TEST_TERMINAL_AI")&&i==1)states[i*39+2]=0xffffffffu;float health=(f>=30&&i==0)||(f==10&&i==2)?-1.0f:100.0f;memcpy(states+i*39+1,&health,4);}
            wrath_netlab_reconcile(count,states);
            uint32_t digest=2166136261u,canonical=count;
            for(unsigned i=0;i<count;i++){uint32_t values[6]={states[i*39],states[i*39+1],0,0,0,states[i*39+2]};for(unsigned j=0;j<6;j++)for(unsigned b=0;b<4;b++)digest=(digest^((values[j]>>(b*8))&255))*16777619u;}
            int terminal=wrath_netlab_fighter_verification(&canonical,&digest);
            if(terminal!=(f>=30)|| (terminal&&canonical!=((f>=60&&f<64)?0:(f<20?3:2))))return 34;
            wrath_netlab_verify_state(canonical,digest);
        }wrath_netlab_finish();puts("PASS: minion lifecycle and asymmetric result actor teardown remain synchronized.");return 0;
    }
    if(getenv("WRATH_GROUP_TEST_INPUT_LATENCY")){
        if(getenv("WRATH_TEST_PRECISE_TIMER"))timeBeginPeriod(1);
        int slot=atoi(getenv("WRATH_NET_SLOT"));double sums[2]={0},window_sums[2]={0};unsigned samples=0;DWORD window_begin=GetTickCount();
        for(unsigned f=0;f<1200;f++){
            if(slot==1&&f==1&&getenv("WRATH_TEST_INITIAL_STALL"))Sleep(1000);
            if(slot==1&&getenv("WRATH_TEST_SLOW_CLIENT_MS")&&(!getenv("WRATH_TEST_CLIENT_RECOVERY")||f<180))Sleep((DWORD)atoi(getenv("WRATH_TEST_SLOW_CLIENT_MS")));if(!slot&&!getenv("WRATH_TEST_FAST_HOST"))Sleep(33);if(slot==2&&getenv("WRATH_GROUP_TEST_JITTER")&&f%90==45)Sleep(250);wrath_netlab_step();
            /* Native simulation/render work happens after input collection. */
            if(slot==1&&getenv("WRATH_TEST_FRAME_WORK_MS"))Sleep((DWORD)atoi(getenv("WRATH_TEST_FRAME_WORK_MS")));
            wrath_netlab_verify_state(2,f);
            if(getenv("WRATH_TEST_FRAME_CADENCE")){
                static LARGE_INTEGER previous;LARGE_INTEGER now,freq;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&freq);
                if(previous.QuadPart)printf("FRAME_CADENCE frame=%u ms=%.6f\n",f,1000.0*(now.QuadPart-previous.QuadPart)/freq.QuadPart);
                previous=now;fflush(stdout);
            }
            if(f>30){for(int p=0;p<2;p++){uint8_t value[20];read_report(p,value,20);uint16_t stamp;memcpy(&stamp,value+12,2);double age=(uint16_t)((uint16_t)GetTickCount()-stamp);sums[p]+=age;window_sums[p]+=age;}samples++;}else window_begin=GetTickCount();
            if(samples&&samples%60==0){printf("INPUT_LATENCY host_ms=%.3f guest_ms=%.3f samples=%u\n",sums[0]/samples,sums[1]/samples,samples);printf("LATENCY_WINDOW host_ms=%.3f guest_ms=%.3f fps=%.3f\n",window_sums[0]/60,window_sums[1]/60,60000.0/(GetTickCount()-window_begin));window_sums[0]=window_sums[1]=0;window_begin=GetTickCount();fflush(stdout);}
        }wrath_netlab_finish();return 0;
    }
    if(getenv("WRATH_GROUP_TEST_CLIENT_END_TURN")){
        unsigned slot=(unsigned)atoi(getenv("WRATH_NET_SLOT")),seen=0;
        for(unsigned f=0;f<180;f++){wrath_netlab_step();uint32_t requested=(slot==1&&(f==40||f==110))||(slot==2&&f==75);wrath_netlab_board_end_turn(&requested,1);seen+=requested;wrath_netlab_verify_state(0,f);}
        wrath_netlab_finish();printf("CLIENT END TURN accepted=%u expected=2\n",seen);return seen==2?0:41;
    }
    if(getenv("WRATH_GROUP_TEST_TIMING")){
        extern int wrath_netlab_victory(uint32_t *);int slot=atoi(getenv("WRATH_NET_SLOT"));double simulated=0;DWORD begin=0;uint32_t digest=2166136261u;
        for(unsigned f=0;f<180;f++){
            if(f==1)begin=GetTickCount();if(!slot)Sleep(33);
            wrath_netlab_step();double delta=wrath_netlab_delta(0);if(f)simulated+=delta;
            float d=(float)delta;uint32_t bits;memcpy(&bits,&d,4);digest=(digest^bits)*16777619u;
            uint32_t board[80*55]={0};unsigned char tiles[128]={0};
            for(unsigned i=0;i<80;i++){board[i*55]=0x519570;board[i*55+1]=100;board[i*55+2]=100;board[i*55+3]=i;board[i*55+4]=255;}
            board[1]=slot?1:100-f/60;tiles[0]=slot?5:0;
            wrath_netlab_board_motion(80,board,tiles,128);
            if(board[1]!=100-f/60||tiles[0])return 30;
            wrath_netlab_verify_state(80,board[1]);uint32_t winner=slot?1:(f==170?0:0xffffffffu);
            wrath_netlab_victory(&winner);if(winner!=(f==170?0:0xffffffffu))return 31;
        }
        double wall=(GetTickCount()-begin)/1000.0;
        printf("TIMING simulated=%.6f wall=%.6f ratio=%.6f digest=%08X\n",simulated,wall,simulated/wall,digest);
        wrath_netlab_finish();return simulated/wall>.90&&simulated/wall<1.10?0:32;
    }
    if(getenv("WRATH_GROUP_TEST_COMBAT_PAUSE")){
        unsigned opening_seen=0;extern int wrath_netlab_combat_pause_button(unsigned),wrath_netlab_pause_host_menu(void);
        for(unsigned f=0;f<160;f++){
            wrath_netlab_step();int paused=(f>=40&&f<80)||(f>=120&&f<140);unsigned owner=f<80?1:2;
            if(paused&&wrath_netlab_pause_host_menu())return 45;
            for(unsigned seat=0;seat<4;seat++){uint8_t r[20];read_report(seat,r,20);
                if(r[2])return 41;
                if(wrath_netlab_combat_pause_button(seat^2u)){if(seat!=1&&seat!=2)return 43;opening_seen|=1u<<seat;}
                /* Live transport starts with neutral remote input until the
                 * first reports arrive. Test filtering after that handshake. */
                extern unsigned wrath_netlab_input_delay(void);
                if(f>wrath_netlab_input_delay()+2&&r[4]!=(paused?(seat==owner?255:0):255)){fprintf(stderr,"PAUSE CHECK frame=%u seat=%u value=%u paused=%d owner=%u\n",f,seat,r[4],paused,owner);return 42;}
            }
            uint32_t actors[78]={0};actors[0]=actors[39]=0x519570;actors[2]=3;actors[41]=0;
            float hp=100;memcpy(actors+1,&hp,4);memcpy(actors+40,&hp,4);wrath_netlab_reconcile(2,actors);
            /* Complete the real frame/ACK lifecycle, including batched state. */
            wrath_netlab_verify_state(2,f);
        }
        if(opening_seen!=6)return 44;
        wrath_netlab_finish();puts("PASS: fighting clients may pause; host and other spectators cannot; either fighter menu input is routed.");return 0;
    }
    if(getenv("WRATH_GROUP_START_DELAY"))Sleep(18000);
    if(getenv("WRATH_GROUP_TEST_PAUSE_FILTER")){
        for(unsigned frame=0;frame<150;frame++){
            wrath_netlab_step();int paused=frame>=50&&frame<125;
            extern unsigned wrath_netlab_input_delay(void);int buffered=getenv("WRATH_NET_LEGACY_BUFFERED_INPUT")&&frame<wrath_netlab_input_delay();
            for(int slot=0;slot<3;slot++){uint8_t value[20];if(!read_report||!read_report(slot,value,20))return 30;
                unsigned owner=frame>=125&&frame<140?4:frame>=100&&frame<125?2:((frame>=75&&frame<100)||(frame>=25&&frame<50))?1:0;int blocked=paused&&(unsigned)slot!=owner;
                if(value[2]!=(buffered||(unsigned)slot!=owner||blocked?0:0x10)||((!slot||frame>=wrath_netlab_input_delay())&&value[4]!=(buffered||blocked?0:255)))return 31;}
        }wrath_netlab_finish();puts("PASS: only the current owner can pause or control the board menu.");return 0;
    }
    if(getenv("WRATH_NET_PLAYERS"))return group_test();
    for(unsigned frame=0;frame<1200;frame++){
        wrath_netlab_step();
        if(getenv("WRATH_NET_LAB_TEST_RECONCILE")){
            uint32_t states[78]={0};int host=!strcmp(getenv("WRATH_NET_LAB_ROLE"),"host");
            for(int i=0;i<2;i++){states[i*39]=0x519570;states[i*39+2]=2+i;float health=host?100.0f:90.0f;memcpy(states+i*39+1,&health,4);}
            if(getenv("WRATH_NET_LAB_TEST_BAD_POSE")&&!host){float bad=2;memcpy(states+12,&bad,4);}
            wrath_netlab_reconcile(2,states);float health;memcpy(&health,states+1,4);if(health!=100)return 7;
        }
        if(!read_report || wrath_netlab_delta(.1)!=1.0/60.0)return 2;
        for(int pad=0;pad<4;pad++){
            uint8_t report[20];if(!read_report(pad,report,20)||report[0]||report[1]!=20)return 3;
            int16_t x;memcpy(&x,report+12,2);
            int active=frame>=120 && frame<1080 && pad<2;
            int expected=active?(pad?-12000:12000):0;
            if(x!=expected)return 4;
            if(report[pad?5:4]!=(active&&frame%30<6?255:0))return 5;
        }
        if(wrath_netlab_verify()){const char *salt=getenv("WRATH_NET_LAB_TEST_STATE_SALT");wrath_netlab_verify_state(2,frame^(salt?(uint32_t)atoi(salt):0));}
    }
    if(getenv("WRATH_NET_LAB_TEST_RELAUNCH")){
        unsigned char page[4096];int host=!strcmp(getenv("WRATH_NET_LAB_ROLE"),"host");
        for(unsigned i=0;i<sizeof page;i++)page[i]=host?(unsigned char)(i*37+19):0;
        wrath_netlab_prepare_relaunch(page,sizeof page);
        for(unsigned i=0;i<sizeof page;i++)if(page[i]!=(unsigned char)(i*37+19))return 6;
        /* Model the replacement processes reconnecting after a title load. */
        wrath_netlab_step();
    }
    wrath_netlab_finish();
    puts("PASS: both controller ports follow the same 1200 numbered input frames, including return to neutral.");return 0;
}
