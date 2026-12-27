#ifndef SNAROS_ARCH_CPU_H
#define SNAROS_ARCH_CPU_H
#include <arch/types.h>

#define ARCH_IRQ_ENABLED_STATE 0x200u

static inline int arch_irq_state_enabled(arch_irq_state_t flags)
{
    return (flags & ARCH_IRQ_ENABLED_STATE) != 0;
}

#ifdef SNAROS_SCHED_TEST
/* Preserve the Phase 16 host harness; no real privileged instructions. */
extern unsigned int task_test_irq_save(void);
extern void task_test_irq_restore(unsigned int);
extern arch_ptr_t task_test_read_sp(void);
extern void task_test_trap(void);
static inline arch_irq_state_t arch_irq_save(void) { return task_test_irq_save(); }
static inline void arch_irq_restore(arch_irq_state_t flags)
{
    task_test_irq_restore(flags & ARCH_IRQ_ENABLED_STATE);
}
static inline arch_ptr_t arch_cpu_stack_pointer(void) { return task_test_read_sp(); }
static inline void arch_cpu_schedule_trap(void) { task_test_trap(); }
static inline void arch_cpu_idle(void) {}
#else
static inline arch_irq_state_t arch_irq_save(void)
{
    arch_irq_state_t flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory", "cc");
    return flags & ARCH_IRQ_ENABLED_STATE;
}
static inline void arch_irq_restore(arch_irq_state_t flags)
{
    if (arch_irq_state_enabled(flags)) __asm__ volatile ("sti" ::: "memory");
    else __asm__ volatile ("cli" ::: "memory");
}
static inline arch_ptr_t arch_cpu_stack_pointer(void)
{
    arch_ptr_t sp;
    __asm__ volatile ("mov %%esp, %0" : "=r"(sp));
    return sp;
}
static inline void arch_cpu_schedule_trap(void)
{
    __asm__ volatile ("int $0x30" ::: "memory", "cc");
}
static inline void arch_cpu_idle(void)
{
    __asm__ volatile ("sti; hlt" ::: "memory");
}
#endif

static inline void arch_irq_disable(void) { __asm__ volatile ("cli" ::: "memory"); }
static inline void arch_irq_enable(void) { __asm__ volatile ("sti" ::: "memory"); }
/* Deliberate fault-test helper; do not call for ordinary memory access. */
static inline void arch_cpu_fault_write32(virt_addr_t va, uint32_t value)
{
    __asm__ volatile ("movl %1, (%0)" : : "r"((arch_ptr_t)va), "r"(value) : "memory");
}
static inline void arch_cpu_fault_read32(virt_addr_t va)
{
    __asm__ volatile ("movl (%0), %%eax" : : "r"((arch_ptr_t)va) : "eax", "memory");
}
#endif
