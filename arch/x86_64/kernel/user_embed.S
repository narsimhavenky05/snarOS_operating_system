.section .rodata
.global user64_elf_start,user64_elf_end
.hidden user64_elf_start,user64_elf_end
user64_elf_start:
.incbin USER_ELF_PATH
user64_elf_end:
.section .note.GNU-stack,"",@progbits
.section .rodata
.global flow100_start,flow100_end
.hidden flow100_start,flow100_end
flow100_start:
.incbin FLOW100_PATH
flow100_end:
