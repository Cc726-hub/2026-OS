#include <uapi/syscall.h>
#include "inode.h"
#include "string.h"

#define ELF_LOAD 1U
#define ELF_INTERP 3U
#define ELF_EXEC 2U
#define ELF_RISCV 243U
#define ELF_X 1U
#define ELF_W 2U
#define ELF_R 4U

/* RV64 and the course's ELF files both use little-endian layout. */
struct elf_header {
    uint8 ident[16];
    uint16_t type, machine;
    uint32 version;
    uint64 entry, phoff, shoff;
    uint32 flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct elf_segment {
    uint32 type, flags;
    uint64 offset, va, pa, filesz, memsz, align;
};

_Static_assert(sizeof(struct elf_header) == 64 && sizeof(struct elf_segment) == 56,
               "ELF64 layouts");

static bool
read_header(inode_t *ip, struct elf_header *h)
{
    uint32 size = ip->disk_info.size;
    return inode_read_data(ip, 0, sizeof(*h), h, false) == sizeof(*h) &&
        fs_load32(h->ident) == 0x464c457f && h->ident[4] == 2 && h->ident[5] == 1 &&
        h->ident[6] == 1 && h->type == ELF_EXEC && h->version == 1 &&
        h->machine == ELF_RISCV && h->ehsize == sizeof(*h) &&
        h->phentsize == sizeof(struct elf_segment) && h->phnum &&
        h->phoff >= sizeof(*h) && h->phoff <= size &&
        h->phnum * sizeof(struct elf_segment) <= size - h->phoff &&
        !(h->entry & 1);
}

static bool
load_segment(pgtbl_t root, inode_t *ip, const struct elf_segment *segment, uint64 end)
{
    uint64 perm = 0;
    if (segment->flags & ELF_R)
        perm |= PTE_R;
    if (segment->flags & ELF_W)
        perm |= PTE_R | PTE_W;
    if (segment->flags & ELF_X)
        perm |= PTE_X;
    if (!perm || !uvm_alloc_pages(root, segment->va, PAGE_UP(end), perm))
        return false;

    for (uint64 done = 0; done < segment->filesz; done += PAGE_SIZE) {
        pte_t *pte = vm_getpte(root, segment->va + done, false);
        uint64 left = segment->filesz - done;
        uint32 bytes = left < PAGE_SIZE ? left : PAGE_SIZE;
        if (inode_read_data(ip, segment->offset + done, bytes,
                            (void *)PTE_TO_PA(*pte), false) != bytes)
            return false;
    }
    return true;
}

/* The course linker page-aligns loadable segments and orders them by VA. */
static uint64
prepare_heap(pgtbl_t root, inode_t *ip, const struct elf_header *h)
{
    uint64 top = USER_ENTRY;
    bool executable_entry = false;
    uint32 size = ip->disk_info.size;
    for (unsigned i = 0; i < h->phnum; i++) {
        struct elf_segment segment;
        uint32 offset = h->phoff + i * sizeof(segment);
        if (inode_read_data(ip, offset, sizeof(segment), &segment, false) != sizeof(segment))
            return 0;
        if (segment.type == ELF_INTERP)
            return 0;
        if (segment.type != ELF_LOAD)
            continue;
        if (segment.filesz > segment.memsz)
            return 0;
        if (!segment.memsz)
            continue;
        if (segment.va < top || segment.va >= MMAP_BEGIN ||
            segment.va % PAGE_SIZE || segment.memsz > MMAP_BEGIN - segment.va ||
            segment.offset > size || segment.filesz > size - segment.offset)
            return 0;
        if (segment.align > 1 && ((segment.align & (segment.align - 1)) ||
            segment.va % segment.align != segment.offset % segment.align))
            return 0;
        uint64 end = segment.va + segment.memsz;
        if (!load_segment(root, ip, &segment, end))
            return 0;
        top = PAGE_UP(end);
        if ((segment.flags & ELF_X) && h->entry >= segment.va && h->entry < end)
            executable_entry = true;
    }
    return executable_entry ? top : 0;
}

static uint64
prepare_stack(pgtbl_t root, const char *const argv[], unsigned argc, uint64 *pages)
{
    uint64 pointers[EXEC_MAX_ARGS + 1];
    uint32 lengths[EXEC_MAX_ARGS];
    uint64 sp = USER_STACK_TOP;
    for (unsigned i = 0; i < argc; i++) {
        uint32 bytes = 0;
        while (bytes < EXEC_ARG_BYTES && argv[i][bytes])
            bytes++;
        if (bytes == EXEC_ARG_BYTES)
            return 0;
        lengths[i] = bytes + 1;
        sp = (sp - lengths[i]) & ~15UL;
        pointers[i] = sp;
    }
    pointers[argc] = 0;
    uint32 bytes = (argc + 1) * sizeof(*pointers);
    sp = (sp - bytes) & ~15UL;
    uint64 bottom = PAGE_DOWN(sp);
    if (!uvm_alloc_pages(root, bottom, USER_STACK_TOP, PTE_R | PTE_W))
        return 0;
    for (unsigned i = 0; i < argc; i++)
        if (uvm_copyout(root, pointers[i], argv[i], lengths[i]))
            return 0;
    if (uvm_copyout(root, sp, pointers, bytes))
        return 0;
    *pages = (USER_STACK_TOP - bottom) / PAGE_SIZE;
    return sp;
}

int
proc_exec(proc_t *p, const char *path, const char *const argv[], unsigned argc)
{
    if (argc > EXEC_MAX_ARGS)
        return -1;
    user_frame_t *frame = pmem_try_alloc(true);
    if (!frame)
        return -1;
    pgtbl_t root = proc_pgtbl_init((uint64)frame);
    if (!root)
        goto bad;

    inode_t *ip = path_to_inode(path);
    if (!ip)
        goto bad;
    struct elf_header header;
    inode_lock(ip);
    uint64 heap = read_header(ip, &header) ? prepare_heap(root, ip, &header) : 0;
    inode_unlock(ip);
    inode_put(ip);
    uint64 stack_pages;
    uint64 sp = heap ? prepare_stack(root, argv, argc, &stack_pages) : 0;
    if (!sp)
        goto bad;

    frame->regs.epc = header.entry;
    frame->regs.x[2] = sp;
    frame->regs.x[10] = argc;
    frame->regs.x[11] = sp;
    pgtbl_t old_root = p->pgtbl;
    user_frame_t *old_frame = p->frame;
    mmap_region_t *old_mmap = p->mmap;
    p->pgtbl = root;
    p->frame = frame;
    p->heap_base = p->heap_top = heap;
    p->ustack_npage = stack_pages;
    p->mmap = 0;
    const char *name = path;
    for (const char *c = path; *c; c++)
        if (*c == '/')
            name = c + 1;
    unsigned i = 0;
    while (name[i] && i + 1 < sizeof(p->name)) {
        p->name[i] = name[i];
        i++;
    }
    p->name[i] = '\0';
    proc_release_vm(old_root, old_frame, old_mmap);
    return argc;

bad:
    proc_release_vm(root, frame, 0);
    return -1;
}
