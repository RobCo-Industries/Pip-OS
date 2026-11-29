"""The GPIO buttons and the dial, driven through injected pin levels.

The test drives all nine input lines high before the boot, so the
library's stuck-line guard keeps the GPIO backend on. Then it presses and
releases each of the six old buttons, which reach no image under ABI 2.0:
it waits for the kernel's ev=key markers of each. It turns the dial one
Gray state at a time through qtest, with a tap of the push as witness. It
holds each line until the ROM prints the event, so a slow host only makes
the test slower. A switch line on the script channel ends the ROM. The
kernel's own ev=key markers must show every one of these inputs.

What it does not show: QEMU has no pulls, no edges and no contact bounce,
and the test drives every line high before the boot. Real contacts stay on
the hardware checklist.
"""

import time

from harness.pigpio import CW, PiGpio

from pipos_helpers import (TIMEOUT, booted, make_card, no_exception, one, pipos_markers,
                           rom_markers, rom_one)

ROM = "PIPBOY/ROM1.ROM"
# kernel/robco_config.h: the default pins, BCM numbers, all active low.
PINS = {"up": 5, "down": 6, "left": 17, "right": 22, "select": 26, "back": 27,
        "dial_push": 16}
DIAL_A, DIAL_B = 23, 24
# The six buttons of the board that reach no image.
OLD_BUTTONS = ("up", "down", "left", "right", "select", "back")
EV_BUTTON, EV_DIAL = 1, 2
PUSH = 0    # PIP_BTN_PUSH
DETENT_DEG = 15
# The button whose press event proves two samples: see Run.turn().
WITNESS = "dial_push"


def events(vm):
    return [tuple(int(m[k]) for k in ("type", "code", "value", "buttons", "dial"))
            for m in rom_markers(vm, "event")]


class Run:
    """Drives the lines and keeps the events the ROM must have printed so far."""

    def __init__(self, vm, io):
        self.vm, self.io, self.want, self.dial = vm, io, [], 0
        self.keys = []      # (type, code, value, src) of each ev=key marker wanted

    def key_marker(self, kind, code, value, src="gpio"):
        """Waits for the kernel's next ev=key marker. Every one so far must be the wanted one."""
        self.keys.append((kind, code, str(value), src))
        deadline = time.monotonic() + TIMEOUT
        while len(pipos_markers(self.vm, "key")) < len(self.keys):
            assert time.monotonic() < deadline, (self.keys[-1], self.vm.serial)
            time.sleep(0.005)
        got = [(m["type"], m["code"], m["value"], m["src"])
               for m in pipos_markers(self.vm, "key")]
        assert got == self.keys, self.vm.serial

    def event(self, kind, code, value, buttons):
        """Waits for the ROM's next event. Every event so far must be the wanted one."""
        self.want.append((kind, code, value, buttons, self.dial % 360))
        deadline = time.monotonic() + TIMEOUT
        while len(events(self.vm)) < len(self.want):
            assert time.monotonic() < deadline, (self.want[-1], self.vm.serial)
            time.sleep(0.005)
        assert events(self.vm) == self.want, self.vm.serial

    def tap(self, name):
        """Holds the line until the ROM read the press, then until it read the release.

        The push reaches the ROM. The six other buttons do not: the test
        waits for the kernel's markers of them instead.
        """
        self.io.press(name)
        if name == "dial_push":
            self.event(EV_BUTTON, PUSH, 1, 1)
        self.key_marker("key", name, 1)
        self.io.release(name)
        if name == "dial_push":
            self.event(EV_BUTTON, PUSH, 0, 0)
        self.key_marker("key", name, 0)

    def turn(self, detents):
        """Turns the dial from rest, one Gray state at a time.

        A state gives no event of its own. The kernel samples the buttons
        and the dial in the same tick callback, and a press needs two
        samples, so a tap after the write proves the state was sampled. The
        rest state ends a detent: its dial event is the proof.
        """
        step = 1 if detents > 0 else -1
        pos = 0
        for _ in range(4 * abs(detents)):
            pos = (pos + step) % 4
            self.io.set(DIAL_A, CW[pos][0])
            self.io.set(DIAL_B, CW[pos][1])
            if pos:
                self.tap(WITNESS)
            else:
                self.dial += step * DETENT_DEG
                self.event(EV_DIAL, 0, step, 0)
                self.key_marker("dial", "0", step)


def test_gpio_buttons_and_dial(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("input_gpio")})
    lines = list(PINS.values()) + [DIAL_A, DIAL_B]
    with booted(kernel_image, board, sd=sd, wait="jump", qtest=True, gpio_high=lines) as vm:
        vm.wait_for("ev=gpio_ready", timeout=TIMEOUT, line=True)
        ready = rom_one(vm, "gpio_ready")
        assert (ready["buttons"], ready["dial"]) == ("0", "0"), ready
        run = Run(vm, PiGpio(vm, board, names=PINS))
        for name in OLD_BUTTONS:
            run.tap(name)
        run.turn(2)
        run.turn(-3)    # through 0 to 345 degrees
        reply = vm.script("switch 0 0", timeout=TIMEOUT)
        assert reply.status == "ok", reply
        run.key_marker("switch", "0", 0, src="script")
        vm.wait_for("ev=ready", timeout=TIMEOUT)
        keys = pipos_markers(vm, "key")
        no_exception(vm)
    assert one(vm, "rom_exit")["status"] == "0", vm.serial
    # The kernel's own markers: the six buttons, the push and the dial from
    # the GPIO backend, then the one switch line from the script channel.
    assert [(m["type"], m["code"], m["value"], m["src"]) for m in keys] == run.keys, vm.serial
    assert [e for e in events(vm) if e[0] == EV_BUTTON and e[1] != PUSH] == [], vm.serial
