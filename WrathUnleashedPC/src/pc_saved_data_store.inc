/* Complete native profiles are edited in the manager's full-profile scratch.
 * Publish files only after serialization/signing succeeds. Backups stay outside
 * UDATA, so the game's four-slot enumeration never sees staging/backup copies. */
#include <stdarg.h>
static uint32_t sd_stack;
static const char *saved_error;
static uint32_t sd_call(void (*fn)(void),uint32_t object,unsigned count,...){
    uint32_t args[8];va_list ap;va_start(ap,count);
    for(unsigned i=0;i<count;i++)args[i]=va_arg(ap,uint32_t);va_end(ap);
    g_esp=sd_stack;g_ecx=object;while(count)PUSH32(g_esp,args[--count]);PUSH32(g_esp,0);fn();return g_eax;
}
static void sd_string(uint32_t object,const char *name){
    uint32_t text=sd_stack+512;memcpy((void *)XBOX_PTR(text),name,strlen(name)+1);
    sd_call(sub_004135A0,object,1,text);
}
static int sd_join(char *out,const char *dir,const char *file){
    return snprintf(out,MAX_PATH,"%s\\%s",dir,file)<MAX_PATH;
}
static int sd_plain_dir(const char *path){DWORD a=GetFileAttributesA(path);return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);}
static int sd_write(const char *path,const void *bytes,DWORD size){
    HANDLE h=CreateFileA(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD wrote=0;
    if(h==INVALID_HANDLE_VALUE)return 0;
    int ok=WriteFile(h,bytes,size,&wrote,NULL)&&wrote==size&&FlushFileBuffers(h);CloseHandle(h);return ok;
}
static int sd_replace(const char *dir,const char *file,const void *bytes,DWORD size){
    char path[MAX_PATH],temp[MAX_PATH],leaf[80];static unsigned serial;
    snprintf(leaf,sizeof leaf,"edit-%lu-%u.tmp",GetCurrentProcessId(),++serial);
    if(!sd_join(path,dir,file)||!sd_join(temp,dir,leaf)||!sd_write(temp,bytes,size))return 0;
    int ok=MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileA(temp);return ok;
}
static int sd_copy_files(const char *from,const char *to){
    char glob[MAX_PATH];WIN32_FIND_DATAA entry;if(!sd_join(glob,from,"*"))return 0;
    HANDLE find=FindFirstFileA(glob,&entry);if(find==INVALID_HANDLE_VALUE)return 0;int ok=1;
    do{
        if(!strcmp(entry.cFileName,".")||!strcmp(entry.cFileName,".."))continue;
        if(entry.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)){ok=0;break;}
        char source[MAX_PATH],dest[MAX_PATH];
        if(!sd_join(source,from,entry.cFileName)||!sd_join(dest,to,entry.cFileName)||!CopyFileA(source,dest,TRUE)){ok=0;break;}
    }while(FindNextFileA(find,&entry));FindClose(find);return ok;
}
static int sd_meta_name(const char *dir,char *out,size_t capacity){
    char path[MAX_PATH];WCHAR text[128];DWORD size=0;if(!sd_join(path,dir,"SaveMeta.xbx"))return 0;
    HANDLE h=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE)return 0;
    int ok=ReadFile(h,text,sizeof text-2,&size,NULL)&&size>=12&&size%2==0;CloseHandle(h);if(!ok)return 0;
    text[size/2]=0;const WCHAR *value=text;if(*value==0xfeff)value++;
    if(wcsncmp(value,L"Name=",5))return 0;value+=5;size_t n=0;
    while(*value&&*value!='\r'&&*value!='\n'&&n+1<capacity){if(*value>127)return 0;out[n++]=(char)*value++;}out[n]=0;return n!=0;
}
static int sd_paths(const char *name,char *root,char *source,unsigned *count){
    const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";
    char relative[MAX_PATH],glob[MAX_PATH];if(snprintf(relative,sizeof relative,"%s\\UDATA\\4c41000f",base)>=MAX_PATH||!GetFullPathNameA(relative,MAX_PATH,root,NULL)||!sd_plain_dir(root)||!sd_join(glob,root,"*"))return 0;
    WIN32_FIND_DATAA entry;HANDLE find=FindFirstFileA(glob,&entry);if(find==INVALID_HANDLE_VALUE)return 0;
    unsigned matches=0;*count=0;source[0]=0;
    do{
        if(!strcmp(entry.cFileName,".")||!strcmp(entry.cFileName,".."))continue;
        if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||entry.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)continue;
        char path[MAX_PATH],current[64];if(!sd_join(path,root,entry.cFileName)||!sd_meta_name(path,current,sizeof current))continue;
        (*count)++;if(!_stricmp(name,current)){matches++;strcpy(source,path);}
    }while(FindNextFileA(find,&entry));FindClose(find);return matches==1;
}
static int sd_backup(const char *source,char *backup){
    const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";
    char parent[MAX_PATH],relative[MAX_PATH];static unsigned serial;
    if(snprintf(relative,sizeof relative,"%s\\SaveEditorBackups",base)>=MAX_PATH||!GetFullPathNameA(relative,MAX_PATH,parent,NULL))return 0;
    if(!CreateDirectoryA(parent,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;if(!sd_plain_dir(parent))return 0;
    for(unsigned i=0;i<100;i++){
        char leaf[80];snprintf(leaf,sizeof leaf,"%llu-%lu-%u",(unsigned long long)GetTickCount64(),GetCurrentProcessId(),++serial);
        if(!sd_join(backup,parent,leaf))return 0;
        if(CreateDirectoryA(backup,NULL))return sd_copy_files(source,backup);
        if(GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    }return 0;
}
static int sd_serialize(uint32_t manager,uint32_t full){
    uint32_t file=sd_stack+1024,archive=sd_stack+1280,session=manager+0x10c68,payload=session+0x38;
    sd_call(sub_0041F620,file,0);
    if(!(sd_call(sub_0041E550,file,2,payload,0x19a28u)&255)){sd_call(sub_0041EF00,file,0);return 0;}
    sd_call(sub_0041F930,archive,2,file,0u);
    int ok=(sd_call(sub_001DD790,full,2,archive,0u)&255)!=0;
    sd_call(sub_0041E610,file,0);
    uint32_t size=MEM32(file+0x10),bytes=MEM32(file+8);
    if(size>0x19a28||bytes<0x10000||bytes>0x4000000-size)ok=0;
    if(ok)memmove((void *)XBOX_PTR(payload),(void *)XBOX_PTR(bytes),size);
    sd_call(sub_0041F980,archive,0);sd_call(sub_0041EF00,file,0);
    if(!ok)return 0;
    memset((void *)XBOX_PTR(session+0x10),0,40);
    uint32_t short_sig=sd_stack+1536,full_sig=short_sig+32;
    if(!(sd_call(sub_00084640,MEM32(manager+0x2e054),3,short_sig,session,0x16e0u)&255)||
       !(sd_call(sub_00084640,MEM32(manager+0x2e054),3,full_sig,session,0x19a60u)&255))return 0;
    memcpy((void *)XBOX_PTR(session+0x24),(void *)XBOX_PTR(short_sig),20);
    memcpy((void *)XBOX_PTR(session+0x10),(void *)XBOX_PTR(full_sig),20);return 1;
}
/* XCreateSaveGame hashes the UTF-16 name modulo 2^48-59. Its reader
 * reconstructs this directory; enumerating SaveMeta alone is insufficient. */
static void sd_native_leaf(const char *name,char leaf[32]){
    uint64_t hash=0;for(const unsigned char *p=(const unsigned char *)name;*p;p++)hash=(hash*65536+*p)%0xffffffffffc5ULL;
    snprintf(leaf,32,"%012llX",(unsigned long long)hash);
}
static int sd_commit(uint32_t manager,const char *original,const char *name,int copy,int remove){
    char root[MAX_PATH],source[MAX_PATH],backup[MAX_PATH],target[MAX_PATH];unsigned count=0;
    if(!sd_paths(original,root,source,&count)){saved_error="The saved profile changed. Reopen this menu.";return 0;}
    if(copy&&count>=4){saved_error="All four profile slots are full. Delete a profile first.";return 0;}
    char destination[MAX_PATH],leaf[32];sd_native_leaf(name,leaf);
    if(!sd_join(destination,root,leaf))return 0;
    if(!remove&&strcmp(destination,source)&&GetFileAttributesA(destination)!=INVALID_FILE_ATTRIBUTES){saved_error="That profile name or save folder already exists.";return 0;}
    if(!sd_backup(source,backup)){saved_error="Could not back up the save. Nothing was changed.";return 0;}
    if(getenv("WRATH_TEST_SAVE_WRITE_FAILURE")){saved_error="Could not write the save. Nothing was changed.";return 0;}
    if(remove){
        char removed[MAX_PATH];if(!sd_join(removed,backup,"DeletedProfile"))return 0;
        return MoveFileExA(source,removed,MOVEFILE_WRITE_THROUGH)!=0;
    }
    strcpy(target,copy?backup:source);
    if(!sd_replace(target,"data.bin",(void *)XBOX_PTR(manager+0x10c68),0x19a60)){saved_error="Could not write the save. Nothing was changed.";return 0;}
    WCHAR meta[128];int length=swprintf(meta,128,L"\xfeffName=%hs\r\n",name);
    if(length<=0||!sd_replace(target,"SaveMeta.xbx",meta,(DWORD)length*2)){
        if(!copy){char old[MAX_PATH],live[MAX_PATH];sd_join(old,backup,"data.bin");sd_join(live,source,"data.bin");CopyFileA(old,live,FALSE);}
        saved_error="Could not update the profile name. The backup was retained.";return 0;
    }
    if(copy){
        if(!MoveFileExA(backup,destination,MOVEFILE_WRITE_THROUGH)){saved_error="Could not create the profile copy. The original is unchanged.";return 0;}
    }else if(strcmp(destination,source)&&!MoveFileExA(source,destination,MOVEFILE_WRITE_THROUGH)){
        char old[MAX_PATH],live[MAX_PATH];
        sd_join(old,backup,"data.bin");sd_join(live,source,"data.bin");CopyFileA(old,live,FALSE);
        sd_join(old,backup,"SaveMeta.xbx");sd_join(live,source,"SaveMeta.xbx");CopyFileA(old,live,FALSE);
        saved_error="Could not rename the save folder. The backup was retained.";return 0;
    }
    if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[SAVE EDIT COMMIT] source=%s target=%s copy=%d\n",original,name,copy);
    return 1;
}
