/* Real task and pipe code. Stub only CPU, mapping, memory and device hooks. */
#include "platform64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define irq64_save() 0ULL
#define irq64_restore(flags) ((void)(flags))
#include "../../arch/x86_64/platform/task64.c"
static struct cpu64_frame frames[TASK64_MAX];
static unsigned stacks,spaces;
static char screen[256];
static unsigned shown;
void console64_char(char c){assert(shown<sizeof screen);screen[shown++]=c;}
void console64_write(const char *s){while(*s)console64_char(*s++);}
void cpu64_set_rsp0(uint64_t x){(void)x;}
int cpu64_range_contains(uint64_t a,uint64_t b,uint64_t c,uint64_t n)
{return c>=a&&c<=b&&n<=b-c;}
uint64_t timer64_ticks(void){return 0;}
void vmm64_select_root(uint64_t r){(void)r;}
int vmm64_on_kernel_root(void){return 1;}
int vmm64_task_stack(unsigned i,uint64_t *a,uint64_t *b)
{*a=(uintptr_t)&frames[i];*b=*a+sizeof frames[i];stacks++;return 1;}
int vmm64_task_release(unsigned i){(void)i;assert(stacks);stacks--;return 1;}
int user64_space_load(struct user64_space *s,const void *data,size_t n,uint64_t *entry)
{if(!data||!n)return 0;s->root=++spaces;*entry=USER64_BASE+4096;return 1;}
void user64_space_destroy(struct user64_space *s){assert(spaces&&s->root);spaces--;s->root=0;}
void fd64_reap(unsigned i){(void)i;}
int user64_copy_from(const struct user64_space *s,void *dst,uint64_t src,size_t n)
{assert(s->root);if(!src)return 0;memcpy(dst,(void *)(uintptr_t)src,n);return 1;}
int user64_copy_to(const struct user64_space *s,uint64_t dst,const void *src,size_t n)
{assert(s->root);if(!dst)return 0;memcpy((void *)(uintptr_t)dst,src,n);return 1;}
static int send100(unsigned i,void *p,unsigned n){return transfer100(i,1,1,(uintptr_t)p,n);}
static int recv100(unsigned i,void *p,unsigned n){return transfer100(i,0,0,(uintptr_t)p,n);}
int main(void)
{
    defaults100(0);ready=1;
    unsigned char a[256],b[256];
    for(unsigned i=0;i<256;i++)a[i]=(unsigned char)i;
    assert(task64_create_user(a,1,0,0)==2&&task64_create_user(a,1,0,0)==3);
    close100(2,2);assert(!std100[2][2].kind&&std100[3][2].kind==SCREEN100);
    assert(transfer100(2,2,1,(uintptr_t)a,1)==-9);
    puts("PASS: Phase 91 descriptor isolation");
    assert(recv100(2,b,1)==0&&transfer100(3,2,1,(uintptr_t)"E",1)==1);
    assert(screen[0]=='E'&&transfer100(3,0,1,0,1)==-9);
    puts("PASS: Phase 92 standard streams");
    assert(connect100(2,3)&&!connect100(2,3));
    assert(send100(2,a,256)==256&&send100(2,a,1)==-11);
    assert(recv100(3,0,7)==-14&&recv100(3,b,99)==99);
    assert(send100(2,a,99)==99&&recv100(3,b,256)==256);
    for(unsigned i=0;i<256;i++)assert(b[i]==a[(i+99)%256]);
    puts("PASS: Phase 93 anonymous pipes");
    current=3;tasks[3].state=TASK64_RUNNING;
    struct cpu64_frame *r=&frames[3],*w=&frames[2];
    r->rax=USER64_READ;r->rdi=0;r->rsi=(uintptr_t)b;r->rdx=256;
    uint64_t rip=r->rip;
    assert(task100_io(r)==w&&current==2&&tasks[3].state==TASK64_BLOCKED&&r->rip==rip-2);
    assert(send100(2,a,256)==256&&tasks[3].state==TASK64_READY);
    w->rax=USER64_FILE_WRITE;w->rdi=1;w->rsi=(uintptr_t)a;w->rdx=1;
    assert(task100_io(w)==r&&tasks[2].state==TASK64_BLOCKED);
    assert(task100_io(r)==r&&r->rax==256&&tasks[2].state==TASK64_READY);
    assert(!memcmp(a,b,256));
    puts("PASS: Phase 94 blocking and wakeup");
    inherit100(4,3);
    assert(!std100[4][0].kind&&std100[4][2].kind==SCREEN100);
    assert(tasks[4].parent==3);release100(4);
    puts("PASS: Phase 95 handle inheritance");
    assert(send100(2,a,256)==256);
    tasks[2].state=TASK64_BLOCKED;tasks[2].channel=&links100[0];
    close100(3,0);
    assert(tasks[2].state==TASK64_READY&&send100(2,a,1)==-32);
    close100(2,1);defaults100(2);defaults100(3);assert(connect100(2,3));
    assert(send100(2,a,10)==10);close100(2,1);
    assert(recv100(3,b,12)==10&&recv100(3,b,1)==0);
    close100(3,0);defaults100(2);defaults100(3);assert(connect100(2,3));
    tasks[3].state=TASK64_BLOCKED;tasks[3].channel=&links100[0];
    close100(2,1);
    assert(tasks[3].state==TASK64_READY&&recv100(3,b,1)==0);
    tasks[3].state=TASK64_RUNNING;
    puts("PASS: Phase 96 EOF and peer close");
    struct user64_result result;
    assert(task100_parent()==0&&!task64_wait_user(2,&result));
    puts("PASS: Phase 97 parent ownership");
    current=0;tasks[2].state=tasks[3].state=TASK64_DONE;
    assert(task64_wait_user(2,&result)&&!task64_wait_user(2,&result));
    assert(task64_wait_user(3,&result)&&!spaces&&!stacks);
    puts("PASS: Phase 98 child collection");
    struct image100 list[3]={{a,1,0},{a,1,0},{0,0,0}};
    for(unsigned i=0;i<64;i++){
        assert(task100_pipeline(list,3)==125&&!spaces&&!stacks);
        for(unsigned j=0;j<TASK64_MAX;j++)assert(!links100[j].read&&!links100[j].write);
    }
    puts("PASS: Phase 99 pipeline rollback");
    return 0;
}
