.section .rodata.kernel,"a",@progbits
.balign 16
.globl kernel_blob_start,kernel_blob_end
kernel_blob_start:
    .incbin KERNEL_ELF_PATH
kernel_blob_end:
.section .note.GNU-stack,"",@progbits
