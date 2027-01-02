/* Single-CPU broker. Only task zero services the private session channel.
   Blocked frames stay on their own kernel stacks until the reply. */
#include "abi110.h"
#include "catalog110.h"
#include "shell51.h"
#include "shell55.h"
extern const char *shell110_var(const char *);
static unsigned sid110,ids110[4],live110;
static struct env110 env;
static struct launch110 launch;
static struct tty110 {
    struct edit55 edit;
    unsigned mode,offset,len;
    char pending[128];
} tty;
static char command110[128];

static unsigned len110(const char *s){unsigned n=0;while(s[n])n++;return n;}
static int eq110(const char *a,const char *b)
{
    while(*a&&*a==*b){a++;b++;}
    return *a==*b;
}
static int put110(const char *key,const char *value)
{
    unsigned n=len110(key),m=len110(value);
    if(!n||n+m>126)return 0;
    for(unsigned i=0;i<ENV110;i++){
        char *s=env.entry[i];
        unsigned j=0;
        while(j<n&&s[j]==key[j])j++;
        if(s[0]&&(j!=n||s[j]!='='))continue;
        for(j=0;j<n;j++)s[j]=key[j];
        s[n]='=';
        for(j=0;j<=m;j++)s[n+1+j]=value[j];
        return 1;
    }
    return 0;
}
static int startup110(unsigned id,const struct arg110 *a)
{
    const uint64_t base=USER64_TOP-4096;
    struct task *t=&tasks[id];
    uint64_t av[ARG110+1]={0},ev[ENV110+1]={0};
    unsigned off=0;
    if(!a->argc||a->argc>ARG110)return 0;
    for(unsigned i=0;i<a->argc;i++){
        av[i]=base+320+off;
        while(off<sizeof a->packed&&a->packed[off])off++;
        if(off==sizeof a->packed)return 0;
        off++;
    }
    for(unsigned i=0;i<ENV110&&env.entry[i][0];i++){
        ev[i]=base+512+i*128;
        if(!user64_copy_to(&t->user,ev[i],env.entry[i],len110(env.entry[i])+1))return 0;
    }
    if(!user64_copy_to(&t->user,base,av,sizeof av)||
       !user64_copy_to(&t->user,base+160,ev,sizeof ev)||
       !user64_copy_to(&t->user,base+320,a->packed,off))return 0;
    t->frame->rdi=a->argc;t->frame->rsi=base;t->frame->rdx=base+160;t->frame->rsp=base;
    return 1;
}
static int create110(struct arg110 *a,int shell)
{
    uintptr_t first,last;
    unsigned n=0;
    while(n<sizeof a->packed&&a->packed[n])n++;
    if(!n||n==sizeof a->packed)return 0;
#define IMAGE110(name) __asm__ volatile("leaq app_" #name "_start(%%rip),%0; leaq app_" #name "_end(%%rip),%1":"=r"(first),"=r"(last))
#define PICK110(name,id) if(eq110(a->packed,"/usr/bin/" #name ".elf")){IMAGE110(name);}else
    if(shell){IMAGE110(shell);}
    else APPS110(PICK110) {return 0;}
#undef PICK110
#undef IMAGE110
    prefer_high110=shell;
    unsigned id=task64_create_user((const void *)first,last-first,0,0);
    prefer_high110=0;
    if(id&&!startup110(id,a)){
        tasks[id].state=TASK64_DONE;
        if(!reap(id))halt64();
        return 0;
    }
    return id;
}
static void cancel110(void)
{
    while(live110){
        unsigned id=ids110[--live110];
        tasks[id].state=TASK64_DONE;
        if(!reap(id))halt64();
    }
    tty=(struct tty110){0};
}
static int spawn110(struct cpu64_frame *f)
{
    if(live110||f->rsi!=sizeof launch||f->rdi>USER64_TOP-sizeof launch)return -22;
    for(unsigned i=0;i<sizeof launch;i+=256){
        unsigned n=sizeof launch-i;
        if(!user64_copy_from(&tasks[sid110].user,(char *)&launch+i,f->rdi+i,n>256?256:n))return -14;
    }
    if(!launch.count||launch.count>4)return -22;
    uint64_t flags=irq64_save();
    for(unsigned i=0;i<launch.count;i++){
        unsigned id=create110(&launch.stage[i],0);
        if(!id)goto fail;
        ids110[live110++]=id;
        tasks[id].budget=1024;
        tasks[id].piped=launch.count>1;
        if(i&&!connect100(ids110[i-1],id))goto fail;
    }
    tty=(struct tty110){0};
    irq64_restore(flags);return ids110[0];
fail:
    cancel110();irq64_restore(flags);return -12;
}
int request110(struct cpu64_frame *f)
{
    if(!sid110)return 0;
    int shell=current==sid110;
    int front=live110&&current==ids110[0];
    if(!shell&&!front)return 0;
    if(!(f->rax==USER64_READ&&!f->rdi&&std100[current][0].kind==EOF100)&&
       !(shell&&f->rax>=LEGACY110&&f->rax<=STATUS110)&&!(front&&f->rax==MODE110))return 0;
    tasks[current].channel=&tty;tasks[current].state=TASK64_BLOCKED;blocks++;
    return 1;
}
static void reply110(unsigned id,long result)
{
    uint64_t flags=irq64_save();
    struct task *t=&tasks[id];
    t->frame->rax=result;t->channel=0;
    if(id==sid110)t->budget=200;
    t->state=TASK64_READY;
    irq64_restore(flags);
}
static void read110(unsigned id,struct history51 *history)
{
    struct task *t=&tasks[id];
    struct cpu64_frame *f=t->frame;
    struct edit55 *e=&tty.edit;
    if(!f->rdx||f->rdx>256){reply110(id,f->rdx?-22:0);return;}
    while(!tty.len){
        int c=keyboard64_get();
        if(c<0)return;
        if(tty.mode==1){
            tty.pending[0]=(char)c;tty.len=1;break;
        }
        if(c==3){
            if(tty.mode!=2)edit55_end(e);
            console64_write("^C\n");tty=(struct tty110){0};
            if(id==sid110)reply110(id,-4);
            else{
                uint64_t flags=irq64_save();
                for(unsigned i=0;i<live110;i++){
                    unsigned j=ids110[i];
                    tasks[j].result=(struct user64_result){1,130,0};
                    tasks[j].state=TASK64_DONE;release100(j);
                }
                irq64_restore(flags);
            }
            return;
        }
        if(c=='\n'||c==4){
            if(tty.mode!=2)edit55_end(e);
            console64_char('\n');
            if(id==sid110){
                history51_copy(command110,e->text);
                history51_add(history,e->text);
            }
            for(unsigned i=0;i<e->len;i++)tty.pending[i]=e->text[i];
            tty.len=e->len;
            if(c=='\n')tty.pending[tty.len++]='\n';
            *e=(struct edit55){0};
            if(!tty.len){reply110(id,0);return;}
        }else if(tty.mode==2){
            if(c=='\b'&&e->len)e->len--;
            if(c==KEY64_KILL_LINE)e->len=0;
            if(c>=32&&c<=126&&e->len<127)e->text[e->len++]=c;
            e->text[e->len]=0;
        }else if(id==sid110&&(c==KEY64_UP||c==KEY64_DOWN)){
            const char *s=history51_nav(history,e->text,c==KEY64_UP);
            if(s)edit55_replace(e,s);
        }else edit55_key(e,c);
    }
    unsigned n=f->rdx<tty.len?(unsigned)f->rdx:tty.len;
    if(!user64_copy_to(&t->user,f->rsi,tty.pending+tty.offset,n)){reply110(id,-14);return;}
    tty.len-=n;tty.offset=tty.len?tty.offset+n:0;
    reply110(id,n);
}
static void serve110(unsigned id,struct history51 *history)
{
    struct task *t=&tasks[id];
    if(t->state!=TASK64_BLOCKED||t->channel!=&tty)return;
    struct cpu64_frame *f=t->frame;
    long rc=-22;
    if(id==sid110&&live110&&f->rax!=WAIT110){reply110(id,-16);return;}
    switch(f->rax){
    case USER64_READ:read110(id,history);return;
    case MODE110:if(f->rdi<=2){tty.mode=f->rdi;rc=0;}break;
    case LEGACY110:
        if(!command120(command110))shell55_line(command110);
        command110[0]=0;
        if(ended120()){
            uint64_t flags=irq64_save();
            t->result=(struct user64_result){1,0,0};
            t->state=TASK64_DONE;
            irq64_restore(flags);return;
        }
        rc=0;break;
    case SPAWN110:rc=spawn110(f);break;
    case WAIT110:
        if(!live110||f->rdi!=ids110[0])break;
        for(unsigned i=0;i<live110;i++)if(tasks[ids110[i]].state!=TASK64_DONE)return;
        rc=0;
        for(unsigned i=0;i<live110;i++){
            struct user64_result r;
            if(!task64_wait_user(ids110[i],&r)||r.kind!=1)rc=125;
            else if(!rc&&i+1==live110)rc=r.value;
        }
        live110=0;tty=(struct tty110){0};break;
    case EXPORT110:{
        char key[16];
        if(!user64_copy_from(&t->user,key,f->rdi,sizeof key))break;
        unsigned i=0;while(i<16&&key[i])i++;
        if(i==16||eq110(key,"PWD")||eq110(key,"USER")||eq110(key,"HOME"))break;
        const char *v=shell110_var(key);
        if(v&&user64_copy_to(&t->user,f->rsi,v,len110(v)+1)&&put110(key,v))rc=0;
        break;
    }
    case CWD110:{
        const char *cwd=storage64_cwd();
        if(put110("PWD",cwd)&&user64_copy_to(&t->user,f->rdi,cwd,len110(cwd)+1))rc=0;
        break;
    }
    case STATUS110:shell90_result(f->rdi&255);rc=0;break;
    }
    reply110(id,rc);
}
void session110(struct history51 *history)
{
    struct arg110 shell={1,"/usr/bin/shell.elf"};
    env=(struct env110){0};tty=(struct tty110){0};command110[0]=0;
    put110("OS","snarOS");put110("ARCH","x86_64");put110("HOME",home120());put110("USER",name120());
    put110("PATH","/usr/bin:/bin");put110("SHELL",shell.packed);put110("PWD",storage64_cwd());
    uint64_t flags=irq64_save();
    sid110=create110(&shell,1);
    irq64_restore(flags);
    if(sid110){
        while(tasks[sid110].state!=TASK64_DONE){
            if(live110)serve110(ids110[0],history);
            serve110(sid110,history);
            task64_sleep(1);
        }
        flags=irq64_save();cancel110();unsigned id=sid110;sid110=0;irq64_restore(flags);
        struct user64_result result;
        if(!task64_wait_user(id,&result))halt64();
    }
    if(ended120())return;
    if(active120().uid){char end[]="logout";command120(end);return;}
    console64_write("Kernel recovery shell. Type ushell to restart.\n");
}
