"""The input calls with the input test ROM (tests/roms/input.c).

The test injects events on the script channel (`key <name> [1|0]`,
`dial <n>`) and on the console. The ROM prints ev=ph_<name> when it is
ready for the next step. Every injected line waits for its "ok" or "err"
reply, and every phase waits for its marker, so no event can reach the
wrong phase.

The kernel reads the UARTs only when it polls. One step puts bytes in the
UART FIFOs while nothing polls, so that one poll reads them all: before
the ROM starts (the boot screen).
The mini UART FIFO holds 8 bytes and the console FIFO 16, so each of
these steps sends at most that much. Bytes beyond a FIFO wait in QEMU and
come in at some later poll.
"""

import re

from pipos_helpers import (TIMEOUT, assert_rom_checks, config, make_card, no_exception, one,
                           rom_markers)

from harness.boot import SCRIPT_PORT, boot, is_script_status, parse_markers

CHECKS = [
    # start
    "dial_boot", "dial_sub_boot", "dial_tune_boot", "dial_bad", "dial_bad_big", "mode_boot",
    "buttons_boot", "poll_empty", "poll_empty_untouched", "wait0_empty",
    "wait0_untouched", "wait_short", "wait_short_untouched", "wait_short_not_short",
    "wait_short_not_long", "wait_range_first", "wait_range_last", "wait_range_untouched",
    "wait_range_before_fault",
    # faults
    "poll_kernel", "poll_null", "poll_mmio1", "poll_mmio2", "wait_kernel", "wait_null_forever",
    "wait_mmio_timed", "poll_straddle", "wait_straddle", "straddle_intact",
    # sequence
    "seq_rc", "dial_seq", "dial_sub_seq", "dial_tune_seq", "mode_seq", "buttons_seq",
    # dial
    "dial_back_rc", "dial_back_value", "dial_back", "dial_big_rc", "dial_big",
    # timed
    "timed_rc", "timed_waited", "timed_early", "timed_event", "max_rc", "max_waited",
    "max_event",
    # overflow
    "overflow_count", "overflow_first", "overflow_last_dial", "overflow_in_order",
    "overflow_last_type", "overflow_last_code", "overflow_last_value", "overflow_empty",
    # stamp
    "stamp_rc", "stamp_not_before", "stamp_not_after",
    # click
    "click_events", "click_time", "click_quiet",
    # hold
    "hold_press", "hold_down", "hold_long", "hold_not_early", "hold_not_late",
    "hold_still_down", "hold_no_repeat",
    # hold_release
    "hold_release", "hold_up", "hold_no_click",
    # flood
    "flood_count", "flood_first", "flood_pattern", "flood_last_type", "flood_last_value",
    "flood_released",
]

# Before the ROM starts: Enter on the console (select, pressed and
# released) and one 7-byte script line. Each fits its FIFO. The kernel's
# ev=key markers show the raw input.
EARLY_CONSOLE = "\r"
EARLY_LINE = "dial 2"
EARLY = [("key", "select", "1"), ("key", "select", "0"), ("dial", "0", "2")]

# Every development key and control line, kept and dropped mixed: f1,
# "x", "ab", dial 3, a repeated position and position 7 reach no image.
# One more "key up", "key left" and "char [" than their opposites, so each
# dial's position counts the development keys.
SEQ_LINES = ["key up", "key up", "key down", "key left", "key left", "key right", "key f1",
             "char x", "char [", "char [", "char ]", "key select", "key dial_push", "text ab", "dial 3", "dial 1 -2",
             "dial 2 5", "switch 0 2", "switch 0 2", "char 4", "switch 0 7", "key back"]
# (type, code, value): 1 button, 2 dial, 4 mode. Button values: 0 release,
# 1 press, 2 long push, 3 click.
SEQ_EVENTS = [(2, 0, -1), (2, 0, -1), (2, 0, 1), (2, 1, -1), (2, 1, -1), (2, 1, 1),
              (2, 2, -1), (2, 2, -1), (2, 2, 1),
              (1, 0, 1), (1, 0, 0), (1, 0, 3), (1, 0, 1), (1, 0, 0), (1, 0, 3),
              (2, 0, 3), (2, 1, -2), (2, 2, 5), (4, 0, 2), (4, 0, 3),
              (1, 0, 1), (1, 0, 2), (1, 0, 0)]
LONG_PUSH_MS = 600

# The flood phase: 16 Enter bytes are 32 library events in 16 bytes. Then
# "dial 1" (7 bytes) is the 33rd: RobCo-Core's queue drops its oldest
# event, the first press, and keeps the newest 32.
FLOOD_CONSOLE = "\r" * 16
FLOOD_LINE = "dial 1"


def script_ok(vm, line):
    reply = vm.script(line, timeout=TIMEOUT)
    assert reply.status == "ok", (line, reply)
    return reply


def at_phase(vm, name):
    vm.wait_for(f"@RC stage=testrom ev=ph_{name}\n", timeout=TIMEOUT)


def key_markers_before_jump(vm):
    """(type, code, value) of each ev=key marker the kernel printed before ev=jump."""
    text = vm.serial
    jump = text.index("@RC stage=pipos ev=jump ")
    return [(m["type"], m["code"], m["value"]) for m in parse_markers(text[:jump])
            if m.get("stage") == "pipos" and m.get("ev") == "key"]


def test_input_calls(board, kernel_image, test_rom, tmp_path, need_mtools):
    # A slow boot screen: the early bytes reach the UART FIFOs long before
    # the kernel drains them at image start.
    sd = make_card(tmp_path / "sd.img", {"PIPBOY/ROM1.ROM": test_rom("input"),
                                         "PIPBOY/PIPOS.CFG": config(delay=150, beep="no")})
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        vm.wait_for("ev=input ", timeout=TIMEOUT)
        vm.send(EARLY_CONSOLE)
        # The reply comes from the kernel's drain at image start.
        script_ok(vm, EARLY_LINE)
        vm.wait_for("@RC stage=pipos ev=jump ", timeout=TIMEOUT)
        early = key_markers_before_jump(vm)
        assert early == EARLY, (
            "the early input did not reach the UART FIFOs before the ROM started: "
            f"the boot screen was too short on this host. Taken before ev=jump: {early}\n"
            f"{vm.serial}")

        at_phase(vm, "seq")
        # Only the ROM's wait_event polls now: the kernel's commands still answer.
        assert script_ok(vm, "state").lines[0].startswith("ready=0 rom=1"), vm.serial
        for line in SEQ_LINES:
            script_ok(vm, line)

        at_phase(vm, "dial")
        script_ok(vm, "dial -10")
        at_phase(vm, "dial2")
        script_ok(vm, "dial 1000000")

        # The kernel reads "wait" inside the ROM's wait_event and holds the
        # next line back 300 ms: the ROM checks that its wait blocked that long.
        at_phase(vm, "timed")
        script_ok(vm, "wait 300")
        script_ok(vm, "dial 1")
        at_phase(vm, "max")
        script_ok(vm, "wait 300")
        script_ok(vm, "dial -1")

        at_phase(vm, "overflow")
        for i in range(1, 41):
            script_ok(vm, f"dial {i}")
        script_ok(vm, "switch 0 1")

        at_phase(vm, "stamp")
        script_ok(vm, "dial 1")

        # A press and a release: the click follows the release.
        at_phase(vm, "click")
        script_ok(vm, "key dial_push")
        # Held: one long push by time, no repeat, and no click at the release.
        at_phase(vm, "hold")
        script_ok(vm, "key dial_push 1")
        at_phase(vm, "hold_release")
        script_ok(vm, "key dial_push 0")

        at_phase(vm, "flood")
        # The ROM spins without polling. Its next poll reads both FIFOs in one
        # pass, the console first: the dial step drops the oldest event.
        vm.send(FLOOD_CONSOLE)
        reply = vm.script(FLOOD_LINE, timeout=TIMEOUT)
        assert reply.status == "ok dropped", (
            "the flood bytes did not all reach the UART FIFOs while the ROM spun: "
            f"{reply}\n{vm.serial}")

        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        assert_rom_checks(vm, CHECKS)
        assert one(vm, "rom_exit")["status"] == "0", vm.serial

        events = rom_markers(vm, "event")
        assert [(int(m["type"]), int(m["code"]), int(m["value"])) for m in events] \
            == SEQ_EVENTS, vm.serial
        times = [int(m["time"]) for m in events]
        assert times == sorted(times) and times[0] > 0, times
        # Each click has the time of its release.
        for i, (t, c, v) in enumerate(SEQ_EVENTS):
            if (t, v) == (1, 3):
                assert times[i] == times[i - 1], (i, times)
        # The long push comes the hold time or more after its press.
        long_at = SEQ_EVENTS.index((1, 0, 2))
        assert times[long_at] - times[long_at - 1] >= LONG_PUSH_MS, times
        no_exception(vm)


# ---- input that RobCo-Core's queue drops while an image runs --------------

LOST_ROUNDS = 8
FLOOD = "text " + "x" * 100


def wait_count(vm, text, count, port=0):
    """Waits until `text` shows up `count` times on a serial port."""
    vm.wait_for(re.compile("(?:.*?" + re.escape(text) + "){%d}" % count, re.S),
                timeout=TIMEOUT, port=port)


def replies(vm):
    return sum(1 for line in vm.lines(SCRIPT_PORT) if is_script_status(line))


def test_lost_input(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A switch event or a release of the push that RobCo-Core's queue drops.

    The push is down, then the ROM spins 1 s while the script FIFO gets a
    long "text" line, "switch 0 <p>", "key dial_push 0" and another long
    line. Each "text" line pushes 100 events at once. When the second one
    comes before the kernel took the switch and the release, the queue
    drops both. The kernel then reads the library's state: the mode
    changes with one event, and the push ends with a release, no click and
    no long push. The hold time is 2 s, so a long push can only come from
    the lost release. The host decides when the bytes come, so the test
    runs rounds until one drops each event. A round that kept the switch
    event must give the same mode, and one that kept the release a click.
    """
    lost_rounds(board, kernel_image, test_rom, tmp_path, mode_key=None)


def test_mode_key_after_lost_switch(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A mode key after a switch event that RobCo-Core's queue drops.

    The rounds of test_lost_input, with "char 4" after the second long
    line. The key comes after the switch event, so its mode 3 must stay
    whether the switch event was dropped or not.
    """
    lost_rounds(board, kernel_image, test_rom, tmp_path, mode_key=4)


def lost_rounds(board, kernel_image, test_rom, tmp_path, mode_key):
    sd = make_card(tmp_path / "sd.img", {
        "PIPBOY/ROM1.ROM": test_rom("lost_input"),
        "PIPBOY/PIPOS.CFG": config(beep="no", extra="[input]\nlong_push_ms = 2000\n")})
    lost = {"switch": 0, "release": 0}
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        for n in range(LOST_ROUNDS):
            pos = 1 + n % 2
            wait_count(vm, "@RC stage=testrom ev=ph_press\n", n + 1)
            script_ok(vm, "key dial_push 1")
            wait_count(vm, "@RC stage=testrom ev=ph_flood\n", n + 1)
            start = vm.serial.rindex("@RC stage=testrom ev=ph_flood")
            before = replies(vm)
            lines = [FLOOD, f"switch 0 {pos}", "key dial_push 0", FLOOD]
            if mode_key is not None:
                lines.append(f"char {mode_key}")
            vm.send("\n".join(lines) + "\n", port=SCRIPT_PORT)
            wait_count(vm, "@RC stage=testrom ev=ph_fresh\n", n + 1)
            marks = [m for m in parse_markers(vm.serial[start:])
                     if m.get("stage") in ("pipos", "testrom")]
            switch_kept = any(m.get("ev") == "key" and m.get("type") == "switch"
                              and m.get("value") == str(pos) for m in marks)
            release_kept = any(m.get("ev") == "key" and m.get("code") == "dial_push"
                               and m.get("value") == "0" for m in marks)
            lost["switch"] += not switch_kept
            lost["release"] += not release_kept
            got = rom_markers(vm, "round")[n]
            state = (got["mode"], got["mode_events"], got["mode_last"], got["press"],
                     got["long"], got["release"], got["click"], got["buttons"])
            want = (str(pos), "1", str(pos), "0", "0", "1", "1" if release_kept else "0", "0")
            if mode_key is not None:
                mode = str(mode_key - 1)
                want = (mode, "2" if switch_kept else "1", mode) + want[3:]
            assert state == want, (n, switch_kept, release_kept, got, marks)

            all_ok = re.compile(r"(?:.*?^ok[^\n]*\n){%d}" % (before + len(lines)), re.S | re.M)
            vm.wait_for(all_ok, timeout=TIMEOUT, port=SCRIPT_PORT)
            script_ok(vm, "key dial_push")
            wait_count(vm, "@RC stage=testrom ev=ph_next\n", n + 1)
            fresh = rom_markers(vm, "fresh")[n]
            assert (fresh["a"], fresh["b"], fresh["c"]) == ("1", "0", "3"), (n, fresh, marks)
            done = lost["switch"] and lost["release"]
            script_ok(vm, "dial -1" if done or n == LOST_ROUNDS - 1 else "dial 1")
            if done:
                break
        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        no_exception(vm)
    print(f"lost input test: {n + 1} rounds, lost {lost}")
    assert lost["switch"] and lost["release"], (
        f"no round of {LOST_ROUNDS} dropped both kinds of event: the second line never "
        f"came before the kernel took them on this host. Lost: {lost}\n{vm.serial}")
    assert one(vm, "rom_exit")["status"] == "0", vm.serial


def press_kept(text):
    return any(m.get("stage") == "pipos" and m.get("ev") == "key"
               and m.get("code") == "dial_push" and m.get("value") == "1"
               for m in parse_markers(text))


def send_press(vm):
    """A long line, the press of the push and another long line, and their replies."""
    before = replies(vm)
    lines = [FLOOD, "key dial_push 1", FLOOD]
    vm.send("\n".join(lines) + "\n", port=SCRIPT_PORT)
    all_ok = re.compile(r"(?:.*?^ok[^\n]*\n){%d}" % (before + len(lines)), re.S | re.M)
    vm.wait_for(all_ok, timeout=TIMEOUT, port=SCRIPT_PORT)


def test_lost_press(board, kernel_image, test_rom, tmp_path, need_mtools):
    """A press of the push that RobCo-Core's queue drops while the push stays held.

    While the ROM spins, the script FIFO gets a long "text" line, "key
    dial_push 1" and another long line. When the second line comes before
    the kernel took the press, the queue drops it. The kernel then reads the library's state: the push is
    down there, so it takes a press when it notices. The image gets a
    press, a long push after the hold time of 1 s and, once the test lets
    go, a release, in that order. The test runs rounds until one drops the
    press. A round that kept it must give the same events.
    """
    sd = make_card(tmp_path / "sd.img", {
        "PIPBOY/ROM1.ROM": test_rom("lost_press"),
        "PIPBOY/PIPOS.CFG": config(beep="no", extra="[input]\nlong_push_ms = 1000\n")})
    lost = 0
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        for n in range(LOST_ROUNDS):
            wait_count(vm, "@RC stage=testrom ev=ph_spin\n", n + 1)
            start = vm.serial.rindex("@RC stage=testrom ev=ph_spin")
            send_press(vm)
            wait_count(vm, "@RC stage=testrom ev=ph_long\n", n + 1)
            kept = press_kept(vm.serial[start:])
            lost += not kept
            script_ok(vm, "key dial_push 0")
            wait_count(vm, "@RC stage=testrom ev=ph_next\n", n + 1)
            got = rom_markers(vm, "round")[n]
            # 2, 3, 1: PIP_EV_PRESS, PIP_EV_LONG and PIP_EV_RELEASE, each plus 1.
            assert got["seq"] == "231", (n, kept, got, vm.serial[start:])
            assert int(got["held"]) >= 1000, (n, kept, got)
            script_ok(vm, "dial -1" if lost or n == LOST_ROUNDS - 1 else "dial 1")
            if lost:
                break
        vm.wait_for("ev=rom_exit", timeout=TIMEOUT, line=True)
        no_exception(vm)
    print(f"lost press test: {n + 1} rounds, lost {lost}")
    assert lost, (f"no round of {LOST_ROUNDS} dropped the press: the line never came "
                  f"before the kernel took it on this host.\n{vm.serial}")
    assert one(vm, "rom_exit")["status"] == "0", vm.serial
