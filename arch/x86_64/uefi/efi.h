#ifndef SNAROS_EFI_H
#define SNAROS_EFI_H
#include <stdint.h>
#include <stddef.h>

#define EFIAPI __attribute__((ms_abi))
typedef uint64_t efi_status;
typedef void *efi_handle;
typedef uint64_t efi_uintn;
typedef uint64_t efi_phys;
#define EFI_ERROR(n) (UINT64_C(0x8000000000000000) | (n))
#define EFI_SUCCESS UINT64_C(0)
#define EFI_INVALID_PARAMETER EFI_ERROR(2)
#define EFI_UNSUPPORTED EFI_ERROR(3)
#define EFI_BUFFER_TOO_SMALL EFI_ERROR(5)
#define EFI_LOAD_ERROR EFI_ERROR(1)
#define EFI_OUT_OF_RESOURCES EFI_ERROR(9)
#define EFI_SYSTEM_TABLE_SIGNATURE UINT64_C(0x5453595320494249)
#define EFI_BOOT_SERVICES_SIGNATURE UINT64_C(0x56524553544f4f42)
enum { AllocateAnyPages=0, EfiLoaderCode=1, EfiLoaderData=2 };
struct efi_guid { uint32_t a; uint16_t b,c; uint8_t d[8]; };
struct efi_header { uint64_t signature; uint32_t revision,size,crc,reserved; };
typedef efi_status (EFIAPI *efi_allocate_pages)(uint32_t,uint32_t,efi_uintn,efi_phys*);
typedef efi_status (EFIAPI *efi_free_pages)(efi_phys,efi_uintn);
typedef efi_status (EFIAPI *efi_get_memory_map)(efi_uintn*,void*,efi_uintn*,efi_uintn*,uint32_t*);
typedef efi_status (EFIAPI *efi_exit_boot_services)(efi_handle,efi_uintn);
typedef efi_status (EFIAPI *efi_locate_protocol)(const struct efi_guid*,void*,void**);
typedef efi_status (EFIAPI *efi_set_watchdog)(efi_uintn,uint64_t,efi_uintn,const uint16_t*);
struct efi_boot_services {
    struct efi_header hdr;
    void *raise_tpl,*restore_tpl;
    efi_allocate_pages allocate_pages;
    efi_free_pages free_pages;
    efi_get_memory_map get_memory_map;
    void *allocate_pool,*free_pool,*create_event,*set_timer,*wait_for_event,
        *signal_event,*close_event,*check_event,*install_protocol_interface,
        *reinstall_protocol_interface,*uninstall_protocol_interface,
        *handle_protocol,*reserved,*register_protocol_notify,*locate_handle,
        *locate_device_path,*install_configuration_table,*load_image,*start_image,
        *exit,*unload_image;
    efi_exit_boot_services exit_boot_services;
    void *get_next_monotonic_count,*stall;
    efi_set_watchdog set_watchdog_timer;
    void *connect_controller,*disconnect_controller,*open_protocol,*close_protocol,
        *open_protocol_information,*protocols_per_handle,*locate_handle_buffer;
    efi_locate_protocol locate_protocol;
};
struct efi_system_table {
    struct efi_header hdr;
    uint16_t *firmware_vendor;
    uint32_t firmware_revision;
    efi_handle console_in_handle;
    void *con_in;
    efi_handle console_out_handle;
    void *con_out;
    efi_handle stderr_handle;
    void *stderr;
    void *runtime_services;
    struct efi_boot_services *boot_services;
    efi_uintn number_of_table_entries;
    void *configuration_table;
};
struct efi_gop_info {
    uint32_t version,width,height,pixel_format;
    uint32_t red_mask,green_mask,blue_mask,reserved_mask;
    uint32_t pixels_per_scan_line;
};
struct efi_gop_mode {
    uint32_t max_mode,mode;
    struct efi_gop_info *info;
    efi_uintn size_of_info;
    efi_phys framebuffer_base;
    efi_uintn framebuffer_size;
};
struct efi_gop {
    void *query_mode,*set_mode,*blt;
    struct efi_gop_mode *mode;
};
_Static_assert(sizeof(void*)==8, "x64 EFI");
_Static_assert(sizeof(struct efi_header)==24, "EFI header");
_Static_assert(offsetof(struct efi_system_table,boot_services)==96, "EFI system table");
_Static_assert(offsetof(struct efi_boot_services,allocate_pages)==40, "EFI AllocatePages");
_Static_assert(offsetof(struct efi_boot_services,get_memory_map)==56, "EFI GetMemoryMap");
_Static_assert(offsetof(struct efi_boot_services,exit_boot_services)==232, "EFI ExitBootServices");
_Static_assert(offsetof(struct efi_boot_services,set_watchdog_timer)==256, "EFI watchdog");
_Static_assert(offsetof(struct efi_boot_services,locate_protocol)==320, "EFI LocateProtocol");
_Static_assert(offsetof(struct efi_gop_mode,framebuffer_base)==24, "GOP mode");
_Static_assert(sizeof(struct efi_gop_info)==36, "GOP info");
#endif
