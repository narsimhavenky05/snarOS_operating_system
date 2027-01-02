/* Freestanding snarOS program. RDI selects the operation at ELF entry. */
#include <stdint.h>
#ifndef FLOW100_HOST
static long call100(long nr,long fd,void *p,long n)
{
    __asm__ volatile("int $0x80":"+a"(nr):"D"(fd),"S"(p),"d"(n):"memory","cc");
    return nr;
}
#endif
static unsigned char buffer100[256];
static char message100[]="hello from pipe\n";
static const char digits100[]="0123456789";
static int flow100(unsigned mode)
{
    if(call100(11,0,0,0)!=0)return 91;
    if(mode==1||mode==6){
        long n=sizeof message100-1;
        return call100(8,mode==6?2:1,message100,n)==n?0:92;
    }
    if(mode==2){
        for(unsigned i=0;i<256;i++)buffer100[i]=(unsigned char)i;
        for(unsigned i=0;i<32;i++)if(call100(8,1,buffer100,256)!=256)return 93;
        return 0;
    }
    if(mode==7)return call100(9,0,0,0)!=0;
    uint64_t count=0;
    for(;;){
        long got=call100(7,0,buffer100,113);
        if(got<0||got>113)return 94;
        if(!got)break;
        count+=(unsigned)got;
        if(mode==4)continue;
        if(mode==3)for(long i=0;i<got;i++)
            if(buffer100[i]>='a'&&buffer100[i]<='z')buffer100[i]-=32;
        if(call100(8,1,buffer100,got)!=got)return 95;
    }
    if(mode==4){
        unsigned i=255;buffer100[i]='\n';
        do{buffer100[--i]=(unsigned char)digits100[count%10];count/=10;}while(count);
        if(call100(8,1,buffer100+i,256-i)!=(long)(256-i))return 96;
    }
    return 0;
}
#ifndef FLOW100_HOST
/* A jump from the loader supplies aligned RSP. Enter C using a normal call. */
__asm__(".text\n.global _start\n_start:\ncall flow_entry100\nud2");
__attribute__((used,noreturn)) void flow_entry100(unsigned mode)
{
    int result=flow100(mode);
    call100(2,result,0,0);
    __builtin_trap();
}
#endif
