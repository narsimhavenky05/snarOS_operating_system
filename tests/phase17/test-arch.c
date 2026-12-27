#define SNAROS_TEST
#define SNAROS_SCHED_TEST
#include <assert.h>
#include <stdio.h>
#include <arch/context.h>
#include <arch/boot.h>
#include <arch/atomic.h>

static arch_irq_state_t simulated_if = ARCH_IRQ_ENABLED_STATE;
static unsigned int trapped;
unsigned int task_test_irq_save(void)
{
    arch_irq_state_t old = simulated_if;
    simulated_if = 0;
    return old;
}
void task_test_irq_restore(unsigned int flags) { simulated_if = flags; }
arch_ptr_t task_test_read_sp(void) { return 0x87654u; }
void task_test_trap(void) { ++trapped; }
int task_register_probe(void) { return 1; }
int task_irq_register_probe(void) { return 1; }
static void test_entry(void) {}
static unsigned char stack[256] __attribute__((aligned(16)));

int main(void)
{
    assert(sizeof(virt_addr_t) == 4 && sizeof(phys_addr_t) == 4);
    assert(sizeof(arch_ptr_t) == sizeof(void *) && sizeof(boot_memory_map) == 3080);
    arch_irq_state_t a = arch_irq_save(), b = arch_irq_save();
    assert(arch_irq_state_enabled(a) && !arch_irq_state_enabled(b));
    arch_irq_restore(b);
    assert(!simulated_if);
    arch_irq_restore(a);
    assert(simulated_if == ARCH_IRQ_ENABLED_STATE);
    assert(arch_cpu_stack_pointer() == 0x87654u);
    arch_cpu_schedule_trap(); assert(trapped == 1);

    arch_ptr_t low = (arch_ptr_t)stack, top = low + sizeof(stack);
    interrupt_frame *f = arch_context_create(top, test_entry, 0);
    assert(arch_context_valid(f, low, top));
    assert((arch_ptr_t)f + sizeof(*f) == top - 4u);
    assert(*(uint32_t *)(top - 4u) == 0 && f->eflags == 2u);
    assert(f->eip == (uint32_t)(arch_ptr_t)test_entry);
    assert(f->cs == ARCH_KERNEL_CODE_SELECTOR && f->esp_saved == (uint32_t)(arch_ptr_t)f + 32u);
    arch_context_enable_irq(f);
    assert(f->eflags == 0x202u);
    assert(!arch_context_valid((interrupt_frame *)1, low, top));
    assert(!arch_context_valid(f, top, low));
    assert(!arch_context_valid(f, top - 4u, top));
    f->cs = 0; assert(!arch_context_valid(f, low, top));
    f->cs = ARCH_KERNEL_CODE_SELECTOR;
    assert(arch_context_valid(f, low, top));
    volatile uint32_t counter = 0xFFFFFFFFu;
    arch_atomic_store32(&counter, arch_atomic_load32(&counter) + 1u);
    assert(arch_atomic_load32(&counter) == 0);
    /* This is a borrowed pointer; do not dereference unmapped host memory. */
    assert((arch_ptr_t)arch_boot_memory_map() == ARCH_BOOT_MAP_ADDRESS);
    puts("PASS: target address widths, boot ABI, nested IRQ state, context layout/bounds and atomic tick wrap");
}
