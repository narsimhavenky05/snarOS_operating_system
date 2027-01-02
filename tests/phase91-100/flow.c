#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char bytes[8192],out[8192];
static long len,pos,written;
static long call100(long nr,long fd,void *p,long n)
{
    if(nr==11)return 0;
    if(nr==7){assert(fd==0);if(n>len-pos)n=len-pos;memcpy(p,bytes+pos,n);pos+=n;}
    else{assert(nr==8&&fd==1&&written+n<=8192);memcpy(out+written,p,n);written+=n;}
    return n;
}
#define FLOW100_HOST
#include "../../user/flow100.c"
static void chain(void){memcpy(bytes,out,written);len=written;pos=written=0;}
int main(void)
{
    assert(flow100(1)==0);chain();assert(flow100(3)==0&&written==16);
    assert(!memcmp(out,"HELLO FROM PIPE\n",16));
    for(int i=0;i<20;i++){
        written=0;assert(flow100(2)==0&&written==8192);chain();
        assert(flow100(5)==0&&written==8192);
        for(unsigned j=0;j<8192;j++)assert(out[j]==(unsigned char)j);
        chain();assert(flow100(4)==0&&written==5&&!memcmp(out,"8192\n",5));
    }
    puts("PASS: Phase 100 stream integration");
}
