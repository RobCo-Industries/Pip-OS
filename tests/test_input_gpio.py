"""The four encoders and the list push, driven through injected pin levels.

Each test drives all nine input lines high before the boot unless it says
otherwise, so the library's stuck-line guard keeps the GPIO backend on.
A turn goes one Gray state at a time through qtest, with a tap of the
push as witness. The test holds each line until the ROM prints the event
or the kernel prints its ev=key marker, so a slow host only makes the
test slower. A switch line on the script channel ends the ROM.

What it does not show: QEMU has no pulls, no edges and no contact bounce,
and a qtest write is far slower than a real knob turned fast. Real
contacts stay on the hardware checklist.
"""

import time

from harness.pigpio import CW, PiGpio

from pipos_helpers import (TIMEOUT, booted, make_card, no_exception, one, pipos_markers,
                           rom_markers, rom_one)

ROM = "PIPBOY/ROM1.ROM"
# kernel/robco_config.h: the default pins, BCM numbers, all active low.
PUSH_PIN = 16
# Library dial index: (A, B). 0 to 2 are the dials of the ABI, 3 the volume wheel.
DIALS = {0: (23, 24), 1: (17, 27), 2: (5, 6), 3: (22, 26)}
ALL_PINS = [PUSH_PIN] + [pin for pair in DIALS.values() for pin in pair]
NAMES = {"dial_push": PUSH_PIN}
VOLUME = 3
EV_BUTTON, EV_DIAL, EV_SYSTEM = 1, 2, 5
SYSEV_MASTER = 1
VOLUME_STEP = 5     # PIP_VOLUME_STEP: these cards set no volume_step
PUSH = 0    # PIP_BTN_PUSH
DETENT_DEG = 15
READS = ("buttons", "list", "sub", "tune")


def events(vm):
    return [tuple(int(m[k]) for k in ("type", "code", "value") + READS)
            for m in rom_markers(vm, "event")]


def masters(vm):
    """The value of each kernel marker ev=control what=master."""
    return [int(m["value"]) for m in pipos_markers(vm, "control") if m.get("what") == "master"]


def keys(vm):
    return [(m["type"], m["code"], m["value"], m["src"]) for m in pipos_markers(vm, "key")]


class Run:
    """Drives the lines and keeps the events the ROM must have printed so far."""

    def __init__(self, vm, io):
        self.vm, self.io, self.want = vm, io, []
        self.pos = [0, 0, 0]  # degrees of each dial of the ABI
        self.master = 100     # these cards set no volume
        self.masters = []     # the master after each detent of the volume wheel
        self.keys = []      # (type, code, value, src) of each ev=key marker wanted

    def key_marker(self, kind, code, value, src="gpio"):
        """Waits for the kernel's next ev=key marker. Every one so far must be the wanted one."""
        self.keys.append((kind, code, str(value), src))
        deadline = time.monotonic() + TIMEOUT
        while len(pipos_markers(self.vm, "key")) < len(self.keys):
            assert time.monotonic() < deadline, (self.keys[-1], self.vm.serial)
            time.sleep(0.005)
        assert keys(self.vm) == self.keys, self.vm.serial

    def event(self, kind, code, value, buttons):
        """Waits for the ROM's next event. Every event so far must be the wanted one."""
        self.want.append((kind, code, value, buttons) + tuple(p % 360 for p in self.pos))
        deadline = time.monotonic() + TIMEOUT
        while len(events(self.vm)) < len(self.want):
            assert time.monotonic() < deadline, (self.want[-1], self.vm.serial)
            time.sleep(0.005)
        assert events(self.vm) == self.want, self.vm.serial

    def tap(self):
        """Holds the push until the ROM read the press, then until it read the release."""
        self.io.press("dial_push")
        self.event(EV_BUTTON, PUSH, 1, 1)
        self.key_marker("key", "dial_push", 1)
        self.io.release("dial_push")
        self.event(EV_BUTTON, PUSH, 0, 0)
        self.key_marker("key", "dial_push", 0)

    def turn(self, dial, detents):
        """Turns one encoder from rest, one Gray state at a time.

        A state gives no event of its own. The library samples every line
        in the same tick callback, and a press needs two samples, so a tap
        after the write proves the state was sampled. The rest state ends
        a detent: the kernel's dial marker is the proof, and for a dial of
        the ABI also the ROM's event.
        """
        pin_a, pin_b = DIALS[dial]
        step = 1 if detents > 0 else -1
        pos = 0
        for _ in range(4 * abs(detents)):
            pos = (pos + step) % 4
            self.io.set(pin_a, CW[pos][0])
            self.io.set(pin_b, CW[pos][1])
            if pos:
                self.tap()
                continue
            if dial != VOLUME:
                self.pos[dial] += step * DETENT_DEG
                self.event(EV_DIAL, dial, step, 0)
            else:
                self.master = min(100, max(0, self.master + step * VOLUME_STEP))
                self.masters.append(self.master)
                self.event(EV_SYSTEM, SYSEV_MASTER, self.master, 0)
            self.key_marker("dial", str(dial), step)


def end_rom(vm, run):
    reply = vm.script("switch 0 0", timeout=TIMEOUT)
    assert reply.status == "ok", reply
    run.key_marker("switch", "0", 0, src="script")
    vm.wait_for("ev=ready", timeout=TIMEOUT)


def test_four_encoders_and_the_push(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("input_gpio")})
    with booted(kernel_image, board, sd=sd, wait="jump", qtest=True, gpio_high=ALL_PINS) as vm:
        vm.wait_for("ev=gpio_ready", timeout=TIMEOUT, line=True)
        ready = rom_one(vm, "gpio_ready")
        assert [ready[k] for k in READS] == ["0"] * 4, ready
        run = Run(vm, PiGpio(vm, board, names=NAMES))
        run.tap()
        for dial in DIALS:
            run.turn(dial, 2)
            run.turn(dial, -3)    # through 0 to 345 degrees
        end_rom(vm, run)
        no_exception(vm)
    assert one(vm, "rom_exit")["status"] == "0", vm.serial
    started = one(vm, "input")
    assert (started["gpio"], started["dials"]) == ("0", "4"), vm.serial
    assert keys(vm) == run.keys, vm.serial
    # The wait for the input guard before the first ROM prints nothing: with
    # nothing held, the boot markers up to the jump keep their order.
    boot = [m["ev"] for m in pipos_markers(vm)]
    jump = boot.index("jump")
    assert [ev for ev in boot[:jump] if ev in ("input", "load", "rom", "rng")] == \
        ["input", "load", "rom", "rng"], vm.serial
    assert "key" not in boot[:jump], vm.serial
    # Each dial of the ABI moved to 345 degrees, and the volume wheel moved none of them.
    assert run.pos == [-DETENT_DEG] * 3, run.pos
    assert [e for e in events(vm) if e[0] == EV_DIAL and e[1] == VOLUME] == [], vm.serial
    # The volume wheel moved the master: 100 and 100 at the limit, then 95, 90 and 85.
    assert run.masters == [100, 100, 95, 90, 85], run.masters
    assert masters(vm) == run.masters, vm.serial


def test_other_pins_are_no_buttons(board, kernel_image, test_rom, tmp_path, need_mtools):
    """GPIO 5 was a button. It is now the A line of the tuner, and half a state gives nothing."""
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("input_gpio")})
    with booted(kernel_image, board, sd=sd, wait="jump", qtest=True, gpio_high=ALL_PINS) as vm:
        vm.wait_for("ev=gpio_ready", timeout=TIMEOUT, line=True)
        io = PiGpio(vm, board, names=NAMES)
        run = Run(vm, io)
        io.set(5, 0)
        time.sleep(0.1)
        io.set(5, 1)
        run.tap()   # the witness: the line was sampled low and high again
        end_rom(vm, run)
        no_exception(vm)
    assert one(vm, "rom_exit")["status"] == "0", vm.serial
    assert keys(vm) == run.keys, vm.serial
    assert [m for m in pipos_markers(vm, "key")
            if m["type"] == "key" and m["code"] != "dial_push"] == [], vm.serial


def test_push_held_at_power_on(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A push down at the ROM start is dead for the ROM, and the turns still pass.

    The push held at power-on opens the rescue screen. The test lets go,
    then presses again to choose Start, the first row, and keeps the push
    down: the ROM starts with it held. So the push cannot be the witness
    of a turn on the pins. The test lets go before that turn, as the library's own test of a
    push held at start does, so no step depends on the speed of the host.
    What it does not show: an encoder counted on its pins while the push
    pin is still low. The library samples every line in one tick callback,
    and that part is the library's. The host test dial_passes and the
    script turn here show the kernel's part.
    """
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("input_gpio")})
    lines = [pin for pin in ALL_PINS if pin != PUSH_PIN]
    with booted(kernel_image, board, sd=sd, wait=None, qtest=True, gpio_high=lines) as vm:
        vm.wait_for("ev=rescue why=control", timeout=TIMEOUT, line=True)
        io = PiGpio(vm, board, names=NAMES)
        run = Run(vm, io)
        run.key_marker("key", "dial_push", 1)
        io.release("dial_push")
        run.key_marker("key", "dial_push", 0)
        io.press("dial_push")
        run.key_marker("key", "dial_push", 1)
        vm.wait_for("ev=gpio_ready", timeout=TIMEOUT, line=True)
        ready = rom_one(vm, "gpio_ready")
        assert [ready[k] for k in READS] == ["1", "0", "0", "0"], vm.serial
        assert vm.script("dial 1", timeout=TIMEOUT).status == "ok"
        run.key_marker("dial", "0", 1, src="script")
        run.pos[0] += DETENT_DEG
        run.event(EV_DIAL, 0, 1, 1)
        io.release("dial_push")
        run.key_marker("key", "dial_push", 0)
        run.turn(0, 1)
        end_rom(vm, run)
        no_exception(vm)
    assert one(vm, "input")["gpio"] == "0", vm.serial
    assert one(vm, "rom_exit")["status"] == "0", vm.serial
    assert keys(vm) == run.keys, vm.serial
