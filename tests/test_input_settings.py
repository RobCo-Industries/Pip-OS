"""The three control settings of [input] in PIPOS.CFG.

The kernel reads, checks and reports them in the ev=config summary.
Nothing uses them yet, so these tests read only the summary and the
reports of bad lines.
"""

from pipos_helpers import (booted, config, config_issues, config_summary, make_card,
                           no_exception, wait_markers)

CFG = "PIPBOY/PIPOS.CFG"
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
    assert line.endswith(" long_push_ms=600 power_hold_ms=3000 volume_step=5"), line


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
