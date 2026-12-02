#!/usr/bin/env python3
"""Writes the pipos SDK package, pipos-<version>.zip, and checks a package.

    sdk_package.py build --out DIR --abi-header H --build N --gcc RELEASE
        --gcc-printed VERSION --qemu VERSION --firmware-script SCRIPT
        --built-from REPO=COMMIT... --file PATH=SOURCE...
    sdk_package.py check ZIP [--kind KIND] [--forbid TEXT]... [--user NAME]...
        [--skip-short]
    sdk_package.py plant ZIP OUT PATH TEXT

`build` writes sdk.json and the archive. The archive bytes depend only on
the files and the arguments: entries in byte order of their names with
sdk.json first, stored, dated 1980-01-01 00:00, mode 0644, no extra fields.
sdk.json holds the licences list of RobCo-Core docs/spec/SDK_PACKAGE.md
"Licences of pipos".

`check` runs the package checker of the RobCo-Core pin,
external/robco-core/tools/sdk_check.py, with the same options, and returns
its exit status: 0 when every rule holds, 1 when one breaks. The rules and
their tests live there. make sdk-package passes --skip-short, as a host or
user name such as pi is fine and too short to search for.

`plant` writes a copy of ZIP with TEXT added to the end of one file and its
sdk.json entry updated, so CI can show that the search fails.

Stdlib only.
"""

import argparse
import hashlib
import importlib.util
import json
import os
import re
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CHECKER = os.path.join(ROOT, "external", "robco-core", "tools", "sdk_check.py")

# The checker of the RobCo-Core pin, loaded by its path, so python3 -I
# runs this tool too.
_spec = importlib.util.spec_from_file_location("sdk_check", CHECKER)
sdk_check = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(sdk_check)

NAME = "pipos"
MANIFEST = sdk_check.MANIFEST
FORMATS = sdk_check.FORMATS
FIRMWARE_FILES = sdk_check.FIRMWARE_FILES
FIRMWARE_REPO = sdk_check.FIRMWARE_REPO
# SDK_PACKAGE.md "Layout of pipos": every file but sdk.json and the headers.
LAYOUT = sdk_check.LAYOUT
HEADERS = sdk_check.HEADERS
# SDK_PACKAGE.md "Licences of pipos", the list the checker holds.
LICENCES = sdk_check.PIPOS_LICENCES
KINDS = sdk_check.KINDS
ZIP_DATE = (1980, 1, 1, 0, 0, 0)
ZIP_MODE = 0o100644

HEX40 = re.compile(r"[0-9a-f]{40}")
PART = r"(0|[1-9][0-9]{0,4})"
VERSION_RE = re.compile(rf"{PART}\.{PART}\.{PART}")


class Error(Exception):
    """A refusal of build, with its message."""


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def part_ok(s):
    return int(s) <= 65535


# ---- build -------------------------------------------------------------------------

def abi_of(header):
    """MAJOR.MINOR from PIP_ABI_VERSION in abi.h."""
    with open(header, encoding="utf-8") as f:
        m = re.search(r"^#define\s+PIP_ABI_VERSION\s+0x([0-9a-fA-F]{8})\b", f.read(), re.M)
    if not m:
        raise Error(f"{header}: no #define PIP_ABI_VERSION 0x<8 hex digits>")
    v = int(m.group(1), 16)
    return f"{v >> 16}.{v & 0xFFFF}"


def firmware_of(script):
    """The firmware pins of RobCo-Core tools/fetch_firmware.sh."""
    with open(script, encoding="utf-8") as f:
        text = f.read()

    def one(pattern, what):
        found = re.findall(pattern, text, re.M)
        if len(found) != 1:
            raise Error(f"{script}: expected one {what}, found {len(found)}")
        return found[0]

    tag = one(r'^FIRMWARE_TAG="([^"$]+)"$', "FIRMWARE_TAG")
    commit = one(r'^FIRMWARE_COMMIT="([0-9a-f]{40})"$', "FIRMWARE_COMMIT")
    base = one(r'^FIRMWARE_URL="\$\{FIRMWARE_URL:-([^"]+)\}"$', "FIRMWARE_URL default")
    base = base.replace("${FIRMWARE_COMMIT}", commit)
    if "$" in base:
        raise Error(f"{script}: FIRMWARE_URL holds a variable other than FIRMWARE_COMMIT")
    files = [{"name": n, "sha256": one(rf"^\s*{re.escape(n)}\)\s+echo ([0-9a-f]{{64}}) ;;$", n)}
             for n in FIRMWARE_FILES]
    return {"repo": FIRMWARE_REPO, "tag": tag, "commit": commit, "base_url": base, "files": files}


def manifest_bytes(version, abi, built_from, tools, firmware, files):
    """sdk.json, two-space indent, keys in the order of the spec's table."""
    doc = {
        "format": 1,
        "name": NAME,
        "version": version,
        "abi": abi,
        "built_from": built_from,
        "formats": FORMATS,
        "requires": [],
        "tools": tools,
        "firmware": firmware,
        "licences": LICENCES,
        "files": files,
    }
    return (json.dumps(doc, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def zip_info(name):
    info = zipfile.ZipInfo(name, ZIP_DATE)
    info.compress_type = zipfile.ZIP_STORED
    info.create_system = 3
    info.external_attr = ZIP_MODE << 16
    return info


def write_zip(path, entries):
    """entries: (name, bytes) in archive order. Written under a temporary
    name and renamed, so a failure leaves no archive."""
    tmp = path + ".tmp"
    with zipfile.ZipFile(tmp, "w") as z:
        for name, data in entries:
            z.writestr(zip_info(name), data)
    os.replace(tmp, path)


def build(args):
    abi = abi_of(args.abi_header)
    version = f"{abi}.{args.build}"
    if not VERSION_RE.fullmatch(version) or not all(part_ok(p) for p in version.split(".")):
        raise Error(f"version {version} is not X.Y.Z, each 0 to 65535 with no leading zero")
    # SDK_PACKAGE.md "Tools a package names", rule 3.
    if args.gcc_printed != args.gcc.split("-", 1)[0]:
        raise Error(f"the compiler prints {args.gcc_printed}, and gcc release {args.gcc} "
                    f"needs {args.gcc.split('-', 1)[0]}")
    built_from = []
    for item in args.built_from:
        repo, _, commit = item.partition("=")
        if not repo or not HEX40.fullmatch(commit):
            raise Error(f"--built-from {item}: want REPO=<40 lower case hex digits>")
        built_from.append({"repo": repo, "commit": commit})
    sources = {}
    for item in args.file:
        path, _, src = item.partition("=")
        if not path or not src:
            raise Error(f"--file {item}: want PATH=SOURCE")
        if path in sources:
            raise Error(f"--file {path} is given twice")
        if os.path.islink(src) or not os.path.isfile(src):
            raise Error(f"--file {path}: {src} is not a regular file")
        sources[path] = src
    files, entries = [], []
    for path in sorted(sources, key=lambda p: p.encode("utf-8")):
        with open(sources[path], "rb") as f:
            data = f.read()
        files.append({"path": path, "size": len(data), "sha256": sha256(data)})
        entries.append((path, data))
    tools = [{"name": "gcc", "version": args.gcc}, {"name": "qemu", "version": args.qemu}]
    manifest = manifest_bytes(version, abi, built_from, tools,
                              firmware_of(args.firmware_script), files)
    os.makedirs(args.out, exist_ok=True)
    out = os.path.join(args.out, f"{NAME}-{version}.zip")
    write_zip(out, [(MANIFEST, manifest)] + entries)
    print(out)
    return 0


# ---- check -------------------------------------------------------------------------

def check(args):
    """RobCo-Core tools/sdk_check.py on the archive, with the same options."""
    argv = [args.zip]
    for f in args.forbid:
        argv += ["--forbid", f]
    for u in args.user:
        argv += ["--user", u]
    if args.kind:
        argv += ["--kind", args.kind]
    if args.skip_short:
        argv.append("--skip-short")
    return sdk_check.main(argv)


def plant(args):
    """A copy of ZIP whose PATH ends with TEXT, its sdk.json entry updated,
    so CI can show that the search fails on a real package."""
    with zipfile.ZipFile(args.zip) as z:
        items = [(i.filename, z.read(i)) for i in z.infolist()]
    data = dict(items)
    if args.path not in data or args.path == MANIFEST:
        raise Error(f"{args.path}: not a listed file of {args.zip}")
    data[args.path] += args.text.encode("utf-8")
    doc = json.loads(data[MANIFEST])
    for e in doc["files"]:
        if e["path"] == args.path:
            e["size"], e["sha256"] = len(data[args.path]), sha256(data[args.path])
    data[MANIFEST] = (json.dumps(doc, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    write_zip(args.out, [(n, data[n]) for n, _ in items])
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--out", required=True)
    b.add_argument("--abi-header", required=True)
    b.add_argument("--build", required=True, help="the third part of the version")
    b.add_argument("--gcc", required=True, help="the xPack release, such as 15.2.1-1.1")
    b.add_argument("--gcc-printed", required=True, help="what gcc -dumpfullversion prints")
    b.add_argument("--qemu", required=True)
    b.add_argument("--firmware-script", required=True)
    b.add_argument("--built-from", action="append", default=[])
    b.add_argument("--file", action="append", default=[])
    c = sub.add_parser("check")
    c.add_argument("zip")
    c.add_argument("--forbid", action="append", default=[],
                   help="a text no file may hold, such as a folder or the host name")
    c.add_argument("--user", action="append", default=[],
                   help="a user name, searched as a home folder and as name@")
    c.add_argument("--kind", choices=sorted(KINDS),
                   help="the kind the package must be: a name in sdk.json that differs fails")
    c.add_argument("--skip-short", action="store_true",
                   help="leave out a text under 4 characters with a note, not an error")
    p = sub.add_parser("plant")
    p.add_argument("zip")
    p.add_argument("out")
    p.add_argument("path")
    p.add_argument("text")
    args = ap.parse_args(argv)
    try:
        return {"build": build, "check": check, "plant": plant}[args.cmd](args)
    except Error as e:
        print(f"sdk_package: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
