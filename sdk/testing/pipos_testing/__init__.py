"""Helpers for Pip-OS target tests: ROM files, cards, boots and checks.

Pip-OS's own tests and the tests of a ROM project that has Pip-OS as a
submodule both use this package. Importing it puts RobCo-Core's test
harness and tools on sys.path, from the Pip-OS checkout it lives in. A
project's tests/conftest.py needs only:

    import os, sys
    sys.path.insert(0, os.path.join(<Pip-OS root>, "sdk", "testing"))
    pytest_plugins = ["pipos_testing.plugin"]

See docs/TESTING.md in Pip-OS.

Valid ROM files come from rimg.pack in RobCo-Core's tools/rimg.py. The
broken ones start from a valid ROM and change one field. The kernel runs
a valid ROM: its payload starts with exit(0), the rest is filler.
"""

import contextlib
import os
import re
import struct
import subprocess
import sys
import tempfile
import time

PIPOS_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))
ROBCO_CORE = os.path.join(PIPOS_ROOT, "external", "robco-core")
for _p in (os.path.join(ROBCO_CORE, "tools"), os.path.join(ROBCO_CORE, "tests")):
    if _p not in sys.path:
        sys.path.insert(0, _p)

import rimg  # noqa: E402
from PIL import Image  # noqa: E402
from harness.boot import boot  # noqa: E402
from harness.env import minimal_env  # noqa: E402
from harness.sdimage import make_sd_image  # noqa: E402

TIMEOUT = 60

# A ROM's ticks_ms mark and the audio trace's t_ms are two clocks. ticks_ms
# is whole 10 ms ticks, so it is at or behind the system timer. audio_init()
# seeds the audio clock with tick_ms() right after a tick and then adds timer
# time, so it stays behind the timer by a constant: how late that tick read
# was, under one tick. So audio t_ms >= mark + real time - 10 ms.
AUDIO_CLOCK_LAG_MS = 10
READY = re.compile(r"@RC stage=pipos ev=ready rom=\d\n")
# Printed right before the kernel enters the ROM. A ROM that never exits
# never lets the kernel print ev=ready.
JUMP = re.compile(r"@RC stage=pipos ev=jump entry=0x[0-9a-f]{8}\n")

ROM_BASE = 0x00400000
ROM_SIZE = 0x00400000

SCHEME_BG = {
    "green": (0x0A, 0x1A, 0x0E),
    "amber": (0x1A, 0x10, 0x06),
    "blue": (0x08, 0x10, 0x1E),
    "white": (0x12, 0x12, 0x14),
}


ICON = bytes((i * 37) & 0xFF for i in range(rimg.ICON_SIZE))


# mov r0, #0; mov r7, #0x44; svc #0; b . : exit(0).
EXIT0 = struct.pack("<4I", 0xE3A00000, 0xE3A07044, 0xEF000000, 0xEAFFFFFE)


def make_rom(name="DEITRIX", version="3.0.3", title="Deitrix test ROM", payload_size=4096):
    """A sealed, valid ROM1 image from rimg.pack, with a title and an icon. It calls exit(0)."""
    filler = bytes((i * 7 + 3) & 0xFF for i in range(payload_size - len(EXIT0)))
    payload = EXIT0 + filler
    return rimg.pack(payload, "ROM1", 0, ROM_BASE, name=name,
                     image_version=rimg.parse_version(version),
                     mem_size=0x120 + payload_size + 0x10000, title=title, icon=ICON)


def reseal(data):
    """Rewrites the CRC of a broken image, so only the intended fault remains."""
    out = bytearray(data)
    size = struct.unpack_from("<I", out, 0x34)[0]
    struct.pack_into("<I", out, 0x3C, rimg.image_crc(out, size))
    return bytes(out)


def make_big_rom():
    """A ROM with a correct CRC that does not fit the 4 MiB slot."""
    size = ROM_SIZE + 0x1000
    data = bytearray(make_rom(name="BIGROM", version="1.0.0")).ljust(size, b"\0")
    struct.pack_into("<II", data, 0x34, size, size)
    return reseal(data)


def make_rom_without_meta():
    """A ROM1 image with a correct CRC whose header lacks the META flag."""
    data = bytearray(make_rom())
    struct.pack_into("<I", data, 0x2C, 0)
    return reseal(data)


def corrupt(data, offset=-1):
    out = bytearray(data)
    out[offset] ^= 0xFF
    return bytes(out)


def rom_crc(data):
    return struct.unpack_from("<I", data, 0x3C)[0]


def make_card(path, files, size_mib=16):
    """An SD card image with `files` ({"PIPBOY/ROM1.ROM": bytes, ...})."""
    make_sd_image(path, size_mib, files)
    return path


SECTOR = 512
FAT16_LBA = 0x0E


def _mtools(*args):
    env = minimal_env(MTOOLS_SKIP_CHECK="1")
    subprocess.run(list(args), check=True, env=env, capture_output=True)


def _fat_format(img, offset_lba, sectors, files):
    """Formats FAT16 at `offset_lba` of `img` and copies `files` into it."""
    target = f"{os.fspath(img)}@@{offset_lba * SECTOR}"
    _mtools("mformat", "-i", target, "-c", "1", "-v", "PIPOS", "-T", str(sectors),
            "-h", "64", "-s", "32", "-H", str(offset_lba), "::")
    made = set()
    with tempfile.TemporaryDirectory(prefix="pipcard") as tmp:
        for i, (name, data) in enumerate(sorted(files.items())):
            parts = [p for p in name.split("/") if p]
            dirs = parts if name.endswith("/") else parts[:-1]
            for j in range(1, len(dirs) + 1):
                d = "/".join(dirs[:j])
                if d not in made:
                    _mtools("mmd", "-i", target, "::" + d)
                    made.add(d)
            if not name.endswith("/"):
                src = os.path.join(tmp, f"f{i}")
                with open(src, "wb") as f:
                    f.write(data)
                _mtools("mcopy", "-i", target, src, "::" + "/".join(parts))


def make_multi_card(path, parts, size_mib=16):
    """A card with one MBR entry per item of `parts`, in slot order.

    Each item is (type byte, size in MiB, files). Files None leaves the
    partition zero-filled; a dict formats it as FAT16 and copies the files.
    Partitions start at LBA 2048 and follow each other.
    """
    size = size_mib << 20
    entries = b""
    layout = []
    lba = 2048
    for ptype, mib, files in parts:
        sectors = (mib << 20) // SECTOR
        entries += struct.pack("<B3sB3sII", 0, b"\xfe\xff\xff", ptype, b"\xfe\xff\xff",
                               lba, sectors)
        layout.append((lba, sectors, files))
        lba += sectors
    assert lba * SECTOR <= size and len(parts) <= 4
    with open(path, "wb") as f:
        f.write(bytes(446) + entries.ljust(64, b"\0") + b"\x55\xaa")
        f.truncate(size)
    for start, sectors, files in layout:
        if files is not None:
            _fat_format(path, start, sectors, files)
    return path


def make_superfloppy_card(path, files, size_mib=16):
    """A card with no partition table: a FAT16 volume starts at block 0."""
    with open(path, "wb") as f:
        f.truncate(size_mib << 20)
    _fat_format(path, 0, (size_mib << 20) // SECTOR, files)
    return path


def config(scheme="green", delay=0, volume=100, beep="yes", extra=""):
    return (f"[display]\nscheme = {scheme}\nline_delay_ms = {delay}\n"
            f"[audio]\nvolume = {volume}\nbeep = {beep}\n{extra}").encode()


def pipos_markers(vm, ev=None):
    return [m for m in vm.markers()
            if m.get("stage") == "pipos" and (ev is None or m.get("ev") == ev)]


def one(vm, ev):
    found = pipos_markers(vm, ev)
    assert len(found) == 1, f"expected one ev={ev}, got {found}\n{vm.serial}"
    return found[0]


def config_summary(vm):
    found = [m for m in pipos_markers(vm, "config") if "scheme" in m]
    assert len(found) == 1, vm.serial
    return found[0]


def config_issues(vm):
    return [(m["rc"], m["key"]) for m in pipos_markers(vm, "config") if "key" in m]


def wait_markers(vm, ev, count=1, timeout=TIMEOUT, **match):
    """Waits until `count` pipos markers of `ev` with the given keys exist."""
    deadline = time.monotonic() + timeout
    while True:
        found = [m for m in pipos_markers(vm, ev)
                 if all(m.get(k) == v for k, v in match.items())]
        if len(found) >= count:
            return found
        assert time.monotonic() < deadline, f"wanted {count} ev={ev} {match}\n{vm.serial}"
        time.sleep(0.05)


def dump_reply(vm):
    """Runs the dump command on the script channel and returns its lines."""
    reply = vm.script("dump", timeout=TIMEOUT)
    assert reply.status == "ok", reply
    return reply.lines


def dump(vm):
    """The screen rows from the dump command."""
    return [line[1:] for line in dump_reply(vm) if line.startswith("|")]


def screenshot(vm, tmp_path):
    path = tmp_path / "screen.ppm"
    vm.screendump(path)
    with Image.open(path) as img:
        img = img.convert("RGB")
    assert img.size == (640, 480)
    return img


def rom_markers(vm, ev):
    """The "@RC stage=testrom ev=<ev>" markers a test ROM printed."""
    return [m for m in vm.markers() if m.get("stage") == "testrom" and m.get("ev") == ev]


def rom_one(vm, ev):
    found = rom_markers(vm, ev)
    assert len(found) == 1, f"expected one testrom ev={ev}, got {found}\n{vm.serial}"
    return found[0]


def rom_checks(vm):
    """The named checks of a test ROM (rt_check in tests/roms/rt.h), in order.

    Each is a dict with "name", "ok" (a bool) and, from rt_check_eq,
    "got" and "expected" as ints.
    """
    out = []
    for m in rom_markers(vm, "check"):
        c = {"name": m["name"], "ok": m["ok"] == "1"}
        for k in ("got", "expected"):
            if k in m:
                c[k] = int(m[k])
        out.append(c)
    return out


def assert_rom_checks(vm, names):
    """The ROM ran exactly these checks, in this order, all passed, and printed its summary."""
    checks = rom_checks(vm)
    assert [c["name"] for c in checks] == list(names), vm.serial
    failed = [c for c in checks if not c["ok"]]
    assert not failed, f"failed checks: {failed}\n{vm.serial}"
    assert rom_one(vm, "checks") == {"stage": "testrom", "ev": "checks",
                                     "total": str(len(names)), "failed": "0"}, vm.serial


def check_golden(img, golden, update_var="PIPOS_UPDATE_GOLDEN"):
    """Compares a screenshot with the PNG at `golden`, pixel for pixel.

    When the environment variable `update_var` is set, it first writes the
    screenshot to `golden`: run the tests once that way, then look at the
    new files before committing them.
    """
    if os.environ.get(update_var):
        img.save(golden)
    with Image.open(golden) as g:
        assert g.convert("RGB").tobytes() == img.tobytes(), f"screen differs from {golden}"


def script(vm, command):
    """Runs one script-channel command, such as "key select 1", and checks it answered ok."""
    reply = vm.script(command, timeout=TIMEOUT)
    assert reply.status == "ok", reply
    return reply


def press(vm, key):
    """Presses and releases a key through the script channel.

    Only some names still reach an image under ABI 2.0. "dial_push" is the
    list push itself, as sent. "up" and "down" press once: one detent of the
    list knob, -1 and +1. "left" and "right": one detent of the submenu
    wheel. "select": a click of the push. "back": a long push, ended after
    the hold time. The release of each of those six does nothing, and no
    other key reaches an image.
    """
    script(vm, f"key {key} 1")
    script(vm, f"key {key} 0")


def click(vm):
    """A push of the dial, pressed and released in one command, so no host
    delay sits between the two."""
    script(vm, "key dial_push")


def turn(vm, detents, dial=0):
    """One event of `detents` detents on `dial`, 0 the list knob, 1 the
    submenu wheel, 2 the tuner. Positive is clockwise. Raises ValueError
    for 0, and sends nothing then."""
    if detents == 0:
        raise ValueError("turn() needs a nonzero number of detents")
    script(vm, f"dial {detents}" if dial == 0 else f"dial {dial} {detents}")


def volume(vm, detents):
    """One event of `detents` detents on the volume wheel, dial 3. Positive
    is clockwise. Raises ValueError for 0, and sends nothing then."""
    if detents == 0:
        raise ValueError("volume() needs a nonzero number of detents")
    script(vm, f"dial 3 {detents}")


def long_push(vm):
    """A long push of the list knob: the press now, the long push after
    the hold time, then the release."""
    script(vm, "key back")


def light(vm):
    """A press and a release of the flashlight button in one command. The
    press toggles the light."""
    script(vm, "key light")


def power(vm):
    """A press and a release of the power button in one command: a click,
    which turns the screen off or on."""
    script(vm, "key power")


def mode(vm, pos):
    """Sets the mode selector to `pos`, 0 to 4."""
    script(vm, f"switch 0 {pos}")


ABI_H = os.path.join(PIPOS_ROOT, "sdk", "include", "pipos", "abi.h")


def abi_version():
    """PIP_ABI_VERSION from sdk/include/pipos/abi.h, as an int."""
    with open(ABI_H) as f:
        m = re.search(r"^#define PIP_ABI_VERSION\s+(0x[0-9A-Fa-f]+|\d+)", f.read(), re.M)
    assert m, f"no PIP_ABI_VERSION in {ABI_H}"
    return int(m[1], 0)


def abi_syscalls():
    """{number: name} of every call in sdk/include/pipos/abi.h's PIP_SYSCALLS table."""
    with open(ABI_H) as f:
        src = f.read()
    numbers = {m[1]: int(m[2], 16)
               for m in re.finditer(r"#define PIP_SYS_(\w+)\s+(0x[0-9A-Fa-f]+)", src)}
    table = re.search(r"#define PIP_SYSCALLS\(X\)((?:.*\\\n)*.*)", src)[1]
    return {numbers[n]: name for n, name in re.findall(r"X\((\w+), (\w+)\)", table)}


def served_syscalls(vm):
    """The numbers the kernel serves, from its ev=syscalls marker."""
    mask = int(one(vm, "syscalls")["served"], 16)
    return {n for n in range(128) if mask >> n & 1}


SERVED_MAGIC = b"PIPOS-SERVED-MAP"


def with_served_map(rom, served):
    """The enosys test ROM with its served_map set to `served`, resealed."""
    data = bytearray(rom)
    at = data.find(SERVED_MAGIC)
    assert at > 0 and data.find(SERVED_MAGIC, at + 1) < 0, "no single served_map in the ROM"
    mask = sum(1 << n for n in served)
    struct.pack_into("<4I", data, at + len(SERVED_MAGIC),
                     *((mask >> (32 * i)) & 0xFFFFFFFF for i in range(4)))
    return reseal(data)


def no_exception(vm):
    assert not [m for m in vm.markers() if m.get("ev") in ("exception", "panic")], vm.serial


@contextlib.contextmanager
def booted(image, board, sd=None, serial2=True, wait="ready", **kwargs):
    """Boots Pip-OS with the script channel and waits before yielding the VM.

    wait="ready" waits for ev=ready: the kernel prints it when no ROM runs,
    at boot without a ROM or after the ROM ends. wait="jump" waits for
    ev=jump, printed right before the kernel enters the ROM: use it for a
    ROM that never exits, then wait for a line the ROM logs. wait=None
    does not wait.
    """
    marks = {"ready": READY, "jump": JUMP, None: None}
    if wait not in marks:
        raise ValueError(f"wait must be 'ready', 'jump' or None, not {wait!r}")
    with boot(image, board, sd=sd, serial2=serial2, timeout=TIMEOUT, **kwargs) as vm:
        if marks[wait] is not None:
            vm.wait_for(marks[wait], timeout=TIMEOUT)
        yield vm
