#include "task64.h"
#include "storage64.h"
#include "shell55.h"
#include "heap64.h"
#include "console64.h"
static int match100(const char *a,const char *b)
{
    while(*a&&*a==*b){a++;b++;}
    return *a==*b;
}
static unsigned mode100(const char *name)
{
    if(match100(name,"emit"))return 1;
    if(match100(name,"burst"))return 2;
    if(match100(name,"upper"))return 3;
    if(match100(name,"count"))return 4;
    if(match100(name,"copy"))return 5;
    if(match100(name,"err"))return 6;
    if(match100(name,"drop"))return 7;
    return 0;
}
int shell100_launch(const char **names,unsigned count)
{
    if(count<2||count>4)return 125;
    struct image100 images[4]={0};
    void *owned[4]={0};
    int status=125;
    for(unsigned i=0;i<count;i++){
        unsigned mode=mode100(names[i]);
        if(mode){
            uintptr_t start,end;
            __asm__ volatile("leaq flow100_start(%%rip),%0; leaq flow100_end(%%rip),%1"
                             :"=r"(start),"=r"(end));
            images[i]=(struct image100){(const void *)start,end-start,mode};
        }else{
            char path[VFS64_PATH_LIMIT+1];
            struct vfs64_node n;
            if(!vfs64_resolve(storage64_cwd(),names[i],path)||!vfs64_lookup(path,&n)||
               n.directory||!n.size||n.size>VFS64_FILE_LIMIT)goto out;
            owned[i]=kmalloc(n.size);
            if(!owned[i]||!vfs64_read(&n,owned[i],n.size))goto out;
            images[i]=(struct image100){owned[i],n.size,0};
        }
    }
    status=task100_pipeline(images,count);
out:
    for(unsigned i=0;i<count;i++)if(owned[i])kfree(owned[i]);
    console64_write("Pipeline exit: ");console64_number((unsigned)status);console64_char('\n');
    return status;
}
