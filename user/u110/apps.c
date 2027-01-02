#include "lib.h"
static unsigned char text[65537];
static int stream(int argc,char **argv,int app)
{
    unsigned count=10;
    int i=1;
    const char *key="";
    if(app==7){if(argc<2)return 2;key=argv[i++];}
    if((app==5||app==6)&&i<argc&&decimal(argv[i],&count))i++;
    if(argc>i+1)return 2;
    int fd=i<argc?(int)open(argv[i],0):0;
    if(fd<0){line("Cannot open file.");return 1;}
    unsigned n=0;
    while(n<sizeof text){
        size_t m=sizeof text-n;
        long k=read(fd,text+n,m>256?256:m);
        if(k<0){if(fd)close(fd);return 1;}
        if(!k)break;
        n+=(unsigned)k;
    }
    if(fd)close(fd);
    if(n==sizeof text){line("Input exceeds 64 KiB.");return 1;}
    unsigned lines=0,words=0,inside=0;
    for(unsigned j=0;j<n;j++){
        lines+=text[j]=='\n';
        if(!inside&&text[j]>32)words++;
        inside=text[j]>32;
    }
    if(app==4){
        number(lines);print(" ");number(words);print(" ");number(n);line("");return 0;
    }
    unsigned total=lines+(n&&text[n-1]!='\n'),at=0,hits=0;
    for(unsigned j=0;j<n;at++){
        unsigned first=j;
        while(j<n&&text[j]!='\n')j++;
        int show=app==3||(app==5&&at<count)||(app==6&&total-at<=count);
        if(app==7){
            unsigned m=strlen(key);
            for(unsigned k=first;k+m<=j;k++)if(!memcmp(text+k,key,m)){show=1;break;}
        }
        if(j<n)j++;
        if(show){
            hits++;
            while(first<j){
                unsigned take=j-first>256?256:j-first;
                if(write(1,text+first,take)!=take)return 1;
                first+=take;
            }
        }
    }
    return app==7&&!hits;
}
int main(int argc,char **argv,char **envp)
{
    const unsigned app=APP110;
    if(app==1){line("Hello from snarOS user space!");return 0;}
    if(app==2){
        for(int i=1;i<argc;i++){if(i>1)print(" ");print(argv[i]);}
        line("");return 0;
    }
    if(app>=3&&app<=7)return stream(argc,argv,app);
    if(app==8){
        if(argc==2){char *v=getenv(argv[1]);if(!v)return 1;line(v);return 0;}
        for(int i=0;envp[i];i++)line(envp[i]);
        return 0;
    }
    if(app==9){
        print("argc = ");number(argc);line("");
        for(int i=0;i<argc;i++){print("argv[");number(i);print("] = ");line(argv[i]);}
        return 0;
    }
    if(app==10){
        int raw=argc>1&&!strcmp(argv[1],"raw");
        int hidden=argc>1&&!strcmp(argv[1],"hidden");
        if(sys110(MODE110,raw?1:hidden?2:0,0,0)<0)return 1;
        print(raw?"Key: ":"Enter your name: ");
        long n=read(0,text,raw?1:127);
        if(n<=0){line("EOF");return 0;}
        if(raw||hidden)line("");
        if(hidden){line("Input received.");return 0;}
        text[n]=0;if(text[n-1]=='\n')text[n-1]=0;
        print("Hello ");print((char *)text);line("!");return 0;
    }
    if(app==11){
        print("pid=");number(getpid());print(" ppid=");number(getppid());line("");
        return 0;
    }
    if(app==12){line("Testing process isolation");__asm__ volatile("ud2");}
    return 2;
}
