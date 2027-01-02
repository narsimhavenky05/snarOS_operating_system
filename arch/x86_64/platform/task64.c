#include "task64.h"
#include "platform64.h"
#include "vmm64.h"
#include "serial64.h"
#include "pmm64.h"
#include "heap64.h"
#include "console64.h"
#include "account120.h"
struct task {
    struct credential120 owner;
    uint64_t low,high,wake,runs;
    struct cpu64_frame *frame;
    const void *channel;
    void (*entry)(void);
    volatile unsigned state;
    struct user64_space user;
    struct user64_result result;
    unsigned budget,parent,piped;
};
static struct task tasks[TASK64_MAX];
static unsigned current,ready;
static unsigned prefer_high110;
struct output90 { unsigned active,used,overflow; char bytes[1024]; };
static struct output90 outputs90[TASK64_MAX];
int task64_job_active(void){return outputs90[current].active;}
void task64_job_putchar(char c)
{
    struct output90 *o=&outputs90[current];
    if(o->used<sizeof o->bytes)o->bytes[o->used++]=c;
    else o->overflow=1;
}
static volatile uint64_t preemptions,blocks;
#include "ipc100.inc"
static __attribute__((used)) void idle(void){for(;;)__asm__ volatile("sti; hlt":::"memory");}
void task64_yield(void){__asm__ volatile("int $0xf2":::"memory");}
static __attribute__((used,noreturn)) void task_trampoline(void)
{
    tasks[current].entry();
    (void)irq64_save();tasks[current].state=TASK64_DONE;task64_yield();halt64();
}
int task64_create(void (*fn)(void))
{
    if(!ready||!fn)return 0;
    uint64_t flags=irq64_save();unsigned i;
    for(i=1;i<TASK64_MAX;i++)if(tasks[i].state==TASK64_UNUSED)break;
    if(i==TASK64_MAX){irq64_restore(flags);return 0;}
    struct task *t=&tasks[i];
    if(!vmm64_task_stack(i,&t->low,&t->high)){irq64_restore(flags);return 0;}
    uint64_t sp=t->high-8,ip;
    __asm__ volatile("leaq task_trampoline(%%rip),%0":"=r"(ip));
    t->frame=(void *)(uintptr_t)(sp-sizeof(struct cpu64_frame));
    *t->frame=(struct cpu64_frame){.rip=ip,.cs=8,.ss=16,.rflags=0x202,.rsp=sp};
    t->entry=fn;t->state=TASK64_READY;irq64_restore(flags);return (int)i;
}
int task64_init(const struct boot64 *b)
{
    if(ready)return 0;
    tasks[0].low=b->stack_base;tasks[0].high=b->stack_base+b->stack_size;
    defaults100(0);tasks[0].state=TASK64_RUNNING;ready=1;
    void (*fn)(void);__asm__ volatile("leaq idle(%%rip),%0":"=r"(fn));
    return task64_create(fn)==1;
}
int task64_frame_valid(const struct cpu64_frame *f)
{
    const struct task *t=&tasks[current];
    if(!ready||!cpu64_range_contains(t->low,t->high,(uintptr_t)f,sizeof *f))return 0;
    if(t->user.root)return f->cs==CPU64_USER_CODE_SELECTOR&&f->ss==CPU64_USER_DATA_SELECTOR;
    return f->cs==8&&f->ss==16&&cpu64_range_contains(t->low,t->high,f->rsp,1);
}
struct cpu64_frame *task64_schedule(struct cpu64_frame *f,int timer)
{
    unsigned old=current;
    if(!task64_frame_valid(f))halt64();
    tasks[old].frame=f;
    /* A background process yielding on every dispatch must also use its budget. */
    if(tasks[old].user.root&&(timer||outputs90[old].active||tasks[old].piped)&&
       tasks[old].state==TASK64_RUNNING&&!--tasks[old].budget){
        tasks[old].result=(struct user64_result){3,0,0};tasks[old].state=TASK64_DONE;
    }
    if(tasks[old].state==TASK64_DONE&&tasks[old].user.root)release100(old);
    if(tasks[old].state==TASK64_RUNNING)tasks[old].state=TASK64_READY;
    uint64_t now=timer64_ticks();
    for(unsigned i=0;i<TASK64_MAX;i++)
        if(tasks[i].state==TASK64_SLEEP&&(int64_t)(now-tasks[i].wake)>=0)tasks[i].state=TASK64_READY;
    /* Idle is only selected if no ordinary task is runnable. */
    unsigned next=1;
    for(unsigned i=1;i<=TASK64_MAX;i++){
        unsigned j=(old+i)%TASK64_MAX;
        if(j!=1&&tasks[j].state==TASK64_READY){next=j;break;}
    }
    if(tasks[next].state!=TASK64_READY||!tasks[next].frame)halt64();
    current=next;tasks[next].state=TASK64_RUNNING;tasks[next].runs++;
    if(timer&&next!=old)preemptions++;
    cpu64_set_rsp0(tasks[next].high);
    vmm64_select_root(tasks[next].user.root);
    return tasks[next].frame;
}
void task64_sleep(uint64_t ticks)
{
    if(!ticks){task64_yield();return;}
    if(ticks>INT64_MAX)return;
    uint64_t f=irq64_save();tasks[current].wake=timer64_ticks()+ticks;
    tasks[current].state=TASK64_SLEEP;task64_yield();irq64_restore(f);
}
unsigned task64_current(void){return current;}
void task64_block(const void *channel)
{
    /* Contract: IF=0, predicate checked under same critical section. */
    if(!channel||current==1)halt64();
    blocks++;tasks[current].channel=channel;tasks[current].state=TASK64_BLOCKED;task64_yield();
    tasks[current].channel=0;
}
unsigned task64_wake(const void *channel)
{
    for(unsigned i=0;i<TASK64_MAX;i++)if(tasks[i].state==TASK64_BLOCKED&&tasks[i].channel==channel){
        tasks[i].state=TASK64_READY;return 1;
    }
    return 0;
}
unsigned task64_snapshot(struct task64_info *out)
{
    uint64_t f=irq64_save();unsigned n=0;
    for(unsigned i=0;i<TASK64_MAX;i++){out[i].state=tasks[i].state;out[i].runs=tasks[i].runs;if(tasks[i].state)n++;}
    irq64_restore(f);return n;
}
uint64_t task64_preemptions(void){return preemptions;}
static struct sem64 gate;
static struct mutex64 mutex;
static volatile unsigned a_seen,b_seen,done,shared,reused;
static __attribute__((used)) void worker_a(void)
{
    a_seen=1;while(!b_seen)__asm__ volatile("pause");
    if(!mutex64_lock(&mutex))halt64();
    shared++;task64_sleep(3);shared++;if(!mutex64_unlock(&mutex))halt64();
    task64_sleep(4);
    if(!sem64_signal(&gate))halt64();
    uint64_t f=irq64_save();done++;irq64_restore(f);
}
static __attribute__((used)) void worker_b(void)
{
    b_seen=1;while(!a_seen)__asm__ volatile("pause");
    /* Wait on the owner's mutex while it sleeps. */
    while(shared==0)__asm__ volatile("pause");
    if(!mutex64_lock(&mutex))halt64();
    shared++;if(!mutex64_unlock(&mutex))halt64();
    sem64_wait(&gate);
    uint64_t f=irq64_save();done++;irq64_restore(f);
}
static __attribute__((used)) void worker_reuse(void)
{
    volatile uint8_t *p=kmalloc(64);if(!p)halt64();p[0]=0x42;task64_sleep(1);
    if(p[0]!=0x42)halt64();
    kfree((void *)p);reused=1;
}
static int reap(unsigned id)
{
    uint64_t f=irq64_save();
    if(id<2||id>=TASK64_MAX||id==current||tasks[id].state!=TASK64_DONE){irq64_restore(f);return 0;}
    if(tasks[id].user.root){release100(id);fd64_reap(id);user64_space_destroy(&tasks[id].user);}
    if(!vmm64_task_release(id))halt64();
    tasks[id]=(struct task){0};irq64_restore(f);return 1;
}
int task64_self_test(void)
{
    void (*a)(void),(*b)(void);
    __asm__ volatile("leaq worker_a(%%rip),%0; leaq worker_b(%%rip),%1":"=r"(a),"=r"(b));
    struct pmm64_stats before,after;
    if(!pmm64_stats(pmm64_boot_state(),&before)||task64_create(a)!=2||task64_create(b)!=3)return 0;
    timer64_start();__asm__ volatile("sti":::"memory");
    uint64_t start=timer64_ticks();
    /* Bootstrap stays runnable, so a failed worker cannot strand it. */
    for(unsigned long i=0;i<200000000ul&&(done!=2||tasks[2].state!=TASK64_DONE||tasks[3].state!=TASK64_DONE)&&timer64_ticks()-start<400;i++)__asm__ volatile("pause");
    if(done!=2||shared!=3||!a_seen||!b_seen||preemptions<2||blocks<2||timer64_ticks()-start<3)return 0;
    if(!reap(2)||!reap(3))return 0;
    void (*fn)(void);__asm__ volatile("leaq worker_reuse(%%rip),%0":"=r"(fn));
    if(task64_create(fn)!=2)return 0;
    for(unsigned long i=0;i<100000000ul&&tasks[2].state!=TASK64_DONE&&timer64_ticks()-start<400;i++)__asm__ volatile("pause");
    if(!reused||!reap(2))return 0;
    uint64_t f=irq64_save();int ok=pmm64_stats(pmm64_boot_state(),&after)&&before.free_frames==after.free_frames&&before.allocated_frames==after.allocated_frames;irq64_restore(f);
    if(!ok)return 0;
    serial64_write("SNAROS P25 TIMER IRQ OK\nSNAROS P25 TICKS ");serial64_write("0x");serial64_hex(timer64_ticks()-start);serial64_write("\n");
    serial64_write("SNAROS P26 GUARDED TASKS OK\nSNAROS P27 PREEMPTION OK\nSNAROS P27 SWITCHES ");serial64_write("0x");serial64_hex(preemptions);serial64_write("\n");
    serial64_write("SNAROS P28 SYNC OK\nSNAROS P28 BLOCKS ");serial64_write("0x");serial64_hex(blocks);serial64_write("\n");
    return 1;
}

int task64_create_user(const void *elf,size_t bytes,uint64_t mode,uint64_t probe)
{
    uint64_t f=irq64_save(),entry;unsigned i;
    if(!ready||!vmm64_on_kernel_root()){irq64_restore(f);return 0;}
    if(prefer_high110&&tasks[TASK64_MAX-1].state==TASK64_UNUSED)i=TASK64_MAX-1;
    else for(i=2;i<TASK64_MAX;i++)if(tasks[i].state==TASK64_UNUSED)break;
    if(i==TASK64_MAX){irq64_restore(f);return 0;}
    struct task *t=&tasks[i];
    if(!vmm64_task_stack(i,&t->low,&t->high)){irq64_restore(f);return 0;}
    if(!user64_space_load(&t->user,elf,bytes,&entry)){
        if(!vmm64_task_release(i))halt64();
        *t=(struct task){0};irq64_restore(f);return 0;
    }
    t->frame=(void *)(uintptr_t)(t->high-sizeof(struct cpu64_frame));
    *t->frame=(struct cpu64_frame){.rip=entry,.cs=CPU64_USER_CODE_SELECTOR,.ss=CPU64_USER_DATA_SELECTOR,
        .rflags=0x202,.rsp=USER64_TOP-16,.rdi=mode,.rsi=probe};
    inherit100(i,current);
#ifdef SNAROS_ACCOUNT
    t->owner=current?tasks[current].owner:active120();
#endif
    t->budget=200;t->state=TASK64_READY;irq64_restore(f);return (int)i;
}
const struct user64_space *task64_user_space(unsigned id)
{
    if(id>=TASK64_MAX||!tasks[id].user.root)return 0;
    return &tasks[id].user;
}
struct cpu64_frame *task64_user_finish(struct cpu64_frame *f,uint64_t kind,uint64_t value,uint64_t error)
{
    if(!tasks[current].user.root||!task64_frame_valid(f))halt64();
    tasks[current].result=(struct user64_result){kind,value,error};
    tasks[current].state=TASK64_DONE;return task64_schedule(f,0);
}
int task64_wait_user(unsigned id,struct user64_result *out)
{
    if(!out||!vmm64_on_kernel_root()||id<2||id>=TASK64_MAX||id==current||!tasks[id].user.root||tasks[id].parent!=current)return 0;
    while(tasks[id].state!=TASK64_DONE)task64_sleep(1);
    uint64_t f=irq64_save();*out=tasks[id].result;
    int ok=reap(id);irq64_restore(f);
    if(ok&&outputs90[id].active){
        struct output90 *o=&outputs90[id];
        for(unsigned i=0;i<o->used;i++)console64_char(o->bytes[i]);
        if(o->overflow)console64_write("\n[output truncated]\n");
        o->active=o->used=o->overflow=0;
    }
    return ok;
}

int task64_job_start(const void *elf,size_t size,int paused)
{
    uint64_t flags=irq64_save();
    int id=task64_create_user(elf,size,0,0);
    if(id>=2){
        outputs90[id].active=1;
        if(paused)tasks[id].state=TASK64_STOPPED;
    }
    irq64_restore(flags);
    return id;
}
/* 0 wait, 1 stop, 2 resume, 3 terminate, 4 resume and join. */
int task64_job_control(unsigned id,unsigned action)
{
    if(id<2||id>=TASK64_MAX||id==current)return 0;
    uint64_t flags=irq64_save();
    struct task *t=&tasks[id];
    int ok=0;
    if(outputs90[id].active&&t->user.root&&t->parent==current){
        unsigned s=t->state;
        if(action==1&&s==TASK64_READY){t->state=TASK64_STOPPED;ok=1;}
        if((action==2||action==4)&&s==TASK64_STOPPED){t->state=TASK64_READY;ok=1;}
        if(action==3&&(s==TASK64_READY||s==TASK64_STOPPED)){
            t->result=(struct user64_result){4,137,0};t->state=TASK64_DONE;ok=1;
        }
        if((action==0||action==4)&&(s==TASK64_READY||s==TASK64_DONE))ok=1;
    }
    irq64_restore(flags);
    return ok;
}

/* Publish the whole foreground group together. No intermediate child can run
   before all loads and bindings have succeeded. */
int task100_pipeline(const struct image100 *images,unsigned count)
{
    if(!images||count<2||count>4||current!=0)return 125;
    unsigned ids[4],made=0;
    uint64_t flags=irq64_save();
    for(unsigned i=0;i<count;i++){
        int id=task64_create_user(images[i].data,images[i].bytes,images[i].mode,0);
        if(!id)goto rollback;
        ids[made++]=(unsigned)id;
        tasks[id].piped=1;
        tasks[id].budget=1024;
        if(i&&!connect100(ids[i-1],ids[i]))goto rollback;
    }
    irq64_restore(flags);
    int status=0;
    for(unsigned i=0;i<count;i++){
        struct user64_result result;
        if(!task64_wait_user(ids[i],&result)||result.kind!=1)status=125;
        else if(i==count-1&&!status)status=(int)result.value;
    }
    return status;
rollback:
    while(made){
        unsigned id=ids[--made];
        tasks[id].state=TASK64_DONE;
        if(!reap(id))halt64();
    }
    irq64_restore(flags);
    return 125;
}
#include "bridge110.inc"

#ifdef SNAROS_ACCOUNT
struct credential120 caller120(void){return current?tasks[current].owner:active120();}
void cleanjobs120(void)
{
    uint64_t flags=irq64_save();
    for(unsigned i=2;i<TASK64_MAX;i++)if(outputs90[i].active){
        tasks[i].state=TASK64_DONE;
        if(!reap(i))halt64();
        outputs90[i]=(struct output90){0};
    }
    irq64_restore(flags);
}
#endif
