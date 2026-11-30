"""The three screen states, off, on and light, set by the screen command.

The light is a white screen. No control sets it yet: only the screen
maintenance command of the script channel does. power with op 2 and 3
ends it. tests/roms/screen_states.c draws a frame with no pure white
and no pure black, then takes one step at each button press.
"""

import time

from pipos_helpers import (SCHEME_BG, TIMEOUT, assert_rom_checks, booted, click, dump,
                           make_card, no_exception, one, rom_markers, screenshot, turn)

ROM = "PIPBOY/ROM1.ROM"
WHITE = [(640 * 480, (0xFF, 0xFF, 0xFF))]
BLACK = [(640 * 480, (0, 0, 0))]
ORANGE = (0xFF, 0x80, 0x00)
BG = (0x20, 0x30, 0x40)
# tests/roms/screen_power.c faults at this turn of the list knob.
FAULT_TURN = 5


def card(tmp_path, test_rom):
    return make_card(tmp_path / "sd.img", {ROM: test_rom("screen_states")})


def wait_rom(vm, ev, count=1, **fields):
    def seen():
        return [m for m in rom_markers(vm, ev) if all(m.get(k) == v for k, v in fields.items())]

    deadline = time.monotonic() + TIMEOUT
    while len(seen()) < count:
        assert time.monotonic() < deadline, f"wanted testrom ev={ev} {fields}\n{vm.serial}"
        time.sleep(0.05)


def screen(vm, *words):
    """Runs the screen command and returns its state."""
    reply = vm.script(" ".join(("screen",) + words), timeout=TIMEOUT)
    assert reply.status == "ok", reply
    assert len(reply.lines) == 1 and reply.lines[0].startswith("state="), reply
    return reply.lines[0][len("state="):]


def colors(vm, tmp_path):
    return screenshot(vm, tmp_path).getcolors()


def assert_frame(img, drawn, second):
    """The ROM's frame: the first rectangle, the background, and the second one if drawn."""
    assert img.getpixel((100, 100)) == ORANGE
    assert img.getpixel((10, 10)) == drawn.getpixel((10, 10)) == BG
    assert img.getpixel((440, 340)) == (ORANGE if second else BG)


def test_light_hides_the_frame(board, kernel_image, test_rom, tmp_path, need_mtools):
    with booted(kernel_image, board, sd=card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        assert screen(vm) == "on"
        drawn = screenshot(vm, tmp_path)
        assert screen(vm, "light") == "light"
        assert colors(vm, tmp_path) == WHITE
        # The ROM draws and presents in the light: the screen stays white.
        click(vm)
        wait_rom(vm, "step", n="1")
        assert colors(vm, tmp_path) == WHITE
        assert screen(vm, "on") == "on"
        back = screenshot(vm, tmp_path)
        no_exception(vm)
    assert_frame(drawn, drawn, second=False)
    assert_frame(back, drawn, second=True)


def test_power_ends_the_light(board, kernel_image, test_rom, tmp_path, need_mtools):
    with booted(kernel_image, board, sd=card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        drawn = screenshot(vm, tmp_path)
        assert screen(vm, "light") == "light"
        click(vm)
        wait_rom(vm, "step", n="1")
        click(vm)
        wait_rom(vm, "step", n="2")
        assert screen(vm) == "off"
        assert colors(vm, tmp_path) == BLACK
        assert screen(vm, "light") == "light"
        assert colors(vm, tmp_path) == WHITE
        click(vm)
        wait_rom(vm, "step", n="3")
        assert screen(vm) == "on"
        back = screenshot(vm, tmp_path)
        assert_rom_checks(vm, ["present", "off", "on"])
        no_exception(vm)
    assert_frame(back, drawn, second=True)


def test_states_with_no_image(board, kernel_image, tmp_path):
    with booted(kernel_image, board) as vm:
        console = screenshot(vm, tmp_path)
        assert len(console.getcolors(640 * 480)) > 1
        assert screen(vm) == "on"
        assert screen(vm, "light") == "light"
        assert colors(vm, tmp_path) == WHITE
        assert screen(vm, "on") == "on"
        assert screenshot(vm, tmp_path).tobytes() == console.tobytes()
        assert screen(vm, "off") == "off"
        assert colors(vm, tmp_path) == BLACK
        assert screen(vm, "light") == "light"
        assert colors(vm, tmp_path) == WHITE
        assert screen(vm, "off") == "off"
        assert colors(vm, tmp_path) == BLACK
        assert screen(vm, "on") == "on"
        assert screenshot(vm, tmp_path).tobytes() == console.tobytes()
        no_exception(vm)


def test_same_state_twice(board, kernel_image, test_rom, tmp_path, need_mtools):
    with booted(kernel_image, board, sd=card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        drawn = screenshot(vm, tmp_path)
        for _ in range(2):
            assert screen(vm, "light") == "light"
            assert colors(vm, tmp_path) == WHITE
        for _ in range(2):
            assert screen(vm, "on") == "on"
            assert screenshot(vm, tmp_path).tobytes() == drawn.tobytes()
        no_exception(vm)


def test_rom_end_keeps_the_light(board, kernel_image, test_rom, tmp_path, need_mtools):
    """Typing off: the kill writes no text. The light stays after the ROM's end."""
    with booted(kernel_image, board, sd=card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        assert screen(vm, "light") == "light"
        vm.script("kill", timeout=TIMEOUT)
        # The kill takes effect when the ROM's wait returns.
        click(vm)
        vm.wait_for("ev=ready", timeout=TIMEOUT)
        assert colors(vm, tmp_path) == WHITE
        assert screen(vm) == "light"
        assert screen(vm, "on") == "on"
        img = screenshot(vm, tmp_path)
        rows = dump(vm)
        no_exception(vm)
    assert img.getpixel((639, 479)) == SCHEME_BG["green"], img.getpixel((639, 479))
    assert len(img.getcolors(640 * 480)) > 1
    assert any("PIP-OS READY" in r for r in rows), rows


def power_card(tmp_path, test_rom):
    return make_card(tmp_path / "sd.img", {ROM: test_rom("screen_power")})


def fault(vm):
    """tests/roms/screen_power.c faults: the kernel writes the fault line through
    pipos_screen_line(). Typing is off, so no other text follows the ROM."""
    turn(vm, FAULT_TURN)
    vm.wait_for("ev=ready", timeout=TIMEOUT)
    assert one(vm, "rom_kill")["reason"] == "undef", vm.serial


def fault_row(rows):
    return [r for r in rows if r.startswith("ROM(1) ")]


def test_fault_line_waits_for_the_screen(board, kernel_image, test_rom, tmp_path, need_mtools):
    with booted(kernel_image, board, sd=power_card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        turn(vm, 2)
        wait_rom(vm, "power_rc", op="2", rc="0")
        fault(vm)
        assert colors(vm, tmp_path) == BLACK
        assert screen(vm) == "off"
        rows = dump(vm)
        assert fault_row(rows), rows
        assert screen(vm, "on") == "on"
        img = screenshot(vm, tmp_path)
        no_exception(vm)
    assert img.getpixel((639, 479)) == SCHEME_BG["green"], img.getpixel((639, 479))
    assert len(img.getcolors(640 * 480)) > 1


def test_text_under_the_light_stays_hidden(board, kernel_image, test_rom, tmp_path,
                                           need_mtools):
    with booted(kernel_image, board, sd=power_card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        assert screen(vm, "light") == "light"
        fault(vm)
        assert colors(vm, tmp_path) == WHITE
        assert screen(vm) == "light"
        assert fault_row(dump(vm)), vm.serial
        no_exception(vm)


def test_panic_under_the_light(board, kernel_image, tmp_path):
    with booted(kernel_image, board) as vm:
        assert screen(vm, "light") == "light"
        # A panic never answers, so send the line instead of vm.script().
        vm.send("panic TEST\n", port=1)
        vm.wait_for("ev=panic msg=TEST", timeout=TIMEOUT)
        deadline = time.monotonic() + 5
        while True:
            img = screenshot(vm, tmp_path)
            # The panic clears the console, then writes its text: wait for both.
            drawn = (img.getpixel((639, 479)) != (0xFF, 0xFF, 0xFF)
                     and len(img.getcolors(640 * 480)) > 1)
            if drawn or time.monotonic() > deadline:
                break
            time.sleep(0.1)
    assert img.getpixel((639, 479)) == SCHEME_BG["green"], img.getpixel((639, 479))
    # The console background and the panic text.
    assert len(img.getcolors(640 * 480)) > 1, img.getcolors(640 * 480)


def test_bad_words(board, kernel_image, test_rom, tmp_path, need_mtools):
    with booted(kernel_image, board, sd=card(tmp_path, test_rom), wait="jump") as vm:
        wait_rom(vm, "drawn")
        assert screen(vm, "light") == "light"
        for line in ("screen bright", "screen on off"):
            reply = vm.script(line, timeout=TIMEOUT)
            assert reply == ("err bad screen state", []), reply
            assert screen(vm) == "light"
        assert colors(vm, tmp_path) == WHITE
        no_exception(vm)
