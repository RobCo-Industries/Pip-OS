# The SDK package

`make sdk-package` writes `build/pipos-<version>.zip`, the `pipos` package that RobCo Studio installs. RobCo-Core's `docs/spec/SDK_PACKAGE.md` fixes its layout and its manifest, `sdk.json`. The version is the ABI of `sdk/include/pipos/abi.h` and `PACKAGE_BUILD`, so `1.0.0` today: `build/pipos-1.0.0.zip`, the package of ABI 1.0. It holds the headers of 1.0 and seals images with major 1. The kernel inside is Pip-OS 0.1.0.

No package is published yet.

## What the target does

```mermaid
flowchart LR
    T["Clean work tree"] --> K["Kernel"]
    T --> R["Runner ROM and libpip.a"]
    T --> F["flags.json"]
    T --> S["Firmware stub, boot.json<br/>from RobCo-Core"]
    K --> B["tools/sdk_package.py build"]
    R --> B
    F --> B
    S --> B
    B --> C["tools/sdk_package.py check"]
```

1. It stops when a folder it reads holds an untracked file, in Pip-OS or in `external/robco-core`, and names the file. Then it stops when a tracked file has changes. `built_from` names the commits of Pip-OS and of `external/robco-core`, so both must hold every input. The headers in the package come from `git ls-files`, so an untracked header cannot get in. Each git call that feeds the package, the file list, the two `git status` checks and the commits of `built_from`, stops the build with git's own message when it fails or prints nothing. In a CI container git refuses a checkout another user owns, with "detected dubious ownership", unless the checkout and `external/robco-core` are both a `safe.directory` in the global git config. `tests/host/sdk_package_inputs_test.sh` checks each call with a fake `git`.
2. It builds again, in `build/sdk-package/`, the kernel, the runner ROM with its `libpip.a`, `flags.json`, RobCo-Core's firmware stub and `boot.json`, with RobCo-Core's own `make boot-json`.
3. Every compile gets `-ffile-prefix-map` for the repository, the build folder and the compiler's folder, the one that holds its `bin/`, which maps to `toolchain`. Without the last map the path of the compiler's own headers, `lib/gcc/arm-none-eabi/<version>/include`, lands in the debug info of `pipos.elf` and `libpip.a` when the compiler sits under the home folder, as on a GitHub runner. The make finds the folder from `$(CROSS)gcc -print-file-name=include` and maps it both as gcc prints it and as a plain path. A package built with the compiler at two paths is the same bytes. The maps go through `EXTRA_CFLAGS` for the kernel and `PATH_MAPS` of `pipos-app.mk` for the ROM and the library. The maps change the debug info only. The kernel image and the runner ROM are the same bytes as those of `make`.
4. `tools/sdk_package.py build` writes `sdk.json` and the archive. The firmware pins come from RobCo-Core's `tools/fetch_firmware.sh`. No firmware file goes in.
5. `tools/sdk_package.py check` runs RobCo-Core's `tools/sdk_check.py` on the archive, which checks every rule of the spec, then searches every file for the repository path, the build folder, `$HOME`, the user name and the host name.

## Same sources, same bytes

The archive holds `sdk.json` first, then the files in byte order of their names. Each entry is stored, not compressed, dated 1980-01-01 00:00, with mode 0644 and no extra field. `libpip.a` is archived with `ar rcsD`. Two runs from one commit with one compiler give the same SHA-256. Stored entries keep the bytes free of the zlib version.

## The compiler

`sdk.json` `tools` names the compiler that built `libpip.a`. `SDK_GCC_RELEASE`, `15.2.1-1.1` by default, is the xPack release it writes. The build stops unless `$(CROSS)gcc -dumpfullversion` prints the part before the first `-`, here `15.2.1`.

So a local build with another compiler fails until it names that compiler, such as `make sdk-package SDK_GCC_RELEASE=15.2.0`. That package is for tests only: no index lists a `gcc` of that version. The release package comes from the `sdk-package` workflow, which downloads xPack `15.2.1-1.1` for `linux-x64` and checks its SHA-256.

| Variable | Default | Meaning |
|---|---|---|
| `SDK_GCC_RELEASE` | `15.2.1-1.1` | The `gcc` version in `tools` |
| `SDK_QEMU_VERSION` | `10.1.2` | The `qemu` version in `tools`, the QEMU of the CI image |
| `PACKAGE_BUILD` | `0` | The third part of the version |
| `CROSS` | `arm-none-eabi-` | The compiler of the whole package |

## Licences

The package holds three licence texts, each taken byte for byte from its source, and the `licences` list of the spec's part "Licences of pipos":

| File | Source |
|---|---|
| `LICENSES/MIT.txt` | Pip-OS `LICENSE` |
| `LICENSES/LicenseRef-FatFs.txt` | RobCo-Core `third_party/fatfs/LICENSE.txt` |
| `LICENSES/LicenseRef-Fixedsys-Excelsior.txt` | RobCo-Core `third_party/fixedsys-excelsior/PROVENANCE` |

```json
"licences": [
  {"paths": [""], "spdx": "MIT"},
  {"paths": ["boot/PIPOS.IMG", "boot/pipos.elf"], "spdx": "MIT AND LicenseRef-FatFs AND LicenseRef-Fixedsys-Excelsior"}
]
```

Every file is MIT. The kernel image and its ELF also hold FatFs and the glyph table of the console font. The Makefile names the three sources in `PKG_FILES`. `tools/sdk_package.py build` takes the list from the checker, so the two cannot differ.

## The checker

`python3 tools/sdk_package.py check <zip> [--kind KIND] [--forbid TEXT]... [--user NAME]... [--skip-short]` runs the checker of the RobCo-Core pin, `external/robco-core/tools/sdk_check.py`, with the same options. It prints one `FAIL` line per broken rule and exits 1 when there is one, 0 when every rule holds. The rules are those of the spec's part "The package checker", and their tests live in RobCo-Core. This repository holds no copy of them.

- The `name` in `sdk.json` picks the kind, `pipos` or `templates`. `--kind` states the kind the caller expects: a name that differs is one more failure.
- `--forbid` and `--user` name texts of the build machine that no file may hold. A text under 4 characters is an error, unless `--skip-short` is given: then the check leaves it out with one `note:` line. `make sdk-package` passes `--skip-short`, so a host or user name such as `pi` does not stop the build. `PKG_HOST` and `PKG_USER` set the names.
- What the check cannot decide from the archive alone: that each file comes from the source the spec names, that `tools` names the compiler that built `libpip.a`, and that `firmware` holds the pins of RobCo-Core's `tools/fetch_firmware.sh`. `make sdk-package` holds those when it builds.

`tests/tools/test_sdk_package.py` builds small packages in a temp folder. It checks what `build` writes, that `check` reaches RobCo-Core's checker with every option, that a built package passes, and that a spoiled one fails: no licence texts, one `MIT` entry, a wrong hash, an unlisted file, another kind, no zip. It needs no build. `make sdk-package-test` runs it.

## The workflow

`.github/workflows/sdk-package.yml` runs on every pull request, on `master` and on a tag `pipos-*`:

- `package` runs the checker's tests, downloads the xPack compiler, builds the package twice and compares the SHA-256, shows that the check refuses a copy with the host name planted in it, boots the package on the four boards in the CI image, and uploads the package as the `pipos-package` artifact. It holds `packages: read` to pull the CI image.
- `publish` runs only for a pushed tag `pipos-<version>`. It alone holds `contents: write`. It attaches the package of the `package` job to a release of that tag. The tag must name the package that was built: `pipos-<ABI>.0` builds with `PACKAGE_BUILD=0` and must give `pipos-<ABI>.0.zip`. The check has already compared that file name with `sdk.json`, so the tag, the file name and the version inside are one text. The tag name reaches a script only through `env:`, never as `${{ github.ref_name }}` inside `run:`. `make check-workflows` runs RobCo-Core's [`check_workflow_exprs.py`](https://github.com/RobCo-Industries/RobCo-Core/blob/3f252f42d32765ad0489a6e8ffee6db62617a112/tools/check_workflow_exprs.py), and `make test-host` runs it too. It judges every workflow line that holds `${{`. A line passes only as `KEY: value` with the whole expression on it and a key that is not `run`, `script`, `shell`, `args` or `entrypoint`. The value must not be a flow collection, must hold no quotes outside the expression and must not continue a value from the line above. Any `${{` inside a block scalar fails. An anchor, alias or merge key at the start of a value on a structure line fails the file; a `*` or `&` in script text does not. The same tool fails a `uses:` that does not name a full commit. Each action carries its release as a comment, such as `# v4.4.0`.

## The boot check

The QEMU suite boots the kernel of the CI image's compiler. The package's kernel and firmware stub come from xPack 15.2.1. `make sdk-boot-test SDK_ZIP=<zip>` boots the package itself:

1. It unpacks `boot/PIPOS.IMG`, `boot/config.txt`, `boot/fwstub.bin`, `boot/RUNNER.ROM` and `boot.json`.
2. It builds the simulator card of RobCo-Core's `docs/spec/STUDIO_CLI.md` from them, with the test tape `run_exit0` as `PIPES.HTP`. It writes `PIPBOY/PIPOS.CFG` and `PIPBOY/RUNNER.CFG` as the spec has the tool write them, so the package's own `boot/PIPOS.CFG` is not on the card. It reads each file back from the card and compares it with its source.
3. It starts QEMU with the arguments `boot.json` gives each board, in its default mode.
4. It needs the runner's done line with `result=exit rc=0` and the key of its run line.

`BOARD` picks the boards, `all` by default. A board QEMU lacks, missing mtools or a `boot.json` without the four boards fails it. Nothing skips. The tape is built by the local compiler; only the package is under test. A local package needs `make sdk-package SDK_GCC_RELEASE=<your gcc version>` first.

## Not done yet

- The card is made with mtools, as in `tests/test_runner.py`, not with RobCo-Core's FatFs as the spec says. The kernel reads both.
