#ifndef PLATFORM64_H
#define PLATFORM64_H
#include "boot64.h"
#define IRQ64_KEYBOARD 0x31u
#define IRQ64_TIMER 0x40u
#define IRQ64_YIELD 0xf2u
#define IO64_MAX 8u
struct io64_info { uint32_t base,gsi,id; };
struct acpi64 {
    uint64_t lapic,hpet;
    unsigned cpus,io_count;
    struct io64_info io[IO64_MAX];
    uint32_t isa_gsi[16];
    uint16_t isa_flags[16];
};
typedef const uint8_t *(*acpi64_read_fn)(void *,uint64_t,size_t);
int acpi64_parse(acpi64_read_fn,void *,uint64_t,struct acpi64 *);
int platform64_discover(const struct boot64 *);
int platform64_init(void);
int platform64_route_keyboard(void);
int timer64_prepare(void);
void timer64_start(void);
void timer64_irq(void);
uint64_t timer64_ticks(void);
uint32_t io64_route_word(unsigned vector,unsigned flags);
static inline uint64_t irq64_save(void){uint64_t f;__asm__ volatile("pushfq; popq %0; cli":"=r"(f)::"memory");return f;}
static inline void irq64_restore(uint64_t f){if(f&512)__asm__ volatile("sti":::"memory");else __asm__ volatile("cli":::"memory");}
#endif
