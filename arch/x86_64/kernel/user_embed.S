.section .rodata
.global user64_elf_start,user64_elf_end
.hidden user64_elf_start,user64_elf_end
user64_elf_start:
.incbin USER_ELF_PATH
user64_elf_end:
.section .note.GNU-stack,"",@progbits
