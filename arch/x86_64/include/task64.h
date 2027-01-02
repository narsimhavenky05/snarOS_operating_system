#ifndef TASK64_H
#define TASK64_H
#include "cpu64.h"
#include "user64.h"
#define TASK64_MAX 8u
enum task64_state {TASK64_UNUSED,TASK64_READY,TASK64_RUNNING,TASK64_SLEEP,TASK64_BLOCKED,TASK64_DONE,TASK64_STOPPED};
struct task64_info { unsigned state;uint64_t runs; };
struct image100 { const void *data; size_t bytes; unsigned mode; };
unsigned task100_parent(void);
struct cpu64_frame *task100_io(struct cpu64_frame *);
int task100_pipeline(const struct image100 *,unsigned);
int task64_init(const struct boot64 *);
int task64_create(void (*fn)(void));
int task64_frame_valid(const struct cpu64_frame *);
struct cpu64_frame *task64_schedule(struct cpu64_frame *,int timer);
void task64_sleep(uint64_t ticks);
void task64_yield(void);
unsigned task64_current(void);
void task64_block(const void *channel);
unsigned task64_wake(const void *channel);
unsigned task64_snapshot(struct task64_info *out);
uint64_t task64_preemptions(void);
int task64_self_test(void);
struct sem64 {unsigned count;};
struct mutex64 {unsigned owner;};
void sem64_wait(struct sem64 *);
int sem64_signal(struct sem64 *);
int mutex64_lock(struct mutex64 *);
int mutex64_unlock(struct mutex64 *);
int task64_job_start(const void *,size_t,int);
int task64_job_control(unsigned,unsigned);
int task64_job_active(void);
void task64_job_putchar(char);
int task64_create_user(const void *,size_t,uint64_t mode,uint64_t probe);
int task64_wait_user(unsigned,struct user64_result *);
const struct user64_space *task64_user_space(unsigned);
struct cpu64_frame *task64_user_finish(struct cpu64_frame *,uint64_t,uint64_t,uint64_t);
#endif
