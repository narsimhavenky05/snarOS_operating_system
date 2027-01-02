#ifndef USER64_H
#define USER64_H
#include <stdint.h>
#include <stddef.h>
#include "cpu64.h"
#define USER64_BASE UINT64_C(0x8000000000)
#define USER64_TOP (USER64_BASE+0x200000)
#define USER64_STACK (USER64_TOP-4*4096)
#define USER64_GUARD (USER64_STACK-4096)
#define USER64_MAX_PAGES 64
#define USER64_MAX_SEGMENTS 8
#define USER64_WRITE 1
#define USER64_EXIT 2
#define USER64_YIELD 3
#define USER64_GETPID 4
#define USER64_TICKS 5
#define USER64_OPEN 6
#define USER64_READ 7
#define USER64_FILE_WRITE 8
#define USER64_CLOSE 9
#define USER64_SEEK 10
#define USER100_GETPPID 11
struct user64_segment {uint64_t va,offset,files,mem;unsigned flags;};
struct user64_plan {uint64_t entry;unsigned count;struct user64_segment seg[USER64_MAX_SEGMENTS];};
struct user64_space {uint64_t root,pdpt,pd,pt;unsigned pages;};
struct user64_result {uint64_t kind,value,error;};
int user64_elf_plan(const void *,size_t,struct user64_plan *);
int user64_space_load(struct user64_space *,const void *,size_t,uint64_t *);
void user64_space_destroy(struct user64_space *);
int user64_copy_to(const struct user64_space *,uint64_t,const void *,size_t);
uint64_t fd64_syscall(const struct user64_space *,struct cpu64_frame *,unsigned);
void fd64_reap(unsigned);
int user64_copy_from(const struct user64_space *,void *,uint64_t,size_t);
uint64_t user64_physical(const struct user64_space *,uint64_t);
int user64_self_test(void);
int user64_run_hello(void);
struct cpu64_frame *user64_syscall(struct cpu64_frame *);
#endif
