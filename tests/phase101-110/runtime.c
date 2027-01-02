#include <assert.h>
#define HOST110
#include "../../user/u110/lib.c"
#define main shell_main
#include "../../user/u110/shell.c"
#undef main
static int called;
long sys110(long n,long a,long b,long c)
{
    if(n==SPAWN110){
        struct launch110 *g=(void *)a;
        assert(b==sizeof *g&&g->count==2&&g->stage[0].argc==2);
        assert(!strcmp(g->stage[1].packed,"/usr/bin/wc.elf"));
        called++;return 2;
    }
    if(n==WAIT110){assert(a==2);called++;return 42;}
    if(n==6){assert(!strcmp((char *)a,"/work/file")&&b==10&&c==0);return 3;}
    return 0;
}
int main(void)
{
    char *e[]={"PATH=/usr/bin","PWD=/work",0};
    assert(!envinit(e)&&!strcmp(getenv("PWD"),"/work"));
    assert(open("file",0)==3&&resolve("echo")&&!resolve("unknown"));
    assert(!setenv("PATH","/other",1)&&!resolve("echo"));
    assert(!unsetenv("PATH")&&!getenv("PATH")&&!envinit(e));
    char s[]="echo \"a b\" | wc";
    assert(tokens(s,args)==4&&!strcmp(args[1],"a b")&&!args[2]);
    assert(launch(0,4)==42&&called==2);
    char m[]="abcde";memmove(m+1,m,4);assert(!strcmp(m,"aabcd"));
    unsigned v;assert(decimal("4294967295",&v)&&v==UINT32_MAX&&!decimal("4294967296",&v));
    char bad[]="echo \"bad";assert(tokens(bad,args)<0);
    return 0;
}
