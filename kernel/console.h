#ifndef KERNEL_CONSOLE_H
#define KERNEL_CONSOLE_H

#include "types.h"
#include <stdbool.h>

void console_init(void);
void console_input(int c);
long console_read(uint32 len, uint64 dst, bool user);
void console_output(const char *data, uint32 len, bool error);

#endif
