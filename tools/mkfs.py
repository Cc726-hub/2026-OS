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


def count_blocks(count, per_block):
    return (count + per_block - 1) // per_block


def seed_root(image, inode_first, data_first):
    names = (b".", b"..", b"ABCD.txt", b"abcd.txt")
    numbers = (0, 0, 1, 2)
    directory = bytearray(BLOCK_SIZE)
    for offset in range(0, BLOCK_SIZE, DENTRY_SIZE):
        index = offset // DENTRY_SIZE
        name, number = (names[index], numbers[index]) if index < len(names) else (b"", 0xffffffff)
        struct.pack_into("<60sI", directory, offset, name, number)

    contents = (directory, b"ABCDEFGHIJKLMNOPQRSTUVWXYZ" * 200,
                b"abcdefghijklmnopqrstuvwxyz" * 500)
    first = data_first
    records = bytearray()
    for i, data in enumerate(contents):
        end = first + count_blocks(len(data), BLOCK_SIZE)
        pointers = list(range(first, end))
        pointers.extend([0] * (13 - len(pointers)))
        size = len(names) * DENTRY_SIZE if i == 0 else len(data)
        records.extend(struct.pack("<4H14I", int(i == 0), 1, 1, 1, size, *pointers))
        image.seek(first * BLOCK_SIZE)
        image.write(data)
        first = end
    image.seek(inode_first * BLOCK_SIZE)
    image.write(records)


def make_image(path, inodes, blocks, lab7=False):
    inode_bits = count_blocks(inodes, BITS)
    inode_blocks = count_blocks(inodes, BLOCK_SIZE // INODE_SIZE)
    data_bits = count_blocks(blocks, BITS)
    inode_first = 1 + inode_bits
    data_bitmap = inode_first + inode_blocks
    data_first = data_bitmap + data_bits
    total = data_first + blocks
    if min(inodes, blocks) < 1 or max(inodes, total) > MAX_COUNT:
        raise ValueError("inode and block counts exceed the disk format")
    if not lab7 and (inodes < 3 or blocks < 7):
        raise ValueError("Lab 8 needs at least 3 inodes and 7 data blocks")
    header = struct.pack("<12I", 0x12341234, BLOCK_SIZE, total, inodes,
                         1, inode_bits, inode_first, inode_blocks,
                         data_bitmap, data_bits, data_first, blocks)
    # Unwritten image regions, including both bitmaps, read as zero.
    with path.open("xb") as image:
        image.write(header)
        image.truncate(total * BLOCK_SIZE)
        if not lab7:
            image.seek(BLOCK_SIZE)
            image.write(b"\x07")
            image.seek(data_bitmap * BLOCK_SIZE)
            image.write(b"\x7f")
            seed_root(image, inode_first, data_first)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=pathlib.Path)
    parser.add_argument("--inodes", type=int, default=65536)
    parser.add_argument("--blocks", type=int, default=5 * 512 * 512)
    parser.add_argument("--lab7", action="store_true", help="leave both bitmaps empty")
    args = parser.parse_args()
    try:
        make_image(args.image, args.inodes, args.blocks, args.lab7)
    except (OSError, ValueError) as error:
        parser.exit(1, f"mkfs: {error}\n")
