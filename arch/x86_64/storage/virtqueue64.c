#include "virtqueue64.h"
/* A single outstanding request. Arm three descriptors, then publish avail.idx.
   The caller notifies hardware only after success. Kernel owns DMA backing. */
int vq64_submit(volatile uint8_t *page,uint64_t pa,uint16_t prev,uint64_t sector)
{
    if(!page||!pa||(pa&4095)||pa>UINT64_MAX-4096||
       vq64_r16(page,VQ_USED+2)!=prev||vq64_r16(page,VQ_AVAIL+2)!=prev)return 0;
    volatile struct vq64_desc *d=(volatile void *)page;
    vq64_w32(page,VQ_HEADER,0);vq64_w32(page,VQ_HEADER+4,0);vq64_w64(page,VQ_HEADER+8,sector);
    page[VQ_STATUS]=0xff;
    d[0]=(struct vq64_desc){pa+VQ_HEADER,16,1,1};
    d[1]=(struct vq64_desc){pa+VQ_DATA,512,3,2};
    d[2]=(struct vq64_desc){pa+VQ_STATUS,1,2,0};
    vq64_w16(page,VQ_AVAIL+4+2*(prev%VQ_N),0);
    vq64_barrier();vq64_w16(page,VQ_AVAIL+2,(uint16_t)(prev+1));vq64_barrier();
    return 1;
}
/* 0 = pending, -1 = broken/error completion, 1 = valid data. */
int vq64_finish(volatile uint8_t *page,uint16_t prev,void *dst)
{
    if(!page||!dst)return -1;
    uint16_t idx=vq64_r16(page,VQ_USED+2);
    if(idx==prev)return 0;
    vq64_barrier();
    if(idx!=(uint16_t)(prev+1)||vq64_r32(page,VQ_USED+4+8*(prev%VQ_N))!=0||
       vq64_r32(page,VQ_USED+8+8*(prev%VQ_N))!=513||page[VQ_STATUS]!=0)return -1;
    for(unsigned j=0;j<512;j++)((unsigned char *)dst)[j]=page[VQ_DATA+j];
    return 1;
}
