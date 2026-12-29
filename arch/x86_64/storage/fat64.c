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
    struct fat64 x={disk,first,total,first+reserved+(uint64_t)active*fat,first+overhead,clusters,fat,root,spc};
    if(!valid_cluster(&x,root))return 0;
    if(!block64_read(disk,x.fat,1,b)||((le32(b)&UINT32_C(0x0ffffff8))!=FAT_EOC)||
       (le32(b+4)&UINT32_C(0x0fffffff))<FAT_EOC)return 0;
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
