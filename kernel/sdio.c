#include "disk.h"

#if LAB7 && defined(VISIONFIVE2)
/* JH7110 MMC1 FIFO protocol based on the course Lab 7 SDIO driver. */
#include "memlayout.h"
#include "printf.h"
#include "riscv.h"

enum {
    CTRL = 0x00, PWREN = 0x04, CLKDIV = 0x08, CLKSRC = 0x0c, CLKENA = 0x10,
    TMOUT = 0x14,
    CTYPE = 0x18, BLKSIZ = 0x1c, BYTCNT = 0x20, INTMASK = 0x24,
    CMDARG = 0x28, CMD = 0x2c, RESP0 = 0x30, RINTSTS = 0x44,
    STATUS = 0x48, FIFOTH = 0x4c, CDETECT = 0x50, HCON = 0x70, UHS_REG = 0x74,
    BMOD = 0x80, FIFO = 0x600,
};

enum {
    CONTROLLER_RESET = 1U << 0, FIFO_RESET = 1U << 1, DMA_RESET = 1U << 2,
    IRQ_ENABLE = 1U << 4, DATA_BUSY = 1U << 9,
    CMD_DONE = 1U << 2, DATA_OVER = 1U << 3, TX_READY = 1U << 4,
    RX_READY = 1U << 5,
    IRQ_ERRORS = (1U << 1) | (0x3fU << 6) | (7U << 13),
    EXPECT_RESPONSE = 1U << 6, LONG_RESPONSE = 1U << 7, RESPONSE_CRC = 1U << 8,
    EXPECT_DATA = 1U << 9, WRITE_DATA = 1U << 10, WAIT_DATA = 1U << 13,
    SEND_INIT = 1U << 15, UPDATE_CLOCK = 1U << 21, HOLD_REG = 1U << 29,
    FIFO_DEPTH = 32, /* JH7110 MMC1 FIFO entries. */
};
#define START (1U << 31)
#define CMD_R1 (EXPECT_RESPONSE | RESPONSE_CRC)
#define R1_ERRORS 0xfdffe008U

static struct {
    struct spinlock lock;
    uint64 blocks;
    uint8 *data;
    unsigned fifo_bytes, transferred;
    bool busy, done, write, error, failed;
} sd;

static volatile uint32 *
reg(unsigned offset)
{
    return (volatile uint32 *)(DISK_BASE + offset);
}

static bool
wait_clear(unsigned offset, uint32 mask)
{
    uint64 start = r_time();
    while (*reg(offset) & mask)
        if (r_time() - start >= TIMEBASE_FREQ)
            return false;
    return true;
}

static bool
command(uint32 cmd, uint32 arg, uint32 *response)
{
    if (!wait_clear(CMD, START))
        return false;
    *reg(RINTSTS) = ~0U;
    *reg(CMDARG) = arg;
    *reg(CMD) = START | WAIT_DATA | HOLD_REG | cmd;

    uint64 start = r_time();
    uint32 irq;
    do {
        irq = *reg(RINTSTS);
        if (r_time() - start >= TIMEBASE_FREQ)
            return false;
    } while (!(irq & (CMD_DONE | IRQ_ERRORS)));
    *reg(RINTSTS) = irq;
    if (irq & IRQ_ERRORS)
        return false;
    if (response)
        for (unsigned i = 0; i < (cmd & LONG_RESPONSE ? 4U : 1U); i++)
            response[i] = *reg(RESP0 + 4 * i);
    return true;
}

static void
set_clock(uint32 divider)
{
    *reg(CLKENA) = 0;
    *reg(CLKDIV) = divider;
    *reg(CLKSRC) = 0;
    *reg(CMD) = START | HOLD_REG | WAIT_DATA | UPDATE_CLOCK;
    if (!wait_clear(CMD, START))
        panic("sdio: set clock divider failed");
    *reg(CLKENA) = 1;
    *reg(CMD) = START | HOLD_REG | WAIT_DATA | UPDATE_CLOCK;
    if (!wait_clear(CMD, START))
        panic("sdio: enable clock failed");
}

void
disk_init(void)
{
    const uint64 first = VF2_DISK_LBA;
    const uint64 length = VF2_DISK_SECTORS;
    const uint32 sectors_per_block = BLOCK_SIZE / SECTOR_SIZE;
    if (!first || !length || length % sectors_per_block)
        panic("sdio: set VF2_DISK_LBA and VF2_DISK_SECTORS for the Lab 7 region");
    initlock(&sd.lock, "sdio");
    if (*reg(CDETECT) & 1)
        panic("sdio: no card");
    *reg(INTMASK) = 0;
    const uint32 reset = CONTROLLER_RESET | FIFO_RESET | DMA_RESET;
    *reg(CTRL) = reset;
    *reg(BMOD) = 1;
    if (!wait_clear(CTRL, reset) || !wait_clear(BMOD, 1))
        panic("sdio: reset timeout");
    unsigned width = (*reg(HCON) >> 7) & 7;
    if (width != 1 && width != 2)
        panic("sdio: unsupported FIFO access width");
    sd.fifo_bytes = 2U << width;
    *reg(PWREN) |= 1;
    *reg(CTYPE) = 0; /* One data line. */
    *reg(UHS_REG) = 0; /* Basic 3.3 V SDR operation. */
    *reg(TMOUT) = ~0U;
    *reg(FIFOTH) = ((FIFO_DEPTH / 2 - 1) << 16) | (FIFO_DEPTH / 2);
    set_clock(255); /* Identification starts at <= 400 kHz. */

    uint32 response[4];
    if (!command(SEND_INIT, 0, 0) ||
        !command(8 | CMD_R1, 0x1aa, response) || (response[0] & 0xfff) != 0x1aa)
        panic("sdio: card initialization failed");
    uint64 start = r_time();
    do {
        if (!command(55 | CMD_R1, 0, 0) ||
            !command(41 | EXPECT_RESPONSE, 0x40ff8000, response) ||
            r_time() - start >= 2 * TIMEBASE_FREQ)
            panic("sdio: ACMD41 failed");
    } while (!(response[0] & START));
    if (!(response[0] & (1U << 30)))
        panic("sdio: SDHC or SDXC required");

    if (!command(2 | CMD_R1 | LONG_RESPONSE, 0, 0) || !command(3 | CMD_R1, 0, response))
        panic("sdio: card identification failed");
    uint32 rca = response[0] & 0xffff0000U;
    if (!command(9 | CMD_R1 | LONG_RESPONSE, rca, response) || response[3] >> 30 != 1)
        panic("sdio: unsupported CSD");
    uint64 sectors = (((response[2] & 0x3fU) << 16 | response[1] >> 16) + 1UL) * 1024;
    if (first >= sectors || length > sectors - first)
        panic("sdio: Lab 7 region exceeds card capacity");
    sd.blocks = length / sectors_per_block;
    if (!rca || !command(7 | CMD_R1, rca, response) || (response[0] & R1_ERRORS) ||
        !wait_clear(STATUS, DATA_BUSY))
        panic("sdio: card selection failed");
    set_clock(4);
    *reg(RINTSTS) = ~0U;
    *reg(CTRL) |= IRQ_ENABLE;
}

uint64
disk_blocks(void)
{
    return sd.blocks;
}

static unsigned
fifo_count(void)
{
    return (*reg(STATUS) >> 17) & 0x1fffU;
}

void
disk_intr(void)
{
    volatile uint64 *fifo = (volatile uint64 *)(DISK_BASE + FIFO);
    acquire(&sd.lock);
    uint32 irq = *reg(RINTSTS);
    *reg(RINTSTS) = irq;
    if (sd.busy && !sd.done) {
        if (!(irq & IRQ_ERRORS)) {
            while (sd.transferred < SECTOR_SIZE) {
                uint8 *bytes = sd.data + sd.transferred;
                if (sd.write) {
                    if (fifo_count() >= FIFO_DEPTH || !(irq & TX_READY))
                        break;
                    uint64 word = 0;
                    for (unsigned i = 0; i < sd.fifo_bytes; i++)
                        word |= (uint64)bytes[i] << (8 * i);
                    if (sd.fifo_bytes == sizeof(word))
                        *fifo = word;
                    else
                        *reg(FIFO) = (uint32)word;
                } else {
                    if (!fifo_count())
                        break;
                    uint64 word = sd.fifo_bytes == sizeof(word) ? *fifo : *reg(FIFO);
                    for (unsigned i = 0; i < sd.fifo_bytes; i++)
                        bytes[i] = word >> (8 * i);
                }
                sd.transferred += sd.fifo_bytes;
            }
        }
        if (irq & (IRQ_ERRORS | DATA_OVER)) {
            sd.error = (irq & IRQ_ERRORS) || (*reg(RESP0) & R1_ERRORS) ||
                       sd.transferred != SECTOR_SIZE;
            sd.done = true;
            *reg(INTMASK) = 0;
            proc_wakeup(&sd.done);
        } else if (sd.write && sd.transferred == SECTOR_SIZE) {
            *reg(INTMASK) &= ~TX_READY;
        }
    }
    release(&sd.lock);
}

static int
transfer_sector(uint32 sector, uint8 *data, bool write)
{
    acquire(&sd.lock);
    while (sd.busy)
        proc_sleep(&sd.busy, &sd.lock);
    if (sd.failed) {
        release(&sd.lock);
        return -1;
    }
    sd.busy = true;
    sd.done = false;
    sd.error = false;
    sd.write = write;
    sd.transferred = 0;
    sd.data = data;
    *reg(RINTSTS) = ~0U;
    *reg(BLKSIZ) = SECTOR_SIZE;
    *reg(BYTCNT) = SECTOR_SIZE;
    *reg(CMDARG) = sector;
    *reg(INTMASK) = DATA_OVER | IRQ_ERRORS | (write ? TX_READY : RX_READY);
    *reg(CMD) = START | HOLD_REG | WAIT_DATA | CMD_R1 | EXPECT_DATA |
                (write ? WRITE_DATA | 24 : 17);
    while (!sd.done)
        proc_sleep(&sd.done, &sd.lock);

    int result = sd.error ? -1 : 0;
    if (write && !result) {
        /* Keep the request reserved until the card finishes programming. */
        release(&sd.lock);
        result = wait_clear(STATUS, DATA_BUSY) ? 0 : -1;
        acquire(&sd.lock);
    }
    /* An unfinished card command must not be followed by another request. */
    sd.failed = result != 0;
    sd.busy = false;
    proc_wakeup(&sd.busy);
    release(&sd.lock);
    return result;
}

int
disk_rw(uint32 block, uint8 *page, bool write)
{
    if (block >= sd.blocks)
        return -1;
    uint32 per_block = BLOCK_SIZE / SECTOR_SIZE;
    uint64 first = (uint64)VF2_DISK_LBA + (uint64)block * per_block;
    for (uint32 i = 0; i < per_block; i++)
        if (transfer_sector(first + i, page + i * SECTOR_SIZE, write))
            return -1;
    return 0;
}
#endif
