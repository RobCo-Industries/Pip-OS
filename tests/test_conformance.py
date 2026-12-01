"""The conformance ROM (conformance/) on the card from `make conformance-card`.

One run answers every prompt through the script channel and turns the
results pages. QEMU plays no sound a person hears, so the "heard" answers
are scripted: they prove the prompts work, not the sound. A second run
uses auto mode and must end by itself.
"""

import os
import shutil
import subprocess
import time

import pytest
from harness.boot import SCRIPT_PORT, boot, is_script_status

from conftest import ROOT
from pipos_helpers import (TIMEOUT, _mtools, abi_syscalls, booted, no_exception, one,
                           pipos_markers, screenshot, wait_markers)
from test_card import check_golden
from test_time import RTC_DEVICE

HW_RTC = 1 << 0     # sys_info hw_flags bits, ABI 1.3
HW_AUDIO = 1 << 2
HW_AUDIO_MID = 1 << 4  # ABI 1.5

PART_OFFSET = 2048 * 512

# (press check, short name) of each button prompt, in order: the one push.
BUTTONS = [("btn_push", "btn_push")]
# The script name of each button.
KEYS = {"btn_push": "dial_push"}
# (check prefix, script prefix) of each dial, in order: list, submenu, tuner.
DIALS = [("list", "dial "), ("sub", "dial 1 "), ("tune", "dial 2 ")]
# The mode selector prompts. The test sets RADIO before the intro answer, so
# the ROM asks from STAT on: (check, script position) in that order.
MODES = [("mode_stat", 0), ("mode_inv", 1), ("mode_data", 2), ("mode_map", 3), ("mode_radio", 4)]

# (call, [check names]) in the order the ROM runs them. "none" holds the
# checks of unknown numbers.
CHECKS = [
    ("draw_line", ["line_drawn", "line_offscreen"]),
    ("draw_point", ["point_drawn", "point_offscreen"]),
    ("draw_text", ["text_width", "text_scale9", "text_scale_first", "text_bad_ptr"]),
    ("clear", ["clear_ok"]),
    ("gfx_info", ["gfx_info_rc", "gfx_info_fields", "gfx_info_bad_ptr"]),
    ("rect", ["rect_filled", "rect_outline", "rect_zero_size", "rect_bad_fill"]),
    ("polyline", ["poly_closed", "poly_count1", "poly_count257", "poly_bad_closed", "poly_bad_ptr"]),
    ("arc", ["arc_circle", "arc_radius0", "arc_start360", "arc_null"]),
    ("blit_1bpp", ["blit1_drawn", "blit1_short_stride", "blit1_bad_data"]),
    ("blit_rgb", ["blitrgb_drawn", "blitrgb_bad_flags", "blitrgb_straddle"]),
    ("set_clip", ["clip_set", "clip_zero_width", "clip_reset"]),
    ("set_color", ["color_set"]),
    ("text_metrics", ["metrics_value", "metrics_scale0", "metrics_bad_ptr"]),
    ("present", ["present_ok"]),
    ("set_font", ["font_system", "font_other"]),
    ("read_buttons", ["buttons_mask"]),
    ("read_dial", ["dial_range", "dial_sub_range", "dial_tune_range", "dial_bad"]),
    ("poll_event", ["poll_empty", "poll_bad_ptr"]),
    ("wait_event", ["wait_zero", "wait_100_rc", "wait_100_time", "wait_range"]),
    ("read_mode", ["mode_range"]),
    ("tone", ["tone_ok", "tone_playing", "tone_freq19", "tone_ms0", "tone_refused_keeps"]),
    ("sample", ["sample_ok", "sample_playing", "sample_len0", "sample_len_first", "sample_bad_ptr"]),
    ("audio_stop", ["stop_ok", "stop_silent", "stop_idle"]),
    ("volume", ["volume_prev", "volume_reads_back", "volume_101", "volume0_status"]),
    ("audio_status", ["status_idle", "status_ends"]),
    ("play_seq", ["seq_ok", "seq_playing", "seq_count0", "seq_bad_note", "seq_bad_plays_none",
                 "seq_null"]),
    ("sample_queue", ["squeue_starts", "squeue_playing", "squeue_chained", "squeue_busy",
                      "squeue_len0", "squeue_len65537", "squeue_bad_ptr", "squeue_still_busy",
                      "squeue_stop", "squeue_stop_silent", "squeue_restarts",
                      "squeue_restart_chains", "squeue_restart_busy"]),
    ("sample_rate", ["rate_start_8000", "rate_prev_37500", "rate_prev_8000", "rate_bad",
                     "rate_bad_zero", "rate_bad_keeps", "rate_while_playing", "rate_plays_on",
                     "rate_tape_starts_8000", "rate_back_after_tape"]),
    ("sound_kind", ["kind_start_sfx", "kind_prev_sfx", "kind_prev_radio", "kind_prev_recordings",
                    "kind_prev_games", "kind_bad_master", "kind_bad_large", "kind_bad_keeps",
                    "kind_while_playing", "kind_plays_on", "kind_tape_starts_games",
                    "kind_back_after_tape"]),
    ("sound_level", ["level_master_reads", "level_radio_reads", "level_sfx_reads",
                     "level_recordings_reads", "level_games_reads", "level_set_prev",
                     "level_set_reads", "level_master_set_prev", "level_master_set_reads",
                     "level_volume_sees_master", "level_master_sees_volume", "level_which5",
                     "level_101", "level_101_keeps", "level_while_playing",
                     "level_while_playing_reads", "level_plays_on", "level_tape_trim_100",
                     "level_tape_trim_again", "level_same_after_tape",
                     "level_restored"]),
    ("sound_store", ["store_ok", "store_again", "store_silent"]),
    ("read_sensor", ["sensor_rtc", "sensor_battery", "sensor_geiger", "sensor_gps", "sensor_accel",
                    "sensor_temp", "sensor_heart", "sensor_7", "sensor_bad_ptr"]),
    ("sensor_available", ["available_rtc", "available_7"]),
    ("get_time", ["time_at_boot", "time_bad_ptr"]),
    ("get_battery", ["battery"]),
    ("ticks_ms", ["ticks_range", "ticks_advance"]),
    ("sleep_ms", ["sleep_rc", "sleep_50", "sleep_range"]),
    ("exit", ["exit_low8", "exit_zero"]),
    ("sys_info", ["sysinfo_rc", "sysinfo_fields", "sysinfo_bad_ptr", "sysinfo_hw_rtc",
                  "sysinfo_hw_audio", "sysinfo_hw_audio_mid", "sysinfo_hw_reserved"]),
    ("mem_info", ["meminfo_rom", "meminfo_straddle"]),
    ("power", ["power_screen_off", "power_screen_on", "power_bad_op"]),
    ("log", ["log_ok", "log_no_nul", "log_bad_ptr"]),
    ("rand", ["rand_range", "rand_varies"]),
    ("set_time", ["set_time_ok", "set_time_reads", "set_time_value"]),
    ("read_save", ["save_read", "save_read_same", "save_read_missing", "save_read_straddle"]),
    ("write_save", ["save_write", "save_too_big", "save_bad_name", "save_name_no_nul"]),
    ("save_info", ["save_info_rc", "save_info_size", "save_info_missing"]),
    ("save_delete", ["save_delete", "save_gone", "save_delete_missing"]),
    ("file_open", ["open_handles", "open_ninth", "open_lower_case", "open_missing", "open_relative",
                  "open_save_dir", "open_folder"]),
    ("file_read", ["read_whole", "read_magic", "read_eof", "read_size0", "read_bad_buf", "read_closed"]),
    ("file_close", ["close_ok", "close_twice", "close_bad"]),
    ("dir_list", ["dir_tape", "dir_root", "dir_past_end", "dir_max0", "dir_file", "dir_bad_out"]),
    ("file_seek", ["seek_start", "seek_reads_again", "seek_end", "seek_end_reads_0", "seek_past_end",
                   "seek_refused_keeps", "seek_closed"]),
    ("holo_enumerate", ["enum_tape", "enum_data_tape", "enum_flags", "enum_max0", "enum_max33",
                        "enum_null"]),
    ("holo_launch", ["launch_tape", "launch_lower_case", "launch_fault", "launch_after_fault",
                    "launch_data_tape", "launch_missing", "launch_bad_name", "launch_null_name",
                    "launch_args_no_nul", "launch_args_99"]),
    ("holo_last_status", ["last_before_launch", "last_status", "last_error"]),
    ("holo_eject_event", ["eject_mask", "eject_ev_tape"]),
    ("holo_open", ["hopen_program", "hopen_reads_file", "hopen_lower_case", "hopen_missing",
                   "hopen_bad_name", "hopen_null", "hopen_ninth", "hopen_data_payload"]),
    ("none", ["unknown_number", "unknown_gap"]),
    *[part for btn, short in BUTTONS
      for part in (("wait_event", [btn]), ("read_buttons", [f"{short}_state", f"{short}_clear"]))],
    *[("read_dial", [f"{d}_clockwise", f"{d}_cw_position", f"{d}_counter", f"{d}_ccw_position"])
      for d, _ in DIALS],
    ("wait_event", ["push_click", "push_long", "push_long_time", "push_long_release"]),
    ("read_mode", [m for m, _ in MODES]),
    ("sound_level", ["volume_up"]),
    ("wait_event", ["volume_no_dial"]),
    ("sound_level", ["volume_down"]),
    ("wait_event", ["light_on", "light_off", "light_no_button", "power_off", "power_on",
                    "power_no_button"]),
    ("holo_launch", ["launch_canceled"]),
    ("holo_last_status", ["last_canceled"]),
    ("holo_launch", ["cancel_delay"]),
    ("read_mode", ["mode_after_tape"]),
    ("tone", ["heard_tone"]),
    ("play_seq", ["heard_tune"]),
    ("sample", ["heard_sample"]),
    ("sample_queue", ["heard_chain"]),
    ("present", ["picture_right"]),
]
NAMES = [n for _, names in CHECKS for n in names]
INTERACTIVE = NAMES[NAMES.index(BUTTONS[0][0]):]

# No sensor, battery or clock chip in QEMU. The clock is unset at boot.
ABSENT = {"sensor_rtc", "sensor_battery", "sensor_geiger", "sensor_gps", "sensor_accel",
          "sensor_temp", "sensor_heart", "time_at_boot", "battery"}

# The keys that answer the ROM. answer_of() in conformance/rom/interact.c
# gives each event its meaning: "key select" is a click of the push, a yes.
# "key up" and "key down" turn the list knob back and on.
YES = "key select"
AGAIN = "key up"
NEXT_PAGE = "key down"
BACK = "key up"
END = "key select"

# The answer the script gives to each prompt. YES is a click. The push is
# held until its _state check shows: it goes down, then up, as two lines.
# It is tapped first: the ROM asks again. AGAIN replays the sample once;
# the answer waits until the trace shows the second start, as a stop before
# then would cancel it.
ANSWERS = {
    **{btn: [f"key {KEYS[btn]}", ("retry", btn), f"key {KEYS[btn]} 1",
             ("wait", f"{short}_state"), f"key {KEYS[btn]} 0"] for btn, short in BUTTONS},
    # A turn the wrong way first: the ROM ignores it but read_dial counts it.
    **{k: v for d, p in DIALS
       for k, v in ((f"{d}_clockwise", [f"{p}-1", f"{p}2"]), (f"{d}_counter", [f"{p}-3"]))},
    # A click, then a long push: held until its time check shows, then let go.
    # A turn of the submenu wheel comes between the press and the release of
    # the click, and before the long push: the ROM ignores it.
    "push_click": ["key dial_push 1", "dial 1 1", "key dial_push 0"],
    "push_long": ["key dial_push 1", "dial 1 1", ("wait", "push_long_time"), "key dial_push 0"],
    **{m: [f"switch 0 {pos}"] for m, pos in MODES},
    # A turn through INV on to DATA, both lines in one write, then back: the
    # ROM may read DATA after the INV event. It waits on past the later
    # position, and the second INV passes.
    "mode_inv": [("burst", ["switch 0 1", "switch 0 2"]), "switch 0 1"],
    # A turn of the list knob first: only a dial the interface lacks fails volume_no_dial.
    "volume_up": ["dial 1", "dial 3 1"], "volume_down": ["dial 3 -1"],
    # Both presses at once: the second one lands in the ROM's 300 ms window
    # after the first, which keeps it for light_off. light_off gets nothing more.
    # A click of the list push goes with the first press: it is no button the light caused.
    "light_on": [YES, "key light", "key light"], "light_off": [],
    # The second press goes out as soon as the power_off check line shows, with
    # no sleep and no wait for the power_on marker. It lands in the 300 ms window
    # or in the hidden prompt's wait, depending on the host. Both must pass.
    "power_off": ["key power", ("wait", "power_off"), "key power"],
    "power_on": [],
    # The tape prints this marker itself: a new position ends it after 1000 ms.
    "tape_mode": ["switch 0 0"],
    "heard_tone": [YES], "heard_tune": [YES],
    "heard_sample": [AGAIN, ("pcm", 2), YES],
    "heard_chain": [YES],
    "picture_right": [YES],
}


@pytest.fixture(scope="session")
def conformance_card(request, kernel_image):
    build = os.path.join(ROOT, request.config.getoption("--build-dir"))
    subprocess.run(["make", "-s", "-C", ROOT, "CI=1", f"BUILD={build}", "conformance-card"],
                   check=True, stdout=subprocess.DEVNULL)
    return os.path.join(build, "conformance.img")


def card_copy(card, tmp_path, auto=False):
    sd = tmp_path / "sd.img"
    shutil.copyfile(card, sd)
    if auto:
        cfg = tmp_path / "CONFORM.CFG"
        cfg.write_bytes(b"auto\n")
        _mtools("mcopy", "-i", f"{sd}@@{PART_OFFSET}", str(cfg), "::PIPBOY/CONFORM.CFG")
    return sd


def conform(vm, ev=None):
    return [m for m in vm.markers()
            if m.get("stage") == "conform" and (ev is None or m.get("ev") == ev)]


def steps(vm):
    return [m for m in conform(vm) if m["ev"] in ("intro", "prompt", "page", "summary")]


# An answered step shows the next one within this. A lost answer waits for
# the ROM's own timeout instead: 30 s for a prompt, 10 minutes for a page.
STEP_S = 10
# More steps than any run has: one intro, a prompt and a page per name at most,
# and the summary twice. A ROM that never reaches the end fails here at once.
MAX_STEPS = 2 * len(NAMES) + 16


def next_step(vm, done, timeout=TIMEOUT):
    """Waits for the prompt, page or summary marker number done + 1."""
    deadline = time.monotonic() + timeout
    while True:
        found = steps(vm)
        if len(found) > done:
            return found[done]
        assert time.monotonic() < deadline, f"no step {done + 1} within {timeout} s\n{vm.serial}"
        time.sleep(0.005)


def wait_conform(vm, ev, name, timeout=STEP_S):
    """Waits for the ev marker of name."""
    deadline = time.monotonic() + timeout
    while not [m for m in conform(vm, ev) if m["name"] == name]:
        assert time.monotonic() < deadline, f"no {ev} {name} within {timeout} s\n{vm.serial}"
        time.sleep(0.005)


def wait_conform_ev(vm, ev, timeout=STEP_S):
    """Waits for an ev marker."""
    deadline = time.monotonic() + timeout
    while not conform(vm, ev):
        assert time.monotonic() < deadline, f"no {ev} within {timeout} s\n{vm.serial}"
        time.sleep(0.005)


def finish_pages(vm, done):
    """From step done + 1, the first page: turns every page, then ends on the summary."""
    for _ in range(MAX_STEPS):
        step = next_step(vm, done)
        done += 1
        key = NEXT_PAGE if step["ev"] == "page" else END
        reply = vm.script(key, timeout=TIMEOUT)
        assert reply.status == "ok", reply
        if step["ev"] == "summary":
            return
    raise AssertionError(f"no summary after {MAX_STEPS} steps\n{vm.serial}")


def wait_check(vm, name):
    wait_conform(vm, "check", name)


def results(vm):
    return [(m["call"], m["name"], m["result"]) for m in conform(vm, "check")]


def hw_flags(vm):
    """sys_info's hw_flags, from the ROM's "conform: board_rev" line."""
    lines = [ln for ln in vm.serial.splitlines() if ln.startswith("conform: board_rev ")]
    assert len(lines) == 1, vm.serial
    return int(lines[0].rsplit(" hw_flags ", 1)[1], 16)


def assert_results(vm, skip, absent=ABSENT):
    got = results(vm)
    assert [n for _, n, _ in got] == NAMES, vm.serial
    assert [(c, n) for c, n, _ in got] == [(c, n) for c, names in CHECKS for n in names]
    assert not [g for g in got if g[2] == "FAIL"], \
        f"failed: {[m for m in conform(vm, 'check') if m['result'] == 'FAIL']}\n{vm.serial}"
    assert {n for _, n, r in got if r == "ABSENT"} == absent, got
    assert {n for _, n, r in got if r == "SKIP"} == skip, got
    # Every call of abi.h has checks of its own.
    assert {c for c, _, _ in got} - {"none"} == set(abi_syscalls().values())
    tape = conform(vm, "tape_check")
    assert tape and all(m["ok"] == "1" for m in tape), tape
    assert "conform: ROM slot text read by the tape\n" in vm.serial
    # The summary shows again after a step back from it: each time the same.
    found = conform(vm, "summary")
    assert found and all(m == found[0] for m in found), found
    summary = found[0]
    assert (summary["total"], summary["fail"], summary["skip"], summary["absent"]) == \
        (str(len(NAMES)), "0", str(len(skip)), str(len(absent))), summary
    assert_pages_show_all(vm, summary)


def assert_pages_show_all(vm, summary):
    """The pages show one row per serial check line, the last check last."""
    lines = len(conform(vm, "check"))
    assert lines == len(NAMES), vm.serial
    assert summary["rows"] == str(lines), summary
    pages = int(summary["pages"])
    shown = conform(vm, "page")[:pages]
    assert [m["n"] for m in shown] == [str(i) for i in range(1, pages + 1)], vm.serial
    # Row numbers run 1 to the last check with no gap from page to page.
    expect = 1
    for m in shown:
        assert m["first"] == str(expect), (m, vm.serial)
        expect = int(m["last"]) + 1
    assert shown[-1]["last"] == str(lines), shown[-1]
    assert shown[-1]["last_name"] == NAMES[-1], shown[-1]


def one_conform(vm, ev):
    found = conform(vm, ev)
    assert len(found) == 1, f"expected one ev={ev}, got {found}\n{vm.serial}"
    return found[0]


def burst(vm, lines):
    """Sends script lines in one write, then waits for a status line of each."""
    start = len(vm.lines(SCRIPT_PORT))
    vm.send("".join(f"{line}\n" for line in lines), port=SCRIPT_PORT)
    deadline = time.monotonic() + TIMEOUT
    while True:
        new = vm.lines(SCRIPT_PORT)[start:]
        status = [ln for ln in new if is_script_status(ln)]
        if len(status) >= len(lines):
            assert all(ln == "ok" or ln.startswith("ok ") for ln in status), status
            return
        assert time.monotonic() < deadline, f"no reply to {lines}\n{new}"
        time.sleep(0.005)


def answer(vm, lines):
    """Sends the answer lines of one prompt."""
    for line in lines:
        if isinstance(line, tuple) and line[0] == "burst":
            burst(vm, line[1])
            continue
        if isinstance(line, tuple) and line[0] == "retry":
            wait_conform(vm, "retry", line[1])
            continue
        if isinstance(line, tuple) and line[0] == "wait":
            wait_check(vm, line[1])
            continue
        if isinstance(line, tuple):
            wait_markers(vm, "audio", count=line[1], timeout=STEP_S, op="pcm", len="8000")
            continue
        reply = vm.script(line, timeout=TIMEOUT)
        assert reply.status == "ok", (line, reply)


def test_conformance_interactive(board, kernel_image, conformance_card, tmp_path, need_mtools):
    sd = card_copy(conformance_card, tmp_path)
    answered = []
    intro = picture = page1 = summary = None
    # booted() waits for ev=ready, which comes after the ROM ends.
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        # Each answer goes out as soon as its marker shows, with no screenshot
        # first except on page 1 and the summary, which have goldens. The ROM
        # drops stale events before it shows a screen, never after its marker,
        # so every answer counts and the next step comes within STEP_S.
        done = 0
        timeout = TIMEOUT
        for _ in range(MAX_STEPS):
            step = next_step(vm, done, timeout)
            done += 1
            timeout = STEP_S
            if step["ev"] == "intro":
                intro = screenshot(vm, tmp_path)
                # RADIO first, so the mode prompts start at STAT every run.
                reply = vm.script(f"switch 0 {MODES[-1][1]}", timeout=TIMEOUT)
                assert reply.status == "ok", reply
                reply = vm.script(YES, timeout=TIMEOUT)
                assert reply.status == "ok", reply
            elif step["ev"] == "prompt":
                answered.append(step["name"])
                if step["name"] == "picture_right":
                    picture = screenshot(vm, tmp_path)
                answer(vm, ANSWERS[step["name"]])
            elif step["ev"] == "page":
                if step["n"] == "1":
                    page1 = screenshot(vm, tmp_path)
                reply = vm.script(NEXT_PAGE, timeout=TIMEOUT)
                assert reply.status == "ok", reply
            elif summary is None:
                # Back to the last page once, then forward to the summary again.
                summary = screenshot(vm, tmp_path)
                reply = vm.script(BACK, timeout=TIMEOUT)
                assert reply.status == "ok", reply
            else:
                reply = vm.script(END, timeout=TIMEOUT)
                assert reply.status == "ok", reply
                break
        else:
            raise AssertionError(f"no end after {MAX_STEPS} steps\n{vm.serial}")
        vm.wait_for("@RC stage=pipos ev=rom_exit ", timeout=TIMEOUT)
        vm.wait_for("@RC stage=pipos ev=ready ", timeout=TIMEOUT)
        assert answered == list(ANSWERS), answered
        assert one_conform(vm, "intro_answer")["start"] == "1", vm.serial
        assert not conform(vm, "screen_on"), vm.serial
        assert_results(vm, skip=set())
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        assert [m["name"] for m in conform(vm, "retry")] == ["btn_push"], vm.serial
        # The 1 s sample: once with its prompt, once more for AGAIN.
        assert len([m for m in pipos_markers(vm, "audio")
                    if m.get("op") == "pcm" and m.get("len") == "8000"]) == 2, vm.serial
        pages = int(conform(vm, "page")[0]["of"])
        assert [m["n"] for m in conform(vm, "page")] == \
            [str(i) for i in range(1, pages + 1)] + [str(pages)], vm.serial
        assert [m["ev"] for m in steps(vm)][-pages - 3:] == \
            ["page"] * pages + ["summary", "page", "summary"], vm.serial
        no_exception(vm)
    # After the results, so a FAIL shows its serial line first.
    check_golden(intro, "conform_intro")
    check_golden(picture, "conform_picture")
    check_golden(page1, "conform_page1")
    check_golden(summary, "conform_summary")


# A prompt the script leaves unanswered waits this long for the ROM's SKIP.
PROMPT_S = 30 + STEP_S


def test_conformance_missed_power_on(board, kernel_image, conformance_card, tmp_path,
                                     need_mtools):
    """The second power click never comes: power_on is SKIP, the ROM turns
    the screen on itself and says so, then goes on to the tape prompt."""
    if board not in ("raspi0", "raspi2b"):
        pytest.skip("the missed prompt is the same on every board")
    sd = card_copy(conformance_card, tmp_path)
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        done = 0
        timeout = TIMEOUT
        for _ in range(MAX_STEPS):
            step = next_step(vm, done, timeout)
            done += 1
            timeout = STEP_S
            if step["ev"] == "intro":
                reply = vm.script(f"switch 0 {MODES[-1][1]}", timeout=TIMEOUT)
                assert reply.status == "ok", reply
                reply = vm.script(YES, timeout=TIMEOUT)
                assert reply.status == "ok", reply
                continue
            assert step["ev"] == "prompt", step
            if step["name"] == "power_on":
                break
            # The first press only: the second one would answer power_on.
            answer(vm, ["key power"] if step["name"] == "power_off" else ANSWERS[step["name"]])
        else:
            raise AssertionError(f"no power_on prompt\n{vm.serial}")
        wait_conform(vm, "check", "power_on", timeout=PROMPT_S)
        assert [r for _, n, r in results(vm) if n == "power_on"] == ["SKIP"], vm.serial
        wait_conform(vm, "screen_on", "power_on")
        assert [m["name"] for m in conform(vm, "screen_on")] == ["power_on"], vm.serial
        reply = vm.script("screen", timeout=TIMEOUT)
        assert reply.lines == ["state=on"], reply
        assert next_step(vm, done, STEP_S)["name"] == "tape_mode", vm.serial
        assert not [g for g in results(vm) if g[2] == "FAIL"], vm.serial
        no_exception(vm)


def test_conformance_missed_light_on(board, kernel_image, conformance_card, tmp_path,
                                     need_mtools):
    """No flashlight press comes: light_on is SKIP after its 30 s, light_off
    and light_no_button are SKIP at once with no second wait, the ROM turns
    the screen on itself, then goes on to the power prompt."""
    if board not in ("raspi0", "raspi2b"):
        pytest.skip("the missed prompt is the same on every board")
    sd = card_copy(conformance_card, tmp_path)
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        done = 0
        timeout = TIMEOUT
        for _ in range(MAX_STEPS):
            step = next_step(vm, done, timeout)
            done += 1
            timeout = STEP_S
            if step["ev"] == "intro":
                reply = vm.script(f"switch 0 {MODES[-1][1]}", timeout=TIMEOUT)
                assert reply.status == "ok", reply
                reply = vm.script(YES, timeout=TIMEOUT)
                assert reply.status == "ok", reply
                continue
            assert step["ev"] == "prompt", step
            if step["name"] == "light_on":
                break
            answer(vm, ANSWERS[step["name"]])
        else:
            raise AssertionError(f"no light_on prompt\n{vm.serial}")
        wait_conform(vm, "check", "light_on", timeout=PROMPT_S)
        # The next prompt within STEP_S: light_off waited for nothing.
        assert next_step(vm, done, STEP_S)["name"] == "power_off", vm.serial
        assert [(n, r) for _, n, r in results(vm) if n.startswith("light_")] == \
            [("light_on", "SKIP"), ("light_off", "SKIP"), ("light_no_button", "SKIP")], vm.serial
        assert "name=light_off" not in "".join(
            ln for ln in vm.serial.splitlines() if "ev=prompt" in ln), vm.serial
        assert [m["name"] for m in conform(vm, "screen_on")] == ["light_off"], vm.serial
        assert not [g for g in results(vm) if g[2] == "FAIL"], vm.serial
        no_exception(vm)


def test_conformance_auto(board, kernel_image, conformance_card, tmp_path, need_mtools):
    """Auto mode: no prompt, every interactive check SKIP, the run ends by itself."""
    sd = card_copy(conformance_card, tmp_path, auto=True)
    with booted(kernel_image, board, sd=sd) as vm:
        assert not conform(vm, "prompt"), vm.serial
        assert one_conform(vm, "start")["mode"] == "auto"
        assert_results(vm, skip=set(INTERACTIVE))
        # The card's PIPOS.CFG leaves system_sound off: PIP_HW_AUDIO_MID clear.
        assert hw_flags(vm) == HW_AUDIO, vm.serial
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)


def test_conformance_auto_sound(board, kernel_image, conformance_card, tmp_path, need_mtools):
    """Auto mode with [audio] system_sound = yes: the rest ramp reaches its
    end at boot, so sys_info sets PIP_HW_AUDIO_MID. The card's own
    PIPOS.CFG leaves the sound off, and test_conformance_auto sees it clear."""
    sd = card_copy(conformance_card, tmp_path, auto=True)
    cfg = tmp_path / "PIPOS.CFG"
    cfg.write_bytes(b"[audio]\nvolume = 80\nbeep = yes\nsystem_sound = yes\n")
    _mtools("mcopy", "-o", "-i", f"{sd}@@{PART_OFFSET}", str(cfg), "::PIPBOY/PIPOS.CFG")
    with booted(kernel_image, board, sd=sd) as vm:
        assert not pipos_markers(vm, "sound"), vm.serial
        assert_results(vm, skip=set(INTERACTIVE))
        assert hw_flags(vm) == HW_AUDIO | HW_AUDIO_MID, vm.serial
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)


def test_conformance_auto_rtc(board, kernel_image, conformance_card, tmp_path, need_mtools):
    """Auto mode with QEMU's clock chip: sys_info sets PIP_HW_RTC and get_time
    returns a time at boot, so the clock checks pass instead of ABSENT."""
    sd = card_copy(conformance_card, tmp_path, auto=True)
    with booted(kernel_image, board, sd=sd, extra_args=RTC_DEVICE) as vm:
        assert one(vm, "clock")["rtc"] == "present", vm.serial
        assert_results(vm, skip=set(INTERACTIVE), absent=ABSENT - {"sensor_rtc", "time_at_boot"})
        assert hw_flags(vm) == HW_RTC | HW_AUDIO, vm.serial
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)


@pytest.fixture(scope="session")
def pwm_kernel_image(request, robco_build):
    """The kernel with the PWM audio backend forced. On raspi0 and raspi1ap
    QEMU's PWM registers abort, so audio_init() returns AUDIO_ERR_NO_PWM and
    stays on the trace backend. On raspi2b and raspi3b PWM starts."""
    path = os.path.join(ROOT, request.config.getoption("--build-dir"), "audio-pwm")
    return robco_build(ROOT, flags=(f"BUILD={path}",
                                    "EXTRA_CFLAGS=-Isdk/include -DROBCO_AUDIO_BACKEND=1"),
                       image=os.path.join(path, "pipos.img"))


def test_conformance_auto_audio_fallback(board, pwm_kernel_image, conformance_card, tmp_path,
                                         need_mtools):
    """Auto mode when audio_init() fails but a backend still plays: the sound
    calls work, so sys_info sets PIP_HW_AUDIO and every check passes."""
    sd = card_copy(conformance_card, tmp_path, auto=True)
    with booted(pwm_kernel_image, board, sd=sd) as vm:
        init = one(vm, "audio_init")
        if board in ("raspi0", "raspi1ap"):
            assert (init["rc"], init["backend"]) == ("-5", "trace"), vm.serial
        else:
            assert (init["rc"], init["backend"]) == ("0", "pwm"), vm.serial
        assert_results(vm, skip=set(INTERACTIVE))
        assert hw_flags(vm) == HW_AUDIO, vm.serial
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)


def test_conformance_skip_interactive(board, kernel_image, conformance_card, tmp_path,
                                      need_mtools):
    """HOLD on the intro: no prompt, every interactive check SKIP."""
    if board not in ("raspi0", "raspi2b"):
        pytest.skip("the skip path is the same on every board")
    sd = card_copy(conformance_card, tmp_path)
    with boot(kernel_image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        next_step(vm, 0)
        assert steps(vm)[0]["ev"] == "intro", vm.serial
        reply = vm.script("key back", timeout=TIMEOUT)
        assert reply.status == "ok", reply
        wait_conform_ev(vm, "intro_answer")
        assert one_conform(vm, "intro_answer")["start"] == "0", vm.serial
        finish_pages(vm, 1)
        vm.wait_for("@RC stage=pipos ev=ready ", timeout=TIMEOUT)
        assert not conform(vm, "prompt"), vm.serial
        assert one_conform(vm, "start")["mode"] == "interactive"
        assert_results(vm, skip=set(INTERACTIVE))
        assert one(vm, "rom_exit")["status"] == "0", vm.serial
        no_exception(vm)
