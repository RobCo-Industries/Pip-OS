"""The item calls of ABI 2.0: holo_open (0x64) and file_seek (0x58).

The boot card test runs tests/roms/item_calls.c, which checks itself, and
the test holotape's mode "items". The slot tests run tests/roms/item_slot.c
on the test build of tests/test_slot.py, whose RAM backend serves a tape.

What this cannot check: the real slot driver, a real card and its read
speed. Nothing here ran on hardware.
"""

import struct

from pipos_helpers import (TIMEOUT, assert_rom_checks, booted, corrupt, make_card, make_rom,
                           no_exception, one, pipos_markers, reseal, rom_markers,
                           served_syscalls)

import rimg  # RobCo-Core's tools are on sys.path through pipos_helpers
from test_slot import (BAD, CFG, HOLO, INS, REM, ROM, holo, holo_build, insert, mask,  # noqa: F401
                       pull, run, slot_cfg, tape_card, wait_rom)

PATTERN = bytes((i * 7 + 3) & 0xFF for i in range(16384))

ITEM_CHECKS = [
    "open_first", "read_head", "head_magic", "head_data_offset", "head_data_size",
    "read_payload", "seek_forward", "read_forward", "seek_back", "read_stub", "seek_size",
    "read_at_size", "seek_past", "seek_huge", "seek_keeps", "close_first", "seek_closed",
    "seek_h8", "seek_hneg", "open_lower", "open_alias", "open_program", "open_audio",
    "open_unknown_kind", "open_bad_crc", "open_missing", "open_folder", "open_rom_magic",
    "open_short", "open_truncated", "open_null", "open_kernel", "open_bad_names",
    "open_handles", "open_ninth", "full_missing", "full_bad", "close_all", "mixed_table",
    "seek_plain_file", "seek_plain_end", "seek_plain_past", "launch_tape", "after_tape",
]
TAPE_CHECKS = ["it_rom_handle", "it_open", "it_seek", "it_read"]

OPEN, SEEK, READ, CLOSE, OPEN2, READ2, BIG, LAUNCH = range(10, 18)
ENODEV, ENOEXEC, EBADF, EIO, ENOENT = -41, -40, -9, -5, -2


def item(tag):
    """A data item of kind 2 whose payload is 16384 bytes of `tag`."""
    return rimg.data_item(tag * 16384, 2, "ITEM")


def with_subtype(data, subtype):
    out = bytearray(data)
    struct.pack_into("<I", out, 0x48, subtype)
    return reseal(out)


T = item(b"T")
B = item(b"B")


def test_item_calls_on_the_boot_card(board, kernel_image, test_rom, test_holo, tmp_path,
                                     need_mtools):
    good = rimg.data_item(PATTERN, 2, "ITEM")
    sd = make_card(tmp_path / "sd.img", {
        ROM: test_rom("item_calls"),
        HOLO + "ITEM.HTP": good,
        HOLO + "AUDIO.HTP": rimg.data_item(b"\x80" * 8000, 3, "VOICE"),
        HOLO + "KIND9.HTP": with_subtype(good, 9),
        HOLO + "BADCRC.HTP": corrupt(good, -1),
        HOLO + "TAPE.HTP": test_holo("tape"),
        HOLO + "ROMFILE.HTP": make_rom(),
        HOLO + "SHORT.HTP": good[:0x100],
        HOLO + "TRUNC.HTP": good[:-4],
        HOLO + "DIR.HTP/": b"",
        HOLO + "Long item.htp": good,
        "CARD.TXT": b"ABCDEFGH",
    })
    with booted(kernel_image, board, sd=sd) as vm:
        assert_rom_checks(vm, ITEM_CHECKS)
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        tape = [(m["name"], m["ok"]) for m in rom_markers(vm, "tcheck")]
        assert tape == [(n, "1") for n in TAPE_CHECKS], vm.serial
        assert {0x58, 0x64} <= served_syscalls(vm)
        no_exception(vm)


# ---- The tape -------------------------------------------------------------------


def cmd(vm, value, ev):
    """Sends one command of the item_slot ROM and returns its marker."""
    n = len(rom_markers(vm, ev))
    assert vm.script(f"dial {value}", timeout=TIMEOUT).status == "ok"
    return wait_rom(vm, ev, n + 1)[-1]


def rc(vm, value, ev):
    return int(cmd(vm, value, ev)["rc"])


def payload_byte(vm):
    """The first payload byte of the open item: a seek to 0x140 and a read."""
    assert rc(vm, SEEK, "seek") == 0
    m = cmd(vm, READ, "read")
    assert m["rc"] == "8", m
    return int(m["b0"])


def slot_card(tmp_path, test_rom, files=None):
    """The boot card of the slot tests, with `files` in /PIPBOY/HOLO."""
    content = {ROM: test_rom("item_slot"), CFG: slot_cfg()}
    for name, data in (files or {}).items():
        content[HOLO + name] = data
    return make_card(tmp_path / "sd.img", content)


def test_open_looks_on_the_tape_first(board, holo_build, test_rom, tmp_path, need_mtools):
    """The tape shadows the boot card, also with a damaged file."""
    sd = slot_card(tmp_path, test_rom, {"ITEM.HTP": B})
    cards = {0: tape_card(tmp_path, 0, {"ITEM.HTP": T}),
             1: tape_card(tmp_path, 1, {"ITEM.HTP": corrupt(T, 0x20)})}
    with run(holo_build, board, sd, cards) as vm:
        assert rc(vm, OPEN, "open") == 0
        assert payload_byte(vm) == 0x42
        assert rc(vm, CLOSE, "close") == 0
        insert(vm, 0)
        assert rc(vm, OPEN, "open") == 0
        assert payload_byte(vm) == 0x54
        assert rc(vm, CLOSE, "close") == 0
        pull(vm)
        assert rc(vm, OPEN, "open") == 0
        assert payload_byte(vm) == 0x42
        assert rc(vm, CLOSE, "close") == 0
        insert(vm, 1)
        assert rc(vm, OPEN, "open") == ENOEXEC
        pull(vm)
        assert rc(vm, OPEN, "open") == 0
        assert payload_byte(vm) == 0x42
        no_exception(vm)


def test_pull_between_two_reads(board, holo_build, test_rom, tmp_path, need_mtools):
    """A tape handle dies with its tape and stays dead. A boot card handle lives."""
    sd = slot_card(tmp_path, test_rom, {"BOOT.HTP": B})
    with run(holo_build, board, sd, {0: tape_card(tmp_path, 0, {"ITEM.HTP": T})}) as vm:
        insert(vm)
        assert rc(vm, OPEN, "open") == 0
        assert rc(vm, OPEN2, "open2") == 1
        assert payload_byte(vm) == 0x54
        assert rc(vm, READ2, "read2") == 8
        pull(vm)
        assert rc(vm, READ, "read") == ENODEV
        assert rc(vm, SEEK, "seek") == ENODEV
        assert rc(vm, READ2, "read2") == 8
        insert(vm)
        assert rc(vm, READ, "read") == ENODEV
        assert rc(vm, SEEK, "seek") == ENODEV
        assert rc(vm, CLOSE, "close") == 0
        assert rc(vm, CLOSE, "close") == EBADF
        assert rc(vm, OPEN, "open") == 0
        assert payload_byte(vm) == 0x54
        assert not pipos_markers(vm, "holo_kill"), vm.serial
        no_exception(vm)


def test_pull_met_by_a_read(board, holo_build, test_rom, tmp_path, need_mtools):
    """A read that meets the pull returns -PIP_ENODEV and sets REMOVED."""
    sd = slot_card(tmp_path, test_rom)
    with run(holo_build, board, sd, {0: tape_card(tmp_path, 0, {"ITEM.HTP": T})}) as vm:
        insert(vm)
        assert rc(vm, OPEN, "open") == 0
        holo(vm, "readpull")
        assert rc(vm, BIG, "big") == ENODEV
        assert mask(vm) == INS | REM
        assert rc(vm, READ, "read") == ENODEV
        assert rc(vm, CLOSE, "close") == 0
        no_exception(vm)


def test_read_error_with_the_tape_in(board, holo_build, test_rom, tmp_path, need_mtools):
    """A read error with the tape in returns -PIP_EIO and makes the tape bad."""
    sd = slot_card(tmp_path, test_rom)
    with run(holo_build, board, sd, {0: tape_card(tmp_path, 0, {"ITEM.HTP": T})}) as vm:
        insert(vm)
        assert rc(vm, OPEN, "open") == 0
        holo(vm, "readfail")
        assert rc(vm, BIG, "big") == EIO
        assert mask(vm) == INS | BAD
        assert vm.script("state", timeout=TIMEOUT).lines[0].endswith(" slot=bad")
        assert rc(vm, READ, "read") == ENODEV
        assert rc(vm, SEEK, "seek") == ENODEV
        assert rc(vm, CLOSE, "close") == 0
        pull(vm)
        assert mask(vm) == REM
        no_exception(vm)


def test_program_handle_dies_with_the_tape(board, holo_build, test_rom, test_holo, tmp_path,
                                           need_mtools):
    """A program's tape handle dies too. A pull does not end a boot card program."""
    sd = slot_card(tmp_path, test_rom, {"PROG.HTP": test_holo("tape")})
    with run(holo_build, board, sd, {0: tape_card(tmp_path, 0, {"ITEM.HTP": T})}) as vm:
        insert(vm)
        assert rc(vm, OPEN, "open") == 0
        n = len(rom_markers(vm, "launch"))
        assert vm.script(f"dial {LAUNCH}", timeout=TIMEOUT).status == "ok"
        wait_rom(vm, "tape_item", rc=0)
        holo(vm, "pull")
        assert wait_rom(vm, "launch", n + 1)[-1]["rc"] == "41", vm.serial
        assert [m["status"] for m in pipos_markers(vm, "holo_exit")] == ["41"], vm.serial
        assert not pipos_markers(vm, "holo_kill"), vm.serial
        assert rc(vm, READ, "read") == ENODEV
        no_exception(vm)
