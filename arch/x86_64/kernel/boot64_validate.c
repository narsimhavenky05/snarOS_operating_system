#include "boot64_validate.h"
static int address_range(uint64_t base,uint64_t size)
{
    /* This prototype uses the lower canonical identity range. */
    return base!=0&&size!=0&&base<UINT64_C(0x800000000000)&&
           size<=UINT64_C(0x800000000000)-base;
}
int boot64_framebuffer_valid(const struct boot64 *b)
{
    if(!b||!b->width||!b->height||b->stride<b->width||
       (b->pixel_format!=BOOT64_RGBX&&b->pixel_format!=BOOT64_BGRX)||
       !address_range(b->fb_base,b->fb_size)||(b->fb_base&3))return 0;
    return (uint64_t)b->stride*b->height<=b->fb_size/4;
}
static void descriptor(const struct boot64 *b,uint64_t offset,struct boot64_descriptor *d)
{
    const uint8_t *s=(const uint8_t *)(uintptr_t)b->map_base+offset;
    uint8_t *dest=(uint8_t *)d;
    for(size_t i=0;i<sizeof(*d);i++)dest[i]=s[i];
}
static int covers(const struct boot64 *b,uint64_t base,uint64_t length,uint32_t type)
{
    uint64_t cursor=base,end=base+length;
    while(cursor<end){
        uint64_t next=cursor;
        for(uint64_t off=0;off<b->map_size;off+=b->descriptor_size){
            struct boot64_descriptor d;
            descriptor(b,off,&d);
            if(d.type!=type||d.physical_start>cursor)continue;
            uint64_t de=d.physical_start+d.pages*SNAROS_PAGE64;
            if(de>next)next=de;
        }
        if(next==cursor)return 0;
        cursor=next;
    }
    return 1;
}
int boot64_validate(const struct boot64 *b,uint64_t *conventional_pages)
{
    if(!b||!conventional_pages||b->magic!=SNAROS_BOOT64_MAGIC||
       b->version!=SNAROS_BOOT64_VERSION||b->size!=sizeof(*b)||
       !(b->flags&BOOT64_EXITED)||(b->flags&~UINT64_C(3))||
       b->reserved||b->descriptor_version!=1||
       !address_range(b->kernel_base,b->kernel_size)||
       !address_range(b->stack_base,b->stack_size)||
       !address_range(b->map_base,b->map_capacity)||
       b->kernel_size>SNAROS_MAX_KERNEL||b->stack_size!=SNAROS_STACK_PAGES*SNAROS_PAGE64||
       b->map_capacity!=SNAROS_MAP_PAGES*SNAROS_PAGE64||
       ((b->kernel_base|b->kernel_size|b->stack_base|b->map_base)&4095)||
       !b->map_size||b->map_size>b->map_capacity||
       b->descriptor_size<sizeof(struct boot64_descriptor)||
       (b->descriptor_size&7)||b->map_size%b->descriptor_size||
       ((b->flags&BOOT64_FRAMEBUFFER)&&!boot64_framebuffer_valid(b)))return 0;
    uint64_t pages=0;
    for(uint64_t off=0;off<b->map_size;off+=b->descriptor_size){
        struct boot64_descriptor d;
        descriptor(b,off,&d);
        if((d.physical_start&4095)||!d.pages||
           d.pages>(UINT64_MAX-d.physical_start)/SNAROS_PAGE64)return 0;
        if(d.type==7){
            if(pages>UINT64_MAX-d.pages)return 0;
            pages+=d.pages;
        }
    }
    if(!covers(b,b->kernel_base,b->kernel_size,1)||
       !covers(b,b->stack_base,b->stack_size,2)||
       !covers(b,b->map_base,b->map_capacity,2)||
       !covers(b,(uint64_t)(uintptr_t)b,sizeof(*b),2))return 0;
    *conventional_pages=pages;
    return 1;
}
