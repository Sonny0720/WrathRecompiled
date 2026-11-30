/* The editor uses complete signed profiles, including saved-game payloads. */
#include "pc_saved_data_store.inc"
enum { SAVED_DATA_ARMY=0,SAVED_DATA_BATTLE=1,SAVED_DATA_CAMPAIGN=2,SAVED_DATA_PROFILE=3,SAVED_DATA_PAGE=8 };
typedef struct { unsigned device,slot,kind,index;uint32_t id;char profile[64],item[64],label[160]; } SavedDataRow;
static SavedDataRow saved_rows[900];
static unsigned saved_count,saved_page;
static int saved_open,saved_confirm=-1,saved_failed,saved_action;
static char saved_new_name[10];
/* Kept for the old generated SaveProfile hook; the editor no longer calls it. */
__declspec(thread) int wrath_preserve_profile_source;
static uint32_t saved_profile(uint32_t manager,unsigned device,unsigned slot){return manager+0x14+device*0x1d04+slot*0x738;}
static void saved_data_name(uint32_t string,char *out,size_t size){
    size_t n=0;if(string>=0x10000&&string<0x4000000)while(n+1<size&&string+n<0x4000000&&MEM8(string+n)){out[n]=(char)MEM8(string+n);n++;}out[n]=0;
}
static uint32_t saved_data_find(uint32_t manager,unsigned device,const char *name,uint32_t id,unsigned *slot){
    for(unsigned i=0;i<4;i++){
        uint32_t p=saved_profile(manager,device,i);char current[64];saved_data_name(MEM32(p+4),current,sizeof current);
        if(MEM8(p+0x720)&&!_stricmp(current,name)&&(!id||MEM32(p+0x72c)==id)){if(slot)*slot=i;return p;}
    }return 0;
}
static unsigned saved_entry_offset(unsigned kind){return kind==SAVED_DATA_ARMY?0x1e0:kind==SAVED_DATA_BATTLE?0x540:0x3a0;}
static unsigned saved_entry_stride(unsigned kind){return kind==SAVED_DATA_ARMY?0x38:0x34;}
static int saved_entry_valid(uint32_t entry,unsigned kind){return kind==SAVED_DATA_ARMY?!MEM8(entry):MEM8(entry)!=0;}
static uint32_t saved_entry_name(uint32_t entry,unsigned kind){return entry+(kind==SAVED_DATA_ARMY?4:0x10);}
static void saved_data_add(unsigned device,unsigned slot,uint32_t p,unsigned kind,unsigned index,uint32_t entry){
    if(saved_count>=900)return;SavedDataRow *r=&saved_rows[saved_count++];memset(r,0,sizeof *r);
    r->device=device;r->slot=slot;r->kind=kind;r->index=index;r->id=MEM32(p+0x72c);saved_data_name(MEM32(p+4),r->profile,sizeof r->profile);
    if(kind==SAVED_DATA_PROFILE)snprintf(r->label,sizeof r->label,"Profile: %s",r->profile);
    else{
        saved_data_name(MEM32(saved_entry_name(entry,kind)),r->item,sizeof r->item);
        snprintf(r->label,sizeof r->label,"%s: %s  (%s, slot %u)",kind==SAVED_DATA_ARMY?"Army":kind==SAVED_DATA_BATTLE?"Battle":"Campaign",r->item[0]?r->item:"Unnamed",r->profile,index+1);
    }
}
static void saved_data_refresh(void){
    saved_count=0;uint32_t m=MEM32(0x5A9BC8);if(m<0x10000||m>0x4000000-0x2e100)return;
    for(unsigned d=0;d<9;d++)for(unsigned slot=0;slot<4;slot++){
        uint32_t p=saved_profile(m,d,slot);if(!MEM8(p+0x720))continue;
        saved_data_add(d,slot,p,SAVED_DATA_PROFILE,0,0);
        for(unsigned kind=0;kind<3;kind++)for(unsigned i=0;i<8;i++){
            uint32_t e=p+saved_entry_offset(kind)+i*saved_entry_stride(kind);
            if(saved_entry_valid(e,kind))saved_data_add(d,slot,p,kind,i,e);
        }
    }
    if(saved_page*SAVED_DATA_PAGE>=saved_count)saved_page=saved_count?(saved_count-1)/SAVED_DATA_PAGE:0;
}
static int saved_data_valid_name(const char *name){
    size_t n=strlen(name);if(!n||n>9||name[0]==' '||name[n-1]==' '){saved_error="Use 1-9 characters, without leading or trailing spaces.";return 0;}
    for(size_t i=0;i<n;i++)if(!((name[i]>='0'&&name[i]<='9')||(name[i]>='A'&&name[i]<='Z')||(name[i]>='a'&&name[i]<='z')||name[i]==' '||name[i]=='-'))return 0;
    return 1;
}
static int saved_data_apply(SavedDataRow row,int action,const char *name){
    uint32_t m=MEM32(0x5A9BC8);saved_error=NULL;
    if(m<0x10000||m>0x4000000-0x2e100||row.device!=8){saved_error="This editor supports profiles on the PC hard disk.";return 0;}
    if(action&&!saved_data_valid_name(name))return 0;
    unsigned slot;uint32_t source=saved_data_find(m,row.device,row.profile,row.id,&slot);
    if(!source){saved_error="The selected profile changed. Reopen the menu.";return 0;}
    if(action&&row.kind==SAVED_DATA_PROFILE){
        for(unsigned i=0;i<4;i++){
            uint32_t p=saved_profile(m,row.device,i);if(!MEM8(p+0x720)||(action==1&&i==slot))continue;
            char current[64];saved_data_name(MEM32(p+4),current,sizeof current);
            if(!_stricmp(current,name)){saved_error="That profile name is already in use.";return 0;}
        }
        char root[MAX_PATH],path[MAX_PATH];unsigned count;
        if(!sd_paths(row.profile,root,path,&count))return 0;
        if(action==2&&count>=4){saved_error="All four profile slots are full. Delete a profile first.";return 0;}
    }
    Guest state=save();sd_stack=state.r[3]-16384;
    char loaded_names[4][64];uint32_t loaded_ids[4];unsigned loaded_devices[4];
    for(unsigned i=0;i<4;i++){
        uint32_t p=m+0x2c328+i*0x748;loaded_names[i][0]=0;loaded_ids[i]=0;loaded_devices[i]=MEM32(p-8);
        if(MEM8(p+0x720)){saved_data_name(MEM32(p+4),loaded_names[i],64);loaded_ids[i]=MEM32(p+0x72c);}
    }
    uint32_t full=m+0x10530;int ok=1;
    if(row.kind!=SAVED_DATA_PROFILE||action){
        ok=(sd_call(sub_001DDD90,m,4,full,source+4,m+0xc+row.device*0x1d04+0x1ce8,1u)&255)!=0;
        /* Merge any current progress/army edits; full session data remains owned
         * by the scratch profile and never aliases a loaded player's memory. */
        if(ok)for(unsigned i=0;i<4;i++)if(loaded_devices[i]==row.device&&loaded_ids[i]==row.id&&!_stricmp(loaded_names[i],row.profile)){
            sd_call(sub_001DD950,full,1,m+0x2c328+i*0x748);break;
        }
        if(ok&&row.kind==SAVED_DATA_PROFILE){
            sd_string(full+4,name);
            if(action==2){
                uint32_t id=(uint32_t)(GetTickCount64()^GetCurrentProcessId()^MEM32(full+0x72c))&0x7ffffff;
                if(!id)id=1;
                for(unsigned i=0;i<4;i++)if(id==MEM32(saved_profile(m,8,i)+0x72c)){id++;i=(unsigned)-1;}
                MEM32(full+0x72c)=id;
            }
        }else if(ok){
            uint32_t base=full+saved_entry_offset(row.kind),entry=base+row.index*saved_entry_stride(row.kind),target=entry;
            char current[64];saved_data_name(MEM32(saved_entry_name(entry,row.kind)),current,sizeof current);
            if(row.index>=8||!saved_entry_valid(entry,row.kind)||strcmp(current,row.item)){saved_error="The selected save changed. Reopen the menu.";ok=0;}
            if(ok&&action){
                if(action==2)target=0;
                for(unsigned i=0;i<8;i++){
                    uint32_t e=base+i*saved_entry_stride(row.kind);
                    if(!saved_entry_valid(e,row.kind)){if(action==2&&!target)target=e;continue;}
                    if(action==1&&e==entry)continue;
                    saved_data_name(MEM32(saved_entry_name(e,row.kind)),current,sizeof current);
                    if(!_stricmp(current,name)){saved_error="That name is already in use for this profile.";ok=0;break;}
                }
                if(!target){saved_error="All eight slots are full. Delete a save first.";ok=0;}
                if(ok){
                    if(action==2){
                        if(row.kind==SAVED_DATA_ARMY)sd_call(sub_001DC240,target,1,entry);
                        else{
                            unsigned destination=(target-base)/0x34;uint32_t pointers=full+(row.kind==SAVED_DATA_BATTLE?0x700:0x6e0);
                            uint32_t data=MEM32(pointers+row.index*4);
                            if(data<0x10000||data>0x4000000-0x1838){saved_error="The saved game data could not be read.";ok=0;}
                            else{
                                sd_call(sub_001DC2B0,target,1,entry);MEM32(target+0x2c)=full;MEM32(target+0x30)=destination;
                                sd_call(sub_001DD350,pointers+destination*4,0);
                                memcpy((void *)XBOX_PTR(MEM32(pointers+destination*4)),(void *)XBOX_PTR(data),0x1838);
                            }
                        }
                    }
                    if(ok)sd_string(saved_entry_name(target,row.kind),name);
                }
            }else if(ok)MEM8(entry)=row.kind==SAVED_DATA_ARMY?1:0;
        }
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[SAVE EDIT FULL] ok=%d id=%08X progress=%u,%u campaign=%u,%u data=%08X vtable=%08X\n",ok,MEM32(full+0x72c),MEM32(full+0x28),MEM32(full+0x2c),MEM8(full+0x540),MEM8(full+0x610),MEM32(full+0x700),MEM32(full));
        if(ok)ok=sd_serialize(m,full);
    }
    if(ok)ok=sd_commit(m,row.profile,row.kind==SAVED_DATA_PROFILE&&action?name:row.profile,row.kind==SAVED_DATA_PROFILE&&action==2,row.kind==SAVED_DATA_PROFILE&&!action);
    if(ok){
        sd_call(sub_001DF6C0,m,2,0xffffffffu,0xffffffffu);
        for(unsigned i=0;i<4;i++){
            if(!loaded_names[i][0]||loaded_devices[i]>=9)continue;
            int affected=loaded_devices[i]==row.device&&loaded_ids[i]==row.id&&!_stricmp(loaded_names[i],row.profile);
            const char *desired=affected&&row.kind==SAVED_DATA_PROFILE&&action==1?name:loaded_names[i];unsigned index=0;
            uint32_t p=(affected&&row.kind==SAVED_DATA_PROFILE&&!action)?0:saved_data_find(m,loaded_devices[i],desired,loaded_ids[i],&index);
            if(affected&&!(row.kind==SAVED_DATA_PROFILE&&action==2))sd_call(sub_001DEEE0,m,3,i,p?loaded_devices[i]:0xffffffffu,p?index:0xffffffffu);
            else if(p)sd_call(sub_001DC8A0,m+0x2c318+i*0x748,2,loaded_devices[i],index);
        }
        /* Persist current player bindings after the enumeration has changed. */
        sd_call(sub_001DEFF0,m,0);
        uint32_t shell=MEM32(0x5AABF0);
        if(shell>=0x10000&&shell<0x4000000-0xe2c){MEM32(shell+0xe24)=0xffffffffu;MEM32(shell+0xe28)=0xffffffffu;}
    }
    restore(&state);return ok;
}
int wrath_saved_data_open(void){return saved_open;}
int wrath_saved_data_line(unsigned index,const char **text,float *x,float *y,float *scale){
    *x=317;*scale=.72f;
    if(!index){*text="EDIT SAVE DATA";*y=55;*scale=1.1f;return 1;}
    if(saved_confirm>=0){
        if(saved_action){
            if(index==1){*text=saved_action==1?"Type the new name":"Type a name for the copy";*y=142;return 1;}
            if(index==2){*text=saved_new_name[0]?saved_new_name:"_";*y=182;return 1;}
            if(index==4){*text="SAVE";*x=215;*y=368;return 1;}
            if(index==5){*text="CANCEL";*x=418;*y=368;return 1;}
            return 0;
        }
        if(index==1){*text="Choose an action. Deleting is permanent.";*y=142;return 1;}
        {
            if(index==6){*text="RENAME";*x=215;*y=280;return 1;}
            if(index==7){*text="COPY";*x=418;*y=280;return 1;}
        }
        if(index==2){*text=saved_rows[saved_confirm].label;*y=182;return 1;}
        if(index==3&&saved_rows[saved_confirm].kind==SAVED_DATA_PROFILE){*text="This also deletes its armies, progress and saved games.";*y=221;return 1;}
        if(index==4){*text="DELETE";*x=215;*y=368;return 1;}
        if(index==5){*text="CANCEL";*x=418;*y=368;return 1;}
        return 0;
    }
    if(index==1){
        *text=saved_failed?(saved_error?saved_error:"Could not save the change. The original was retained."):saved_count?
            "Select a profile, army, battle or campaign save.":"No saved profiles found.";
        *y=103;return 1;
    }
    if(index>=2&&index<10){
        unsigned row=saved_page*SAVED_DATA_PAGE+index-2;
        if(row>=saved_count)return 0;
        *text=saved_rows[row].label;*y=137+(index-2)*26;return 1;
    }
    if(index==10&&saved_page){*text="PREVIOUS";*x=120;*y=368;return 1;}
    if(index==11&&(saved_page+1)*SAVED_DATA_PAGE<saved_count){*text="NEXT";*x=510;*y=368;return 1;}
    if(index==12){*text="CLOSE MENU";*y=408;return 1;}
    return 0;
}

static void saved_data_number_copy(SavedDataRow row){
    for(unsigned number=2;number<=99;number++){
        snprintf(saved_new_name,sizeof saved_new_name,"%.7s%u",row.profile,number);
        int duplicate=0;for(unsigned i=0;i<saved_count;i++)if(saved_rows[i].kind==SAVED_DATA_PROFILE&&!_stricmp(saved_rows[i].profile,saved_new_name))duplicate=1;
        if(!duplicate)return;
    }saved_new_name[0]=0;
}
static void saved_data_click(float x,float y){
    if(saved_confirm>=0){
        if(!saved_action&&y>=275&&y<310){
            if(x>=139&&x<290)saved_action=1;
            if(x>=344&&x<492)saved_action=2;
            if(saved_action){
                saved_new_name[0]=0;
                SavedDataRow row=saved_rows[saved_confirm];
                if(saved_action==2&&row.kind==SAVED_DATA_PROFILE)saved_data_number_copy(row);
            }
            return;
        }
        if(y>=363&&y<397&&x>=139&&x<290){
            saved_failed=!saved_data_apply(saved_rows[saved_confirm],saved_action,saved_new_name);
            saved_action=0;
            if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[DELETE SAVED DATA] %s success=%d\n",saved_rows[saved_confirm].label,!saved_failed);
            saved_confirm=-1;
            saved_data_refresh();
            if(saved_page&&saved_page*SAVED_DATA_PAGE>=saved_count)saved_page--;
        }else if(y>=363&&y<397&&x>=344&&x<492){saved_action=0;saved_confirm=-1;if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[SAVE EDIT CANCEL] dialog=-1\n");}
        return;
    }
    if(y>=133&&y<341&&x>=25&&x<=610){
        unsigned row=saved_page*SAVED_DATA_PAGE+(unsigned)(y-133)/26;
        if(row<saved_count)saved_confirm=(int)row;
    }else if(y>=363&&y<397){
        if(x>=42&&x<=197&&saved_page)saved_page--;
        if(x>=445&&x<=575&&(saved_page+1)*SAVED_DATA_PAGE<saved_count)saved_page++;
    }else if(y>=403&&y<437&&x>=200&&x<=435)saved_open=0;
}

static int saved_data_input(uint32_t menu){
    extern int xbox_TakeSavedDataRequest(void);extern int xbox_TakeSavedDataBack(void);
    if(MEM32(menu+0x60)!=0x0020F880u||MEM8(menu+0x41))return 0;
    if(xbox_TakeSavedDataBack()&&saved_open){
        if(saved_confirm>=0){saved_confirm=-1;saved_action=0;saved_new_name[0]=0;}
        else saved_open=0;
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[SAVE EDIT BACK] open=%d dialog=%d\n",saved_open,saved_confirm);
        return 1;
    }
    if(xbox_TakeSavedDataRequest()){
        if(!saved_open){
            saved_open=1;saved_confirm=-1;saved_failed=0;saved_action=0;saved_page=0;saved_data_refresh();
            if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[DELETE SAVED DATA] opened rows=%u\n",saved_count);
        }else{
            float x,y;uint32_t serial;
            if(xbox_MenuPointer(&x,&y,&serial))saved_data_click(x,y);
        }
    }
    if(saved_open&&saved_action){
        extern void xbox_MenuTextActive(void);extern int xbox_MenuTextRead(void);
        xbox_MenuTextActive();
        int ch;size_t n=strlen(saved_new_name);
        while((ch=xbox_MenuTextRead())>=0){
            if(ch==8&&n)saved_new_name[--n]=0;
            else if(n<sizeof saved_new_name-1&&((ch>='0'&&ch<='9')||(ch>='A'&&ch<='Z')||
                    (ch>='a'&&ch<='z')||ch==' '||ch=='-')){
                saved_new_name[n++]=(char)ch;saved_new_name[n]=0;
            }
        }
    }
    return saved_open;
}