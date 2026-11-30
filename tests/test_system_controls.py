"""The system controls: the volume wheel, the flashlight and the power button.

Pip-OS moves the master, changes the screen state or halts, and tells the
image. The ROM system_events presents one frame of a known colour, prints
every event it reads with the master and read_buttons read right after
it, and runs a command for some values of the list dial. Each
card sets the master to 80 and the beep off. A turn of the wheel is one
script line `dial 3 <n>`, through volume(), or a console key: `=` one
detent clockwise, `-` one back. The kernel prints
`ev=control what=master value=<n>` each time it moves the master,
`ev=control what=screen value=<off|on|light>` each time a button changes
the screen state and `ev=control what=halt` before a halt by the power
button. light() and power() send `key light` and `key power`. The console
keys are `l` for the light, `p` for a power click and `P` for a hold.

The tests that send input while nothing polls use console keys: one byte
fits the console FIFO, so one poll reads it. A script line is longer than
the script FIFO, and its end can come after the image started.
"""

import re
import time

from pipos_helpers import (READY, SCHEME_BG, TIMEOUT, booted, config, light, make_card,
                           no_exception, one, pipos_markers, power, rom_markers, rom_one,
                           screenshot, script, turn, volume, wait_markers)

from harness.boot import SCRIPT_PORT, is_script_status, parse_markers

from test_levels import gain, shown
from test_storage import card_read

ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
SET = "PIPBOY/PIPOS.SET"
TAPE = "PIPBOY/HOLO/TAPE.HTP"
EV_DIAL, EV_SYSTEM = 2, 5
SYSEV_SCREEN, SYSEV_MASTER = 0, 1
OFF, ON, LIGHT = 0, 1, 2
# Values of the list dial that the ROM takes as commands.
TONE, SPIN, WHEEL_TAPE, SPIN_TAPE, END = 8, 9, 7, 10, 99
LIGHT_TAPE, POWER_CALL, OFF_TAPE = 5, 6, 12
# The colour of the ROM's frame.
ROM_RGB = (0x20, 0x30, 0x40)


def card(tmp_path, rom, *, tape=None, extra=""):
    files = {CFG: config(volume=80, beep="no", extra=extra)}
    if rom is not None:
        files[ROM] = rom
    if tape is not None:
        files[TAPE] = tape
    return make_card(tmp_path / "sd.img", files)


def events(vm):
    """(type, code, value, master) of each event the ROM printed."""
    return [tuple(int(m[k]) for k in ("type", "code", "value", "master"))
            for m in rom_markers(vm, "event")]


def system(vm):
    return [e for e in events(vm) if e[0] == EV_SYSTEM]


def wait_events(vm, count, kind=EV_SYSTEM):
    """Waits until the ROM printed `count` events of `kind`."""
    deadline = time.monotonic() + TIMEOUT
    while len([e for e in events(vm) if e[0] == kind]) < count:
        assert time.monotonic() < deadline, f"wanted {count} events of type {kind}\n{vm.serial}"
        time.sleep(0.02)


def command(vm, value):
    """Turns the list dial by `value`, a command of the ROM, and waits for its event."""
    before = len([e for e in events(vm) if e[0] == EV_DIAL])
    turn(vm, value)
    wait_events(vm, before + 1, EV_DIAL)


def end_rom(vm):
    turn(vm, END)
    vm.wait_for(READY, timeout=TIMEOUT)
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


def masters(vm):
    """The value of each kernel marker ev=control what=master."""
    return [int(m["value"]) for m in pipos_markers(vm, "control") if m.get("what") == "master"]


def wait_master(vm, value):
    wait_markers(vm, "control", what="master", value=str(value))


def tape_checks(vm):
    return [(m["name"], m["ok"]) for m in vm.markers()
            if m.get("stage") == "testrom" and m.get("ev") == "tcheck"]


def test_wheel_moves_the_master(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        volume(vm, 1)
        wait_events(vm, 1)
        volume(vm, -2)
        wait_events(vm, 2)
        end_rom(vm)
        no_exception(vm)
    assert system(vm) == [(EV_SYSTEM, SYSEV_MASTER, 85, 85),
                          (EV_SYSTEM, SYSEV_MASTER, 75, 75)], vm.serial
    assert masters(vm) == [85, 75], vm.serial
    # The wheel sends no PIP_EV_DIAL: the one dial event is the list dial's END.
    assert [e[:3] for e in events(vm) if e[0] == EV_DIAL] == [(EV_DIAL, 0, END)], vm.serial


def test_wheel_at_the_limits(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        for n, detents in enumerate((10, 1, -30, -1), start=1):
            volume(vm, detents)
            wait_events(vm, n)
        end_rom(vm)
        no_exception(vm)
    assert [e[2:] for e in system(vm)] == [(100, 100), (100, 100), (0, 0), (0, 0)], vm.serial
    assert masters(vm) == [100, 100, 0, 0], vm.serial


def test_wheel_step_from_the_config(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"), extra="[input]\nvolume_step = 7\n")
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        volume(vm, 1)
        wait_events(vm, 1)
        no_exception(vm)
    assert system(vm) == [(EV_SYSTEM, SYSEV_MASTER, 87, 87)], vm.serial


def test_wheel_keys_on_the_console(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        vm.send("=")
        wait_events(vm, 1)
        vm.send("-")
        wait_events(vm, 2)
        no_exception(vm)
    assert [e[2:] for e in system(vm)] == [(85, 85), (80, 80)], vm.serial


def test_wheel_net_count(board, kernel_image, test_rom, tmp_path, need_mtools):
    """Two keys taken in one pass while the ROM spins are a net count of 0."""
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        command(vm, SPIN)
        vm.send("=-")
        vm.wait_for("ev=spun", timeout=TIMEOUT, line=True)
        volume(vm, 1)
        wait_events(vm, 1)
        no_exception(vm)
    assert system(vm) == [(EV_SYSTEM, SYSEV_MASTER, 85, 85)], vm.serial
    assert masters(vm) == [85], vm.serial


def test_wheel_with_no_image(board, kernel_image, tmp_path, need_mtools):
    sd = card(tmp_path, None)
    with booted(kernel_image, board, sd=sd) as vm:
        volume(vm, -2)
        wait_master(vm, 70)
        no_exception(vm)
    assert masters(vm) == [70], vm.serial


def test_wheel_before_the_rom_starts(board, kernel_image, test_rom, tmp_path, need_mtools):
    """Keys sent during the boot text move the master at the ROM's start, with no event."""
    files = {CFG: config(delay=150, volume=80, beep="no"), ROM: test_rom("system_events")}
    sd = make_card(tmp_path / "sd.img", files)
    with booted(kernel_image, board, sd=sd, wait=None) as vm:
        vm.wait_for("ev=input ", timeout=TIMEOUT)
        vm.send("==")
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        end_rom(vm)
        no_exception(vm)
    text = vm.serial
    marker = "@RC stage=pipos ev=control what=master value=90"
    assert marker in text, text
    assert text.index(marker) < text.index("@RC stage=pipos ev=jump "), text
    # The two bytes can reach the kernel in one pass or in two.
    assert masters(vm) in ([90], [85, 90]), text
    assert rom_one(vm, "sys_ready")["master"] == "90", text
    assert [e[:3] for e in events(vm)] == [(EV_DIAL, 0, END)], text


def test_wheel_inside_a_holotape(board, kernel_image, test_rom, test_holo, tmp_path,
                                 need_mtools):
    sd = card(tmp_path, test_rom("system_events"), tape=test_holo("tape"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, WHEEL_TAPE)
        vm.wait_for("ev=tape_wheel", timeout=TIMEOUT, line=True)
        volume(vm, 2)
        vm.wait_for("ev=launched", timeout=TIMEOUT, line=True)
        no_exception(vm)
    assert tape_checks(vm) == [("wh_trim", "1"), ("wh_event", "1"), ("wh_code", "1"),
                               ("wh_value", "1"), ("wh_trim_kept", "1")], vm.serial
    launched = rom_one(vm, "launched")
    assert (launched["rc"], launched["master"], launched["queued"]) == ("0", "90", "0"), vm.serial
    assert masters(vm) == [90], vm.serial
    assert system(vm) == [], vm.serial


def test_wheel_turn_waiting_at_a_tape_end(board, kernel_image, test_rom, test_holo, tmp_path,
                                          need_mtools):
    """A key sent while the tape does no control work moves the master at the hand-back."""
    sd = card(tmp_path, test_rom("system_events"), tape=test_holo("tape"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, SPIN_TAPE)
        vm.wait_for("ev=tape_spin", timeout=TIMEOUT, line=True)
        vm.send("=")
        vm.wait_for("ev=launched", timeout=TIMEOUT, line=True)
        no_exception(vm)
    launched = rom_one(vm, "launched")
    assert (launched["rc"], launched["master"], launched["queued"]) == ("0", "85", "0"), vm.serial
    assert masters(vm) == [85], vm.serial
    assert system(vm) == [], vm.serial


def test_wheel_moves_a_playing_sound(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, TONE)
        wait_markers(vm, "audio", op="tone", hz="440")
        volume(vm, -4)
        wait_events(vm, 1)
        wait_markers(vm, "audio", op="gain")
        end_rom(vm)
        no_exception(vm)
    lines = pipos_markers(vm, "audio")
    start = next(i for i, m in enumerate(lines) if m["op"] == "tone" and m["hz"] == "440")
    assert (lines[start]["vol"], lines[start].get("gain")) == shown(gain(80, 100)), lines
    assert [m["gain"] for m in lines[start + 1:] if m["op"] == "gain"] == \
        [str(gain(60, 100))], lines


def test_wheel_does_not_write_the_card(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        volume(vm, 3)
        wait_events(vm, 1)
        end_rom(vm)
        no_exception(vm)
    assert system(vm) == [(EV_SYSTEM, SYSEV_MASTER, 95, 95)], vm.serial
    assert card_read(sd, SET) is None


# The flashlight and the power button.

def screens(vm):
    """The value of each PIP_SYSEV_SCREEN event the ROM printed."""
    return [e[2] for e in events(vm) if e[:2] == (EV_SYSTEM, SYSEV_SCREEN)]


def screen_marks(vm):
    """The value of each kernel marker ev=control what=screen."""
    return [m["value"] for m in pipos_markers(vm, "control") if m.get("what") == "screen"]


def buttons(vm):
    """read_buttons after each PIP_EV_SYSTEM event the ROM printed."""
    return [m["buttons"] for m in rom_markers(vm, "event") if m["type"] == str(EV_SYSTEM)]


def frame(vm, tmp_path):
    """What the display shows: white, black, the ROM's frame or something else."""
    img = screenshot(vm, tmp_path)
    colors = img.getcolors(640 * 480)
    if colors == [(640 * 480, (0xFF, 0xFF, 0xFF))]:
        return "white"
    if colors == [(640 * 480, (0, 0, 0))]:
        return "black"
    if img.getpixel((320, 240)) == ROM_RGB:
        return "rom"
    return "other"


def wait_frame(vm, tmp_path, want):
    deadline = time.monotonic() + TIMEOUT
    while (got := frame(vm, tmp_path)) != want:
        assert time.monotonic() < deadline, f"wanted a {want} frame, got {got}\n{vm.serial}"
        time.sleep(0.05)


def screen_state(vm):
    reply = vm.script("screen", timeout=TIMEOUT)
    assert reply.status == "ok" and len(reply.lines) == 1, reply
    return reply.lines[0]


def halted(vm):
    return "@RC stage=pipos ev=halt\n" in vm.serial


def start(vm):
    vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)


def hold_card(tmp_path, test_rom, hold_ms, tape=None):
    return card(tmp_path, test_rom("system_events"), tape=tape,
                extra=f"[input]\npower_hold_ms = {hold_ms}\n")


def test_light_toggles(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        wait_frame(vm, tmp_path, "rom")
        light(vm)
        wait_events(vm, 1)
        wait_frame(vm, tmp_path, "white")
        light(vm)
        wait_events(vm, 2)
        wait_frame(vm, tmp_path, "rom")
        end_rom(vm)
        no_exception(vm)
    assert [e[:3] for e in events(vm) if e[0] != EV_DIAL] == \
        [(EV_SYSTEM, SYSEV_SCREEN, LIGHT), (EV_SYSTEM, SYSEV_SCREEN, ON)], vm.serial
    assert screen_marks(vm) == ["light", "on"], vm.serial
    assert buttons(vm) == ["0", "0"], vm.serial


def test_power_click_toggles(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        power(vm)
        wait_events(vm, 1)
        wait_frame(vm, tmp_path, "black")
        power(vm)
        wait_events(vm, 2)
        wait_frame(vm, tmp_path, "rom")
        end_rom(vm)
        no_exception(vm)
    assert [e[:3] for e in system(vm)] == \
        [(EV_SYSTEM, SYSEV_SCREEN, OFF), (EV_SYSTEM, SYSEV_SCREEN, ON)], vm.serial
    assert screen_marks(vm) == ["off", "on"], vm.serial


def test_buttons_walk_the_state_table(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        for n, button in enumerate((light, power, light, light, power, power), start=1):
            button(vm)
            wait_events(vm, n)
        end_rom(vm)
        no_exception(vm)
    print(f"state table: events {screens(vm)}, markers {screen_marks(vm)}")
    assert screens(vm) == [LIGHT, OFF, LIGHT, ON, OFF, ON], vm.serial
    assert screen_marks(vm) == ["light", "off", "light", "on", "off", "on"], vm.serial


def test_light_acts_once_per_press(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key light 1")
        wait_events(vm, 1)
        time.sleep(1.5)
        assert len(system(vm)) == 1, vm.serial
        script(vm, "key light 0")
        end_rom(vm)
        no_exception(vm)
    assert screens(vm) == [LIGHT], vm.serial


def test_light_from_two_sources(board, kernel_image, test_rom, tmp_path, need_mtools):
    """The console key toggles while the script port holds the key."""
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key light 1")
        wait_events(vm, 1)
        vm.send("l")
        wait_events(vm, 2)
        script(vm, "key light 0")
        end_rom(vm)
        no_exception(vm)
    assert screens(vm) == [LIGHT, ON], vm.serial


def test_power_click_acts_at_the_release(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = hold_card(tmp_path, test_rom, 10000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        time.sleep(0.5)
        assert system(vm) == [], vm.serial
        script(vm, "key power 0")
        wait_events(vm, 1)
        end_rom(vm)
        no_exception(vm)
    text = vm.serial
    release = text.index("@RC stage=pipos ev=key type=key src=script code=power value=0")
    assert text.index("@RC stage=testrom ev=event type=5 ") > release, text
    assert screens(vm) == [OFF], text


def test_power_hold_halts(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A halted kernel answers no script line, so nothing goes out after the halt."""
    sd = hold_card(tmp_path, test_rom, 1000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        t0 = time.monotonic()
        script(vm, "key power 1")
        vm.wait_for("@RC stage=pipos ev=halt\n", timeout=TIMEOUT)
        took = time.monotonic() - t0
        time.sleep(0.3)
        img = screenshot(vm, tmp_path)
    print(f"key power 1 to ev=halt: {took * 1000:.0f} ms")
    text = vm.serial
    assert text.index("@RC stage=pipos ev=control what=halt\n") < \
        text.index("@RC stage=pipos ev=halt\n"), text
    assert system(vm) == [], text
    # The console with the halt line shows over the ROM's frame.
    assert img.getpixel((639, 479)) == SCHEME_BG["green"], img.getpixel((639, 479))
    assert len(img.getcolors(640 * 480)) > 1


def test_power_hold_zero_never_halts(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = hold_card(tmp_path, test_rom, 0)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        # Longer than the built-in hold time, so a 0 taken as 3000 would halt.
        time.sleep(3.5)
        script(vm, "key power 0")
        wait_events(vm, 1)
        end_rom(vm)
        no_exception(vm)
    assert [e[:3] for e in system(vm)] == [(EV_SYSTEM, SYSEV_SCREEN, OFF)], vm.serial
    assert not halted(vm), vm.serial


def test_console_keys(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        for n, key in enumerate("llpp", start=1):
            vm.send(key)
            wait_events(vm, n)
        end_rom(vm)
        no_exception(vm)
    assert screens(vm) == [LIGHT, ON, OFF, ON], vm.serial


def test_console_hold_key(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = hold_card(tmp_path, test_rom, 1000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        vm.send("P")
        vm.wait_for("@RC stage=pipos ev=halt\n", timeout=TIMEOUT)
    assert "@RC stage=pipos ev=control what=halt\n" in vm.serial, vm.serial
    assert system(vm) == [], vm.serial

    sd = hold_card(tmp_path, test_rom, 0)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        # Each P is a click that leaves the button up, so the second one clicks too.
        vm.send("P")
        wait_events(vm, 1)
        vm.send("P")
        wait_events(vm, 2)
        time.sleep(0.5)
        end_rom(vm)
        no_exception(vm)
    assert screens(vm) == [OFF, ON], vm.serial
    assert not halted(vm), vm.serial


def test_console_tap_while_the_button_is_down(board, kernel_image, test_rom, tmp_path,
                                              need_mtools):
    sd = hold_card(tmp_path, test_rom, 10000)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        vm.send("p")
        vm.wait_for("ev=key type=char src=serial code=112 ", timeout=TIMEOUT)
        time.sleep(0.3)
        assert system(vm) == [], vm.serial
        script(vm, "key power 0")
        wait_events(vm, 1)
        end_rom(vm)
        no_exception(vm)
    assert screens(vm) == [OFF], vm.serial


def test_buttons_with_no_image(board, kernel_image, tmp_path, need_mtools):
    sd = card(tmp_path, None)
    with booted(kernel_image, board, sd=sd) as vm:
        light(vm)
        wait_markers(vm, "control", what="screen", value="light")
        power(vm)
        wait_markers(vm, "control", what="screen", value="off")
        assert screen_state(vm) == "state=off"
        no_exception(vm)
    assert screen_marks(vm) == ["light", "off"], vm.serial


def tape_screen_checks(vm):
    assert tape_checks(vm) == [("sc_event", "1"), ("sc_code", "1"), ("sc_value", "1"),
                               ("sc_perm", "1")], vm.serial


def test_light_inside_a_holotape(board, kernel_image, test_rom, test_holo, tmp_path,
                                 need_mtools):
    sd = card(tmp_path, test_rom("system_events"), tape=test_holo("tape"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        turn(vm, LIGHT_TAPE)
        vm.wait_for("ev=tape_screen", timeout=TIMEOUT, line=True)
        light(vm)
        vm.wait_for("ev=launched", timeout=TIMEOUT, line=True)
        wait_frame(vm, tmp_path, "white")
        end_rom(vm)
        no_exception(vm)
    tape_screen_checks(vm)
    launched = rom_one(vm, "launched")
    assert (launched["rc"], launched["queued"]) == ("0", "0"), vm.serial
    assert system(vm) == [], vm.serial


def test_power_held_across_a_tape_start(board, kernel_image, test_rom, test_holo, tmp_path,
                                        need_mtools):
    sd = hold_card(tmp_path, test_rom, 10000, tape=test_holo("tape"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        script(vm, "key power 1")
        turn(vm, OFF_TAPE)
        vm.wait_for("ev=tape_screen", timeout=TIMEOUT, line=True)
        script(vm, "key power 0")
        vm.wait_for("ev=launched", timeout=TIMEOUT, line=True)
        end_rom(vm)
        no_exception(vm)
    tape_screen_checks(vm)
    launched = rom_one(vm, "launched")
    assert (launched["rc"], launched["queued"]) == ("0", "0"), vm.serial
    assert system(vm) == [], vm.serial


def test_light_key_waiting_at_a_tape_end(board, kernel_image, test_rom, test_holo, tmp_path,
                                         need_mtools):
    """A key sent while the tape does no control work acts at the hand-back, with no event."""
    sd = card(tmp_path, test_rom("system_events"), tape=test_holo("tape"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        turn(vm, SPIN_TAPE)
        vm.wait_for("ev=tape_spin", timeout=TIMEOUT, line=True)
        vm.send("l")
        vm.wait_for("ev=launched", timeout=TIMEOUT, line=True)
        assert screen_state(vm) == "state=light"
        end_rom(vm)
        no_exception(vm)
    launched = rom_one(vm, "launched")
    assert (launched["rc"], launched["queued"]) == ("0", "0"), vm.serial
    assert screen_marks(vm) == ["light"], vm.serial
    assert system(vm) == [], vm.serial


def test_power_click_after_the_power_call(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom("system_events"))
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        turn(vm, POWER_CALL)
        vm.wait_for("ev=power_rc", timeout=TIMEOUT, line=True)
        assert rom_one(vm, "power_rc")["rc"] == "0", vm.serial
        assert system(vm) == [], vm.serial
        power(vm)
        wait_events(vm, 1)
        end_rom(vm)
        no_exception(vm)
    assert [e[:3] for e in system(vm)] == [(EV_SYSTEM, SYSEV_SCREEN, ON)], vm.serial


def test_key_before_the_rom_starts(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A console key sent during the boot text acts at the ROM's start, with no event."""
    files = {CFG: config(delay=150, volume=80, beep="no"), ROM: test_rom("system_events")}
    sd = make_card(tmp_path / "sd.img", files)
    with booted(kernel_image, board, sd=sd, wait=None) as vm:
        vm.wait_for("ev=input ", timeout=TIMEOUT)
        vm.send("l")
        start(vm)
        wait_frame(vm, tmp_path, "white")
        assert screen_state(vm) == "state=light"
        end_rom(vm)
        no_exception(vm)
    text = vm.serial
    marker = "@RC stage=pipos ev=control what=screen value=light\n"
    assert marker in text, text
    assert text.index(marker) < text.index("@RC stage=pipos ev=jump "), text
    assert [e[:3] for e in events(vm)] == [(EV_DIAL, 0, END)], text


LOST_ROUNDS = 8
FLOOD = "text " + "x" * 100


def test_lost_power_release(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A release of the power button that RobCo-Core's queue drops.

    In each round the script port presses the button, the ROM spins, and
    while it spins one write sends a long text line, the release and
    another long text line. When the queue keeps the release, the ROM gets
    a click. When it drops it, the repair ends the press with no click and
    no halt. Either way the next power() is one click.
    """
    sd = hold_card(tmp_path, test_rom, 4000)
    dropped = 0
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        start(vm)
        for n in range(LOST_ROUNDS):
            before = len(system(vm))
            replies = sum(1 for line in vm.lines(SCRIPT_PORT) if is_script_status(line))
            pressed = time.monotonic()
            script(vm, "key power 1")
            command(vm, SPIN)
            start_at = len(vm.serial)
            lines = [FLOOD, "key power 0", FLOOD]
            vm.send("\n".join(lines) + "\n", port=SCRIPT_PORT)
            vm.wait_for(re.compile(r"(?:.*?ev=spun\n){%d}" % (n + 1), re.S), timeout=TIMEOUT)
            time.sleep(max(0.0, pressed + 4.5 - time.monotonic()))
            all_ok = re.compile(r"(?:.*?^ok[^\n]*\n){%d}" % (replies + 2 + len(lines)),
                                re.S | re.M)
            vm.wait_for(all_ok, timeout=TIMEOUT, port=SCRIPT_PORT)
            marks = [m for m in parse_markers(vm.serial[start_at:]) if m.get("stage") == "pipos"]
            kept = any(m.get("ev") == "key" and m.get("code") == "power"
                       and m.get("value") == "0" for m in marks)
            if kept:
                wait_events(vm, before + 1)
            assert len(system(vm)) == before + kept, (n, kept, marks, vm.serial)
            assert not halted(vm), (n, kept, vm.serial)
            power(vm)
            wait_events(vm, before + kept + 1)
            time.sleep(0.3)
            assert len(system(vm)) == before + kept + 1, (n, kept, vm.serial)
            if not kept:
                dropped += 1
                shown = [m for m in marks if m.get("type") != "char"]
                print(f"lost power release: round {n + 1} dropped it, markers {shown}")
                break
        end_rom(vm)
        no_exception(vm)
    print(f"lost power release test: {n + 1} rounds")
    assert dropped, (f"no round of {LOST_ROUNDS} dropped the release: the second line never "
                     f"came before the kernel took it on this host\n{vm.serial}")
    assert not halted(vm), vm.serial
