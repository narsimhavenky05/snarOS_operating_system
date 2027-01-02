#include "task64.h"
/* Mock only scheduler entry points. The ELF bytes come from the test FAT32 disk. */
static unsigned fake;
int task64_job_start(const void *elf,size_t bytes,int stopped)
{
    struct user64_plan plan;
    if(fake||!user64_elf_plan(elf,bytes,&plan))return 0;
    fake=stopped?TASK64_STOPPED:TASK64_READY;
    return 2;
}
unsigned task64_snapshot(struct task64_info *out)
{
    out[2].state=fake;
    return !!fake;
}
int task64_job_control(unsigned id,unsigned op)
{
    if(id!=2||!fake)return 0;
    if(op==1&&fake==TASK64_READY)fake=TASK64_STOPPED;
    else if(op==2&&fake==TASK64_STOPPED)fake=TASK64_READY;
    else if(op==3)fake=TASK64_DONE;
    else if(op==4||(!op&&fake==TASK64_READY))fake=TASK64_DONE;
    else return 0;
    return 1;
}
int task64_wait_user(unsigned id,struct user64_result *r)
{
    assert(id==2&&fake==TASK64_DONE);
    fake=0;*r=(struct user64_result){1,42,0};return 1;
}
static void checks90(void)
{
    expect80("echo HeLLo | lower","hello\n");
    expect80("echo 'a|b' | upper","A|B\n");
    expect80("echo a\\|b | upper","A|B\n");
    puts("PASS: Phase 81 text streams");
    expect80("echo snar os | upper | grep OS | wc","1 2 8\n");
    capture();input55("echo x | cat | cat | cat | cat");assert(strstr(screen,"syntax"));
    puts("PASS: Phase 82 pipelines");
    expect80("wc < /readme.txt","1 3 23\n");
    expect80("cat < /docs/empty.txt | wc","0 0 0\n");
    expect80("grep storage < /readme.txt | upper > /p90.txt","");
    expect80("cat < /p90.txt","SNAROS STORAGE ONLINE.\n");
    assert(vfs64_remove("/P90.TXT",0));
    puts("PASS: Phase 83 input redirection");
    expect80("test 1 eq 2; status","false\n1\n");
    input55("echo $?");assert(!strcmp(last_cmd,"echo 0"));
    input55("test 1 eq 2; echo $?");assert(!strcmp(last_cmd,"echo 1"));
    puts("PASS: Phase 84 command status");
    expect80("test a eq b && get missing || calc 5 - 2","false\n3\n");
    expect80("test a eq a || echo $missing","true\n");
    unsigned before=calls;
    input55("echo a &&");assert(before==calls);
    input55("echo a || | cat");assert(before==calls);
    puts("PASS: Phase 85 logical chains");
    expect80("run /bin/hello.elf &","Job 2 launched\n");
    assert(fake==TASK64_READY);
    puts("PASS: Phase 86 background launch");
    expect80("jobs","JOB STATE PROGRAM\n2 ready /bin/hello.elf\n");
    puts("PASS: Phase 87 job listing");
    expect80("kill 1","Job failed.\n");assert(fake==TASK64_READY);
    expect80("kill 2","Terminated.\n");assert(!fake);
    expect80("kill 2","Job failed.\n");
    puts("PASS: Phase 88 termination");
    expect80("start /bin/hello.elf","Job 2 stopped\n");
    expect80("wait 2","Job failed.\n");
    expect80("bg 2; stop 2; fg 2","Resumed.\nStopped.\nJob exit: 42\n");
    expect80("status","42\n");assert(!fake);
    puts("PASS: Phase 89 job control");
    const char body[]="test a eq b || echo ok | upper > /r90.txt\nwc < /r90.txt\n";
    assert(vfs64_create("/T90.SH",body,sizeof body-1));
    expect80("source /t90.sh","false\n1 1 3\n");
    assert(vfs64_remove("/R90.TXT",0)&&vfs64_remove("/T90.SH",0));
    assert(!allocations);capturing=0;
    puts("PASS: Phase 90 integrated shell");
}
