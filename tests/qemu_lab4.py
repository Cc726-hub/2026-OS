#!/usr/bin/env python3
"""Boot real U-mode code; verify syscalls, trap restoration and MMU isolation."""
import argparse
import json
import pathlib
import re
import subprocess

from qemu_lab3 import Machine

ROOT = pathlib.Path(__file__).resolve().parents[1]
AUDIT = ROOT / "build" / "lab4-tests"


def build(directory, cpus, testing=False, case=0):
    directory.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        ["make", "-j4", f"BUILD={directory}", f"CPUS={cpus}",
         "LAB2_TEST=0", "LAB3_TEST=0", f"LAB4_TEST={int(testing)}",
         "LAB6=0", f"TEST_CASE={case}"], cwd=ROOT, capture_output=True, text=True)
    (directory / f"build-{case}.log").write_text(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return directory / "kernel.elf"


def echo(machine):
    def received(marker):
        text = machine.data[marker:].decode(errors="replace").replace("\r", "")
        # Whole diagnostic lines can interrupt character-by-character echo.
        return re.sub(r"timer: ticks=\d+ \(~\d+ s\)\n|LAB4 user external PASS\n", "", text)

    for payload in (b"Lab4_echo_0123", b"second_irq_AB", b"third_irq_XY"):
        for offset in range(0, len(payload), 8):
            part = payload[offset:offset + 8]
            marker = len(machine.data)
            machine.send(part)
            machine.until(lambda s: part.decode() in received(marker))
        machine.send(b"\r")


def run(cpus, testing):
    directory = AUDIT / f"{'context' if testing else 'normal'}-{cpus}"
    machine = Machine(build(directory, cpus, testing), cpus, directory / "boot.log")
    try:
        text = machine.until(lambda s: s.count("proczero: hello world!\n") >= 2 and
                             len(re.findall(r"^hart \d+: trap entry ready", s, re.M)) == cpus)
        assert text.count("proczero: pid=0 ") == 1, text
        ids = re.findall(r"^hart (\d+): trap entry ready", text, re.M)
        assert sorted(map(int, ids)) == list(range(cpus)), text
        boot = re.search(r"OpenSBI boot hart (\d+),", text)[1]
        owner = re.search(r"proczero: pid=0 hart=(\d+)", text)[1]
        assert owner == boot, text
        if testing:
            text = machine.until(lambda s: "LAB4 TEST PASS" in s)
            for marker in ("LAB4 mappings PASS", "LAB4 ecall frame PASS",
                           "LAB4 user registers PASS", "LAB4 user timer PASS count=5"):
                assert marker in text, text
        else:
            # The default image runs the Lab 5 demo before settling in U-mode.
            machine.until(lambda s: "LAB5 user PASS\n" in s)
        echo(machine)
        if testing and cpus == 1:
            machine.until(lambda s: "LAB4 user external PASS\n" in s)
        text = machine.until(lambda s: "timer: ticks=20 (~2 s)\n" in s)
        assert text.count("proczero: hello world!\n") == 2, text
        assert "PANIC" not in text and "USER TRAP" not in text, text
        image_size = (directory / "user" / "init.bin").stat().st_size
        assert 0 < image_size <= 4096
        return {"test": "context_and_abi" if testing else "boot_syscalls_uart_timer",
                "cpus": cpus, "boot_hart": int(boot), "image_bytes": image_size,
                "passed": True}
    finally:
        machine.close()


def fault(case, cause, address):
    directory = AUDIT / f"fault-{case}"
    machine = Machine(build(directory, 1, True, case), 1, directory / "boot.log")
    try:
        fault = f"USER TRAP pid=0 hart=0 scause={cause} "
        text = machine.until(lambda s: fault in s and "timer: ticks=20 (~2 s)\n" in s)
        assert text.count("USER TRAP ") == 1, text
        assert "proczero: hello world!" not in text and "PANIC" not in text, text
        echo(machine)
        if address is not None:
            assert f"stval=0x{address:016x}" in text, text
        return {"test": "user_fault", "case": case, "cause": cause, "passed": True}
    finally:
        machine.close()


def oversized():
    directory = AUDIT / "oversized"
    directory.mkdir(parents=True, exist_ok=True)
    source = directory / "oversized.c"
    source.write_text("char large_bss[4096]; void _start(void) { for (;;) {} }\n")
    result = subprocess.run(
        ["riscv64-linux-gnu-gcc", "-march=rv64gc", "-mabi=lp64d",
         "-nostdlib", "-static", "-fno-pie", "-no-pie",
         "-Wl,--build-id=none,-T,user/arch/riscv64/user.ld", str(source),
         "-o", str(directory / "oversized.elf")],
        cwd=ROOT, capture_output=True, text=True)
    (directory / "build.log").write_text(result.stdout + result.stderr)
    assert result.returncode != 0 and "initcode exceeds one page" in result.stderr
    return {"test": "oversized_user_bss_rejected", "passed": True}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cpus", type=int, nargs="+", default=[1, 2, 4, 8])
    options = parser.parse_args()
    if any(cpu < 1 or cpu > 8 for cpu in options.cpus):
        parser.error("CPU counts must be between 1 and 8")
    results = []
    for cpus in options.cpus:
        for testing in (False, True):
            result = run(cpus, testing)
            results.append(result)
            print(f"PASS {result['test']}: {cpus} hart(s), boot={result['boot_hart']}", flush=True)
    for case, cause, address in ((1, 15, 0), (2, 15, 0x80200000),
                                 (3, 13, (1 << 38) - 4096),
                                 (4, 13, (1 << 38) - 8192),
                                 (5, 15, (1 << 38) - 16384),
                                 (6, 12, (1 << 38) - 12288),
                                 (7, 2, None), (8, 2, None), (9, 15, 0x1000)):
        results.append(fault(case, cause, address))
        print(f"PASS user fault {case}: scause={cause}", flush=True)
    results.append(oversized())
    print("PASS oversized user image rejected by linker", flush=True)
    (AUDIT / "results.json").write_text(json.dumps(results, indent=2))
    print(f"All {len(results)} Lab 4 checks passed. Logs: {AUDIT}", flush=True)


if __name__ == "__main__":
    main()
