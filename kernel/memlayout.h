#ifndef KERNEL_MEMLAYOUT_H
#define KERNEL_MEMLAYOUT_H

#include "platform.h"

#define DRAM_BASE ((unsigned long)RAM_BASE)
#define DRAM_END ((unsigned long)RAM_END)
#define DRAM_SIZE (DRAM_END - DRAM_BASE)
#define UART_BASE 0x10000000UL
#define PLIC_BASE 0x0c000000UL
#define PLIC_SIZE 0x04000000UL

#ifdef VISIONFIVE2
#define UART_IRQ 32
#define DISK_BASE 0x16020000UL
#define DISK_IRQ 75
#define PLIC_ENABLE_WORDS 5
/* JH7110 hart 0 has only an M-context. Harts 1–4 have M and S. */
#define PLIC_SCONTEXT(hart) (2UL * (hart))
#define TIMEBASE_FREQ 4000000UL
#else
#define UART_IRQ 10
#define DISK_BASE 0x10001000UL
#define DISK_IRQ 1
#define PLIC_ENABLE_WORDS 1
#define PLIC_SCONTEXT(hart) (2UL * (hart) + 1)
#define TIMEBASE_FREQ 10000000UL
#endif

#define PLIC_SENABLE(hart) (PLIC_BASE + 0x2000UL + PLIC_SCONTEXT(hart) * 0x80UL)
#define PLIC_STHRESHOLD(hart) (PLIC_BASE + 0x200000UL + PLIC_SCONTEXT(hart) * 0x1000UL)
#define PLIC_SCLAIM(hart) (PLIC_STHRESHOLD(hart) + 4)

#endif
