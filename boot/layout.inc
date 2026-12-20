/* Shared BIOS stages: physical addresses, 512-byte disk sectors. */
.equ STAGE2_ADDR,   0x8000
.equ STAGE2_SECTORS, 4
.equ KERNEL_ADDR,   0x10000
.equ KERNEL_LIMIT,  0x80000
.equ STACK_TOP,     0x90000
.equ MAP_ADDR,      0x5000
.equ MAP_ENTRIES,   MAP_ADDR + 8
.equ MAP_MAX,       128
.equ MAP_MAGIC,     0x534D4150
.equ E820_ENTRY,    24
