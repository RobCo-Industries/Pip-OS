"""Comments of the SDK, the kernel and the conformance code describe one ABI.

No comment says which ABI version added a part: it names the part. An
image built for this SDK finds every call on every Pip-OS. This test needs
no build.
"""

import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FOLDERS = ["sdk", "kernel", "conformance"]
SKIP = {os.path.join("kernel", "sound_table.c")}

HISTORY = re.compile(
    r"since ABI|from ABI|before ABI|added in ABI|up to 1\.\d|before 1\.\d|since 1\.\d"
    r"|ABI 1\.[1-9]|ABI 2\.|0x0002000\d|0x0001000[1-9]|major 2\b", re.I)


def text_files():
    for folder in FOLDERS:
        for top, dirs, files in os.walk(os.path.join(ROOT, folder)):
            dirs[:] = [d for d in dirs if d not in ("build", "__pycache__")]
            for name in sorted(files):
                path = os.path.join(top, name)
                rel = os.path.relpath(path, ROOT)
                if rel in SKIP:
                    continue
                with open(path, "rb") as f:
                    data = f.read()
                if b"\0" in data:
                    continue
                yield rel, data.decode("utf-8", errors="replace")


def test_no_text_names_an_earlier_abi():
    found = [f"{rel}:{n}: {line.strip()}"
             for rel, text in text_files()
             for n, line in enumerate(text.splitlines(), 1) if HISTORY.search(line)]
    assert not found, "lines that name an earlier ABI:\n" + "\n".join(found)
