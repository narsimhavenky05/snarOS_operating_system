#include "storage64.h"
#include "virtqueue64.h"
#include "user64.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
struct mock{uint8_t *p;uint64_t sectors;unsigned writes,flushes,fail_write,fail_flush;};
static int rd(void *x,uint64_t lba,void *p)
{struct mock *m=x;assert(lba<m->sectors);memcpy(p,m->p+lba*512,512);return 1;}
static int wr(void *x,uint64_t lba,const void *p)
{struct mock *m=x;assert(lba<m->sectors);if(++m->writes==m->fail_write)return 0;memcpy(m->p+lba*512,p,512);return 1;}
static int flush(void *x){struct mock *m=x;return ++m->flushes!=m->fail_flush;}
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static uint8_t *read_file(const char *p,size_t *bytes)
{FILE *f=fopen(p,"rb");assert(f&&!fseek(f,0,SEEK_END));long len=ftell(f);assert(len>0);rewind(f);uint8_t *b=malloc((size_t)len);assert(b&&fread(b,1,(size_t)len,f)==(size_t)len);fclose(f);*bytes=(size_t)len;return b;}
static void queue_test(void)
{
    _Alignas(4096) uint8_t q[4096]={0};uint8_t src[512];memset(src,0xab,512);
    uint64_t pa=0x12345000;uint16_t seq=65535;
    vq64_w16(q,VQ_USED+2,seq);vq64_w16(q,VQ_AVAIL+2,seq);
    assert(!vq64_submit_op(q,pa,seq,1,VQ64_OUT,0));
    assert(vq64_submit_op(q,pa,seq,42,VQ64_OUT,src));
    struct vq64_desc *d=(void *)q;
    assert(d[0].flags==1&&d[1].flags==1&&d[1].len==512&&d[2].flags==2);
    assert(vq64_r32(q,VQ_HEADER)==VQ64_OUT&&vq64_r32(q,VQ_HEADER+8)==42&&!memcmp(q+VQ_DATA,src,512));
    assert(vq64_finish_op(q,seq,VQ64_OUT,0)==0);
    q[VQ_STATUS]=0;vq64_w32(q,VQ_USED+4+8*(seq%8),0);vq64_w32(q,VQ_USED+8+8*(seq%8),1);
    vq64_w16(q,VQ_USED+2,0);assert(vq64_finish_op(q,seq,VQ64_OUT,0)==1);
    assert(vq64_submit_op(q,pa,0,99,VQ64_FLUSH,0));
    assert(d[0].next==1&&d[1].addr==pa+VQ_STATUS&&d[1].flags==2&&d[1].len==1&&vq64_r32(q,VQ_HEADER+8)==0);
    q[VQ_STATUS]=0;vq64_w32(q,VQ_USED+4,0);vq64_w32(q,VQ_USED+8,513);vq64_w16(q,VQ_USED+2,1);
    assert(vq64_finish_op(q,0,VQ64_FLUSH,0)==-1);vq64_w32(q,VQ_USED+8,1);
    assert(vq64_finish_op(q,0,VQ64_FLUSH,0)==1);
}
static unsigned allocations;
void *kmalloc(size_t n){void *p=malloc(n);if(p)allocations++;return p;}
void *kcalloc(size_t n,size_t bytes){void *p=calloc(n,bytes);if(p)allocations++;return p;}
void kfree(void *p){if(p){assert(allocations);allocations--;free(p);}}
int user64_copy_from(const struct user64_space *s,void *dest,uint64_t src,size_t n)
{(void)s;if(src<4096||n>256)return 0;memcpy(dest,(void *)(uintptr_t)src,n);return 1;}
int user64_copy_to(const struct user64_space *s,uint64_t dest,const void *src,size_t n)
{(void)s;if(dest<4096||n>256)return 0;memcpy((void *)(uintptr_t)dest,src,n);return 1;}
static uint64_t call(unsigned pid,uint64_t no,uint64_t a,uint64_t b,uint64_t c)
{struct user64_space s={0};struct cpu64_frame f={.rax=no,.rdi=a,.rsi=b,.rdx=c};return fd64_syscall(&s,&f,pid);}
#define PTR(x) ((uint64_t)(uintptr_t)(x))
#define ERR(n) ((uint64_t)-(n))
static void fd_tests(void)
{
    const char path[]="/NEW.TXT";char buf[32]={0};
    uint64_t fd=call(2,USER64_OPEN,PTR(path),sizeof path-1,1);assert(fd==3&&allocations==1);
    assert(call(3,USER64_OPEN,PTR(path),sizeof path-1,1)==ERR(16));
    assert(call(3,USER64_CLOSE,fd,0,0)==ERR(9));
    assert(call(2,USER64_FILE_WRITE,fd,1,4)==ERR(14));
    assert(call(2,USER64_FILE_WRITE,fd,PTR("file"),4)==4);
    assert(call(2,USER64_SEEK,fd,99,0)==ERR(22));
    assert(call(2,USER64_CLOSE,fd,0,0)==0&&!allocations);
    fd=call(2,USER64_OPEN,PTR(path),sizeof path-1,0);assert(fd==3);
    assert(call(2,USER64_READ,fd,1,4)==ERR(14));
    assert(call(2,USER64_READ,fd,PTR(buf),sizeof buf)==4&&!memcmp(buf,"file",4));
    assert(call(2,USER64_READ,fd,PTR(buf),1)==0);
    assert(call(2,USER64_SEEK,fd,1,0)==1);
    assert(call(2,USER64_READ,fd,PTR(buf),3)==3&&!memcmp(buf,"ile",3));
    for(unsigned i=0;i<3;i++)assert(call(2,USER64_OPEN,PTR(path),sizeof path-1,0)==4+i);
    assert(call(2,USER64_OPEN,PTR(path),sizeof path-1,0)==ERR(24));
    fd64_reap(2);assert(!allocations);
    fd=call(2,USER64_OPEN,PTR(path),sizeof path-1,1);assert(fd==3);
    assert(call(2,USER64_FILE_WRITE,fd,PTR("discard"),7)==7);
    fd64_reap(2);assert(!allocations);
    struct vfs64_node n;assert(vfs64_lookup(path,&n)&&n.size==4&&vfs64_read(&n,buf,4)&&!memcmp(buf,"file",4));
}
static char message[256];
static unsigned launches100;
int shell100_launch(const char **names,unsigned count)
{
    assert(count==2&&!strcmp(names[0],"emit")&&!strcmp(names[1],"upper"));
    launches100++;return 0;
}
void shell55_trace(const char *cmd){(void)cmd;}
static int chain,empty;
static char screen[66000];
static size_t shown;
static int capturing;
static void capture(void){capturing=1;shown=0;screen[0]=0;}
void console64_char(char c){
    if(capturing){assert(shown+1<sizeof screen);screen[shown++]=c;screen[shown]=0;}
}
void console64_number(uint64_t value){
    char digits[32];snprintf(digits,sizeof digits,"%llu",(unsigned long long)value);
    for(char *p=digits;*p;p++)console64_char(*p);
}
void console64_write(const char *s){for(const char *p=s;*p;p++)console64_char(*p);chain|=!strcmp(s,"CHAIN.TXT");empty|=!strcmp(s,"EMPTY.TXT");snprintf(message,sizeof message,"%s",s);}
#include "../phase52-55/shell_checks.h"
#include "../phase63-70/file_checks.h"
#include "../phase71-80/lang_checks.h"
#include "../phase81-90/checks.h"
int main(int argc,char **argv)
{
    assert(argc==4);size_t bytes,elfsize;uint8_t *b=read_file(argv[1],&bytes),*elf=read_file(argv[2],&elfsize);
    struct user64_plan plan;assert(user64_elf_plan(elf,elfsize,&plan));
    struct mock m={.p=b,.sectors=bytes/512};struct block64 d={m.sectors,rd,&m,wr,flush};struct partition64 part;
    assert(partition64_find(&d,&part)==1&&part.kind==2&&part.first==2048&&part.count==131072);
    uint8_t *backup=b+(m.sectors-1)*512;
    backup[16]^=1;assert(partition64_find(&d,&part)==-1);backup[16]^=1;
    b[2*512+40]^=1;assert(partition64_find(&d,&part)==-1);b[2*512+40]^=1;
    uint8_t save[512];memcpy(save,b,512);
    memset(b+446,0,64);b[450]=0x0c;put32(b+454,2048);put32(b+458,131072);
    assert(partition64_find(&d,&part)==1&&part.kind==1);
    put32(b+458,UINT32_MAX);assert(partition64_find(&d,&part)==-1);
    memcpy(b,save,512);assert(partition64_find(&d,&part)==1);
    assert(!block64_write(&d,d.sectors,1,save)&&!block64_write(&d,0,129,save)&&!m.writes);
    queue_test();puts("PASS: GPT primary/backup CRC and bounds, MBR bounds, OUT/FLUSH descriptors and completion");
    struct fat64 f;assert(fat64_mount(&f,&d,part.first,part.count)&&f.writable);
    struct vfs64_node program;uint8_t *image=malloc(elfsize);
    assert(image&&fat64_lookup(&f,"/BIN/FSTEST.ELF",&program)&&program.size==elfsize&&fat64_read_file(&f,&program,image,elfsize)&&!memcmp(image,elf,elfsize));
    free(image);free(elf);
    char path[121];
    assert(vfs64_resolve("/DOCS","../work//./note.txt",path)&&!strcmp(path,"/WORK/NOTE.TXT"));
    assert(vfs64_resolve("/DOCS","../../../",path)&&!strcmp(path,"/"));
    assert(vfs64_resolve("/DOCS","",path)&&!strcmp(path,"/DOCS"));
    assert(!vfs64_resolve("/","/bad name",path)&&!vfs64_resolve("/","/thisfilenamehasmorethan26chars.txt",path));
    struct vfs64_node n;uint8_t data[1301],out[1301];
    for(unsigned i=0;i<sizeof data;i++)data[i]=(uint8_t)(i%251);
    assert(fat64_mkdir(&f,"/WORK")&&fat64_write_file(&f,"/WORK/TEST.BIN",data,sizeof data));
    assert(fat64_lookup(&f,"/work/test.bin",&n)&&n.size==sizeof data&&fat64_read_file(&f,&n,out,sizeof out)&&!memcmp(data,out,sizeof data));
    assert(!fat64_remove(&f,"/WORK",1)&&!fat64_write_file(&f,"/README.TXT","x",1));
    uint32_t old=n.cluster;
    assert(fat64_write_file(&f,"/WORK/TEST.BIN","new",3)&&fat64_lookup(&f,"/WORK/TEST.BIN",&n)&&n.cluster!=old);
    assert(!(get32(b+f.fat*512+old*4)&0xfffffff));
    assert(fat64_read_file(&f,&n,out,sizeof out)&&!memcmp(out,"new",3));
    assert(fat64_write_file(&f,"/WORK/EMPTY",0,0)&&fat64_lookup(&f,"/WORK/EMPTY",&n)&&!n.cluster&&!n.size);
    assert(fat64_remove(&f,"/WORK/TEST.BIN",0)&&fat64_remove(&f,"/WORK/EMPTY",0)&&fat64_remove(&f,"/WORK",1));
    assert(!fat64_lookup(&f,"/WORK",&n)&&m.flushes>6);
    assert(get32(b+f.fat*512+4)&0x08000000);
    assert(!memcmp(b+f.fat*512,b+(f.fat+f.fat_sectors)*512,f.fat_sectors*512));
    assert(fat64_mount(&f,&d,part.first,part.count)&&f.writable&&!fat64_lookup(&f,"/WORK",&n));
    /* Grow a full directory and preserve earlier records. */
    assert(fat64_mkdir(&f,"/FULL"));
    char child[]="/FULL/F00";
    for(unsigned i=0;i<13;i++){child[7]=(char)('0'+i/10);child[8]=(char)('0'+i%10);assert(fat64_write_file(&f,child,0,0));}
    assert(fat64_write_file(&f,"/FULL/OVER",0,0)&&fat64_lookup(&f,"/FULL/OVER",&n));
    assert(fat64_lookup(&f,"/FULL/F00",&n)&&fat64_remove(&f,"/FULL/OVER",0));
    assert(fat64_write_file(&f,"/FULL/PROJECT-NOTES-2026.TXT","abc",3));
    assert(fat64_lookup(&f,"/full/project-notes-2026.txt",&n)&&!strcmp(n.name,"PROJECT-NOTES-2026.TXT"));
    assert(fat64_write_file(&f,"/FULL/PROJECT-NOTES-2026.TXT","test",4));
    assert(fat64_lookup(&f,"/FULL/PROJECT-NOTES-2026.TXT",&n)&&n.size==4);
    assert(!fat64_remove(&f,"/FULL",1)&&fat64_remove(&f,"/FULL/PROJECT-NOTES-2026.TXT",0));
    assert(!fat64_lookup(&f,"/FULL/PROJECT-NOTES-2026.TXT",&n));
    for(unsigned i=0;i<13;i++){child[7]=(char)('0'+i/10);child[8]=(char)('0'+i%10);assert(fat64_remove(&f,child,0));}
    assert(fat64_remove(&f,"/FULL",1));
    /* Maximum size and exact-chain verification. */
    uint8_t *big=malloc(VFS64_FILE_LIMIT),*copy=malloc(VFS64_FILE_LIMIT);
    assert(big&&copy);for(unsigned i=0;i<VFS64_FILE_LIMIT;i++)big[i]=(uint8_t)(i%239);
    assert(fat64_write_file(&f,"/BIG.BIN",big,VFS64_FILE_LIMIT)&&fat64_lookup(&f,"/BIG.BIN",&n)&&fat64_read_file(&f,&n,copy,VFS64_FILE_LIMIT)&&!memcmp(big,copy,VFS64_FILE_LIMIT));
    assert(!fat64_write_file(&f,"/BIG.BIN",big,VFS64_FILE_LIMIT+1)&&fat64_remove(&f,"/BIG.BIN",0));
    free(big);free(copy);
    puts("PASS: mkdir, COW replace, multicluster contents, 64 KiB limit, directory growth and VFAT names, empty files, deletion, remount, clean mirrored FAT");
    block64_cache_start(&d);
    assert(block64_read(&d,f.data,1,out)&&block64_read(&d,f.data,1,out)&&block64_hits()==1&&block64_misses()==1);
    assert(fat64_write_file(&f,"/CACHED.TXT","one",3)&&fat64_lookup(&f,"/CACHED.TXT",&n));
    assert(fat64_read_file(&f,&n,out,sizeof out)&&!memcmp(out,"one",3));
    assert(fat64_write_file(&f,"/CACHED.TXT","two",3)&&fat64_lookup(&f,"/CACHED.TXT",&n));
    assert(fat64_read_file(&f,&n,out,sizeof out)&&!memcmp(out,"two",3));
    assert(fat64_remove(&f,"/CACHED.TXT",0)&&!fat64_lookup(&f,"/CACHED.TXT",&n));
    block64_cache_start(0);
    puts("PASS: sector cache hit, update and delete invalidation");
    assert(vfs64_mount(&d)&&vfs64_writable()&&vfs64_partition()==2);fd_tests();checks55();check70();checks80();checks90();
    input55("run emit | run upper");
    input55("run emit | run upper | echo wrong");
    input55("run emit | run upper > /wrong");
    input55("run emit | run upper &");
    assert(launches100==1);
    struct storage64_counts counts={0};
    assert(storage64_measure("/README.TXT",&counts)&&counts.lines==1&&counts.words==3&&counts.bytes==23);
    assert(storage64_measure("/DOCS/EMPTY.TXT",&counts)&&!counts.lines&&!counts.words&&!counts.bytes);
    assert(!storage64_measure("/DOCS",&counts)&&!storage64_measure("/MISSING",&counts)&&!storage64_measure("",&counts));
    const unsigned char sample[]={ 'a',' ', 'b','\t','c','\n',0,'z' };
    assert(vfs64_create("/COUNT.TXT",sample,sizeof sample));
    assert(storage64_measure("/COUNT.TXT",&counts)&&counts.lines==1&&counts.words==4&&counts.bytes==sizeof sample);
    assert(vfs64_remove("/COUNT.TXT",0)&&!allocations);
    puts("PASS: Phase 59 file line, word and byte counts");
    uint32_t crc=0;
    assert(vfs64_create("/CRC.TXT","123456789",9));
    assert(storage64_crc32("/CRC.TXT",&crc)&&crc==0xcbf43926u);
    assert(storage64_crc32("/DOCS/EMPTY.TXT",&crc)&&crc==0);
    assert(!storage64_crc32("/DOCS",&crc)&&!storage64_crc32("/MISSING",&crc)&&!storage64_crc32("",&crc));
    assert(vfs64_write("/CRC.TXT","123456788",9)&&storage64_crc32("/CRC.TXT",&crc)&&crc!=0xcbf43926u);
    assert(vfs64_remove("/CRC.TXT",0)&&!allocations);
    puts("PASS: Phase 60 IEEE CRC32 known vector, empty file, changed data and invalid paths");
    storage64_tree("/docs");assert(chain&&empty&&!allocations);
    storage64_tree("/README.TXT");assert(!strcmp(message,"Not a directory.\n")&&!allocations);
    puts("PASS: descriptor ownership, seek, bad pointers, limits, close commit, reaper discard");
    block64_cache_start(&d);
    assert(vfs64_mkdir("/PROJECTS"));
    for(unsigned i=0;i<24;i++){
        char path2[64];snprintf(path2,sizeof path2,"/PROJECTS/RELEASE-NOTES-%02u.TXT",i);
        assert(vfs64_create(path2,"notes",5)&&!vfs64_create(path2,"bad",3));
    }
    char args[]="/PROJECTS/RELEASE-NOTES-23.TXT /LATEST-NOTES.TXT";
    storage64_copy(args,0);assert(!strcmp(message,"Copied.\n"));
    char move[]="/LATEST-NOTES.TXT /FINAL-RELEASE.TXT";
    storage64_copy(move,1);assert(!strcmp(message,"Moved.\n"));
    assert(!vfs64_lookup("/LATEST-NOTES.TXT",&n)&&vfs64_lookup("/FINAL-RELEASE.TXT",&n));
    assert(vfs64_read(&n,out,sizeof out)&&n.size==5&&!memcmp(out,"notes",5));
    char conflict[]="/NEW.TXT /FINAL-RELEASE.TXT";storage64_copy(conflict,1);
    assert(vfs64_lookup("/NEW.TXT",&n)&&n.size==4);
    assert(vfs64_lookup("/FINAL-RELEASE.TXT",&n)&&n.size==5);
    FILE *exported=fopen(argv[3],"wb");assert(exported&&fwrite(b,1,bytes,exported)==bytes&&!fclose(exported));
    block64_cache_start(0);
    puts("PASS: actual shell copy/move, no overwrite, multi-sector directory with 24 long names");
    /* Inject an error after both dirty copies are written; no false success, no new entry. */
    m.fail_write=m.writes+3;
    assert(!fat64_write_file(&f,"/FAIL.TXT","not published",13)&&!f.writable);
    assert(!(get32(b+f.fat*512+4)&0x08000000));m.fail_write=0;
    assert(fat64_mount(&f,&d,part.first,part.count)&&!f.writable&&!fat64_lookup(&f,"/FAIL.TXT",&n));
    assert(!fat64_write_file(&f,"/OTHER","x",1));
    assert(fat64_lookup(&f,"/README.TXT",&n)&&fat64_read_file(&f,&n,out,sizeof out)&&!memcmp(out,"snarOS storage online.\n",23));
    free(b);
    b=read_file(argv[1],&bytes);m=(struct mock){.p=b,.sectors=bytes/512};d.context=&m;
    assert(fat64_mount(&f,&d,part.first,part.count)&&f.writable);
    m.fail_flush=1;assert(!fat64_write_file(&f,"/FAIL","x",1)&&!f.writable);
    assert(fat64_mount(&f,&d,part.first,part.count)&&!f.writable);
    free(b);b=read_file(argv[1],&bytes);m=(struct mock){.p=b,.sectors=bytes/512};
    assert(fat64_mount(&f,&d,part.first,part.count)&&f.writable);
    b[(f.fat+f.fat_sectors)*512+4]^=8;
    assert(fat64_mount(&f,&d,part.first,part.count)&&!f.writable);
    free(b);puts("PASS: failed writes, failed flush, divergent FAT copy disable mutation");
    puts("PHASE 41-45 HOST WRITABLE STORAGE TEST PASS");
}
