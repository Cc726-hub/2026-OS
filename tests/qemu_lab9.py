#!/usr/bin/env python3
"""Run the four Lab 9 programs and check persistence with a second boot."""
import argparse
import pathlib
import re
import struct
import subprocess
import tempfile

from qemu_lab3 import Machine, ROOT

AUDIT = ROOT / "build" / "lab9-tests"
QUESTIONS = (b"Hello", b"Guess who I am", b"How many free memory left", b"Good job")


def check_test_case_selection():
    for case in ("5", "1 2"):
        result = subprocess.run(
            ["make", "-n", "LAB9=1", f"TEST_CASE={case}", "run"],
            cwd=ROOT, capture_output=True, text=True)
        assert result.returncode and "Lab 9 TEST_CASE" in result.stderr, (
            f"Expected make to reject TEST_CASE={case!r}\n"
            + result.stdout + result.stderr
        )
    print("PASS invalid TEST_CASE values rejected", flush=True)


def build(directory, cpus, disk):
    directory.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        ["make", "-j4", "PLATFORM=qemu", "LAB9=1", "TEST_CASE=0", "N_BUFFER=128",
         f"CPUS={cpus}", f"BUILD={directory.relative_to(ROOT)}", f"DISKIMG={disk}", "build", "disk"],
        cwd=ROOT, capture_output=True, text=True)
    (directory / "build.log").write_text(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return directory / "kernel.elf"


def boot(elf, cpus, disk, label):
    machine = Machine(elf, cpus, elf.parent / f"{label}.log", [
        "-global", "virtio-mmio.force-legacy=false",
        "-drive", f"file={disk},if=none,format=raw,id=labdisk",
        "-device", "virtio-blk-device,drive=labdisk,bus=virtio-mmio-bus.0",
    ])
    try:
        def wait_for(marker):
            text = machine.until(lambda s: marker in s or "LAB9 FAIL" in s or "USER TRAP" in s,
                                 timeout=90)
            assert marker in text and "LAB9 FAIL" not in text and "USER TRAP" not in text, text
            return text

        wait_for("INPUT: ")
        machine.send(b"mistake\x15")
        wait_for("mistake" + "\b \b" * 7)
        machine.send(b"lab9-oX\x7fk\r")
        for i, question in enumerate(QUESTIONS, 1):
            wait_for(f"Q{i}: ")
            machine.send(question + b"\r")
        text = wait_for("LAB9 PASS\n")
        for i in range(1, 5):
            assert f"LAB9 test_{i} PASS\n" in text, text
        assert len(re.findall(r"^hart \d+: trap entry ready", text, re.M)) == cpus, text
        for output in (
            "arg 3 = 333\n", "OUTPUT: lab9-ok\n", "ERROR: lab9-ok\n",
            "read data = 498:ABCDEFGHIJKLMNOPQRST 499:ABCDEFGHIJKLMNOPQRST \n",
            "\n/new_workdir/2025_12_22/19:00\n", "read data = hello world!\n",
            "nlink = 2, size = 12", "0 " * 32 + "\n", "A1: Hi, I am gpt0!\n",
            "name is test_4.", "free pages in kernel space", "A4: Thanks for your kind words!\n",
        ):
            assert output in text, (output, text)
        return text
    finally:
        machine.close()


def read_bitmaps(disk):
    with disk.open("rb") as image:
        fs = struct.unpack("<12I", image.read(48))
        bitmaps = []
        for first, count in ((fs[4], fs[5]), (fs[8], fs[9])):
            image.seek(first * fs[1])
            bitmaps.append(image.read(count * fs[1]))
        return tuple(bitmaps)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 2])
    args = parser.parse_args()
    if any(not 1 <= cpus <= 8 for cpus in args.cpus):
        parser.error("CPU count must be between 1 and 8")
    check_test_case_selection()
    with tempfile.TemporaryDirectory(prefix="lab9-") as temp:
        for cpus in args.cpus:
            disk = pathlib.Path(temp) / f"cpu-{cpus}.img"
            elf = build(AUDIT / f"cpu-{cpus}", cpus, disk)
            boot(elf, cpus, disk, "boot")
            print(f"PASS {cpus} hart(s): all four Lab 9 programs", flush=True)
        before = read_bitmaps(disk)
        assert "ABC.txt persisted\n" in boot(elf, cpus, disk, "reboot")
        assert before == read_bitmaps(disk), "reboot changed allocated inode or data block counts"
        print("PASS persisted file data, devices, and allocation bitmaps across reboot", flush=True)


if __name__ == "__main__":
    main()
