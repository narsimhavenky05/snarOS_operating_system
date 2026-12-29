#include "storage64.h"
#define FAT_EOC UINT32_C(0x0ffffff8)
static uint16_t le16(const uint8_t *p){return (uint16_t)(p[0]|(p[1]<<8));}
static uint32_t le32(const uint8_t *p){return (uint32_t)le16(p)|((uint32_t)le16(p+2)<<16);}
static int valid_cluster(const struct fat64 *f,uint32_t c){return c>=2&&c<UINT32_C(0x0ffffff0)&&c-2<f->clusters;}
int fat64_mount(struct fat64 *f,const struct block64 *disk,uint64_t first,uint64_t count)
{
    uint8_t b[512];
    if(!f||!disk||!count||first>=disk->sectors||count>disk->sectors-first||
       !block64_read(disk,first,1,b))return 0;
    unsigned spc=b[13],reserved=le16(b+14),copies=b[16];
    uint32_t total=le32(b+32),fat=le32(b+36),root=le32(b+44);
    uint16_t flags=le16(b+40);
    if(b[510]!=0x55||b[511]!=0xaa||(b[0]!=0xeb&&b[0]!=0xe9)||
       le16(b+11)!=512||!spc||spc>128||(spc&(spc-1))||
       !reserved||(copies!=1&&copies!=2)||le16(b+17)||le16(b+19)||le16(b+22)||
       !total||total>count||!fat||le16(b+42)||(flags&0xff70))return 0;
    uint64_t overhead=(uint64_t)reserved+(uint64_t)copies*fat;
    if(overhead>=total)return 0;
    uint32_t clusters=(uint32_t)((total-overhead)/spc);
    if(clusters<65525||clusters>=UINT32_C(0x0ffffff5)||
        (uint64_t)fat*128<(uint64_t)clusters+2)return 0;
    unsigned active=flags&0x80?flags&15:0;
    if(active>=copies)return 0;
    struct fat64 x={disk,first,total,first+reserved+(uint64_t)active*fat,first+overhead,clusters,fat,root,spc,0};
    /* Mutation is opt-in for our dedicated data fixture only. */
    unsigned known=first!=0&&copies==2&&flags==0&&spc==1&&reserved>=8&&
        le16(b+48)==1&&le16(b+50)==6&&le32(b+67)==0x534e4152&&disk->write&&disk->flush;
    static const char oem[]="SNAROS  ";
    for(unsigned i=0;i<8;i++)if(b[i+3]!=(uint8_t)oem[i])known=0;
    if(!valid_cluster(&x,root))return 0;
    if(!block64_read(disk,x.fat,1,b)||((le32(b)&UINT32_C(0x0ffffff8))!=FAT_EOC)||
       (le32(b+4)&UINT32_C(0x03ffffff))!=UINT32_C(0x03ffffff))return 0;
        if(known&&(le32(b+4)&0x0c000000)==0x0c000000){
        uint8_t mirror[512];int ok=block64_read(disk,x.fat+fat,1,mirror);
        for(unsigned i=0;ok&&i<512;i++)if(b[i]!=mirror[i])ok=0;
        for(unsigned i=1;ok&&i<=7;i+=6)
            ok=block64_read(disk,first+i,1,mirror)&&le32(mirror)==0x41615252&&le32(mirror+484)==0x61417272&&
                le32(mirror+488)==UINT32_MAX&&le32(mirror+492)==UINT32_MAX&&le32(mirror+508)==0xaa550000;
        x.writable=ok;
    }
    *f=x;return 1;
}
static int next_cluster(const struct fat64 *f,uint32_t c,uint32_t *next)
{
    uint8_t b[512];if(!valid_cluster(f,c)||c/128>=f->fat_sectors||
       !block64_read(f->disk,f->fat+c/128,1,b))return 0;
    uint32_t n=le32(b+(c%128)*4)&UINT32_C(0x0fffffff);
    if(n>=FAT_EOC){*next=0;return 1;}
    if(!valid_cluster(f,n)||n>=UINT32_C(0x0ffffff0))return 0;
    *next=n;return 1;
}
static uint64_t cluster_lba(const struct fat64 *f,uint32_t c)
{return f->data+(uint64_t)(c-2)*f->spc;}
static int upper(unsigned char c){return c>='a'&&c<='z'?c-32:c;}
static int safe_char(unsigned c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';}
static int name83(const char *p,size_t n,char out[11])
{
    if(!n||n>12)return 0;
    for(unsigned i=0;i<11;i++)out[i]=' ';
    unsigned base=0,ext=0,dot=0;
    for(size_t i=0;i<n;i++){
        unsigned c=(unsigned)upper((unsigned char)p[i]);
        if(c=='.'){
            if(dot||!base||i+1==n)return 0;
            dot=1;continue;
        }
        if(!safe_char(c))return 0;
        if(dot){if(ext==3)return 0;out[8+ext++]=(char)c;}
        else {if(base==8)return 0;out[base++]=(char)c;}
    }
    return base!=0;
}
static int decode(const uint8_t *e,struct vfs64_node *n)
{
    if(!e[0]||e[0]==0xe5||e[0]=='.'||(e[11]&0x08)||e[11]==0x0f)return 0;
    for(unsigned field=0;field<2;field++){
        unsigned start=field?8:0,end=field?11:8,padding=0;
        for(unsigned i=start;i<end;i++){
            if(e[i]==' ')padding=1;
            else if(padding||!safe_char(e[i]))return 0;
        }
    }
    unsigned pos=0;
    for(unsigned i=0;i<8&&e[i]!=' ';i++){
        if(!safe_char(e[i]))return 0;
        n->name[pos++]=(char)e[i];
    }
    if(!pos)return 0;
    if(e[8]!=' '){
        n->name[pos++]='.';
        for(unsigned i=8;i<11&&e[i]!=' ';i++){
            if(!safe_char(e[i]))return 0;
            n->name[pos++]=(char)e[i];
        }
    }
    n->name[pos]=0;n->directory=!!(e[11]&0x10);
    n->cluster=((uint32_t)(le16(e+20)&0x0fff)<<16)|le16(e+26);
    n->size=le32(e+28);
    return 1;
}
/* Validate a complete, bounded chain before exposing directory data.
   Detect repeated clusters rather than relying on a read timeout. */
static int chain(const struct fat64 *f,uint32_t c,uint32_t *list,unsigned limit,unsigned *count)
{
    unsigned n=0;
    if(!valid_cluster(f,c))return 0;
    while(c){
        if(n==limit)return 0;
        for(unsigned i=0;i<n;i++)if(list[i]==c)return 0;
        list[n++]=c;if(!next_cluster(f,c,&c))return 0;
    }
    *count=n;return 1;
}
static int scan_dir(const struct fat64 *f,uint32_t cluster,const char *key,struct vfs64_node *out,vfs64_visit_fn visit,void *ctx)
{
    uint32_t list[FAT64_DIR_LIMIT];unsigned count;
    if(!f||!chain(f,cluster,list,FAT64_DIR_LIMIT,&count))return 0;
    uint8_t b[512];
    for(unsigned i=0;i<count;i++)for(unsigned j=0;j<f->spc;j++){
        if(!block64_read(f->disk,cluster_lba(f,list[i])+j,1,b))return 0;
        for(unsigned k=0;k<512;k+=32){
            const uint8_t *e=b+k;
            if(!e[0])return key?0:1;
            struct vfs64_node node={0};if(!decode(e,&node))continue;
            if((node.directory||node.size)&&!valid_cluster(f,node.cluster))return 0;
            if(key){
                unsigned same=1;for(unsigned a=0;a<11;a++)if(e[a]!=(unsigned char)key[a])same=0;
                if(same){*out=node;return 1;}
            }else if(visit&&!visit(ctx,&node))return 0;
        }
    }
    return key?0:1;
}
int fat64_lookup(const struct fat64 *f,const char *path,struct vfs64_node *out)
{
    if(!f||!out||!path||*path!='/')return 0;
    struct vfs64_node node={.name="/",.cluster=f->root,.directory=1};
    unsigned depth=0,used=1;const char *p=path+1;
    while(*p){
        if(++depth>8||!node.directory)return 0;
        const char *first=p;size_t n=0;
        while(*p&&*p!='/'){if(++used>VFS64_PATH_LIMIT||++n>12)return 0;p++;}
        char key[11];if(!name83(first,n,key)||!scan_dir(f,node.cluster,key,&node,0,0))return 0;
        if(*p=='/'){p++;used++;if(!*p)return 0;}
    }
    *out=node;return 1;
}
int fat64_list(const struct fat64 *f,const struct vfs64_node *n,vfs64_visit_fn visit,void *ctx)
{return f&&n&&n->directory&&visit&&scan_dir(f,n->cluster,0,0,visit,ctx);}
int fat64_read_file(const struct fat64 *f,const struct vfs64_node *n,void *out,size_t cap)
{
    if(!f||!n||n->directory||n->size>cap||n->size>VFS64_FILE_LIMIT||(!out&&n->size))return 0;
    if(!n->size)return n->cluster==0;
    unsigned need=(n->size+f->spc*512-1)/(f->spc*512);
    uint32_t list[VFS64_FILE_LIMIT/512];unsigned count;
    if(!chain(f,n->cluster,list,need,&count)||count!=need)return 0;
    uint8_t b[512];size_t remain=n->size;uint8_t *d=out;
    for(unsigned i=0;i<count&&remain;i++)for(unsigned j=0;j<f->spc&&remain;j++){
        if(!block64_read(f->disk,cluster_lba(f,list[i])+j,1,b))return 0;
        unsigned bytes=remain>512?512:(unsigned)remain;
        for(unsigned k=0;k<bytes;k++)*d++=b[k];
        remain-=bytes;
    }
    return !remain;
}

/* Writable prototype: short names, one-sector clusters, mirrored FAT, no directory
   extension. Allocate new chains before publishing, then retire old chains. */
#define FAT_MASK UINT32_C(0x0fffffff)
#define FAT_CLEAN UINT32_C(0x08000000)
#define FAT_CHAIN_MAX (VFS64_FILE_LIMIT/512)
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){put16(p,(uint16_t)v);put16(p+2,(uint16_t)(v>>16));}
static void zero(uint8_t *p,unsigned n){for(unsigned i=0;i<n;i++)p[i]=0;}
static int pair(const struct fat64 *f,unsigned sector,uint8_t b[512])
{
    uint8_t other[512];
    if(sector>=f->fat_sectors||!block64_read(f->disk,f->fat+sector,1,b)||!block64_read(f->disk,f->fat+f->fat_sectors+sector,1,other))return 0;
    for(unsigned i=0;i<512;i++)if(b[i]!=other[i])return 0;
    return 1;
}
static int set_fat(struct fat64 *f,uint32_t c,uint32_t old,uint32_t value)
{
    uint8_t b[512];
    if((c!=1&&!valid_cluster(f,c))||!pair(f,c/128,b))return 0;
    uint8_t *p=b+(c%128)*4;uint32_t raw=le32(p);
    if((raw&FAT_MASK)!=old)return 0;
    put32(p,(raw&~FAT_MASK)|value);
    return block64_write(f->disk,f->fat+c/128,1,b)&&block64_write(f->disk,f->fat+f->fat_sectors+c/128,1,b);
}
static int clean(struct fat64 *f,int value)
{
    uint8_t b[512];if(!pair(f,0,b))return 0;
    uint32_t old=le32(b+4)&FAT_MASK;
    return set_fat(f,1,old,value?old|FAT_CLEAN:old&~FAT_CLEAN)&&block64_flush(f->disk);
}
struct slot{uint64_t lba;unsigned off,exists;uint32_t parent;uint8_t entry[32];};
static int find_slot(const struct fat64 *f,const char *path,struct slot *s,char key[11])
{
    char parent[VFS64_PATH_LIMIT+1];unsigned n=0,last=0;
    if(!path||*path!='/')return 0;
    while(path[n]){if(n==VFS64_PATH_LIMIT)return 0;if(path[n]=='/')last=n;n++;}
    if(!name83(path+last+1,n-last-1,key))return 0;
    unsigned plen=last?last:1;
    for(unsigned i=0;i<plen;i++)parent[i]=path[i];
    parent[plen]=0;
    struct vfs64_node dir;if(!fat64_lookup(f,parent,&dir)||!dir.directory)return 0;
    uint32_t list[FAT64_DIR_LIMIT];unsigned count;
    if(!chain(f,dir.cluster,list,FAT64_DIR_LIMIT,&count))return 0;
    *s=(struct slot){.parent=dir.cluster};
    for(unsigned i=0;i<count;i++){
        uint8_t b[512];uint64_t lba=cluster_lba(f,list[i]);
        if(!block64_read(f->disk,lba,1,b))return 0;
        for(unsigned k=0;k<512;k+=32){
            uint8_t *e=b+k;
            if(!e[0]||e[0]==0xe5){
                /* Keep an end sentinel; no directory expansion. */
                if(!s->lba&&(e[0]==0xe5||k<480)){s->lba=lba;s->off=k;for(unsigned j=0;j<32;j++)s->entry[j]=e[j];}
                if(!e[0])return 1;
                continue;
            }
            unsigned same=1;for(unsigned j=0;j<11;j++)if(e[j]!=(uint8_t)key[j])same=0;
            if(same){
                if(s->exists||e[11]==0x0f||(e[11]&9))return 0;
                s->lba=lba;s->off=k;s->exists=1;for(unsigned j=0;j<32;j++)s->entry[j]=e[j];
            }
        }
    }
    return 1;
}
static int empty_dir(const struct fat64 *f,uint32_t c)
{
    uint8_t b[512];
    if(!block64_read(f->disk,cluster_lba(f,c),1,b))return 0;
    if(b[0]!='.'||b[1]!=' '||b[32]!='.'||b[33]!='.'||!(b[11]&16)||!(b[43]&16))return 0;
    for(unsigned k=64;k<512;k+=32){if(!b[k])return 1;if(b[k]!=0xe5)return 0;}
    return 1;
}
static int get_old(const struct fat64 *f,const struct slot *s,int directory,uint32_t *old,unsigned *n)
{
    *n=0;if(!s->exists)return 1;
    struct vfs64_node node={0};
    if(!decode(s->entry,&node)||node.directory!=(unsigned)directory||(s->entry[11]&1))return 0;
    if(directory){
        if(node.cluster==f->root||!chain(f,node.cluster,old,1,n)||*n!=1||!empty_dir(f,node.cluster))return 0;
    }else{
        if(node.size>VFS64_FILE_LIMIT)return 0;
        unsigned need=(node.size+511)/512;
        if(!need)return node.cluster==0;
        if(!chain(f,node.cluster,old,need,n)||*n!=need)return 0;
    }
    for(unsigned i=0;i<*n;i++){uint8_t b[512];if(old[i]==s->parent||old[i]==f->root||!pair(f,old[i]/128,b))return 0;}
    return 1;
}
static int find_free(const struct fat64 *f,uint32_t *fresh,unsigned need)
{
    unsigned n=0;
    /* Scan at most this fixture's 64 MiB FAT geometry. */
    for(unsigned sec=0;n<need&&sec<f->fat_sectors&&sec<1024;sec++){
        uint8_t b[512];if(!pair(f,sec,b))return 0;
        for(unsigned j=0;j<128&&n<need;j++){
            uint32_t c=sec*128+j;
            if(valid_cluster(f,c)&&!(le32(b+j*4)&FAT_MASK))fresh[n++]=c;
        }
    }
    return n==need;
}
static void entry(uint8_t *e,const char key[11],unsigned attr,uint32_t c,uint32_t size)
{
    zero(e,32);for(unsigned i=0;i<11;i++)e[i]=(uint8_t)key[i];
    e[11]=(uint8_t)attr;put16(e+20,(uint16_t)(c>>16));put16(e+26,(uint16_t)c);put32(e+28,size);
}
static int mutate(struct fat64 *f,const char *path,const void *data,size_t size,int op)
{
    /* 0 replace/create file; 1 mkdir; 2 remove file; 3 remove empty directory */
    if(!f||!f->writable||size>VFS64_FILE_LIMIT||(!data&&size))return 0;
    struct slot s;char key[11];uint32_t old[FAT_CHAIN_MAX],fresh[FAT_CHAIN_MAX];unsigned n;
    if(!find_slot(f,path,&s,key)||!s.lba||(op==1&&s.exists)||(op>=2&&!s.exists)||
       !get_old(f,&s,op==3,old,&n))return 0;
    unsigned need=op==1?1:op==0?(unsigned)((size+511)/512):0;
    if(!find_free(f,fresh,need))return 0;
    /* From this point every failed write/flush quarantines the volume. */
    if(!clean(f,0))goto fail;
    for(unsigned i=0;i<need;i++){
        uint8_t b[512];zero(b,512);
        if(op==1){
            entry(b,".          ",16,fresh[0],0);
            entry(b+32,"..         ",16,s.parent==f->root?0:s.parent,0);
        }else{
            size_t offset=(size_t)i*512;size_t bytes=size-offset;if(bytes>512)bytes=512;
            for(size_t j=0;j<bytes;j++)b[j]=((const uint8_t *)data)[offset+j];
        }
        if(!block64_write(f->disk,cluster_lba(f,fresh[i]),1,b))goto fail;
    }
    for(unsigned i=0;i<need;i++)if(!set_fat(f,fresh[i],0,i+1<need?fresh[i+1]:FAT_MASK))goto fail;
    if(!block64_flush(f->disk))goto fail;
    uint8_t b[512];if(!block64_read(f->disk,s.lba,1,b))goto fail;
    for(unsigned i=0;i<32;i++)if(b[s.off+i]!=s.entry[i])goto fail;
    if(op>=2)b[s.off]=0xe5;
    else{
        if(!s.entry[0])b[s.off+32]=0;
        entry(b+s.off,key,op==1?16:32,need?fresh[0]:0,(uint32_t)size);
    }
    if(!block64_write(f->disk,s.lba,1,b)||!block64_flush(f->disk))goto fail;
    for(unsigned i=0;i<n;i++){
        uint8_t fat[512];if(!pair(f,old[i]/128,fat))goto fail;
        uint32_t value=le32(fat+(old[i]%128)*4)&FAT_MASK;
        if((i+1<n?value!=old[i+1]:value<FAT_EOC)||!set_fat(f,old[i],value,0))goto fail;
    }
    if(!block64_flush(f->disk)||!clean(f,1))goto fail;
    return 1;
fail:
    f->writable=0;return 0;
}
int fat64_write_file(struct fat64 *f,const char *p,const void *d,size_t n){return mutate(f,p,d,n,0);}
int fat64_mkdir(struct fat64 *f,const char *p){return mutate(f,p,0,0,1);}
int fat64_remove(struct fat64 *f,const char *p,int dir){return mutate(f,p,0,0,dir?3:2);}
