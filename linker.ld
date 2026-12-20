ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    stack PT_GNU_STACK FLAGS(6);
}

SECTIONS
{
    . = 0x10000;

    __kernel_start = .;

    .text :
    {
        KEEP(*(.text.entry))
        *(.text)
        *(.text.*)
    } :text

    .rodata ALIGN(16) :
    {
        *(.rodata)
        *(.rodata.*)
    } :text

    .data ALIGN(4096) :
    {
        *(.data)
        *(.data.*)
    } :data

    __kernel_file_end = .;

    .bss ALIGN(16) (NOLOAD) :
    {
        __bss_start = .;
        *(.bss)
        *(.bss.*)
        *(COMMON)
        __bss_end = .;
    } :data

    __kernel_end = .;

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }

    ASSERT(__kernel_file_end <= 0x80000,
           "Kernel image exceeds BIOS load window")
    ASSERT(__kernel_end <= 0x80000,
           "Kernel and BSS exceed reserved conventional-memory window")
}
