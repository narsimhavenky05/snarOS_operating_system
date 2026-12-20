#ifndef SNAROS_INPUT_H
#define SNAROS_INPUT_H

#include "keyboard.h"

/* Allocate the persistent editor buffer from the kernel heap. */
int input_initialize(void);
/* Foreground-only refresh; preserves editor buffer and cursor. */
void input_refresh_metrics(void);
void input_handle_event(key_event event);

#endif
