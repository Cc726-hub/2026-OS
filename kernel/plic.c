#include "memlayout.h"
#include "plic.h"
#include "riscv.h"
#include "types.h"
#include "boot.h"

void
plic_init(void)
{
    *(volatile uint32 *)(PLIC_BASE + UART_IRQ * 4) = 1;
#if LAB7
    *(volatile uint32 *)(PLIC_BASE + DISK_IRQ * 4) = 1;
#endif
}

void
plic_inithart(void)
{
    uint64 hart = r_tp();
    volatile uint32 *enable = (volatile uint32 *)PLIC_SENABLE(hart);
    for (unsigned i = 0; i < PLIC_ENABLE_WORDS; i++)
        enable[i] = 0;
#ifdef VISIONFIVE2
    if (hart == boot_hart)
#endif
        enable[UART_IRQ / 32] = 1U << (UART_IRQ % 32);
#if LAB7
#ifdef VISIONFIVE2
    if (hart == boot_hart)
#endif
        enable[DISK_IRQ / 32] |= 1U << (DISK_IRQ % 32);
#endif
    *(volatile uint32 *)PLIC_STHRESHOLD(hart) = 0;
}

int
plic_claim(void)
{
    return (int)*(volatile uint32 *)PLIC_SCLAIM(r_tp());
}

void
plic_complete(int irq)
{
    *(volatile uint32 *)PLIC_SCLAIM(r_tp()) = (uint32)irq;
}
