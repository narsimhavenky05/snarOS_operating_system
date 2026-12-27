#ifndef SNAROS_APIC64_H
#define SNAROS_APIC64_H
#include <stdint.h>
#include "cpu64.h"
#define APIC64_SELF_VECTOR 0xe1u
#define APIC64_SPURIOUS_VECTOR 0xffu
#define APIC64_ID 0x020u
#define APIC64_VERSION 0x030u
#define APIC64_TPR 0x080u
#define APIC64_EOI 0x0b0u
#define APIC64_SVR 0x0f0u
#define APIC64_ISR 0x100u
#define APIC64_ICR 0x300u
#define APIC64_INITIAL_COUNT 0x380u
#define APIC64_SELF_IPI 0x3f0u
#define APIC64_MASK (1u<<16)
/* Serialized bootstrap CPU bus: xAPIC MMIO or already-enabled x2APIC MSRs. */
struct apic64_bus {
    uint32_t (*read)(void *,unsigned);
    void (*write)(void *,unsigned,uint32_t);
    void *ctx;
    int x2;
};
int apic64_configure(const struct apic64_bus *);
int apic64_send_self(const struct apic64_bus *);
int apic64_in_service(const struct apic64_bus *,unsigned);
int apic64_acknowledge(const struct apic64_bus *,unsigned);
int apic64_initialize(void);
int apic64_self_test(void);
int apic64_handle_irq(const struct cpu64_frame *);
uint32_t apic64_id(void);
uint64_t apic64_physical(void);
void apic64_calibration_start(void);
uint32_t apic64_timer_current(void);
void apic64_timer_stop(void);
void apic64_timer_periodic(uint32_t count);
void apic64_allow_irqs(void);
int apic64_external_eoi(unsigned vector);
#endif
