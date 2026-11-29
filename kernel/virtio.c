#include "disk.h"

#if LAB7 && !defined(VISIONFIVE2)
#include "memlayout.h"
#include "printf.h"

enum {
    MAGIC = 0x000, VERSION = 0x004, DEVICE_ID = 0x008,
    DEVICE_FEATURES = 0x010, DEVICE_FEATURES_SEL = 0x014,
    DRIVER_FEATURES = 0x020, DRIVER_FEATURES_SEL = 0x024,
    QUEUE_SEL = 0x030, QUEUE_NUM_MAX = 0x034, QUEUE_NUM = 0x038,
    QUEUE_READY = 0x044, QUEUE_NOTIFY = 0x050,
    IRQ_STATUS = 0x060, IRQ_ACK = 0x064, STATUS = 0x070,
    QUEUE_DESC = 0x080, QUEUE_AVAIL = 0x090, QUEUE_USED = 0x0a0,
    CONFIG_GENERATION = 0x0fc, CONFIG_CAPACITY = 0x100,
};

enum {
    ACKNOWLEDGE = 1, DRIVER = 2, DRIVER_OK = 4, FEATURES_OK = 8,
    FEATURE_RO = 1U << 5, FEATURE_FLUSH = 1U << 9,
    FEATURE_VERSION_1 = 1, /* bit 32, in the upper feature word */
    DESC_NEXT = 1, DESC_WRITE = 2,
    BLK_READ = 0, BLK_WRITE = 1, BLK_FLUSH = 4,
    QUEUE_LEN = 8, REQUESTS = QUEUE_LEN / 3,
};

struct descriptor {
    uint64 addr;
    uint32 len;
    uint16_t flags, next;
};

struct request {
    struct {
        uint32 type, reserved;
        uint64 sector;
    } header;
    uint8 status;
    bool busy, done;
};

static struct {
    struct spinlock lock;
    struct descriptor desc[QUEUE_LEN] __attribute__((aligned(16)));
    struct {
        uint16_t flags, index, ring[QUEUE_LEN];
    } avail;
    volatile struct {
        uint16_t flags, index;
        struct { uint32 id, len; } ring[QUEUE_LEN];
    } used __attribute__((aligned(4)));
    struct request requests[REQUESTS];
    uint16_t last_used;
    uint64 blocks;
    bool flush;
} disk;

static volatile uint32 *
reg(unsigned offset)
{
    return (volatile uint32 *)(DISK_BASE + offset);
}

static void
io_fence(void)
{
    __asm__ volatile("fence iorw, iorw" ::: "memory");
}

static uint64
dma_address(const volatile void *pointer)
{
    uint64 va = (uint64)pointer;
    pte_t *pte = vm_getpte(0, va, false);
    if (!pte || !(*pte & PTE_V))
        panic("virtio: unmapped DMA address");
    return PTE_TO_PA(*pte) + va % PAGE_SIZE;
}

static void
set_queue_address(unsigned offset, const volatile void *ring)
{
    uint64 address = dma_address(ring);
    *reg(offset) = (uint32)address;
    *reg(offset + 4) = address >> 32;
}

void
disk_init(void)
{
    initlock(&disk.lock, "virtio");
    if (*reg(MAGIC) != 0x74726976 || *reg(VERSION) != 2 || *reg(DEVICE_ID) != 2)
        panic("virtio: missing modern MMIO block device");

    *reg(STATUS) = 0;
    while (*reg(STATUS))
        ;
    *reg(STATUS) = ACKNOWLEDGE;
    uint32 status = ACKNOWLEDGE | DRIVER;
    *reg(STATUS) = status;
    *reg(DEVICE_FEATURES_SEL) = 0;
    uint32 features = *reg(DEVICE_FEATURES);
    if (features & FEATURE_RO)
        panic("virtio: read-only disk");
    disk.flush = (features & FEATURE_FLUSH) != 0;
    *reg(DEVICE_FEATURES_SEL) = 1;
    if (!(*reg(DEVICE_FEATURES) & FEATURE_VERSION_1))
        panic("virtio: version 1 features missing");
    *reg(DRIVER_FEATURES_SEL) = 0;
    *reg(DRIVER_FEATURES) = features & FEATURE_FLUSH;
    *reg(DRIVER_FEATURES_SEL) = 1;
    *reg(DRIVER_FEATURES) = FEATURE_VERSION_1;
    status |= FEATURES_OK;
    *reg(STATUS) = status;
    if (!(*reg(STATUS) & FEATURES_OK))
        panic("virtio: feature negotiation failed");

    *reg(QUEUE_SEL) = 0;
    if (*reg(QUEUE_READY) || *reg(QUEUE_NUM_MAX) < QUEUE_LEN)
        panic("virtio: queue unavailable");
    *reg(QUEUE_NUM) = QUEUE_LEN;
    set_queue_address(QUEUE_DESC, disk.desc);
    set_queue_address(QUEUE_AVAIL, &disk.avail);
    set_queue_address(QUEUE_USED, &disk.used);
    io_fence();
    *reg(QUEUE_READY) = 1;
    *reg(STATUS) = status | DRIVER_OK;

    uint64 sectors;
    uint32 generation;
    do {
        generation = *reg(CONFIG_GENERATION);
        sectors = *reg(CONFIG_CAPACITY);
        sectors |= (uint64)*reg(CONFIG_CAPACITY + 4) << 32;
    } while (generation != *reg(CONFIG_GENERATION));
    disk.blocks = sectors / (BLOCK_SIZE / SECTOR_SIZE);
}

uint64
disk_blocks(void)
{
    return disk.blocks;
}

static int
submit(uint32 type, uint64 sector, uint8 *page)
{
    acquire(&disk.lock);
    struct request *request = 0;
    unsigned head = 0;
    while (!request) {
        for (unsigned i = 0; i < REQUESTS; i++) {
            if (!disk.requests[i].busy) {
                request = &disk.requests[i];
                head = i * 3;
                break;
            }
        }
        if (!request)
            proc_sleep(disk.requests, &disk.lock);
    }

    request->busy = true;
    request->done = false;
    request->header.type = type;
    request->header.sector = sector;
    request->status = 0xff;
    disk.desc[head] = (struct descriptor){
        dma_address(&request->header), sizeof(request->header), DESC_NEXT, head + 1,
    };
    unsigned tail = head + 1;
    if (page) {
        disk.desc[tail] = (struct descriptor){
            dma_address(page), BLOCK_SIZE,
            DESC_NEXT | (type == BLK_READ ? DESC_WRITE : 0), tail + 1,
        };
        tail++;
    }
    disk.desc[tail] = (struct descriptor){
        dma_address(&request->status), 1, DESC_WRITE, 0,
    };

    disk.avail.ring[disk.avail.index % QUEUE_LEN] = head;
    io_fence();
    disk.avail.index++;
    io_fence();
    *reg(QUEUE_NOTIFY) = 0;
    while (!request->done)
        proc_sleep(request, &disk.lock);

    int result = request->status == 0 ? 0 : -1;
    request->busy = false;
    proc_wakeup(disk.requests);
    release(&disk.lock);
    return result;
}

int
disk_rw(uint32 block, uint8 *page, bool write)
{
    if (block >= disk.blocks)
        return -1;
    if (submit(write ? BLK_WRITE : BLK_READ,
               (uint64)block * (BLOCK_SIZE / SECTOR_SIZE), page))
        return -1;
    return write && disk.flush ? submit(BLK_FLUSH, 0, 0) : 0;
}

void
disk_intr(void)
{
    acquire(&disk.lock);
    *reg(IRQ_ACK) = *reg(IRQ_STATUS) & 3;
    io_fence();
    while (disk.last_used != disk.used.index) {
        io_fence();
        uint32 head = disk.used.ring[disk.last_used % QUEUE_LEN].id;
        if (head % 3 || head / 3 >= REQUESTS || !disk.requests[head / 3].busy)
            panic("virtio: bad completion");
        struct request *request = &disk.requests[head / 3];
        disk.last_used++;
        request->done = true;
        proc_wakeup(request);
    }
    release(&disk.lock);
}
#endif
