"""The three control settings of [input] in PIPOS.CFG.

The kernel reads, checks and reports them in the ev=config summary.
These tests read only the summary and the reports of bad lines.
"""

from pathlib import Path

from pipos_helpers import (booted, config, config_issues, config_summary, make_card,
                           no_exception, wait_markers)

CFG = "PIPBOY/PIPOS.CFG"
SAMPLE = Path(__file__).resolve().parent.parent / "boot" / "PIPOS.CFG"
KEYS = ("long_push_ms", "power_hold_ms", "volume_step")


def values(cfg):
    return tuple(cfg[k] for k in KEYS)


def summary_line(vm):
    lines = [line for line in vm.serial.splitlines()
             if line.startswith("@RC stage=pipos ev=config ") and " scheme=" in line]
    assert len(lines) == 1, vm.serial
    return lines[0].rstrip()


def test_no_card_shows_the_built_in_values(board, kernel_image):
    with booted(kernel_image, board) as vm:
        wait_markers(vm, "ready")
        cfg = config_summary(vm)
        line = summary_line(vm)
        no_exception(vm)
    assert values(cfg) == ("600", "3000", "5"), cfg
    assert line.endswith(" long_push_ms=600 power_hold_ms=3000 volume_step=5"
                         " power_restart_ms=10000 hang_ms=10000 hardware=off"), line


def test_card_sets_the_three_values(board, kernel_image, tmp_path, need_mtools):
    extra = "[input]\nlong_push_ms = 900\npower_hold_ms = 0\nvolume_step = 10\n"
    sd = make_card(tmp_path / "sd.img", {CFG: config(extra=extra)})
    with booted(kernel_image, board, sd=sd) as vm:
        wait_markers(vm, "ready")
        cfg = config_summary(vm)
        issues = config_issues(vm)
        no_exception(vm)
    assert values(cfg) == ("900", "0", "10"), cfg
    assert issues == [], issues


def test_bad_values_keep_the_built_in_values(board, kernel_image, tmp_path, need_mtools):
    extra = ("[input]\nlong_push_ms = 299\npower_hold_ms = 500\nvolume_step = 26\n"
             "speed = 3\n")
    sd = make_card(tmp_path / "sd.img", {CFG: config(extra=extra)})
    with booted(kernel_image, board, sd=sd) as vm:
        wait_markers(vm, "ready")
        cfg = config_summary(vm)
        issues = config_issues(vm)
        no_exception(vm)
    assert issues == [("badvalue", "input.long_push_ms"), ("badvalue", "input.power_hold_ms"),
                      ("badvalue", "input.volume_step"), ("unknown", "input.speed")], issues
    assert values(cfg) == ("600", "3000", "5"), cfg


def sample_input_lines():
    """The commented keys of the sample's [input] section, without the "# "."""
    section = None
    found = []
    for line in SAMPLE.read_text().splitlines():
        if line.startswith("["):
            section = line.strip()
        elif section == "[input]" and line.startswith("# ") and "=" in line:
            key = line[2:].split("=", 1)[0].strip()
            if key in KEYS:
                found.append(line[2:])
    return found


def test_the_sample_keys_are_the_built_in_values(board, kernel_image, tmp_path, need_mtools):
    lines = sample_input_lines()
    assert [line.split("=", 1)[0].strip() for line in lines] == list(KEYS), lines
    extra = "[input]\n" + "\n".join(lines) + "\n"
    sd = make_card(tmp_path / "sd.img", {CFG: config(extra=extra)})
    with booted(kernel_image, board, sd=sd) as vm:
        wait_markers(vm, "ready")
        line = summary_line(vm)
        issues = config_issues(vm)
        no_exception(vm)
    assert not [i for i in issues if i[0] == "badvalue"], issues
    assert line.endswith(" long_push_ms=600 power_hold_ms=3000 volume_step=5"
                         " power_restart_ms=10000 hang_ms=10000 hardware=off"), line
