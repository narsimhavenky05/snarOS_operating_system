#include "virtqueue64.h"
/* A single outstanding request. Arm three descriptors, then publish avail.idx.
   The caller notifies hardware only after success. Kernel owns DMA backing. */
int vq64_submit_op(volatile uint8_t *page,uint64_t pa,uint16_t prev,uint64_t sector,unsigned op,const void *src)
{
    if((op!=VQ64_IN&&op!=VQ64_OUT&&op!=VQ64_FLUSH)||(op==VQ64_OUT&&!src)||!page||!pa||(pa&4095)||pa>UINT64_MAX-4096||
       vq64_r16(page,VQ_USED+2)!=prev||vq64_r16(page,VQ_AVAIL+2)!=prev)return 0;
    volatile struct vq64_desc *d=(volatile void *)page;
    vq64_w32(page,VQ_HEADER,op);vq64_w32(page,VQ_HEADER+4,0);vq64_w64(page,VQ_HEADER+8,op==VQ64_FLUSH?0:sector);
    page[VQ_STATUS]=0xff;
    d[0]=(struct vq64_desc){pa+VQ_HEADER,16,1,1};
    if(op==VQ64_FLUSH)d[1]=(struct vq64_desc){pa+VQ_STATUS,1,2,0};
    else d[1]=(struct vq64_desc){pa+VQ_DATA,512,op==VQ64_IN?3:1,2};
    if(op==VQ64_OUT)for(unsigned j=0;j<512;j++)page[VQ_DATA+j]=((const uint8_t *)src)[j];
    d[2]=(struct vq64_desc){pa+VQ_STATUS,1,2,0};
    vq64_w16(page,VQ_AVAIL+4+2*(prev%VQ_N),0);
    vq64_barrier();vq64_w16(page,VQ_AVAIL+2,(uint16_t)(prev+1));vq64_barrier();
    return 1;
}
/* 0 = pending, -1 = broken/error completion, 1 = valid data. */
int vq64_finish_op(volatile uint8_t *page,uint16_t prev,unsigned op,void *dst)
{
    if(!page||(op==VQ64_IN&&!dst)||(op!=VQ64_IN&&op!=VQ64_OUT&&op!=VQ64_FLUSH))return -1;
    uint16_t idx=vq64_r16(page,VQ_USED+2);
    if(idx==prev)return 0;
    vq64_barrier();
    if(idx!=(uint16_t)(prev+1)||vq64_r32(page,VQ_USED+4+8*(prev%VQ_N))!=0||
       vq64_r32(page,VQ_USED+8+8*(prev%VQ_N))!=(op==VQ64_IN?513u:1u)||page[VQ_STATUS]!=0)return -1;
    if(op==VQ64_IN)for(unsigned j=0;j<512;j++)((unsigned char *)dst)[j]=page[VQ_DATA+j];
    return 1;
}

int vq64_submit(volatile uint8_t *p,uint64_t pa,uint16_t prev,uint64_t sector){return vq64_submit_op(p,pa,prev,sector,VQ64_IN,0);}
int vq64_finish(volatile uint8_t *p,uint16_t prev,void *dst){return vq64_finish_op(p,prev,VQ64_IN,dst);}
