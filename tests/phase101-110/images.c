#include <stdio.h>
#include <assert.h>
#include "user64.h"
static unsigned char bytes[262144];
int main(int argc,char **argv)
{
    assert(argc==14);
    for(int i=1;i<argc;i++){
        FILE *fp=fopen(argv[i],"rb");assert(fp);
        size_t n=fread(bytes,1,sizeof bytes,fp);assert(n<sizeof bytes);fclose(fp);
        struct user64_plan plan;
        assert(user64_elf_plan(bytes,n,&plan)&&plan.count==3);
    }
    puts("PASS kernel loader accepts all 13 ELF64 images");
}
