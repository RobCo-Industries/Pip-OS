"""A long hold of the power button: [input] power_restart_ms of PIPOS.CFG.

At power_hold_ms the kernel prints ev=halt and draws the halt screen, but
the processor does not stop yet. A button still down at power_restart_ms,
counted from the press, restarts the device with ev=reboot source=hold as
the last line. A button released before it stops the processor for good.
The cards use the shortest times the settings allow.
"""

import re
import time

from pipos_helpers import (SCHEME_BG, TIMEOUT, booted, config, make_card, pipos_markers,
                           screenshot, script)

from harness.boot import QemuError

ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
HOLD_MS = 1000
RESTART_MS = 3000
HALT = "@RC stage=pipos ev=halt\n"
REBOOT = "@RC stage=pipos ev=reboot source=hold\n"


def hold_card(tmp_path, rom, restart_ms=RESTART_MS, extra=""):
    cfg = config(beep="no", extra=f"[input]\npower_hold_ms = {HOLD_MS}\n"
                                  f"power_restart_ms = {restart_ms}\n{extra}")
    return make_card(tmp_path / "sd.img", {ROM: rom, CFG: cfg})


def boots(vm):
    return vm.serial.count("@RC stage=pipos ev=boot ")


def start(vm):
    vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)


def test_held_past_the_restart_time_restarts(board, kernel_image, test_rom, tmp_path,
                                              need_mtools):
    sd = hold_card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        t0 = time.monotonic()
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        vm.wait_for(REBOOT, timeout=TIMEOUT)
        took = time.monotonic() - t0
        vm.wait_for(re.compile(r"ev=reboot source=hold\n(?:.*\n)*?@RC stage=pipos ev=boot "),
                    timeout=TIMEOUT)
        serial = vm.serial
    print(f"key power 1 to ev=reboot: {took * 1000:.0f} ms")
    halt = serial.index(HALT)
    reboot = serial.index(REBOOT)
    second = serial.index("@RC stage=pipos ev=boot ", reboot)
    assert serial.index("@RC stage=pipos ev=control what=halt\n") < halt < reboot < second
    # ev=reboot is the kernel's last line before the restart.
    assert not re.search(r"@RC stage=pipos ev=", serial[reboot + len(REBOOT):second]), serial
    assert took >= (RESTART_MS - 200) / 1000, took


def test_released_before_the_restart_time_stops(board, kernel_image, test_rom, tmp_path,
                                                need_mtools):
    sd = hold_card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        # The wait still reads the script channel, so the release reaches it.
        script(vm, "key power 0")
        time.sleep((RESTART_MS + 2000) / 1000)
        try:
            reply = vm.script("state", timeout=3)
        except QemuError:
            reply = None
        assert reply is None, reply
        serial = vm.serial
    assert "ev=reboot" not in serial, serial
    assert boots(vm) == 1, serial
    assert len(pipos_markers(vm, "halt")) == 1, serial


def test_restart_off_never_restarts(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = hold_card(tmp_path, test_rom("system_events"), restart_ms=0)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        # Past the built-in restart time: the button stays down all along.
        time.sleep(11)
        serial = vm.serial
    assert "ev=reboot" not in serial, serial
    assert boots(vm) == 1, serial


def test_halt_screen_shows_during_the_wait(board, kernel_image, test_rom, tmp_path,
                                           need_mtools):
    sd = hold_card(tmp_path, test_rom("system_events"), restart_ms=8000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        time.sleep(1)
        img = screenshot(vm, tmp_path)
        assert "ev=reboot" not in vm.serial, vm.serial
    # The console with the halt line shows over the ROM's frame.
    assert img.getpixel((639, 479)) == SCHEME_BG["green"], img.getpixel((639, 479))
    assert len(img.getcolors(640 * 480)) > 1


def test_screen_command_refused_during_the_wait(board, kernel_image, test_rom, tmp_path,
                                               need_mtools):
    """After ev=halt only the button acts: screen off is refused."""
    sd = hold_card(tmp_path, test_rom("system_events"), restart_ms=8000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        reply = vm.script("screen off", timeout=3)
        time.sleep(1)
        img = screenshot(vm, tmp_path)
        assert "ev=reboot" not in vm.serial, vm.serial
    assert reply.status == "err halted", reply.status
    assert img.getpixel((639, 479)) == SCHEME_BG["green"], img.getpixel((639, 479))
    assert len(img.getcolors(640 * 480)) > 1


def test_panic_command_refused_during_the_wait(board, kernel_image, test_rom, tmp_path,
                                              need_mtools):
    """A command with a marker of its own prints nothing after ev=halt."""
    sd = hold_card(tmp_path, test_rom("system_events"), restart_ms=8000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        reply = vm.script("panic during-wait", timeout=3)
        time.sleep(1)
        # The release still reaches the wait: the processor stops.
        script(vm, "key power 0")
        time.sleep(1)
        serial = vm.serial
    assert reply.status == "err halted", reply.status
    assert "ev=panic" not in serial[serial.index(HALT):], serial
    assert "ev=reboot" not in serial, serial


def test_power_call_halt_does_not_wait(board, kernel_image, test_rom, tmp_path, need_mtools):
    """power with op 1 and a restart time in use: it stops at once, as before."""
    sd = hold_card(tmp_path, test_rom("time_halt"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for(HALT, timeout=TIMEOUT)
        try:
            reply = vm.script("state", timeout=3)
        except QemuError:
            reply = None
        assert reply is None, reply
        time.sleep(1)
        serial = vm.serial
    assert "ev=reboot" not in serial, serial
    assert "ev=control what=halt" not in serial, serial
    assert boots(vm) == 1, serial


def test_no_hang_during_the_wait(board, kernel_image, test_rom, tmp_path, need_mtools):
    """hang_ms 5000 is below the 6500 ms between the halt and the restart."""
    sd = hold_card(tmp_path, test_rom("system_events"), restart_ms=7500,
                   extra="[watchdog]\nhang_ms = 5000\n")
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.wait_for(HALT, timeout=TIMEOUT)
        vm.wait_for(REBOOT, timeout=TIMEOUT)
        serial = vm.serial
    assert "ev=hang" not in serial, serial
    assert serial.index(HALT) < serial.index(REBOOT), serial
