#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "boot64_validate.h"
#include "elf64_load.h"
#include "exit_boot.h"

static uint64_t u64(const unsigned char *p){uint64_t v;memcpy(&v,p,8);return v;}
static void put64(unsigned char *p,uint64_t v){memcpy(p,&v,8);}
static void elf_test(const char *path)
{
    FILE *f=fopen(path,"rb");assert(f);
    assert(fseek(f,0,SEEK_END)==0);long n=ftell(f);assert(n>64);
    rewind(f);unsigned char *image=malloc((size_t)n);assert(image);
    assert(fread(image,1,(size_t)n,f)==(size_t)n);fclose(f);
    struct elf64_plan p;assert(elf64_plan_image(image,(size_t)n,&p));
    unsigned char *out=malloc(p.span);assert(out);
    memset(out,0xaa,p.span);
    assert(!elf64_copy_image(image,(size_t)n,out,p.span-1));
    assert(elf64_copy_image(image,(size_t)n,out,p.span));
    uint64_t ph=u64(image+32);uint16_t count;memcpy(&count,image+56,2);
    for(unsigned i=0;i<count;i++){
        const unsigned char *seg=image+ph+56*i;uint32_t type;
        memcpy(&type,seg,4);if(type!=1)continue;
        uint64_t offset=u64(seg+8),va=u64(seg+16),fs=u64(seg+32),ms=u64(seg+40);
        assert(memcmp(out+va,image+offset,fs)==0);
        for(uint64_t j=fs;j<ms;j++)assert(out[va+j]==0);
    }
    assert(!elf64_plan_image(image,63,&p));
    unsigned char original=image[4];image[4]=1;assert(!elf64_plan_image(image,n,&p));image[4]=original;
    uint64_t entry=u64(image+24);put64(image+24,UINT64_MAX);assert(!elf64_plan_image(image,n,&p));put64(image+24,entry);
    uint64_t filesz=u64(image+ph+32);put64(image+ph+32,UINT64_MAX);assert(!elf64_plan_image(image,n,&p));put64(image+ph+32,filesz);
    uint64_t off=u64(image+ph+8);put64(image+ph+8,UINT64_MAX);assert(!elf64_plan_image(image,n,&p));put64(image+ph+8,off);
    put64(image+32,UINT64_MAX);assert(!elf64_plan_image(image,n,&p));put64(image+32,ph);
    uint32_t saved_flags, bad_flags=7;
    memcpy(&saved_flags,image+ph+4,4);memcpy(image+ph+4,&bad_flags,4);
    assert(!elf64_plan_image(image,n,&p));memcpy(image+ph+4,&saved_flags,4);
    assert(count>=2);
    uint64_t second_va=u64(image+ph+56+16),second_pa=u64(image+ph+56+24);
    put64(image+ph+56+16,0);put64(image+ph+56+24,0);
    assert(!elf64_plan_image(image,n,&p));
    put64(image+ph+56+16,second_va);put64(image+ph+56+24,second_pa);
    assert(elf64_plan_image(image,n,&p));
    free(out);free(image);
    puts("PASS: actual ELF64 image, segment copying, BSS clearing, malformed ELF rejection");
}

static unsigned nm,ne,mode;
static efi_status EFIAPI fake_map(efi_uintn *bytes,void *map,efi_uintn *key,efi_uintn *stride,uint32_t *version)
{
    assert(map!=NULL);nm++;
    if(mode==2){*bytes+=4096;return EFI_BUFFER_TOO_SMALL;}
    assert(*bytes>=48);
    *bytes=48;*key=100+nm;*stride=48;*version=1;
    if(mode==3)*stride=32;
    return EFI_SUCCESS;
}
static efi_status EFIAPI fake_exit(efi_handle handle,efi_uintn key)
{
    assert(handle==(void *)1);assert(key==100+nm);assert(nm==ne+1);ne++;
    if(mode==1||ne==1)return EFI_INVALID_PARAMETER;
    return EFI_SUCCESS;
}
static void exit_test(void)
{
    struct efi_boot_services bs={0};
    bs.get_memory_map=fake_map;bs.exit_boot_services=fake_exit;
    uint8_t map[4096];
    struct boot64 boot={.map_base=(uintptr_t)map,.map_capacity=sizeof(map)};
    int attempted=0;
    nm=ne=mode=0;
    assert(exit_boot(&bs,(void*)1,&boot,&attempted)==EFI_SUCCESS);
    assert(attempted&&nm==2&&ne==2&&(boot.flags&BOOT64_EXITED)&&boot.map_size==48);
    boot.flags=0;nm=ne=0;mode=1;
    assert(exit_boot(&bs,(void*)1,&boot,&attempted)==EFI_INVALID_PARAMETER);
    assert(attempted&&nm==8&&ne==8&&!boot.flags);
    nm=ne=0;mode=2;
    assert(exit_boot(&bs,(void*)1,&boot,&attempted)==EFI_BUFFER_TOO_SMALL);
    assert(!attempted&&nm==1&&ne==0);
    nm=ne=0;mode=3;
    assert(exit_boot(&bs,(void*)1,&boot,&attempted)==EFI_UNSUPPORTED);
    assert(!attempted&&nm==1&&ne==0);
    puts("PASS: EFI Microsoft ABI calls, fresh memory-map key, retry limit, invalid stride and capacity");
}
static void dwrite(unsigned char *map,unsigned i,uint32_t type,uint64_t base,uint64_t pages)
{
    struct boot64_descriptor d={.type=type,.physical_start=base,.pages=pages};
    memcpy(map+i*48,&d,sizeof(d));
}
static void boot_test(void)
{
    struct boot64 *b=aligned_alloc(4096,4096);
    unsigned char *map=aligned_alloc(4096,SNAROS_MAP_PAGES*4096);
    assert(b&&map);memset(b,0,4096);memset(map,0,SNAROS_MAP_PAGES*4096);
    b->magic=SNAROS_BOOT64_MAGIC;b->version=SNAROS_BOOT64_VERSION;b->size=sizeof(*b);b->flags=BOOT64_EXITED;
    b->kernel_base=0x100000;b->kernel_size=8192;b->stack_base=0x200000;b->stack_size=65536;
    b->map_base=(uintptr_t)map;b->map_capacity=SNAROS_MAP_PAGES*4096;
    b->map_size=5*48;b->descriptor_size=48;b->descriptor_version=1;
    dwrite(map,0,1,b->kernel_base,2);dwrite(map,1,2,b->stack_base,16);
    dwrite(map,2,2,b->map_base,SNAROS_MAP_PAGES);
    dwrite(map,3,2,(uintptr_t)b,1);dwrite(map,4,7,0x400000,200);
    uint64_t pages=0;assert(boot64_validate(b,&pages)&&pages==200);
    b->flags=0;assert(!boot64_validate(b,&pages));b->flags=BOOT64_EXITED;
    dwrite(map,0,7,b->kernel_base,2);assert(!boot64_validate(b,&pages));dwrite(map,0,1,b->kernel_base,2);
    b->map_size++;assert(!boot64_validate(b,&pages));b->map_size--;
    b->fb_base=0x800000;b->fb_size=640*480*4;b->width=640;b->height=480;b->stride=640;
    b->flags|=BOOT64_FRAMEBUFFER;assert(boot64_validate(b,&pages));
    b->stride=639;assert(!boot64_validate(b,&pages));b->stride=640;
    b->fb_size--;assert(!boot64_validate(b,&pages));b->fb_size++;
    b->pixel_format=3;assert(!boot64_validate(b,&pages));b->pixel_format=1;
    assert(boot64_validate(b,&pages));free(map);free(b);
    puts("PASS: versioned boot ABI, 48-byte memory descriptor stride, reservation coverage, GOP bounds");
}
int main(int argc,char **argv)
{
    assert(argc==2);
    elf_test(argv[1]);exit_test();boot_test();
    puts("PHASE 18 HOST TEST PASS");
    return 0;
}
