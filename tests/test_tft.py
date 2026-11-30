"""The SPI panel backend in QEMU.

QEMU models the SPI0 controller but no panel: writes go out, every byte
read is 0, so tft_read_id() reports no panel. The test build
(-DPIPOS_TFT_TEST) taps every byte sent with its DC level. It prints one
ev=tft_send marker per send with the rectangle, the byte count and a
CRC-32 of the stream, and answers the tftdump script command with the
whole transcript since tft_init(). build/host/panel_model feeds it to
RobCo-Core's ILI9341 model, and the tests compare the panel picture with
the HDMI screenshot of the same frame.

What this cannot check: a real panel, its timing, orientation and colour
order. Nothing here ran on hardware.
"""

import os
import subprocess
import time
import zlib

import pytest
from PIL import Image

from harness.boot import boot
from harness.env import minimal_env

from hosttiming import judge_stream, judged
from panelsends import (FULL_BYTES, H, W, Sends, both_sends, end_sends, judged_sends,
                        panic_sends, rect, restore_sends, window_sends)

from pipos_helpers import (TIMEOUT, assert_rom_checks, booted, click, config, config_issues,
                           dump, make_card, no_exception, one, pipos_markers, rom_markers,
                           screenshot, script, turn, wait_markers)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = "PIPBOY/ROM1.ROM"
CFG = "PIPBOY/PIPOS.CFG"
TAPE = "PIPBOY/HOLO/TAPE.HTP"
RATE = 8000
# tests/roms/tft_stream.c
CHUNKS = 3
CHUNK_LEN = 64000


@pytest.fixture(scope="session")
def tft_build(request, robco_build, kernel_image):
    """The test build of the kernel and the panel model, next to --build-dir."""
    build = os.path.join(ROOT, request.config.getoption("--build-dir"))
    image = robco_build(ROOT, target="kernel",
                        flags=(f"BUILD={build}/tft", "EXTRA_CFLAGS=-DPIPOS_TFT_TEST"),
                        image=os.path.join(build, "tft", "pipos.img"))
    subprocess.run(["make", "-s", "CI=1", f"BUILD={build}", "panel-model"], cwd=ROOT,
                   check=True, capture_output=True, env=minimal_env())
    return image, os.path.join(build, "host", "panel_model")


def display_cfg(extra):
    return config(beep="no", extra="[display]\n" + extra + "\n")


def card(tmp_path, cfg, files=None):
    return make_card(tmp_path / "sd.img", {CFG: cfg, **(files or {})})


def sends(vm):
    return pipos_markers(vm, "tft_send")


def panel_view(vm, model, rotation=90):
    """The panel picture rebuilt from the transcript: rows of RGB565 values.

    320x240 at 90 and 270 degrees, 240x320 at 0 and 180.
    """
    reply = script(vm, "tftdump")
    assert reply.lines[-1].startswith("end ") and reply.lines[-1].endswith(" full=0"), reply.lines[-1]
    out = subprocess.run([model, str(rotation)], input=("\n".join(reply.lines) + "\n").encode(),
                         capture_output=True, check=True, env=minimal_env())
    head, _, data = out.stdout.partition(b"\n")
    w, h = map(int, head.split())
    assert (w, h) == ((W, H) if rotation in (90, 270) else (H, W))
    return [[data[2 * (y * w + x)] | data[2 * (y * w + x) + 1] << 8 for x in range(w)]
            for y in range(h)]


def rgb565(r, g, b):
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def assert_panel_is_hdmi(vm, model, tmp_path):
    """Pixel for pixel: the panel shows the HDMI frame, scaled down by 2, in RGB565."""
    img = screenshot(vm, tmp_path)
    small = img.resize((W, H), Image.NEAREST)
    assert small.resize((640, 480), Image.NEAREST).tobytes() == img.tobytes()
    view = panel_view(vm, model)
    px = small.load()
    bad = [(x, y) for y in range(H) for x in range(W) if view[y][x] != rgb565(*px[x, y])]
    assert not bad, f"{len(bad)} pixels differ, first {bad[:5]}"
    return small


def wait_until(cond, vm):
    t = time.monotonic()
    while not cond():
        assert time.monotonic() - t < TIMEOUT, vm.serial
        time.sleep(0.05)


def wait_rom(vm, ev, count):
    wait_until(lambda: len(rom_markers(vm, ev)) >= count, vm)


def test_shipped_image_has_no_hook(board, kernel_image, tft_build, tmp_path, need_mtools):
    with open(kernel_image, "rb") as f:
        shipped = f.read()
    with open(tft_build[0], "rb") as f:
        test = f.read()
    for word in (b"tft_send", b"end bytes="):
        assert word not in shipped and word in test, word
    sd = card(tmp_path, display_cfg("backend = tft"))
    with booted(kernel_image, board, sd=sd) as vm:
        reply = vm.script("tftdump", timeout=TIMEOUT)
        assert reply.status.startswith("err"), reply
        assert not sends(vm), vm.serial
        no_exception(vm)


def test_tft_with_nothing_attached(board, kernel_image, tmp_path, need_mtools):
    """The shipped image: no panel answers, so HDMI keeps the frames too."""
    sd = card(tmp_path, display_cfg("backend = tft"))
    with booted(kernel_image, board, sd=sd) as vm:
        m = one(vm, "display")
        assert (m["backend"], m["tft"], m["rc"], m["asked"], m["bad"]) == \
            ("both", "absent", "0", "tft", "0"), m
        assert 0 < int(m["hz"]) <= 10000000, m
        assert any(row.strip() for row in dump(vm))
        no_exception(vm)


def test_default_prints_no_display_marker(board, kernel_image, tmp_path, need_mtools):
    with booted(kernel_image, board, sd=card(tmp_path, config())) as vm:
        assert not pipos_markers(vm, "display"), vm.serial


def test_bad_pin_is_refused(board, tft_build, tmp_path, need_mtools):
    sd = card(tmp_path, display_cfg("backend = both\ntft_dc = 24\ntft_backlight = 18\n"
                                     "tft_reset = 9"))
    with booted(tft_build[0], board, sd=sd) as vm:
        assert config_issues(vm) == [("pin_input", "display.tft_dc"),
                                     ("pin_audio", "display.tft_backlight"),
                                     ("pin_bus", "display.tft_reset")], vm.serial
        m = one(vm, "display")
        assert (m["backend"], m["bad"]) == ("both", "3"), m
        no_exception(vm)


def test_boot_note_starts_with_the_boot_text_after_the_failure_line(board, tft_build, tmp_path,
                                                                    need_mtools):
    """The panel's failure line comes before the boot text. The boot note still
    rises between the boot text's first and second lines."""
    line1 = "*************** PIP-OS(R) V7.1.0.8 ***************\n"
    line2 = "COPYRIGHT 2075 ROBCO IND.\n"
    cfg = ("[display]\nbackend = tft\ntft_test = fail\nchar_delay_ms = 30\nline_delay_ms = 0\n"
           "[audio]\nvolume = 80\nbeep = yes\nsystem_sound = yes\n").encode()
    with booted(tft_build[0], board, sd=card(tmp_path, cfg)) as vm:
        no_exception(vm)
    serial = vm.serial
    failed = serial.index("\nSPI DISPLAY FAILED, USING HDMI\n")
    assert serial.count(" op=voice ") == 1, serial
    at = serial.index(" op=voice ")
    assert failed < serial.index(line1) < at < serial.index(line2), serial


def test_init_failure_falls_back_to_hdmi(board, tft_build, test_rom, test_holo, tmp_path,
                                         need_mtools):
    sd = card(tmp_path, display_cfg("backend = tft\ntft_test = fail"),
              {ROM: test_rom("tft_frames"), TAPE: test_holo("tape")})
    with boot(tft_build[0], board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
        vm.wait_for("@RC stage=testrom ev=shown", timeout=TIMEOUT)
        m = one(vm, "display")
        assert (m["backend"], m["tft"], m["rc"], m["hz"]) == ("hdmi", "err", "-1", "0"), m
        assert "\nSPI DISPLAY FAILED, USING HDMI\n" in vm.serial, vm.serial
        # The ROM's frame reaches HDMI: its background colour fills the screen.
        img = screenshot(vm, tmp_path)
        assert img.getpixel((4, 4)) == (0x20, 0x30, 0x40), img.getpixel((4, 4))
        assert not sends(vm), vm.serial
        no_exception(vm)


def test_both_panel_matches_hdmi(board, tft_build, test_rom, test_holo, tmp_path, need_mtools):
    def strict():
        image, model = tft_build
        sd = card(tmp_path, display_cfg("backend = both"),
                  {ROM: test_rom("tft_frames"), TAPE: test_holo("tape")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "shown", 1)
            disp = one(vm, "display")
            assert (disp["backend"], disp["tft"]) == ("both", "absent"), disp
            assert_panel_is_hdmi(vm, model, tmp_path)
            for n in range(1, 5):
                click(vm)
                wait_rom(vm, "shown", n + 1)
                if n == 2:
                    assert_panel_is_hdmi(vm, model, tmp_path)
            click(vm)
            vm.wait_for("@RC stage=pipos ev=rom_exit", timeout=TIMEOUT)
            assert_rom_checks(vm, ["holo", "off", "on"])
            no_exception(vm)
        return both_sends(vm.markers())

    judged_sends(strict)


def test_tft_only_shows_boot_text_and_panic_on_panel(board, tft_build, tmp_path, need_mtools):
    image, model = tft_build
    sd = card(tmp_path, display_cfg("backend = tft\ntft_test = panel"))
    with booted(image, board, sd=sd) as vm:
        disp = one(vm, "display")
        assert (disp["backend"], disp["tft"]) == ("tft", "ok"), disp
        view = panel_view(vm, model)
        # The green scheme: background 0x0A1A0E, text 0x33E066.
        bg, fg = rgb565(0x0A, 0x1A, 0x0E), rgb565(0x33, 0xE0, 0x66)
        lines = [y // 16 for y in range(H) if fg in view[y]]
        assert len(set(lines)) >= 5, sorted(set(lines))
        assert {v for row in view for v in row} <= {bg, fg}
        # HDMI keeps the boot console.
        assert any(row.strip() for row in dump(vm))
        before = len(sends(vm))
        vm.send("panic PANEL\n", port=1)
        vm.wait_for("ev=panic msg=PANEL", timeout=TIMEOUT)
        wait_until(lambda: len(sends(vm)) > before, vm)
        # The panic lines change the bottom of the panel console.
        assert int(sends(vm)[-1]["h"]) > 0, vm.serial


def test_stream_while_redrawing(board, tft_build, test_rom, tmp_path, need_mtools):
    """Full-frame presents do not starve PCM streaming.

    PCM plays from a timer interrupt, which the polled SPI transfer leaves
    on. The ROM queues the next chunk between presents, so a chunk must
    outlast one present. The ROM reports the longest time between its queue
    calls: when that reaches a chunk's length, the host stalled QEMU and
    the run cannot judge the claim. See tests/hosttiming.py.
    """
    image, _ = tft_build
    crcs = [f"{zlib.crc32(bytes((k * 7 + i * 31) & 0xFF for k in range(CHUNK_LEN))):08x}"
            for i in range(CHUNKS)]

    def attempt():
        sd = card(tmp_path, display_cfg("backend = both"), {ROM: test_rom("tft_stream")})
        with booted(image, board, sd=sd) as vm:
            assert_rom_checks(vm, ["start", "queue"])
            stream = rom_markers(vm, "stream")[0]
            frames = int(stream["frames"])
            tr = wait_markers(vm, "audio", count=CHUNKS + 1)
            full = [m for m in sends(vm) if int(m["bytes"]) >= FULL_BYTES]
            no_exception(vm)
        print(f"\n{board}: {frames} frames, {len(full)} full sends while streaming, "
              f"longest present {stream['max_ms']} ms, longest queue gap "
              f"{stream['max_gap_ms']} ms")
        judge_stream(stream, tr, len(full), CHUNKS, CHUNK_LEN, RATE, crcs)

    judged(attempt)


def test_rotation_0_sends_only_the_visible_window(board, tft_build, test_rom, tmp_path,
                                                  need_mtools):
    """At 0 degrees the panel shows the left 240x240: changes right of it are never sent."""
    def strict():
        image, model = tft_build
        sd = card(tmp_path, display_cfg("backend = both\ntft_rotation = 0"),
                  {ROM: test_rom("tft_window")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "shown", 1)
            for n in range(1, 3):
                click(vm)
                wait_rom(vm, "shown", n + 1)
            img = screenshot(vm, tmp_path)
            view = panel_view(vm, model, rotation=0)
            no_exception(vm)
        small = img.resize((W, H), Image.NEAREST)
        assert small.resize((640, 480), Image.NEAREST).tobytes() == img.tobytes()
        px = small.load()
        assert px[10, 20] == (0xFF, 0x00, 0xFF) and px[300, 200] == (0x00, 0xFF, 0x00)
        bad = [(x, y) for y in range(H) for x in range(H) if view[y][x] != rgb565(*px[x, y])]
        assert not bad, f"{len(bad)} pixels differ, first {bad[:5]}"
        return window_sends(vm.markers())

    judged_sends(strict)


def test_panic_wakes_a_blanked_panel(board, tft_build, test_rom, tmp_path, need_mtools):
    """A panic after power blanked the screen wakes the panel, then sends the whole console."""
    def strict():
        image, _ = tft_build
        sd = card(tmp_path, display_cfg("backend = both"), {ROM: test_rom("tft_window")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "shown", 1)
            for n in range(1, 3):
                click(vm)
                wait_rom(vm, "shown", n + 1)
            click(vm)
            wait_rom(vm, "dark", 1)
            assert_rom_checks(vm, ["off"])
            assert screenshot(vm, tmp_path).getcolors() == [(640 * 480, (0, 0, 0))]
            vm.send("panic DARK\n", port=1)
            vm.wait_for("ev=panic msg=DARK", timeout=TIMEOUT)
            wait_until(lambda: any(m["why"] == "full"
                                   for m in Sends(vm.markers()).after_panic()), vm)
            # HDMI: the panic text lands on the black screen.
            img = screenshot(vm, tmp_path)
            assert len(img.getcolors(640 * 480)) > 1, img.getcolors(640 * 480)
        # SLPOUT, then DISPON: one command byte each, DC low.
        return panic_sends(vm.markers(), zlib.crc32(bytes([0, 0x11, 0, 0x29])))

    judged_sends(strict)


def stays_dark(vm, tmp_path):
    """After the ROM's end the screen stays off and the panel gets nothing. The console
    holds the boot text. Then screen on: one wake and one whole frame on the panel."""
    assert screenshot(vm, tmp_path).getcolors() == [(640 * 480, (0, 0, 0))]
    assert script(vm, "screen").lines == ["state=off"]
    after = restore_sends(vm.markers(), None)
    assert after == [], after
    rows = [r.rstrip() for r in dump(vm)]
    assert "PIP-OS READY" in rows and "PIP-OS KERNEL INITIALIZED" in rows, rows
    assert script(vm, "screen on").lines == ["state=on"]
    wait_until(lambda: len(restore_sends(vm.markers(), None)) >= 2, vm)
    # HDMI: the console with the boot text.
    img = screenshot(vm, tmp_path)
    assert len(img.getcolors(640 * 480)) > 1, img.getcolors(640 * 480)


def test_boot_text_waits_for_screen_on_on_a_blanked_panel(board, tft_build, test_rom, tmp_path,
                                                          need_mtools):
    """Typing on, so pipos_screen_ready() writes the boot text after a ROM that left the
    screen blanked: no send at the ROM's end, then at screen on one wake and one frame."""
    def strict():
        image, _ = tft_build
        cfg = config(beep="no", extra="[display]\nbackend = both\nchar_delay_ms = 1\n"
                                      "[audio]\nsystem_sound = no\n")
        sd = card(tmp_path, cfg, {ROM: test_rom("tft_window")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            vm.wait_for("ev=scroll", timeout=TIMEOUT)
            wait_rom(vm, "shown", 1)
            for n in range(1, 3):
                click(vm)
                wait_rom(vm, "shown", n + 1)
            click(vm)
            wait_rom(vm, "dark", 1)
            assert screenshot(vm, tmp_path).getcolors() == [(640 * 480, (0, 0, 0))]
            vm.script("kill", timeout=TIMEOUT)
            vm.wait_for("ev=ready", timeout=TIMEOUT)
            stays_dark(vm, tmp_path)
        # SLPOUT, then DISPON: one command byte each, DC low.
        return restore_sends(vm.markers(), zlib.crc32(bytes([0, 0x11, 0, 0x29])))

    judged_sends(strict)


def test_typing_off_waits_for_screen_on_on_a_blanked_panel(board, tft_build, test_rom, tmp_path,
                                                           need_mtools):
    """Typing off, a ROM killed with the screen blanked: no text, no send at the ROM's end,
    then at screen on one wake and one frame."""
    def strict():
        image, _ = tft_build
        cfg = config(beep="no", extra="[display]\nbackend = both\nchar_delay_ms = 0\n"
                                      "[audio]\nsystem_sound = no\n")
        sd = card(tmp_path, cfg, {ROM: test_rom("tft_window")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "shown", 1)
            for n in range(1, 3):
                click(vm)
                wait_rom(vm, "shown", n + 1)
            click(vm)
            wait_rom(vm, "dark", 1)
            assert screenshot(vm, tmp_path).getcolors() == [(640 * 480, (0, 0, 0))]
            vm.script("kill", timeout=TIMEOUT)
            vm.wait_for("ev=ready", timeout=TIMEOUT)
            assert not pipos_markers(vm, "scroll"), vm.serial
            stays_dark(vm, tmp_path)
        # SLPOUT, then DISPON: one command byte each, DC low.
        return restore_sends(vm.markers(), zlib.crc32(bytes([0, 0x11, 0, 0x29])))

    judged_sends(strict)

def test_boot_text_after_a_rom_is_one_frame(board, tft_build, test_rom, tmp_path, need_mtools):
    """After a scroll, a ROM killed on a lit screen: one whole frame with the boot text."""
    def strict():
        image, model = tft_build
        cfg = config(beep="no", extra="[display]\nbackend = both\nchar_delay_ms = 1\n"
                                      "[audio]\nsystem_sound = no\n")
        sd = card(tmp_path, cfg, {ROM: test_rom("tft_window")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            vm.wait_for("ev=scroll", timeout=TIMEOUT)
            wait_rom(vm, "shown", 1)
            vm.script("kill", timeout=TIMEOUT)
            click(vm)  # the kill lands when the ROM's wait returns
            vm.wait_for("ev=ready", timeout=TIMEOUT)
            # The panel model shows the text, read back from the bytes sent.
            view = panel_view(vm, model)
            fg = rgb565(0x33, 0xE0, 0x66)
            lines = {y // 16 for y in range(H) if fg in view[y]}
            assert len(lines) >= 5, sorted(lines)
            rows = [r.rstrip() for r in dump(vm)]
            assert "PIP-OS READY" in rows and "PIP-OS KERNEL INITIALIZED" in rows, rows
        return end_sends(vm.markers(), 1)

    judged_sends(strict)


def test_screen_light_on_the_panel(board, tft_build, test_rom, tmp_path, need_mtools):
    """The screen command's light: one white frame, nothing for the same state, a wake from off."""
    def strict():
        image, model = tft_build
        sd = card(tmp_path, display_cfg("backend = both"), {ROM: test_rom("screen_states")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            def count():
                return len(Sends(vm.markers()).sends())

            def white():
                view = panel_view(vm, model)
                return all(px == 0xFFFF for row in view for px in row)

            wait_rom(vm, "drawn", 1)
            before = assert_panel_is_hdmi(vm, model, tmp_path)
            assert script(vm, "screen light").lines == ["state=light"]
            assert white()
            assert screenshot(vm, tmp_path).getcolors() == [(640 * 480, (0xFF, 0xFF, 0xFF))]
            n = count()
            assert script(vm, "screen light").lines == ["state=light"]
            # The markers come on the other port: a round trip first.
            assert white()
            assert count() == n, Sends(vm.markers()).sends()[n:]
            assert script(vm, "screen on").lines == ["state=on"]
            assert assert_panel_is_hdmi(vm, model, tmp_path).tobytes() == before.tobytes()
            n = count()
            assert script(vm, "screen off").lines == ["state=off"]
            assert script(vm, "screen light").lines == ["state=light"]
            wait_until(lambda: count() >= n + 2, vm)
            woke = Sends(vm.markers()).sends()[n:]
            assert [(m["why"], tuple(int(m[k]) for k in "xywh")) for m in woke] == \
                [("wake", (0, 0, 0, 0)), ("full", (0, 0, W, H))], woke
            assert white()
            assert script(vm, "screen on").lines == ["state=on"]
            assert_panel_is_hdmi(vm, model, tmp_path)
            no_exception(vm)
        return Sends(vm.markers())

    judged_sends(strict)


@pytest.mark.parametrize("rotation", [90, 0])
def test_screen_light_fills_the_whole_panel(board, tft_build, test_rom, tmp_path, need_mtools,
                                            rotation):
    """Every pixel of the panel model is white in the light, the strip below a portrait
    picture too, and after screen on the panel model is as before the light."""
    def strict():
        image, model = tft_build
        sd = card(tmp_path, display_cfg(f"backend = both\ntft_rotation = {rotation}"),
                  {ROM: test_rom("screen_states")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "drawn", 1)
            before = panel_view(vm, model, rotation=rotation)
            assert script(vm, "screen light").lines == ["state=light"]
            lit = panel_view(vm, model, rotation=rotation)
            bad = [(x, y) for y, row in enumerate(lit) for x, px in enumerate(row) if px != 0xFFFF]
            assert not bad, f"{len(bad)} pixels not white, first {bad[:5]}"
            assert script(vm, "screen on").lines == ["state=on"]
            assert panel_view(vm, model, rotation=rotation) == before
            no_exception(vm)
        return Sends(vm.markers())

    judged_sends(strict)


def transcript(vm):
    """The panel transcript as one string, and its byte count from the end line."""
    lines = script(vm, "tftdump").lines
    assert lines[-1].startswith("end "), lines[-1]
    return "".join(lines[:-1]), int(lines[-1].split()[1][len("bytes="):])


def power_call(vm, op, count):
    """Turns the list knob by op for tests/roms/screen_power.c and waits for its count-th
    return of power with that op. Returns the kernel's sends during the call."""
    turn(vm, op)
    wait_until(lambda: len([m for m in rom_markers(vm, "power_rc") if m["op"] == str(op)])
               >= count, vm)
    seq, inside = [], False
    seen = 0
    for m in Sends(vm.markers()).markers:
        if m.get("stage") == "testrom" and m.get("ev") == "power" and m["op"] == str(op):
            seen += 1
            inside = seen == count
        elif m.get("stage") == "testrom" and m.get("ev") == "power_rc":
            if inside:
                assert m["rc"] == "0", m
            inside = False
        elif inside and m.get("stage") == "pipos" and m.get("ev") == "tft_send":
            seq.append(m)
    return seq


def test_power_same_state_does_nothing(board, tft_build, test_rom, tmp_path, need_mtools):
    """power with op 3 on a screen that is on, then op 2 twice: no send, one blank, no send."""
    def strict():
        image, _ = tft_build
        sd = card(tmp_path, display_cfg("backend = both"), {ROM: test_rom("screen_power")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "drawn", 1)
            text, n = transcript(vm)
            assert power_call(vm, 3, 1) == []
            assert transcript(vm) == (text, n)
            assert power_call(vm, 2, 1) == []
            after, m = transcript(vm)
            # DISPOFF, then SLPIN: two command bytes.
            assert after.startswith(text) and after[len(text):].lstrip("C") == "2810", \
                after[len(text):]
            assert m == n + 2, (n, m)
            assert power_call(vm, 2, 2) == []
            assert transcript(vm) == (after, m)
            assert script(vm, "screen").lines == ["state=off"]
            no_exception(vm)
        return Sends(vm.markers())

    judged_sends(strict)


def sends_after(markers, ev):
    """The kernel's sends after the ROM's marker ev."""
    seq, seen = [], False
    for m in Sends(markers).markers:
        if m.get("stage") == "testrom" and m.get("ev") == ev:
            seen = True
        elif seen and m.get("stage") == "pipos" and m.get("ev") == "tft_send":
            seq.append(m)
    return seq


def test_text_under_the_light_stays_hidden(board, tft_build, test_rom, tmp_path, need_mtools):
    """Typing off. The ROM faults in the light: pipos_screen_line() writes the fault line
    into the console and sends nothing after the white frame."""
    def strict():
        image, model = tft_build
        sd = card(tmp_path, display_cfg("backend = both"), {ROM: test_rom("screen_power")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "drawn", 1)
            assert script(vm, "screen light").lines == ["state=light"]
            turn(vm, 5)
            vm.wait_for("ev=ready", timeout=TIMEOUT)
            assert one(vm, "rom_kill")["reason"] == "undef", vm.serial
            assert sends_after(vm.markers(), "fault") == []
            view = panel_view(vm, model)
            assert all(px == 0xFFFF for row in view for px in row)
            assert script(vm, "screen").lines == ["state=light"]
            no_exception(vm)
        return Sends(vm.markers())

    judged_sends(strict)


def test_halt_turns_the_screen_on(board, tft_build, test_rom, tmp_path, need_mtools):
    """power with op 2, then op 1: after ev=halt one wake, then one console frame."""
    def strict():
        image, _ = tft_build
        sd = card(tmp_path, display_cfg("backend = both"), {ROM: test_rom("screen_power")})
        with boot(image, board, sd=sd, serial2=True, timeout=TIMEOUT) as vm:
            wait_rom(vm, "drawn", 1)
            turn(vm, 2)
            wait_rom(vm, "power_rc", 1)
            turn(vm, 1)
            vm.wait_for("ev=halt", timeout=TIMEOUT, line=True)
            wait_until(lambda: any(m["why"] == "full" for m in halt_sends(vm.markers())), vm)
            time.sleep(0.5)
            seq = halt_sends(vm.markers())
        assert [m["why"] for m in seq] == ["wake", "full"], seq
        assert (rect(seq[0]), seq[0]["bytes"]) == ((0, 0, 0, 0), "2"), seq[0]
        assert rect(seq[1]) == (0, 0, W, H), seq[1]
        s = Sends(vm.markers())
        s.bytes_are(seq[1], lambda n: n >= FULL_BYTES, "the console")
        return s

    judged_sends(strict)


def halt_sends(markers):
    """The kernel's sends after ev=halt."""
    seq, seen = [], False
    for m in Sends(markers).markers:
        if m.get("stage") == "pipos" and m.get("ev") == "halt":
            seen = True
        elif seen and m.get("stage") == "pipos" and m.get("ev") == "tft_send":
            seq.append(m)
    return seq
