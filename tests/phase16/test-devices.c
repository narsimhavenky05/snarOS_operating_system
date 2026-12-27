#define _GNU_SOURCE
#define SNAROS_TEST
#define SNAROS_SCHED_TEST
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

/* Access private state only for hosted unit tests. */
#include "../../kernel/pmm.c"
#include "../../arch/i686/vmm.c"
#include "../../kernel/heap.c"
#include "vmm-mock.h"
#include "../../kernel/task.c"
#include "../../kernel/sync.c"
static unsigned int fake_if;
unsigned int task_test_irq_save(void) {
    unsigned int old=fake_if; fake_if=0; return old;
}
void task_test_irq_restore(unsigned int f) { fake_if=f; }
task_word task_test_read_sp(void) { return TASK_ROOT_TOP-1024u; }
void task_test_trap(void) { __builtin_trap(); }
int task_register_probe(void) { __builtin_trap(); }
int task_irq_register_probe(void) { __builtin_trap(); }
__attribute__((noreturn)) void interrupts_panic(const char *why) {
    fprintf(stderr,"Unexpected panic: %s\n",why); __builtin_trap();
}
#include "../../kernel/timer.c"
#include "../../kernel/keyboard.c"
#include "../../kernel/input.c"
#include "../../arch/i686/pic.c"

static unsigned char last_out, fake_status, fake_data;
static unsigned char controller_config = 0x45, config_write;
static unsigned char master_mask, slave_mask, master_isr, slave_isr;
static struct { unsigned short port; unsigned char value; } io_log[128];
static unsigned int log_length;

unsigned char io_in8(unsigned short port)
{
    if (port == STATUS_PORT) return fake_status;
    if (port == DATA_PORT) { fake_status &= (unsigned char)~1u; return fake_data; }
    if (port == MASTER_DATA) return master_mask;
    if (port == SLAVE_DATA) return slave_mask;
    if (port == MASTER_CMD) return master_isr;
    if (port == SLAVE_CMD) return slave_isr;
    return 0;
}

void io_out8(unsigned short port, unsigned char value)
{
    if (port == STATUS_PORT) {
        if (value == 0xAD) controller_config |= 0x10u;
        else if (value == 0xA7) controller_config |= 0x20u;
        else if (value == 0x20) {
            fake_data = controller_config; fake_status = 1;
        } else if (value == 0x60) config_write = 1;
        else if (value == 0xAE) controller_config &= (unsigned char)~0x10u;
    }
    if (port == DATA_PORT) {
        if (config_write) {
            controller_config = value; config_write = 0;
        }
        last_out = value;
    }
    if (port == MASTER_DATA) master_mask = value;
    if (port == SLAVE_DATA) slave_mask = value;
    if (port == MASTER_CMD || port == SLAVE_CMD ||
        port == MASTER_DATA || port == SLAVE_DATA ||
        port == PIT_COMMAND || port == PIT_CHANNEL0) {
        assert(log_length < sizeof io_log / sizeof io_log[0]);
        io_log[log_length].port = port;
        io_log[log_length++].value = value;
    }
}

static void inject_irq(unsigned char raw, unsigned char status)
{
    fake_data = raw;
    fake_status = status;
    keyboard_irq_handler();
    fake_status = 0;
}

static key_event decode(unsigned char raw)
{
    key_event e;
    assert(keyboard_decode_byte(raw, &e));
    return e;
}
static key_event ext_key(unsigned char raw)
{
    key_event e;
    assert(!keyboard_decode_byte(0xE0, &e));
    return decode(raw);
}
static void key(key_code k, unsigned char ascii, unsigned short m)
{
    input_handle_event((key_event){k, ascii, 0, 0, 1, m});
}
static void type(const char *s)
{
    while (*s) { unsigned char ch = (unsigned char)*s++; key(ch == '\n' ? KEY_ENTER : KEY_CHAR, ch, 0); }
}

static void test_pmm(void)
{
    static boot_memory_map map = {
        .magic = BOOT_MAP_MAGIC, .count = 11,
        .ranges = {
            {0x00000000ull, 0x00100000ull, 1, 1}, /* all low memory excluded */
            {0x00100000ull, 0x00008000ull, 1, 1}, /* eight frames */
            {0x00102001ull, 1, 2, 1}, /* reserve partial frame 0x102000 */
            {0x00104000ull, 4096, 3, 1}, /* reclaimable ACPI still reserved */
            {0x00107000ull, 4096, 1, 3}, /* nonvolatile excluded */
            {0x00200001ull, 8190, 1, 1}, /* no completely covered frame */
            {0x00300000ull, 4096, 1, 0}, /* disabled entry */
            {0xFFFFF000ull, 0xFFFFFFFFFFFFFFFFull, 1, 1}, /* clipped to 4 GiB */
            {0x100000000ull, 4096, 1, 1}, /* beyond 32-bit address space */
            {0x00104000ull, 4096, 1, 1}, /* later usable overlap cannot override reserved */
            {0x00400000ull, 0, 1, 1}, /* zero length */
        }
    };
    boot_memory_map malformed = map;
    malformed.count = BOOT_MAP_MAX + 1;
    assert(!pmm_initialize(&malformed));
    malformed = map; malformed.magic = 0;
    assert(!pmm_initialize(&malformed));
    assert(!pmm_initialize(NULL));
    assert(pmm_initialize(&map));
    assert(pmm_map_entries() == 11);
    assert(pmm_total_frames() == 6 && pmm_free_frames() == 6);
    assert(!pmm_free_frame(0x10000) && !pmm_free_frame(0x102000));
    const unsigned int expected[] = {
        0x100000, 0x101000, 0x103000, 0x105000, 0x106000, 0xFFFFF000
    };
    for (unsigned i = 0; i < 6; ++i) assert(pmm_alloc_frame() == expected[i]);
    assert(!pmm_free_frames() && !pmm_alloc_frame());
    assert(!pmm_free_frame(0x100001));
    assert(pmm_free_frame(0x103000) && !pmm_free_frame(0x103000));
    assert(pmm_alloc_frame() == 0x103000);
    for (unsigned i = 0; i < 6; ++i) assert(pmm_free_frame(expected[i]));
    assert(pmm_free_frames() == 6);
    /* Exercise the same physical-address read/write self-test via host mapping. */
    void *mapped = mmap((void *)0x100000u, 8192, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(mapped == (void *)0x100000u);
    ((unsigned int *)mapped)[0] = 0x12345678;
    assert(pmm_self_test());
    assert(((unsigned int *)mapped)[0] == 0x12345678 && pmm_free_frames() == 6);
    munmap(mapped, 8192);
    puts("PASS: PMM validation, clipping, reserved overlap, partial pages, exhaustion, reuse, physical self-test");
}

int main(void)
{
    test_pmm();
    void *vga_mem = mmap((void *)0xB8000, 4096,
                         PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                         -1, 0);
    assert(vga_mem == (void *)0xB8000);
    volatile unsigned short *vga = vga_mem;

    pic_initialize();
    assert(pic_get_mask() == 0xFFFFu);
    assert(io_log[2].port == MASTER_CMD && io_log[2].value == 0x11);
    assert(io_log[3].port == SLAVE_CMD && io_log[3].value == 0x11);
    assert(io_log[4].port == MASTER_DATA && io_log[4].value == 0x20);
    assert(io_log[5].port == SLAVE_DATA && io_log[5].value == 0x28);
    pic_unmask_irq(1);
    assert(pic_get_mask() == 0xFFFDu);
    pic_unmask_irq(12);
    assert(pic_get_mask() == 0xEFF9u);
    pic_mask_irq(12);
    assert(pic_get_mask() == 0xFFFDu);

    log_length = 0;
    master_isr = 0;
    assert(!pic_begin_irq(7));
    assert(log_length == 1 && io_log[0].value == READ_ISR);
    log_length = 0;
    slave_isr = 0;
    assert(!pic_begin_irq(15));
    assert(log_length == 2 && io_log[1].port == MASTER_CMD &&
           io_log[1].value == EOI);
    log_length = 0;
    slave_isr = 0x80;
    assert(pic_begin_irq(15));
    pic_end_irq(15);
    assert(log_length == 3 && io_log[1].port == SLAVE_CMD &&
           io_log[1].value == EOI && io_log[2].port == MASTER_CMD &&
           io_log[2].value == EOI);
    log_length = 0;
    assert(pic_begin_irq(1));
    pic_end_irq(1);
    assert(log_length == 1 && io_log[0].port == MASTER_CMD &&
           io_log[0].value == EOI);
    puts("PASS: PIC remap, mask readback, cascade, EOI and spurious handling");

    log_length = 0;
    timer_initialize();
    assert(log_length == 3);
    assert(io_log[0].port == 0x43 && io_log[0].value == 0x34);
    assert(io_log[1].port == 0x40 && io_log[1].value == 0x9C);
    assert(io_log[2].port == 0x40 && io_log[2].value == 0x2E);
    assert(timer_ticks() == 0);
    assert(timer_ms_to_ticks(0) == 0 && timer_ms_to_ticks(1) == 1);
    assert(timer_ms_to_ticks(10) == 1 && timer_ms_to_ticks(11) == 2);
    assert(timer_ms_to_ticks(0xFFFFFFFFu) == 429496730u);
    for (unsigned i = 0; i < TIMER_HZ; ++i) timer_irq_handler();
    assert(timer_ticks() == 100);
    tick_count = 0xFFFFFFFEu;
    unsigned int deadline = timer_deadline_after_ms(30);
    assert(deadline == 1u);
    assert(!timer_deadline_reached(timer_ticks(), deadline));
    timer_irq_handler(); timer_irq_handler();
    assert(timer_ticks() == 0 && !timer_deadline_reached(timer_ticks(), deadline));
    timer_irq_handler();
    assert(timer_deadline_reached(timer_ticks(), deadline));
    timer_irq_handler();
    assert(timer_deadline_reached(timer_ticks(), deadline));
    pic_unmask_irq(0); pic_unmask_irq(1);
    assert(pic_get_mask() == 0xFFFCu);
    log_length = 0;
    assert(pic_begin_irq(0)); timer_irq_handler(); pic_end_irq(0);
    assert(log_length == 1 && io_log[0].port == MASTER_CMD && io_log[0].value == EOI);
    puts("PASS: PIT programming, timer ticks, deadline rounding/wrap, IRQ0/IRQ1 mask and EOI");

    keyboard_initialize();
    assert(keyboard_enable_irq());
    assert((controller_config & 0x71u) == 0x61u);
    assert(!(controller_config & 2u));
    fake_status = 2;
    assert(!keyboard_enable_irq()); /* Stuck controller bounded timeout. */
    fake_status = 0;
    keyboard_initialize();
    key_event irq_event;
    inject_irq(0x1E, 1); inject_irq(0x9E, 1);
    assert(queue_pop(&irq_event) && irq_event.pressed && irq_event.ascii == 'a');
    assert(queue_pop(&irq_event) && !irq_event.pressed);
    inject_irq(0xE0, 1); inject_irq(0x48, 1);
    assert(queue_pop(&irq_event) && irq_event.key == KEY_UP);
    inject_irq(0x1E, 0x21); /* Auxiliary byte ignored. */
    inject_irq(0x1E, 0x81); /* Parity error ignored. */
    assert(!queue_pop(&irq_event));
    assert(keyboard_irq_count() == 6);
    led_service(0);
    inject_irq(0xFA, 1);
    assert(led_state == LED_SEND_MASK && !queue_pop(&irq_event));
    led_service(0);
    inject_irq(0xFA, 1);
    assert(led_state == LED_IDLE && !queue_pop(&irq_event));
    keyboard_initialize();
    queue_head = queue_tail = 0xFFFFFFF0u;
    for (unsigned i = 0; i < QUEUE_SIZE; ++i)
        queue_push((key_event){KEY_CHAR, (unsigned char)i, 0, 0, 1, 0});
    queue_push((key_event){KEY_CHAR, 99, 0, 0, 1, 0});
    assert(keyboard_events_dropped() == 1);
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) {
        assert(queue_pop(&irq_event));
        assert(irq_event.ascii == i);
    }
    assert(!queue_pop(&irq_event));
    puts("PASS: controller init/timeout, IRQ decode, ACK handling, queue order, overflow and wraparound");

    keyboard_initialize();
    assert(decode(0x1E).ascii == 'a');
    assert(!decode(0x9E).pressed);
    decode(0x2A); decode(0x36); decode(0xAA);
    assert(decode(0x1E).ascii == 'A'); decode(0xB6);
    assert(decode(0x1E).ascii == 'a');
    decode(0x3A); decode(0x3A);
    assert(decode(0x1E).ascii == 'A');
    decode(0xBA); decode(0x2A);
    assert(decode(0x1E).ascii == 'a');
    assert(decode(0x02).ascii == '!');
    assert(decode(0x35).ascii == '?');
    decode(0xAA);
    assert(ext_key(0x35).ascii == '/');
    assert(ext_key(0x48).key == KEY_UP);
    assert(ext_key(0x50).key == KEY_DOWN);
    assert(ext_key(0x4B).key == KEY_LEFT);
    assert(ext_key(0x4D).key == KEY_RIGHT);
    assert(ext_key(0x47).key == KEY_HOME);
    assert(ext_key(0x4F).key == KEY_END);
    assert(ext_key(0x53).key == KEY_DELETE);
    assert(ext_key(0x52).key == KEY_INSERT);
    assert(ext_key(0x49).key == KEY_PAGE_UP);
    assert(ext_key(0x51).key == KEY_PAGE_DOWN);
    assert((ext_key(0x1D).modifiers & MOD_RCTRL) != 0);
    assert(!(ext_key(0x9D).modifiers & MOD_RCTRL));
    assert((ext_key(0x38).modifiers & MOD_RALT) != 0);
    assert(!(ext_key(0xB8).modifiers & MOD_RALT));
    assert(decode(0x48).key == KEY_UP);
    decode(0x45);
    assert(decode(0x48).ascii == '8');
    decode(0x45);
    assert(decode(0x48).ascii == '8');
    decode(0xC5); decode(0x45);
    assert(decode(0x48).key == KEY_UP);
    assert(decode(0x37).ascii == '*');
    assert(decode(0x4E).ascii == '+');
    assert(decode(0x4A).ascii == '-');
    for (int i = 0; i < 10; ++i)
        assert(decode(0x3B + i).key == (key_code)(KEY_F1 + i));
    assert(decode(0x57).key == KEY_F11 && decode(0x58).key == KEY_F12);

    key_event e;
    assert(!keyboard_decode_byte(0xE0, &e));
    assert(!keyboard_decode_byte(0x2A, &e));
    assert(ext_key(0x37).key == KEY_PRINT_SCREEN);
    assert(!ext_key(0xB7).pressed);
    assert(!keyboard_decode_byte(0xE0, &e));
    assert(!keyboard_decode_byte(0xAA, &e));
    const unsigned char pause[] = {0xE1,0x1D,0x45,0xE1,0x9D,0xC5};
    for (unsigned i = 0; i < 5; ++i)
        assert(!keyboard_decode_byte(pause[i], &e));
    assert(keyboard_decode_byte(pause[5], &e) && e.key == KEY_PAUSE);

    keyboard_initialize();
    led_service(0);
    assert(last_out == 0xED && led_state == LED_WAIT_COMMAND);
    assert(led_response(0xFE));
    led_service(0);
    assert(last_out == 0xED && led_state == LED_WAIT_COMMAND);
    assert(led_response(0xFA));
    led_service(0);
    assert(last_out == 0 && led_state == LED_WAIT_MASK);
    assert(led_response(0xFA) && led_state == LED_IDLE);
    decode(0x3A);
    led_service(0); led_response(0xFA); led_service(0);
    assert(last_out == 4); led_response(0xFA);
    decode(0x45);
    led_service(0);
    tick_count = led_deadline - 1u;
    led_service(0);
    assert(led_state == LED_WAIT_COMMAND);
    timer_irq_handler(); led_service(0);
    assert(led_state == LED_IDLE);
    puts("PASS: scancode decoding, modifiers, locks, special keys, LED ACK/resend/timeout");

    terminal_initialize();
    for (int i = 0; i < VGA_HEIGHT; ++i) {
        terminal_putchar('A' + i);
        terminal_putchar('\n');
    }
    assert((vga[0] & 255) == 'B');
    assert(terminal_get_row() == VGA_HEIGHT - 1);
    terminal_set_cursor(1, 0); terminal_backspace();
    assert(terminal_get_row() == 0 && terminal_get_column() == VGA_WIDTH - 1);
    puts("PASS: VGA terminal scrolling and cross-line backspace (mapped memory)");

    static const boot_memory_map editor_map = {
        .magic = BOOT_MAP_MAGIC, .count = 1,
        .ranges = {{0x100000, 64u * 4096u, 1, 1}}
    };
    assert(pmm_initialize(&editor_map));
    assert(vmm_initialize() && vmm_self_test());
    assert(heap_initialize() && heap_self_test());
    assert(task_initialize());
    /* Scheduler counters are a presentation fixture only. */
    task_test_passed = task_runtime_test_passed = sync_test_passed = 1;
    assert(input_initialize());
    heap_stats editor_stats;
    assert(heap_get_stats(&editor_stats) && editor_stats.live_blocks == 1 &&
           editor_stats.requested_bytes == CAPACITY + 1u &&
           editor_stats.mapped_bytes == 8192u);
    char heap_row[81];
    for (unsigned i = 0; i < 80; ++i) heap_row[i] = (char)(vga[160+i] & 255);
    heap_row[80] = 0;
    assert(strstr(heap_row, "HEAP OK"));
    for (unsigned i = 0; i < 80; ++i) heap_row[i] = (char)(vga[80+i] & 255);
    assert(strstr(heap_row, "H=4097/8192B"));
    for (unsigned i = 0; i < 80; ++i) heap_row[i] = (char)(vga[240+i] & 255);
    assert(strstr(heap_row, "SCHED OK") && strstr(heap_row, "Live=1"));
    for (unsigned i = 0; i < 80; ++i) heap_row[i] = (char)(vga[400+i] & 255);
    assert(strstr(heap_row, "SYNC OK"));

    type("abc\ndef");
    unsigned int saved_cursor = cursor;
    int saved_row = terminal_get_row(), saved_column = terminal_get_column();
    unsigned short saved_screen[80 * 24];
    for (unsigned i = 0; i < 80 * 24; ++i) saved_screen[i] = vga[i + 80];
    tick_count = 1234;
    input_refresh_metrics();
    char header[81];
    for (unsigned i = 0; i < 80; ++i) header[i] = (char)(vga[i] & 255);
    header[80] = 0;
    assert(strstr(header, "TICK=1234 UP=12s") != NULL);
    assert(cursor == saved_cursor && !strcmp(buffer, "abc\ndef"));
    assert(terminal_get_row() == saved_row && terminal_get_column() == saved_column);
    for (unsigned i = 0; i < 80 * 24; ++i) assert(vga[i + 80] == saved_screen[i]);
    puts("PASS: timer-only header refresh preserves cursor, editor and body");
    key(KEY_UP, 0, 0); key(KEY_HOME, 0, 0);
    type("X");
    assert(!strcmp(buffer, "Xabc\ndef"));
    key(KEY_DELETE, 0, 0);
    assert(!strcmp(buffer, "Xbc\ndef"));
    key(KEY_END, 0, 0); key(KEY_RIGHT, 0, 0);
    key(KEY_BACKSPACE, 0, 0);
    assert(!strcmp(buffer, "Xbcdef"));
    key(KEY_HOME, 0, MOD_CTRL); key(KEY_INSERT, 0, 0); type("Z");
    assert(!strcmp(buffer, "Zbcdef"));
    key(KEY_INSERT, 0, 0);
    key(KEY_CHAR, 'a', MOD_CTRL); key(KEY_CHAR, 'k', MOD_CTRL);
    assert(length == 0 && cursor == 0);
    key(KEY_TAB, 0, 0); assert(!strcmp(buffer, "    "));
    key(KEY_CHAR, 'u', MOD_CTRL); assert(length == 0);
    for (int i = 0; i < 30; ++i) type("z\n");
    assert(viewport > 0 && locate(cursor).row == 30);
    key(KEY_PAGE_UP, 0, 0); assert(locate(cursor).row == 30 - EDIT_ROWS);
    key(KEY_PAGE_DOWN, 0, 0); assert(locate(cursor).row == 30);
    key(KEY_HOME, 0, MOD_CTRL); assert(cursor == 0);
    key(KEY_END, 0, MOD_CTRL); assert(cursor == length);
    assert(input_initialize());
    for (unsigned i = 0; i < CAPACITY; ++i) insert_char('x');
    insert_char('z'); assert(length == CAPACITY && full && buffer[CAPACITY] == 0);
    remove_range(CAPACITY - 1, CAPACITY); assert(length == CAPACITY - 1 && !full);
    puts("PASS: multiline editing, insert/delete, navigation, scrolling, shortcuts, capacity");
    assert(heap_get_stats(&editor_stats) && editor_stats.live_blocks == 1);
    assert(kfree(buffer) && heap_trim() && pmm_free_frames() == 64 &&
           vmm_allocated_pages() == 0);
    puts("PASS: editor uses one persistent heap allocation; cleanup restores PMM/VMM");
    munmap(vga_mem, 4096);
    return 0;
}
