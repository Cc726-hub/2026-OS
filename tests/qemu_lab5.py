#!/usr/bin/env python3
"""Run Lab 5 user and kernel checks under QEMU and inspect the VF2 image."""
import argparse
import pathlib
import re
import struct
import subprocess

from qemu_lab3 import Machine

ROOT = pathlib.Path(__file__).resolve().parents[1]
AUDIT = ROOT / "build" / "lab5-tests"


def run(cpus, fault=False):
    directory = AUDIT / ("fault" if fault else f"vm-{cpus}")
    directory.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        ["make", "-j4", "PLATFORM=qemu", f"BUILD={directory}", f"CPUS={cpus}",
         "LAB5_TEST=1", f"TEST_CASE={int(fault)}"], cwd=ROOT, capture_output=True, text=True)
    (directory / "build.log").write_text(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)

    machine = Machine(directory / "kernel.elf", cpus, directory / "boot.log")
    try:
        fault_address = (1 << 38) - (16 * 256 + 3) * 4096
        expected = f"stval=0x{fault_address:016x}\n" if fault else "LAB5 user PASS\n"
        text = machine.until(lambda s: expected in s or "LAB5 user FAIL" in s)
        assert expected in text and "LAB5 user FAIL" not in text, text
        for marker in (f"LAB5 node pool PASS ({cpus} harts)", "LAB5 page allocation rollback PASS",
                       "LAB5 mmap metadata PASS", "LAB5 page table copy/destroy PASS",
                       "copyin: 1 2 3 4 5", "hello, world", "LAB5 copy PASS",
                       "LAB5 brk PASS", "LAB5 stack PASS", "LAB5 mmap PASS"):
            assert marker in text, text
        assert re.search(r"stack: pages=[5-9] fault=", text), text
        ids = re.findall(r"^hart (\d+): trap entry ready", text, re.M)
        assert sorted(map(int, ids)) == list(range(cpus)), text
        boot = re.search(r"OpenSBI boot hart (\d+),", text)[1]
        assert re.findall(r"proczero: pid=0 hart=(\d+)", text) == [boot], text
        if fault:
            assert "USER TRAP " in text and "scause=15 " in text, text

        # Check interrupts keep working after all syscalls or after the user fault.
        marker = len(machine.data)
        machine.send(b"Z")
        machine.until(lambda s: b"Z" in machine.data[marker:])
        text = machine.until(lambda s: b"timer: ticks=" in machine.data[marker:])
        assert ("USER TRAP" in text) == fault, text
        assert ("LAB5 user PASS" in text) != fault, text
        print(f"PASS {'invalid stack fault stays in S-mode' if fault else f'Lab 5 with {cpus} hart(s)'}")
    finally:
        machine.close()


def vf2():
    directory = ROOT / "target" / "vf2" / "kernel"
    image = (directory / "kernel-vf2.bin").read_bytes()
    elf = (directory / "kernel-vf2.elf").read_bytes()
    code0, code1, offset, size, flags, version, res1, res2, magic, magic2, res3 = (
        struct.unpack_from("<IIQQQIIQQII", image))
    assert (code0, code1) == (0x0400006F, 0x00000013)
    assert (offset, flags, version, res1, res2, res3) == (0x200000, 0, 2, 0, 0, 0)
    assert (magic, magic2) == (0x5643534952, 0x05435352)
    assert len(image) < size and size % 4096 == 0

    entry, phoff = struct.unpack_from("<QQ", elf, 24)
    phentsize, phnum = struct.unpack_from("<HH", elf, 54)
    assert entry == 0x40200000
    end = entry
    for i in range(phnum):
        kind, _, _, va, pa, _, memsize, _ = struct.unpack_from(
            "<IIQQQQQQ", elf, phoff + i * phentsize)
        if kind == 1:
            assert va == pa
            end = max(end, va + memsize)
    assert ((end + 4095) & ~4095) - entry == size
    print("PASS VisionFive2 ELF entry, Image header and BSS coverage")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 2, 4, 8])
    parser.add_argument("--vf2", action="store_true")
    options = parser.parse_args()
    if options.vf2:
        vf2()
    else:
        for count in options.cpus:
            run(count)
        run(1, fault=True)
