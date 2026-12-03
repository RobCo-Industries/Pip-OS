"""The hang rule: [watchdog] hang_ms of PIPOS.CFG.

A ROM that makes no system call for hang_ms restarts the device with
ev=hang as the last line. A tape that makes none ends with
holo_kill reason=hang, and holo_launch returns -PIP_ETIMEDOUT. Calls,
the idle main loop, the boot and a long tape load are not hangs.
Every card uses 5000 ms, the smallest the settings allow.
"""

import re
import struct
import time

from pipos_helpers import (TIMEOUT, booted, config, make_card, no_exception, one,
                           pipos_markers, reseal, rom_one, wait_markers)

ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
HOLO = "PIPBOY/HOLO/"
HANG_MS = 5000
HOLO_SLOT = 0x00400000  # kernel/holo.h PIPOS_HOLO_SIZE
ETIMEDOUT = 42          # sdk/include/pipos/abi.h PIP_ETIMEDOUT
HANG_LINE = re.compile(r"@RC stage=pipos ev=hang what=(\w+) ms=(\d+)\n")


def cfg(hang_ms=HANG_MS, delay=0):
    return config(delay=delay, beep="no", extra=f"[watchdog]\nhang_ms = {hang_ms}\n")


def boots(vm):
    return vm.serial.count("ev=boot ")


RESET_LINE = re.compile(r"@RC stage=pipos ev=boot [^\n]*\n\r?@RC stage=pipos ev=reset rsts=0x[0-9a-f]{8}\r?\n")


def test_every_boot_prints_the_reset_status(board, kernel_image, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {CFG: cfg()})
    with booted(kernel_image, board, sd=sd) as vm:
        serial = vm.serial
    assert RESET_LINE.search(serial), serial
    assert serial.count("ev=reset ") == boots(vm) == 1, serial


def test_spinning_rom_restarts(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("spin"), CFG: cfg()})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=spinning", timeout=TIMEOUT, line=True)
        vm.wait_for(HANG_LINE, timeout=TIMEOUT)
        vm.wait_for(re.compile(r"ev=hang .*\n(?:.*\n)*?\n?@RC stage=pipos ev=boot "),
                    timeout=TIMEOUT)
        serial = vm.serial
    what, ms = HANG_LINE.search(serial).groups()
    assert what == "rom", serial
    assert HANG_MS <= int(ms) <= HANG_MS + 100, serial
    first = serial.index("ev=boot ")
    hang = serial.index("ev=hang ")
    second = serial.index("ev=boot ", hang)
    assert first < hang < second, serial
    assert "ev=reboot" not in serial[first:second], serial
    # ev=hang is the last line the kernel printed before the restart.
    assert not re.search(r"@RC stage=pipos ev=(?!hang)", serial[hang:second]), serial


def test_spinning_tape_ends(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("holo_hang"), CFG: cfg(),
                                         HOLO + "BUSY.HTP": test_holo("busy")})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("tape: busy", timeout=TIMEOUT, line=True)
        vm.wait_for("ev=hang_tape", timeout=TIMEOUT)
        reply = vm.script("state", timeout=TIMEOUT)
        assert reply.status == "ok", reply
        assert "holo=0" in reply.lines[0], reply
        kill = one(vm, "holo_kill")
        res = rom_one(vm, "hang_tape")
        assert boots(vm) == 1, vm.serial
        assert not pipos_markers(vm, "hang")
        no_exception(vm)
    assert kill["reason"] == "hang"
    assert int(res["rc"]) == -ETIMEDOUT
    assert int(res["last"]) == -ETIMEDOUT


def test_rom_making_calls_is_not_a_hang(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("sleep"), CFG: cfg()})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sleeping", timeout=TIMEOUT, line=True)
        time.sleep(3 * HANG_MS / 1000)
        assert vm.script("state", timeout=TIMEOUT).status == "ok"
        assert not pipos_markers(vm, "hang"), vm.serial
        assert boots(vm) == 1, vm.serial


def test_idle_kernel_is_not_a_hang(board, kernel_image, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {CFG: cfg()})
    with booted(kernel_image, board, sd=sd) as vm:
        assert one(vm, "ready")["rom"] == "0"
        time.sleep(3 * HANG_MS / 1000)
        assert vm.script("state", timeout=TIMEOUT).status == "ok"
        assert not pipos_markers(vm, "hang"), vm.serial
        assert boots(vm) == 1, vm.serial


def test_hang_ms_zero_turns_it_off(board, kernel_image, test_rom, tmp_path, need_mtools):
    """The old default limit was 10000 ms: the ROM spins three times that."""
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("spin"), CFG: cfg(hang_ms=0)})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=spinning", timeout=TIMEOUT, line=True)
        time.sleep(30)
        assert not pipos_markers(vm, "hang"), vm.serial
        assert boots(vm) == 1, vm.serial
    assert one(vm, "config")["hang_ms"] == "0"


def test_slow_boot_is_not_judged(board, kernel_image, test_rom, tmp_path, need_mtools):
    """No test hook slows the ROM load itself. Slow boot lines stand in:
    the boot screen takes well over hang_ms before the ROM starts."""
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("sleep"), CFG: cfg(delay=500)})
    start = time.monotonic()
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        assert time.monotonic() - start > HANG_MS / 1000, vm.serial
        vm.wait_for("ev=sleeping", timeout=TIMEOUT, line=True)
        assert not pipos_markers(vm, "hang"), vm.serial
        assert boots(vm) == 1, vm.serial


def largest_tape(tape):
    """The tape padded to the whole 4 MiB slot, its sizes set, resealed."""
    data = bytearray(tape).ljust(HOLO_SLOT, b"\0")
    struct.pack_into("<II", data, 0x34, HOLO_SLOT, HOLO_SLOT)
    return reseal(data)


def test_largest_tape_loads(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("holo_hang"), CFG: cfg(),
                                         HOLO + "BUSY.HTP": largest_tape(test_holo("busy"))})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("tape: busy", timeout=TIMEOUT, line=True)
        wait_markers(vm, "holo_kill", reason="hang")
        vm.wait_for("ev=hang_tape", timeout=TIMEOUT)
        assert boots(vm) == 1, vm.serial
        assert not pipos_markers(vm, "hang"), vm.serial


# [watchdog] hardware. QEMU's bcm2835_powermgt restarts the machine at the
# moment the watchdog is started and never counts down. So with
# hardware = on QEMU shows a restart at the arming, then the same again,
# for ever. The tests below stop at the second boot. That restart is the
# QEMU gap, not the wanted behaviour on a board: a board counts 16 s and
# only a stopped tick lets it expire. See docs/HARDWARE_VALIDATION.md.
SECOND_BOOT = re.compile(r"ev=boot (?:.*\n)+?\n?@RC stage=pipos ev=boot ")
# Every line the kernel prints from boot up to the ROM's start, in order.
BOOT_TO_JUMP = ["boot", "reset", "mmu", "heap", "tick", "input", "card", "mount", "config",
                "syscalls", "load", "rom", "rng", "jump"]


def hw_cfg(hardware):
    return config(beep="no", extra=f"[watchdog]\nhardware = {hardware}\n")


def test_hardware_watchdog_off_by_default(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("sleep"), CFG: config(beep="no")})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sleeping", timeout=TIMEOUT, line=True)
        time.sleep(20)
        assert vm.script("state", timeout=TIMEOUT).status == "ok"
        assert boots(vm) == 1, vm.serial
    assert one(vm, "config")["hardware"] == "off"


def test_qemu_gap_hardware_on_restarts_at_the_rom_start(board, kernel_image, test_rom, tmp_path,
                                                         need_mtools):
    """QEMU gap: the arming itself restarts QEMU. A board would run on."""
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("sleep"), CFG: hw_cfg("on")})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for(SECOND_BOOT, timeout=TIMEOUT)
        serial = vm.serial
    first = serial.index("ev=boot ")
    jump = serial.index("ev=jump", first)
    second = serial.index("ev=boot ", first + 1)
    assert first < jump < second, serial
    assert "ev=ready" not in serial[first:second], serial


def test_qemu_gap_hardware_on_restarts_at_the_idle_loop(board, kernel_image, tmp_path,
                                                         need_mtools):
    """QEMU gap: with no ROM the arming is at the idle loop, and restarts QEMU."""
    sd = make_card(tmp_path / "sd.img", {CFG: hw_cfg("on")})
    with booted(kernel_image, board, sd=sd) as vm:
        vm.wait_for(SECOND_BOOT, timeout=TIMEOUT)
        serial = vm.serial
    first = serial.index("ev=boot ")
    ready = serial.index("ev=ready rom=0", first)
    second = serial.index("ev=boot ", first + 1)
    assert first < ready < second, serial


def test_hardware_on_does_not_reset_the_boot(board, kernel_image, test_rom, tmp_path, need_mtools):
    """Every boot line up to the arming comes before the restart QEMU makes."""
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("sleep"), CFG: hw_cfg("on")})
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for(SECOND_BOOT, timeout=TIMEOUT)
        serial = vm.serial
    first = serial.index("ev=boot ")
    second = serial.index("ev=boot ", first + 1)
    events = re.findall(r"@RC stage=pipos ev=(\w+)", serial[max(0, first - 20):second])
    at = 0
    for name in BOOT_TO_JUMP:
        assert name in events[at:], (name, events)
        at = events.index(name, at) + 1
    assert "hardware=on" in serial[first:second], serial
