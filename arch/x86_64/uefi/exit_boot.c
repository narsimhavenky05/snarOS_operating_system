#include "exit_boot.h"
/* No allocations, logging, protocol calls or firmware output between GetMemoryMap and ExitBootServices. */
efi_status exit_boot(struct efi_boot_services *bs,efi_handle image,struct boot64 *b,int *attempted)
{
    *attempted=0;
    for(unsigned retry=0;retry<8;retry++){
        efi_uintn bytes=b->map_capacity,key=0,stride=0;
        uint32_t version=0;
        efi_status s=bs->get_memory_map(&bytes,(void *)(uintptr_t)b->map_base,&key,&stride,&version);
        if(s!=EFI_SUCCESS)return s;
        if(!bytes||bytes>b->map_capacity||stride<sizeof(struct boot64_descriptor)||
           (stride&7)||bytes%stride||version!=1)return EFI_UNSUPPORTED;
        b->map_size=bytes; b->descriptor_size=stride; b->descriptor_version=version;
        *attempted=1;
        s=bs->exit_boot_services(image,key);
        if(s==EFI_SUCCESS){b->flags|=BOOT64_EXITED;return s;}
        if(s!=EFI_INVALID_PARAMETER)return s;
    }
    return EFI_INVALID_PARAMETER;
}
