#ifndef SNAROS_ARCH_IRQ_H
#define SNAROS_ARCH_IRQ_H
#include "pic.h"
/* Separate the boot-time IRQ routing contract from the generic kernel.
   PIC handling/masking/spurious rules remain in the i686 backend. */
static inline void arch_irq_controller_initialize(void) { pic_initialize(); }
static inline int arch_irq_start_timer_and_keyboard(void)
{
    pic_unmask_irq(0);
    pic_unmask_irq(1);
    return pic_get_mask() == 0xFFFCu;
}
#endif
