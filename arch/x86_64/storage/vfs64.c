#include "storage64.h"
static struct fat64 mount;
static int mounted;
int vfs64_mount(const struct block64 *disk)
{
    if(mounted||!disk||!fat64_mount(&mount,disk,0,disk->sectors))return 0;
    mounted=1;return 1;
}
int vfs64_lookup(const char *path,struct vfs64_node *n){return mounted&&fat64_lookup(&mount,path,n);}
int vfs64_list(const char *path,vfs64_visit_fn visit,void *ctx)
{
    struct vfs64_node n;
    return vfs64_lookup(path,&n)&&fat64_list(&mount,&n,visit,ctx);
}
int vfs64_read(const struct vfs64_node *n,void *p,size_t bytes)
{return mounted&&fat64_read_file(&mount,n,p,bytes);}
