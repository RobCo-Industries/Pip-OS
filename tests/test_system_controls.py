"""The volume wheel: Pip-OS moves the master and tells the image.

The ROM system_events prints every event it reads with the master read
right after it, and runs a command for some values of the list dial. Each
card sets the master to 80 and the beep off. A turn of the wheel is one
script line `dial 3 <n>`, through volume(), or a console key: `=` one
detent clockwise, `-` one back. The kernel prints
`ev=control what=master value=<n>` each time it moves the master.

The tests that send input while nothing polls use console keys: one byte
fits the console FIFO, so one poll reads it. A script line is longer than
the script FIFO, and its end can come after the image started.
"""

import time

from pipos_helpers import (READY, TIMEOUT, booted, config, make_card, no_exception, one,
                           pipos_markers, rom_markers, rom_one, turn, volume, wait_markers)

from test_levels import gain, shown
from test_storage import card_read

ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
SET = "PIPBOY/PIPOS.SET"
TAPE = "PIPBOY/HOLO/TAPE.HTP"
EV_DIAL, EV_SYSTEM = 2, 5
SYSEV_MASTER = 1
# Values of the list dial that the ROM takes as commands.
TONE, SPIN, WHEEL_TAPE, SPIN_TAPE, END = 8, 9, 7, 10, 99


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
