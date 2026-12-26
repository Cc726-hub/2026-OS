#!/usr/bin/env python3
"""Create the course's little-endian file system image."""
import argparse
import pathlib
import struct

BLOCK_SIZE = 4096
BITS = 8 * BLOCK_SIZE
INODE_SIZE = 64
DENTRY_SIZE = 64
MAX_COUNT = (1 << 31) - 1
DIRECT = 10
INDEX_ENTRIES = BLOCK_SIZE // 4


def count_blocks(count, per_block):
    return (count + per_block - 1) // per_block


def seed_files(programs):
    files = [(b"ABCD.txt", b"ABCDEFGHIJKLMNOPQRSTUVWXYZ" * 200),
             (b"abcd.txt", b"abcdefghijklmnopqrstuvwxyz" * 500)]
    names = {b".", b"..", b"ABCD.txt", b"abcd.txt", b"dev"}
    for path in programs:
        name = path.name.removesuffix(".elf").encode("utf-8")
        if not name or len(name) >= 60 or name in names:
            raise ValueError(f"invalid or duplicate root name: {path.name}")
        data = path.read_bytes()
        if not data.startswith(b"\x7fELF"):
            raise ValueError(f"not an ELF file: {path}")
        names.add(name)
        files.append((name, data))

    entries = [(b".", 0), (b"..", 0)]
    entries.extend((name, number) for number, (name, _) in enumerate(files, 1))
    if len(entries) + bool(programs) > BLOCK_SIZE // DENTRY_SIZE:
        raise ValueError("too many root directory entries")
    directory = bytearray(BLOCK_SIZE)
    for index in range(BLOCK_SIZE // DENTRY_SIZE):
        name, number = entries[index] if index < len(entries) else (b"", 0xffffffff)
        struct.pack_into("<60sI", directory, index * DENTRY_SIZE, name, number)
    return [(1, len(entries) * DENTRY_SIZE, directory)] + [
        (0, len(data), data) for _, data in files
    ]


def plan_seed(files, data_first, total):
    writes = []
    first = data_first
    records = bytearray()
    for kind, size, data in files:
        if size > 0xffffffff:
            raise ValueError("seed file is too large for its inode")
        end = first + count_blocks(len(data), BLOCK_SIZE)
        if end > total:
            raise ValueError("seed files exceed available data blocks")
        writes.append((first, data))
        cursor = min(end, first + DIRECT)
        direct = list(range(first, cursor))
        direct.extend([0] * (DIRECT - len(direct)))
        first = end

        def index_block(pointers):
            nonlocal first
            if not pointers:
                return 0
            if first == total:
                raise ValueError("seed indexes exceed available data blocks")
            block = first
            first += 1
            writes.append((block, struct.pack(f"<{len(pointers)}I", *pointers)))
            return block

        single = []
        for _ in range(2):
            limit = min(cursor + INDEX_ENTRIES, end)
            single.append(index_block(range(cursor, limit)))
            cursor = limit
        branches = []
        for start in range(cursor, end, INDEX_ENTRIES):
            branches.append(index_block(range(start, min(start + INDEX_ENTRIES, end))))
        records.extend(struct.pack("<4H14I", kind, 1, 1, 1, size, *direct,
                                   *single, index_block(branches)))
    return records, writes, first - data_first


def bitmap_prefix(used):
    whole, tail = divmod(used, 8)
    return b"\xff" * whole + (bytes([(1 << tail) - 1]) if tail else b"")


def make_image(path, inodes, blocks, lab7=False, programs=()):
    inode_bits = count_blocks(inodes, BITS)
    inode_blocks = count_blocks(inodes, BLOCK_SIZE // INODE_SIZE)
    data_bits = count_blocks(blocks, BITS)
    inode_first = 1 + inode_bits
    data_bitmap = inode_first + inode_blocks
    data_first = data_bitmap + data_bits
    total = data_first + blocks
    if min(inodes, blocks) < 1 or max(inodes, total) > MAX_COUNT:
        raise ValueError("inode and block counts exceed the disk format")
    if lab7 and programs:
        raise ValueError("--program requires a seeded file system")
    files = [] if lab7 else seed_files(programs)
    if inodes < len(files):
        raise ValueError("insufficient inodes for the seed files")
    records, writes, used_blocks = plan_seed(files, data_first, total)
    header = struct.pack("<12I", 0x12341234, BLOCK_SIZE, total, inodes,
                         1, inode_bits, inode_first, inode_blocks,
                         data_bitmap, data_bits, data_first, blocks)
    # Unwritten image regions, including both bitmaps, read as zero.
    with path.open("xb") as image:
        image.write(header)
        image.truncate(total * BLOCK_SIZE)
        if files:
            image.seek(BLOCK_SIZE)
            image.write(bitmap_prefix(len(files)))
            image.seek(inode_first * BLOCK_SIZE)
            image.write(records)
            image.seek(data_bitmap * BLOCK_SIZE)
            image.write(bitmap_prefix(used_blocks))
            for block, data in writes:
                image.seek(block * BLOCK_SIZE)
                image.write(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=pathlib.Path)
    parser.add_argument("--inodes", type=int, default=65536)
    parser.add_argument("--blocks", type=int, default=5 * 512 * 512)
    parser.add_argument("--lab7", action="store_true", help="leave both bitmaps empty")
    parser.add_argument("--program", action="append", default=[], type=pathlib.Path,
                        help="import an ELF program into the root directory")
    args = parser.parse_args()
    try:
        make_image(args.image, args.inodes, args.blocks, args.lab7, args.program)
    except (OSError, ValueError) as error:
        parser.exit(1, f"mkfs: {error}\n")
