#ifndef VIRTQUEUE64_H
#define VIRTQUEUE64_H
#include <stdint.h>
#define VQ_N 8u
#define VQ_AVAIL 128u
#define VQ_USED 256u
#define VQ_HEADER 512u
#define VQ_STATUS 528u
#define VQ_DATA 1024u
struct vq64_desc {uint64_t addr;uint32_t len;uint16_t flags,next;};
_Static_assert(sizeof(struct vq64_desc)==16,"virtio descriptor ABI");
static inline void vq64_barrier(void){__atomic_thread_fence(__ATOMIC_SEQ_CST);}
static inline uint16_t vq64_r16(volatile uint8_t *p,unsigned off){return *(volatile uint16_t *)(p+off);}
static inline uint32_t vq64_r32(volatile uint8_t *p,unsigned off){return *(volatile uint32_t *)(p+off);}
static inline void vq64_w16(volatile uint8_t *p,unsigned off,uint16_t v){*(volatile uint16_t *)(p+off)=v;}
static inline void vq64_w32(volatile uint8_t *p,unsigned off,uint32_t v){*(volatile uint32_t *)(p+off)=v;}
static inline void vq64_w64(volatile uint8_t *p,unsigned off,uint64_t v){vq64_w32(p,off,(uint32_t)v);vq64_w32(p,off+4,(uint32_t)(v>>32));}
int vq64_submit(volatile uint8_t *,uint64_t,uint16_t,uint64_t);
int vq64_finish(volatile uint8_t *,uint16_t,void *);
enum {VQ64_IN=0,VQ64_OUT=1,VQ64_FLUSH=4};
int vq64_submit_op(volatile uint8_t *,uint64_t,uint16_t,uint64_t,unsigned,const void *);
int vq64_finish_op(volatile uint8_t *,uint16_t,unsigned,void *);
#endif
