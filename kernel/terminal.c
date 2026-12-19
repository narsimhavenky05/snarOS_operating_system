#include "terminal.h"
#include "io.h"

#define VGA_MEMORY ((volatile unsigned short *)0xB8000)

static int row, column;
static unsigned char color;

static void update_cursor(void)
{
    unsigned short pos = (unsigned short)(row * VGA_WIDTH + column);
    io_out8(0x3D4, 0x0F);
    io_out8(0x3D5, (unsigned char)pos);
    io_out8(0x3D4, 0x0E);
    io_out8(0x3D5, (unsigned char)(pos >> 8));
}

void terminal_set_color(unsigned char foreground, unsigned char background)
{
    color = (unsigned char)((foreground & 15) | ((background & 7) << 4));
}

void terminal_put_cell(int r, int c, char ch)
{
    if (r < 0 || r >= VGA_HEIGHT || c < 0 || c >= VGA_WIDTH) return;
    VGA_MEMORY[r * VGA_WIDTH + c] =
        ((unsigned short)color << 8) | (unsigned char)ch;
}

void terminal_set_cursor(int r, int c)
{
    row = r < 0 ? 0 : r >= VGA_HEIGHT ? VGA_HEIGHT - 1 : r;
    column = c < 0 ? 0 : c >= VGA_WIDTH ? VGA_WIDTH - 1 : c;
    update_cursor();
}

int terminal_get_row(void) { return row; }
int terminal_get_column(void) { return column; }

void terminal_clear(void)
{
    for (int r = 0; r < VGA_HEIGHT; ++r)
        for (int c = 0; c < VGA_WIDTH; ++c)
            terminal_put_cell(r, c, ' ');
    terminal_set_cursor(0, 0);
}

void terminal_initialize(void)
{
    terminal_set_color(15, 0);

    /* Visible block cursor in BIOS VGA text mode. */
    io_out8(0x3D4, 0x0A);
    io_out8(0x3D5, (io_in8(0x3D5) & 0xC0) | 0x0D);
    io_out8(0x3D4, 0x0B);
    io_out8(0x3D5, (io_in8(0x3D5) & 0xE0) | 0x0F);

    terminal_clear();
}

static void scroll_if_needed(void)
{
    if (row < VGA_HEIGHT) return;
    for (int i = 0; i < (VGA_HEIGHT - 1) * VGA_WIDTH; ++i)
        VGA_MEMORY[i] = VGA_MEMORY[i + VGA_WIDTH];

    row = VGA_HEIGHT - 1;
    for (int c = 0; c < VGA_WIDTH; ++c)
        terminal_put_cell(row, c, ' ');
}

void terminal_backspace(void)
{
    if (column > 0) --column;
    else if (row > 0) { --row; column = VGA_WIDTH - 1; }
    else return;
    terminal_put_cell(row, column, ' ');
    update_cursor();
}

void terminal_tab(void)
{
    int spaces = 4 - column % 4;
    while (spaces-- > 0) terminal_putchar(' ');
}

void terminal_putchar(char c)
{
    if (c == '\b') { terminal_backspace(); return; }
    if (c == '\t') { terminal_tab(); return; }

    if (c == '\n') { column = 0; ++row; }
    else if (c == '\r') column = 0;
    else {
        terminal_put_cell(row, column, c);
        if (++column == VGA_WIDTH) { column = 0; ++row; }
    }

    scroll_if_needed();
    update_cursor();
}

void terminal_write(const char *text)
{
    while (*text) terminal_putchar(*text++);
}
