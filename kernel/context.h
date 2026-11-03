#ifndef KERNEL_CONTEXT_H
#define KERNEL_CONTEXT_H
#include <stddef.h>
#include "types.h"
typedef struct { uint64 ra, sp, saved[12]; } context_t;
_Static_assert(sizeof(context_t) == 112, "switch frame size");
_Static_assert(offsetof(context_t, saved) == 16, "switch saved registers");
void arch_switch(context_t *old, const context_t *next);
#endif
