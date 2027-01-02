#include "user64.h"
#include "account120.h"
#include "task64.h"
#include "storage64.h"
#include "heap64.h"
#define FD_COUNT 4u
struct fd64 {uint8_t *data;size_t size,pos;unsigned write;char path[VFS64_PATH_LIMIT+1];};
static struct fd64 handles[TASK64_MAX][FD_COUNT];
static int eq(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static uint64_t error(int n){return (uint64_t)-(int64_t)n;}
static void release(struct fd64 *h){if(h->data)kfree(h->data);*h=(struct fd64){0};}
void fd64_reap(unsigned id)
{
    if(id<TASK64_MAX)for(unsigned i=0;i<FD_COUNT;i++)release(&handles[id][i]);
}
uint64_t fd64_syscall(const struct user64_space *s,struct cpu64_frame *f,unsigned id)
{
    if(id>=TASK64_MAX||!s||!f)return error(22);
    if(f->rax==USER64_OPEN){
        if(!f->rsi||f->rsi>VFS64_PATH_LIMIT||f->rdx>1)return error(22);
        char raw[VFS64_PATH_LIMIT+1],path[VFS64_PATH_LIMIT+1];
        if(!user64_copy_from(s,raw,f->rdi,(size_t)f->rsi))return error(14);
        for(unsigned i=0;i<f->rsi;i++)if(!raw[i])return error(22);
        raw[f->rsi]=0;
        if(raw[0]!='/'||!vfs64_resolve("/",raw,path)||!path[1])return error(22);
#ifdef SNAROS_ACCOUNT
        if(!allow120(path,(int)f->rdx))return error(13);
#endif
        unsigned i;for(i=0;i<FD_COUNT;i++)if(!handles[id][i].data)break;
        if(i==FD_COUNT)return error(24);
        struct vfs64_node n;int exists=vfs64_lookup(path,&n);
        unsigned wr=(unsigned)f->rdx;
        if(exists&&n.directory)return error(21);
        if(wr){
            if(!vfs64_writable())return error(30);
            for(unsigned a=0;a<TASK64_MAX;a++)for(unsigned b=0;b<FD_COUNT;b++)
                if(handles[a][b].data&&handles[a][b].write&&eq(handles[a][b].path,path))return error(16);
        }else if(!exists)return error(2);
        size_t bytes=wr?VFS64_FILE_LIMIT:n.size;
        if(bytes>VFS64_FILE_LIMIT)return error(27);
        uint8_t *data=kmalloc(bytes?bytes:1);if(!data)return error(12);
        if(!wr&&!vfs64_read(&n,data,bytes)){kfree(data);return error(5);}
        struct fd64 *h=&handles[id][i];h->data=data;h->size=wr?0:bytes;h->pos=0;h->write=wr;
        for(unsigned j=0;;j++){h->path[j]=path[j];if(!path[j])break;}
        return i+3;
    }
    if(f->rdi<3||f->rdi>=3+FD_COUNT)return error(9);
    struct fd64 *h=&handles[id][f->rdi-3];if(!h->data)return error(9);
    switch(f->rax){
    case USER64_READ:{
        if(h->write)return error(9);
        if(f->rdx>256)return error(22);
        size_t n=(size_t)f->rdx;if(n>h->size-h->pos)n=h->size-h->pos;
        if(n&&!user64_copy_to(s,f->rsi,h->data+h->pos,n))return error(14);
        h->pos+=n;return n;
    }
    case USER64_FILE_WRITE:{
        if(!h->write)return error(9);
        if(f->rdx>256||f->rdx>VFS64_FILE_LIMIT-h->pos)return error(22);
        size_t n=(size_t)f->rdx;
        if(n&&!user64_copy_from(s,h->data+h->pos,f->rsi,n))return error(14);
        h->pos+=n;if(h->pos>h->size)h->size=h->pos;return n;
    }
    case USER64_SEEK:
        if(f->rsi>h->size)return error(22);
        h->pos=(size_t)f->rsi;return h->pos;
    case USER64_CLOSE:{
        int ok=!h->write||vfs64_write(h->path,h->data,h->size);
        release(h);return ok?0:error(5);
    }
    default:return error(38);
    }
}
