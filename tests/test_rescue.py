"""The rescue start: the push of the list knob held at power-on, and a
missing or damaged ROM.

A test holds the push from the first instruction the way
test_input_gpio.py does: qtest drives every input line high before the
guest starts, except the push, which QEMU then reads low. The kernel's
stuck-line guard needs one dial line high to keep the GPIO backend on.
The test lets go through qtest and chooses a row with the script
channel's dial and key commands, which reach the kernel as the knob's
own events do.

What it does not show: a real contact. The hardware checklist has a row
for the push held on a board.
"""

import time

import pytest
from harness.pigpio import PiGpio

from panelsends import Sends
from pipos_helpers import (TIMEOUT, booted, config, corrupt, dump, light, make_card, make_rom,
                           no_exception, one, pipos_markers, power, rom_one, screenshot, script,
                           wait_markers)
from test_tft import panel_view, rgb565, tft_build, wait_until  # noqa: F401

ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
SET = "PIPBOY/PIPOS.SET"
PUSH_PIN = 16
DIAL_PINS = [23, 24, 17, 27, 5, 6, 22, 26]
ALL_PINS = [PUSH_PIN] + DIAL_PINS
NAMES = {"dial_push": PUSH_PIN}
ROWS = ["START", "START WITH DEFAULTS", "RESTART"]
START_DEFAULTS = 1


def evs(vm):
    return [m["ev"] for m in pipos_markers(vm)]


def card(tmp_path, rom, extra=b"", files=None):
    f = {CFG: config() + extra}
    if rom is not None:
        f[ROM] = rom
    f.update(files or {})
    return make_card(tmp_path / "sd.img", f)


def held(kernel_image, board, sd):
    """Boots with the push held from power-on and waits for the rescue line."""
    return booted(kernel_image, board, sd=sd, wait=None, qtest=True, gpio_high=DIAL_PINS)


def wait_rescue(vm):
    vm.wait_for("ev=rescue", timeout=TIMEOUT, line=True)


def rows(vm):
    """The rows of the screen, each as (marked, label)."""
    out = []
    for line in dump(vm):
        text = line.rstrip()
        for label in ROWS:
            if text in ("> " + label, "  " + label):
                out.append((text.startswith(">"), label))
    return out


def wait_rows(vm, want):
    deadline = time.monotonic() + TIMEOUT
    while rows(vm) != want:
        assert time.monotonic() < deadline, (rows(vm), want, dump(vm))
        time.sleep(0.05)


def let_go(vm, board):
    """Releases the push on its pin and waits for the kernel's release marker."""
    PiGpio(vm, board, names=NAMES).release("dial_push")
    wait_markers(vm, "key", code="dial_push", value="0", src="gpio")
    wait_rows(vm, [(i == 0, r) for i, r in enumerate(ROWS)])


def choose(vm, row):
    """Moves the mark to row, an index, and pushes."""
    if row:
        script(vm, f"dial {row}")
        wait_rows(vm, [(i == row, r) for i, r in enumerate(ROWS)])
    script(vm, "key dial_push")


def test_push_held_opens_the_screen(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("start_flags"))
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        assert one(vm, "rescue")["why"] == "control", vm.serial
        wait_rows(vm, [(True, "START"), (False, "START WITH DEFAULTS"), (False, "RESTART")])
        screen = [line.rstrip() for line in dump(vm)]
        assert "PIP-OS RESCUE START" in screen, screen
        assert "OPENED BY: PUSH HELD AT POWER-ON" in screen, screen
        assert "PIPOS.CFG: READ" in screen, screen
        assert "STORED LEVELS: NONE" in screen, screen
        assert "RELEASE THE PUSH, THEN CHOOSE" in screen, screen
        at = screen.index("ROM(1): VALID")
        assert screen[at + 1] == "  START_FLAGS 1.0.0", screen
        # The card was mounted and PIPOS.CFG read; the ROM is not loaded yet.
        seen = evs(vm)
        assert "config" in seen and "card" in seen, vm.serial
        for ev in ("load", "rom", "error", "jump", "ready"):
            assert ev not in seen, vm.serial
        # A push still down from power-on chooses nothing.
        script(vm, "key dial_push 1")
        time.sleep(0.3)
        assert "reboot" not in evs(vm) and "load" not in evs(vm), vm.serial
        no_exception(vm)


BLACK = [(640 * 480, (0, 0, 0))]


def wait_black(vm, tmp_path, black):
    deadline = time.monotonic() + TIMEOUT
    while (screenshot(vm, tmp_path).getcolors() == BLACK) != black:
        assert time.monotonic() < deadline, ("black" if black else "lit", dump(vm))
        time.sleep(0.05)


def test_screen_off_hides_a_redraw(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A turn with the screen off moves the mark but draws nothing until it is on."""
    sd = card(tmp_path, test_rom("start_flags"))
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        wait_rows(vm, [(i == 0, r) for i, r in enumerate(ROWS)])
        wait_black(vm, tmp_path, False)
        power(vm)
        wait_black(vm, tmp_path, True)
        script(vm, "dial 1")
        wait_markers(vm, "key", type="dial", value="1")
        time.sleep(0.3)
        assert screenshot(vm, tmp_path).getcolors() == BLACK, dump(vm)
        power(vm)
        wait_black(vm, tmp_path, False)
        wait_rows(vm, [(i == 1, r) for i, r in enumerate(ROWS)])
        no_exception(vm)


def panel_cfg(delay):
    return config(beep="no", extra=f"[display]\nbackend = both\nchar_delay_ms = {delay}\n"
                                   "[audio]\nsystem_sound = no\n")


def panel_sends(vm):
    # A script round trip first: the send markers come on the other port.
    script(vm, "screen")
    return len(Sends(vm.markers()).sends())


@pytest.mark.parametrize("delay", [0, 1], ids=["typing_off", "typing_on"])
@pytest.mark.parametrize("state", ["light", "off"])
def test_start_keeps_the_screen_state_on_the_panel(board, tft_build, test_rom, tmp_path,
                                                   need_mtools, state, delay):
    """Start in the light or with the screen off: the panel gets no frame until the
    screen is on again, then it shows the boot text. Typing on adds the scroll."""
    image, model = tft_build
    sd = card(tmp_path, test_rom("start_flags"), files={CFG: panel_cfg(delay)})
    with held(image, board, sd) as vm:
        wait_rescue(vm)
        let_go(vm, board)
        (light if state == "light" else power)(vm)
        wait_markers(vm, "control", what="screen", value=state)
        n = panel_sends(vm)
        choose(vm, 0)
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        assert panel_sends(vm) == n, Sends(vm.markers()).sends()[n:]
        if state == "light":
            assert all(px == 0xFFFF for row in panel_view(vm, model) for px in row)
            assert screenshot(vm, tmp_path).getcolors() == [(640 * 480, (0xFF, 0xFF, 0xFF))]
        else:
            assert screenshot(vm, tmp_path).getcolors() == BLACK
        assert script(vm, "screen on").lines == ["state=on"]
        wait_until(lambda: panel_sends(vm) > n, vm)
        rows_ = [r.rstrip() for r in dump(vm)]
        assert "PIP-OS READY" in rows_, rows_
        # The panel model shows the boot text, read back from the bytes sent.
        view = panel_view(vm, model)
        fg = rgb565(0x33, 0xE0, 0x66)
        assert len({y // 16 for y in range(len(view)) if fg in view[y]}) >= 5
        assert len(screenshot(vm, tmp_path).getcolors(640 * 480)) > 1
        no_exception(vm)


def test_script_key_before_the_check_is_not_a_release(board, kernel_image, test_rom, tmp_path,
                                                      need_mtools):
    """Only the pin decides: a script click of the push before the check counts for nothing."""
    sd = card(tmp_path, test_rom("start_flags"))
    with held(kernel_image, board, sd) as vm:
        vm.wait_for("ev=input", timeout=TIMEOUT, line=True)
        script(vm, "key dial_push")
        wait_rescue(vm)
        assert one(vm, "rescue")["why"] == "control", vm.serial
        seen = evs(vm)
        assert "key" in seen and seen.index("key") < seen.index("rescue"), vm.serial
        no_exception(vm)


def test_script_release_does_not_arm_the_rows(board, kernel_image, test_rom, tmp_path,
                                              need_mtools):
    """With the pin still held, script clicks of the push choose no row."""
    sd = card(tmp_path, test_rom("start_flags"))
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        assert one(vm, "rescue")["why"] == "control", vm.serial
        wait_rows(vm, [(True, "START"), (False, "START WITH DEFAULTS"), (False, "RESTART")])
        script(vm, "key dial_push")
        script(vm, "key dial_push")
        time.sleep(0.5)
        seen = evs(vm)
        assert "jump" not in seen and "reboot" not in seen and "load" not in seen, vm.serial
        assert rows(vm)[0] == (True, "START"), dump(vm)
        let_go(vm, board)
        choose(vm, 0)
        vm.wait_for("ev=jump", timeout=TIMEOUT, line=True)
        no_exception(vm)


def test_push_released_early_boots_as_usual(board, kernel_image, test_rom, tmp_path,
                                            need_mtools):
    sd = card(tmp_path, test_rom("start_flags"))
    with booted(kernel_image, board, sd=sd, wait=None, qtest=True, gpio_high=DIAL_PINS) as vm:
        # Let go at the input line: the guard or the card mount is still to come.
        vm.wait_for("ev=input", timeout=TIMEOUT, line=True)
        PiGpio(vm, board, names=NAMES).release("dial_push")
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
    assert "rescue" not in evs(vm), vm.serial
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


def test_nothing_held_boots_as_before(board, kernel_image, test_rom, tmp_path, need_mtools):
    """The order of a normal boot, with no rescue line. No time is asserted."""
    sd = card(tmp_path, test_rom("start_flags"))
    with booted(kernel_image, board, sd=sd, qtest=True, gpio_high=ALL_PINS) as vm:
        pass
    seen = evs(vm)
    assert "rescue" not in seen, vm.serial
    order = [ev for ev in seen if ev in ("input", "config", "holo", "load", "rom", "rng",
                                         "jump", "rom_exit", "ready")]
    assert order == ["input", "config", "holo", "load", "rom", "rng", "jump", "rom_exit",
                     "ready"], vm.serial
    assert int(rom_one(vm, "start")["start_flags"], 16) == 0, vm.serial


def test_restart(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("start_flags"))
    before = sd.read_bytes()
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        let_go(vm, board)
        choose(vm, 2)
        vm.wait_for("ev=reboot source=rescue", timeout=TIMEOUT, line=True)
        wait_markers(vm, "boot", count=2)
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
    reboot = [m for m in pipos_markers(vm, "reboot")]
    assert reboot == [{"stage": "pipos", "ev": "reboot", "source": "rescue"}], vm.serial
    seen = evs(vm)
    assert seen.index("reboot") < len(seen) - 1 - seen[::-1].index("boot"), vm.serial
    assert "load" not in seen[:seen.index("reboot")], vm.serial
    assert sd.read_bytes() == before


def test_hang_rule_leaves_the_screen_open(board, kernel_image, test_rom, tmp_path,
                                          need_mtools):
    sd = card(tmp_path, test_rom("start_flags"), extra=b"[watchdog]\nhang_ms = 5000\n")
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        time.sleep(8)
        assert rows(vm)[0] == (True, "START"), dump(vm)
        seen = evs(vm)
        assert "hang" not in seen and "reboot" not in seen, vm.serial
        assert seen.count("boot") == 1, vm.serial
        no_exception(vm)


# kernel/levels.c, the built-in levels; config() sets volume = 100.
BUILTIN = {"master": 100, "radio": 30, "sfx": 100, "recordings": 80, "games": 50}
STORED = {"master": 80, "radio": 45, "sfx": 40, "recordings": 60, "games": 55}
STORED_TEXT = b"[audio]\nvolume = 80\nradio = 45\nsfx = 40\nrecordings = 60\ngames = 55\n"


def started(vm):
    m = rom_one(vm, "start")
    assert m["rc"] == "0", vm.serial
    return int(m["start_flags"], 16), {k: int(m[k]) for k in BUILTIN}


def after(seen, ev):
    return seen[len(seen) - seen[::-1].index(ev):]


def test_start(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("start_flags"), files={SET: STORED_TEXT})
    before = sd.read_bytes()
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        let_go(vm, board)
        choose(vm, 0)
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
        no_exception(vm)
    flags, levels = started(vm)
    assert flags == 0, vm.serial
    assert levels == STORED, vm.serial
    # The lines after the screen are those of a normal boot.
    order = [ev for ev in after(evs(vm), "rescue")
             if ev in ("holo", "load", "rom", "rng", "jump", "rom_exit", "ready")]
    assert order == ["holo", "load", "rom", "rng", "jump", "rom_exit", "ready"], vm.serial
    assert one(vm, "rom_exit")["status"] == "0", vm.serial
    assert "reboot" not in evs(vm), vm.serial
    assert sd.read_bytes() == before


def test_start_with_defaults(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("start_flags"), files={SET: STORED_TEXT})
    before = sd.read_bytes()
    with held(kernel_image, board, sd) as vm:
        wait_rescue(vm)
        wait_rows(vm, [(i == 0, r) for i, r in enumerate(ROWS)])
        assert "STORED LEVELS: READ" in [line.rstrip() for line in dump(vm)], dump(vm)
        let_go(vm, board)
        choose(vm, 1)
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
        no_exception(vm)
    flags, levels = started(vm)
    assert flags == START_DEFAULTS, vm.serial
    assert levels == BUILTIN, vm.serial
    order = [ev for ev in after(evs(vm), "rescue")
             if ev in ("holo", "load", "rom", "rng", "jump", "rom_exit", "ready")]
    assert order == ["holo", "load", "rom", "rng", "jump", "rom_exit", "ready"], vm.serial
    # The stored levels file is not touched, nor anything else on the card.
    assert sd.read_bytes() == before


def bad_rom_boot(vm, why_line):
    """The lines of today, then the screen with Restart only, then Restart."""
    seen = evs(vm)
    order = [ev for ev in seen if ev in ("error", "rom", "rescue", "ready")]
    assert order == ["error", "rom", "rescue", "ready"], vm.serial
    assert one(vm, "rescue")["why"] == "rom", vm.serial
    assert one(vm, "ready")["rom"] == "0", vm.serial
    wait_rows(vm, [(True, "RESTART")])
    screen = [line.rstrip() for line in dump(vm)]
    assert "OPENED BY: ROM NOT USABLE" in screen, screen
    assert why_line in screen, screen
    script(vm, "key dial_push")
    vm.wait_for("ev=reboot source=rescue", timeout=TIMEOUT, line=True)
    wait_markers(vm, "boot", count=2)


def test_no_rom_opens_the_screen(board, kernel_image, tmp_path, need_mtools):
    sd = card(tmp_path, None)
    before = sd.read_bytes()
    with booted(kernel_image, board, sd=sd) as vm:
        bad_rom_boot(vm, "ROM(1): MISSING")
        no_exception(vm)
    assert sd.read_bytes() == before


def test_damaged_rom_opens_the_screen(board, kernel_image, tmp_path, need_mtools):
    sd = card(tmp_path, corrupt(make_rom()))
    before = sd.read_bytes()
    with booted(kernel_image, board, sd=sd) as vm:
        bad_rom_boot(vm, "ROM(1): PRESENT, NOT VALID")
        no_exception(vm)
    assert sd.read_bytes() == before


def test_tap_before_the_rom_screen_chooses_nothing(board, kernel_image, tmp_path, need_mtools):
    """A tap of the push on its pin during the boot text is not a choice on the screen."""
    sd = card(tmp_path, None, files={CFG: config(delay=200)})
    with booted(kernel_image, board, sd=sd, wait=None, qtest=True, gpio_high=ALL_PINS) as vm:
        vm.wait_for("ev=holo", timeout=TIMEOUT, line=True)
        PiGpio(vm, board, names=NAMES).tap("dial_push", 0.1)
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
        assert one(vm, "rescue")["why"] == "rom", vm.serial
        wait_rows(vm, [(True, "RESTART")])
        time.sleep(3)
        seen = evs(vm)
        # The tap reached the kernel, and chose nothing.
        assert "key" in seen, vm.serial
        assert "reboot" not in seen and seen.count("boot") == 1, vm.serial
        assert rows(vm) == [(True, "RESTART")], dump(vm)
        script(vm, "key dial_push")
        vm.wait_for("ev=reboot source=rescue", timeout=TIMEOUT, line=True)
        no_exception(vm)


def test_script_key_down_leaves_the_rom_screen_armed(board, kernel_image, tmp_path,
                                                     need_mtools):
    """Only the pin decides: a script key held down when the screen opens keeps no row unarmed."""
    sd = card(tmp_path, None)
    with booted(kernel_image, board, sd=sd, wait=None, qtest=True, gpio_high=ALL_PINS) as vm:
        vm.wait_for("ev=input", timeout=TIMEOUT, line=True)
        script(vm, "key dial_push 1")
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
        assert one(vm, "rescue")["why"] == "rom", vm.serial
        seen = evs(vm)
        assert "key" in seen and seen.index("key") < seen.index("rescue"), vm.serial
        wait_rows(vm, [(True, "RESTART")])
        screen = [line.rstrip() for line in dump(vm)]
        assert "TURN TO MOVE, PUSH TO CHOOSE" in screen, screen
        assert "RELEASE THE PUSH, THEN CHOOSE" not in screen, screen
        script(vm, "key dial_push 0")
        script(vm, "key dial_push 1")
        vm.wait_for("ev=reboot source=rescue", timeout=TIMEOUT, line=True)
        no_exception(vm)


def test_turn_before_the_screen_moves_no_mark(board, kernel_image, test_rom, tmp_path,
                                              need_mtools):
    """A turn of the list knob queued before the screen opens leaves the mark on row one."""
    sd = card(tmp_path, test_rom("start_flags"))
    with held(kernel_image, board, sd) as vm:
        vm.wait_for("ev=input", timeout=TIMEOUT, line=True)
        script(vm, "dial 2")
        wait_rescue(vm)
        assert one(vm, "rescue")["why"] == "control", vm.serial
        time.sleep(0.5)
        assert rows(vm) == [(i == 0, r) for i, r in enumerate(ROWS)], dump(vm)
        no_exception(vm)


def test_held_push_and_bad_rom_open_with_rom(board, kernel_image, tmp_path, need_mtools):
    sd = card(tmp_path, corrupt(make_rom()))
    with held(kernel_image, board, sd) as vm:
        vm.wait_for("ev=ready", timeout=TIMEOUT, line=True)
        assert one(vm, "rescue")["why"] == "rom", vm.serial
        # The lines of one ROM check, then the screen. No marker counts reads.
        order = [ev for ev in evs(vm) if ev in ("load", "error", "rom", "rescue", "ready")]
        assert order == ["error", "rom", "rescue", "ready"], vm.serial
        wait_rows(vm, [(True, "RESTART")])
        # The push from power-on chooses nothing until it was released once.
        script(vm, "key dial_push 1")
        time.sleep(0.3)
        assert "reboot" not in evs(vm), vm.serial
        no_exception(vm)
