#include "efi.h"
#include "boot64.h"
#include "elf64_load.h"
#include "boot64_validate.h"
#include "exit_boot.h"
#include "serial64.h"
extern const uint8_t kernel_blob_start[],kernel_blob_end[];
extern const uintptr_t efi_relocation_probe;
extern __attribute__((noreturn)) void handoff64(uint64_t entry,struct boot64 *info,uint64_t stack_top);
efi_status EFIAPI efi_main(efi_handle image,struct efi_system_table *st);
static const struct efi_guid gop_guid={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
struct config_entry { struct efi_guid guid; void *table; };
static const struct efi_guid acpi2={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
static uint64_t capture_acpi(const struct efi_system_table *st)
{
    if(st->hdr.size<sizeof *st||!st->configuration_table||st->number_of_table_entries>4096)return 0;
    const struct config_entry *entries=st->configuration_table;
    for(uint64_t i=0;i<st->number_of_table_entries;i++){
        const uint8_t *a=(const uint8_t *)&entries[i].guid,*b=(const uint8_t *)&acpi2;
        unsigned j=0;while(j<16&&a[j]==b[j])j++;
        if(j==16)return (uintptr_t)entries[i].table;
    }
    return 0;
}
static int range_ok(uint64_t base,uint64_t pages)
{
    return base!=0&&!(base&4095)&&base<UINT64_C(0x800000000000)&&
           pages<=(UINT64_C(0x800000000000)-base)/4096;
}
static void zero(void *p,size_t n)
{
    uint8_t *d=p;
    while(n--)*d++=0;
}
static void capture_gop(struct efi_boot_services *bs,struct boot64 *b)
{
    void *p=0;
    if(bs->locate_protocol(&gop_guid,0,&p)!=EFI_SUCCESS||!p)return;
    const struct efi_gop *g=p;
    if(!g->mode||!g->mode->info||g->mode->size_of_info<sizeof(struct efi_gop_info))return;
    const struct efi_gop_mode *m=g->mode;
    b->fb_base=m->framebuffer_base;b->fb_size=m->framebuffer_size;
    b->width=m->info->width;b->height=m->info->height;
    b->stride=m->info->pixels_per_scan_line;b->pixel_format=m->info->pixel_format;
    if(boot64_framebuffer_valid(b))b->flags|=BOOT64_FRAMEBUFFER;
    else {b->fb_base=b->fb_size=0;b->width=b->height=b->stride=b->pixel_format=0;}
}
efi_status EFIAPI efi_main(efi_handle image,struct efi_system_table *st)
{
    serial64_init();serial64_write("SNAROS P18 UEFI ENTRY\n");
    if(efi_relocation_probe!=(uintptr_t)&efi_main){serial64_write("SNAROS P18 FAIL RELOCATION\n");return EFI_LOAD_ERROR;}
    if(!st||st->hdr.signature!=EFI_SYSTEM_TABLE_SIGNATURE||!st->boot_services||
       st->hdr.size<offsetof(struct efi_system_table,boot_services)+sizeof(void*)||
       st->boot_services->hdr.signature!=EFI_BOOT_SERVICES_SIGNATURE||
       st->boot_services->hdr.size<sizeof(struct efi_boot_services))return EFI_UNSUPPORTED;
    struct efi_boot_services *bs=st->boot_services;
    if(!bs->allocate_pages||!bs->free_pages||!bs->get_memory_map||!bs->exit_boot_services||
       !bs->locate_protocol||!bs->set_watchdog_timer)return EFI_UNSUPPORTED;
    if(bs->set_watchdog_timer(0,0,0,0)!=EFI_SUCCESS)return EFI_UNSUPPORTED;
    size_t bytes=(size_t)((uintptr_t)kernel_blob_end-(uintptr_t)kernel_blob_start);
    struct elf64_plan plan;
    if(!elf64_plan_image(kernel_blob_start,bytes,&plan)){
        serial64_write("SNAROS P18 FAIL ELF\n");return EFI_LOAD_ERROR;
    }
    uint64_t kernel=0,stack=0,info=0,map=0;
    unsigned allocated=0;
    efi_status s=bs->allocate_pages(AllocateAnyPages,EfiLoaderCode,plan.span/4096,&kernel);
    if(s!=EFI_SUCCESS)goto fail;
    allocated=1;if(!range_ok(kernel,plan.span/4096)){s=EFI_UNSUPPORTED;goto fail;}
    s=bs->allocate_pages(AllocateAnyPages,EfiLoaderData,SNAROS_STACK_PAGES,&stack);
    if(s!=EFI_SUCCESS)goto fail;
    allocated=2;if(!range_ok(stack,SNAROS_STACK_PAGES)){s=EFI_UNSUPPORTED;goto fail;}
    s=bs->allocate_pages(AllocateAnyPages,EfiLoaderData,1,&info);
    if(s!=EFI_SUCCESS)goto fail;
    allocated=3;if(!range_ok(info,1)){s=EFI_UNSUPPORTED;goto fail;}
    s=bs->allocate_pages(AllocateAnyPages,EfiLoaderData,SNAROS_MAP_PAGES,&map);
    if(s!=EFI_SUCCESS)goto fail;
    allocated=4;if(!range_ok(map,SNAROS_MAP_PAGES)){s=EFI_UNSUPPORTED;goto fail;}
    if(!elf64_copy_image(kernel_blob_start,bytes,(void *)(uintptr_t)kernel,plan.span)){
        s=EFI_LOAD_ERROR;goto fail;
    }
    zero((void *)(uintptr_t)stack,SNAROS_STACK_PAGES*4096);
    zero((void *)(uintptr_t)info,4096);
    struct boot64 *b=(struct boot64 *)(uintptr_t)info;
    b->magic=SNAROS_BOOT64_MAGIC;b->version=SNAROS_BOOT64_VERSION;b->size=sizeof(*b);
    b->kernel_base=kernel;b->kernel_size=plan.span;b->stack_base=stack;
    b->stack_size=SNAROS_STACK_PAGES*4096;b->map_base=map;
    b->map_capacity=SNAROS_MAP_PAGES*4096;
    capture_gop(bs,b);
    b->rsdp=capture_acpi(st);
    serial64_write("SNAROS P18 ELF64 LOADED\n");
    int attempted=0;
    s=exit_boot(bs,image,b,&attempted);
    if(s!=EFI_SUCCESS){
        serial64_write("SNAROS P18 FAIL EXIT ");serial64_hex(s);serial64_write("\n");
        if(attempted)halt64(); /* No more firmware calls after a partial shutdown. */
        goto fail;
    }
    /* No firmware calls after this point. */
    __asm__ volatile("cli":::"memory");
    serial64_write("SNAROS P18 EXIT_BOOT_SERVICES OK\n");
    handoff64(kernel+plan.entry,b,stack+b->stack_size);
fail:
    serial64_write("SNAROS P18 FAIL LOADER ");serial64_hex(s);serial64_write("\n");
    if(allocated>=4)bs->free_pages(map,SNAROS_MAP_PAGES);
    if(allocated>=3)bs->free_pages(info,1);
    if(allocated>=2)bs->free_pages(stack,SNAROS_STACK_PAGES);
    if(allocated>=1)bs->free_pages(kernel,plan.span/4096);
    return s;
}
