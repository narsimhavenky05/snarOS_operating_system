#ifndef SNAROS_EXIT_BOOT_H
#define SNAROS_EXIT_BOOT_H
#include "efi.h"
#include "boot64.h"
efi_status exit_boot(struct efi_boot_services *bs,efi_handle image,struct boot64 *b,int *attempted);
#endif
