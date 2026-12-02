"""The boot head is lore text, kept apart from the kernel version.

The six lore lines live in kernel/bootlines.c and in no other source file.
The kernel version, PIPOS_VERSION_* in kernel/robco_config.h, is in none of
them. These tests need no build.
"""

import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BOOTLINES = os.path.join(ROOT, "kernel", "bootlines.c")
CONFIG = os.path.join(ROOT, "kernel", "robco_config.h")

LORE = ["V7.1.0.8", "COPYRIGHT 2075", "LOADER V1.1", "EXEC VERSION 41.10", "64K RAM SYSTEM",
        "38911 BYTES FREE"]
FOLDERS = ["kernel", "sdk", "conformance", "tools"]
SUFFIXES = (".c", ".h", ".S", ".ld", ".mk", ".py")
SKIP = {os.path.join("kernel", "sound_table.c")}


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def boot_head():
    """The strings of the array pipos_boot_head."""
    m = re.search(r"pipos_boot_head\[\]\s*=\s*\{(.*?)\};", read(BOOTLINES), re.S)
    assert m, "no pipos_boot_head in kernel/bootlines.c"
    return re.findall(r'"((?:[^"\\]|\\.)*)"', m[1])


def sources():
    for folder in FOLDERS:
        for top, dirs, files in os.walk(os.path.join(ROOT, folder)):
            dirs[:] = [d for d in dirs if d not in ("build", "__pycache__")]
            for name in files:
                path = os.path.join(top, name)
                rel = os.path.relpath(path, ROOT)
                if rel in SKIP or rel == os.path.join("kernel", "bootlines.c"):
                    continue
                if name.endswith(SUFFIXES) or name == "Makefile":
                    yield rel, path


def test_the_boot_head_holds_the_lore_lines():
    text = read(BOOTLINES)
    for line in LORE:
        assert text.count(line) == 1, f"{line!r} is in kernel/bootlines.c {text.count(line)} times"


def test_the_lore_lines_live_in_one_source_file():
    found = [f"{rel}: {line}" for rel, path in sources() for line in LORE if line in read(path)]
    assert not found, "lore lines outside kernel/bootlines.c:\n" + "\n".join(found)


def test_the_kernel_version_is_not_in_the_boot_head():
    text = read(CONFIG)
    parts = []
    for part in ("MAJOR", "MINOR", "PATCH"):
        m = re.search(rf"^#define\s+PIPOS_VERSION_{part}\s+(\d+)", text, re.M)
        assert m, f"no PIPOS_VERSION_{part} in kernel/robco_config.h"
        parts.append(m[1])
    version = ".".join(parts)
    assert version != "7.1.0", "the kernel version is the lore number"
    held = [line for line in boot_head() if version in line]
    assert not held, f"the boot head holds the kernel version {version}: {held}"
