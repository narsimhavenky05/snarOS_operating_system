#ifndef SNAROS_CPU64_VECTORS_H
#define SNAROS_CPU64_VECTORS_H
#define CPU64_CODE_SELECTOR 0x08
#define CPU64_DATA_SELECTOR 0x10
#define CPU64_TSS_SELECTOR  0x18
#define CPU64_USER_DATA_SELECTOR 0x2b
#define CPU64_USER_CODE_SELECTOR 0x33
#define CPU64_SYSCALL_VECTOR 0x80
#define CPU64_IST_TEST_VECTOR 0xf1
#define CPU64_VECTOR_HAS_ERROR(v) ((v)==8 || (v)==10 || (v)==11 || (v)==12 || (v)==13 || (v)==14 || (v)==17 || (v)==21 || (v)==29 || (v)==30)
#endif
