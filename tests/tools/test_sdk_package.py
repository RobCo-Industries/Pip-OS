"""Unit tests for tools/sdk_package.py, the SDK package writer.

They need no build: each case writes a package of small stand-in files in
the pytest temp folder. `check` runs RobCo-Core's tools/sdk_check.py, whose
rules have their own tests in RobCo-Core. These tests show that the call
reaches that checker with its options, that a package this tool builds
passes, and that a spoiled one fails, for a few kinds of fault.
"""

import contextlib
import hashlib
import importlib.util
import io
import json
import os
import subprocess
import sys
import zipfile

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools", "sdk_package.py")
CORE = os.path.join(ROOT, "external", "robco-core")
FIRMWARE_SCRIPT = os.path.join(CORE, "tools", "fetch_firmware.sh")
SPEC = os.path.join(CORE, "docs", "spec")

_spec = importlib.util.spec_from_file_location("sdk_package", TOOL)
pkg = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(pkg)

FORBID = "/home/builder-x7/work"
# The licence texts the Makefile takes from RobCo-Core, byte for byte.
LICENCE_SOURCES = {
    "LICENSES/LicenseRef-FatFs.txt": os.path.join(CORE, "third_party", "fatfs", "LICENSE.txt"),
    "LICENSES/LicenseRef-Fixedsys-Excelsior.txt":
        os.path.join(CORE, "third_party", "fixedsys-excelsior", "PROVENANCE"),
    "LICENSES/MIT.txt": os.path.join(ROOT, "LICENSE"),
}


def spec_json(name, key):
    """The first JSON example of the spec file `name` that holds `key`."""
    with open(os.path.join(SPEC, name), encoding="utf-8") as f:
        text = f.read()
    for block in text.split("```json\n")[1:]:
        body = block.split("```", 1)[0]
        if key in body:
            return body.encode()
    raise AssertionError(f"{name} has no JSON example with {key}")


def run(*args):
    """pkg.main(args) in this process: (status, stdout, stderr)."""
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        status = pkg.main([str(a) for a in args])
    return status, out.getvalue(), err.getvalue()


def layout_paths():
    return list(pkg.LAYOUT) + [f"include/pipos/{h}" for h in pkg.HEADERS]


def build_args(tmp, gcc="15.2.1-1.1", printed="15.2.1", extra=(), skip=()):
    src = tmp / "src"
    src.mkdir(exist_ok=True)
    abi = src / "abi.h"
    abi.write_text("#define PIP_ABI_VERSION     0x00010000  /* x */\n")
    args = ["build", "--out", tmp / "out", "--abi-header", abi, "--build", "0",
            "--gcc", gcc, "--gcc-printed", printed, "--qemu", "10.1.2",
            "--firmware-script", FIRMWARE_SCRIPT,
            "--built-from", "Pip-OS=" + "1" * 40, "--built-from", "RobCo-Core=" + "2" * 40]
    special = {"flags.json": spec_json("SDK_PACKAGE.md", '"cflags"'),
               "boot.json": spec_json("TESTING.md", '"boards"')}
    for i, p in enumerate(layout_paths()):
        if p in skip:
            continue
        if p in LICENCE_SOURCES:
            args += ["--file", f"{p}={LICENCE_SOURCES[p]}"]
            continue
        f = src / f"f{i}"
        f.write_bytes(special.get(p, f"content of {p}\n".encode()))
        args += ["--file", f"{p}={f}"]
    return args + list(extra)


@pytest.fixture
def package(tmp_path):
    status, out, err = run(*build_args(tmp_path))
    assert status == 0, err
    path = out.strip()
    assert path == str(tmp_path / "out" / "pipos-1.0.0.zip")
    return path


def entries(path):
    with zipfile.ZipFile(path) as z:
        return [(i, z.read(i)) for i in z.infolist()]


def manifest(items):
    return json.loads(dict((i.filename, d) for i, d in items)["sdk.json"])


def rewrite(path, items, doc=None):
    """Writes items to path, with sdk.json set to doc when given."""
    with zipfile.ZipFile(path, "w") as z:
        for info, data in items:
            if doc is not None and info.filename == "sdk.json":
                data = json.dumps(doc).encode()
            z.writestr(info, data)


def check(path, *args):
    status, out, _ = run("check", path, *args)
    return status, out


def assert_fails(path, text, *args):
    status, out = check(path, *args)
    assert status == 1, out
    assert text in out, out


# ---- build -------------------------------------------------------------------------

def test_built_package_passes(package):
    status, out = check(package, "--forbid", FORBID)
    assert status == 0, out
    assert out.startswith("ok:")


def test_two_builds_give_the_same_bytes(tmp_path):
    a, b = tmp_path / "a", tmp_path / "b"
    a.mkdir(), b.mkdir()
    pa = run(*build_args(a))[1].strip()
    pb = run(*build_args(b))[1].strip()
    os.utime(pb, (0, 0))
    with open(pa, "rb") as fa, open(pb, "rb") as fb:
        assert fa.read() == fb.read()


def test_entries_are_fixed_and_ordered(package):
    items = entries(package)
    names = [i.filename for i, _ in items]
    assert names[0] == "sdk.json"
    assert names[1:] == sorted(names[1:], key=str.encode)
    for info, _ in items:
        assert info.date_time == (1980, 1, 1, 0, 0, 0)
        assert info.external_attr >> 16 == 0o100644
        assert info.compress_type == zipfile.ZIP_STORED
        assert info.extra == b""


def test_manifest_fields(package):
    doc = manifest(entries(package))
    assert list(doc) == ["format", "name", "version", "abi", "built_from", "formats",
                         "requires", "tools", "firmware", "licences", "files"]
    assert doc["version"] == "1.0.0" and doc["abi"] == "1.0"
    assert doc["tools"] == [{"name": "gcc", "version": "15.2.1-1.1"},
                            {"name": "qemu", "version": "10.1.2"}]
    assert doc["formats"] == {"rimg": 1, "flags": 1, "boot": 1, "runner": 1}
    assert [f["path"] for f in doc["files"]] == sorted(layout_paths(), key=str.encode)


def test_licences_are_the_list_of_the_spec(package):
    doc = manifest(entries(package))
    assert doc["licences"] == [
        {"paths": [""], "spdx": "MIT"},
        {"paths": ["boot/PIPOS.IMG", "boot/pipos.elf"],
         "spdx": "MIT AND LicenseRef-FatFs AND LicenseRef-Fixedsys-Excelsior"},
    ]


def test_licence_texts_are_the_library_files(package):
    data = {i.filename: d for i, d in entries(package)}
    for path, src in LICENCE_SOURCES.items():
        with open(src, "rb") as f:
            assert data[path] == f.read(), path


def test_makefile_takes_the_licence_texts_from_their_sources():
    with open(os.path.join(ROOT, "Makefile")) as f:
        text = f.read()
    assert "LICENSES/LicenseRef-FatFs.txt=$(ROBCO_CORE)/third_party/fatfs/LICENSE.txt" in text
    assert ("LICENSES/LicenseRef-Fixedsys-Excelsior.txt="
            "$(ROBCO_CORE)/third_party/fixedsys-excelsior/PROVENANCE") in text
    assert "LICENSES/MIT.txt=LICENSE" in text


def test_firmware_pins_come_from_the_script():
    fw = pkg.firmware_of(FIRMWARE_SCRIPT)
    assert fw["repo"] == "raspberrypi/firmware"
    assert fw["commit"] in fw["base_url"] and "$" not in fw["base_url"]
    assert [f["name"] for f in fw["files"]] == ["bootcode.bin", "start.elf", "fixup.dat"]


def test_build_refuses_another_compiler(tmp_path):
    status, _, err = run(*build_args(tmp_path, printed="15.2.0"))
    assert status == 1
    assert "prints 15.2.0" in err
    assert not (tmp_path / "out" / "pipos-1.0.0.zip").exists()


def test_build_names_a_local_compiler_when_told(tmp_path):
    status, out, _ = run(*build_args(tmp_path, gcc="15.2.0", printed="15.2.0"))
    assert status == 0
    assert manifest(entries(out.strip()))["tools"][0] == {"name": "gcc", "version": "15.2.0"}


def test_build_refuses_a_link_as_source(tmp_path):
    args = build_args(tmp_path)
    target = next(a for a in args if str(a).startswith("docs/API.md=")).split("=", 1)[1]
    os.rename(target, target + ".real")
    os.symlink(target + ".real", target)
    status, _, err = run(*args)
    assert status == 1 and "not a regular file" in err


def test_build_refuses_a_short_commit(tmp_path):
    status, _, err = run(*build_args(tmp_path, extra=["--built-from", "X=abc"]))
    assert status == 1 and "40 lower case hex" in err


# ---- check reaches RobCo-Core's checker ----------------------------------------------

def test_check_is_the_library_checker():
    assert os.path.samefile(pkg.sdk_check.__file__,
                            os.path.join(CORE, "tools", "sdk_check.py"))


def test_check_passes_every_option(package, monkeypatch):
    seen = []
    monkeypatch.setattr(pkg.sdk_check, "main", lambda argv: seen.append(argv) or 7)
    status, _ = check(package, "--forbid", "/a/b", "--user", "someone",
                      "--kind", "pipos", "--skip-short")
    assert status == 7
    assert seen == [[package, "--forbid", "/a/b", "--user", "someone",
                     "--kind", "pipos", "--skip-short"]]


def test_check_from_the_command_line(package):
    r = subprocess.run([sys.executable, "-I", TOOL, "check", package], capture_output=True,
                       text=True, timeout=60)
    assert r.returncode == 0, r.stdout + r.stderr


# ---- a spoiled package fails --------------------------------------------------------

def test_package_without_the_licence_texts_fails(tmp_path):
    skip = ("LICENSES/LicenseRef-FatFs.txt", "LICENSES/LicenseRef-Fixedsys-Excelsior.txt")
    status, out, err = run(*build_args(tmp_path, skip=skip))
    assert status == 0, err
    assert_fails(out.strip(), "LICENSES/LicenseRef-FatFs.txt")


def test_one_mit_entry_fails(package):
    items = entries(package)
    doc = manifest(items)
    doc["licences"] = [{"paths": [""], "spdx": "MIT"}]
    rewrite(package, items, doc)
    assert_fails(package, "licences is not the list")


def test_wrong_hash_fails(package):
    items = [(i, b"changed\n" if i.filename == "lib/rom.ld" else d)
             for i, d in entries(package)]
    rewrite(package, items)
    assert_fails(package, "lib/rom.ld: SHA-256")


def test_unlisted_file_fails(package):
    items = entries(package)
    info = zipfile.ZipInfo("extra.txt", (1980, 1, 1, 0, 0, 0))
    rewrite(package, items + [(info, b"x")])
    assert_fails(package, "extra.txt")


def test_other_kind_fails(package):
    assert_fails(package, "templates", "--kind", "templates")


@pytest.mark.parametrize("data", [b"", b"not a zip at all"])
def test_not_a_zip_fails(tmp_path, data):
    p = tmp_path / "x.zip"
    p.write_bytes(data)
    assert_fails(str(p), "not a zip archive")


def test_plant_makes_a_copy_only_the_search_refuses(package, tmp_path):
    (tmp_path / "planted").mkdir()
    out = tmp_path / "planted" / "pipos-1.0.0.zip"
    assert run("plant", package, out, "docs/API.md", "pkghost-42")[0] == 0
    assert check(str(out))[0] == 0
    assert_fails(str(out), "docs/API.md: holds 'pkghost-42'", "--forbid", "pkghost-42")


def test_short_texts_stay_an_error_by_hand(package):
    status, _, err = run("check", package, "--forbid", "pi")
    assert status == 1
    assert "shorter than 4 characters" in err


def test_makefile_skips_short_host_and_user_names():
    with open(os.path.join(ROOT, "Makefile")) as f:
        text = f.read()
    rule = text[text.index("--forbid \"$(PKG_BUILD)\""):]
    rule = rule[:rule.index("\n\n")]
    assert '--user "$(PKG_USER)"' in rule and '--forbid "$(PKG_HOST)"' in rule
    assert "--skip-short" in rule
