"""Tests of click(), turn(), long_push(), mode(), volume(), light(), power() and abi_version() in sdk/testing/pipos_testing.

A fake VM records the script commands, so no QEMU runs.
"""

import os
import re
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "sdk", "testing"))

import pipos_testing  # noqa: E402


class _Reply:
    status = "ok"


class FakeVM:
    def __init__(self):
        self.sent = []

    def script(self, command, timeout=None):
        self.sent.append(command)
        return _Reply()


class VerbsTest(unittest.TestCase):
    def test_click_sends_one_push(self):
        vm = FakeVM()
        pipos_testing.click(vm)
        self.assertEqual(vm.sent, ["key dial_push"])

    def test_turn_sends_one_dial_event(self):
        vm = FakeVM()
        pipos_testing.turn(vm, -3)
        self.assertEqual(vm.sent, ["dial -3"])

    def test_turn_sends_the_dial(self):
        vm = FakeVM()
        pipos_testing.turn(vm, 2, dial=1)
        pipos_testing.turn(vm, -1, dial=2)
        self.assertEqual(vm.sent, ["dial 1 2", "dial 2 -1"])

    def test_long_push_sends_back(self):
        vm = FakeVM()
        pipos_testing.long_push(vm)
        self.assertEqual(vm.sent, ["key back"])

    def test_mode_sends_the_switch(self):
        vm = FakeVM()
        pipos_testing.mode(vm, 3)
        self.assertEqual(vm.sent, ["switch 0 3"])

    def test_volume_sends_dial_3(self):
        vm = FakeVM()
        pipos_testing.volume(vm, 2)
        pipos_testing.volume(vm, -30)
        self.assertEqual(vm.sent, ["dial 3 2", "dial 3 -30"])

    def test_light_sends_the_light_key(self):
        vm = FakeVM()
        pipos_testing.light(vm)
        self.assertEqual(vm.sent, ["key light"])

    def test_power_sends_the_power_key(self):
        vm = FakeVM()
        pipos_testing.power(vm)
        self.assertEqual(vm.sent, ["key power"])

    def test_turn_zero_raises_and_sends_nothing(self):
        vm = FakeVM()
        with self.assertRaises(ValueError):
            pipos_testing.turn(vm, 0)
        self.assertEqual(vm.sent, [])

    def test_abi_version_matches_the_header(self):
        with open(os.path.join(ROOT, "sdk", "include", "pipos", "abi.h")) as f:
            want = int(re.search(r"#define\s+PIP_ABI_VERSION\s+(\w+)", f.read())[1], 0)
        self.assertEqual(pipos_testing.abi_version(), want)


if __name__ == "__main__":
    unittest.main()
