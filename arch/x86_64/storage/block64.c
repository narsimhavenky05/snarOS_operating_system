#include "storage64.h"
int block64_read(const struct block64 *d,uint64_t lba,unsigned count,void *out)
{
    if(!d||!d->read||!out||!count||count>128||lba>=d->sectors||count>d->sectors-lba)return 0;
    unsigned char *p=out;
    for(unsigned i=0;i<count;i++)if(!d->read(d->context,lba+i,p+i*BLOCK64_SECTOR))return 0;
    return 1;
}
