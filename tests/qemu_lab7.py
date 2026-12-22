#!/usr/bin/env python3
"""Check Lab 7 against an actual QEMU disk image."""
import argparse
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

from qemu_lab3 import Machine

ROOT = pathlib.Path(__file__).resolve().parents[1]
AUDIT = ROOT / "build" / "lab7-tests"
BLOCK_SIZE = 4096
TEST_BLOCK = 5000
BITS = BLOCK_SIZE * 8


def build(directory, cpus, case):
    directory.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        ["make", "-j4", "PLATFORM=qemu", "LAB7=1", "LAB8=0", "N_BUFFER=8",
         f"CPUS={cpus}", f"TEST_CASE={case}", f"BUILD={directory}"],
        cwd=ROOT, capture_output=True, text=True)
    (directory / "build.log").write_text(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return directory / "kernel.elf"


def run(elf, cpus, disk, log, marker, panic=False):
    machine = Machine(elf, cpus, log, [
        "-global", "virtio-mmio.force-legacy=false",
        "-drive", f"file={disk},if=none,format=raw,id=labdisk",
        "-device", "virtio-blk-device,drive=labdisk,bus=virtio-mmio-bus.0",
    ])
    try:
        text = machine.until(lambda s: "LAB7 FAIL" in s or
                             (marker in s and (panic or s.count(": trap entry ready") == cpus)),
                             allow_panic=panic)
        assert marker in text and "LAB7 FAIL" not in text, text
        if not panic:
            assert "superblock: block[0], magic=0x12341234" in text, text
            assert "hello, world!\n" in text, text
            harts = re.findall(r"^hart (\d+): trap entry ready", text, re.M)
            assert sorted(map(int, harts)) == list(range(cpus)), text
        return re.sub(r"^timer: ticks=[^\n]*\n", "", text, flags=re.M)
    finally:
        machine.close()


def mkfs(disk, inodes, blocks):
    subprocess.run([sys.executable, str(ROOT / "tools" / "mkfs.py"), "--lab7", str(disk),
                    "--inodes", str(inodes), "--blocks", str(blocks)], check=True)
    with disk.open("rb") as image:
        header = struct.unpack("<12I", image.read(48))
    assert header[0:2] == (0x12341234, BLOCK_SIZE)
    assert disk.stat().st_size == header[2] * BLOCK_SIZE
    return header


def normal(cpus):
    directory = AUDIT / f"disk-{cpus}"
    elf = build(directory, cpus, 0)
    with tempfile.TemporaryDirectory(dir=directory) as temporary:
        disk = pathlib.Path(temporary) / "disk.img"
        header = mkfs(disk, 64, 5200)
        text = run(elf, cpus, disk, directory / "boot.log", "LAB7 PASS\n")
        assert "data bitmap allocated bits:\n" + "".join(
            f"{block} " for block in range(header[10], header[10] + 20)) + "over!" in text
        assert "inode bitmap allocated bits:\n" + "".join(
            f"{inode} " for inode in range(20)) + "over!" in text
        assert "LAB7 cache held\nactive: 5000(1) 5003(1) 5007(1) 5002(1) 5004(1)\n" in text
        assert ("LAB7 cache released\nactive: 5003(1) 5002(1)\n"
                "inactive: 5004(0) 5000(0) 5007(0) unused=3\n") in text
        assert "LAB7 cache flushed\nactive: 5003(1) 5002(1)\ninactive: unused=6\n" in text
        after_eviction = text.split("LAB7 cache evicted\n", 1)[1].splitlines()[:2]
        assert after_eviction[0] == "active: 5008(1)", text
        assert after_eviction[1] == (
            "inactive: 5006(0) 5005(0) 5001(0) 5004(0) 5002(0) 5007(0) 5003(0)"), text
        with disk.open("rb") as image:
            image.seek(TEST_BLOCK * BLOCK_SIZE)
            assert image.read(BLOCK_SIZE) == b"ABCDEFGH".ljust(BLOCK_SIZE, b"\0")
            for bitmap in (header[4], header[8]):
                image.seek(bitmap * BLOCK_SIZE)
                assert image.read(BLOCK_SIZE) == bytes(BLOCK_SIZE)

        reboot = directory / "reboot"
        run(build(reboot, cpus, 1), cpus, disk, reboot / "boot.log", "LAB7 REBOOT PASS\n")
    print(f"PASS {cpus} hart(s): disk I/O, reboot, bitmap, LRU and process ownership",
          flush=True)


def boundary():
    directory = AUDIT / "bitmap-boundary"
    elf = build(directory, 2, 2)
    with tempfile.TemporaryDirectory(dir=directory) as temporary:
        disk = pathlib.Path(temporary) / "disk.img"
        header = mkfs(disk, BITS + 1, BITS + 1)
        with disk.open("r+b") as image:
            for bitmap in (header[4], header[8]):
                image.seek(bitmap * BLOCK_SIZE)
                image.write(b"\xff" * BLOCK_SIZE)
        run(elf, 2, disk, directory / "boot.log", "LAB7 BITMAP BOUNDARY PASS\n")
        with disk.open("r+b") as image:
            for bitmap in (header[4], header[8]):
                image.seek((bitmap + 1) * BLOCK_SIZE)
                assert image.read(BLOCK_SIZE) == b"\1" + bytes(BLOCK_SIZE - 1)
            image.seek(0)
            image.write(b"\0" * 4)
        run(elf, 2, disk, directory / "bad-superblock.log",
            "fs: invalid superblock\n", panic=True)
    print("PASS multi-block bitmap, partial final block, invalid superblock", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 2])
    args = parser.parse_args()
    for count in args.cpus:
        if not 1 <= count <= 8:
            parser.error("CPU count must be between 1 and 8")
        normal(count)
    boundary()
