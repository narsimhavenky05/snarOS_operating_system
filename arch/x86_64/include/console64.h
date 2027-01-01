#ifndef CONSOLE64_H
#define CONSOLE64_H
#include "boot64.h"
struct key64 {unsigned shift,caps,caps_down,num,num_down,extended,pause_bytes,ctrl;};
#define KEY64_UP 17
#define KEY64_DOWN 18
#define KEY64_LEFT 19
#define KEY64_RIGHT 20
#define KEY64_HOME 21
#define KEY64_END 22
#define KEY64_DELETE 23
#define KEY64_KILL_LINE 24
#define KEY64_KILL_END 25
#define KEY64_KILL_WORD 26
void console64_move(int delta);
void console64_cursor(int visible);
char key64_decode(struct key64 *,unsigned byte);
int keyboard64_init(void);
void keyboard64_irq(void);
int keyboard64_get(void);
void console64_init(const struct boot64 *);
void console64_clear(void);
void console64_char(char);
void console64_write(const char *);
void console64_number(uint64_t);
void shell64_run(void) __attribute__((noreturn));
#endif
