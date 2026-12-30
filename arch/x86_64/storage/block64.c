#include "storage64.h"
/* Single synchronous data device. Never cache pending writes. */
struct line {uint64_t sector;unsigned valid;unsigned char data[512];};
static struct line lines[32];
static const struct block64 *cached;
static uint64_t hits,misses;
void block64_cache_start(const struct block64 *d)
{
    cached=d;hits=misses=0;
    for(unsigned i=0;i<32;i++)lines[i].valid=0;
}
uint64_t block64_hits(void){return hits;}
uint64_t block64_misses(void){return misses;}
static void invalidate(void){for(unsigned i=0;i<32;i++)lines[i].valid=0;}
int block64_read(const struct block64 *d,uint64_t lba,unsigned count,void *out)
{
    if(!d||!d->read||!out||!count||count>128||lba>=d->sectors||count>d->sectors-lba)return 0;
    unsigned char *p=out;
    for(unsigned i=0;i<count;i++,p+=512){
        uint64_t sector=lba+i;struct line *l=&lines[(sector^(sector>>10))%32];
        if(d==cached&&l->valid&&l->sector==sector){
            hits++;for(unsigned j=0;j<512;j++)p[j]=l->data[j];
        }else{
            if(!d->read(d->context,sector,p)){invalidate();return 0;}
            if(d==cached){
                misses++;l->sector=sector;
                for(unsigned j=0;j<512;j++)l->data[j]=p[j];
                l->valid=1;
            }
        }
    }
    return 1;
}
int block64_write(const struct block64 *d,uint64_t lba,unsigned count,const void *src)
{
    if(!d||!d->write||!d->flush||!src||!count||count>128||lba>=d->sectors||count>d->sectors-lba)return 0;
    const unsigned char *p=src;
    for(unsigned i=0;i<count;i++){
        uint64_t sector=lba+i;
        if(d==cached)lines[(sector^(sector>>10))%32].valid=0;
        if(!d->write(d->context,sector,p+i*512)){invalidate();return 0;}
    }
    return 1;
}
int block64_flush(const struct block64 *d)
{
    if(d&&d->write&&d->flush&&d->flush(d->context))return 1;
    invalidate();return 0;
}
