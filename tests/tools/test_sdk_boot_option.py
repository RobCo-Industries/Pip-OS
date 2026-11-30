"""tests/test_sdk_boot.py without --sdk-zip: skipped with a reason, never an error.

They run pytest on the real file with --collect-only or with the run, as a
child process. Without the option no test boots QEMU, so no build is made.
"""

import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "external", "robco-core", "tests"))
from harness.env import minimal_env  # noqa: E402


def run_pytest(*args):
    return subprocess.run([sys.executable, "-m", "pytest", "-p", "no:cacheprovider",
                           "-q", "-rs", "--board", "raspi2b", *args],
                          cwd=ROOT, env=minimal_env(), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, timeout=120)


def test_named_file_without_sdk_zip_skips_with_the_option_in_the_reason():
    r = run_pytest("tests/test_sdk_boot.py")
    assert r.returncode == 0, r.stdout
    assert "error" not in r.stdout.lower(), r.stdout
    assert "skipped" in r.stdout, r.stdout
    assert "--sdk-zip" in r.stdout, r.stdout


def test_folder_collection_without_sdk_zip_leaves_the_file_out():
    r = run_pytest("tests", "--collect-only")
    assert r.returncode == 0, r.stdout
    assert "test_sdk_boot.py" not in r.stdout, r.stdout


def test_named_file_with_sdk_zip_collects_the_tests_unskipped(tmp_path):
    r = run_pytest("tests/test_sdk_boot.py", "--collect-only",
                   "--sdk-zip", str(tmp_path / "pipos-0.zip"))
    assert r.returncode == 0, r.stdout
    assert "test_boot_json_lists_the_four_boards" in r.stdout, r.stdout
    assert "skip" not in r.stdout.lower(), r.stdout
