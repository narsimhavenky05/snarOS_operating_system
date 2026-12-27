#include "heap64.h"
#include "vmm64.h"
#include "pmm64.h"
#include "serial64.h"
#include "platform64.h"

static struct heap64 kernel_heap;
static __attribute__((used,noinline)) int grow(void *ctx,size_t off,size_t n)
{(void)ctx;return vmm64_heap_extend(off,n);}
static int serialized(void)
{
    uint64_t f;__asm__ volatile("pushfq; popq %0":"=r"(f)::"memory");return !(f&512);
}
int heap64_boot_init(void)
{
    if(!serialized()||!vmm64_heap_rollback_self_test())return 0;
    serial64_write("SNAROS P22 BACKING ROLLBACK OK\n");
    /* Function address formed explicitly for zero-linked relocated kernel. */
    heap64_grow_fn callback;
    __asm__ volatile("leaq grow(%%rip),%0":"=r"(callback));
    return heap64_init(&kernel_heap,(void *)(uintptr_t)HEAP64_BASE,HEAP64_CAPACITY,callback,0);
}
/* Single-BSP task-safe entry points. Preserve caller IF, and never block
   or schedule while the allocator owns its page-table/bitmap transaction. */
void *kmalloc(size_t n){uint64_t f=irq64_save();void *p=heap64_alloc(&kernel_heap,n);irq64_restore(f);return p;}
void kfree(void *p)
{
    uint64_t f=irq64_save();
    if(!heap64_free(&kernel_heap,p)){
        serial64_write("SNAROS P18 FAIL P22 INVALID FREE\n");halt64();
    }
    irq64_restore(f);
}
void *kcalloc(size_t n,size_t size){uint64_t f=irq64_save();void *p=heap64_calloc(&kernel_heap,n,size);irq64_restore(f);return p;}
void *krealloc(void *p,size_t n){uint64_t f=irq64_save();void *q=heap64_realloc(&kernel_heap,p,n);irq64_restore(f);return q;}
static void field(const char *s,uint64_t n){serial64_write(s);serial64_write("0x");serial64_hex(n);serial64_write("\n");}
int heap64_boot_self_test(void)
{
    struct pmm64 *p=pmm64_boot_state();struct pmm64_stats before,after;
    struct heap64_stats s;
    if(!pmm64_stats(p,&before)||!heap64_check(&kernel_heap,&s)||s.committed)return 0;
    unsigned char *a=kmalloc(6000),*b=kcalloc(200,3),*c=kmalloc(123);
    if(!a||!b||!c||((uintptr_t)a|(uintptr_t)b|(uintptr_t)c)&15)return 0;
    for(size_t i=0;i<6000;i++)a[i]=(unsigned char)(i^0x5a);
    for(size_t i=0;i<600;i++)if(b[i])return 0;
    if(heap64_free(&kernel_heap,a+16)||kmalloc(0)||kcalloc(SIZE_MAX,2)||
       krealloc(a,SIZE_MAX))return 0;
    unsigned char *q=krealloc(a,70000);
    if(!q)return 0;
    for(size_t i=0;i<6000;i++)if(q[i]!=(unsigned char)(i^0x5a))return 0;
    if(krealloc(q,3000)!=q)return 0;
    kfree(b);kfree(c);kfree(q);
    if(!heap64_check(&kernel_heap,&s)||s.live_blocks||s.largest_free!=s.committed-32||
       s.committed<=16384)return 0;
    serial64_write("SNAROS P22 GROW AND REALLOC OK\n");
    void *slots[64]={0};size_t sizes[64]={0};uint32_t seed=0x8230u;
    for(unsigned step=0;step<2048;step++){
        seed=seed*1664525u+1013904223u;unsigned i=(seed>>16)&63;
        if(slots[i]){
            unsigned char *x=slots[i];
            for(size_t k=0;k<sizes[i];k++)if(x[k]!=(unsigned char)(i+k))return 0;
            kfree(x);slots[i]=0;
        }else{
            sizes[i]=1+(seed&2047);unsigned char *x=kmalloc(sizes[i]);
            if(!x)return 0;
            slots[i]=x;for(size_t k=0;k<sizes[i];k++)x[k]=(unsigned char)(i+k);
        }
    }
    for(unsigned i=0;i<64;i++)if(slots[i])kfree(slots[i]);
    if(!heap64_check(&kernel_heap,&s)||s.live_blocks||s.largest_free!=s.committed-32||
       !vmm64_heap_check(s.committed)||!pmm64_stats(p,&after)||!pmm64_check(p)||
       after.allocated_frames-before.allocated_frames!=s.committed/4096||
       before.free_frames-after.free_frames!=s.committed/4096)return 0;
    unsigned char *first=kmalloc(32);if(!first)return 0;kfree(first);
    if(heap64_free(&kernel_heap,first))return 0;
    field("SNAROS P22 HEAP BYTES ",s.committed);
    field("SNAROS P22 HEAP FRAMES ",s.committed/4096);
    serial64_write("SNAROS P22 STRESS AND OWNERSHIP OK\n");
    return 1;
}
