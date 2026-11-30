#include "pc_snapshot_codec.h"
/* Host-routed 2..4-player lockstep with bounded input lookahead. Game state
 * streams downstream; verification returns without a round-trip barrier. */
static SOCKET group_peers[4]={INVALID_SOCKET,INVALID_SOCKET,INVALID_SOCKET,INVALID_SOCKET};
static unsigned group_live_mask,group_announced_mask,group_game_mask;
#define GROUP_INPUT_RING 64
/* Leave room for Steam to recover its route before declaring a player gone. */
#define GROUP_GAMEPLAY_TIMEOUT_MS 75000u
static unsigned group_input_delay,group_input_phase,group_end_turn_mask;
/* Client work excludes transport/pacer waits; it must not inherit network RTT. */
static double group_clock(void);
static double group_io_seconds,group_work_mark,group_work_io_mark,group_frame_begin,group_present_mark;
static double group_peer_work[4],group_peer_ack_age[4],group_frame_sent[GROUP_INPUT_RING];
static double group_peer_work_samples[4][9];
static unsigned group_peer_work_count[4],group_peer_waiting[4];
static unsigned group_pacing_rtt_ms,group_ack_wait_report_frame;
static double group_pacing_report_period;
static double group_client_report_mark,group_client_report_work,group_client_report_wait;
static unsigned group_client_report_frames;
static uint32_t group_pacing_report_frame;
static uint32_t group_session_first_frame;
static uint8_t group_local_inputs[GROUP_INPUT_RING][52];
static uint8_t group_prefetched[4][GROUP_INPUT_RING][52],group_latest[4][52];
static unsigned char group_prefetched_valid[4][GROUP_INPUT_RING],group_latest_valid[4],group_check_seen[4];
static uint32_t group_check_received[4];
static uint8_t group_pending_buttons[4][10],group_pending_pointer[4][16];
static unsigned char group_pending_click[4];
static int group_late_input;
static int group_combat_terminal;
static int group_board_active;
static int group_loading_boundary(void){return group_combat_terminal||group_board_active;}
static int group_terminal_draining;
static void (*group_remote_relaunch)(const void *,unsigned);
void wrath_netlab_set_remote_relaunch(void (*callback)(const void *,unsigned)){group_remote_relaunch=callback;}

static uint32_t group_primary_identity[2][2];
static unsigned group_primary_valid;
static int group_pause_active;
static uint32_t group_pause_recovery;
static unsigned group_combat_pause_owner,group_combat_start_previous,group_combat_start_pressed;
static int group_pause_host_controls=1,group_pause_host_menu=1;
int wrath_netlab_pause_host_menu(void){return group_pause_host_menu;}
int wrath_netlab_pause_host_controls(void){return group_pause_host_controls;}
int wrath_netlab_combat_pause_button(unsigned stream){return stream<4&&(group_combat_start_pressed&(1u<<(stream^2u)))!=0;}
static unsigned group_auxiliary_skew_start;
static int group_fighter_remapped;
static uint8_t group_load_control[4][12];
static unsigned char group_load_control_size[4];
static uint32_t group_terminal_count,group_terminal_digest;
static int group_prefetch(unsigned slot,uint8_t *applied);
static uint32_t group_checks[GROUP_INPUT_RING][4];
static unsigned char group_checks_valid[GROUP_INPUT_RING];
static uint32_t group_last_check;static int group_has_check;
static double group_next_tick;
static double group_previous_tick;
static int group_read_input(unsigned slot,uint32_t expected,uint8_t *packet);
static void group_neutral(uint8_t *,uint32_t);
static void group_drain_inputs(void);
unsigned wrath_netlab_input_delay(void){return group_input_delay;}

static void (*group_membership_callback)(unsigned);
void wrath_netlab_membership_callback(void (*callback)(unsigned)){group_membership_callback=callback;}
static int group_try_io(SOCKET socket,void *bytes,int n,int sending){
    double begin=group_slot&&group_ready&&group_late_input?group_clock():0;
    char *p=bytes;int total=n;
    while(n){int got=sending?send(socket,p,n,0):recv(socket,p,n,0);
        if(got<=0){int error=got<0?WSAGetLastError():0;if(begin)group_io_seconds+=group_clock()-begin;
            fprintf(stderr,"[ONLINE SOCKET] frame=%u slot=%d operation=%s bytes=%d/%d error=%d loading=%d\n",frame,group_slot,sending?"send":"receive",total-n,total,error,group_terminal_draining);WSASetLastError(error);return 0;}
        p+=got;n-=got;
    }
    if(begin)group_io_seconds+=group_clock()-begin;return 1;
}
static void group_io(SOCKET socket,void *bytes,int n,int sending){if(!group_try_io(socket,bytes,n,sending))fail(group_slot?"connection to host interrupted":"group connection lost");}
static void group_drop(unsigned slot){if(!(group_live_mask&(1u<<slot)))return;group_live_mask&=~(1u<<slot);if(group_peers[slot]!=INVALID_SOCKET)closesocket(group_peers[slot]);group_peers[slot]=INVALID_SOCKET;fprintf(stderr,"[ONLINE] Player %u disconnected; AI takeover queued\n",slot+1);}
/* Coalesce the independent state phases of one simulation tick. Sending
 * dozens of tiny records separately makes a remote Steam receiver repeatedly
 * wake and block halfway through the same frame. Bound memory per peer and
 * flush before any request/reply barrier, scene change or frame completion. */
static unsigned char group_frame_output[4][262144];
static unsigned group_frame_output_size[4];
static int group_batch_output;
static void group_flush_output(void){
    for(unsigned i=1;i<(unsigned)group_count;i++){
        unsigned n=group_frame_output_size[i];group_frame_output_size[i]=0;
        if(n&&(group_live_mask&(1u<<i))&&!group_try_io(group_peers[i],group_frame_output[i],n,1))group_drop(i);
    }
}
/* Downstream envelopes keep a late final game packet distinct from the load
 * barrier. A terminal peer may already be waiting for WURL when it arrives. */
static int group_down_send(SOCKET socket,const void *bytes,unsigned size,uint32_t kind){
    unsigned char packet[65552];uint32_t header[3]={0x4E445557,size,kind};
    if(size>65540)return 0;memcpy(packet,header,sizeof header);memcpy(packet+sizeof header,bytes,size);
    unsigned n=sizeof header+size;
    if(group_batch_output&&!kind){
        for(unsigned i=1;i<(unsigned)group_count;i++)if(group_peers[i]==socket){
            if(group_frame_output_size[i]+n>sizeof group_frame_output[i])group_flush_output();
            if(!(group_live_mask&(1u<<i)))return 0;
            memcpy(group_frame_output[i]+group_frame_output_size[i],packet,n);group_frame_output_size[i]+=n;return 1;
        }
    }
    group_flush_output();
    return group_try_io(socket,packet,n,1);
}
/* Once a phase differs, only an explicit host reload may recover it. Bound
 * every partial read too: a stalled/malformed peer must not hang this probe. */
static void group_down_read(void *bytes,unsigned size,ULONGLONG deadline){
    if(!deadline){group_io(peer,bytes,size,0);return;}
    char *out=bytes;
    while(size){
        ULONGLONG now=GetTickCount64();if(now>=deadline)fail("downstream phase size mismatch");
        unsigned remaining=(unsigned)(deadline-now);struct timeval timeout={(long)(remaining/1000),(long)(remaining%1000)*1000};
        fd_set ready;FD_ZERO(&ready);FD_SET(peer,&ready);
        if(select(0,&ready,NULL,NULL,&timeout)<=0)fail("downstream phase size mismatch");
        int n=recv(peer,out,(int)size,0);if(n<=0)fail("downstream phase size mismatch");out+=n;size-=n;
    }
}
static void group_down_receive(void *bytes,unsigned expected,int loading){
    unsigned char discard[65540];ULONGLONG recovery_deadline=0;
    for(unsigned records=0;;records++){
        uint32_t h[3];group_down_read(h,sizeof h,recovery_deadline);
        if(h[0]!=0x4E445557||h[1]>sizeof discard||records>GROUP_INPUT_RING*8)fail("invalid downstream envelope");
        if(h[2]==0x494C5557){ /* WULI: host's terminal loading intent/page */
            if(!group_loading_boundary()||h[1]!=4104)fail("unexpected host loading intent");
            group_down_read(discard,h[1],recovery_deadline);uint32_t host_frame=load32(discard+4),distance=host_frame>frame?host_frame-frame:frame-host_frame;
            if(!(load32(discard)&1u)||load32(discard)>>group_count||distance>GROUP_INPUT_RING)fail("invalid host loading intent");
            if(loading)continue;
            fprintf(stderr,"[ONLINE LOAD] adopting host result transition host-frame=%u local-frame=%u\n",host_frame,frame);
            if(!group_remote_relaunch)fail("missing remote relaunch callback");
            group_remote_relaunch(discard+8,4096);fail("remote relaunch callback returned");
        }
        if(loading&&group_loading_boundary()&&h[2]!=0x4C525557){group_io(peer,discard,h[1],0);continue;}
        if(recovery_deadline||h[1]!=expected||(group_input_phase&&h[2]!=0x32475557)||(loading&&h[2]!=0x4C525557)){
            fprintf(stderr,"[NET PHASE] frame=%u slot=%d expected-bytes=%u received-bytes=%u kind=%08X loading=%d board=%d terminal=%d\n",frame,group_slot,expected,h[1],h[2],loading,group_board_active,group_combat_terminal);
            if(!loading&&group_loading_boundary()){
                if(!recovery_deadline)recovery_deadline=GetTickCount64()+3000;
                group_down_read(discard,h[1],recovery_deadline);continue;
            }
            fail("downstream phase size mismatch");
        }
        group_io(peer,bytes,expected,0);return;
    }
}
static void group_collect(const void *local,unsigned size,void *all){
    if(!group_slot)group_flush_output();
    if(size>16384)fail("oversized group message");unsigned char *out=all;memcpy(out+group_slot*size,local,size);
    if(!group_slot){
        for(int i=1;i<group_count;i++)if(group_live_mask&(1u<<i)){
            if(!group_input_phase&&group_load_control_size[i]){
                if(group_load_control_size[i]!=size||memcmp(group_load_control[i],local,4))fail("unexpected loading control record");
                memcpy(out+i*size,group_load_control[i],size);
                /* The request was checked against the live frame when received.
                 * A client parked at the combat result may wait many more ticks
                 * for the host's animation to end. Commit the host's load frame. */
                if(group_combat_terminal&&size==12&&load32(local)==0x4C525557&&
                   load32(out+i*size+4)<load32((const unsigned char *)local+4))
                    store32(out+i*size+4,load32((const unsigned char *)local+4));
                group_load_control_size[i]=0;
            }else if(group_input_phase&&group_late_input){group_neutral(out+i*size,frame);store32(out+i*size+8,i);store32(out+i*size+48,hash(out+i*size,48));if(!group_prefetch(i,out+i*size))group_drop(i);}
            else if(!(group_input_phase?group_read_input(i,frame,out+i*size):group_try_io(group_peers[i],out+i*size,size,0)))group_drop(i);
        }
        for(int i=1;i<group_count;i++)if(!(group_live_mask&(1u<<i)))memcpy(out+i*size,local,size);
        
        unsigned announced=group_live_mask;group_announced_mask=announced;
        for(int i=1;i<group_count;i++)if((announced&(1u<<i))&&!(group_input_phase&&group_load_control_size[i])){
            unsigned char packet[65540];memcpy(packet,&announced,4);memcpy(packet+4,out,size*group_count);
            if(!group_down_send(group_peers[i],packet,4+size*group_count,size>=4?load32(local):0))group_drop(i);
        }
    }else{if(!group_input_phase)group_io(peer,(void *)local,size,1);unsigned char packet[65540];group_down_receive(packet,4+size*group_count,size==12&&load32(local)==0x4C525557);memcpy(&group_announced_mask,packet,4);if(!(group_announced_mask&1u)||group_announced_mask>>group_count)fail("invalid online membership");memcpy(out,packet+4,size*group_count);}
}
/* Authoritative phases travel downstream without waiting for an echo of
 * every header, pose and tile. Only the input stream gates simulation. */
static void group_authority(const void *local,unsigned size,void *all){
    if(size>32768)fail("oversized authoritative message");
    unsigned char packet[32772],*out=all;
    if(!group_slot){
        group_announced_mask=group_live_mask;memcpy(packet,&group_announced_mask,4);memcpy(packet+4,local,size);
        for(int i=1;i<group_count;i++)if((group_live_mask&(1u<<i))&&!group_load_control_size[i])if(!group_down_send(group_peers[i],packet,size+4,0))group_drop(i);
    }else{
        group_down_receive(packet,size+4,0);memcpy(&group_announced_mask,packet,4);
        if(!(group_announced_mask&1u)||group_announced_mask>>group_count)fail("invalid authoritative membership");
    }
    for(int i=0;i<group_count;i++)memcpy(out+i*size,packet+4,size);
}
static int group_read_check(unsigned slot,const uint8_t *packet){
    uint32_t checked=load32(packet+4),index=checked%GROUP_INPUT_RING;
    if(!group_checks_valid[index]||memcmp(packet,group_checks[index],16)){
        fprintf(stderr,"[NET STATE] delayed verification failed slot=%u frame=%u received_count=%u received_digest=%08X expected_frame=%u expected_count=%u expected_digest=%08X cached=%u\n",slot,checked,load32(packet+8),load32(packet+12),group_checks[index][1],group_checks[index][2],group_checks[index][3],group_checks_valid[index]);
        fail("character-state divergence");
    }
    group_check_seen[slot]=1;group_check_received[slot]=checked;
    if(group_frame_sent[index]){
        double age=group_clock()-group_frame_sent[index];
        group_peer_ack_age[slot]=group_peer_ack_age[slot]?group_peer_ack_age[slot]+(age-group_peer_ack_age[slot])*.125:age;
    }
    return 1;
}
/* Keep future records for load barriers while applying the freshest available sample. */
static int group_read_record(unsigned slot,uint8_t *packet){
    if(!group_try_io(group_peers[slot],packet,4,0))return 0;
    if(!memcmp(packet,"WUET",4)){if(!group_try_io(group_peers[slot],packet+4,4,0))return 0;if(load32(packet+4)>frame+GROUP_INPUT_RING)fail("invalid end-turn request");group_end_turn_mask|=1u<<slot;return 2;}
    if(!memcmp(packet,"WUST",4)||!memcmp(packet,"WUSC",4)){
        int cadence=!memcmp(packet,"WUSC",4);
        if(!group_try_io(group_peers[slot],packet+4,cadence?16:12,0))return 0;
        if(cadence){
            unsigned timing=load32(packet+16),micros=timing&0x7fffffffu;if(!group_late_input||micros>1000000)fail("invalid client work timing");
            group_peer_waiting[slot]=timing>>31;
            /* A single asset/OS stall is not the client's sustainable rate. */
            unsigned total=group_peer_work_count[slot]++,n=total<9?total+1:9;
            group_peer_work_samples[slot][total%9]=micros/1000000.0;
            double sorted[9];memcpy(sorted,group_peer_work_samples[slot],n*sizeof(double));
            for(unsigned i=1;i<n;i++){double value=sorted[i];unsigned j=i;while(j&&sorted[j-1]>value){sorted[j]=sorted[j-1];j--;}sorted[j]=value;}
            double work=sorted[(n-1)/2];
            group_peer_work[slot]=group_peer_work[slot]?group_peer_work[slot]+(work-group_peer_work[slot])*.125:work;
            memcpy(packet,"WUST",4);
        }
        uint32_t checked=load32(packet+4),index=checked%GROUP_INPUT_RING;
        if(group_terminal_draining&&checked==frame-1&&(!group_checks_valid[index]||group_checks[index][1]!=checked))fprintf(stderr,"[ONLINE LOAD] final partial tick %u has no local completed snapshot\n",checked);
        else group_read_check(slot,packet);return 2;
    }
    if((group_loading_boundary()||group_terminal_draining)&&(!memcmp(packet,"WURL",4)||!memcmp(packet,"WEND",4))){
        unsigned control_size=!memcmp(packet,"WURL",4)?12:8;
        if(!group_try_io(group_peers[slot],packet+4,control_size-4,0))return 0;
        uint32_t target=load32(packet+4);
        if((control_size==12&&load32(packet+8)!=4096)||(target>frame?target-frame:frame-target)>GROUP_INPUT_RING)fail("invalid early combat loading control");
        memcpy(group_load_control[slot],packet,control_size);group_load_control_size[slot]=(unsigned char)control_size;
        fprintf(stderr,"[ONLINE LOAD] player=%u entered terminal control %.4s at frame=%u host-frame=%u\n",slot+1,packet,target,frame);return 3;
    }
    if(memcmp(packet,"WUG2",4))fail("invalid buffered input record");
    if(!group_try_io(group_peers[slot],packet+4,48,0))return 0;
    if(load32(packet+8)!=slot||packet[13]!=20||load32(packet+48)!=hash(packet,48)){fprintf(stderr,"[INPUT RECORD] slot=%u received-slot=%u frame=%u target=%u size=%u checksum=%08X expected=%08X\n",slot,load32(packet+8),frame,load32(packet+4),packet[13],load32(packet+48),hash(packet,48));fail("invalid buffered input frame");}
    uint32_t target=load32(packet+4);
    if((target<frame&&(!group_late_input||frame-target>=GROUP_INPUT_RING))||(target>=frame&&target-frame>=GROUP_INPUT_RING))fail("input outside lookahead window");
    if(group_late_input){
        group_pending_buttons[slot][0]|=packet[14];group_pending_buttons[slot][1]|=packet[15];
        for(unsigned j=2;j<10;j++)if(packet[14+j]>group_pending_buttons[slot][j])group_pending_buttons[slot][j]=packet[14+j];
        if(load32(packet+40)&&load32(packet+44)){memcpy(group_pending_pointer[slot],packet+32,16);group_pending_click[slot]=1;}
    }
    if(!group_latest_valid[slot]||target>=load32(group_latest[slot]+4)){
        memcpy(group_latest[slot],packet,52);group_latest_valid[slot]=1;
    }
    return 1;
}
static int group_read_input(unsigned slot,uint32_t expected,uint8_t *packet){
    if(group_loading_boundary()&&group_load_control_size[slot]){group_neutral(packet,expected);store32(packet+8,slot);store32(packet+48,hash(packet,48));return 1;}
    unsigned index=expected%GROUP_INPUT_RING;
    if(group_prefetched_valid[slot][index]){
        memcpy(packet,group_prefetched[slot][index],52);group_prefetched_valid[slot][index]=0;
        if(load32(packet+4)!=expected)fail("prefetched input frame mismatch");return 1;
    }
    for(;;){int kind=group_read_record(slot,packet);if(!kind)return 0;if(kind==2)continue;if(kind==3){group_neutral(packet,expected);store32(packet+8,slot);store32(packet+48,hash(packet,48));return 1;}
        if(load32(packet+4)!=expected)fail("invalid buffered input frame");return 1;
    }
}
static int group_prefetch(unsigned slot,uint8_t *applied){
    if(group_loading_boundary()&&group_load_control_size[slot]){if(applied){group_neutral(applied,frame);store32(applied+8,slot);store32(applied+48,hash(applied,48));}return 1;}
    for(unsigned n=0;n<GROUP_INPUT_RING;n++){
        u_long available=0;if(ioctlsocket(group_peers[slot],FIONREAD,&available))return 0;
        if(!available){
            /* A closed TCP stream is readable with zero queued bytes. */
            fd_set readable;FD_ZERO(&readable);FD_SET(group_peers[slot],&readable);struct timeval wait={0,0};
            int ready=select(0,&readable,NULL,NULL,&wait);
            if(ready<0)return 0;
            if(ready>0){char next;if(recv(group_peers[slot],&next,1,MSG_PEEK)<=0)return 0;}
        }
        if(available<4)break;uint8_t packet[52];
        if(recv(group_peers[slot],(char *)packet,4,MSG_PEEK)!=4)return 0;
        unsigned size=!memcmp(packet,"WUET",4)?8:!memcmp(packet,"WUSC",4)?20:!memcmp(packet,"WUST",4)?16:(!memcmp(packet,"WURL",4)&&group_loading_boundary())?12:(!memcmp(packet,"WEND",4)&&group_loading_boundary())?8:52;if(available<size)break;
        int kind=group_read_record(slot,packet);if(!kind)return 0;if(kind==2)continue;if(kind==3){if(applied){group_neutral(applied,frame);store32(applied+8,slot);store32(applied+48,hash(applied,48));}return 1;}
        if(group_late_input)continue;
        unsigned index=load32(packet+4)%GROUP_INPUT_RING;
        if(group_prefetched_valid[slot][index])fail("duplicate prefetched input");
        memcpy(group_prefetched[slot][index],packet,52);group_prefetched_valid[slot][index]=1;
    }
    if(group_latest_valid[slot]&&applied){
        memcpy(applied,group_latest[slot],52);
        /* A short press or click must survive two samples arriving together. */
        applied[14]|=group_pending_buttons[slot][0];applied[15]|=group_pending_buttons[slot][1];
        for(unsigned j=2;j<10;j++)if(group_pending_buttons[slot][j]>applied[14+j])applied[14+j]=group_pending_buttons[slot][j];
        if(group_pending_click[slot])memcpy(applied+32,group_pending_pointer[slot],16);
        memset(group_pending_buttons[slot],0,10);group_pending_click[slot]=0;
        store32(applied+4,frame);store32(applied+48,hash(applied,48));
    }
    return 1;
}
/* Flush the bounded lookahead before exchanging a load/quit control message.
 * Checksums stay ordered in the same TCP stream, including the final tick. */
static void group_drain_inputs(void){
    if(group_slot)return;
    if(group_late_input)group_terminal_draining=1;
    for(unsigned i=1;i<(unsigned)group_count;i++)if(group_live_mask&(1u<<i)){
        if(group_load_control_size[i])continue;
        uint8_t packet[52];
        if(group_loading_boundary()||group_late_input){
            /* A peer can stop sampling input inside a result tick. Drain by
             * record tags, not by the host's assumed number of final samples. */
            for(unsigned records=0;!group_load_control_size[i];records++){
                if(records>GROUP_INPUT_RING*3)fail("excessive terminal loading records");
                int kind=group_read_record(i,packet);if(!kind){group_drop(i);break;}
                if(kind==1){uint32_t f=load32(packet+4);if((f>frame&&f-frame>GROUP_INPUT_RING+group_input_delay)||(f<frame&&frame-f>GROUP_INPUT_RING))fail("invalid terminal buffered frame");}
            }
            continue;
        }
        for(unsigned ahead=0;ahead<group_input_delay;ahead++)if(!group_read_input(i,frame+ahead,packet)){group_drop(i);break;}
        /* XLaunch can occur inside the final tick, before that peer emits its
         * state checksum. Read the tagged record first: never read a 12-byte
         * WURL header as a 16-byte WUST and wait forever for four more bytes. */
        while(group_live_mask&(1u<<i)){
            if(!group_try_io(group_peers[i],packet,4,0)){group_drop(i);break;}
            if(!memcmp(packet,"WUST",4)){
                if(!group_try_io(group_peers[i],packet+4,12,0)){group_drop(i);break;}
                uint32_t checked=load32(packet+4),index=checked%GROUP_INPUT_RING;
                if(group_checks_valid[index]&&group_checks[index][1]==checked)group_read_check(i,packet);
                else if(checked!=frame-1)fail("invalid final verification frame");
                else fprintf(stderr,"[ONLINE LOAD] final partial-tick check frame=%u has no completed local snapshot\n",checked);
                continue;
            }
            unsigned size=!memcmp(packet,"WURL",4)?12:!memcmp(packet,"WEND",4)?8:0;
            if(!size)fail("invalid loading control record");
            if(!group_try_io(group_peers[i],packet+4,size-4,0)){group_drop(i);break;}
            memcpy(group_load_control[i],packet,size);group_load_control_size[i]=(unsigned char)size;break;
        }
    }
}
static void group_neutral(uint8_t *packet,uint32_t target){
    memset(packet,0,52);memcpy(packet,"WUG2",4);store32(packet+4,target);store32(packet+8,group_slot);packet[13]=20;store32(packet+48,hash(packet,48));
}
static double group_clock(void){LARGE_INTEGER now,freq;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&freq);return (double)now.QuadPart/(double)freq.QuadPart;}
/* Count queued frame starts, rather than treating a few bytes from one
 * partially delivered frame as a backlog. Keep two starts in reserve before
 * speeding playback up; otherwise catch-up immediately consumes the cushion
 * needed to absorb normal Steam/Wi-Fi packet batching. */
static unsigned group_queued_frame_starts(void){
    static unsigned char peek[262144];u_long available=0;
    if(ioctlsocket(peer,FIONREAD,&available)||!available)return 0;
    unsigned limit=available<sizeof peek?available:sizeof peek;
    int n=recv(peer,(char *)peek,limit,MSG_PEEK);if(n<=0)return 0;
    unsigned starts=0;
    for(unsigned at=0;at+12<=(unsigned)n;){
        uint32_t magic=load32(peek+at),size=load32(peek+at+4),kind=load32(peek+at+8);
        if(magic!=0x4E445557||size>65540)break;
        if(kind==0x32475557)starts++;
        if(size+12>(unsigned)n-at)break;at+=size+12;
    }
    return starts;
}
static void group_pace(void){
    const char *mode=getenv("WRATH_NET_LAB_INPUT");if(!(mode&&!strcmp(mode,"live"))&&!getenv("WRATH_NET_TEST_PACE"))return;
    double begin=group_slot&&group_ready&&group_late_input?group_clock():0;
    double period=1.0/60.0,work=0,excess=0;
    if(!group_slot&&group_late_input&&!getenv("WRATH_NET_LEGACY_PACING")){
        for(unsigned i=1;i<(unsigned)group_count;i++)if(group_live_mask&(1u<<i)){
            if(group_load_control_size[i])continue;
            if(group_peer_work[i]>work)work=group_peer_work[i];
            double queued=group_peer_ack_age[i]-group_pacing_rtt_ms/1000.0-group_peer_work[i]-.020;
            if(!group_peer_waiting[i]&&queued>excess)excess=queued;
        }
        /* Adjust production, never the network flight window. A modest drain
         * clears an existing render backlog; normal pacing retains headroom. */
        period=work*(excess>.030?1.10:.995);if(period<1.0/60.0)period=1.0/60.0;
        if(!group_pacing_report_period||(fabs(period-group_pacing_report_period)>.002&&frame-group_pacing_report_frame>=60)){
            fprintf(stderr,"[ONLINE PACING] client-work=%.1f ms period=%.1f ms backlog=%.1f ms flight=%u frames\n",work*1000,period*1000,excess*1000,group_input_delay);
            group_pacing_report_period=period;group_pacing_report_frame=frame;
        }
    }
    double now=group_clock();
    /* TCP can deliver several host frames together. Unbounded catch-up made
     * the client alternate long waits with near-zero camera frame intervals.
     * Use the 60-Hz ceiling, allowing a bounded 10% catch-up when queued.
     * Count this wait as pacing, not client rendering work in feedback. */
    if(group_slot&&group_late_input){
        u_long available=0;int queued=!ioctlsocket(peer,FIONREAD,&available)&&available;
        if(getenv("WRATH_TEST_CLIENT_BURST_PACING")){
            if(queued){group_next_tick=now;if(begin)group_io_seconds+=group_clock()-begin;return;}
        }else{
            /* Use the presentation ceiling, not the shared elapsed timestep.
             * That timestep includes ACK waits; feeding it back here would
             * slow the host, lengthen the next timestep and slow both again. */
            int reserve=!getenv("WRATH_TEST_NO_PLAYOUT_RESERVE");
            period=((reserve?group_queued_frame_starts()>2:queued)?.90:1.0)/60.0;
            /* Count simulation/rendering toward the frame budget. Starting
             * at verification added a full delay AFTER that work, slowing
             * every client and therefore the host. The mark is taken after
             * input/timing receipt, so a blocked receive cannot leave an old
             * deadline that permits an unbounded burst of catch-up frames. */
            group_next_tick=group_frame_begin?group_frame_begin+period:now;
            if(reserve&&!group_frame_begin)group_next_tick+=2.0/60.0;
        }
    }
    if(group_next_tick<now-.05)group_next_tick=now;
    while((now=group_clock())<group_next_tick){double ms=(group_next_tick-now)*1000.0;Sleep(ms>1?(DWORD)ms:0);}
    group_next_tick+=period;
    if(begin)group_io_seconds+=group_clock()-begin;
}
/* Called only by the native combat-intro skip queries. Streams are Xbox
 * controller IDs, not lobby seats; use the agreed primary roster, not local
 * focus or host ownership. Unknown roster and AI fighters grant no skip. */
int wrath_netlab_combat_intro_stream_allowed(unsigned stream){
    if(!group_ready)return 1;
    if(stream>=4||!group_primary_valid||!(group_game_mask&(1u<<(stream^2u))))return 0;
    for(unsigned i=0;i<2;i++)if(group_primary_identity[i][1]==stream)return 1;
    return 0;
}
unsigned wrath_netlab_live_players(void){return group_ready?group_game_mask:0;}
static void group_loading_notice(const char *message){
    const char *parent=getenv("RECOMP_WINDOW_PARENT");if(!parent)return;
    COPYDATASTRUCT data={0x57554E4F,(DWORD)strlen(message)+1,(void *)message};DWORD_PTR result;
    SendMessageTimeoutA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_COPYDATA,0,(LPARAM)&data,SMTO_ABORTIFHUNG,1000,&result);
}
static int group_initialize(void){
    group_loading_notice("Loading online match: waiting for PCs (up to 60 seconds)");
    WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data))fail("Winsock startup");
    group_count=atoi(getenv("WRATH_NET_PLAYERS"));const char *slot=getenv("WRATH_NET_SLOT");group_slot=slot?atoi(slot):0;
    if(group_count<2||group_count>4||group_slot<0||group_slot>=group_count||(!role&&group_slot)|| (role&&!group_slot))fail("invalid online player slot");
    const char *token=getenv("WRATH_NET_LAB_TOKEN"),*build=getenv("WRATH_NET_LAB_BUILD"),*port=getenv("WRATH_NET_LAB_PORT"),*address_text=getenv("WRATH_NET_LAB_ADDRESS");
    if(!token||strlen(token)!=32||!build||strlen(build)!=64||!port||atoi(port)<1024||atoi(port)>65535)fail("invalid group session identity");
    random_seed=hash((const uint8_t *)token,32);
    const char *bots=getenv("WRATH_NET_BOTS");unsigned botmask=bots?(unsigned)strtoul(bots,NULL,10):0;
    group_live_mask=((1u<<group_count)-1u)&~botmask;group_live_mask|=1;group_game_mask=group_announced_mask=group_live_mask;
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_port=htons((u_short)atoi(port));address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(address_text&&*address_text){if(!group_slot)address.sin_addr.s_addr=htonl(INADDR_ANY);else if(InetPtonA(AF_INET,address_text,&address.sin_addr)!=1)fail("invalid host IPv4 address");}
    unsigned char hello[116]={0};memcpy(hello,"WUGROUP3",8);memcpy(hello+8,token,32);memcpy(hello+40,build,64);store32(hello+104,group_count);store32(hello+108,group_slot);store32(hello+112,3);
    if(!group_slot){
        SOCKET listener=wrath_online_socket();BOOL exclusive=TRUE;
        if(listener==INVALID_SOCKET)fail("group listener socket");
        if(setsockopt(listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char *)&exclusive,sizeof exclusive)||bind(listener,(struct sockaddr *)&address,sizeof address)||listen(listener,3)){
            int error=WSAGetLastError();fprintf(stderr,"[ONLINE SOCKET] listener setup port=%u slot=%d error=%d\n",(unsigned)ntohs(address.sin_port),group_slot,error);closesocket(listener);WSASetLastError(error);fail("group bind/listen");
        }
        unsigned connected=1;DWORD grace=60000;const char *test_grace=getenv("WRATH_NET_STARTUP_GRACE_MS");if(test_grace)grace=(DWORD)strtoul(test_grace,NULL,10);
        if(grace<1000||grace>300000)grace=60000;DWORD deadline=GetTickCount()+grace;
        while((connected&group_live_mask)!=group_live_mask){
            LONG remaining=(LONG)(deadline-GetTickCount());if(remaining<=0)break;
            fd_set set;FD_ZERO(&set);FD_SET(listener,&set);struct timeval wait={remaining/1000,(remaining%1000)*1000};int selected=select(0,&set,NULL,NULL,&wait);
            if(selected<0)fail("group startup select");if(!selected)break;
            SOCKET socket=wrath_online_accept(listener);if(socket==INVALID_SOCKET)continue;DWORD timeout=10000;BOOL nodelay=TRUE;setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(char *)&timeout,sizeof timeout);setsockopt(socket,SOL_SOCKET,SO_SNDTIMEO,(char *)&timeout,sizeof timeout);setsockopt(socket,IPPROTO_TCP,TCP_NODELAY,(char *)&nodelay,sizeof nodelay);
            unsigned char other[116];if(!group_try_io(socket,other,116,0)){closesocket(socket);continue;}unsigned assigned=load32(other+108);
            if(memcmp(hello,other,108)||load32(other+112)!=3||assigned<1||assigned>=(unsigned)group_count||!(group_live_mask&(1u<<assigned))||group_peers[assigned]!=INVALID_SOCKET){closesocket(socket);fail("group identity/slot mismatch");}
            group_peers[assigned]=socket;if(!group_try_io(socket,hello,116,1)){group_drop(assigned);continue;}connected|=1u<<assigned;
        }
        for(unsigned i=1;i<(unsigned)group_count;i++)if((group_live_mask&(1u<<i))&&!(connected&(1u<<i)))group_drop(i);
        closesocket(listener);peer=0;for(int i=1;i<group_count;i++)if(group_live_mask&(1u<<i)){peer=group_peers[i];break;}
    }else{
        DWORD start=GetTickCount(),retry_start=0;
        unsigned char other[116];
        do{
            peer=wrath_online_outbound_socket((unsigned)atoi(port),(unsigned)atoi(port));
            if(peer!=INVALID_SOCKET&&!connect(peer,(struct sockaddr *)&address,sizeof address)){
                DWORD timeout=300000;BOOL nodelay=TRUE;
                setsockopt(peer,SOL_SOCKET,SO_RCVTIMEO,(char *)&timeout,sizeof timeout);
                setsockopt(peer,SOL_SOCKET,SO_SNDTIMEO,(char *)&timeout,sizeof timeout);
                setsockopt(peer,IPPROTO_TCP,TCP_NODELAY,(char *)&nodelay,sizeof nodelay);
                if(group_try_io(peer,hello,116,1)&&group_try_io(peer,other,116,0)){
                    if(memcmp(hello,other,108)||load32(other+108)||load32(other+112)!=3)fail("group host identity mismatch");
                    break;
                }
                if(!retry_start)retry_start=GetTickCount();
                fprintf(stderr,"[ONLINE LOAD] retrying interrupted startup connection slot=%d\n",group_slot);
            }
            if(peer!=INVALID_SOCKET)closesocket(peer);
            peer=INVALID_SOCKET;Sleep(100);
        }while(GetTickCount()-start<60000&&(!retry_start||GetTickCount()-retry_start<5000));
        if(peer==INVALID_SOCKET)fail("group host connection timeout");
    }
    /* Early arrivals wait for every replacement worker to finish loading.
     * Do not start the short gameplay timeout while another PC is still loading. */
    if(!group_slot){for(int i=1;i<group_count;i++)if(group_live_mask&(1u<<i)){
        if(!group_try_io(group_peers[i],"WUREADY4",8,1)||!group_try_io(group_peers[i],&group_live_mask,4,1))group_drop(i);
    }}else{char ready[8];group_io(peer,ready,8,0);if(memcmp(ready,"WUREADY4",8))fail("invalid startup barrier");group_io(peer,&group_live_mask,4,0);if(!(group_live_mask&1)||group_live_mask>>group_count||!(group_live_mask&(1u<<group_slot)))fail("invalid startup membership");}
    group_game_mask=group_announced_mask=group_live_mask;
    group_loading_notice("Online match ready");
    {char bots_text[16];snprintf(bots_text,sizeof bots_text,"%u",((1u<<group_count)-1u)&~group_live_mask);_putenv_s("WRATH_NET_BOTS",bots_text);}
    /* Measure the slowest peer, then agree on a small bounded input lead.
     * Buffering inputs preserves lockstep while allowing packets to overlap RTT. */
    unsigned worst_rtt=0;group_input_delay=3;
    if(!group_slot){
        for(unsigned i=1;i<(unsigned)group_count;i++)if(group_live_mask&(1u<<i)){
            unsigned samples[3],received=0;
            for(unsigned sample=0;sample<3;sample++){
                uint8_t ping[8]={'W','U','P','I','N','G','3',0},echo[8];ULONGLONG start=GetTickCount64();
                if(!group_try_io(group_peers[i],ping,8,1)||!group_try_io(group_peers[i],echo,8,0)){group_drop(i);break;}
                if(memcmp(ping,echo,8))fail("invalid latency probe");samples[received++]=(unsigned)(GetTickCount64()-start);
            }
            if(received==3){
                for(unsigned a=0;a<3;a++)for(unsigned b=a+1;b<3;b++)if(samples[b]<samples[a]){unsigned t=samples[a];samples[a]=samples[b];samples[b]=t;}
                /* A single post-load scheduling/relay stall must not set the
                 * whole session's pacing baseline. Retain the slowest peer's
                 * median; a genuinely slow route still has three slow probes. */
                unsigned measured=samples[1];
                fprintf(stderr,"[ONLINE NETWORK] slot=%u probes=%u,%u,%u ms median=%u ms\n",i,samples[0],samples[1],samples[2],measured);
                if(measured>worst_rtt)worst_rtt=measured;
            }
        }
        group_input_delay=(worst_rtt*60+999)/1000+3;if(group_input_delay>24)group_input_delay=24;
        uint32_t config[2]={group_input_delay,worst_rtt};
        for(unsigned i=1;i<(unsigned)group_count;i++)if(group_live_mask&(1u<<i))if(!group_try_io(group_peers[i],config,8,1))group_drop(i);
    }else{
        for(unsigned sample=0;sample<3;sample++){uint8_t ping[8];group_io(peer,ping,8,0);if(memcmp(ping,"WUPING3",8))fail("invalid latency probe");
            if(!sample&&getenv("WRATH_TEST_STARTUP_PROBE_STALL_MS")){unsigned ms=(unsigned)atoi(getenv("WRATH_TEST_STARTUP_PROBE_STALL_MS"));if(ms<=2000)Sleep(ms);}
            group_io(peer,ping,8,1);}
        uint32_t config[2];group_io(peer,config,8,0);group_input_delay=config[0];worst_rtt=config[1];
        if(group_input_delay<3||group_input_delay>24)fail("invalid input buffer length");
    }
    group_pacing_rtt_ms=worst_rtt;group_io_seconds=group_work_mark=group_work_io_mark=group_frame_begin=group_present_mark=0;
    memset(group_peer_work,0,sizeof group_peer_work);memset(group_peer_ack_age,0,sizeof group_peer_ack_age);memset(group_frame_sent,0,sizeof group_frame_sent);
    memset(group_peer_work_samples,0,sizeof group_peer_work_samples);memset(group_peer_work_count,0,sizeof group_peer_work_count);memset(group_peer_waiting,0,sizeof group_peer_waiting);
    group_pacing_report_period=0;group_pacing_report_frame=0;group_ack_wait_report_frame=0;
    group_client_report_mark=group_clock();group_client_report_work=group_client_report_wait=0;group_client_report_frames=0;
    memset(group_load_control_size,0,sizeof group_load_control_size);
    group_session_first_frame=frame;group_pause_host_menu=group_pause_host_controls=1;group_end_turn_mask=0;group_primary_valid=0;group_pause_active=0;group_pause_recovery=0;group_combat_pause_owner=group_combat_start_previous=group_combat_start_pressed=0;group_terminal_draining=0;group_auxiliary_skew_start=0;group_fighter_remapped=0;
    group_combat_terminal=0;group_board_active=0;group_terminal_count=0;group_terminal_digest=2166136261u;
    memset(group_pending_buttons,0,sizeof group_pending_buttons);memset(group_pending_click,0,sizeof group_pending_click);
    memset(group_prefetched_valid,0,sizeof group_prefetched_valid);memset(group_latest_valid,0,sizeof group_latest_valid);memset(group_check_seen,0,sizeof group_check_seen);
    {const char *mode=getenv("WRATH_NET_LAB_INPUT");group_late_input=mode&&!strcmp(mode,"live")&&!getenv("WRATH_NET_LEGACY_BUFFERED_INPUT");}
    memset(group_checks_valid,0,sizeof group_checks_valid);group_has_check=0;group_input_phase=0;group_next_tick=group_clock();
    for(unsigned ahead=0;ahead<group_input_delay;ahead++){
        uint8_t packet[52];group_neutral(packet,frame+ahead);
        if(group_slot)group_io(peer,packet,52,1);else memcpy(group_local_inputs[(frame+ahead)%GROUP_INPUT_RING],packet,52);
    }
    fprintf(stderr,"[ONLINE NETWORK] slowest RTT=%u ms; input buffer=%u frames; live tick limit=60\n",worst_rtt,group_input_delay);
    DWORD gameplay_timeout=GROUP_GAMEPLAY_TIMEOUT_MS;if(!group_slot){for(int i=1;i<group_count;i++)if(group_live_mask&(1u<<i)){setsockopt(group_peers[i],SOL_SOCKET,SO_RCVTIMEO,(char *)&gameplay_timeout,4);setsockopt(group_peers[i],SOL_SOCKET,SO_SNDTIMEO,(char *)&gameplay_timeout,4);}}else{/* Allow the host to time out up to three silent guests before replying. */ DWORD host_wait=4u*GROUP_GAMEPLAY_TIMEOUT_MS;setsockopt(peer,SOL_SOCKET,SO_RCVTIMEO,(char *)&host_wait,4);setsockopt(peer,SOL_SOCKET,SO_SNDTIMEO,(char *)&host_wait,4);}
    for(int i=0;i<4;i++)inputs[i][1]=20;group_ready=1;usb_gamepad_report_provider(report);
    const char *path=getenv("WRATH_NET_LAB_TRACE");if(path){trace=fopen(path,"w");if(trace)fputs("frame,input_hash\n",trace);}
    fprintf(stderr,"[NET LAB] session verified; slot=%d players=%d; shared elapsed step (60-Hz target)\n",group_slot,group_count);fflush(stderr);return 1;
}
unsigned wrath_netlab_pause_request(unsigned request){
    if(!group_slot&&(request&0x400))request=0x507; /* Open board UI and pause on the same frame. */
    uint32_t all[4];group_authority(&request,4,all);request=all[0];if(request&~0x70Fu)fail("invalid pause request");
    if(request&0x100){if(group_pause_active&&!(request&1))group_pause_recovery=frame+1;group_pause_active=(request&1)!=0;}
    return request;
}
unsigned wrath_netlab_settings_flags(unsigned flags){
    uint32_t all[4];group_authority(&flags,sizeof flags,all);
    if(all[0]&~15u)fail("invalid pause settings flags");
    return all[0];
}
static void group_step(void){
    if(!group_slot)group_flush_output();group_batch_output=0;
    /* Keep enough completed frames in flight for the negotiated 60-Hz
     * network budget. Do not shrink this window using elapsed tick time:
     * that includes waiting for network data/ACKs. Shrinking on those waits
     * starves the pipeline, makes the next tick slower, then shrinks again.
     * The storage ring remains a capacity, not a 64-frame display queue. */
    unsigned lead_limit=group_input_delay;
    /* A higher-latency route can jitter after the startup probes. Give
     * verification a small reserve without changing input scheduling. */
    if(group_pacing_rtt_ms>=50)lead_limit+=3;
    if(group_late_input&&group_pacing_rtt_ms>=50){
        /* The input scheduling cap is not the confirmation flight budget.
         * At 828 ms RTT, 27 outstanding frames throttle even an idle client
         * to roughly 30 Hz. Cover the negotiated RTT at 60 Hz, retaining
         * spare slots so state validation never overwrites a pending frame. */
        unsigned confirmation_frames=(group_pacing_rtt_ms*60u+999u)/1000u+6u;
        if(confirmation_frames>lead_limit)lead_limit=confirmation_frames;
        if(lead_limit>GROUP_INPUT_RING-4u)lead_limit=GROUP_INPUT_RING-4u;
    }
    if(!group_slot&&group_late_input&&group_has_check&&frame-group_session_first_frame>=lead_limit){
        for(unsigned i=1;i<(unsigned)group_count;i++)if(group_live_mask&(1u<<i)){
            ULONGLONG wait_start=GetTickCount64(),deadline=wait_start+GROUP_GAMEPLAY_TIMEOUT_MS;
            while((!group_check_seen[i]||frame-group_check_received[i]>=lead_limit)&&!group_load_control_size[i]){
                if(!group_prefetch(i,NULL)){group_drop(i);break;}
                if(GetTickCount64()>=deadline){group_drop(i);break;}Sleep(1);
            }
            unsigned wait_ms=(unsigned)(GetTickCount64()-wait_start);
            if(wait_ms>=8&&(!group_ack_wait_report_frame||frame-group_ack_wait_report_frame>=60)){
                fprintf(stderr,"[ONLINE PACING] confirmation wait=%u ms slot=%u frame=%u limit=%u frames\n",
                    wait_ms,i,frame,lead_limit);
                group_ack_wait_report_frame=frame;
            }
        }
    }
    group_pace();if(!group_slot)group_frame_sent[frame%GROUP_INPUT_RING]=group_clock();uint32_t sample_frame=frame+group_input_delay;
    uint8_t packet[52]={0},all[4][52]={{0}};memcpy(packet,"WUG2",4);store32(packet+4,sample_frame);store32(packet+8,group_slot);packet[13]=20;
    const char *mode=getenv("WRATH_NET_LAB_INPUT");
    if(mode&&!strcmp(mode,"live")){if(usb_gamepad_local_report(0,packet+12,20)!=20)fail("local input sampling");}
    else if(sample_frame>=120&&sample_frame<1080){int16_t axis=(int16_t)((group_slot+1)*3000);memcpy(packet+24,&axis,2);if(sample_frame%30<6)packet[16+group_slot]=255;}
    if(pointer_source){float x=0,y=0;uint32_t serial=0;if(pointer_source(&x,&y,&serial)){memcpy(packet+32,&x,4);memcpy(packet+36,&y,4);store32(packet+40,serial!=pointer_seen);store32(packet+44,1);pointer_seen=serial;}}
    store32(packet+48,hash(packet,48));
    if(getenv("RECOMP_NET_DETAIL_TRACE")&&(packet[14]&0x10))fprintf(stderr,"[NET INPUT] slot=%d sampled host/guest Start target=%u\n",group_slot,sample_frame);
    uint8_t applied[52];
    if(group_slot)group_io(peer,packet,52,1);
    else{memcpy(group_local_inputs[sample_frame%GROUP_INPUT_RING],packet,52);memcpy(applied,group_late_input?packet:group_local_inputs[frame%GROUP_INPUT_RING],52);if(group_late_input){store32(applied+4,frame);store32(applied+48,hash(applied,48));}}
    group_input_phase=1;group_collect(group_slot?packet:applied,52,all);group_input_phase=0;
    if(getenv("RECOMP_NET_DETAIL_TRACE")&&(all[0][14]&0x10))fprintf(stderr,"[NET INPUT] slot=%d applied host Start frame=%u\n",group_slot,frame);
    group_game_mask=group_announced_mask;char bots_text[16];snprintf(bots_text,sizeof bots_text,"%u",((1u<<group_count)-1u)&~group_game_mask);_putenv_s("WRATH_NET_BOTS",bots_text);
    for(int i=0;i<group_count;i++)if(!(group_game_mask&(1u<<i))){memset(all[i],0,52);memcpy(all[i],"WUG2",4);store32(all[i]+4,frame);store32(all[i]+8,i);all[i][13]=20;store32(all[i]+48,hash(all[i],48));}
    for(int i=0;i<group_count;i++)if(memcmp(all[i],"WUG2",4)||load32(all[i]+4)!=frame||load32(all[i]+8)!=(unsigned)i||all[i][13]!=20||load32(all[i]+48)!=hash(all[i],48))fail("invalid group input frame");
    /* Board: current human only. Combat: the two primary fighters, intersected
     * with connected humans. Native combat streams map to seats with XOR 2. */
    {extern int wrath_online_is_paused(void);extern unsigned wrath_online_pause_input_owner(void);
     int paused=wrath_online_is_paused();unsigned owner=wrath_online_pause_input_owner(),allowed=0;
     int combat=owner>4;
     if(!combat){if(owner<4)allowed=1u<<owner;}
     else if(group_primary_valid)for(unsigned j=0;j<2;j++)if(group_primary_identity[j][1]<4)allowed|=1u<<(group_primary_identity[j][1]^2u);
     allowed&=group_game_mask;
     if(combat&&group_combat_terminal&&!paused)allowed=0; /* Result teardown cannot open another pause. */
     if(getenv("WRATH_TEST_COMBAT_PAUSE_TRACE")){unsigned starts=0;for(unsigned i=0;i<(unsigned)group_count;i++)if(all[i][14]&0x10)starts|=1u<<i;if(starts)fprintf(stderr,"[PAUSE INPUT TEST] frame=%u owner=%u allowed=%X starts=%X primary=%u streams=%u,%u\n",frame,owner,allowed,starts,group_primary_valid,group_primary_identity[0][1],group_primary_identity[1][1]);}

     if(combat&&!paused)for(unsigned i=0;i<(unsigned)group_count;i++)if((allowed&(1u<<i))&&(all[i][14]&0x10)){group_combat_pause_owner=i;break;}
     if(combat)owner=group_combat_pause_owner;
     if(!paused){
        /* Menu visibility belongs to the opener for the entire pause. The
         * current authorized sender may change in combat without changing it. */
        group_pause_host_menu=group_pause_host_controls=owner==0;
     }
     else{ /* All replicas use the same navigation permissions for the sender. */
        for(unsigned i=0;i<(unsigned)group_count;i++)if(allowed&(1u<<i)){
            int active=load32(all[i]+40)!=0&&load32(all[i]+44)!=0;
            for(unsigned j=14;j<24;j++)active|=all[i][j]!=0;
            for(unsigned j=24;j<32;j+=2){int16_t axis;memcpy(&axis,all[i]+j,2);active|=abs(axis)>12000;}
            if(active){group_pause_host_controls=i==0;break;}
        }
     }
     if(owner>=4||!(allowed&(1u<<owner))){owner=0;while(owner<4&&!(allowed&(1u<<owner)))owner++;}
     for(int i=0;i<group_count;i++){
        if(!(allowed&(1u<<i))||(combat&&!paused&&(unsigned)i!=owner))all[i][14]&=(uint8_t)~0x10u;
        if(paused&&!(allowed&(1u<<i))){memset(all[i]+12,0,20);all[i][13]=20;store32(all[i]+40,0);store32(all[i]+44,0);}
     }
     {unsigned starts=0;if(combat)for(unsigned i=0;i<(unsigned)group_count;i++)if(all[i][14]&0x10)starts|=1u<<i;
      group_combat_start_pressed=(starts&~group_combat_start_previous)&allowed;group_combat_start_previous=starts;}
     /* Start is handled by the authorized native pause callback. Do not also
      * let a held Start act as Accept on the menu it just opened. */
     if(combat)for(unsigned i=0;i<(unsigned)group_count;i++)all[i][14]&=(uint8_t)~0x10u;
     if(combat&&paused&&owner<4){
        /* Retail menus read the controller that opened them. Route either
         * participant's menu input there, never any spectator's input. */
        uint8_t merged[20]={0};merged[1]=20;
        for(unsigned i=0;i<(unsigned)group_count;i++)if(allowed&(1u<<i)){
            for(unsigned j=2;j<4;j++)merged[j]|=all[i][12+j];
            for(unsigned j=4;j<12;j++)if(all[i][12+j]>merged[j])merged[j]=all[i][12+j];
            for(unsigned j=12;j<20;j+=2){int16_t x,y;memcpy(&x,all[i]+12+j,2);memcpy(&y,merged+j,2);if(abs(x)>abs(y))memcpy(merged+j,&x,2);}
        }
        for(unsigned i=0;i<(unsigned)group_count;i++)if(allowed&(1u<<i)){memset(all[i]+12,0,20);all[i][13]=20;}
        memcpy(all[owner]+12,merged,20);
     }
     if(paused){pointer_owner=owner<4?(int)owner:0;if(owner>=4||!load32(all[owner]+44))pointer_valid=0;}
    }
    for(int i=0;i<group_count;i++)if(load32(all[i]+40)&&load32(all[i]+44)){pointer_owner=i;break;}
    float x,y;memcpy(&x,all[pointer_owner]+32,4);memcpy(&y,all[pointer_owner]+36,4);if(!isfinite(x)||!isfinite(y)||fabsf(x)>100000||fabsf(y)>100000)fail("invalid menu pointer");
    if(load32(all[pointer_owner]+44)){if(!pointer_valid||x!=pointer_x||y!=pointer_y||load32(all[pointer_owner]+40))pointer_serial++;pointer_valid=1;pointer_x=x;pointer_y=y;}
    AcquireSRWLockExclusive(&inputs_lock);for(int i=0;i<group_count;i++)memcpy(inputs[i],all[i]+12,20);uint32_t digest=hash(&inputs[0][0],80);ReleaseSRWLockExclusive(&inputs_lock);
    {extern void wrath_online_pause_frame(void),wrath_online_pause_settings_frame(void),wrath_online_pause_ui_frame(void);wrath_online_pause_frame();wrath_online_pause_settings_frame();wrath_online_pause_ui_frame();}
    if(group_membership_callback)group_membership_callback(group_game_mask);
    /* Fixed 1/60 per rendered frame made a 30-FPS peer run at half speed.
     * Share the host's elapsed interval after input waits, so every replica
     * advances by the same bounded amount, including under network pressure. */
    uint32_t timing[3]={0x4D495457,frame,0},times[4][3];float delta=1.0f/60.0f;
    if(!group_slot){
        double now=group_clock(),elapsed=group_previous_tick?now-group_previous_tick:1.0/60.0;
        group_previous_tick=now;
        if(mode&&!strcmp(mode,"live")){if(elapsed<1.0/60.0)elapsed=1.0/60.0;if(elapsed>1.0/15.0)elapsed=1.0/15.0;delta=(float)elapsed;}
        memcpy(timing+2,&delta,4);
    }
    group_authority(timing,sizeof timing,times);
    if(times[0][0]!=timing[0]||times[0][1]!=frame)fail("timing phase mismatch");
    memcpy(&delta,times[0]+2,4);
    if(!isfinite(delta)||delta<.016f||delta>.067f)fail("invalid shared frame interval");
    online_frame_delta=delta==1.0f/60.0f?1.0/60.0:(double)delta;
    if(group_slot&&group_late_input)group_frame_begin=group_clock();
    group_batch_output=!group_slot&&group_late_input&&!getenv("WRATH_TEST_UNBATCHED_STATE");
    if(trace){fprintf(trace,"%u,%08X\n",frame,digest);fflush(trace);}frame++;
}
static unsigned group_visual_match[64];
int wrath_netlab_fighter_host_index(unsigned local){return local<64&&!group_pause_active&&group_visual_match[local]<64?(int)group_visual_match[local]:-1;}
static int group_reconcile(uint32_t count,uint32_t *states){
    for(unsigned i=0;i<64;i++)group_visual_match[i]=64;
    if(count>64)fail("invalid fighter count");uint32_t header[3]={0x53505557,frame,count},headers[4][3];group_authority(header,12,headers);
    uint32_t host_count=headers[0][2];
    if(headers[0][0]!=header[0]||headers[0][1]!=frame||host_count>64){
        fprintf(stderr,"[FIGHTER PHASE] local-slot=%d local-frame=%u local-count=%u host-magic=%08X host-frame=%u host-count=%u terminal=%d\n",group_slot,frame,count,headers[0][0],headers[0][1],host_count,group_combat_terminal);
        fail("fighter snapshot count/frame mismatch");
    }
    uint32_t all[4][64*39];unsigned bytes=host_count*39*4;
    group_authority(states,bytes,all);uint32_t *host=&all[0][0];
    if(!group_primary_valid&&!group_pause_active&&host_count>=2){
        /* The arena's initial pair also identifies AI-controlled fighters;
         * input stream -1 alone cannot distinguish them from summoned NPCs. */
        unsigned selected=0;
        for(unsigned i=0;i<host_count&&selected<2;i++)if(host[i*39+2]<4){group_primary_identity[selected][0]=host[i*39];group_primary_identity[selected++][1]=host[i*39+2];}
        if(selected!=2)for(unsigned i=0;i<2;i++){group_primary_identity[i][0]=host[i*39];group_primary_identity[i][1]=host[i*39+2];}
        group_primary_valid=1;
    }
    unsigned primary=0;int defeated=0;
    group_terminal_count=host_count;group_terminal_digest=2166136261u;
    for(uint32_t i=0;i<host_count;i++){
        uint32_t *h=host+i*39;
        for(unsigned j=1;j<39;j++)if(j!=2){float value;memcpy(&value,h+j,4);if(!isfinite(value)||fabsf(value)>1000000)fail("invalid authoritative fighter state");}
        int is_primary=0;for(unsigned j=0;j<2;j++)if(h[0]==group_primary_identity[j][0]&&h[2]==group_primary_identity[j][1])is_primary=1;
        if(group_primary_valid&&is_primary){float health;memcpy(&health,h+1,4);primary++;defeated|=health<=0;}
        uint32_t values[6]={h[0],h[1],h[12],h[13],h[14],h[2]};
        for(unsigned j=0;j<6;j++)for(unsigned b=0;b<4;b++)group_terminal_digest=(group_terminal_digest^((values[j]>>(b*8))&255))*16777619u;
    }
    if(primary>=2&&defeated&&!group_combat_terminal){group_combat_terminal=1;fprintf(stderr,"[ONLINE COMBAT] authoritative defeat at frame %u; result teardown may retire actors\n",frame);}
    /* Native result fades remove world actors asynchronously. Consume the
     * host's complete packet even after this PC has retired that world; never
     * apply it to released actors or relax active-combat identity checks. */
    if(host_count!=count&&group_combat_terminal){
        if(getenv("RECOMP_FIGHTER_LIFECYCLE_TRACE"))fprintf(stderr,"[FIGHTER TEARDOWN] frame=%u local=%u host=%u\n",frame,count,host_count);
        return 0;
    }
    /* Summoned helpers register/retire through native asynchronous work.
     * Match present actors by identity instead of shifting the main fighters
     * when a helper is inserted at the front of the world's tick list. */
    unsigned used[64]={0},matched[64],local_primary=0,skew=host_count!=count;
    group_fighter_remapped=skew;
    for(unsigned i=0;i<count;i++){
        matched[i]=64;
        int is_primary=0;for(unsigned j=0;j<2;j++)if(states[i*39]==group_primary_identity[j][0]&&states[i*39+2]==group_primary_identity[j][1])is_primary=1;
        local_primary+=is_primary;
        /* Identical summoned creatures can enter the native tick list in a
         * different order. Pair their nearest corrected bodies, not list slots. */
        double best=1e300;
        for(unsigned j=0;j<host_count;j++)if(!used[j]&&states[i*39]==host[j*39]&&states[i*39+2]==host[j*39+2]){
            double distance=0;for(unsigned axis=12;axis<15;axis++){float a,b;memcpy(&a,states+i*39+axis,4);memcpy(&b,host+j*39+axis,4);double d=(double)a-b;distance+=d*d;}
            if(matched[i]==64||distance<best){best=distance;matched[i]=j;}
        }
        if(matched[i]<64)used[matched[i]]=1;
        if(matched[i]==64)skew=1;
        if(matched[i]!=i)group_fighter_remapped=1;
    }
    if(group_pause_active){group_fighter_remapped=1;return 0;} /* Paused ticks are not an actor registry. */
    if(group_pause_recovery){
        if(primary==2&&local_primary==2)group_pause_recovery=0;
        else if(frame+1-group_pause_recovery<=120){group_fighter_remapped=1;return 0;}
    }
    if(!group_combat_terminal&&group_primary_valid&&(primary!=2||local_primary!=2))fail("primary fighter identity/count mismatch");
    if(skew&&!group_combat_terminal){
        if(!group_primary_valid||primary!=2||local_primary!=2)fail("fighter snapshot identity mismatch");
        if(!group_auxiliary_skew_start){group_auxiliary_skew_start=frame;fprintf(stderr,"[FIGHTER LIFECYCLE] auxiliary registration skew frame=%u local=%u host=%u\n",frame,count,host_count);}
        if(frame-group_auxiliary_skew_start>120)fail("persistent auxiliary fighter mismatch");
    }else group_auxiliary_skew_start=0;
    for(unsigned i=0;i<count;i++)group_visual_match[i]=matched[i];
    if(group_slot){
        for(unsigned i=0;i<count;i++)if(matched[i]<64)memcpy(states+i*39,host+matched[i]*39,39*4);
        return 1;
    }return 0;
}
int wrath_netlab_fighter_verification(uint32_t *count,uint32_t *digest){
    if(!group_ready||(!group_combat_terminal&&!group_fighter_remapped))return 0;
    *count=group_terminal_count;*digest=group_terminal_digest;return 1;
}
static void group_verify(uint32_t count,uint32_t digest){
    if(!group_slot)group_flush_output();group_batch_output=0;
    if(group_slot&&group_late_input&&!getenv("WRATH_TEST_CLIENT_BURST_PACING")){
        /* Input pacing alone cannot bound display spacing when a state phase
         * blocks after input reception. Pace the completed frame as well,
         * counting only the added wait as transport time, never render work. */
        double begin=group_clock(),deadline=group_present_mark+.90/60.0,now=begin;
        while(now<deadline){double ms=(deadline-now)*1000;Sleep(ms>1?(DWORD)ms:0);now=group_clock();}
        group_io_seconds+=now-begin;group_present_mark=now;
    }
    uint32_t state[4]={0x54535557,frame-1,count,digest};
    if(group_slot){
        if(group_late_input&&!getenv("WRATH_NET_LEGACY_PACING")){
            double now=group_clock(),blocked=group_io_seconds-group_work_io_mark,work=group_work_mark?now-group_work_mark-blocked:1.0/60.0;
            if(work<0)work=0;if(work>1)work=1;
            group_work_mark=now;group_work_io_mark=group_io_seconds;
            group_client_report_work+=work;group_client_report_wait+=blocked>0?blocked:0;
            if(++group_client_report_frames>=300){
                double elapsed=now-group_client_report_mark;
                fprintf(stderr,"[ONLINE CLIENT] frames=%u fps=%.1f processing=%.1f ms waiting=%.1f ms queued=%u startup-rtt=%u ms\n",
                    group_client_report_frames,elapsed>0?group_client_report_frames/elapsed:0,
                    group_client_report_work*1000/group_client_report_frames,group_client_report_wait*1000/group_client_report_frames,
                    group_queued_frame_starts(),group_pacing_rtt_ms);
                group_client_report_mark=now;group_client_report_work=group_client_report_wait=0;group_client_report_frames=0;
            }
            /* A client already waiting for host data needs no backlog drain. */
            uint32_t cadence[5]={0x43535557,frame-1,count,digest,(uint32_t)(work*1000000.0)|(blocked>.002?0x80000000u:0)};group_io(peer,cadence,sizeof cadence,1);
        }else group_io(peer,state,16,1);
    }
    else{unsigned index=(frame-1)%GROUP_INPUT_RING;memcpy(group_checks[index],state,16);group_checks_valid[index]=1;group_last_check=frame-1;group_has_check=1;}
}
static void group_shutdown(void){
    group_batch_output=0;memset(group_frame_output_size,0,sizeof group_frame_output_size);
    if(!group_slot){for(int i=1;i<group_count;i++)if(group_peers[i]!=INVALID_SOCKET){shutdown(group_peers[i],SD_BOTH);closesocket(group_peers[i]);group_peers[i]=INVALID_SOCKET;}}else{shutdown(peer,SD_BOTH);closesocket(peer);}peer=INVALID_SOCKET;group_ready=0;usb_gamepad_report_provider(NULL);
    group_previous_tick=group_next_tick=group_present_mark=0;
}
static void group_close(void){group_drain_inputs();uint32_t end[2]={0x444E4557,frame},all[4][2];group_collect(end,8,all);for(int i=0;i<group_count;i++)if(memcmp(end,all[i],8))fail("completion frame mismatch");group_shutdown();if(trace){fclose(trace);trace=NULL;}}
static void group_relaunch(void *page,unsigned size){
    /* Native loading can spend longer than the gameplay timeout in disk and
     * shader work before its next network call. Keep real close/reset errors
     * immediate, but do not evict a connected PC during that load barrier. */
    DWORD loading_timeout=300000;
    if(!group_slot){for(unsigned i=1;i<(unsigned)group_count;i++)if(group_live_mask&(1u<<i)){
        setsockopt(group_peers[i],SOL_SOCKET,SO_RCVTIMEO,(char *)&loading_timeout,4);setsockopt(group_peers[i],SOL_SOCKET,SO_SNDTIMEO,(char *)&loading_timeout,4);
    }}else{setsockopt(peer, SOL_SOCKET,SO_RCVTIMEO,(char *)&loading_timeout,4);setsockopt(peer,SOL_SOCKET,SO_SNDTIMEO,(char *)&loading_timeout,4);}
    group_loading_notice("Loading online match: waiting for PCs (up to 5 minutes)");
    /* A host intent can interrupt a receive inside the input phase. This is
     * now a control exchange, so the client must send its WURL header. */
    group_input_phase=0;
    if(getenv("RECOMP_FIGHTER_LIFECYCLE_TRACE"))fprintf(stderr,"[ONLINE LOAD] entering frame=%u slot=%d last-check=%u\n",frame,group_slot,group_has_check?group_last_check:0);
    if(size!=4096)fail("invalid relaunch page");
    if(!group_slot&&group_loading_boundary()){
        unsigned char intent[4104];memcpy(intent,&group_live_mask,4);store32(intent+4,frame);memcpy(intent+8,page,4096);
        for(unsigned i=1;i<(unsigned)group_count;i++)if((group_live_mask&(1u<<i))&&!group_load_control_size[i])if(!group_down_send(group_peers[i],intent,sizeof intent,0x494C5557))group_drop(i);
        group_terminal_draining=1;
    }
    group_drain_inputs();uint32_t header[3]={0x4C525557,frame,size},headers[4][3];group_collect(header,12,headers);for(int i=0;i<group_count;i++){
        uint32_t other=headers[i][1],host=headers[0][1],distance=other>host?other-host:host-other;
        if(headers[i][0]!=header[0]||headers[i][2]!=size|| (other!=host&&(!group_loading_boundary()||distance>GROUP_INPUT_RING))){
            fprintf(stderr,"[ONLINE LOAD] header mismatch slot=%d host-frame=%u peer-frame=%u terminal=%d\n",i,host,other,group_combat_terminal);fail("board/combat loading barrier mismatch");
        }
    }
    frame=headers[0][1];
    unsigned char pages[4][4096];group_collect(page,4096,pages);memcpy(page,pages[0],4096);uint32_t ack=hash(page,4096),acks[4];group_collect(&ack,4,acks);for(int i=0;i<group_count;i++)if(ack!=acks[i])fail("relaunch page mismatch");
    group_game_mask=group_announced_mask;{char bots_text[16];snprintf(bots_text,sizeof bots_text,"%u",((1u<<group_count)-1u)&~group_game_mask);_putenv_s("WRATH_NET_BOTS",bots_text);}
    fprintf(stderr,"[NET LAB] synchronized board/combat reload at frame %u live=%X\n",frame,group_game_mask);fflush(stderr);group_shutdown();
}

/* Cursor/popups (105 words), plus optional AI camera values (42 words). */
int wrath_netlab_board_selector(uint32_t *state){
    if(!group_ready)return 0;
    uint32_t message[149]={0x4C455357,frame},all[4][149];memcpy(message+2,state,147*4);group_authority(message,sizeof message,all);
    for(int i=0;i<group_count;i++)if(all[i][0]!=message[0]||all[i][1]!=frame)fail("board selector phase mismatch");
    if(group_slot){memcpy(state,all[0]+2,147*4);return 1;}return 0;
}
int wrath_netlab_victory(uint32_t *winner){
    if(!group_ready)return 0;
    uint32_t message[3]={0x4E495657,frame,*winner},all[4][3];group_authority(message,sizeof message,all);
    if(all[0][0]!=message[0]||all[0][1]!=frame||(all[0][2]!=0xffffffffu&&all[0][2]>=(unsigned)group_count))fail("invalid victory phase");
    *winner=all[0][2];return 1;
}

int wrath_netlab_victory_transition(uint32_t *event){
    if(!group_ready)return 0;
    uint32_t message[3]={0x54565757,frame,*event},all[4][3];group_authority(message,sizeof message,all);
    if(all[0][0]!=message[0]||all[0][1]!=frame||all[0][2]>3)fail("invalid victory transition phase");
    *event=all[0][2];return 1;
}

int wrath_netlab_board_move_batch(uint32_t *count,uint32_t *moves){
    if(!group_ready)return 0;if(*count>128)fail("invalid board move batch size");
    group_board_active=1;
    uint32_t header[3]={0x564D4257,frame,*count},headers[4][3];group_authority(header,sizeof header,headers);
    if(headers[0][0]!=header[0]||headers[0][1]!=frame||headers[0][2]>128)fail("board move confirmation phase mismatch");
    unsigned n=headers[0][2];uint32_t all[4][256];group_authority(moves,n*8,all);
    for(unsigned i=0;i<n;i++)if(all[0][i*2]>=128||(all[0][i*2+1]&~0x100FFu))fail("invalid board move confirmation");
    memcpy(moves,all[0],n*8);*count=n;return 1;
}
int wrath_netlab_board_battle_batch(uint32_t *count,uint32_t *pairs){
    if(!group_ready)return 0;if(*count>16)fail("invalid board battle batch size");
    uint32_t header[3]={0x54414257u,frame,*count},headers[4][3];group_authority(header,sizeof header,headers);
    if(headers[0][0]!=header[0]||headers[0][1]!=frame||headers[0][2]>16)fail("board battle entry phase mismatch");
    unsigned n=headers[0][2];uint32_t all[4][32];group_authority(pairs,n*8,all);
    for(unsigned i=0;i<n;i++)if(all[0][i*2]>=128||all[0][i*2+1]>=128||all[0][i*2]==all[0][i*2+1])fail("invalid board battle pair");
    memcpy(pairs,all[0],n*8);*count=n;return 1;
}
int wrath_netlab_board_move(uint32_t *unit,uint32_t *hex){
    uint32_t count=1,moves[256]={*unit,*hex};if(!wrath_netlab_board_move_batch(&count,moves))return 0;
    if(count!=1)fail("unexpected single board move count");*unit=moves[0];*hex=moves[1];return 1;
}
int wrath_netlab_board_turn_ready(uint32_t *ready){
    if(!group_ready)return 0;
    uint32_t local[3]={0x4E544257,frame,*ready},all[4][3];group_authority(local,sizeof local,all);
    if(all[0][0]!=local[0]||all[0][1]!=frame||all[0][2]>1)fail("board turn transition phase mismatch");
    *ready=all[0][2];return 1;
}
int wrath_netlab_board_end_turn(uint32_t *requested,unsigned turn){
    if(!group_ready)return 0;
    if(group_slot&&*requested){uint32_t request[2]={0x54455557,frame};group_io(peer,request,8,1);}
    if(!group_slot){if(turn<(unsigned)group_count&&(group_end_turn_mask&(1u<<turn))) *requested=1;group_end_turn_mask=0;}
    uint32_t local[3]={0x54454257,frame,*requested},all[4][3];group_authority(local,sizeof local,all);
    for(int i=0;i<group_count;i++)if(all[i][0]!=local[0]||all[i][1]!=frame)fail("board end-turn phase mismatch");
    *requested=all[0][2];return 1;
}

int wrath_netlab_board_motion(uint32_t count,uint32_t *states,unsigned char *occupancy,unsigned hexes){
    if(!group_ready)return 0;if(count>128||hexes>256)fail("invalid board snapshot size");
    enum {WORDS=128*55+64};
    static uint32_t cached[WORDS];static unsigned cached_count,cached_hexes;static int valid;
    uint32_t current[WORDS]={0},payload[WORDS*2],received[4][WORDS],header[6]={0x4F4D4257,frame,count,hexes,0,0},headers[4][6];
    unsigned words=count*55+(hexes+3)/4,entries=0;
    if(!group_slot){
        memcpy(current,states,count*55*4);memcpy((unsigned char *)(current+count*55),occupancy,hexes);
        if(valid&&cached_count==count&&cached_hexes==hexes){
            for(unsigned i=0;i<words;i++)if(current[i]!=cached[i]){payload[entries*2]=i;payload[entries*2+1]=current[i];entries++;}
        }else entries=words;
        header[4]=entries*2<words;header[5]=header[4]?entries:words;
        if(!header[4])memcpy(payload,current,words*4);
    }
    group_authority(header,sizeof header,headers);uint32_t *h=headers[0];
    if(h[0]!=header[0]||h[1]!=frame||h[2]!=count||h[3]!=hexes||h[4]>1||h[5]>words||(!h[4]&&h[5]!=words))fail("board snapshot frame/count mismatch");
    unsigned bytes=h[5]*(h[4]?8:4);
    if(bytes>words*4)fail("oversized board delta");
    if(!group_slot){static uint64_t raw_total,sent_total;raw_total+=words*4;sent_total+=bytes;
        if(frame%600==0||(frame%120==0&&getenv("RECOMP_NET_PROFILE")))fprintf(stderr,"[ONLINE BANDWIDTH] board raw=%llu sent=%llu bytes\n",(unsigned long long)raw_total,(unsigned long long)sent_total);}
    group_authority(payload,bytes,received);
    if(h[4]){
        if(!valid||cached_count!=count||cached_hexes!=hexes)fail("missing board delta baseline");
        for(unsigned i=0;i<h[5];i++){
            unsigned index=received[0][i*2];if(index>=words)fail("invalid board delta index");
            cached[index]=received[0][i*2+1];
        }
    }else memcpy(cached,received[0],words*4);
    valid=1;cached_count=count;cached_hexes=hexes;
    uint32_t *all=cached;unsigned char *tiles=(unsigned char *)(cached+count*55);
    for(unsigned i=0;i<count;i++){
        uint32_t *host=all+i*55,*local=states+i*55;if(host[0]!=local[0])fail("board snapshot unit identity mismatch");
        if(host[25]>1||host[26]>255||(host[28]&~0x010107u)||host[3]>255||host[4]>255||host[1]>100000||host[2]>100000)fail("invalid authoritative board unit");
        if(host[41]>1||(host[42]>>16&255)>1||host[48]>65535||host[49]>1)fail("invalid board playback flags");
        if(host[41])for(unsigned j=43;j<48;j++){float value;memcpy(&value,host+j,4);if(!isfinite(value)||fabsf(value)>1000000)fail("invalid board playback state");}
        for(unsigned j=50;j<55;j++){float value;memcpy(&value,host+j,4);if(!isfinite(value)||fabsf(value)>1000000)fail("invalid board fade state");}
        for(unsigned j=27;j<32;j++)if(j!=28){float value;memcpy(&value,host+j,4);if(!isfinite(value)||fabsf(value)>1000000)fail("invalid board animation state");}
        for(unsigned j=5;j<25;j++){float value;memcpy(&value,host+j,4);if(!isfinite(value)||fabsf(value)>1000000){fprintf(stderr,"[BOARD SNAPSHOT] unit=%u field=%u bits=%08X value=%g\n",i,j,host[j],value);fail("invalid board motion");}}
    }
    if(group_slot){memcpy(states,all,count*55*4);memcpy(occupancy,tiles,hexes);return 1;}return 0;
}

/* Pointer-free player/structure/HUD state, with a baseline local to this session. */
int wrath_netlab_board_world(uint32_t *state,unsigned words){
    enum {MAX_WORDS=4096};
    static uint32_t cache[MAX_WORDS];static unsigned cached_words;static uint32_t last_frame;
    uint32_t payload[MAX_WORDS*2],received[4][MAX_WORDS],headers[4][5],header[5]={0x444C5257,frame,words,0,0};
    if(!group_ready)return 0;if(!words||words>MAX_WORDS)fail("invalid board world size");
    if(frame<=last_frame)cached_words=0;last_frame=frame;
    if(!group_slot){unsigned entries=0;if(cached_words==words){for(unsigned i=0;i<words;i++)if(cache[i]!=state[i]){payload[entries*2]=i;payload[entries*2+1]=state[i];entries++;}}
        else entries=words;
        header[3]=entries*2<words;header[4]=header[3]?entries:words;if(!header[3])memcpy(payload,state,words*4);
    }
    group_authority(header,sizeof header,headers);uint32_t *h=headers[0];
    if(h[0]!=header[0]||h[1]!=frame||h[2]!=words||h[3]>1||h[4]>words||(!h[3]&&h[4]!=words))fail("board world phase mismatch");
    unsigned bytes=h[4]*(h[3]?8:4);if(bytes>words*4)fail("oversized board world delta");
    group_authority(payload,bytes,received);
    if(h[3]){if(cached_words!=words)fail("missing board world baseline");for(unsigned i=0;i<h[4];i++){unsigned at=received[0][i*2];if(at>=words)fail("invalid board world delta");cache[at]=received[0][i*2+1];}}
    else memcpy(cache,received[0],words*4);
    cached_words=words;if(group_slot)memcpy(state,cache,words*4);return group_slot!=0;
}

/* Full skeletal poses are downstream deltas, never native pointers. The root
 * snapshot alone cannot describe a ragdoll, blended strike or airborne body. */
int wrath_netlab_scenery(uint32_t *events,unsigned *count,unsigned limit,unsigned words){
    if(!group_ready)return 0;
    uint32_t header[3]={0x43535557u,frame,*count},headers[4][3];
    group_authority(header,sizeof header,headers);
    if(headers[0][0]!=header[0]||headers[0][1]!=frame||headers[0][2]>limit)fail("scenery break batch mismatch");
    *count=headers[0][2];
    if(*count){
        uint32_t received[4][32*18];
        unsigned bytes=*count*words*sizeof(uint32_t);
        group_authority(events,bytes,received);
        memcpy(events,received[0],bytes);
    }
    return group_slot!=0;
}
/* Pointer-free, host-selected AI board audio events. */
int wrath_netlab_board_sounds(uint32_t *events,unsigned *count){
    if(!group_ready){*count=0;return 0;}
    uint32_t header[3]={0x44425557u,frame,*count},headers[4][3];
    group_authority(header,sizeof header,headers);
    if(headers[0][0]!=header[0]||headers[0][1]!=frame||headers[0][2]>32)fail("board sound batch mismatch");
    *count=headers[0][2];
    if(*count){uint32_t received[4][32*11];unsigned bytes=*count*11*4;group_authority(events,bytes,received);memcpy(events,received[0],bytes);}
    return group_slot!=0;
}
/* Discrete spirit lifetime commands must precede fighter snapshots. */
int wrath_netlab_summons(uint32_t *events,unsigned *count){
    if(!group_ready)return 0;
    uint32_t header[3]={0x4D535557u,frame,*count},headers[4][3];
    group_authority(header,sizeof header,headers);
    if(headers[0][0]!=header[0]||headers[0][1]!=frame||headers[0][2]>16)fail("spirit command batch mismatch");
    *count=headers[0][2];
    if(*count){uint32_t received[4][16*32];unsigned bytes=*count*32*4;group_authority(events,bytes,received);memcpy(events,received[0],bytes);}
    return group_slot!=0;
}
int wrath_netlab_combat_result(void){return group_ready&&group_combat_terminal;}
int wrath_netlab_combat_pose(uint32_t *state,unsigned *words,unsigned capacity){
    enum {MAX_WORDS=65536,CHUNK=4096};
    static uint32_t baseline[MAX_WORDS],payload[MAX_WORDS*2],received[4][CHUNK];
    static unsigned char compressed[MAX_WORDS*5];
    static unsigned baseline_words;static uint32_t previous_frame;
    if(!group_ready)return 0;
    if(*words>capacity||capacity>MAX_WORDS)fail("invalid combat pose capacity");
    if(frame<=previous_frame)baseline_words=0;previous_frame=frame;
    uint32_t header[5]={0x45534F50,frame,*words,0,0},headers[4][5];
    if(!group_slot){unsigned changed=0;
        if(baseline_words==*words){for(unsigned i=0;i<*words;i++)if(baseline[i]!=state[i]){payload[changed*2]=i;payload[changed*2+1]=state[i];changed++;}}
        if(baseline_words!=*words)changed=*words;
        header[3]=changed*2<*words;header[4]=header[3]?changed:*words;
        if(!header[3])memcpy(payload,state,*words*4);
        if(baseline_words==*words&&!getenv("WRATH_TEST_UNCOMPRESSED_POSE")){
            unsigned bytes=wrath_snapshot_encode(state,baseline,*words,compressed,sizeof compressed);
            unsigned previous_bytes=header[4]*(header[3]?8:4);
            if(bytes&&bytes<previous_bytes){header[3]=2;header[4]=bytes;memcpy(payload,compressed,bytes);}
        }
    }
    group_authority(header,sizeof header,headers);uint32_t *h=headers[0];
    if(h[0]!=header[0]||h[1]!=frame||h[2]>capacity||h[3]>2||(h[3]==2?h[4]>h[2]*4:h[4]>h[2])||(!h[3]&&h[4]!=h[2]))fail("invalid combat pose header");
    unsigned bytes=h[3]==2?h[4]:h[4]*(h[3]?8:4);
    for(unsigned offset=0;offset<bytes;offset+=CHUNK*4){unsigned n=bytes-offset;if(n>CHUNK*4)n=CHUNK*4;group_authority((unsigned char *)payload+offset,n,received);memcpy((unsigned char *)payload+offset,received[0],n);}
    if(h[3]==2){if(baseline_words!=h[2]||!wrath_snapshot_decode(baseline,h[2],(const unsigned char *)payload,bytes))fail("invalid compressed pose");}
    else if(h[3]){if(baseline_words!=h[2])fail("missing combat pose baseline");for(unsigned i=0;i<h[4];i++){unsigned index=payload[i*2];if(index>=h[2])fail("invalid combat pose delta");baseline[index]=payload[i*2+1];}}
    else memcpy(baseline,payload,h[2]*4);
    baseline_words=h[2];*words=h[2];
    if(getenv("RECOMP_NET_PROFILE")&&frame%600==0&&!group_slot)fprintf(stderr,"[COMBAT BANDWIDTH] frame=%u raw=%u sent=%u bytes\n",frame,h[2]*4,bytes);
    if(group_slot)memcpy(state,baseline,h[2]*4);
    return group_slot!=0;
}


/* Pointer-free native selection-outline vertices and indices; sparse deltas. */
int wrath_netlab_board_outline(uint32_t *state,unsigned *words,unsigned capacity){
    enum {MAX_WORDS=32768,CHUNK=4096};
    static uint32_t baseline[MAX_WORDS],payload[MAX_WORDS*2],received[4][CHUNK];
    static unsigned char compressed[MAX_WORDS*5];
    static unsigned baseline_words;static uint32_t previous_frame;
    if(!group_ready)return 0;
    if(*words>capacity||capacity>MAX_WORDS)fail("invalid board outline capacity");
    if(frame<=previous_frame)baseline_words=0;previous_frame=frame;
    uint32_t header[5]={0x4C54554F,frame,*words,0,0},headers[4][5];
    if(!group_slot){unsigned changed=0;
        if(baseline_words==*words){for(unsigned i=0;i<*words;i++)if(baseline[i]!=state[i]){payload[changed*2]=i;payload[changed*2+1]=state[i];changed++;}}
        if(baseline_words!=*words)changed=*words;
        header[3]=changed*2<*words;header[4]=header[3]?changed:*words;
        if(!header[3])memcpy(payload,state,*words*4);
        if(baseline_words==*words&&!getenv("WRATH_TEST_UNCOMPRESSED_POSE")){
            unsigned bytes=wrath_snapshot_encode(state,baseline,*words,compressed,sizeof compressed);
            unsigned previous_bytes=header[4]*(header[3]?8:4);
            if(bytes&&bytes<previous_bytes){header[3]=2;header[4]=bytes;memcpy(payload,compressed,bytes);}
        }
    }
    group_authority(header,sizeof header,headers);uint32_t *h=headers[0];
    if(h[0]!=header[0]||h[1]!=frame||h[2]>capacity||h[3]>2||(h[3]==2?h[4]>h[2]*4:h[4]>h[2])||(!h[3]&&h[4]!=h[2]))fail("invalid board outline header");
    unsigned bytes=h[3]==2?h[4]:h[4]*(h[3]?8:4);
    for(unsigned offset=0;offset<bytes;offset+=CHUNK*4){unsigned n=bytes-offset;if(n>CHUNK*4)n=CHUNK*4;group_authority((unsigned char *)payload+offset,n,received);memcpy((unsigned char *)payload+offset,received[0],n);}
    if(h[3]==2){if(baseline_words!=h[2]||!wrath_snapshot_decode(baseline,h[2],(const unsigned char *)payload,bytes))fail("invalid compressed board outline");}
    else if(h[3]){if(baseline_words!=h[2])fail("missing board outline baseline");for(unsigned i=0;i<h[4];i++){unsigned index=payload[i*2];if(index>=h[2])fail("invalid board outline delta");baseline[index]=payload[i*2+1];}}
    else memcpy(baseline,payload,h[2]*4);
    baseline_words=h[2];*words=h[2];
    if(getenv("RECOMP_NET_PROFILE")&&frame%600==0&&!group_slot)fprintf(stderr,"[OUTLINE BANDWIDTH] frame=%u raw=%u sent=%u bytes\n",frame,h[2]*4,bytes);
    if(group_slot)memcpy(state,baseline,h[2]*4);
    return group_slot!=0;
}

/* Final gate presentation follows board actions and unit/browser adoption. */
int wrath_netlab_gate_effects(uint32_t *flags,unsigned count){
    if(!group_ready)return 0;
    if(count>256)fail("invalid gate registry size");
    uint32_t header[3]={0x45544757u,frame,count},headers[4][3],received[4][256];
    group_authority(header,sizeof header,headers);
    if(memcmp(header,headers[0],sizeof header))fail("gate effect frame mismatch");
    if(count){group_authority(flags,count*4,received);memcpy(flags,received[0],count*4);}
    return group_slot!=0;
}
