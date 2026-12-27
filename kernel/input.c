#include "input.h"
#include "terminal.h"
#include "timer.h"
#include "pmm.h"
#include "heap.h"
#include "task.h"
#include "sync.h"

#define CAPACITY 4096u
#define EDIT_TOP 6
#define EDIT_ROWS (VGA_HEIGHT - EDIT_TOP - 1)

static char *buffer;
static unsigned length, cursor;
static int viewport, preferred_column, overwrite, full;
static unsigned short mods;
static const char *last_action;

typedef struct { int row, col; } position;

/* Newlines and width wrapping produce a logical-to-visual mapping. */
static void advance(position *p, char ch)
{
    if (ch == '\n') { ++p->row; p->col = 0; }
    else if (++p->col == VGA_WIDTH) { ++p->row; p->col = 0; }
}

static position locate(unsigned index)
{
    position p = {0, 0};
    for (unsigned i = 0; i < index; ++i) advance(&p, buffer[i]);
    return p;
}

static unsigned at_position(int target_row, int target_col)
{
    position p = {0, 0};
    unsigned best = 0;

    for (unsigned i = 0; i <= length; ++i) {
        if (p.row > target_row) break;
        if (p.row == target_row && p.col > target_col) break;
        best = i;
        if (i < length) advance(&p, buffer[i]);
    }
    return best;
}

static unsigned logical_start(void)
{
    unsigned i = cursor;
    while (i && buffer[i - 1] != '\n') --i;
    return i;
}

static unsigned logical_end(void)
{
    unsigned i = cursor;
    while (i < length && buffer[i] != '\n') ++i;
    return i;
}

static void remove_range(unsigned start, unsigned end)
{
    if (start >= end || end > length) return;
    unsigned count = end - start;
    for (unsigned i = end; i <= length; ++i)
        buffer[i - count] = buffer[i];
    length -= count;
    cursor = start;
    full = 0;
}

static void insert_char(char ch)
{
    if (overwrite && ch != '\n' && cursor < length && buffer[cursor] != '\n') {
        buffer[cursor++] = ch;
        return;
    }
    if (length == CAPACITY) { full = 1; return; }
    for (unsigned i = length; i > cursor; --i)
        buffer[i] = buffer[i - 1];
    buffer[cursor++] = ch;
    buffer[++length] = '\0';
}

static void vertical_move(int delta)
{
    position p = locate(cursor), end = locate(length);
    if (preferred_column < 0) preferred_column = p.col;
    int target = p.row + delta;
    if (target < 0) target = 0;
    if (target > end.row) target = end.row;
    cursor = at_position(target, preferred_column);
}

static void fill_row(int r)
{
    for (int c = 0; c < VGA_WIDTH; ++c) terminal_put_cell(r, c, ' ');
}

static void row_text(int r, int *c, const char *s)
{
    while (*s && *c < VGA_WIDTH) terminal_put_cell(r, (*c)++, *s++);
}

static void row_number(int r, int *c, unsigned n)
{
    char digits[10];
    unsigned i = 0;
    do { digits[i++] = (char)('0' + n % 10); n /= 10; } while (n);
    while (i && *c < VGA_WIDTH) terminal_put_cell(r, (*c)++, digits[--i]);
}

void input_refresh_metrics(void)
{
    unsigned int ticks = timer_ticks();
    int c = 0;
    terminal_set_color(15, 1);
    fill_row(0);
    row_text(0, &c, " snarOS | IDT OK | TICK=");
    row_number(0, &c, ticks);
    row_text(0, &c, " UP=");
    row_number(0, &c, ticks / TIMER_HZ);
    row_text(0, &c, "s IRQ1=");
    row_number(0, &c, keyboard_irq_count());
    row_text(0, &c, " DROP=");
    row_number(0, &c, keyboard_events_dropped());
    c = 0;
    terminal_set_color(15, 1);
    fill_row(1);
    row_text(1, &c, "Arrows: move  Home/End  Ins/Del  PgUp/PgDn  Ctrl+A/E/U/K/L");
    heap_stats hs;
    int heap_ok = heap_get_stats(&hs);
    if (heap_ok) {
        row_text(1, &c, " H=");
        row_number(1, &c, hs.requested_bytes);
        row_text(1, &c, "/");
        row_number(1, &c, hs.mapped_bytes);
        row_text(1, &c, "B");
    }

    c = 0;
    fill_row(2);
    row_text(2, &c, "E820=");
    row_number(2, &c, pmm_map_entries());
    row_text(2, &c, " | PMM OK | Usable=");
    row_number(2, &c, pmm_total_frames() / 256u);
    row_text(2, &c, " MiB | Free frames=");
    row_number(2, &c, pmm_free_frames());
    row_text(2, &c, heap_ok ? " | VMM OK | HEAP OK" : " | VMM OK | HEAP ERR");
    c = 0;
    fill_row(3);
    task_stats ts;
    if (task_get_stats(&ts)) {
        row_text(3, &c, ts.runtime_test_ok ? "SCHED OK" : "SCHED TEST PENDING");
        row_text(3, &c, " | Live=");
        row_number(3, &c, ts.active);
        row_text(3, &c, " Ready=");
        row_number(3, &c, ts.ready);
        row_text(3, &c, " Slp=");
        row_number(3, &c, ts.sleeping);
        row_text(3, &c, " SW=");
        row_number(3, &c, ts.switches);
        row_text(3, &c, " A=");
        row_number(3, &c, ts.demo_a);
        row_text(3, &c, " B=");
        row_number(3, &c, ts.demo_b);
        c = 0;
        fill_row(4);
        row_text(4, &c, "IRQSW=");
        row_number(4, &c, ts.preemptions);
        row_text(4, &c, " SL=");
        row_number(4, &c, ts.sleeps);
        row_text(4, &c, " WK=");
        row_number(4, &c, ts.wakeups);
        row_text(4, &c, " IDLE=");
        row_number(4, &c, ts.idle_ticks);
        row_text(4, &c, " DEF=");
        row_number(4, &c, ts.deferred_ticks);
    } else {
        row_text(3, &c, "SCHED unavailable");
        fill_row(4);
    }
    c = 0;
    fill_row(5);
    sync_stats ss;
    if (sync_get_stats(&ss) && task_get_stats(&ts)) {
        row_text(5, &c, ss.self_test_ok ? "SYNC OK" : "SYNC TEST PENDING");
        row_text(5, &c, " BLK=");
        row_number(5, &c, ts.blocked);
        row_text(5, &c, " W=");
        row_number(5, &c, ts.blocks);
        row_text(5, &c, " SIG=");
        row_number(5, &c, ts.signals);
        row_text(5, &c, " TO=");
        row_number(5, &c, ts.timeouts);
        row_text(5, &c, " M=");
        row_number(5, &c, ss.handoffs);
        row_text(5, &c, " DL=");
        row_number(5, &c, ss.deadlocks);
    }
    terminal_set_color(15, 0);
}

static void render(void)
{
    position p = locate(cursor);
    if (p.row < viewport) viewport = p.row;
    if (p.row >= viewport + EDIT_ROWS) viewport = p.row - EDIT_ROWS + 1;

    input_refresh_metrics();
    terminal_set_color(15, 0);
    for (int r = EDIT_TOP; r < VGA_HEIGHT - 1; ++r) fill_row(r);

    position q = {0, 0};
    for (unsigned i = 0; i < length; ++i) {
        if (q.row >= viewport + EDIT_ROWS) break;
        if (q.row >= viewport && buffer[i] != '\n')
            terminal_put_cell(EDIT_TOP + q.row - viewport, q.col, buffer[i]);
        advance(&q, buffer[i]);
    }

    int c;
    int status = VGA_HEIGHT - 1;
    terminal_set_color(0, 7);
    fill_row(status);
    c = 0;
    row_text(status, &c, overwrite ? " OVR " : " INS ");
    row_number(status, &c, p.row + 1);
    row_text(status, &c, ":");
    row_number(status, &c, p.col + 1);
    row_text(status, &c, "  ");
    row_number(status, &c, length);
    row_text(status, &c, "/4096");
    if (mods & MOD_CAPS) row_text(status, &c, " CAP");
    if (mods & MOD_NUM) row_text(status, &c, " NUM");
    if (mods & MOD_SCROLL) row_text(status, &c, " SCR");
    if (mods & MOD_SHIFT) row_text(status, &c, " SHIFT");
    if (mods & MOD_CTRL) row_text(status, &c, " CTRL");
    if (mods & MOD_ALT) row_text(status, &c, " ALT");
    row_text(status, &c, "  ");
    row_text(status, &c, full ? "Buffer full" : last_action);

    terminal_set_color(15, 0);
    terminal_set_cursor(EDIT_TOP + p.row - viewport, p.col);
}

int input_initialize(void)
{
    if (!buffer) buffer = kcalloc(CAPACITY + 1u, 1);
    if (!buffer) return 0;
    length = cursor = 0;
    buffer[0] = '\0';
    viewport = 0;
    preferred_column = -1;
    overwrite = full = 0;
    mods = 0;
    last_action = "Ready";
    render();
    return 1;
}

void input_handle_event(key_event e)
{
    mods = e.modifiers;
    if (!e.pressed) { render(); return; }

    last_action = "Ready";
    if (e.key != KEY_UP && e.key != KEY_DOWN &&
        e.key != KEY_PAGE_UP && e.key != KEY_PAGE_DOWN)
        preferred_column = -1;

    switch (e.key) {
    case KEY_CHAR:
        if (mods & MOD_CTRL) {
            unsigned char ch = e.ascii;
            if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
            switch (ch) {
            case 'a': cursor = logical_start(); break;
            case 'e': cursor = logical_end(); break;
            case 'u': remove_range(logical_start(), cursor); break;
            case 'k': remove_range(cursor, logical_end()); break;
            case 'l': terminal_clear(); last_action = "Redrawn"; break;
            default: last_action = "Ctrl key"; break;
            }
        } else if (mods & MOD_ALT) {
            last_action = "Alt key";
        } else if (e.ascii >= 32 && e.ascii <= 126) {
            insert_char((char)e.ascii);
        }
        break;
    case KEY_ENTER: insert_char('\n'); break;
    case KEY_BACKSPACE: if (cursor) remove_range(cursor - 1, cursor); break;
    case KEY_DELETE: if (cursor < length) remove_range(cursor, cursor + 1); break;
    case KEY_TAB: {
        int spaces = 4 - locate(cursor).col % 4;
        while (spaces-- > 0) insert_char(' ');
        break;
    }
    case KEY_LEFT: if (cursor) --cursor; break;
    case KEY_RIGHT: if (cursor < length) ++cursor; break;
    case KEY_UP: vertical_move(-1); break;
    case KEY_DOWN: vertical_move(1); break;
    case KEY_PAGE_UP: vertical_move(-EDIT_ROWS); break;
    case KEY_PAGE_DOWN: vertical_move(EDIT_ROWS); break;
    case KEY_HOME: cursor = (mods & MOD_CTRL) ? 0 : logical_start(); break;
    case KEY_END: cursor = (mods & MOD_CTRL) ? length : logical_end(); break;
    case KEY_INSERT: overwrite = !overwrite; break;
    case KEY_ESCAPE: last_action = "Esc"; break;
    case KEY_PRINT_SCREEN: last_action = "Print Screen"; break;
    case KEY_PAUSE: last_action = "Pause"; break;
    case KEY_LMETA: case KEY_RMETA: last_action = "Meta key"; break;
    case KEY_MENU: last_action = "Menu key"; break;
    case KEY_KP_CENTER: last_action = "Keypad center"; break;
    default:
        if (e.key >= KEY_F1 && e.key <= KEY_F12) {
            static const char *const names[] = {
                "F1","F2","F3","F4","F5","F6",
                "F7","F8","F9","F10","F11","F12"
            };
            last_action = names[e.key - KEY_F1];
        }
        break;
    }
    render();
}
