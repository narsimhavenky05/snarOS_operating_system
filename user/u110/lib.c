#include "lib.h"
int errno;
#ifndef HOST110
long sys110(long n,long a,long b,long c)
{
    __asm__ volatile("int $0x80":"+a"(n):"D"(a),"S"(b),"d"(c):"memory","cc");
    if(n<0){errno=(int)-n;return -1;}
    return n;
}
#endif
long read(int f,void *p,size_t n){return sys110(7,f,(long)p,n);}
long write(int f,const void *p,size_t n){return sys110(8,f,(long)p,n);}
long close(int f){return sys110(9,f,0,0);}
long lseek(int f,long n){return sys110(10,f,n,0);}
long getpid(void){return sys110(4,0,0,0);}
long getppid(void){return sys110(11,0,0,0);}
size_t strlen(const char *s){size_t i=0;while(s[i])i++;return i;}
int strncmp(const char *a,const char *b,size_t n)
{
    while(n&&*a&&*a==*b){a++;b++;n--;}
    return n?(unsigned char)*a-(unsigned char)*b:0;
}
int strcmp(const char *a,const char *b){return strncmp(a,b,(size_t)-1);}
void *memcpy(void *dst,const void *src,size_t n)
{
    unsigned char *d=dst;const unsigned char *s=src;
    for(size_t i=0;i<n;i++)d[i]=s[i];
    return dst;
}
void *memmove(void *dst,const void *src,size_t n)
{
    if((uintptr_t)dst<=(uintptr_t)src)return memcpy(dst,src,n);
    unsigned char *d=dst;const unsigned char *s=src;
    while(n){n--;d[n]=s[n];}
    return dst;
}
void *memset(void *dst,int v,size_t n)
{
    unsigned char *d=dst;while(n--)*d++=(unsigned char)v;return dst;
}
int memcmp(const void *a,const void *b,size_t n)
{
    const unsigned char *x=a,*y=b;
    for(size_t i=0;i<n;i++)if(x[i]!=y[i])return x[i]-y[i];
    return 0;
}
int decimal(const char *s,unsigned *v)
{
    unsigned x=0;
    if(!*s)return 0;
    while(*s){
        unsigned d=(unsigned)(*s++-'0');
        if(d>9||x>(UINT32_MAX-d)/10)return 0;
        x=x*10+d;
    }
    *v=x;return 1;
}
void print(const char *s)
{
    size_t n=strlen(s);
    while(n){long k=write(1,s,n>256?256:n);if(k<=0)break;n-=k;s+=k;}
}
void line(const char *s){print(s);print("\n");}
void number(unsigned x)
{
    char d[12];unsigned i=11;d[i]=0;
    do{d[--i]='0'+x%10;x/=10;}while(x);
    print(d+i);
}
static char values[ENV110][128];
static char *list[ENV110+1];
char **environ=list;
static int find(const char *name)
{
    size_t n=strlen(name);
    for(int i=0;list[i];i++)if(!strncmp(list[i],name,n)&&list[i][n]=='=')return i;
    return -1;
}
char *getenv(const char *name)
{
    int i=find(name);return i<0?0:list[i]+strlen(name)+1;
}
int setenv(const char *key,const char *value,int overwrite)
{
    size_t a=strlen(key),b=strlen(value);
    if(!a||a+b>126)return -1;
    for(size_t i=0;i<a;i++)if(key[i]=='=')return -1;
    int at=find(key);
    if(at>=0&&!overwrite)return 0;
    if(at<0){at=0;while(list[at])at++;if(at==ENV110)return -1;}
    char buf[128];memcpy(buf,key,a);buf[a]='=';memcpy(buf+a+1,value,b+1);
    memcpy(values[at],buf,a+b+2);list[at]=values[at];return 0;
}
int unsetenv(const char *name)
{
    int i=find(name);
    if(i<0)return 0;
    while(list[i+1]){memcpy(values[i],values[i+1],128);i++;}
    list[i]=0;return 0;
}
int envinit(char **e)
{
    memset(list,0,sizeof list);
    for(int i=0;e[i];i++){
        if(i>=ENV110||strlen(e[i])>127)return -1;
        memcpy(values[i],e[i],strlen(e[i])+1);list[i]=values[i];
    }
    return 0;
}
long open(const char *path,int flags)
{
    char full[128];
    if(*path!='/'){
        const char *cwd=getenv("PWD");if(!cwd)cwd="/";
        size_t n=strlen(cwd),m=strlen(path);
        if(!m||n+m+2>sizeof full){errno=22;return -1;}
        memcpy(full,cwd,n);if(n>1)full[n++]='/';
        memcpy(full+n,path,m+1);path=full;
    }
    return sys110(6,(long)path,strlen(path),flags);
}
/* In-place lexer. A null token separates stages. Empty quoted args survive. */
int tokens(char *s,char **v)
{
    char *d=s;int n=0,quote=0,word=0;
    for(;;){
        char c=*s++;
        if(!c&&quote)return -1;
        if(!c||(!quote&&(c==' '||c=='|'))){
            if(word){*d++=0;word=0;}
            if(!c)return n;
            if(c=='|'){if(n>=63)return -1;v[n++]=0;}
            continue;
        }
        if(!word){if(n>=63)return -1;v[n++]=d;word=1;}
        if(c=='\\'&&quote!='\''){if(!*s)return -1;c=*s++;}
        else if(c=='\''||c=='"'){
            if(!quote){quote=c;continue;}
            if(quote==c){quote=0;continue;}
        }
        *d++=c;
    }
}
#ifndef HOST110
extern int main(int,char **,char **);
__asm__(".text\n.global _start\n_start:\ncall runtime110\nud2");
__attribute__((used,noreturn)) void runtime110(int argc,char **argv,char **envp)
{
    int status=envinit(envp)?126:main(argc,argv,environ);
    sys110(2,status,0,0);__builtin_trap();
}
#endif
