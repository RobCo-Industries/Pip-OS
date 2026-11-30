"""The mode selector ends a holotape that still runs 1000 ms after a new position.

The ROM system_events launches TAPE.HTP for some values of the list dial
and prints `ev=launched rc master queued last mode ticks` after each
launch. The tape modes of tests/roms/holo_tapes/tape.c print
`ev=tape_got value time` for each PIP_EV_MODE event they read. The kernel
prints `ev=holo_kill reason=mode pc=<pc>` when it ends a tape this way, and
holo_launch returns -PIP_ECANCELED, -43.
"""

import time

import pytest

from pipos_helpers import (TIMEOUT, booted, config, make_card, mode, no_exception, pipos_markers,
                           rom_markers, rom_one, script, turn, wait_markers)

ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
TAPE = "PIPBOY/HOLO/TAPE.HTP"
EV_MODE = 4
# Values of the list dial that the ROM takes as commands.
STATE = 4
IGNORE, EXIT, LATE, NONE, SPIN_NONE = 31, 32, 33, 34, 35
EXIT_MS = 1000
# The most the kernel may take past the time on a loaded host.
SLACK_MS = 5000


def card(tmp_path, test_rom, test_holo):
    return make_card(tmp_path / "sd.img", {
        CFG: config(volume=80, beep="no"),
        ROM: test_rom("system_events"),
        TAPE: test_holo("tape"),
    })


def wait_rom(vm, ev, count=1):
    deadline = time.monotonic() + TIMEOUT
    while len(rom_markers(vm, ev)) < count:
        assert time.monotonic() < deadline, f"wanted {count} testrom ev={ev}\n{vm.serial}"
        time.sleep(0.02)
    return rom_markers(vm, ev)


def launched(vm, count=1):
    return wait_rom(vm, "launched", count)[count - 1]


def ended_by_mode(vm, change):
    """Launches the tape that ignores the selector and moves the selector with `change`."""
    turn(vm, IGNORE)
    wait_rom(vm, "tape_mode")
    change(vm)
    got = wait_rom(vm, "tape_got")[0]
    kill = wait_markers(vm, "holo_kill", reason="mode")[0]
    return got, kill, launched(vm)


@pytest.mark.parametrize("change", [lambda vm: mode(vm, 2), lambda vm: vm.send("3")],
                         ids=["script", "console"])
def test_tape_that_ignores_the_selector_is_ended(board, kernel_image, test_rom, test_holo,
                                                 tmp_path, need_mtools, change):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        got, kill, done = ended_by_mode(vm, change)
        no_exception(vm)
    print(f"tape_got time={got['time']} launched ticks={done['ticks']} "
          f"holo_kill pc={kill['pc']}")
    assert got["value"] == "2", vm.serial
    assert kill["pc"].startswith("0x"), vm.serial
    assert (done["rc"], done["last"], done["mode"], done["queued"]) == ("-43", "-43", "2", "0"), \
        vm.serial
    gap = int(done["ticks"]) - int(got["time"])
    assert EXIT_MS <= gap < EXIT_MS + SLACK_MS, vm.serial
    assert not pipos_markers(vm, "holo_exit"), vm.serial


def test_tape_that_exits_in_time(board, kernel_image, test_rom, test_holo, tmp_path,
                                 need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, EXIT)
        wait_rom(vm, "tape_mode")
        mode(vm, 2)
        done = launched(vm)
        no_exception(vm)
    assert [m["status"] for m in pipos_markers(vm, "holo_exit")] == ["9"], vm.serial
    assert done["rc"] == "9", vm.serial
    assert not pipos_markers(vm, "holo_kill"), vm.serial


def test_exit_after_the_time_is_still_canceled(board, kernel_image, test_rom, test_holo,
                                               tmp_path, need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, LATE)
        wait_rom(vm, "tape_mode")
        mode(vm, 2)
        done = launched(vm)
        no_exception(vm)
    assert done["rc"] == "-43", vm.serial
    assert [m["reason"] for m in pipos_markers(vm, "holo_kill")] == ["mode"], vm.serial


def test_second_position_does_not_restart_the_time(board, kernel_image, test_rom, test_holo,
                                                   tmp_path, need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, IGNORE)
        wait_rom(vm, "tape_mode")
        mode(vm, 2)
        wait_rom(vm, "tape_got")
        time.sleep(0.7)
        mode(vm, 3)
        done = launched(vm)
        no_exception(vm)
    got = rom_markers(vm, "tape_got")
    if len(got) < 2:
        pytest.skip("host timing: the second position came after the end")
    t1, t2 = int(got[0]["time"]), int(got[1]["time"])
    if not 300 <= t2 - t1 <= 900:
        pytest.skip(f"host timing: the positions came {t2 - t1} ms apart")
    ticks = int(done["ticks"])
    assert ticks - t1 >= EXIT_MS, vm.serial
    assert ticks - t2 < EXIT_MS, vm.serial
    assert done["mode"] == "3", vm.serial
    assert done["rc"] == "-43", vm.serial


def test_position_before_the_tape_starts_no_time(board, kernel_image, test_rom, test_holo,
                                                 tmp_path, need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        mode(vm, 1)
        turn(vm, NONE)
        done = launched(vm)
        no_exception(vm)
    assert done["rc"] == "7", vm.serial


def test_position_in_the_start_pass_starts_no_time(board, kernel_image, test_rom, test_holo,
                                                   tmp_path, need_mtools):
    """A console key sent while the ROM spins waits for the pass at the tape's start."""
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, SPIN_NONE)
        # The ROM printed the dial event, so it spins now and polls nothing.
        wait_rom(vm, "event")
        vm.send("3")
        done = launched(vm)
        no_exception(vm)
    text = vm.serial
    marker = "@RC stage=pipos ev=control what=mode value=2"
    assert text.count(marker) == 1, text
    assert text.index(marker) < text.index("@RC stage=pipos ev=holo_start "), text
    assert not rom_markers(vm, "tape_got"), text
    assert (done["rc"], done["mode"]) == ("7", "2"), text


def test_next_tape_starts_with_no_time(board, kernel_image, test_rom, test_holo, tmp_path,
                                       need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        _, _, first = ended_by_mode(vm, lambda v: mode(v, 2))
        turn(vm, NONE)
        second = launched(vm, 2)
        no_exception(vm)
    assert first["rc"] == "-43", vm.serial
    assert second["rc"] == "7", vm.serial


def test_rom_is_never_ended(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        mode(vm, 2)
        wait_rom(vm, "event")
        time.sleep(1.5)
        turn(vm, STATE)
        state = wait_rom(vm, "state")[0]
        no_exception(vm)
    events = [(m["type"], m["value"]) for m in rom_markers(vm, "event")]
    assert events[0] == (str(EV_MODE), "2"), vm.serial
    assert state["mode"] == "2", vm.serial
    assert not pipos_markers(vm, "rom_kill"), vm.serial
    assert not pipos_markers(vm, "holo_kill"), vm.serial


def test_script_kill_still_reports_a_fault(board, kernel_image, test_rom, test_holo, tmp_path,
                                           need_mtools):
    sd = card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        vm.wait_for("ev=sys_ready", timeout=TIMEOUT, line=True)
        turn(vm, IGNORE)
        wait_rom(vm, "tape_mode")
        script(vm, "kill")
        done = launched(vm)
        no_exception(vm)
    assert done["rc"] == "-14", vm.serial
