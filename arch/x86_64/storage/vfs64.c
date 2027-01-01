#include "storage64.h"
static struct fat64 mount;
static int mounted;
static unsigned kind;
int vfs64_mount(const struct block64 *disk)
{
    if(mounted||!disk)return 0;
    struct partition64 p;int result=partition64_find(disk,&p);
    if(result<0||!fat64_mount(&mount,disk,result?p.first:0,result?p.count:disk->sectors))return 0;
    kind=result?p.kind:0;mounted=1;return 1;
}
int vfs64_lookup(const char *path,struct vfs64_node *n){return mounted&&fat64_lookup(&mount,path,n);}
int vfs64_list(const char *path,vfs64_visit_fn visit,void *ctx)
{
    struct vfs64_node n;
    return vfs64_lookup(path,&n)&&fat64_list(&mount,&n,visit,ctx);
}
int vfs64_read_range(const struct vfs64_node *n,size_t offset,void *p,size_t bytes)
{return mounted&&fat64_read_range(&mount,n,offset,p,bytes);}
int vfs64_read(const struct vfs64_node *n,void *p,size_t bytes)
{return mounted&&fat64_read_file(&mount,n,p,bytes);}
int vfs64_writable(void){return mounted&&mount.writable;}
unsigned vfs64_partition(void){return kind;}
int vfs64_write(const char *p,const void *d,size_t n){return mounted&&fat64_write_file(&mount,p,d,n);}
int vfs64_mkdir(const char *p){return mounted&&fat64_mkdir(&mount,p);}
int vfs64_remove(const char *p,int dir){return mounted&&fat64_remove(&mount,p,dir);}
static int add_path(const char *p,char *out,unsigned *len,unsigned *depth)
{
    unsigned consumed=0;
    while(*p){
        if(*p=='/'){p++;if(++consumed>VFS64_PATH_LIMIT)return 0;continue;}
        const char *first=p;unsigned n=0;
        while(*p&&*p!='/'){p++;if(++n>26||++consumed>VFS64_PATH_LIMIT)return 0;}
        if(n==1&&first[0]=='.')continue;
        if(n==2&&first[0]=='.'&&first[1]=='.'){
            if(*depth){while(*len>1&&out[*len-1]!='/')(*len)--;if(*len>1)(*len)--;(*depth)--;}
            continue;
        }
        if(*depth==8||*len+n+(*len>1)>VFS64_PATH_LIMIT)return 0;
        unsigned base=0,ext=0,dot=0;
        if(*len>1)out[(*len)++]='/';
        for(unsigned i=0;i<n;i++){
            unsigned c=(unsigned char)first[i];if(c>='a'&&c<='z')c-=32;
            if(c=='.'){if(dot||!base||i+1==n)return 0;dot=1;}
            else {
                if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;
                if(dot){if(++ext>24)return 0;}else if(++base>26)return 0;
            }
            out[(*len)++]=(char)c;
        }
        (*depth)++;
    }
    return 1;
}
int vfs64_resolve(const char *cwd,const char *path,char out[VFS64_PATH_LIMIT+1])
{
    if(!cwd||*cwd!='/'||!path||!out)return 0;
    char buf[VFS64_PATH_LIMIT+1];unsigned n=1,depth=0;buf[0]='/';
    if((*path!='/'&&!add_path(cwd,buf,&n,&depth))||!add_path(path,buf,&n,&depth))return 0;
    buf[n]=0;for(unsigned i=0;i<=n;i++)out[i]=buf[i];return 1;
}

int vfs64_create(const char *p,const void *d,size_t n){return mounted&&fat64_create(&mount,p,d,n);}
