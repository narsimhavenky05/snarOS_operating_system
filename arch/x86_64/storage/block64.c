#include "storage64.h"
int block64_read(const struct block64 *d,uint64_t lba,unsigned count,void *out)
{
    if(!d||!d->read||!out||!count||count>128||lba>=d->sectors||count>d->sectors-lba)return 0;
    unsigned char *p=out;
    for(unsigned i=0;i<count;i++)if(!d->read(d->context,lba+i,p+i*BLOCK64_SECTOR))return 0;
    return 1;
}
int block64_write(const struct block64 *d,uint64_t lba,unsigned count,const void *src)
{
    if(!d||!d->write||!d->flush||!src||!count||count>128||lba>=d->sectors||count>d->sectors-lba)return 0;
    const unsigned char *p=src;
    for(unsigned i=0;i<count;i++)if(!d->write(d->context,lba+i,p+i*512))return 0;
    return 1;
}
int block64_flush(const struct block64 *d){return d&&d->write&&d->flush&&d->flush(d->context);}
