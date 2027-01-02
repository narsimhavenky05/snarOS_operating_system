#include "user64.h"
#include "task64.h"
#include "platform64.h"
#include "console64.h"
#include "serial64.h"
#include "pmm64.h"
#include "vmm64.h"
static unsigned entries;
struct cpu64_frame *user64_syscall(struct cpu64_frame *f)
{
    const struct user64_space *s=task64_user_space(task64_current());
    if(!s||f->cs!=CPU64_USER_CODE_SELECTOR||f->ss!=CPU64_USER_DATA_SELECTOR)halt64();
    entries++;
    /* No raw user pointers; copy through supervisor aliases after validating
       all pages. Never format untrusted bytes as kernel log strings. */
    switch(f->rax){
    case USER64_WRITE:{
        char buf[256];
        if(f->rsi>sizeof buf){f->rax=(uint64_t)-22;break;}
        if(!user64_copy_from(s,buf,f->rdi,(size_t)f->rsi)){f->rax=(uint64_t)-14;break;}
        for(size_t i=0;i<f->rsi;i++){
            unsigned char c=(unsigned char)buf[i];
            if(task64_job_active()){
                task64_job_putchar(c=='\n'||(c>=32&&c<=126)?(char)c:'?');
                continue;
            }
            console64_char(c=='\n'||(c>=32&&c<=126)?(char)c:'?');
        }
        f->rax=f->rsi;break;
    }
    case USER64_EXIT:return task64_user_finish(f,1,f->rdi&255,0);
    case USER64_YIELD:f->rax=0;return task64_schedule(f,0);
    case USER64_GETPID:f->rax=task64_current();break;
    case USER64_TICKS:f->rax=timer64_ticks();break;
    case USER64_OPEN:case USER64_READ:case USER64_FILE_WRITE:case USER64_CLOSE:case USER64_SEEK:
        if(task64_job_active()){f->rax=(uint64_t)-1;break;}
        /* Interrupt gate already disabled IF. Switch to kernel root for storage. */
        vmm64_select_root(0);
        f->rax=fd64_syscall(s,f,task64_current());
        vmm64_select_root(s->root);break;
    default:f->rax=(uint64_t)-38;break;
    }
    return f;
}
static const void *image(size_t *bytes)
{
    uintptr_t first,last;
    __asm__ volatile("leaq user64_elf_start(%%rip),%0; leaq user64_elf_end(%%rip),%1":"=r"(first),"=r"(last));
    *bytes=last-first;return (const void *)first;
}
static int launch(uint64_t mode,uint64_t probe)
{
    size_t n;const void *p=image(&n);return task64_create_user(p,n,mode,probe);
}
int user64_run_hello(void)
{
    int id=launch(0,0);struct user64_result r={0};
    if(id<=0||!task64_wait_user((unsigned)id,&r)||r.kind!=1||r.value!=42)return 0;
    console64_write("Process exit: 42\n");return 1;
}
int user64_self_test(void)
{
    cpu64_user_prepare();
    struct pmm64_stats before,after;
    struct user64_result r={0};
    uint64_t f=irq64_save();
    if(!pmm64_stats(pmm64_boot_state(),&before)){irq64_restore(f);return 0;}
    uint64_t kernel_probe;__asm__ volatile("leaq user64_self_test(%%rip),%0":"=r"(kernel_probe));
    int a=launch(0,kernel_probe),b=launch(0,kernel_probe);
    const struct user64_space *sa=task64_user_space((unsigned)a),*sb=task64_user_space((unsigned)b);
    size_t n;const void *p=image(&n);struct user64_plan plan;
    int ok=a>0&&b>0&&sa&&sb&&sa->root!=sb->root&&user64_elf_plan(p,n,&plan);
    if(ok)for(unsigned i=0;i<plan.count;i++){
        uint64_t va=plan.seg[i].va;
        uint64_t x=user64_physical(sa,va),y=user64_physical(sb,va);
        if(!x||!y||x==y)ok=0;
    }
    irq64_restore(f);
    if(!ok||!task64_wait_user((unsigned)a,&r)||r.kind!=1||r.value!=42||
       !task64_wait_user((unsigned)b,&r)||r.kind!=1||r.value!=42||entries<16)return 0;
    serial64_write("SNAROS P31 RING3 OK\n");
    /* Three protection faults, forbidden I/O, deadline and stack guard.
       Check actual CPU fault vector/error, not just process failure. */
    const uint64_t kind[]={2,2,2,2,3,2},value[]={14,14,14,13,0,14},error[]={5,7,0x15,0,0,4};
    for(unsigned i=0;i<6;i++){
        int id=launch(i+1,kernel_probe);
        if(id<=0||!task64_wait_user((unsigned)id,&r)||r.kind!=kind[i]||r.value!=value[i]||r.error!=error[i]){
            serial64_write("SNAROS P35 USER TEST FAIL mode=");serial64_hex(i+1);
            serial64_write(" kind=");serial64_hex(r.kind);serial64_write(" value=");serial64_hex(r.value);
            serial64_write(" error=");serial64_hex(r.error);serial64_write("\n");return 0;
        }
    }
    serial64_write("SNAROS P32 ADDRESS ISOLATION OK\nSNAROS P33 SYSCALLS OK\nSNAROS P34 ELF64 LOAD OK\n");
    f=irq64_save();ok=pmm64_stats(pmm64_boot_state(),&after)&&after.free_frames==before.free_frames&&
        after.allocated_frames==before.allocated_frames&&pmm64_check(pmm64_boot_state());
    irq64_restore(f);
    if(!ok)return 0;
    serial64_write("SNAROS P35 PROCESS REAP OK\n");
    return 1;
}
