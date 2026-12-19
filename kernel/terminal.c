#include "terminal.h"

#define VGA_WIDTH 80
#define VGA_HEIGHT 25
#define VGA_MEMORY ((volatile unsigned short*)0xB8000)

static int terminal_row;
static int terminal_column;

static unsigned char terminal_color = 0x0F;

static void terminal_clear_line(int row)
{
    for (int x = 0; x < VGA_WIDTH; x++)
    {
        VGA_MEMORY[row * VGA_WIDTH + x] =
            ((unsigned short)terminal_color << 8) | ' ';
    }
}

static void terminal_put_at(int row, int column, char c)
{
    VGA_MEMORY[row * VGA_WIDTH + column] =
        ((unsigned short)terminal_color << 8) | c;
}

void terminal_initialize(void)
{
    terminal_row = 0;
    terminal_column = 0;

    for (int y = 0; y < VGA_HEIGHT; y++)
    {
        terminal_clear_line(y);
    }
}

void terminal_putchar(char c)
{
    if (c == '\n')
    {
        terminal_column = 0;
        terminal_row++;
    }
    else if (c == '\t')
    {
        terminal_tab();
    }
    else
    {
        terminal_put_at(terminal_row, terminal_column, c);

        terminal_column++;

        if (terminal_column >= VGA_WIDTH)
        {
            terminal_column = 0;
            terminal_row++;
        }
    }

    if (terminal_row >= VGA_HEIGHT)
    {
        terminal_row = 0;
    }
}

void terminal_write(const char* data)
{
    for (int i = 0; data[i] != '\0'; i++)
    {
        terminal_putchar(data[i]);
    }
}

void terminal_backspace(void)
{
    if (terminal_column > 0)
    {
        terminal_column--;

        terminal_put_at(terminal_row, terminal_column, ' ');
    }
}

void terminal_cursor_left(void)
{
    if (terminal_column > 0)
    {
        terminal_column--;
    }
}

void terminal_cursor_right(void)
{
    if (terminal_column < VGA_WIDTH - 1)
    {
        terminal_column++;
    }
}

void terminal_cursor_up(void)
{
    if (terminal_row > 0)
    {
        terminal_row--;
    }
}

void terminal_cursor_down(void)
{
    if (terminal_row < VGA_HEIGHT - 1)
    {
        terminal_row++;
    }
}

void terminal_home(void)
{
    terminal_column = 0;
}

void terminal_end(void)
{
    terminal_column = VGA_WIDTH - 1;
}

void terminal_delete(void)
{
    terminal_put_at(terminal_row, terminal_column, ' ');
}

void terminal_tab(void)
{
    int spaces = 4 - (terminal_column % 4);

    for (int i = 0; i < spaces; i++)
    {
        terminal_put_at(terminal_row, terminal_column, ' ');

        terminal_column++;

        if (terminal_column >= VGA_WIDTH)
        {
            terminal_column = 0;
            terminal_row++;

            if (terminal_row >= VGA_HEIGHT)
            {
                terminal_row = 0;
            }

            break;
        }
    }
}

int terminal_get_row(void)
{
    return terminal_row;
}

int terminal_get_column(void)
{
    return terminal_column;
}
