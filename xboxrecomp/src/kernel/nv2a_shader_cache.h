/* Compiled DXBC is GPU independent. Key every compiler input so a renderer
 * update invalidates old entries automatically; never cache failed compiles. */
static uint64_t shader_hash(uint64_t hash,const void *data,size_t length)
{
    const unsigned char *bytes=data;
    while(length--){hash^=*bytes++;hash*=1099511628211ull;}return hash;
}
static HRESULT cached_compile_impl(const char *source,size_t length,
    const D3D_SHADER_MACRO *macros,const char *entry,const char *target,UINT flags,
    ID3DBlob **code,ID3DBlob **errors)
{
    uint64_t key=shader_hash(14695981039346656037ull,source,length);
    key=shader_hash(key,entry,strlen(entry)+1);key=shader_hash(key,target,strlen(target)+1);
    key=shader_hash(key,&flags,sizeof flags);
    for(const D3D_SHADER_MACRO *m=macros;m&&m->Name;m++){
        key=shader_hash(key,m->Name,strlen(m->Name)+1);
        if(m->Definition)key=shader_hash(key,m->Definition,strlen(m->Definition)+1);
    }
    char dir[MAX_PATH],path[MAX_PATH],temporary[MAX_PATH];
    const char *saves=getenv("WRATH_ONLINE_BASE_SAVES");
    if(!saves||!*saves)saves=getenv("WRATH_SAVE_DIR");
    if(!saves||!*saves)saves="SaveData";
    int usable=snprintf(dir,sizeof dir,"%s/ShaderCache",saves)<(int)sizeof dir;
    if(usable)usable=CreateDirectoryA(dir,NULL)||GetLastError()==ERROR_ALREADY_EXISTS;
    if(usable)usable=snprintf(path,sizeof path,"%s/%016llx.dxbc",dir,(unsigned long long)key)<(int)sizeof path;
    if(usable){
        FILE *file=fopen(path,"rb");
        if(file){
            uint64_t header[3];
            if(fread(header,sizeof header,1,file)==1&&header[0]==key&&header[1]>=32&&header[1]<=16*1024*1024&&
               SUCCEEDED(D3DCreateBlob((SIZE_T)header[1],code))){
                void *bytes=ID3D10Blob_GetBufferPointer(*code);
                int valid=fread(bytes,1,(size_t)header[1],file)==header[1]&&fgetc(file)==EOF&&
                    !memcmp(bytes,"DXBC",4)&&shader_hash(14695981039346656037ull,bytes,(size_t)header[1])==header[2];
                fclose(file);
                if(valid){fprintf(stderr,"[HWGPU] shader cache hit %s/%s\n",entry,target);return S_OK;}
                RELEASE(*code);
            }else fclose(file);
        }
    }
    HRESULT hr=D3DCompile(source,length,NULL,macros,NULL,entry,target,flags,0,code,errors);
    if(SUCCEEDED(hr)&&usable&&snprintf(temporary,sizeof temporary,"%s.%lu.tmp",path,GetCurrentProcessId())<(int)sizeof temporary){
        const void *bytes=ID3D10Blob_GetBufferPointer(*code);size_t size=ID3D10Blob_GetBufferSize(*code);
        uint64_t header[]={key,size,shader_hash(14695981039346656037ull,bytes,size)};
        FILE *file=fopen(temporary,"wb");
        if(file){int ok=fwrite(header,sizeof header,1,file)==1&&fwrite(bytes,1,size,file)==size;
            if(fclose(file))ok=0;
            if(ok)MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING);
            DeleteFileA(temporary);
        }
    }
    return hr;
}

static SRWLOCK shader_compile_lock=SRWLOCK_INIT;
static HRESULT cached_compile(const char *source,size_t length,const D3D_SHADER_MACRO *macros,const char *entry,const char *target,UINT flags,ID3DBlob **code,ID3DBlob **errors){
    AcquireSRWLockExclusive(&shader_compile_lock);
    HRESULT hr=cached_compile_impl(source,length,macros,entry,target,flags,code,errors);
    ReleaseSRWLockExclusive(&shader_compile_lock);return hr;
}
