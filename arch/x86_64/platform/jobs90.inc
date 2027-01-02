/* Only the foreground shell owns these slots. The scheduler owns task state.
   No concurrent console or filesystem access from background processes. */
#include "task64.h"
static char job_name90[TASK64_MAX][128];

static const char *state90(unsigned s)
{
    switch(s){
    case TASK64_READY:return "ready";
    case TASK64_RUNNING:return "running";
    case TASK64_BLOCKED:return "blocked";
    case TASK64_SLEEP:return "sleep";
    case TASK64_DONE:return "done";
    case TASK64_STOPPED:return "stopped";
    default:return "unused";
    }
}
static int jobcmd90(const char *s)
{
    return is(s,"jobs")||is(s,"start")||is(s,"stop")||is(s,"bg")||
           is(s,"fg")||is(s,"wait")||is(s,"kill");
}
static int spawn90(const char *arg,int paused)
{
    char path[VFS64_PATH_LIMIT+1];
    struct vfs64_node node;
    if(!path55(arg,path)||!vfs64_lookup(path,&node)||node.directory||
       !node.size||node.size>VFS64_FILE_LIMIT)return 1;
    void *elf=kmalloc(node.size);
    if(!elf)return 1;
    int pid=0;
    if(vfs64_read(&node,elf,node.size))pid=task64_job_start(elf,node.size,paused);
    kfree(elf);
    if(pid<2||pid>=(int)TASK64_MAX)return 1;
    for(unsigned i=0;i<128;i++){
        job_name90[pid][i]=arg[i];
        if(!arg[i])break;
    }
    console64_write("Job ");console64_number(pid);
    console64_write(paused?" stopped\n":" launched\n");
    return 0;
}
static int job90(char *line,int background,int run)
{
    char *cmd=word80(&line);
    if(run)shell55_trace(cmd);
    if(background||same80(cmd,"start")){
        if(!*line||(background&&!same80(cmd,"run")))return 2;
        return run?spawn90(line,!background):0;
    }
    if(same80(cmd,"jobs")){
        if(*line)return 2;
        if(!run)return 0;
        struct task64_info t[TASK64_MAX];task64_snapshot(t);
        console64_write("JOB STATE PROGRAM\n");
        for(unsigned i=2;i<TASK64_MAX;i++)if(job_name90[i][0]){
            console64_number(i);console64_char(' ');console64_write(state90(t[i].state));
            console64_char(' ');console64_write(job_name90[i]);console64_char('\n');
        }
        return 0;
    }
    if(!*line)return 2;
    if(!run)return 0;
    int64_t id;
    if(!number80(line,&id)||id<2||id>=TASK64_MAX||!job_name90[id][0])return 1;
    int kill=same80(cmd,"kill"),stop=same80(cmd,"stop"),bg=same80(cmd,"bg");
    if(!task64_job_control(id,kill?3:stop?1:bg?2:same80(cmd,"fg")?4:0))return 1;
    if(stop||bg){console64_write(stop?"Stopped.\n":"Resumed.\n");return 0;}
    struct user64_result r;
    if(!task64_wait_user(id,&r))return 1;
    job_name90[id][0]=0;
    if(kill){console64_write("Terminated.\n");return 0;}
    if(r.kind!=1){console64_write("Job fault or timeout.\n");return 1;}
    console64_write("Job exit: ");console64_number(r.value);console64_char('\n');
    return (int)r.value;
}
