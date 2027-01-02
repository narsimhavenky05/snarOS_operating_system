#include "console64.h"
#include "platform64.h"
#include "task64.h"
#include "pmm64.h"
#include "serial64.h"
#include "storage64.h"
#include "shell51.h"
#include "account120.h"
#include "shell55.h"
static struct history51 history;
void session110(struct history51 *);
static int equal(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
void shell55_trace(const char *cmd)
{
    serial64_write("SNAROS P30 CMD ");serial64_write(cmd);serial64_write("\n");
}
void shell55_builtin(char *line)
{
    char *arg=line;while(*arg&&*arg!=' ')arg++;
    if(*arg)*arg++=0;
    while(*arg==' ')arg++;
    if(!*line)return;
    serial64_write("SNAROS P30 CMD ");serial64_write(line);serial64_write("\n");
    if(equal(line,"help"))console64_write("Commands: help mem time ps echo clear version run disk ls cat wc crc32 stat cd pwd mkdir rmdir touch write append rm cp mv\n          head tail grep cmp hexdump strings find\n          history tree exit shutdown reboot source\n          set get unset env calc let test if repeat assert\n          upper lower status jobs start stop bg fg wait kill\n          echo text | upper   wc < file   run /bin/hello.elf &\n          run emit | run upper   run burst | run count\n          whoami id groups users passwd login logout useradd guest member\n          userdel usermod groupadd groupdel groupjoin groupleave\n          perm chmod chown chgrp unprotect su sudo sync\n          apps which exec args input ids export kernel shellinfo\n          exec echo hello | wc    input raw    input hidden\n          Tab completes names. Ctrl+A/E move; Ctrl+U/K/W erase. Use ; to chain and > or >> with echo, pwd, cat.\n");
    else if(equal(line,"mem")){
        struct pmm64_stats s;uint64_t f=irq64_save();int ok=pmm64_stats(pmm64_boot_state(),&s);irq64_restore(f);
        if(ok){console64_write("Free frames: ");console64_number(s.free_frames);console64_write("\nAllocated frames: ");console64_number(s.allocated_frames);console64_write("\n");}
    }else if(equal(line,"time")){console64_write("Timer ticks: ");console64_number(timer64_ticks());console64_write("\nPreemptions: ");console64_number(task64_preemptions());console64_write("\n");}
    else if(equal(line,"ps")){
        struct task64_info t[TASK64_MAX];task64_snapshot(t);
        console64_write("ID STATE RUNS TYPE\n");
        for(unsigned i=0;i<TASK64_MAX;i++)if(t[i].state){console64_number(i);console64_char(' ');console64_number(t[i].state);console64_char(' ');console64_number(t[i].runs);console64_write(task64_user_space(i)?" user\n":" kernel\n");}
    }else if(equal(line,"echo")){console64_write(arg);console64_char('\n');}
    else if(equal(line,"clear"))console64_clear();
    else if(equal(line,"run")){if(equal(arg,"hello")){if(!user64_run_hello()){shell90_result(1);console64_write("Process failed.\n");}else shell90_result(42);}else if(*arg){if(!storage64_run(arg))console64_write("Program failed.\n");}else {shell90_result(2);console64_write("Usage: run hello or run /bin/hello.elf\n");}}
    else if(equal(line,"cp")||equal(line,"mv"))storage64_copy(arg,equal(line,"mv"));
    else if(equal(line,"disk"))storage64_info();
    else if(equal(line,"ls"))storage64_ls(arg);
    else if(equal(line,"crc32"))storage64_checksum(arg);
    else if(equal(line,"wc"))storage64_wc(arg);
    else if(equal(line,"head"))storage64_lines(arg,0);
    else if(equal(line,"tail"))storage64_lines(arg,1);
    else if(equal(line,"grep"))storage64_grep(arg);
    else if(equal(line,"cmp"))storage64_cmp(arg);
    else if(equal(line,"hexdump"))storage64_hex(arg);
    else if(equal(line,"strings"))storage64_strings(arg);
    else if(equal(line,"find"))storage64_find(arg);
    else if(equal(line,"cat"))storage64_cat(arg);
    else if(equal(line,"stat"))storage64_stat(arg);
    else if(equal(line,"cd"))storage64_cd(arg);
    else if(equal(line,"pwd"))storage64_pwd();
    else if(equal(line,"mkdir")||equal(line,"rmdir")||equal(line,"touch")||equal(line,"write")||equal(line,"append")||equal(line,"rm"))storage64_mutate(line,arg);
    else if(equal(line,"history")){
        for(unsigned i=0;i<history.count;i++){
            console64_number(i+1);console64_write("  ");console64_write(history.lines[i]);console64_char('\n');
        }
    }
    else if(equal(line,"tree"))storage64_tree(arg);
    else if(equal(line,"exit")||equal(line,"shutdown")||equal(line,"reboot")){
        if(*arg){console64_write("No arguments expected.\n");return;}
        if(!storage64_sync()){console64_write("Flush failed. Power request cancelled.\n");return;}
        unsigned action=equal(line,"reboot")?17u:16u;
        serial64_write(action==17?"SNAROS P51 REBOOT\n":"SNAROS P51 SHUTDOWN\n");
        __asm__ volatile("outl %0,$0xf4"::"a"(action):"memory");
        console64_write("Use the QEMU make run launcher.\n");
    }
    else if(equal(line,"version"))console64_write("snarOS x86-64 UEFI - phase 130\n");
    else {shell90_result(127);console64_write("Unknown command. Try help.\n");}
}
void shell64_run(void)
{
    struct edit55 line={0};
    console64_write(SHELL51_WELCOME);
    serial64_write("SNAROS P30 SHELL READY\n");
again120:
    history=(struct history51){0};
    line=(struct edit55){0};
    login120();
    session110(&history);
    if(ended120())goto again120;
    console64_write("snarOS> ");
    uint64_t last=timer64_ticks();int visible=1;
    for(;;){
        int c=keyboard64_get();
        if(c<0){
            uint64_t now=timer64_ticks();
            if(now-last>=50){last=now;visible=!visible;console64_cursor(visible);}
            task64_sleep(1);continue;
        }
        last=timer64_ticks();visible=1;console64_cursor(1);
        if(c=='\n'){
            edit55_end(&line);
            console64_char('\n');
            history51_add(&history,line.text);
            if(equal(line.text,"ushell"))session110(&history);
            else if(!command120(line.text))shell55_line(line.text);
            if(ended120())goto again120;
            line.len=line.pos=0;
            line.text[0]=0;
            console64_write("snarOS> ");
        }else if(c==KEY64_UP||c==KEY64_DOWN){
            const char *item=history51_nav(&history,line.text,c==KEY64_UP);
            if(item)edit55_replace(&line,item);
        }else edit55_key(&line,c);
    }
}
