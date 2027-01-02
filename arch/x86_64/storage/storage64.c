#include "shell55.h"
#include "storage64.h"
#include "stream64_check.h"
#include "console64.h"
#include "serial64.h"
#include "heap64.h"
#include "task64.h"
static void report90(const char *message)
{
    shell90_result(1);
    console64_write(message);
}
static struct block64 disk;
static struct pci64_device chosen;
static unsigned pci_count,modern_count,available;
static char cwd[VFS64_PATH_LIMIT+1]="/";
static __attribute__((used)) int find_device(void *ctx,const struct pci64_device *d)
{
    (void)ctx;
    if(d->vendor==0x1af4&&d->device==0x1042){
        if(!modern_count)chosen=*d;
        modern_count++;
    }
    return 1;
}
static int same(const char *a,const char *b)
{while(*a&&*a==*b){a++;b++;}return *a==*b;}
static __attribute__((used)) int check_root(void *ctx,const struct vfs64_node *n)
{
    unsigned *mask=ctx;
    if(same(n->name,"README.TXT")&&!n->directory)*mask|=1;
    if(same(n->name,"DOCS")&&n->directory)*mask|=2;
    if(same(n->name,"BIN")&&n->directory)*mask|=4;
    return 1;
}
static int launch_path(const char *path,uint64_t *status)
{
    struct vfs64_node n;struct user64_result result;
    if(!vfs64_lookup(path,&n)||n.directory||!n.size||n.size>VFS64_FILE_LIMIT)return 0;
    void *elf=kmalloc(n.size);if(!elf)return 0;
    int id=0;
    if(vfs64_read(&n,elf,n.size))id=task64_create_user(elf,n.size,0,0);
    kfree(elf);
    if(id<=0||!task64_wait_user((unsigned)id,&result))return 0;
    if(result.kind!=1){console64_write("Process terminated.\n");return 0;}
    console64_write("Process exit: ");console64_number(result.value);console64_char('\n');
    *status=result.value;return 1;
}
int storage64_run(const char *path){uint64_t status;char full[VFS64_PATH_LIMIT+1];int ok=vfs64_resolve(cwd,path,full)&&launch_path(full,&status);shell90_result(ok?(int)status:1);return ok;}
int storage64_boot(void)
{
    pci64_read_fn read;pci64_visit_fn visit;
    __asm__ volatile("leaq pci64_config_read(%%rip),%0; leaq find_device(%%rip),%1":"=r"(read),"=r"(visit));
    if(!pci64_scan(read,0,visit,0,&pci_count)||!pci_count)return 0;
    serial64_write("SNAROS P36 PCI COUNT 0x");serial64_hex(pci_count);
    serial64_write("\nSNAROS P36 MODERN BLK COUNT 0x");serial64_hex(modern_count);serial64_write("\n");
    if(modern_count!=1)return 0;
    serial64_write("SNAROS P36 PCI DISCOVERY OK\n");
    if(!virtio64_init(&chosen,&disk))return 0;
    uint8_t b[512];if(!block64_read(&disk,0,1,b)||block64_read(&disk,disk.sectors,1,b))return 0;
    serial64_write("SNAROS P37 BLOCK DEVICE OK\nSNAROS P38 VIRTIO READ OK\n");
    if(!vfs64_mount(&disk))return 0;
    available=1;block64_cache_start(&disk);
    vfs64_visit_fn checker;__asm__ volatile("leaq check_root(%%rip),%0":"=r"(checker));
    unsigned mask=0;
    if(!vfs64_list("/",checker,&mask)||mask!=7)return 0;
    serial64_write("SNAROS P39 VFS DIRECTORY OK\n");
    struct vfs64_node n;
    static const char expected[]="snarOS storage online.\n";
    if(!vfs64_lookup("/readme.txt",&n)||n.size!=sizeof expected-1||!vfs64_read(&n,b,sizeof b))return 0;
    for(unsigned i=0;i<sizeof expected-1;i++)if(b[i]!=(unsigned char)expected[i])return 0;
    if(!vfs64_lookup("/docs/chain.txt",&n)||n.size!=1301)return 0;
    uint8_t *p=kmalloc(n.size);if(!p)return 0;
    int ok=vfs64_read(&n,p,n.size);
    for(unsigned i=0;ok&&i<n.size;i++)if(p[i]!=(uint8_t)('A'+i%26))ok=0;
    kfree(p);
    if(!ok||vfs64_lookup("/docs/missing.txt",&n)||vfs64_lookup("/../readme.txt",&n))return 0;
    serial64_write("SNAROS P40 FAT32 CHAIN OK\n");
    /* Independently prove unaligned access spanning fragmented disk sectors. */
    if(!vfs64_lookup("/docs/chain.txt",&n)||!vfs64_read_range(&n,509,b,12))return 0;
    for(unsigned i=0;i<12;i++)if(b[i]!=(uint8_t)('A'+(509+i)%26))return 0;
    if(!vfs64_read_range(&n,n.size,0,0)||vfs64_read_range(&n,n.size,b,1))return 0;
    serial64_write("SNAROS P61 FAT32 RANGE READ OK\n");
    if (!stream64_check()) {
        serial64_write("SNAROS P18 FAIL P62 buffered stream\n");
        return 0;
    }
    serial64_write("SNAROS P62 BUFFERED STREAM OK\n");
    uint64_t status;if(!launch_path("/bin/hello.elf",&status)||status!=42)return 0;
    serial64_write("SNAROS P40 DISK ELF EXEC OK\n");
    if(vfs64_partition())serial64_write("SNAROS P41 PARTITION OK\n");
    if(vfs64_writable())serial64_write("SNAROS P42 WRITABLE BLOCK READY\nSNAROS P43 FAT32 MUTATION READY\n");
    return 1;
}
void storage64_info(void)
{
    console64_write("Cache hits: ");console64_number(block64_hits());console64_write(" misses: ");console64_number(block64_misses());console64_char('\n');
    console64_write("PCI devices: ");console64_number(pci_count);console64_char('\n');
    if(available){console64_write(vfs64_writable()?"VirtIO writable sectors: ":"VirtIO read-only sectors: ");console64_number(disk.sectors);console64_write("\nFAT32 mounted at /\n");}
    else report90("No supported data volume.\n");
}
static __attribute__((used)) int print_node(void *ctx,const struct vfs64_node *n)
{
    (void)ctx;console64_write(n->name);
    if(n->directory)console64_write("/");else {console64_write("  ");console64_number(n->size);console64_write(" bytes");}
    console64_char('\n');return 1;
}
void storage64_ls(const char *path)
{
    vfs64_visit_fn fn;__asm__ volatile("leaq print_node(%%rip),%0":"=r"(fn));
    char full[VFS64_PATH_LIMIT+1];
    if(!vfs64_resolve(cwd,path,full)||!vfs64_list(full,fn,0))report90("Cannot list path.\n");
}
void storage64_stat(const char *path)
{
    struct vfs64_node n;
    char full[VFS64_PATH_LIMIT+1];
    if(!vfs64_resolve(cwd,path,full)||!vfs64_lookup(full,&n)){report90("Path not found.\n");return;}
    console64_write(n.name);console64_write(n.directory?" directory\n":" file, ");
    if(!n.directory){console64_number(n.size);console64_write(" bytes\n");}
}
void storage64_pwd(void){console64_write(cwd);console64_char('\n');}
void storage64_cd(const char *p)
{
    char full[VFS64_PATH_LIMIT+1];struct vfs64_node n;
    if(!vfs64_resolve(cwd,*p?p:"/",full)||!vfs64_lookup(full,&n)||!n.directory){report90("Not a directory.\n");return;}
    for(unsigned i=0;;i++){cwd[i]=full[i];if(!full[i])break;}
    storage64_pwd();
}
static unsigned length(const char *p){unsigned n=0;while(p[n])n++;return n;}
void storage64_mutate(const char *cmd,char *arg)
{
    char *text=arg;
    while(*text&&*text!=' ')text++;
    if(*text)*text++=0;
    while(*text==' ')text++;
    char full[VFS64_PATH_LIMIT+1];
    if(!*arg||!vfs64_resolve(cwd,arg,full)||!full[1]){report90("Invalid path.\n");return;}
    if(!vfs64_writable()){report90("Data volume is read-only.\n");return;}
    int ok=0;
    if(same(cmd,"mkdir"))ok=!*text&&vfs64_mkdir(full);
    else if(same(cmd,"rmdir")){
        unsigned n=0;while(full[n]&&full[n]==cwd[n])n++;
        if(!full[n]&&(!cwd[n]||cwd[n]=='/')){report90("Cannot remove working directory.\n");return;}
        ok=!*text&&vfs64_remove(full,1);
    }else if(same(cmd,"rm"))ok=!*text&&vfs64_remove(full,0);
    else if(same(cmd,"touch")){
        struct vfs64_node node;
        if(!*text)ok=vfs64_lookup(full,&node)?!node.directory:vfs64_write(full,0,0);
    }else if(same(cmd,"write"))ok=vfs64_write(full,text,length(text));
    else if(same(cmd,"append")){
        struct vfs64_node node;unsigned size=0,n=length(text);
        int exists=vfs64_lookup(full,&node);
        if(exists&&(node.directory||node.size>VFS64_FILE_LIMIT-n)){report90("Cannot append.\n");return;}
        if(exists)size=node.size;
        uint8_t *buf=kmalloc(size+n?size+n:1);
        if(buf){
            if(!exists||vfs64_read(&node,buf,size)){
                for(unsigned i=0;i<n;i++)buf[size+i]=(uint8_t)text[i];
                ok=vfs64_write(full,buf,size+n);
            }
            kfree(buf);
        }
    }
    if(!ok)shell90_result(1);
    console64_write(ok?"Saved.\n":"Filesystem operation failed.\n");
}

/* Single shell, no overwrite. Verify the new bytes before removing source. */
void storage64_copy(char *arg,int move)
{
    char *dst=arg;while(*dst&&*dst!=' ')dst++;
    if(*dst)*dst++=0;
    while(*dst==' ')dst++;
    char from[121],to[121];struct vfs64_node n,other;
    if(!*arg||!*dst||!vfs64_resolve(cwd,arg,from)||!vfs64_resolve(cwd,dst,to)||
       !vfs64_lookup(from,&n)||n.directory||n.size>VFS64_FILE_LIMIT||vfs64_lookup(to,&other)){
        report90("Check file paths. Destination must be new.\n");return;
    }
    unsigned char *p=kmalloc(n.size?n.size:1),*q=kmalloc(n.size?n.size:1);
    int ok=p&&q&&vfs64_read(&n,p,n.size)&&vfs64_create(to,p,n.size)&&
        vfs64_lookup(to,&other)&&other.size==n.size&&vfs64_read(&other,q,n.size);
    for(unsigned i=0;ok&&i<n.size;i++)if(p[i]!=q[i])ok=0;
    if(p)kfree(p);
    if(q)kfree(q);
    if(!ok)report90("Copy failed. Check destination.\n");
    else if(move&&!vfs64_remove(from,0))report90("Copied. Source removal failed.\n");
    else console64_write(move?"Moved.\n":"Copied.\n");
}

int storage64_sync(void)
{
    return !available||!disk.write||block64_flush(&disk);
}
/* Queue directory paths off the kernel stack. A corrupt tree cannot recurse forever. */
struct tree_item {char path[VFS64_PATH_LIMIT+1];unsigned depth;};
static char fold70(char c){return c>='a'&&c<='z'?c-32:c;}
static int contains70(const char *name,const char *pattern)
{
    for(;*name;name++){
        unsigned i=0;
        while(pattern[i]&&name[i]&&fold70(name[i])==fold70(pattern[i]))i++;
        if(!pattern[i])return 1;
    }
    return 0;
}
struct tree_walk {const char *pattern;struct tree_item dirs[64];unsigned current,total,printed,truncated;};
static __attribute__((used)) int tree_visit(void *ptr,const struct vfs64_node *node)
{
    struct tree_walk *w=ptr;
    struct tree_item *dir=&w->dirs[w->current];
    if(w->printed>=256){w->truncated=1;return 0;}
    w->printed++;
    if(w->pattern){
        if(contains70(node->name,w->pattern)){
            console64_write(dir->path);
            if(dir->path[1])console64_char('/');
            console64_write(node->name);
            console64_write(node->directory?"/\n":"\n");
        }
    }else{
        console64_write("  |- ");console64_write(node->name);
        console64_write(node->directory?"/\n":"\n");
    }
    if(node->directory){
        unsigned n=length(dir->path),extra=n>1;
        if(w->total>=64||dir->depth>=8||n+extra+length(node->name)>VFS64_PATH_LIMIT){
            w->truncated=1;return 1;
        }
        struct tree_item *child=&w->dirs[w->total++];
        child->depth=dir->depth+1;
        for(unsigned i=0;i<n;i++)child->path[i]=dir->path[i];
        if(extra)child->path[n++]='/';
        for(unsigned i=0;;i++){child->path[n++]=node->name[i];if(!node->name[i])break;}
    }
    return 1;
}
static void walk70(const char *arg,const char *pattern)
{
    struct tree_walk *w=kcalloc(1,sizeof *w);
    if(!w){report90("Out of memory.\n");return;}
    struct vfs64_node root;
    if(!vfs64_resolve(cwd,arg,w->dirs[0].path)||!vfs64_lookup(w->dirs[0].path,&root)||!root.directory){
        report90("Not a directory.\n");kfree(w);return;
    }
    vfs64_visit_fn visit;
    __asm__ volatile("leaq tree_visit(%%rip),%0":"=r"(visit));
    w->pattern=pattern;w->total=1;
    while(w->current<w->total){
        const char *path=w->dirs[w->current].path;
        if(!pattern){console64_write(path);console64_char('\n');}
        if(!vfs64_list(path,visit,w)){
            if(!w->truncated)report90("Directory read failed.\n");
            break;
        }
        w->current++;
    }
    if(w->truncated)report90("Tree display limit reached.\n");
    kfree(w);
}

const char *storage64_cwd(void){return cwd;}

void storage64_wc(const char *arg)
{
    struct storage64_counts counts;
    if(!storage64_measure(arg,&counts)){report90("Cannot count file.\n");return;}
    console64_write("Lines: ");console64_number(counts.lines);
    console64_write(" Words: ");console64_number(counts.words);
    console64_write(" Bytes: ");console64_number(counts.bytes);console64_char('\n');
}

void storage64_checksum(const char *arg)
{
    uint32_t crc;
    if(!storage64_crc32(arg,&crc)){report90("Cannot checksum file.\n");return;}
    static const char hex[]="0123456789abcdef";
    console64_write("CRC32: ");
    for(int shift=28;shift>=0;shift-=4)console64_char(hex[(crc>>(unsigned)shift)&15]);
    console64_char('\n');
}

void storage64_tree(const char *arg){walk70(arg,0);}
void storage64_find(const char *arg)
{
    char dir[128];
    unsigned n=0;
    while(arg[n]&&arg[n]!=' '&&n<127){dir[n]=arg[n];n++;}
    dir[n]=0;
    const char *pattern=arg+n;
    while(*pattern==' ')pattern++;
    if(!n||!*pattern){report90("Use find directory name.\n");return;}
    walk70(dir,pattern);
}
