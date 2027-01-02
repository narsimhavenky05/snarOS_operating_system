#include "lib.h"
#include "catalog110.h"
static char raw[129],buf[129],*args[64],path[128];
static struct launch110 group;
static int known(const char *s)
{
#define MATCH(name,id) if(!strcmp(s,#name)||!strcmp(s,#name ".elf"))return id;
    APPS110(MATCH)
#undef MATCH
    return 0;
}
static int resolve(const char *cmd)
{
    const char *name=cmd;
    if(!strncmp(name,"/usr/bin/",9))name+=9;
    else if(!strncmp(name,"/bin/",5))name+=5;
    else if(!strncmp(name,"./",2)){
        const char *cwd=getenv("PWD");
        if(!cwd||strcmp(cwd,"/USR/BIN"))return 0;
        name+=2;
    }else{
        const char *p=getenv("PATH");int hit=0;
        while(p&&*p){
            const char *q=p;while(*q&&*q!=':')q++;
            if((q-p==8&&!strncmp(p,"/usr/bin",8))||(q-p==4&&!strncmp(p,"/bin",4)))hit=1;
            p=*q?q+1:q;
        }
        if(!hit)return 0;
    }
    if(!known(name))return 0;
    memcpy(path,"/usr/bin/",9);size_t n=strlen(name);memcpy(path+9,name,n+1);
    if(n<4||strcmp(name+n-4,".elf"))memcpy(path+n+9,".elf",5);
    return 1;
}
static int launch(int i,int n)
{
    memset(&group,0,sizeof group);
    if(i>=n)return 2;
    while(i<n){
        if(!args[i]||group.count==4)return 2;
        if(!resolve(args[i])){line("Executable not found.");return 127;}
        struct arg110 *a=&group.stage[group.count++];
        unsigned off=0;
        while(i<n&&args[i]){
            const char *str=a->argc?args[i]:path;
            size_t m=strlen(str)+1;
            if(a->argc==ARG110||off+m>sizeof a->packed)return 2;
            memcpy(a->packed+off,str,m);off+=m;a->argc++;i++;
        }
        if(i<n&&++i==n)return 2;
    }
    long id=sys110(SPAWN110,(long)&group,sizeof group,0);
    if(id<0){line("Spawn failed.");return 125;}
    long status=sys110(WAIT110,id,0,0);
    return status<0?125:(int)status;
}
static void syncvar(char *key)
{
    char v[128];
    if(sys110(EXPORT110,(long)key,(long)v,0)<0){line("Export failed.");return;}
    if(setenv(key,v,1)==0)line("Exported.");
}
int main(int argc,char **argv,char **envp)
{
    (void)argc;(void)argv;(void)envp;
    for(;;){
        print("snarOS> ");
        long k=read(0,raw,128);
        if(k==0)return 0;
        if(k<0)continue;
        raw[k]=0;if(raw[k-1]=='\n')raw[k-1]=0;
        memcpy(buf,raw,strlen(raw)+1);
        int n=tokens(buf,args);
        if(!n)continue;
        if(n<0||!args[0]){line("Shell syntax error.");continue;}
        char *cmd=args[0];
        if(!strcmp(cmd,"kernel")&&n==1)return 0;
        if(!strcmp(cmd,"shellfault")&&n==1)__asm__ volatile("ud2");
        if(!strcmp(cmd,"which")){
            if(n==2&&args[1]&&resolve(args[1]))line(path);
            else line("Executable not found.");
            continue;
        }
        if(!strcmp(cmd,"export")){
            if(n==2&&args[1])syncvar(args[1]);else line("Use export NAME");
            continue;
        }
        if(!strcmp(cmd,"apps")){
            line("hello echo cat wc head tail grep env args input ids fault");continue;
        }
        if(!strcmp(cmd,"whoami110")){line("Ring 3 shell");continue;}
        int start=-1;
        if(!strcmp(cmd,"exec"))start=1;
        else if(!strcmp(cmd,"run")&&n>1&&args[1]&&
                (!strncmp(args[1],"/usr/bin/",9)||(!strncmp(args[1],"/bin/",5)&&
                strcmp(args[1],"/bin/hello.elf")&&known(args[1]+5))))start=1;
        else if(!strcmp(cmd,"input")||!strcmp(cmd,"args")||!strcmp(cmd,"ids")||
                !strcmp(cmd,"hello")||!strncmp(cmd,"/usr/bin/",9))start=0;
        if(start>=0){
            int rc=launch(start,n);
            if(rc==2)line("Check arguments.");
            sys110(STATUS110,rc,0,0);
        }else{
            sys110(LEGACY110,0,0,0);
            char cwd[128];
            if(sys110(CWD110,(long)cwd,0,0)==0)setenv("PWD",cwd,1);
        }
    }
}
