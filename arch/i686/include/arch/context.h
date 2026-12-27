#ifndef SNAROS_ARCH_CONTEXT_H
#define SNAROS_ARCH_CONTEXT_H
#include <arch/cpu.h>
#include <arch/interrupt.h>

#define ARCH_CONTEXT_FRAME_BYTES (sizeof(interrupt_frame) + sizeof(uint32_t))

/* Call only after the entire stack is mapped and bounds are known.
   The dummy return word preserves the cdecl entry alignment. */
static inline interrupt_frame *arch_context_create(arch_ptr_t top,
                                                    void (*entry)(void),
                                                    arch_irq_state_t flags)
{
    interrupt_frame *frame = (interrupt_frame *)(top - ARCH_CONTEXT_FRAME_BYTES);
    *frame = (interrupt_frame){0};
    frame->esp_saved = (uint32_t)(arch_ptr_t)frame + 32u;
    frame->eip = (uint32_t)(arch_ptr_t)entry;
    frame->cs = ARCH_KERNEL_CODE_SELECTOR;
    frame->eflags = 2u | (flags & ARCH_IRQ_ENABLED_STATE);
    *(uint32_t *)(top - sizeof(uint32_t)) = 0;
    return frame;
}

/* Check bounds BEFORE dereferencing the saved frame. */
static inline int arch_context_valid(const interrupt_frame *f,
                                     arch_ptr_t minimum, arch_ptr_t top)
{
    arch_ptr_t p = (arch_ptr_t)f;
    return minimum <= top && top - minimum >= sizeof *f &&
           p >= minimum && p <= top - sizeof *f && !(p & 3u) &&
           (f->cs & 0xFFFFu) == ARCH_KERNEL_CODE_SELECTOR && (f->eflags & 2u);
}

static inline void arch_context_enable_irq(interrupt_frame *frame)
{
    frame->eflags |= ARCH_IRQ_ENABLED_STATE;
}

/* Existing native assembly probes keep their symbols for linkage/tests. */
extern int task_register_probe(void);
extern int task_irq_register_probe(void);
static inline int arch_context_probe(void) { return task_register_probe(); }
static inline int arch_context_irq_probe(void) { return task_irq_register_probe(); }
#endif
