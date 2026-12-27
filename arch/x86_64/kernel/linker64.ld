OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(kernel64_entry)
PHDRS { text PT_LOAD FLAGS(5); rodata PT_LOAD FLAGS(4); data PT_LOAD FLAGS(6); }
SECTIONS
{
    . = 0;
    .text : { __kernel_text_start = .; KEEP(*(.text.entry)) *(.text .text.*) } :text
    . = ALIGN(4096);
    .rodata : { __kernel_rodata_start = .; *(.rodata .rodata.*) } :rodata
    . = ALIGN(4096);
    .data : { __kernel_data_start = .; *(.data .data.*) } :data
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } :data
    __kernel_end = ALIGN(4096);
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
    ASSERT(__kernel_end <= 0x1000000, "kernel64 image exceeds loader contract")
}
