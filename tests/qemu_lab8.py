#!/usr/bin/env python3
"""Boot Lab 8 with seeded images, then check on-disk allocation and reboot."""
import argparse
import pathlib
import struct
import subprocess
import sys
import tempfile

from qemu_lab3 import Machine, ROOT

AUDIT = ROOT / "build" / "lab8-tests"
BLOCK_SIZE = 4096


def build(cpus, case):
    directory = AUDIT / f"cpu-{cpus}" / f"case-{case}"
    directory.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        ["make", "-j4", "PLATFORM=qemu", "LAB9=0", "LAB8=1", "LAB8_TEST=1", "N_BUFFER=8",
         f"CPUS={cpus}", f"TEST_CASE={case}", f"BUILD={directory.relative_to(ROOT)}"],
        cwd=ROOT, capture_output=True, text=True)
    (directory / "build.log").write_text(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return directory / "kernel.elf"


def mkfs(disk, blocks):
    subprocess.run([sys.executable, str(ROOT / "tools" / "mkfs.py"), str(disk),
                    "--inodes", "64", "--blocks", str(blocks)], check=True)


def run(cpus, case, disk, marker="LAB8 PASS", label="boot", timeout=90):
    elf = build(cpus, case)
    machine = Machine(elf, cpus, elf.parent / f"{label}.log", [
        "-global", "virtio-mmio.force-legacy=false",
        "-drive", f"file={disk},if=none,format=raw,id=labdisk",
        "-device", "virtio-blk-device,drive=labdisk,bus=virtio-mmio-bus.0",
    ])
    try:
        return machine.until(lambda s: marker + "\n" in s and
                             s.count(": trap entry ready") == cpus, timeout=timeout)
    finally:
        machine.close()


def verify_seed_metadata(disk, expected):
    with disk.open("rb") as image:
        header = struct.unpack("<12I", image.read(48))
        image.seek(header[4] * BLOCK_SIZE)
        assert image.read(BLOCK_SIZE) == b"\x07".ljust(BLOCK_SIZE, b"\0")
        image.seek(header[6] * BLOCK_SIZE)
        assert image.read(BLOCK_SIZE) == expected
        image.seek(header[8] * BLOCK_SIZE)
        size = header[9] * BLOCK_SIZE
        assert image.read(size) == b"\x7f".ljust(size, b"\0")


def seed_inodes(disk):
    with disk.open("rb") as image:
        header = struct.unpack("<12I", image.read(48))
        image.seek(header[6] * BLOCK_SIZE)
        return image.read(BLOCK_SIZE)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 2])
    parser.add_argument("--stress", action="store_true")
    args = parser.parse_args()
    if any(not 1 <= cpus <= 8 for cpus in args.cpus):
        parser.error("CPU count must be between 1 and 8")

    with tempfile.TemporaryDirectory(prefix="lab8-") as temp:
        root = pathlib.Path(temp)
        for cpus in args.cpus:
            disk = root / f"lab8-{cpus}.img"
            mkfs(disk, 2300)
            expected = seed_inodes(disk)
            text = run(cpus, 0, disk)
            for label in ("inode lifecycle", "directory entries", "absolute path and parent lookup"):
                assert f"LAB8 {label} PASS" in text, text
            assert "LAB8 inode data PASS (direct, single and double indirect)" in text, text
            verify_seed_metadata(disk, expected)
            print(f"PASS {cpus} hart(s): inode lifecycle, data, directories and paths", flush=True)

        cpus = args.cpus[-1]
        disk = root / "reboot.img"
        mkfs(disk, 64)
        expected = seed_inodes(disk)
        run(cpus, 1, disk, marker="LAB8 REBOOT READY")
        text = run(cpus, 2, disk)
        assert "LAB8 path: This is file context!" in text, text
        verify_seed_metadata(disk, expected)
        print("PASS directory and file persistence across reboot", flush=True)

        for blocks in (18, 2069):
            disk = root / f"full-{blocks}.img"
            mkfs(disk, blocks)
            expected = seed_inodes(disk)
            text = run(cpus, 4, disk, label=f"blocks-{blocks}")
            assert "LAB8 disk full rollback PASS" in text, text
            verify_seed_metadata(disk, expected)
        print("PASS allocation rollback at both indirect index boundaries", flush=True)

        if args.stress:
            disk = root / "stress.img"
            mkfs(disk, 45000)
            expected = seed_inodes(disk)
            text = run(cpus, 3, disk, timeout=600)
            assert "LAB8 174940000-byte stress PASS" in text, text
            verify_seed_metadata(disk, expected)
            print("PASS 174,940,000-byte course stress test and reclamation", flush=True)


if __name__ == "__main__":
    main()
