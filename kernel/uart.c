#include "types.h"
#include "console.h"
#include "uart.h"
#include "memlayout.h"
#include "printf.h"

#define UART0 UART_BASE

#define UART_RHR 0
#define UART_THR 0
#define UART_IER 1
#define UART_FCR 2
#define UART_LCR 3
#define UART_LSR 5

#define UART_LCR_EIGHT_BITS 3
#define UART_LCR_BAUD_LATCH (1U << 7)
#define UART_FCR_FIFO_ENABLE (1U << 0)
#define UART_FCR_FIFO_CLEAR  ((1U << 1) | (1U << 2))
#define UART_LSR_DATA_READY  (1U << 0)
#define UART_LSR_TX_IDLE     (1U << 5)
#define UART_IER_RX_ENABLE   (1U << 0)

static uint64 received;

#ifdef VISIONFIVE2
typedef uint32 uart_reg_t;
#else
typedef uint8 uart_reg_t;
#endif

static volatile uart_reg_t *
uart_register(uint32 offset)
{
    return (volatile uart_reg_t *)UART0 + offset;
}

static void
uart_write(uint32 offset, uint8 value)
{
    *uart_register(offset) = value;
}

static uint8
uart_read(uint32 offset)
{
    return *uart_register(offset);
}

void
uartinit(void)
{
    /* Enable reception only after the trap entry and PLIC are ready. */
    uart_write(UART_IER, 0x00);

#ifndef VISIONFIVE2
    /* Set the baud-rate divisor to 3, then select 8 data bits. */
    uart_write(UART_LCR, UART_LCR_BAUD_LATCH);
    uart_write(0, 0x03);
    uart_write(1, 0x00);
    uart_write(UART_LCR, UART_LCR_EIGHT_BITS);
#endif

    /* Enable and clear the transmit and receive FIFOs. */
    uart_write(UART_FCR, UART_FCR_FIFO_ENABLE | UART_FCR_FIFO_CLEAR);
}

void
uartputc_sync(int c)
{
    while ((uart_read(UART_LSR) & UART_LSR_TX_IDLE) == 0) {
        __asm__ volatile("nop");
    }
    uart_write(UART_THR, (uint8)c);
}

int
uartgetc(void)
{
    if ((uart_read(UART_LSR) & UART_LSR_DATA_READY) == 0) {
        return -1;
    }
    return uart_read(UART_RHR);
}

void
uart_intr_enable(void)
{
    /* TX remains synchronous: do not enable transmit-empty interrupts. */
    uart_write(UART_IER, UART_IER_RX_ENABLE);
}

void
uart_intr(void)
{
    int c;
    /* Drain the FIFO before completing this level-triggered PLIC request. */
    while ((c = uartgetc()) >= 0) {
        __atomic_add_fetch(&received, 1, __ATOMIC_RELAXED);
#if LAB9
        console_input(c);
#else
        /* printf's lock also protects echo against output from other harts. */
        if (c == '\b' || c == 127)
            printf("\b \b");
        else
            printf("%c", c == '\r' ? '\n' : c);
#endif
    }
}

uint64
uart_received(void)
{
    return __atomic_load_n(&received, __ATOMIC_RELAXED);
}
