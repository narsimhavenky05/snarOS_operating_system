#include "storage64.h"
#ifdef SNAROS_ACCOUNT
#include "account120.h"
extern int pinned130(const char *);
#define ALLOW120(p,w) allow120(p,w)
#define PIN130(p) pinned130(p)
#else
#define ALLOW120(p,w) 1
#define PIN130(p) 0
#endif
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
int vfs64_lookup(const char *path,struct vfs64_node *n){return mounted&&ALLOW120(path,0)&&fat64_lookup(&mount,path,n);}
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
int vfs64_write(const char *p,const void *d,size_t n){return mounted&&ALLOW120(p,1)&&fat64_write_file(&mount,p,d,n);}
int vfs64_mkdir(const char *p){return mounted&&ALLOW120(p,1)&&fat64_mkdir(&mount,p);}
int vfs64_remove(const char *p,int dir){return mounted&&ALLOW120(p,1)&&!PIN130(p)&&fat64_remove(&mount,p,dir);}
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

int vfs64_create(const char *p,const void *d,size_t n){return mounted&&ALLOW120(p,1)&&fat64_create(&mount,p,d,n);}

#ifdef SNAROS_ACCOUNT
/* Only the account manager calls these. A failed lookup alone is not
   evidence that the disk is fresh. Require a successful directory scan. */
static __attribute__((used)) int auth_seen(void *ctx,const struct vfs64_node *n)
{
    unsigned i=0;
    while(n->name[i]&&n->name[i]=="AUTH.DAT"[i])i++;
    if(i==8&&!n->name[i])*(int *)ctx=1;
    return 1;
}
int load120(void *buf,unsigned bytes)
{
    struct vfs64_node node;
    if(!mounted)return -1;
    if(fat64_lookup(&mount,"/AUTH.DAT",&node))
        return !node.directory&&(node.size==bytes||node.size==528)&&
            fat64_read_file(&mount,&node,buf,bytes)?(node.size==bytes?1:2):-1;
    int seen=0;
    vfs64_visit_fn visit;
    __asm__ volatile("leaq auth_seen(%%rip),%0":"=r"(visit));
    if(!fat64_lookup(&mount,"/",&node)||!fat64_list(&mount,&node,visit,&seen)||seen)return -1;
    return 0;
}
int save120(const void *p,unsigned n,int create)
{
    return mounted&&(create?fat64_create(&mount,"/AUTH.DAT",p,n):fat64_write_file(&mount,"/AUTH.DAT",p,n));
}
#endif
