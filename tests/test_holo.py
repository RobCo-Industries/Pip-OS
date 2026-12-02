"""Holotapes (system calls 0x60-0x63): enumerate, launch, the sandbox and
the state handover between the ROM and a holotape.

The test holotape is tests/roms/holo_tapes/tape.c; its argument string
picks what it does. The launcher ROMs are tests/roms/holo_*.c.
"""

import os
import re
import struct
import time

from harness.boot import boot, parse_markers
from hosttiming import CannotJudge, judged
from harness.pigpio import PiGpio

from pipos_helpers import (TIMEOUT, _mtools, assert_rom_checks, booted, config, corrupt,
                           make_card, make_rom, no_exception, one, pipos_markers, reseal,
                           rom_markers, rom_one, screenshot)
import rimg  # RobCo-Core's tools are on sys.path through pipos_helpers
from test_rom import ARM1176_BOARDS, first_privileged_pc

ROM = "PIPBOY/ROM1.ROM"
HOLO = "PIPBOY/HOLO/"
PART_OFFSET = 2048 * 512
# kernel/robco_config.h: the default input pins, BCM numbers, all active low.
GPIO_PINS = {"dial_push": 16, "list_a": 23, "list_b": 24, "sub_a": 17, "sub_b": 27,
             "tune_a": 5, "tune_b": 6, "vol_a": 22, "vol_b": 26}


def state(vm):
    reply = vm.script("state", timeout=TIMEOUT)
    assert reply.status == "ok" and len(reply.lines) == 1, reply
    return dict(field.split("=") for field in reply.lines[0].split())


def set_file_alias(sd, old, new):
    """Gives the one file entry whose 8.3 name is `old`, and that has a long
    name, the 8.3 name `new`, and fixes the long name's checksum."""
    def field(name):
        base, _, ext = name.partition(".")
        return base.ljust(8).encode() + ext.ljust(3).encode()

    def checksum(sfn):
        s = 0
        for b in sfn:
            s = (((s & 1) << 7) + (s >> 1) + b) & 0xFF
        return s

    img = bytearray(open(sd, "rb").read())
    hits = [at for at in range(PART_OFFSET, len(img), 32)
            if img[at:at + 11] == field(old) and img[at + 11] & 0x18 == 0
            and img[at - 32 + 11] == 0x0F]
    assert len(hits) == 1, hits
    at = hits[0]
    img[at:at + 11] = field(new)
    lfn = at - 32
    while img[lfn + 11] == 0x0F:
        img[lfn + 13] = checksum(field(new))
        lfn -= 32
    open(sd, "wb").write(img)


def with_subtype(tape, subtype):
    data = bytearray(tape)
    struct.pack_into("<I", data, 0x48, subtype)
    return reseal(data)


def with_field(tape, offset, value):
    data = bytearray(tape)
    struct.pack_into("<I", data, offset, value)
    return reseal(data)


def with_meta(tape, title, icon):
    """The tape with a META title and icon, resealed."""
    data = bytearray(tape)
    data[0x60:0x120] = title.encode().ljust(64, b"\0") + icon
    return reseal(data)


# ---- holo_launch and the sandbox -----------------------------------------

LAUNCH_CHECKS = [
    "last_none", "eject", "exit0", "last_exit0", "exit1", "last_exit1", "exit255", "exit256",
    "exit_neg", "ret7", "ret_lower_name", "args_empty", "args_99", "args_100", "last_args_100",
    "args_kernel", "args_null", "name_kernel", "name_null", "args_before_check",
    "missing", "last_missing", "bad_crc", "last_bad_crc", "truncated", "rom_magic", "data_tape",
    "folder", "long_alias", "alias_name", "alias_long_name", "bad_names",
    "exit0_again", "info", "open_file",
    "rd_rom", "wr_rom", "last_kill", "wr_rom_intact", "rd_heap", "wr_heap", "wr_heap_intact",
    "rd_kernel", "wr_kernel", "rd_backbuf", "rd_mmio", "undef", "jmp_kernel", "after_kill",
    "rom_intact", "last_after",
]

INFO_CHECKS = [
    "su_kind", "su_size", "su_abi", "su_heap", "su_stack", "su_flags", "su_at", "sys_info",
    "mem_info", "heap_works", "launch_eperm", "launch_bad_eperm", "power_eperm",
    "power_bad_eperm", "set_time_eperm", "last_status", "eject", "enumerate", "in_rom_slot",
    "out_rom_slot", "enum_rom_slot", "in_rom_heap", "out_rom_heap", "out_holo_heap",
]

# The kills in the order of the sandbox part of holo_launch.c.
KILLS = ["wr_rom", "rd_heap", "wr_heap", "rd_kernel", "wr_kernel", "rd_backbuf", "rd_mmio",
         "undef", "jmp_kernel"]


def launch_card(tmp_path, test_rom, test_holo):
    tape = test_holo("tape")
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_launch"),
        HOLO + "TAPE.HTP": tape,
        HOLO + "BADCRC.HTP": corrupt(tape, -1),
        HOLO + "TRUNC.HTP": tape[:-16],
        HOLO + "ROMFILE.HTP": make_rom(),
        HOLO + "DATA.HTP": with_subtype(tape, 2),
        HOLO + "DIR.HTP/": b"",
        HOLO + "Long tape.htp": tape,
        HOLO + "Game.htp": tape,
        "CARD.TXT": b"ABCDEFGH",
    })
    set_file_alias(sd, "GAME.HTP", "OTHER.HTP")
    return sd


def tchecks(vm):
    return [(m["name"], m["ok"]) for m in rom_markers(vm, "tcheck")]


def test_launch_and_sandbox(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    sd = launch_card(tmp_path, test_rom, test_holo)
    with booted(kernel_image, board, sd=sd) as vm:
        assert_rom_checks(vm, LAUNCH_CHECKS)
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        assert tchecks(vm) == [(n, "1") for n in INFO_CHECKS], vm.serial
        assert "rom slot string read by the holotape\n" in vm.serial
        assert one(vm, "syscalls")
        st = state(vm)
        no_exception(vm)
    assert st["holo"] == "0" and st["files"] == "0", st
    starts = pipos_markers(vm, "holo_start")
    exits = pipos_markers(vm, "holo_exit")
    kills = pipos_markers(vm, "holo_kill")
    errors = pipos_markers(vm, "holo_error")
    # Every launch that got past the file checks started once and ended once.
    assert len(starts) == len(exits) + len(kills), vm.serial
    assert {s["name"] for s in starts} == {"TAPE.HTP", "LONGTA~1.HTP", "OTHER.HTP"}, starts
    assert [e["code"] for e in errors] == ["crc", "size", "magic", "bounds"], errors
    assert [e["status"] for e in exits][:8] == ["0", "1", "255", "0", "255", "7", "9", "200"]
    # The sandbox kills: reason, pc and fault address.
    faults = rom_markers(vm, "tfault")
    assert len(kills) == len(KILLS), kills
    k = dict(zip(KILLS, kills))
    for case in ("wr_rom", "rd_heap", "wr_heap", "rd_kernel", "wr_kernel", "rd_backbuf",
                 "rd_mmio"):
        assert k[case]["reason"] == "data_abort", (case, k[case])
        assert 0x00800000 <= int(k[case]["pc"], 16) < 0x00C00000, (case, k[case])
    assert k["wr_kernel"]["dfar"] == "0x00008000", k["wr_kernel"]
    assert k["rd_backbuf"]["dfar"] == "0x00c00000", k["rd_backbuf"]
    assert (k["undef"]["reason"], k["undef"]["pc"]) == ("undef", faults[0]["pc"]), vm.serial
    jmp = k["jmp_kernel"]
    if board in ARM1176_BOARDS:
        # QEMU 10.1 does not check execute permission on ARMv6: see test_rom.py.
        assert jmp["reason"] != "prefetch_abort", \
            f"QEMU now refuses the USR fetch on {board}: move it to the " \
            f"prefetch_abort expectation\n{vm.serial}"
        pc = first_privileged_pc(os.path.join(os.path.dirname(kernel_image), "pipos.elf"))
        assert (jmp["reason"], jmp["pc"]) == ("undef", pc), vm.serial
    else:
        assert (jmp["reason"], jmp["pc"]) == ("prefetch_abort", "0x00008000"), vm.serial
    # A holotape fault never reaches the screen and never ends the ROM.
    assert not pipos_markers(vm, "rom_kill"), vm.serial


# ---- holo_enumerate --------------------------------------------------------

ENUM_CHECKS = ["max0", "max33", "out_kernel", "out_null", "out_straddle", "straddle_intact",
               "max1", "max1_first", "max1_untouched", "max32"]


def listing(vm):
    return [(m["file"], m["sub"], int(m["size"]), m["ver"], m["name"], m["title"], m["icon"])
            for m in rom_markers(vm, "tape")]


def run_enum(kernel_image, board, sd):
    with booted(kernel_image, board, sd=sd) as vm:
        assert_rom_checks(vm, ENUM_CHECKS)
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)
        return vm, int(rom_one(vm, "count")["n"]), listing(vm)


def test_enumerate_no_folder(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("holo_enum")})
    _, n, tapes = run_enum(kernel_image, board, sd)
    assert (n, tapes) == (0, [])


def test_enumerate_empty_folder(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {ROM: test_rom("holo_enum"), HOLO: b""})
    _, n, tapes = run_enum(kernel_image, board, sd)
    assert (n, tapes) == (0, [])


def test_enumerate_tapes(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    tape = test_holo("tape")
    util = test_holo("tape_util")  # built with SUBTYPE=utility
    icon = bytes((i * 13 + 1) & 0xFF for i in range(128))
    meta = with_meta(tape, "Fancy_Title", icon)
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_enum"),
        HOLO + "A_PLAIN.HTP": tape,
        HOLO + "B_META.HTP": meta,
        HOLO + "C_BADCRC.HTP": corrupt(tape, -1),
        HOLO + "D_ROM.HTP": make_rom(),
        HOLO + "E_VER.HTP": reseal(bytearray(tape[:0x28]) + b"\x02" + tape[0x29:]),
        HOLO + "F_DATA.HTP": with_subtype(tape, 2),
        HOLO + "G_TRUNC.HTP": tape[:-4],
        HOLO + "H_SHORT.HTP": tape[:0x100],
        HOLO + "I_DIR.HTP/": b"",
        HOLO + "J_TEXT.TXT": tape,
        HOLO + "K_UTIL.HTP": with_subtype(with_field(tape, 0x44, 0x00010203), 1),
        HOLO + "L_UTIL.HTP": util,
        HOLO + "Long name.htp": tape,
    })
    _, n, tapes = run_enum(kernel_image, board, sd)
    size = len(tape)
    plain = ("0", size, "0x00010000", "tape", "Holotape_tape", "0x00000000")
    assert tapes == [
        ("A_PLAIN.HTP",) + plain,
        ("B_META.HTP", "0", size, "0x00010000", "tape", "Fancy_Title",
         f"0x{sum(icon):08x}"),
        ("C_BADCRC.HTP",) + plain,
        ("F_DATA.HTP", "2") + plain[1:],
        ("K_UTIL.HTP", "1", size, "0x00010203") + plain[3:],
        ("L_UTIL.HTP", "1", len(util), "0x00010000", "tape_util", "Holotape_tape_util",
         "0x00000000"),
        ("LONGNA~1.HTP",) + plain,
    ], tapes
    assert n == 7


def test_enumerate_many(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    tape = test_holo("tape")
    files = {ROM: test_rom("holo_enum")}
    for i in range(40):
        files[HOLO + f"T{i:02d}.HTP"] = tape
    sd = make_card(tmp_path / "sd.img", files)
    _, n, tapes = run_enum(kernel_image, board, sd)
    assert n == 32
    assert [t[0] for t in tapes] == [f"T{i:02d}.HTP" for i in range(32)], tapes


def test_enumerate_work_file_names(board, kernel_image, test_rom, test_holo, tmp_path,
                                  need_mtools):
    """A tape whose name starts with '#' or '~' is listed and launches like any other."""
    tape = test_holo("tape")
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_enum"),
        HOLO + "#GAME.HTP": tape,
        HOLO + "~GAME.HTP": tape,
    })
    vm, n, tapes = run_enum(kernel_image, board, sd)
    assert sorted(t[0] for t in tapes) == ["#GAME.HTP", "~GAME.HTP"], tapes
    assert n == 2
    runs = sorted((m["file"], m["rc"]) for m in rom_markers(vm, "hlaunch"))
    assert runs == [("#GAME.HTP", "42"), ("~GAME.HTP", "42")], vm.serial
    assert [m["count"] for m in pipos_markers(vm, "holo")] == ["2"], vm.serial


# ---- item kinds --------------------------------------------------------------


def short_item(item, size):
    """The first `size` bytes of a data item, sealed as a whole file of that size."""
    return with_field(with_field(item[:size], 0x34, size), 0x38, size)


def test_item_kinds(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    """An item of every kind is listed with its kind. Only a program runs."""
    data = rimg.data_item(b"\x5a" * 64, 2, "ASSETS", title="Level_data")
    audio = rimg.data_item(b"\x80" * 8000, 3, "VOICE", title="Field_recording")
    text = rimg.data_item(b"One line.\n", 4, "NOTE", title="A_note")
    label = rimg.data_item(b"version = 1\n", 5, "TAPE", title="Field_journal")
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_enum"),
        HOLO + "#A_GAME.HTP": test_holo("tape"),
        HOLO + "#B_DATA.HTP": data,
        HOLO + "#C_AUDIO.HTP": audio,
        HOLO + "#D_TEXT.HTP": text,
        HOLO + "#E_LABEL.HTP": label,
        HOLO + "#F_KIND9.HTP": with_subtype(data, 9),
        HOLO + "#G_K255.HTP": with_subtype(data, 255),
        HOLO + "#H_K256.HTP": with_subtype(data, 256),
        HOLO + "#I_SHORT.HTP": short_item(audio, 0x130),
    })
    vm, n, tapes = run_enum(kernel_image, board, sd)
    got = sorted((t[0], t[1], t[4], t[5]) for t in tapes)
    assert got == [
        ("#A_GAME.HTP", "0", "tape", "Holotape_tape"),
        ("#B_DATA.HTP", "2", "ASSETS", "Level_data"),
        ("#C_AUDIO.HTP", "3", "VOICE", "Field_recording"),
        ("#D_TEXT.HTP", "4", "NOTE", "A_note"),
        ("#E_LABEL.HTP", "5", "TAPE", "Field_journal"),
        ("#F_KIND9.HTP", "9", "ASSETS", "Level_data"),
        ("#G_K255.HTP", "255", "ASSETS", "Level_data"),
    ], tapes
    assert n == 7
    runs = sorted((m["file"], m["rc"]) for m in rom_markers(vm, "hlaunch"))
    assert runs == [("#A_GAME.HTP", "42")] + [(f, "-40") for f, *_ in got[1:]], vm.serial
    assert [m["name"] for m in pipos_markers(vm, "holo_start")] == ["#A_GAME.HTP"], vm.serial
    errors = pipos_markers(vm, "holo_error")
    assert [e["code"] for e in errors] == ["bounds"] * 6, errors


def test_a_tape_of_major_2_is_refused(board, kernel_image, test_rom, test_holo, tmp_path,
                                      need_mtools):
    """A program built by an earlier tree says major 2: it is listed, and
    holo_launch returns -PIP_ENOEXEC without starting it."""
    tape = test_holo("tape")
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_enum"),
        HOLO + "#A_GAME.HTP": tape,
        HOLO + "#B_OLD.HTP": with_field(tape, 0x40, 0x00020000),
    })
    vm, n, tapes = run_enum(kernel_image, board, sd)
    assert sorted(t[0] for t in tapes) == ["#A_GAME.HTP", "#B_OLD.HTP"], tapes
    assert n == 2
    runs = sorted((m["file"], m["rc"]) for m in rom_markers(vm, "hlaunch"))
    assert runs == [("#A_GAME.HTP", "42"), ("#B_OLD.HTP", "-40")], vm.serial
    assert [m["name"] for m in pipos_markers(vm, "holo_start")] == ["#A_GAME.HTP"], vm.serial


# ---- the state handover ----------------------------------------------------

STATE_CHECKS = ["open", "read_before", "tone", "busy", "keys", "launch_killed", "last_killed",
                "no_events", "no_sound", "read_after", "event_after", "event_key", "close"]
TAPE_STATE_CHECKS = ["st_kind", "st_no_events", "st_no_sound", "st_rom_read", "st_rom_close",
                     "st_open", "st_read", "st_tone"]
RED = (0xFF, 0, 0)


def pixel(img, x, y):
    """The colour of logical pixel (x, y) on the 640x480 screen."""
    return img.getpixel((2 * x + 1, 2 * y + 1))


def test_state_handover(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_state"),
        HOLO + "TAPE.HTP": test_holo("tape"),
        "CARD.TXT": b"ABCDEFGH",
    })
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        vm.wait_for("ev=want_keys", timeout=TIMEOUT, line=True)
        for line in ("key dial_push 1", "key dial_push 0", "dial 3"):
            assert vm.script(line, timeout=TIMEOUT).status == "ok"
        vm.wait_for("ev=tape_drawn", timeout=TIMEOUT, line=True)
        during = state(vm)
        tape_img = screenshot(vm, tmp_path)
        assert vm.script("kill", timeout=TIMEOUT).status == "ok"
        vm.wait_for("ev=want_more", timeout=TIMEOUT, line=True)
        assert vm.script("key dial_push 1", timeout=TIMEOUT).status == "ok"
        vm.wait_for("ev=parked", timeout=TIMEOUT, line=True)
        after = state(vm)
        rom_img = screenshot(vm, tmp_path)
        no_exception(vm)
        assert not pipos_markers(vm, "ready")
    assert_rom_checks(vm, STATE_CHECKS)
    assert tchecks(vm) == [(n, "1") for n in TAPE_STATE_CHECKS], vm.serial
    assert (during["holo"], during["files"]) == ("1", "2"), during
    assert (after["holo"], after["files"]) == ("0", "1"), after
    kill = one(vm, "holo_kill")
    assert (kill["reason"], kill["code"]) == ("killed", "1"), kill
    # The holotape drew with the default colour and no clip.
    fill = pixel(tape_img, 0, 0)
    assert fill != RED and fill != (0, 0, 0), fill
    assert pixel(tape_img, 120, 120) == fill and pixel(tape_img, 319, 239) == fill
    # The ROM's clip (100,100)-(149,149) and colour came back.
    assert pixel(rom_img, 120, 120) == RED, pixel(rom_img, 120, 120)
    assert pixel(rom_img, 99, 99) == fill and pixel(rom_img, 150, 150) == fill


# ---- the push and the mode across an image start --------------------------

PUSH_ROM_CHECKS = ["start_down", "launch_start", "start_empty", "fresh_click", "launch_end",
                   "end_down", "end_no_long", "end_up", "end_no_release"]
PUSH_TAPE_CHECKS = ["ps_down", "ps_no_long", "ps_up", "ps_no_release"]


def test_push_across_images(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    """A push down across an image start or end sends nothing more to either image."""
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("push_image"),
        HOLO + "TAPE.HTP": test_holo("tape"),
    })
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        for line, mark in (("key dial_push 1", "tape_release"), ("key dial_push 0", "again"),
                           ("key dial_push", "tape_press"), ("key dial_push 1", "rom_release"),
                           ("key dial_push 0", "checks")):
            assert vm.script(line, timeout=TIMEOUT).status == "ok"
            vm.wait_for(f"@RC stage=testrom ev={mark}", timeout=TIMEOUT, line=True)
        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        no_exception(vm)
    assert_rom_checks(vm, PUSH_ROM_CHECKS)
    assert tchecks(vm) == [(n, "1") for n in PUSH_TAPE_CHECKS], vm.serial
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


def test_press_waiting_at_tape_end(board, kernel_image, test_rom, test_holo, tmp_path,
                                   need_mtools):
    """A press that waits in RobCo-Core's queue when a holotape ends belongs to the tape.

    The tape spins 2 s with no input call. The test drives the push pin
    down once the tape logs ev=tape_spin. The timer tick samples the pin
    and queues the press, which no input call takes before the tape ends.
    The ROM must get no event of that push and still see it held.
    """
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("push_pending"),
        HOLO + "TAPE.HTP": test_holo("tape"),
    })
    lines = list(GPIO_PINS.values())
    with booted(kernel_image, board, sd=sd, wait="jump", qtest=True, gpio_high=lines) as vm:
        io = PiGpio(vm, board, names=GPIO_PINS)
        vm.wait_for("@RC stage=testrom ev=tape_spin", timeout=TIMEOUT, line=True)
        io.press("dial_push")
        vm.wait_for("@RC stage=testrom ev=rom_release", timeout=TIMEOUT, line=True)
        io.release("dial_push")
        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        no_exception(vm)
    assert_rom_checks(vm, ["launch", "down", "no_event", "up", "no_release"])
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


def test_script_push_while_pin_held(board, kernel_image, test_rom, tmp_path, need_mtools):
    """Only the source that started a press ends it.

    The test drives the push pin down while the lost_press ROM spins, waits
    for the kernel's marker of that press, then sends "key dial_push" on the
    script channel: a press and a release from another source. The ROM must
    get one press, one long push after the hold time of 1 s and, once the
    pin goes up, one release, with no click.
    """
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("lost_press"),
        "PIPBOY/PIPOS.CFG": config(beep="no", extra="[input]\nlong_push_ms = 1000\n")})
    lines = list(GPIO_PINS.values())
    with booted(kernel_image, board, sd=sd, wait="jump", qtest=True, gpio_high=lines) as vm:
        io = PiGpio(vm, board, names=GPIO_PINS)
        vm.wait_for("@RC stage=testrom ev=ph_spin", timeout=TIMEOUT, line=True)
        io.press("dial_push")
        vm.wait_for("ev=key type=key src=gpio code=dial_push value=1", timeout=TIMEOUT,
                    line=True)
        assert vm.script("key dial_push", timeout=TIMEOUT).status == "ok"
        vm.wait_for("@RC stage=testrom ev=ph_long", timeout=TIMEOUT, line=True)
        io.release("dial_push")
        vm.wait_for("@RC stage=testrom ev=ph_next", timeout=TIMEOUT, line=True)
        assert vm.script("dial -1", timeout=TIMEOUT).status == "ok"
        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        no_exception(vm)
    got = rom_one(vm, "round")
    # 2, 3, 1: PIP_EV_PRESS, PIP_EV_LONG and PIP_EV_RELEASE, each plus 1.
    assert got["seq"] == "231", (got, vm.serial)
    assert int(got["held"]) >= 1000, got
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


MODE_ROUNDS = 8


def wait_count(vm, text, count):
    """Waits until `text` shows up `count` times on the serial console."""
    vm.wait_for(re.compile("(?:.*?" + re.escape(text) + "){%d}" % count, re.S),
                timeout=TIMEOUT)


def test_mode_after_a_dropped_switch_event(board, kernel_image, test_rom, test_holo, tmp_path,
                                           need_mtools):
    """The image start reads the mode from the library's state, not from its event.

    The ROM spins while the console FIFO gets 16 Enter bytes, 32 events,
    and the script FIFO the line "switch 0 <p>". The pass at the image
    start takes 32 events. When the last bytes of the line come inside that
    pass, the switch event is number 33 and input_flush() drops it. The
    host decides when they come, so the test runs rounds until one proves
    the rule. A round proves it only when no switch marker of its position
    shows, even after a settle step, and the kernel's mode marker comes
    before the tape starts. A slow host can bring the bytes after the launch,
    and a fast one can bring the whole line before the pass. Such a round
    proves nothing. A round whose event was dropped and whose mode marker
    comes after the tape started fails the test: the kernel did not set the
    mode at the image start. When no round of a boot proves or fails the
    rule, the run cannot judge it. See tests/hosttiming.py.
    """
    judged(lambda: mode_after_a_dropped_switch_event(board, kernel_image, test_rom, test_holo,
                                                     tmp_path))


def mode_after_a_dropped_switch_event(board, kernel_image, test_rom, test_holo, tmp_path):
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("mode_image"),
        HOLO + "TAPE.HTP": test_holo("tape"),
    })
    with booted(kernel_image, board, sd=sd, wait="jump") as vm:
        dropped = None
        for n in range(MODE_ROUNDS):
            pos = 1 + n % 2
            wait_count(vm, "@RC stage=testrom ev=spin\n", n + 1)
            start = vm.serial.rindex("@RC stage=testrom ev=spin")
            vm.send("\r" * 16)
            # "ok dropped" when the line came while RobCo-Core's queue was full.
            reply = vm.script(f"switch 0 {pos}", timeout=TIMEOUT)
            assert reply.status in ("ok", "ok dropped"), reply
            wait_count(vm, "@RC stage=testrom ev=rom_mode ", n + 1)
            # A late switch event prints its marker soon: one round trip
            # that changes nothing, then a short look at the text.
            assert vm.script("state", timeout=TIMEOUT).status == "ok"
            deadline = time.monotonic() + 0.5
            while True:
                text = vm.serial[start:]
                marks = [m for m in parse_markers(text) if m.get("stage") in ("pipos", "testrom")]
                seen = [m for m in marks if m.get("ev") == "key" and m.get("type") == "switch"
                        and m.get("value") == str(pos)]
                if seen or time.monotonic() >= deadline:
                    break
                time.sleep(0.05)
            evs = [m.get("ev") + ":" + m.get("what", "") for m in marks]
            # Only the image start sets the mode before the tape starts. A
            # sync at the tape's first poll prints it after holo_start.
            control_first = ("control:mode" in evs and "holo_start:" in evs
                             and evs.index("control:mode") < evs.index("holo_start:"))
            if not seen and control_first:
                dropped = (n + 1, pos, marks)
                break
            # The event was dropped, and the mode came only once the tape ran.
            control_late = ("control:mode" in evs and "holo_start:" in evs
                            and "tape_mode:" in evs
                            and evs.index("holo_start:") < evs.index("control:mode")
                            < evs.index("tape_mode:"))
            assert seen or not control_late, (
                f"round {n + 1}: the switch event was dropped and the kernel set the mode "
                f"after the tape started\n{marks}")
            assert vm.script("dial 1", timeout=TIMEOUT).status == "ok"
        if dropped is None:
            raise CannotJudge(
                f"no round of {MODE_ROUNDS} dropped its switch event at the image start: "
                f"the last bytes of the line never came inside that pass on this host")
        rounds, pos, marks = dropped
        assert vm.script("dial 2 1", timeout=TIMEOUT).status == "ok"
        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        no_exception(vm)
    tape = [m for m in marks if m.get("ev") == "tape_mode"]
    rom = [m for m in marks if m.get("ev") == "rom_mode"]
    control = [m for m in marks if m.get("ev") == "control" and m.get("what") == "mode"]
    print(f"mode test: {rounds} rounds, markers of the round: {marks}")
    assert [m["value"] for m in tape] == [str(pos)], marks
    assert [m["value"] for m in rom] == [str(pos)], marks
    assert [m["value"] for m in control] == [str(pos)], marks
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


# ---- card errors -----------------------------------------------------------

def test_card_read_error(board, kernel_image, test_rom, test_holo, tmp_path, need_mtools):
    """A card that fails a read gives -PIP_EIO from enumerate and launch.

    FAR.HTP is copied after a 17 MiB pad, so its clusters lie past 16 MiB.
    The test cuts the 32 MiB image to 16 MiB and shrinks the partition to
    match, so RobCo-Core still mounts it. The FAT volume keeps its old size,
    so a read of FAR.HTP's data goes past the end of the device and the
    block layer fails it, as it fails any card read. NEAR.HTP stays readable.
    """
    tape = test_holo("tape")
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("holo_eio"),
        HOLO + "NEAR.HTP": tape,
        "ZPAD.BIN": bytes(17 << 20),
    }, size_mib=32)
    far = tmp_path / "far.htp"
    far.write_bytes(tape)
    _mtools("mcopy", "-i", f"{sd}@@{PART_OFFSET}", str(far), "::" + HOLO + "FAR.HTP")
    with open(sd, "r+b") as f:
        f.truncate(16 << 20)
        f.seek(0x1BE + 12)
        f.write(struct.pack("<I", (16 << 20) // 512 - PART_OFFSET // 512))
    with booted(kernel_image, board, sd=sd) as vm:
        assert_rom_checks(vm, ["near", "enum", "far", "last_far", "near_again"])
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)
    assert [e["code"] for e in pipos_markers(vm, "holo_error")] == ["io"], vm.serial
