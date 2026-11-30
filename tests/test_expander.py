"""The mode selector and the two buttons on the control expander.

The expander is QEMU's pca9554 model on I2C bus 1 at 0x20, added with
device_args() of harness.pigpiox, and its lines are driven through qtest.
Lines 0 to 4 are the five positions of the mode selector, line 5 the
flashlight and line 6 the power button. A line reads 0 while its contact
is closed. The ROM system_events prints every event with read_mode right
after it, and a turn of 4 on the list dial prints its state line:
hw_flags and read_mode.

A test that needs a lost chip uses the test build (-DPIPOS_XPAD_TEST):
QEMU's model always answers, so the script command `xpad detach` makes
the reads fail and `xpad attach` makes them work again.

What this cannot check: a real chip, its wiring and its timing. Nothing
here ran on hardware.
"""

import os
import time

import pytest

from pipos_helpers import (TIMEOUT, booted, config, make_card, mode, no_exception, one, pipos_markers,
                           power, rom_markers, script, turn, wait_markers)

from harness.pigpiox import PiGpiox, device_args

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
LINES = [0, 1, 2, 3, 4]
NAMES = {"light": 5, "power": 6}
ENODEV = -41
HW_CONTROLS = 0x20
EV_MODE, EV_SYSTEM = 4, 5
OFF, ON, LIGHT = 0, 1, 2
STATE = 4   # the list dial value that prints the ROM's state line
# Five failed reads make the chip lost; three reads give a new position.
SETTLE_S = 0.2


@pytest.fixture(scope="session")
def xpad_build(request, robco_build, kernel_image):
    """The test build of the kernel with the xpad command, next to --build-dir."""
    build = os.path.join(ROOT, request.config.getoption("--build-dir"))
    return robco_build(ROOT, target="kernel",
                       flags=(f"BUILD={build}/xpadtest", "EXTRA_CFLAGS=-DPIPOS_XPAD_TEST"),
                       image=os.path.join(build, "xpadtest", "pipos.img"))


def card(tmp_path, test_rom, hold_ms=None):
    extra = "" if hold_ms is None else f"[input]\npower_hold_ms = {hold_ms}\n"
    files = {ROM: test_rom("system_events"), CFG: config(volume=80, beep="no", extra=extra)}
    return make_card(tmp_path / "sd.img", files)


def run(image, board, sd, device=True, pre=None):
    kw = {"extra_args": device_args()} if device else {}
    if pre is not None:
        kw["pre_start"] = lambda q: pre(PiGpiox(q, names=NAMES))
    return booted(image, board, sd=sd, wait="jump", qtest=True, **kw)


def wait_rom(vm, ev, count=1, timeout=TIMEOUT):
    deadline = time.monotonic() + timeout
    while len(rom_markers(vm, ev)) < count:
        assert time.monotonic() < deadline, f"wanted {count} testrom ev={ev}\n{vm.serial}"
        time.sleep(0.02)
    return rom_markers(vm, ev)


def events(vm, kind=None):
    """(type, code, value) of each event the ROM printed, of `kind` if given."""
    out = [tuple(int(m[k]) for k in ("type", "code", "value")) for m in rom_markers(vm, "event")]
    return [e for e in out if kind is None or e[0] == kind]


def wait_event(vm, ev, timeout=TIMEOUT):
    deadline = time.monotonic() + timeout
    while ev not in events(vm):
        assert time.monotonic() < deadline, f"wanted event {ev}\n{vm.serial}"
        time.sleep(0.02)


def ready(vm):
    return wait_rom(vm, "sys_ready")[0]


def state(vm):
    """Turns the list dial to the state command and returns the new state line."""
    n = len(rom_markers(vm, "state"))
    turn(vm, STATE)
    return wait_rom(vm, "state", n + 1)[n]


def expander(vm):
    m = one(vm, "input")
    return m.get("expander"), m.get("addr"), m.get("mode")


def halted(vm):
    return pipos_markers(vm, "halt") or [m for m in pipos_markers(vm, "control")
                                         if m.get("what") == "halt"]


def test_no_expander(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom), device=False) as vm:
        r = ready(vm)
        assert expander(vm) == ("absent", "0x20", "none"), vm.serial
        assert int(r["hw"]) & HW_CONTROLS == 0, vm.serial
        assert int(r["mode"]) == ENODEV, vm.serial
        mode(vm, 2)
        wait_event(vm, (EV_MODE, 0, 2))
        assert events(vm, EV_MODE) == [(EV_MODE, 0, 2)], vm.serial
        assert rom_markers(vm, "event")[-1]["mode"] == "2", vm.serial
        no_exception(vm)


def test_expander_without_a_position(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom),
             pre=lambda io: io.select(LINES, None)) as vm:
        r = ready(vm)
        assert expander(vm) == ("ok", "0x20", "none"), vm.serial
        assert int(r["hw"]) & HW_CONTROLS, vm.serial
        assert int(r["mode"]) == ENODEV, vm.serial
        PiGpiox(vm, names=NAMES).select(LINES, 3)
        wait_event(vm, (EV_MODE, 0, 3))
        assert events(vm, EV_MODE) == [(EV_MODE, 0, 3)], vm.serial
        no_exception(vm)


def test_position_at_power_on(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom),
             pre=lambda io: io.select(LINES, 4)) as vm:
        r = ready(vm)
        assert expander(vm) == ("ok", "0x20", "4"), vm.serial
        assert r["mode"] == "4", vm.serial
        time.sleep(0.3)
        assert state(vm)["mode"] == "4", vm.serial
        marks = [m for m in pipos_markers(vm)
                 if m.get("ev") == "input" or (m.get("ev") == "control" and m.get("what") == "mode")]
        assert [(m["ev"], m.get("value")) for m in marks] == [("control", "4"), ("input", None)], \
            vm.serial
        assert events(vm, EV_MODE) == [], vm.serial
        no_exception(vm)


def test_selector_moves(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom),
             pre=lambda io: io.select(LINES, 0)) as vm:
        ready(vm)
        io = PiGpiox(vm, names=NAMES)
        io.select(LINES, 1)
        wait_event(vm, (EV_MODE, 0, 1))
        time.sleep(SETTLE_S)
        assert state(vm)["mode"] == "1", vm.serial
        io.select(LINES, None)
        time.sleep(SETTLE_S)
        assert state(vm)["mode"] == "1", vm.serial
        io.set(1, 0)
        io.set(2, 0)
        time.sleep(SETTLE_S)
        assert state(vm)["mode"] == "1", vm.serial
        io.select(LINES, 1)
        time.sleep(SETTLE_S)
        assert state(vm)["mode"] == "1", vm.serial
        io.select(LINES, 0)
        wait_event(vm, (EV_MODE, 0, 0))
        time.sleep(SETTLE_S)
        assert events(vm, EV_MODE) == [(EV_MODE, 0, 1), (EV_MODE, 0, 0)], vm.serial
        no_exception(vm)


def test_console_position_stays(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom),
             pre=lambda io: io.select(LINES, 1)) as vm:
        ready(vm)
        vm.send("4")
        wait_event(vm, (EV_MODE, 0, 3))
        time.sleep(0.3)
        assert state(vm)["mode"] == "3", vm.serial
        PiGpiox(vm, names=NAMES).select(LINES, 2)
        wait_event(vm, (EV_MODE, 0, 2))
        assert events(vm, EV_MODE) == [(EV_MODE, 0, 3), (EV_MODE, 0, 2)], vm.serial
        no_exception(vm)


def test_buttons_on_the_expander(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom)) as vm:
        ready(vm)
        io = PiGpiox(vm, names=NAMES)
        for name, want in (("light", LIGHT), ("light", ON), ("power", OFF)):
            n = len(events(vm, EV_SYSTEM))
            io.tap(name, 0.1)
            deadline = time.monotonic() + TIMEOUT
            while len(events(vm, EV_SYSTEM)) <= n:
                assert time.monotonic() < deadline, f"no screen event for {name}\n{vm.serial}"
                time.sleep(0.02)
            assert events(vm, EV_SYSTEM)[n:] == [(EV_SYSTEM, 0, want)], vm.serial
            time.sleep(SETTLE_S)
        screen = [m for m in rom_markers(vm, "event") if m["type"] == str(EV_SYSTEM)]
        assert [m["buttons"] for m in screen] == ["0", "0", "0"], vm.serial
        no_exception(vm)


def test_power_hold_on_the_expander(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom, hold_ms=1000)) as vm:
        ready(vm)
        PiGpiox(vm, names=NAMES).press("power")
        wait_markers(vm, "halt")


def test_script_power_while_the_expander_holds(board, kernel_image, test_rom, tmp_path,
                                               need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom, hold_ms=10000)) as vm:
        ready(vm)
        io = PiGpiox(vm, names=NAMES)
        io.press("power")
        wait_markers(vm, "key", type="key", src="gpiox", code="power", value="1")
        power(vm)
        time.sleep(0.3)
        assert events(vm, EV_SYSTEM) == [], vm.serial
        io.release("power")
        wait_event(vm, (EV_SYSTEM, 0, OFF))
        time.sleep(SETTLE_S)
        assert events(vm, EV_SYSTEM) == [(EV_SYSTEM, 0, OFF)], vm.serial
        no_exception(vm)


def test_button_low_at_power_on(board, kernel_image, test_rom, tmp_path, need_mtools):
    with run(kernel_image, board, card(tmp_path, test_rom, hold_ms=1000),
             pre=lambda io: io.press("power")) as vm:
        ready(vm)
        time.sleep(3)
        assert not halted(vm), vm.serial
        assert events(vm) == [], vm.serial
        io = PiGpiox(vm, names=NAMES)
        io.release("power")
        time.sleep(SETTLE_S)
        io.tap("power", 0.1)
        wait_event(vm, (EV_SYSTEM, 0, OFF))
        time.sleep(SETTLE_S)
        assert events(vm, EV_SYSTEM) == [(EV_SYSTEM, 0, OFF)], vm.serial
        assert not halted(vm), vm.serial
        no_exception(vm)


def xpad(vm, word):
    reply = script(vm, f"xpad {word}")
    assert reply.lines == ["rc=0"], reply


def test_expander_lost_and_back(board, xpad_build, test_rom, tmp_path, need_mtools):
    with run(xpad_build, board, card(tmp_path, test_rom, hold_ms=3000),
             pre=lambda io: io.select(LINES, 2)) as vm:
        ready(vm)
        io = PiGpiox(vm, names=NAMES)
        io.press("power")
        pressed = time.monotonic()
        wait_markers(vm, "key", type="key", src="gpiox", code="power", value="1")
        time.sleep(max(0.0, pressed + 0.2 - time.monotonic()))
        t = time.monotonic()
        xpad(vm, "detach")
        lost = wait_markers(vm, "expander", status="lost")
        print(f"detach to lost: {time.monotonic() - t:.3f} s")
        assert lost[0]["lost"] == "1", vm.serial
        line = state(vm)
        assert line["mode"] == "2", vm.serial
        assert int(line["hw"]) & HW_CONTROLS, vm.serial
        io.release("power")
        time.sleep(max(0.0, pressed + 4.0 - time.monotonic()))
        t = time.monotonic()
        xpad(vm, "attach")
        wait_markers(vm, "expander", status="active")
        print(f"attach to active: {time.monotonic() - t:.3f} s")
        assert events(vm, EV_SYSTEM) == [], vm.serial
        assert not halted(vm), vm.serial
        io.select(LINES, 3)
        wait_event(vm, (EV_MODE, 0, 3))
        io.tap("light", 0.1)
        wait_event(vm, (EV_SYSTEM, 0, LIGHT))
        assert events(vm, EV_SYSTEM) == [(EV_SYSTEM, 0, LIGHT)], vm.serial
        assert events(vm, EV_MODE) == [(EV_MODE, 0, 3)], vm.serial
        no_exception(vm)
