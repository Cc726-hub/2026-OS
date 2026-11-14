#!/usr/bin/env python3
"""Boot Lab 6 on QEMU and check the process lifecycle from U-mode."""
import argparse
import pathlib
import re
import subprocess

from qemu_lab3 import Machine

ROOT = pathlib.Path(__file__).resolve().parents[1]
AUDIT = ROOT / "build" / "lab6-tests"


def run(cpus, case=0):
    directory = AUDIT / (f"first-fault-{cpus}" if case else f"processes-{cpus}")
    directory.mkdir(parents=True, exist_ok=True)
    build = subprocess.run(
        ["make", "-j4", "PLATFORM=qemu", "LAB6=1", "LAB6_TEST=1", f"CPUS={cpus}",
         f"TEST_CASE={case}", f"BUILD={directory}"],
        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    (directory / "build.log").write_text(build.stdout)
    if build.returncode:
        raise RuntimeError(build.stdout)

    machine = Machine(directory / "kernel.elf", cpus, directory / "boot.log")
    try:
        end = "LAB6 child survived proczero fault\n" if case else "LAB6 PASS\n"
        text = machine.until(lambda s: end in s or "LAB6 FAIL" in s)
        assert end in text and "LAB6 FAIL" not in text, text
        harts = re.findall(r"hart (\d+): trap entry ready", text)
        assert sorted(map(int, harts)) == list(range(cpus)), text
        output = re.sub(r"hart \d+: [^\n]*\n|timer: ticks=[^\n]*\n", "", text)
        assert "proczero: hello world!\n-42\n" in output, text
        assert [text.count(f"level-{i}!\n") for i in (1, 2, 3)] == [1, 2, 4], text
        for label in ("fork/wait and memory isolation", "sleeplock", "adoption and user fault",
                      "kernel timer preemption", "user timer preemption",
                      "capacity and fork rollback", "resource recovery"):
            assert f"LAB6 {label} PASS\n" in text, text
        assert text.index("Ready to sleep!") < text.index("Ready to exit!") < text.index("Child exit!")
        faults = re.findall(r"^USER TRAP pid=(\d+) .* scause=15 .*stval=0x0+\n", text, re.M)
        assert len(faults) == 1 + case and ("1" in faults) == bool(case), text
        marker = len(machine.data)
        machine.send(b"A")
        machine.until(lambda s: b"A" in machine.data[marker:])
        machine.until(lambda s: b"timer: ticks=" in machine.data[marker:])
        print(f"PASS {cpus} hart(s), " + ("proczero fault and surviving child" if case else
                                         "scheduling, lifecycle, locks and rollback"), flush=True)
    finally:
        machine.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 2])
    options = parser.parse_args()
    for count in options.cpus:
        if not 1 <= count <= 8:
            parser.error("CPU count must be between 1 and 8")
        run(count)
    run(2, case=1)
