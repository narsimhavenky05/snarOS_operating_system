#include "storage64.h"
static uint32_t u32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint64_t u64(const uint8_t *p){return u32(p)|((uint64_t)u32(p+4)<<32);}
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){for(unsigned i=0;i<n;i++)if(a[i]!=b[i])return 0;return 1;}
static uint32_t crc(uint32_t c,const uint8_t *p,unsigned n)
{for(unsigned i=0;i<n;i++){c^=p[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((0u-(c&1))&0xedb88320u);}return c;}
static int nonzero(const uint8_t *p,unsigned n){for(unsigned i=0;i<n;i++)if(p[i])return 1;return 0;}
struct hdr{uint64_t first,last,table;uint32_t count,checksum;uint8_t guid[16];};
static int header(const struct block64 *d,uint64_t at,uint64_t other,struct hdr *h)
{
    uint8_t b[512];if(!block64_read(d,at,1,b)||!eq(b,(const uint8_t *)"EFI PART",8))return 0;
    unsigned len=u32(b+12);uint32_t sum=u32(b+16);
    if(u32(b+8)!=0x10000||len<92||len>512||u32(b+20)||u64(b+24)!=at||u64(b+32)!=other)return 0;
    for(unsigned i=16;i<20;i++)b[i]=0;
    if((~crc(~0u,b,len))!=sum||!nonzero(b+56,16))return 0;
    h->first=u64(b+40);h->last=u64(b+48);h->table=u64(b+72);h->count=u32(b+80);h->checksum=u32(b+88);
    for(unsigned i=0;i<16;i++)h->guid[i]=b[56+i];
    if(h->first<2||h->first>h->last||h->last>=d->sectors-1||!h->count||h->count>128||u32(b+84)!=128)return 0;
    unsigned sectors=(h->count+3)/4;
    if(h->table<2||h->table>=d->sectors-1||sectors>d->sectors-1-h->table)return 0;
    return at==1?h->table+sectors<=h->first:h->table>h->last;
}
static int gpt(const struct block64 *d,struct partition64 *out)
{
    if(d->sectors<68)return -1;
    struct hdr a,b;
    if(!header(d,1,d->sectors-1,&a)||!header(d,d->sectors-1,1,&b)||a.first!=b.first||a.last!=b.last||a.count!=b.count||a.checksum!=b.checksum||!eq(a.guid,b.guid,16))return -1;
    static const uint8_t basic[]={0xa2,0xa0,0xd0,0xeb,0xe5,0xb9,0x33,0x44,0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7};
    uint64_t starts[128],ends[128];unsigned occupied=0,found=0;uint32_t c=~0u;struct partition64 result={0};
    for(unsigned i=0;i<(a.count+3)/4;i++){
        uint8_t x[512],y[512];unsigned entries=a.count-i*4;if(entries>4)entries=4;
        if(!block64_read(d,a.table+i,1,x)||!block64_read(d,b.table+i,1,y)||!eq(x,y,entries*128))return -1;
        c=crc(c,x,entries*128);
        for(unsigned j=0;j<entries;j++){
            const uint8_t *p=x+j*128;if(!nonzero(p,16))continue;
            uint64_t first=u64(p+32),last=u64(p+40);
            if(!nonzero(p+16,16)||first<a.first||last>a.last||first>last)return -1;
            for(unsigned k=0;k<occupied;k++)if(first<=ends[k]&&last>=starts[k])return -1;
            starts[occupied]=first;ends[occupied++]=last;
            if(eq(p,basic,16)){if(++found!=1||(u64(p+48)&(UINT64_C(1)<<60)))return -1;result=(struct partition64){first,last-first+1,2};}
        }
    }
    if(~c!=a.checksum||found!=1)return -1;
    *out=result;return 1;
}
int partition64_find(const struct block64 *d,struct partition64 *out)
{
    uint8_t b[512];if(!d||!out||!block64_read(d,0,1,b)||b[510]!=0x55||b[511]!=0xaa)return -1;
    unsigned used=0,protect=0,found=0;struct partition64 result={0};uint64_t starts[4],ends[4];
    for(unsigned i=0;i<4;i++){
        const uint8_t *p=b+446+i*16;if(!nonzero(p,16))continue;
        unsigned type=p[4];uint64_t first=u32(p+8),count=u32(p+12);
        if((p[0]!=0&&p[0]!=0x80)||!type||!first||!count||first>=d->sectors||count>d->sectors-first)return -1;
        for(unsigned j=0;j<used;j++)if(first<=ends[j]&&first+count-1>=starts[j])return -1;
        starts[used]=first;ends[used++]=first+count-1;
        if(type==0xee){if(first!=1||count!=(d->sectors-1>UINT32_MAX?UINT32_MAX:d->sectors-1))return -1;protect++;}
        else if(type==0x0b||type==0x0c){if(++found!=1)return -1;result=(struct partition64){first,count,1};}
        else if(type==5||type==0x0f||type==0x85)return -1;
    }
    if(protect)return protect==1&&used==1?gpt(d,out):-1;
    if(!used)return 0;
    if(found!=1)return -1;
    *out=result;return 1;
}
