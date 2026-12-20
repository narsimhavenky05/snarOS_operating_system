#ifndef SNAROS_PIC_H
#define SNAROS_PIC_H

#define PIC_IRQ_BASE 0x20u
#define PIC_IRQ_COUNT 16u

/* Call PIC functions with maskable interrupts disabled on this single CPU. */
void pic_initialize(void);
void pic_mask_irq(unsigned int irq);
void pic_unmask_irq(unsigned int irq);
unsigned short pic_get_mask(void);
int pic_begin_irq(unsigned int irq);
void pic_end_irq(unsigned int irq);

#endif
