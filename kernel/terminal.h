#ifndef SNAROS_TERMINAL_H
#define SNAROS_TERMINAL_H

#define VGA_WIDTH 80
#define VGA_HEIGHT 25

void terminal_initialize(void);
void terminal_clear(void);
void terminal_set_color(unsigned char foreground, unsigned char background);
void terminal_set_cursor(int row, int column);
void terminal_put_cell(int row, int column, char c);
void terminal_putchar(char c);
void terminal_write(const char *text);
void terminal_backspace(void);
void terminal_tab(void);
int terminal_get_row(void);
int terminal_get_column(void);

#endif
