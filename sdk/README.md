# Pip-OS ROM SDK

This folder builds ROMs and holotapes for Pip-OS.

- `include/pipos/`: the public headers. Include `<pipos/pip.h>`.
- `lib/`: the sources of `libpip.a`: the system-call wrappers, `printf`, the string functions, the heap, the INI parser (`pipos/ini.h`), CRC-32 (`pipos/crc32.h`) and the self-check markers (`pipos/selftest.h`). The INI, CRC, string, printf and heap code comes from RobCo-Core.
- `crt0.S`, `rom.ld`, `holotape.ld`: start-up code and link scripts.
- `pipos-app.mk`: the make fragment a ROM project includes.
- `examples/hello/`: a first ROM to copy.
- `examples/tape/`: a first holotape to copy.
- `examples/runner/`: the runner ROM that `robco run` and `robco test` boot. It launches the tape named in `/PIPBOY/RUNNER.CFG` and prints how it ended.
- `make sdk-package` in the Pip-OS folder packs this SDK for ABI 2.0 as `build/pipos-2.0.0.zip`. See [docs/SDK_PACKAGE.md](../docs/SDK_PACKAGE.md).
- `testing/pipos_testing/`: the Python test helpers and pytest plugin for a ROM project's QEMU tests.

Read the guide: [docs/ROM_DEVELOPMENT.md](../docs/ROM_DEVELOPMENT.md).

A ROM project with Pip-OS as a submodule also calls Pip-OS's Makefile for the kernel and the card: see [Using Pip-OS from another repository](../docs/ROM_DEVELOPMENT.md#using-pip-os-from-another-repository).
