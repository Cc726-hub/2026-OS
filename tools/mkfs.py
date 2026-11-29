#!/usr/bin/env python3
"""Create the course's little-endian Lab 7 disk image."""
import argparse
import pathlib
import struct

BLOCK_SIZE = 4096
BITS = 8 * BLOCK_SIZE
MAX_COUNT = (1 << 31) - 1


def count_blocks(count, per_block):
    return (count + per_block - 1) // per_block


def make_image(path, inodes, blocks):
    inode_bits = count_blocks(inodes, BITS)
    inode_blocks = count_blocks(inodes, 64)
    data_bits = count_blocks(blocks, BITS)
    inode_first = 1 + inode_bits
    data_bitmap = inode_first + inode_blocks
    data_first = data_bitmap + data_bits
    total = data_first + blocks
    if min(inodes, blocks) < 1 or max(inodes, total) > MAX_COUNT:
        raise ValueError("inode and block counts exceed the disk format")
    header = struct.pack("<12I", 0x12341234, BLOCK_SIZE, total, inodes,
                         1, inode_bits, inode_first, inode_blocks,
                         data_bitmap, data_bits, data_first, blocks)
    # Unwritten image regions, including both bitmaps, read as zero.
    with path.open("xb") as image:
        image.write(header)
        image.truncate(total * BLOCK_SIZE)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=pathlib.Path)
    parser.add_argument("--inodes", type=int, default=65536)
    parser.add_argument("--blocks", type=int, default=5 * 512 * 512)
    args = parser.parse_args()
    try:
        make_image(args.image, args.inodes, args.blocks)
    except (OSError, ValueError) as error:
        parser.exit(1, f"mkfs: {error}\n")
