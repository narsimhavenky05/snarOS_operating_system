/* Single CPU. All endpoint changes and sleep decisions happen with IF clear.
   A pipeline has one reader and one writer on each edge. */
enum { CLOSED100, EOF100, SCREEN100, IN100, OUT100 };
struct end100 { unsigned kind,slot; };
struct pipe100 {
    unsigned read,write,head,used;
    uint8_t bytes[256];
};
static struct pipe100 links100[TASK64_MAX];
static struct end100 std100[TASK64_MAX][3];

static void defaults100(unsigned id)
{
    std100[id][0]=(struct end100){EOF100,0};
    std100[id][1]=std100[id][2]=(struct end100){SCREEN100,0};
}
static void inherit100(unsigned id,unsigned owner)
{
    tasks[id].parent=owner;
    for(unsigned i=0;i<3;i++){
        struct end100 e=std100[owner][i];
        /* Fresh child receives only the shell's inheritable standard handles. */
        std100[id][i]=e.kind<=SCREEN100?e:(struct end100){0};
    }
}
static int connect100(unsigned a,unsigned b)
{
    if(a==b||a>=TASK64_MAX||b>=TASK64_MAX||
       std100[a][1].kind!=SCREEN100||std100[b][0].kind!=EOF100)return 0;
    for(unsigned i=0;i<TASK64_MAX;i++){
        struct pipe100 *p=&links100[i];
        if(p->read||p->write)continue;
        p->read=p->write=1;p->head=p->used=0;
        std100[a][1]=(struct end100){OUT100,i};
        std100[b][0]=(struct end100){IN100,i};
        return 1;
    }
    return 0;
}
static void close100(unsigned id,unsigned fd)
{
    struct end100 e=std100[id][fd];
    std100[id][fd]=(struct end100){0};
    if(e.kind==IN100||e.kind==OUT100){
        struct pipe100 *p=&links100[e.slot];
        if(e.kind==IN100)p->read=0;
        else p->write=0;
        task64_wake(p);
    }
}
static void release100(unsigned id)
{
    for(unsigned i=0;i<3;i++)close100(id,i);
}
unsigned task100_parent(void){return tasks[current].parent;}

/* Return -11 only when the current syscall must sleep and retry. */
static int transfer100(unsigned id,unsigned fd,int write,uint64_t ptr,size_t n)
{
    if(fd>=3)return -9;
    struct end100 e=std100[id][fd];
    struct user64_space *s=&tasks[id].user;
    if(!e.kind||((fd!=0)!=!!write))return -9;
    if(n>256)return -22;
    if(!n||e.kind==EOF100)return 0;
    uint8_t buf[256];
    if(write&&!user64_copy_from(s,buf,ptr,n))return -14;
    if(e.kind==SCREEN100){
        for(unsigned i=0;i<n;i++){
            char c=buf[i]=='\n'||(buf[i]>=32&&buf[i]<=126)?(char)buf[i]:'?';
            if(task64_job_active())task64_job_putchar(c);
            else console64_char(c);
        }
        return (int)n;
    }
    struct pipe100 *p=&links100[e.slot];
    if(write){
        if(!p->read)return -32;
        if(n>256-p->used)return -11;
        for(unsigned i=0;i<n;i++)p->bytes[(p->head+p->used+i)&255]=buf[i];
        p->used+=(unsigned)n;
    }else{
        if(!p->used)return p->write?-11:0;
        if(n>p->used)n=p->used;
        for(unsigned i=0;i<n;i++)buf[i]=p->bytes[(p->head+i)&255];
        if(!user64_copy_to(s,ptr,buf,n))return -14;
        p->head=(p->head+(unsigned)n)&255;p->used-=(unsigned)n;
    }
    task64_wake(p);
    return (int)n;
}
struct cpu64_frame *task100_io(struct cpu64_frame *f)
{
    int legacy=f->rax==USER64_WRITE;
    unsigned fd=legacy?1:(unsigned)f->rdi;
    if(!legacy&&f->rdi>=3){f->rax=(uint64_t)-9;return f;}
    if(f->rax==USER64_CLOSE){
        f->rax=std100[current][fd].kind?0:(uint64_t)-9;
        close100(current,fd);return f;
    }
    int result=transfer100(current,fd,legacy||f->rax==USER64_FILE_WRITE,
                           legacy?f->rdi:f->rsi,legacy?f->rsi:f->rdx);
    if(result!=-11){f->rax=(uint64_t)(int64_t)result;return f;}
    /* INT 80h saves the next instruction. No bytes were consumed on a stall.
       Re-enter from Ring 3 with the original arguments after the peer wakes. */
    struct task *t=&tasks[current];
    t->channel=&links100[std100[current][fd].slot];
    t->state=TASK64_BLOCKED;blocks++;f->rip-=2;
    return task64_schedule(f,0);
}
