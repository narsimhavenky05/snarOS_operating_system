#include <sys/mman.h>
#define main old_ipc_tests
#include "../phase91-100/ipc.c"
#undef main
static const char *keys;
int keyboard64_get(void){return *keys?*keys++:-1;}
void console64_move(int n){(void)n;}
const char *storage64_cwd(void){return "/";}
int main(void)
{
    struct history51 h={0};
    char dst[128]={0};
    sid110=7;current=7;tasks[7].user.root=1;tasks[7].frame=&frames[7];
    defaults100(7);
    frames[7]=(struct cpu64_frame){.rax=USER64_READ,.rsi=(uintptr_t)dst,.rdx=2};
    assert(request110(&frames[7])&&tasks[7].state==TASK64_BLOCKED);
    current=0;keys="abx\bc\n";read110(7,&h);
    assert(frames[7].rax==2&&!memcmp(dst,"ab",2)&&tty.len==2);
    read110(7,&h);assert(!memcmp(dst,"c\n",2)&&!tty.len&&!strcmp(command110,"abc"));
    keys="\004";read110(7,&h);assert(!frames[7].rax);
    keys="\003";read110(7,&h);assert((long)frames[7].rax==-4);
    unsigned old=shown;
    tty.mode=2;keys="x\n";read110(7,&h);assert(shown==old+1&&*dst=='x');
    tty.mode=1;keys="r";read110(7,&h);assert(frames[7].rax==1&&*dst=='r');
    struct key64 k={0};key64_decode(&k,29);
    assert(key64_decode(&k,46)==3&&key64_decode(&k,32)==4);
    void *p=(void *)(uintptr_t)(USER64_TOP-4096);
    assert(mmap(p,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==p);
    struct arg110 a={3,"args\0one\0two"};
    assert(put110("OS","snarOS")&&startup110(7,&a));
    char **av=p,**ev=(void *)((char *)p+160);
    assert(!av[3]&&!strcmp(av[2],"two")&&!ev[1]&&!strcmp(ev[0],"OS=snarOS"));
    a.argc=17;assert(!startup110(7,&a));
    a.argc=1;memset(a.packed,'x',sizeof a.packed);assert(!startup110(7,&a));
    assert(!munmap(p,4096));
    puts("PASS tty, short reads, Ctrl+C/D, raw, hidden, argv and envp");
    return 0;
}
#include "storage64.h"
int vfs64_resolve(const char *a,const char *b,char out[VFS64_PATH_LIMIT+1])
{(void)a;(void)b;(void)out;return 0;}
int vfs64_list(const char *p,vfs64_visit_fn f,void *v)
{(void)p;(void)f;(void)v;return 0;}
