#include "storage64.h"
#include "console64.h"
#include "serial64.h"
#include "heap64.h"
#include "task64.h"
static struct block64 disk;
static struct pci64_device chosen;
static unsigned pci_count,modern_count,available;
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
int storage64_run(const char *path){uint64_t status;return launch_path(path,&status);}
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
    available=1;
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
    uint64_t status;if(!launch_path("/bin/hello.elf",&status)||status!=42)return 0;
    serial64_write("SNAROS P40 DISK ELF EXEC OK\n");
    return 1;
}
void storage64_info(void)
{
    console64_write("PCI devices: ");console64_number(pci_count);console64_char('\n');
    if(available){console64_write("VirtIO read-only sectors: ");console64_number(disk.sectors);console64_write("\nFAT32 mounted at /\n");}
    else console64_write("No supported data volume.\n");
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
    if(!vfs64_list(*path?path:"/",fn,0))console64_write("Cannot list path.\n");
}
void storage64_stat(const char *path)
{
    struct vfs64_node n;
    if(!vfs64_lookup(path,&n)){console64_write("Path not found.\n");return;}
    console64_write(n.name);console64_write(n.directory?" directory\n":" file, ");
    if(!n.directory){console64_number(n.size);console64_write(" bytes\n");}
}
void storage64_cat(const char *path)
{
    struct vfs64_node n;
    if(!vfs64_lookup(path,&n)||n.directory||n.size>4096){console64_write("Cannot read text (max 4096 bytes).\n");return;}
    uint8_t *p=kmalloc(n.size?n.size:1);if(!p){console64_write("Out of memory.\n");return;}
    if(!vfs64_read(&n,p,n.size))console64_write("Read failed.\n");
    else{
        for(unsigned i=0;i<n.size;i++){unsigned c=p[i];console64_char(c=='\n'||(c>=32&&c<=126)?(char)c:'?');}
        if(n.size&&p[n.size-1]!='\n')console64_char('\n');
    }
    kfree(p);
}
