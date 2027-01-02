.section .rodata
#define STRINGIN(x) #x
#define STRING(x) STRINGIN(x)
.global app_hello_start,app_hello_end
.hidden app_hello_start,app_hello_end
app_hello_start:
.incbin STRING(U110DIR/hello.elf)
app_hello_end:
.global app_echo_start,app_echo_end
.hidden app_echo_start,app_echo_end
app_echo_start:
.incbin STRING(U110DIR/echo.elf)
app_echo_end:
.global app_cat_start,app_cat_end
.hidden app_cat_start,app_cat_end
app_cat_start:
.incbin STRING(U110DIR/cat.elf)
app_cat_end:
.global app_wc_start,app_wc_end
.hidden app_wc_start,app_wc_end
app_wc_start:
.incbin STRING(U110DIR/wc.elf)
app_wc_end:
.global app_head_start,app_head_end
.hidden app_head_start,app_head_end
app_head_start:
.incbin STRING(U110DIR/head.elf)
app_head_end:
.global app_tail_start,app_tail_end
.hidden app_tail_start,app_tail_end
app_tail_start:
.incbin STRING(U110DIR/tail.elf)
app_tail_end:
.global app_grep_start,app_grep_end
.hidden app_grep_start,app_grep_end
app_grep_start:
.incbin STRING(U110DIR/grep.elf)
app_grep_end:
.global app_env_start,app_env_end
.hidden app_env_start,app_env_end
app_env_start:
.incbin STRING(U110DIR/env.elf)
app_env_end:
.global app_args_start,app_args_end
.hidden app_args_start,app_args_end
app_args_start:
.incbin STRING(U110DIR/args.elf)
app_args_end:
.global app_input_start,app_input_end
.hidden app_input_start,app_input_end
app_input_start:
.incbin STRING(U110DIR/input.elf)
app_input_end:
.global app_ids_start,app_ids_end
.hidden app_ids_start,app_ids_end
app_ids_start:
.incbin STRING(U110DIR/ids.elf)
app_ids_end:
.global app_fault_start,app_fault_end
.hidden app_fault_start,app_fault_end
app_fault_start:
.incbin STRING(U110DIR/fault.elf)
app_fault_end:
.global app_shell_start,app_shell_end
.hidden app_shell_start,app_shell_end
app_shell_start:
.incbin STRING(U110DIR/shell.elf)
app_shell_end:
.section .note.GNU-stack,"",@progbits
