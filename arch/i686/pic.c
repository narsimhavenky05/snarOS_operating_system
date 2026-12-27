#include "pic.h"
#include "io.h"

#define MASTER_CMD  0x20u
#define MASTER_DATA 0x21u
#define SLAVE_CMD   0xA0u
#define SLAVE_DATA  0xA1u
#define EOI         0x20u
#define READ_ISR    0x0Bu
#define ICW1        0x11u

static unsigned short interrupt_mask;

static void io_wait(void)
{
    io_out8(0x80, 0);
}

static void write_masks(void)
{
    io_out8(MASTER_DATA, (unsigned char)interrupt_mask);
    io_out8(SLAVE_DATA, (unsigned char)(interrupt_mask >> 8));
}

void pic_initialize(void)
{
    interrupt_mask = 0xFFFFu;
    write_masks();

    io_out8(MASTER_CMD, ICW1); io_wait();
    io_out8(SLAVE_CMD, ICW1); io_wait();

    /* IRQ0-7 -> vectors 0x20-0x27, IRQ8-15 -> 0x28-0x2F. */
    io_out8(MASTER_DATA, PIC_IRQ_BASE); io_wait();
    io_out8(SLAVE_DATA, PIC_IRQ_BASE + 8u); io_wait();

    /* Slave connected to master IRQ2; slave identity 2. */
    io_out8(MASTER_DATA, 0x04); io_wait();
    io_out8(SLAVE_DATA, 0x02); io_wait();

    /* 8086 mode, normal explicit EOI. */
    io_out8(MASTER_DATA, 0x01); io_wait();
    io_out8(SLAVE_DATA, 0x01); io_wait();

    write_masks();
}

void pic_mask_irq(unsigned int irq)
{
    if (irq >= PIC_IRQ_COUNT) return;
    interrupt_mask |= (unsigned short)(1u << irq);
    /* Keep cascade open while at least one slave line is enabled. */
    if (irq >= 8u && (interrupt_mask & 0xFF00u) == 0xFF00u)
        interrupt_mask |= (1u << 2);
    write_masks();
}

void pic_unmask_irq(unsigned int irq)
{
    if (irq >= PIC_IRQ_COUNT) return;
    interrupt_mask &= (unsigned short)~(1u << irq);
    if (irq >= 8u) interrupt_mask &= (unsigned short)~(1u << 2);
    write_masks();
}

unsigned short pic_get_mask(void)
{
    unsigned short master = io_in8(MASTER_DATA);
    unsigned short slave = io_in8(SLAVE_DATA);
    return (unsigned short)(master | (slave << 8));
}

static unsigned char read_isr(unsigned short command_port)
{
    io_out8(command_port, READ_ISR);
    return io_in8(command_port);
}

int pic_begin_irq(unsigned int irq)
{
    if (irq >= PIC_IRQ_COUNT) return 0;
    if (irq == 7u && !(read_isr(MASTER_CMD) & 0x80u))
        return 0; /* Spurious master IRQ7: no EOI. */
    if (irq == 15u && !(read_isr(SLAVE_CMD) & 0x80u)) {
        io_out8(MASTER_CMD, EOI); /* Spurious slave: acknowledge cascade only. */
        return 0;
    }
    return 1;
}

void pic_end_irq(unsigned int irq)
{
    if (irq >= PIC_IRQ_COUNT) return;
    if (irq >= 8u) io_out8(SLAVE_CMD, EOI);
    io_out8(MASTER_CMD, EOI);
}
