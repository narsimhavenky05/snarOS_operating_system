#include "stream64.h"
#include "stream64_check.h"
#include "storage64.h"
#include "virtqueue64.h"
#include "user64.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct disk_mock {uint8_t *b;uint64_t sectors,reads,fail;};
static int read_mock(void *ctx,uint64_t sector,void *dst)
{
    struct disk_mock *d=ctx;
    assert(sector<d->sectors);d->reads++;
    if(sector==d->fail)return 0;
    memcpy(dst,d->b+sector*512,512);return 1;
}
static void set32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint8_t *read_file(const char *path,size_t *bytes)
{
    FILE *f=fopen(path,"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));long n=ftell(f);assert(n>0);rewind(f);
    uint8_t *p=malloc((size_t)n);assert(p&&fread(p,1,(size_t)n,f)==(size_t)n);fclose(f);*bytes=(size_t)n;return p;
}
static int visit(void *ctx,const struct vfs64_node *n)
{
    unsigned *seen=ctx;assert(n->name[0]);(*seen)++;return 1;
}
static void fat_tests(const char *image,const char *elf_path)
{
    size_t bytes,elf_len;uint8_t *data=read_file(image,&bytes),*elf=read_file(elf_path,&elf_len);
    struct disk_mock mock={data,bytes/512,0,UINT64_MAX};
    struct block64 disk={.sectors=mock.sectors,.read=read_mock,.context=&mock};struct fat64 f;
    uint8_t tmp[1024];
    assert(!block64_read(&disk,0,0,tmp)&&!block64_read(&disk,disk.sectors,1,tmp)&&
           !block64_read(&disk,UINT64_MAX,2,tmp)&&!block64_read(&disk,0,129,tmp)&&!mock.reads);
    assert(block64_read(&disk,0,2,tmp)&&mock.reads==2);
    assert(fat64_mount(&f,&disk,0,disk.sectors));
    assert(f.clusters>=65525&&f.root==2&&f.spc==1);
    struct vfs64_node n;unsigned count=0;
    assert(fat64_lookup(&f,"/",&n)&&n.directory&&fat64_list(&f,&n,visit,&count)&&count==3);
    assert(fat64_lookup(&f,"/dOcS",&n)&&n.directory);
    count=0;assert(fat64_list(&f,&n,visit,&count)&&count==2);
    assert(fat64_lookup(&f,"/readme.txt",&n)&&n.size==23&&fat64_read_file(&f,&n,tmp,sizeof tmp));
    assert(!memcmp(tmp,"snarOS storage online.\n",23));
    assert(fat64_lookup(&f,"/docs/empty.txt",&n)&&!n.size&&fat64_read_file(&f,&n,0,0));
    assert(!fat64_lookup(&f,"docs/chain.txt",&n)&&!fat64_lookup(&f,"/docs/../readme.txt",&n)&&
           !fat64_lookup(&f,"/docs//chain.txt",&n)&&!fat64_lookup(&f,"/docs/",&n)&&
           !fat64_lookup(&f,"/docs/abcdefghi.txt",&n)&&!fat64_lookup(&f,"/readme.txt/f",&n));
    assert(fat64_lookup(&f,"/docs/chain.txt",&n)&&n.size==1301);
    uint8_t buf[2048];memset(buf,0x55,sizeof buf);
    assert(!fat64_read_file(&f,&n,buf,1024)&&fat64_read_file(&f,&n,buf,sizeof buf));
    for(unsigned i=0;i<n.size;i++)assert(buf[i]=='A'+i%26);
    assert(buf[n.size]==0x55);
    /* Exact ranges: fragmented cluster crossings, EOF, overflows and canaries. */
    uint8_t part[600];
    for(unsigned i=0;i<200;i++){
        size_t off=(i*127u)%1302u,len=(i*53u)%598u;
        if(len>n.size-off)len=n.size-off;
        memset(part,0x5a,sizeof part);
        assert(fat64_read_range(&f,&n,off,part+1,len));
        assert(!memcmp(part+1,buf+off,len)&&part[0]==0x5a&&part[len+1]==0x5a);
    }
    assert(fat64_read_range(&f,&n,509,part,12)&&!memcmp(part,buf+509,12));
    assert(fat64_read_range(&f,&n,n.size,0,0));
    memset(part,0x5a,sizeof part);
    uint64_t reads=mock.reads;
    assert(!fat64_read_range(&f,&n,n.size,part,1)&&
           !fat64_read_range(&f,&n,SIZE_MAX,part,1)&&
           !fat64_read_range(&f,&n,0,part,SIZE_MAX)&&
           !fat64_read_range(&f,&n,0,0,1)&&mock.reads==reads&&part[0]==0x5a);
    /* A narrow read must not fetch unrelated data sectors. */
    mock.fail=f.data+9-2;
    assert(fat64_read_range(&f,&n,0,part,1)&&part[0]=='A');
    assert(!fat64_read_range(&f,&n,512,part,1));
    mock.fail=UINT64_MAX;
    uint8_t *fat=data+f.fat*512;uint32_t old=get32(fat+9*4);
    set32(fat+9*4,6);assert(!fat64_read_file(&f,&n,buf,sizeof buf)&&!fat64_read_range(&f,&n,0,part,1)); /* cycle */
    set32(fat+9*4,0x0fffffff);assert(!fat64_read_file(&f,&n,buf,sizeof buf)); /* short */
    set32(fat+9*4,0x0ffffff7);assert(!fat64_read_file(&f,&n,buf,sizeof buf)); /* bad */
    set32(fat+9*4,old);set32(fat+7*4,12);assert(!fat64_read_file(&f,&n,buf,sizeof buf));
    set32(fat+7*4,0x0fffffff);mock.fail=f.data+9-2;assert(!fat64_read_file(&f,&n,buf,sizeof buf));mock.fail=UINT64_MAX;
    set32(fat+2*4,2);assert(!fat64_lookup(&f,"/README.TXT",&n));set32(fat+2*4,0x0fffffff);
    assert(fat64_lookup(&f,"/bin/hello.elf",&n)&&n.size==elf_len);
    uint8_t *copy=malloc(elf_len);assert(copy&&fat64_read_file(&f,&n,copy,elf_len)&&!memcmp(copy,elf,elf_len));
    struct user64_plan plan;assert(user64_elf_plan(copy,elf_len,&plan));
    /* Corrupt BPB and bound checks, and preserve output on mount failure. */
    uint8_t save[512];memcpy(save,data,512);
    struct fat64 before=f;
    data[510]=0;assert(!fat64_mount(&f,&disk,0,disk.sectors)&&f.root==before.root);
    memcpy(data,save,512);data[13]=3;assert(!fat64_mount(&f,&disk,0,disk.sectors));
    memcpy(data,save,512);set32(data+32,100);assert(!fat64_mount(&f,&disk,0,disk.sectors));
    memcpy(data,save,512);set32(data+36,1);assert(!fat64_mount(&f,&disk,0,disk.sectors));
    memcpy(data,save,512);set32(data+44,0);assert(!fat64_mount(&f,&disk,0,disk.sectors));
    memcpy(data,save,512);assert(!fat64_mount(&f,&disk,0,disk.sectors-1));
    assert(vfs64_mount(&disk)&&!vfs64_mount(&disk));
    assert(vfs64_lookup("/bin/hello.elf",&n)&&vfs64_read(&n,copy,elf_len));
    assert(vfs64_lookup("/docs/chain.txt",&n)&&vfs64_read_range(&n,1023,part,10));
    for(unsigned i=0;i<10;i++)assert(part[i]=='A'+(1023+i)%26);
    assert(vfs64_lookup("/docs/empty.txt",&n)&&vfs64_read_range(&n,0,0,0)&&!vfs64_read_range(&n,0,part,1));
    assert(vfs64_lookup("/docs",&n)&&!vfs64_read_range(&n,0,0,0));
    puts("PASS: Phase 61 exact FAT32/VFS byte ranges, fragmented boundaries, EOF, invalid ranges, read failures and corruption");
    assert(stream64_check());
    struct stream64 stream;
    size_t got;
    assert(!stream64_open(&stream,"/docs"));
    assert(stream64_open(&stream,"/docs/empty.txt")&&stream64_eof(&stream));
    assert(stream64_read(&stream,0,0,&got)&&got==0);
    assert(stream64_open(&stream,"/docs/chain.txt"));
    assert(!stream64_read(&stream,0,1,&got)&&got==0);
    assert(stream64_read(&stream,buf,1,&got)&&got==1&&buf[0]=='A');
    reads=mock.reads;
    assert(stream64_seek(&stream,1000)&&stream64_read(&stream,buf,24,&got));
    assert(got==24&&mock.reads==reads);
    assert(!stream64_seek(&stream,SIZE_MAX)&&stream.position==1024);
    assert(stream64_seek(&stream,1023)&&stream64_read(&stream,buf,SIZE_MAX,&got));
    assert(got==278&&stream64_eof(&stream));
    for(unsigned i=0;i<got;i++)assert(buf[i]=='A'+(1023+i)%26);
    assert(stream64_read(&stream,buf,10,&got)&&!got);
    assert(stream64_seek(&stream,1024)&&!stream64_eof(&stream));
    /* Cache holds the tail. A failed refill must invalidate it. */
    struct fat64 layout;
    assert(fat64_mount(&layout,&disk,0,disk.sectors));
    mock.fail=layout.data+9-2;
    assert(stream64_seek(&stream,0)&&!stream64_read(&stream,buf,1,&got));
    assert(!got&&!stream.position&&!stream.buffer_length);
    mock.fail=UINT64_MAX;
    assert(stream64_read(&stream,buf,sizeof buf,&got)&&got==1301);
    for(unsigned i=0;i<got;i++)assert(buf[i]=='A'+i%26);
    stream64_close(&stream);
    assert(!stream64_eof(&stream)&&!stream64_seek(&stream,0));
    assert(!stream64_read(&stream,buf,1,&got)&&!got);
    puts("PHASE 62 BUFFERED STREAM HOST PASS");
    free(copy);free(elf);free(data);
    puts("PASS: block bounds and errors, actual FAT32 fixture, 8.3 paths, fragment chain, cycles, bad clusters, exact disk ELF and VFS");
}
static uint32_t config[64];
static uint32_t read_pci(void *ctx,struct pci64_addr a,unsigned off)
{
    (void)ctx;
    if(a.bus==0&&a.device==5&&a.function==0)return config[off/4];
    if(a.bus==2&&a.device==2&&a.function==0){
        if(off==0)return 0x11111234;
        if(off==12)return 0x00800000; /* multifunction */
        return 0;
    }
    if(a.bus==2&&a.device==2&&a.function==3&&off==0)return 0x33331234;
    if(a.bus==2&&a.device==2&&a.function==3)return 0;
    return UINT32_MAX;
}
static int pci_visit(void *ctx,const struct pci64_device *d)
{unsigned *n=ctx;if(d->vendor==0x1af4){assert(d->device==0x1042&&d->addr.device==5);(*n)++;}return 1;}
static void cap(unsigned off,unsigned next,unsigned len,unsigned type,unsigned bar,uint32_t offset,uint32_t length)
{
    config[off/4]=9u|(next<<8)|(len<<16)|(type<<24);
    config[off/4+1]=bar;config[off/4+2]=offset;config[off/4+3]=length;
}
static void pci_tests(void)
{
    config[0]=0x10421af4;config[1]=1u<<20;config[0x34/4]=0x40;config[0x20/4]=0x20000004;config[0x24/4]=1;
    cap(0x40,0x50,16,1,4,0,56);
    cap(0x50,0x64,20,2,4,0x3000,4096);config[0x60/4]=4;
    cap(0x64,0x74,16,3,4,0x1000,1);
    cap(0x74,0,16,4,4,0x2000,8);
    struct pci64_cap caps[5];struct pci64_addr addr={0,5,0};unsigned n=0,devices=0;
    assert(pci64_scan(read_pci,0,pci_visit,&n,&devices)&&devices==3&&n==1);
    assert(pci64_virtio_caps(read_pci,0,addr,caps)&&caps[1].physical==UINT64_C(0x120000000)&&
           caps[2].physical==UINT64_C(0x120003000)&&caps[2].notify_multiplier==4);
    uint32_t save=config[0x74/4];config[0x74/4]|=0x4000;assert(!pci64_virtio_caps(read_pci,0,addr,caps));config[0x74/4]=save;
    config[0x44/4]=5;assert(!pci64_virtio_caps(read_pci,0,addr,caps));config[0x44/4]=4;
    config[0x4c/4]=55;assert(!pci64_virtio_caps(read_pci,0,addr,caps));config[0x4c/4]=56;
    config[0x48/4]=UINT32_MAX;assert(!pci64_virtio_caps(read_pci,0,addr,caps));config[0x48/4]=0;
    config[0x20/4]=0x20000001;assert(!pci64_virtio_caps(read_pci,0,addr,caps));
    puts("PASS: PCI bus/function scan, modern capability traversal, 64-bit BAR, malformed capability and I/O BAR rejection");
}
static _Alignas(4096) uint8_t queue[4096];
static void queue_tests(void)
{
    uint8_t dest[512];const uint64_t pa=0x200000;
    /* Start close to wrap and exercise more than one ring revolution. */
    uint16_t prev=65530;vq64_w16(queue,VQ_AVAIL+2,prev);vq64_w16(queue,VQ_USED+2,prev);
    for(unsigned i=0;i<20;i++,prev++){
        memset(dest,0x55,sizeof dest);
        assert(vq64_submit(queue,pa,prev,UINT64_C(0x1234567800000000)+i));
        struct vq64_desc *desc=(void *)queue;
        assert(desc[0].addr==pa+VQ_HEADER&&desc[0].len==16&&desc[0].flags==1&&desc[0].next==1);
        assert(desc[1].addr==pa+VQ_DATA&&desc[1].len==512&&desc[1].flags==3&&desc[1].next==2);
        assert(desc[2].addr==pa+VQ_STATUS&&desc[2].len==1&&desc[2].flags==2);
        assert(vq64_r32(queue,VQ_HEADER)==0&&vq64_r32(queue,VQ_HEADER+8)==i&&vq64_r32(queue,VQ_HEADER+12)==0x12345678);
        assert(vq64_finish(queue,prev,dest)==0&&dest[0]==0x55&&!vq64_submit(queue,pa,prev,4));
        memset(queue+VQ_DATA,(int)i,512);queue[VQ_STATUS]=0;
        vq64_w32(queue,VQ_USED+4+8*(prev%8),0);vq64_w32(queue,VQ_USED+8+8*(prev%8),513);
        vq64_w16(queue,VQ_USED+2,(uint16_t)(prev+1));
        assert(vq64_finish(queue,prev,dest)==1&&dest[511]==i);
    }
    assert(vq64_submit(queue,pa,prev,1));
    memset(dest,0x55,sizeof dest);vq64_w16(queue,VQ_USED+2,(uint16_t)(prev+2));assert(vq64_finish(queue,prev,dest)==-1);
    assert(dest[0]==0x55);
    vq64_w16(queue,VQ_USED+2,(uint16_t)(prev+1));
    vq64_w32(queue,VQ_USED+4+8*(prev%8),1);assert(vq64_finish(queue,prev,dest)==-1);
    vq64_w32(queue,VQ_USED+4+8*(prev%8),0);vq64_w32(queue,VQ_USED+8+8*(prev%8),512);assert(vq64_finish(queue,prev,dest)==-1);
    vq64_w32(queue,VQ_USED+8+8*(prev%8),513);queue[VQ_STATUS]=1;assert(vq64_finish(queue,prev,dest)==-1);
    assert(dest[0]==0x55);
    puts("PASS: actual split-ring descriptor construction, read-only request, completion validation, duplicate rejection and 16-bit index wrap");
}
int main(int argc,char **argv)
{
    assert(argc==3);pci_tests();queue_tests();fat_tests(argv[1],argv[2]);
    puts("PHASE 36-40 HOST STORAGE TEST PASS");
}
