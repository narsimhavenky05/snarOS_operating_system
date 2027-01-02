#include <assert.h>
#define HOST110
#include "../../user/u110/lib.c"
static int appno;
#define APP110 appno
#define main program
#include "../../user/u110/apps.c"
#undef main
static char source[65538],dest[65538];
static unsigned at,used;
long sys110(long n,long a,long b,long c)
{
    assert(c>=0&&c<=256);
    if(n==7&&a==0){
        unsigned left=strlen(source+at),amount=left<(unsigned)c?left:(unsigned)c;
        memcpy((void *)b,source+at,amount);at+=amount;return amount;
    }
    assert(n==8&&a==1&&used+(size_t)c<sizeof dest);
    memcpy(dest+used,(void *)b,c);used+=c;dest[used]=0;return c;
}
static void check(int id,char *arg,char *expected,int rc)
{
    char *av[]={"test",arg,0};
    appno=id;used=at=0;dest[0]=0;
    assert(program(arg?2:1,av,environ)==rc&&!strcmp(dest,expected));
}
int main(void)
{
    memcpy(source,"one\ntwo\n3",10);
    check(3,0,source,0);check(4,0,"2 3 9\n",0);
    check(5,"1","one\n",0);check(6,"1","3",0);
    check(7,"tw","two\n",0);check(7,"no","",1);
    check(2,"a b","a b\n",0);
    memset(source,'x',65536);check(4,0,"0 1 65536\n",0);
    source[65536]='x';check(4,0,"Input exceeds 64 KiB.\n",1);
    return 0;
}
