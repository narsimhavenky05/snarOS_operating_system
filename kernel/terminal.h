#ifndef TERMINAL_H
#define TERMINAL_H

void terminal_initialize(void);
void terminal_putchar(char c);
void terminal_write(const char* data);

void terminal_backspace(void);
void terminal_cursor_left(void);
void terminal_cursor_right(void);
void terminal_cursor_up(void);
void terminal_cursor_down(void);

void terminal_home(void);
void terminal_end(void);
void terminal_delete(void);
void terminal_tab(void);

int terminal_get_row(void);
int terminal_get_column(void);

#endif
