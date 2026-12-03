"""Boots without a card: boot text, rescue screen, markers, beep, golden screen, commands, RTC.

Set PIPOS_UPDATE_GOLDEN=1 to rewrite tests/golden/boot_nocard.png from the
current run instead of comparing against it.
"""

import os

from PIL import Image

from harness.boot import parse_markers

from pipos_helpers import (SCHEME_BG, TIMEOUT, booted, config_summary, dump, dump_reply,
                           no_exception, one, pipos_markers, screenshot, wait_markers)

GOLDEN = os.path.join(os.path.dirname(os.path.abspath(__file__)), "golden",
                      "boot_nocard.png")
RTC_DEVICE = ["-device", "ds1338,bus=i2c-bus.1,address=0x68"]

BOOT_TEXT = [
    "*************** PIP-OS(R) V7.1.0.8 ***************",
    "COPYRIGHT 2075 ROBCO IND.",
    "**************************************************",
    "",
    "LOADER V1.1",
    "EXEC VERSION 41.10",
    "64K RAM SYSTEM",
    "38911 BYTES FREE",
    "NO HOLOTAPE FOUND",
    "ROM(1) NOT LOADED: NO SD CARD",
    "",
    "**************************************************",
    "PIP-OS KERNEL INITIALIZED",
    "PIP-OS READY",
    "**************************************************",
]

# With no ROM the rescue screen replaces the boot text on the console.
RESCUE_TEXT = [
    "PIP-OS RESCUE START",
    "OPENED BY: ROM NOT USABLE",
    "ROM(1): NO SD CARD",
    "PIPOS.CFG: NO SD CARD",
    "STORED LEVELS: NONE",
    "",
    "> RESTART",
    "",
    "TURN TO MOVE, PUSH TO CHOOSE",
]


def test_no_card(board, kernel_image):
    with booted(kernel_image, board) as vm:
        boot = one(vm, "boot")
        assert boot["soc"].startswith("bcm") and boot["midr"].startswith("0x"), vm.serial
        assert one(vm, "mmu")["on"] == "1"
        assert one(vm, "tick")["hz"] == "100"
        assert int(one(vm, "heap")["size"]) > 0
        assert one(vm, "card")["rc"] == "nocard"
        cfg = config_summary(vm)
        assert (cfg["rc"], cfg["scheme"], cfg["line_delay_ms"]) == ("nocard", "green", "0")
        rom = one(vm, "rom")
        assert (rom["rc"], rom["name"], rom["version"]) == ("io", "-", "-"), vm.serial
        assert one(vm, "holo")["count"] == "0"
        assert one(vm, "ready")["rom"] == "0"
        assert not pipos_markers(vm, "jump")
        rng = one(vm, "rng")
        assert rng["rc"] == "0", vm.serial
        assert rng["us"].isdigit() and rng["wait_us"].isdigit(), vm.serial
        assert int(rng["wait_us"]) <= int(rng["us"]), vm.serial
        assert vm.serial.index(" ev=rng ") < vm.serial.index(" ev=ready "), vm.serial

        lines = dump_reply(vm)
        rows = [line[1:] for line in lines if line.startswith("|")]
        assert rows[:len(RESCUE_TEXT)] == RESCUE_TEXT, rows
        assert not any(rows[len(RESCUE_TEXT):]), rows
        assert one(vm, "rescue")["why"] == "rom", vm.serial
        screen, end = parse_markers("\n".join([lines[0], lines[-1], ""]))
        assert (screen["ev"], screen["scheme"]) == ("screen", "green"), lines
        assert end["ev"] == "screen_end", lines
        # The boot text reached the console first, and the UART.
        for line in BOOT_TEXT:
            assert line + "\n" in vm.serial
        no_exception(vm)


def test_input_backends_start(board, kernel_image):
    with booted(kernel_image, board) as vm:
        inp = one(vm, "input")
        # QEMU has no mini UART pins to mux, so every backend starts.
        assert (inp["gpio"], inp["serial"], inp["mini"], inp["script"]) == ("0", "0", "0", "0")


def test_power_on_beep(board, kernel_image):
    with booted(kernel_image, board) as vm:
        init = one(vm, "audio_init")
        assert (init["rc"], init["backend"]) == ("0", "trace"), vm.serial
        tone = wait_markers(vm, "audio", op="tone")[0]
        assert (tone["hz"], tone["vol"]) == ("1000", "100")
        wait_markers(vm, "audio", op="stop")
        no_exception(vm)


def test_golden_screen_no_card(board, kernel_image, tmp_path):
    with booted(kernel_image, board) as vm:
        dump(vm)
        img = screenshot(vm, tmp_path)
    assert img.getpixel((639, 479)) == SCHEME_BG["green"]
    if os.environ.get("PIPOS_UPDATE_GOLDEN"):
        os.makedirs(os.path.dirname(GOLDEN), exist_ok=True)
        img.save(GOLDEN)
    with Image.open(GOLDEN) as golden:
        assert golden.convert("RGB").tobytes() == img.tobytes(), f"screen differs from {GOLDEN}"


def test_panic_path(board, kernel_image):
    with booted(kernel_image, board) as vm:
        # A panic never answers, so send the line instead of vm.script().
        vm.send("panic requested by the test\n", port=1)
        vm.wait_for("ev=panic", timeout=TIMEOUT, line=True)
        panic = one(vm, "panic")
        assert panic["msg"] == "requested_by_the_test", vm.serial


def test_state_command(board, kernel_image):
    with booted(kernel_image, board) as vm:
        reply = vm.script("state", timeout=TIMEOUT)
        assert reply.status == "ok" and len(reply.lines) == 1, reply
        state = dict(field.split("=") for field in reply.lines[0].split())
        assert (state["ready"], state["rom"]) == ("1", "0"), reply
        assert int(state["heap_free"]) > 0, reply


def test_unknown_command(board, kernel_image):
    with booted(kernel_image, board) as vm:
        assert vm.script("panic", timeout=TIMEOUT) == ("err unknown command", [])
        assert vm.script("dump now", timeout=TIMEOUT) == ("err unknown command", [])
        no_exception(vm)


def test_rtc_seeds_clock(board, kernel_image):
    with booted(kernel_image, board, extra_args=RTC_DEVICE) as vm:
        clock = one(vm, "clock")
        assert clock["rtc"] == "present", vm.serial
        assert clock["time"].startswith("20"), vm.serial


def test_no_rtc(board, kernel_image):
    with booted(kernel_image, board) as vm:
        clock = one(vm, "clock")
        assert (clock["rtc"], clock["time"]) == ("absent", "unset"), vm.serial
