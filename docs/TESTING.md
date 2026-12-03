# Testing

`make test` runs the host tests, then the target tests in QEMU on all four boards.

| Command | Runs |
|---|---|
| `make test` | `make test-host`, then `make test-target` |
| `make test BOARD=raspi0` | The same, with the target tests on one board |
| `make test-host` | `make check-pins`, `make check-pins-test`, the shell tests, the `libpip` test and the host unit tests |
| `make test-target` | The QEMU tests. `BOARD` picks one board, `all` by default. |
| `make check-pins` | Checks the CI workflow pins and the RobCo-Core doc links, see below |
| `make check-pins-test` | Runs both checks with a failing `git` |

## Host tests

`tests/host/test_<name>.c` files test the pure kernel code of `PURE_SRCS`: configuration parsing, boot lines and which of them are blank, the ROM runner helpers, the dispatcher and pointer helpers, the disk click's debt and limiter in `test_dsound.c`, with the pinned start ticks of a debt held at the cap at boot and under a ROM, the ROM pace, the 700 ms after the jump, the 300 ms after a ROM sound, the 3 s drop, the table of audio calls that cut a click or restart the 300 ms, `sample_rate` and the three sound calls among them, the boot note's rule on the stock text and what a due click does in the note's last 30 ms, the wait before the scroll, and the rules of each call group in `test_gfx.c`, with the three screen states: their results, a bad state, `present` and a ROM's end in the light, a holotape that leaves the state alone, and `power` against the screen table of `controls.c`, `test_input_events.c`, `test_audio.c` with the rate each sample call plays at and the rate per image, `test_levels.c` with the built-in levels and their gains at master 100 and 80, the gain, the kind, level and trim rules per caller and their error order, and a `PIPOS.SET` with an `[input]` section refused with the reason `key`, `test_time.c`, `test_storage.c` and `test_holo.c`. `test_holo.c` checks that the item kinds of `abi.h` equal the library's, that `pipos_holo_program()` accepts kinds 0 and 1 only, that data items and unknown kinds up to 255 are listed with their kind, and that a subtype above 255 is not listed. The loader refuses every item that is no program first, so the kernel's own program check in `run_tape()` has this host test alone. `test_storage.c` checks the offset rule of `file_seek` in `seek_check`, the dead mask after a pull in `tape_handles` and the handle check of `file_read` and `file_seek` in `handle_live`. `test_slot.c` checks the boot bit with the `boot_card_*` tests: a card in at boot reports it once beside `INSERTED` or `BAD`, a card that leaves first and every later card never, and a reset drops it. `test_settings.c` checks the `[input]` keys of `PIPOS.CFG`: the built-in 600, 3000 and 5, the edges of each range, `power_hold_ms = 0`, text that is no number, the `badvalue` report, a bad line after a good one that keeps the good value, a later good line that wins, the keys under another section, a syntax error, and the other sections beside `[input]`. `test_controls.c` checks the rules of the control layout, of which the kernel calls those of the push, the power button, the mode and the development keys. `power_table` crosses each state of the power button with each input, as `push_table` does for the push, and a second table checks a hold time of 0. Then: the list push's click and long push at the 600 ms edge, the long push stamped when it is found, at a late poll or a late release too, and never before another stamp, through a clock wrap, across an image start or end and when lost, the hold of a development key that only its own time ends, a press that only its own source ends, a release the kernel never got, which ends the push with a release only, a press the kernel never got, which starts a press stamped when found and leaves a held or dead push alone, the screen table, the power click and halt with a late release and a lost button, the volume wheel's net count, its look that waits while the library's queue holds events, and the master's clamp, the mode position and the holotape timer, with `mode_timer_table`, which crosses an idle and an armed timer with a position with and without a tape, a look at 999 and 1000 ms, and a reset, and the development keys per source. `test_sysabi.c` also checks `rand` with a fake generator read: a word of `0xFFFFFFFF` gives `0x7FFFFFFF` after one read with the limit of one tick period, a timeout and a missing board both give `-PIP_EIO` after one read, the call after a failed one reads again, the limit is `1000000 / PIPOS_TICK_HZ`, and the step of the boot check is 100 ms, then the rest of the 3 s, then 0. A timeout on a clock that did not move ends the check, a timeout with progress and time left goes on, and a word ends it at once. `test_abi.c` checks `sdk/include/pipos/abi.h` against the spec: struct sizes and offsets, call numbers, constants. `test_sdk_calls.c` builds the wrappers of `sdk/lib/syscall.c` with a fake `pip_syscall()` and checks the number and arguments each one passes. They use RobCo-Core's framework, `external/robco-core/tests/host/rc_test.h`. `test_bootlines.c` holds the fixed boot lines, `test_keyclick.c` the time the boot text takes to type, and `test_sysdispatch.c` the call index, the dispatch and the pointer helpers. `test_rescue.c` holds the rules of the rescue start: a push held from power-on opens the screen with `why=control`, one let go before the check or pressed after power-on does not, a lost expander has no say, a missing or damaged ROM opens it with the Restart row only, a turn stops at both ends, a push down from power-on chooses nothing until one release, each row's action and the text of the screen. A release from the script channel does not end the held push. Nor does it arm the rows of the screen: only a release on the pin does. With the longest ROM name and version, `ROM(1): VALID` still shows, on its own line. Every `test_*.c` file is found by wildcard.

RobCo-Core's `mk/host.mk` builds them. The `Makefile` sets `HOST_TEST_DIR`, `HOST_SRCS` to the pure kernel files of `PURE_SRCS` and `HOST_INCLUDES` to `kernel` and `sdk/include`. Each test links those files and the pure library, `external/robco-core/src/lib/`. It builds with `-Wall -Wextra -Werror` and with ASan and UBSan when the compiler supports them. `HOST_CC` picks the compiler, `HOST_SANITIZE=0` turns the sanitizers off. `make test-host` also runs the pin check, its test and three shell tests:

| Script | Checks |
|---|---|
| `build_dir_test.sh` | `BUILD` reaches the target tests |
| `sdk_example_test.sh` | `sdk/examples/hello` builds from its folder and from a copy outside the tree, with an absolute and a relative `PIPOS_SDK`, and as a holotape. Each result passes `rimg.py verify` with the right magic, subtype and load address. |
| `flags_json_test.sh` | `make flags-json` writes every field of the spec in order with its type, and no flag holds a path. The example tape and ROM built by `make` and by `flags_json_build.py`, which reads only `flags.json`, have the same SHA-256. |
| `sdk_abi_target_test.sh` | The `ABI` variable: `abi_version` of a ROM and a holotape, the same image with no `ABI` and with `ABI := 1.0`, bad values and a major other than 1 refused before any compile, a target above 1.0 and a target of major 2 refused with both versions named, the sample and sound calls built at 1.0, a rebuild when the value changes, and two builds of `libpip.a` with the same hash. |
| `sdk_rebuild_test.sh` | A ROM project rebuilds after each change: a source removed from `SRCS` leaves the ELF, a header edit rebuilds its object, a new `TITLE` reseals, new flags rebuild `libpip.a`, and a moved `BUILD` rebuilds the start code after an edit of the ABI header. `start.c` and `start.S` both link, objects stay in `BUILD`, and a failed seal leaves no image. |
| `sdimage_rom_test.sh` | `make sdimage` puts the hello example on the card as `PIPBOY/ROM1.ROM`, `ROM=<file>` puts that file, `ROM=none` puts none. `TAPE` names that differ only in case, a name not ending in `.HTP`, or a `CARD_DIR` file with a tape's name stop the build, and a long tape name only warns. It reads the card with mtools. |
| `outside_project_test.sh` | A ROM project in a temporary folder builds its ROM with `pipos-app.mk`, then calls `make -C <pip-os>` with an absolute `BUILD`. `kernel` builds only the kernel. `sdimage` and `bootdir` with `ROM=<file>` and `TAPE=none` build no example and write the same files. `CARD_DIR` lands on the card, a `CARD_DIR` file at a standard path stops the build in any case, `TAPE` takes a list, `SDIMAGE_DIR` is refused and `bootdir` keeps an existing `PIPOS.CFG`. |
| `bootdir_test.sh` | `make bootdir FIRMWARE=0` run again into the same `DIR`: an identical run changes nothing, a stale ROM or tape stops it, `CLEAN=1` removes only what `BOOTDIR.LST` names, and `PIPBOY/PIPOS.CFG` and the person's own files stay. |
| `check_pins_test.sh` | RobCo-Core's `check_pins.sh` with a git that always fails, as in the CI container: it passes on the real workflow and fails on a workflow with a wrong commit or a wrong tag |
| `workflow_exprs_test.sh` | RobCo-Core's `check-workflows` passes with no make override warning, and the goal CI runs names the guard |
| `sdk_package_inputs_test.sh` | `make sdk-package` takes only files git tracks: an untracked header is not in the package, and an untracked file in an input folder stops the build with its name |
| `conformance_bootdir_test.sh` | `make conformance-bootdir FIRMWARE=0` writes the same files as `build/conformance.img`, under the same names and with the same bytes. It needs no network, so it does not test the firmware download. |

`tests/host/libpip_test.c` tests `libpip.a` on the host: printf conversions and truncation, the split of long `pip_printf` output into `log` calls, the string functions, the heap, the self-check markers, the INI parser and the CRC. It is not a `test_*.c` file because it builds apart: the library sources get `tests/host/libpip_names.h` forced in, which renames `memcpy`, `strlen` and the others to `pipt_*` so they do not replace the host libc. `log`, `ticks_ms` and `mem_info` are fakes in the test. `make libpip-host-test` runs it alone.

## Target tests

The target tests boot `build/pipos.img` in QEMU with RobCo-Core's harness from `external/robco-core/tests/harness`. The harness loads a firmware stub, enters the image at `0x8000` like the firmware and reads the serial ports. `tests/conftest.py` loads RobCo-Core's pytest plugin, which adds the `--board` option and the `robco_build` fixture. `pytest.ini` sets the default boards with `robco_boards`. Pip-OS adds `--build-dir` and the `kernel_image` fixture, which builds the image in that directory once per session. The plugin builds only into `build` or `build/<variant>`, so `kernel_image` passes `BUILD` as a make flag and names the image itself. The first run creates `.venv` with pytest and Pillow.

The plugin removes a passing test's `tmp_path` when the test ends. A failing test keeps its folder. `ROBCO_KEEP_TMP=1` keeps them all. At session start the plugin stops QEMU processes that a dead earlier run left behind.

| File | Covers |
|---|---|
| `tests/test_boot.py` | Boot without a card: markers, boot text on the screen and the UART, input backends, power-on beep, the golden screen, the script commands, the RTC. Exactly one `ev=rng` with `rc=0`, decimal `us` and `wait_us`, `wait_us` not above `us`, before `ev=ready`. |
| `tests/test_card.py` | Boot with a card: a valid ROM, bad ROMs, a missing ROM, configuration values and errors, colour schemes, the holotape line, the default card from `make sdimage` running the hello example |
| `tests/test_input.py` | Events from the script channel and the serial console, control characters included |
| `tests/test_syscalls.py` | The served numbers in the `ev=syscalls` marker, and `-PIP_ENOSYS` from every call of `abi.h` the kernel does not serve |
| `tests/test_gfx.py` | The graphics calls: results, errors, limits, the screen goldens `gfx_*.png`, and who owns the screen before, during and after a ROM |
| `tests/test_input_calls.py` | The input calls with events injected on the script channel and the console. A click with the time of its release, a held push with one long push 600 ms or more after the press and no repeat, no click after a long push, and a flood of 16 Enter bytes and a dial step of which the ROM reads the newest 32 events. Also a switch event and a release of the push that RobCo-Core's queue drops while a ROM runs, once alone and once with a mode key after them. Those two tests run rounds, at most 8, until one drops each event, since the host decides when the bytes come. |
| `tests/test_input_gpio.py` | The four encoders and the list push through pin levels set over qtest, on every board. Each encoder turns two detents clockwise and three back, one Gray state at a time with a tap of the push as witness: the list knob, the submenu wheel and the tuner each reach the ROM and move only their own `read_dial`, and the volume wheel moves no dial and gives the ROM `PIP_EV_SYSTEM` with the master at each detent, with the kernel's `what=master` marker. A half state on GPIO 5 gives no button. A push held at power-on reads as down at the ROM's start and sends nothing, a script turn still passes meanwhile, and after the release the list knob turns and the next press starts fresh. The kernel's `ev=key` markers show the same events. The test holds each line until it sees the event, so a slow host only makes it slower. It does not show real contacts: QEMU has no pulls, no edges and no contact bounce, and a qtest write is far slower than a knob turned fast. Those stay on the hardware checklist. |
| `tests/test_system_controls.py` | The volume wheel with the `system_events` ROM and the test tape: one event per look with the master after it, at the limits too, the step of `PIPOS.CFG`, the console keys, two keys in one pass as a net count of 0, no image, keys sent during the boot text, a turn inside a holotape and one that waits at its end, the gain of a sound that plays, and no write to the card. Then the flashlight and the power button: the screen frame and the markers for each press, the state table walked by the buttons, one light event per press from any source, the click at the release, the halt after the hold time and none with a hold time of 0, the console keys `l`, `p` and `P`, `p` while the button is down, no image, a press inside a holotape, a power press held across a tape start, a light key that waits at a tape end, a click after a `power` call, a key sent during the boot text, and a lost release of the power button. The last one runs rounds until the library's queue drops the release, 8 at most, and fails with a message about the host when none does. |
| `tests/test_audio.py`, `tests/test_audio_sample.py` | The audio calls and `sample` through the trace backend |
| `tests/test_audio_rate.py` | `sample_rate` with the `audio_rate` ROM and the test tape: one buffer at 8000 Hz then at 37500 Hz, each `op=pcm_end` on time for its rate, a queued buffer that keeps its play's 8000 Hz after a change, the next new play at 37500 Hz, bad values, a tape that starts at 8000 Hz and the ROM's 37500 Hz back after it |
| `tests/test_audio_levels.py` | The sound calls with the `audio_levels`, `levels_click`, `levels_store` and `levels_store_eio` ROMs and the test tape, on a card with levels that differ. The kind of a play on its start line, a queued sample that keeps its play's kind, one `op=gain` for a level set while a sound of that kind plays and none for another kind, the master through `sound_level` and `volume`, one `op=stop` and no `op=gain` before a start of another gain, a holotape's games gain, trim, refused calls and reads, the ROM's kind back after it and the trim at 100 again, a kernel click as sfx under a radio ROM, `PIPOS.SET` on the card after `sound_store` and its gain on the next boot's beep, and `EIO` with the card gone with the levels kept |
| `tests/test_levels.py` | The `[audio]` levels of `PIPOS.CFG` with the `levels_kinds` and `audio_rate` ROMs and the test tape: the `sfx` level on the beep, no line change at full level, a holotape's games level, the built-in levels 30, 100, 80 and 50 with no card, a tone of each kind at its built-in level at master 100 and 80, and a key of `PIPOS.CFG` over its built-in level |
| `tests/test_input_settings.py` | The `[input]` keys of `PIPOS.CFG` in the `ev=config` summary: the built-in values without a card, three good values with no report, and three bad values and an unknown key reported in file order with the built-in values kept, and the three keys of the sample `boot/PIPOS.CFG`, uncommented, give the built-in values with no `badvalue` report. |
| `tests/test_levels_file.py` | `PIPOS.SET` at boot: a valid file sets the beep's gain, absent keys keep `PIPOS.CFG`, each broken file prints its `ev=levels` reason, and the work files a power cut leaves in a store give the whole old or new content, with nothing written, stored levels that win over the built-in levels, and a key the stored file lacks that keeps its built-in level |
| `tests/test_dsound.py` | The disk click with the system sound on: each click is the next table entry by the CRC of the table tool's dump, at 37500 Hz and the set volume, with its end, after the beep's end and 21 ms or more after the last one, the length of a click. A click over the boot note is an `op=pcm_mix` overlay and takes its turn in the same count. `tests/host/test_dsound.c` pins the limiter's three ticks between two clicks. The `ev=disk` stages come in order and the clicks never outnumber the sum of `owed`. A 3 MiB ROM: at most 40 clicks after `ev=disk at=rom`, and none after the jump, since that ROM exits at once with no card call. With the setting off or without a card: no `ev=disk` and no click. |
| `tests/test_click_rom.py` | Clicks under a ROM, with the `click_read`, `click_tone`, `click_status`, `click_refused`, `click_queue`, `sleep` and `audio_queue` ROMs. A ROM that reads files gets 1 to 8 clicks, the first 700 ms or more after its own `t0` mark, which comes after the jump. The same ROM with typing at 1 ms per character and no line delay, so the quiet second and the scroll run, still gets 1 to 8 clicks for the reads it makes in the first 700 ms. The sleep ROM, typing on, gets none. The `click_queue` ROM lets two queued samples end, reads a file, then calls `sample_queue` on a timer: some calls cut a click, and none answers `EBUSY`. A 2 s tone with reads under it: no click starts while it sounds. A click the ROM's next sound cuts ends with one `op=stop` and the ROM's line comes next. Without the clicks the ROM's trace is whole, and `audio_status` never reported a click. A ROM that asks `audio_status` every 10 ms while it reads gets whole clicks, each `op=pcm` with its own `op=pcm_end` and no `op=stop`, and every answer is 0. A ROM that repeats a refused tone every 100 ms while it reads still gets clicks. The `audio_queue` ROM with the sound on and typing off: without the clicks its trace passes the strict checks of `tests/test_audio_queue.py`. |
| `tests/test_boot_note.py` | The boot note: at 30 ms a character, one `op=voice` after line 1 and before line 2's text, with the rate, span count, length, volume and CRC of the table tool's `note.voice`. Its `op=pcm_end` comes the note's length or more after it. In between only clicks mix, as `op=pcm_mix len=789`, none in the note's last 30 ms. Plain and mixed clicks share one turn, and no record drops. At 2 ms a character or with the setting off, no note and no overlay. |
| `tests/test_typing.py` | Boot text that writes itself, and the system sound: the rest ramp, then the soft beep found by the CRC of the table tool's dump, the ramp alone with `beep = no`, the old name `key_click`, `system_sound` winning over it, bad values, and no sound with the setting off |
| `tests/test_tft.py` | The SPI panel in a test build: the panel picture against HDMI, the dirty rectangle, full frames, fallback to HDMI, refused pins, streaming while redrawing, no send when a ROM ends with the panel blanked, then one wake and one whole frame at `screen on`, with typing on or off (`test_boot_text_waits_for_screen_on_on_a_blanked_panel` and `test_typing_off_waits_for_screen_on_on_a_blanked_panel`), `power` with op 3 on a lit screen and op 2 twice: no send, one blank, no send (`test_power_same_state_does_nothing`), no send for a fault line in the light (`test_text_under_the_light_stays_hidden`), one wake then one console frame after a halt from off (`test_halt_turns_the_screen_on`), and the light of the `screen` command: one white frame, no send for the same state, a wake then a whole frame from off, and at `tft_rotation` 90 and 0 every pixel of the panel white in the light and the whole panel as before after `screen on`. See [SPI panel](#spi-panel). |
| `tests/test_screen_states.py` | The screen states off, on and light, set by the `screen` command: the light hides a presented frame and gives it back, `power` ends it, the states with no image, the same state twice, a ROM's end keeps the light (`test_rom_end_keeps_the_light`), a fault line written with the screen off waits for `screen on` (`test_fault_line_waits_for_the_screen`), a fault line in the light leaves every pixel white (`test_text_under_the_light_stays_hidden`), a panic in the light shows the console (`test_panic_under_the_light`), and bad words |
| `tests/test_time.py` | The time, sensor, battery and power calls, with and without QEMU's RTC model, and a halt from off that shows the console (`test_halt_turns_the_screen_on`) |
| `tests/test_storage.py` | Saves and files on a card image, read back with mtools |
| `tests/test_runner.py` | The runner ROM on the simulator card: a tape that returns 0 or 3, a missing tape, a bad CRC, a fault, a name the kernel refuses, a card read error, a tape the mode selector ends, each bad `RUNNER.CFG`, a new key per boot and a tape that prints runner lines of its own |
| `tests/test_holo.py` | The holotape calls, the sandbox and the state handover between the ROM and a holotape. `test_push_across_images` holds the push across a holotape's start and end, `test_press_waiting_at_tape_end` drives the push pin down while a holotape spins with no input call and checks that the ROM gets nothing of that press, `test_script_push_while_pin_held` holds the push pin and sends `key dial_push` from the script channel, and the ROM gets one press, one long push and one release with no click, and `test_mode_after_a_dropped_switch_event` sets the mode with a switch event that the start dropped. `test_item_kinds` puts a program and items of every kind on the card. The four data kinds, built by RobCo-Core's `rimg.py data`, are listed with their kind, name and title, and `holo_launch` refuses each with `-PIP_ENOEXEC` and `code=bounds`. Kinds 9 and 255 are listed with their value and not launched. A file of kind 256 and a data item of `0x130` bytes are not listed. It runs in QEMU only, not on a board. The host decides whether a round drops its event, so the test follows `tests/hosttiming.py`: a boot with no such round cannot judge the rule, and a round that set the mode only after the tape started fails. |
| `tests/test_hang.py` | The hang rule with `hang_ms = 5000`. The ROM `spin` restarts the board with `ev=hang what=rom` and a second `ev=boot`, with no `ev=reboot`. The ROM `holo_hang` launches the tape `busy`, which spins with no call: it ends with `holo_kill reason=hang`, `holo_launch` returns `-PIP_ETIMEDOUT` and the ROM still answers. The ROM `sleep` and an idle kernel run three times `hang_ms` with no `ev=hang`. `hang_ms = 0` lets `spin` run 30 s. Slow boot lines stand in for a slow ROM load, since no test hook slows the load itself. The largest tape, the whole 4 MiB slot, loads and runs; in QEMU the load takes far less than `hang_ms`, so it does not prove the stamps inside the load. Every boot prints `ev=reset rsts=<hex>` right after `ev=boot`. With `[watchdog] hardware` off, the default, the ROM `sleep` runs 20 s with one boot. The `test_qemu_gap_` tests and `test_hardware_on_does_not_reset_the_boot` show the QEMU gap with `hardware = on`: QEMU restarts at the arming, at `ev=jump` or after `ev=ready rom=0`, after every boot line. A board counts instead; only the hardware checklist shows that. |
| `tests/test_rescue.py` | The rescue start. qtest drives every input line high before the guest starts except GPIO 16, the list push, which QEMU then reads low: the push is held from the first instruction, as in `tests/test_input_gpio.py`. No kernel hook was added for it. A held push prints `ev=rescue why=control` with no `load` or `rom` line yet, and the screen, read with `dump`, shows the three rows with Start marked. A push from power-on chooses nothing. A push let go at `ev=input` boots as usual with no `rescue` line. Start runs the ROM `start_flags`, which reads `start_flags` 0 and the stored levels of `PIPOS.SET`. Start with defaults gives `PIP_START_DEFAULTS` and the built-in levels although the card holds others. Restart gives `ev=reboot source=rescue` and a second `ev=boot`. A card with no ROM and one with a damaged ROM print `error`, `rom`, `rescue why=rom` and `ready rom=0` in that order, and show the Restart row only. The card image QEMU wrote to is compared byte for byte before and after each row: the harness gives QEMU the image file itself, not a snapshot. The screen stays open past `hang_ms = 5000` with no restart. With the screen off, a turn moves the mark but the screenshot stays black; the screen back on shows the moved mark. With the test build of `tests/test_tft.py`, Start in the light or with the screen off sends no panel frame up to `ev=ready`, with typing on and off: the panel stays white in the light, the screenshot stays black when off. Screen on then shows the boot text on the panel. A `key dial_push` line before the check leaves the held push held and the screen opens with `why=control`. Two `key dial_push` lines on the open screen, with the pin still held, choose nothing; the pin's release then arms the rows and Start runs. A held push with a damaged ROM prints one `error` and one `rom` line. On a card with no ROM, a tap of the push on its pin during the boot text chooses nothing: the screen stays open with no `reboot` line, and a push on it then restarts. A script turn of the list knob before the check leaves the mark on Start. A normal boot keeps its order of lines with no `rescue` line; no time is asserted. |
| `tests/test_slot.py` | The holotape slot in a test build, with the RAM card backend. Its ROM, `holo_slot`, picks each action by the value of one dial event, and plays a sample on the push. See [Holotape slot](#holotape-slot). |
| `tests/test_item_calls.py` | `holo_open` and `file_seek`. On the boot card the ROM `item_calls` checks itself: seeks in a data item and in a plain file, every error of both calls, the shared table of 8 handles, and a launch of the tape mode `items`, which checks both calls from a program. The slot tests run the ROM `item_slot` on the test build of `test_slot.py`. It acts on one list dial value: 2 reads the mask, 10 opens `ITEM.HTP`, 11 seeks to `0x140`, 12 reads 8 bytes, 13 closes, 14 opens `BOOT.HTP` as a second handle, 15 reads it, 16 reads 8192 bytes, 17 launches `PROG.HTP` with the tape mode `itemwait`. That mode opens `ITEM.HTP`, then seeks and reads every 20 ms and returns the first error as a positive number. The tests check that the tape shadows the boot card, that a pull kills the tape's handles and leaves a boot card handle alive, that a dead handle stays dead when a tape goes in again, a read that meets the pull, a read error with the tape in, and a program's handle. |
| `tests/test_side_files.py` | A card with macOS side files, dot folders, hidden and system files: the holotape count, `holo_enumerate`, `dir_list` and a save match a clean card |
| `tests/test_rom.py` | Running the test ROMs: exit and return, entry state, each system call, the `sleep_ms` range and lengths, bad pointers, unknown numbers, saved registers, faults, script commands while a ROM sleeps or spins, the `libpip` self-check. `ev=rng` comes before `ev=jump`. An image of any minor of the kernel's ABI major runs, and an image of another major is refused with `rc=abi`. |
| `tests/tools/test_card_tool.py` | `tools/card.py` on its own, without a build or QEMU: the `TAPE` and `CARD_DIR` rules, the staged-card check and each `bootdir` stop, links at every position in `DIR` and in the sources, `BOOTDIR.LST` lines, read-only folders, and a sweep of 300 random trees from a fixed seed. Either a run stops and `DIR` is unchanged, or it holds exactly the staged files plus the files it left alone, and a file outside `DIR` that links point at never changes. Cases that need two spellings of a name run only on a case-sensitive temp folder; the run prints which branch it took. The read-only cases skip as root, as in the CI container. |
| `tests/tools/test_sdk_package.py` | `tools/sdk_package.py` on its own, without a build or QEMU: the archive it writes is the same bytes twice, and the checker refuses one break of each rule. See [SDK_PACKAGE.md](SDK_PACKAGE.md). |
| `tests/test_sdk_boot.py` | The kernel an SDK package ships, with only the package's files: the simulator card, QEMU from its `boot.json`, the runner's done line with `rc=0`. It runs only with `--sdk-zip`, through `make sdk-boot-test SDK_ZIP=<zip>`. A run of the whole folder leaves it out without `--sdk-zip`, and a run that names the file skips its tests. See [SDK_PACKAGE.md](SDK_PACKAGE.md#the-boot-check). |
| `tests/tools/test_sound_table.py` | `tools/sound_table.py` and the committed table, without a build or QEMU: the bytes against a recorded SHA-256, two runs equal, `--check` passes and fails after a changed parameter, the click ceiling refused, the rate bound of 37500 Hz, the sizes, room for 22 steps over the click ceiling, each click's level and mean, its loudest millisecond, its energy by band from a small DFT, the blip's two pitches by DFT and by zero crossings, its levels and edges, and the beep's pitch, level and edges. For the note: the engine's sine CRC and test vector, the one rounding, the committed spans and a recorded SHA-256, the pitch at each span's start within 0.1 percent of the curve and within 0.01 percent inside every span, the phase and `inc` carried from span to span, a level that rises only in the fade in, the second partial, the end rule, the engine's limits, `SOUND_NOTE_MS`, `note.voice` and `note.wav`, and a render whose neighbouring samples never differ by more than the pitch and level allow. One test builds RobCo-Core's `src/lib/audio_voice.c` with the host compiler and compares 20000 samples of the note. It is skipped until the pinned RobCo-Core has that file. `make test-host` runs it, and `tests/host/test_sound_table.c` checks the ceiling, the span limits, the phase carry and `SOUND_NOTE_MS` on the linked table. |
| `tests/host/sound_table_make_test.sh` | A stale table, from a changed copy of the parameters given as `SOUND_PARAMS`, stops `make kernel` with its message before it writes the image, on a fresh build and over a built one. An up-to-date table builds. `make -n` of `all`, `kernel`, `sdimage`, `run`, `bootdir`, `test-host` and `test-target` runs the check before the table compiles. |
| `tests/test_boot_scroll.py` | The end of the boot with the sleep, hello and `fault_undef` ROMs. With sound and typing on: `ev=quiet` after the line before the last and before the last line, no click start after it in the log, and by `t_ms` none more than one tick after it but the last click of the boot, 13 blips at 37500 Hz with the CRC of the table tool's `blip.u8`, in order, the blip of line i 1000 ms plus i steps of 40 ms or more after `ev=quiet`, less one tick, `ev=scroll lines=15 blips=13` before `ev=jump` and no audio record after it, since these ROMs make no card call. The console dump is empty under the ROM and holds the boot text after `kill`. Sound off: the scroll with `blips=0`, no `ev=quiet`, and the text back after `exit`. A fault: the text, then the fault line. No ROM: `ev=quiet` and no scroll. Typing off: no `ev=quiet` and no scroll. Typing off with the `blank_end` ROM, ended by the push or faulted by a dial turn: a ROM that blanked the screen and then exits or faults leaves it off. The console holds the boot text, then the fault line, and `screen on` shows them (`test_typing_off_keeps_a_blanked_screen_off` and `test_typing_off_holds_a_fault_on_a_blanked_screen`). |
| `tests/test_boot_sound_log.py` | Saves the serial log of one boot with the sound on. It runs only with `--boot-sound-log`, through `make boot-sound`. See [Hearing a boot](#hearing-a-boot). |
| `tests/tools/test_lore_text.py` | The boot head, without a build or QEMU: the six lore lines are in `kernel/bootlines.c` once and in no other source file, and the kernel version of `kernel/robco_config.h` is not `7.1.0` and is in no line of `pipos_boot_head`. |
| `tests/tools/test_one_abi_text.py` | The text of `sdk/`, `kernel/` and `conformance/`, without a build or QEMU: no line names the ABI version that added a part, such as "since ABI" or a number of an earlier ABI. |
| `tests/tools/test_hosttiming.py` | `tests/hosttiming.py` on its own, without a build or QEMU: the stream judgement on the numbers of the failing CI run and of normal runs, the chains, the panel retries, and the session rule. See [Host timing](#host-timing). |
| `tests/test_env_hygiene.py` | No test copies the host environment; a failing test with `minimal_env()` prints no environment value |
| `tests/test_conformance.py` | The conformance ROM on the card from `make conformance-card`, with scripted answers, in auto mode, and in auto mode with the clock chip. See [Conformance ROM](#conformance-rom). |

QEMU's random generator has a word on every status read and no warm-up. So the target tests show only that the kernel starts the generator and reads it through the new call. They cannot show a wait, a timeout or `-PIP_EIO`. The `rand` cases of `tests/host/test_sysabi.c` cover those, with RobCo-Core's `tests/host/test_rng.c` for the driver.

While a test VM runs, RobCo-Core's harness sends QEMU a monitor ping every 20 ms. This keeps a rare QEMU stall on `raspi0` and `raspi1ap` from hanging a boot. `ROBCO_QEMU_KEEPALIVE=0` turns it off. When a wait times out, the error also shows a guest state dump, with function names from `build/pipos.elf` next to the image. See [QEMU keep-alive](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/TESTING.md#qemu-keep-alive).

The helpers live in the SDK, in `sdk/testing/pipos_testing/`, so a ROM project can use them too. `tests/pipos_helpers.py` re-exports them. Each card test builds its own SD card image with mtools in a temporary directory. `make_rom()` builds a `ROM1` file with a title, an icon, a name and a version through `pack` in RobCo-Core's `tools/rimg.py`. Its payload starts with `exit(0)`, so the kernel runs it and returns to the main loop. The broken ROMs start from a valid one and change one field: a bad CRC, a size past the ROM slot, a header without the META flag.

A test that runs a subprocess builds its environment with `minimal_env()` from RobCo-Core's `harness.env`, and passes the variables it needs as arguments. Never copy `os.environ`: pytest prints locals when a test fails, so a copy puts every host secret in the log. `tests/test_env_hygiene.py` fails on such a copy.

## Hearing a boot

QEMU has no PWM model, so nobody hears a QEMU boot. `make boot-sound` rebuilds what the audio pin would play:

1. `tests/test_boot_sound_log.py` boots a card with `char_delay_ms = 20`, `line_delay_ms = 200`, `volume = 80`, the beep and `system_sound = yes`, and the sleep test ROM, which makes no sound and waits, on one board, `raspi0` unless `BOARD` names one, and saves the serial log in `build/boot_sound/serial.log`.
2. `tools/sound_table.py --dump` writes the sound table as `.u8` files and the note as `note.voice` in `build/boot_sound/pcm`.
3. RobCo-Core's [`tools/audio_preview.py`](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/tools/audio_preview.py) reads the log's `ev=audio` markers and writes `build/boot_sound.wav`.

The file holds the rest ramp, the soft beep, the disk clicks, the boot note with the clicks mixed over it, the quiet second and the scroll's blips. The test waits until no sound has come for 2 s, so the log holds every click.

The target removes the old log and the old file first. If the boot is skipped, for example because QEMU or mtools is missing, it stops with an error and writes no file.

The tool lives in RobCo-Core with its engines and its tests. Its docstring and `--help` say what it reads, how it rounds and what it does not model. The library's [audio preview guide](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/guide/PROJECT_LAYOUT.md#audio-preview) says how to run it. A tone in the file assumes the kernel's peak, 127, unless `--tone-peak` says else.

How the file differs from the device:

| | The file | The device |
|---|---|---|
| Sample values and rate | The same 8-bit steps at their rate, held per carrier period | The same, if the PWM takes a new duty once per period. Not checked. |
| Card reads | Take almost no time in QEMU | Take tens of milliseconds and hold the text while they run |
| Late IRQ | Not modelled | Skips samples |
| Volume changed during a play | The play keeps the volume of its start, since the trace prints no line for the change | The samples that follow take the new volume |
| Above 15 kHz | What the player keeps | Copies of each sound, and a 17.9 kHz filter that removes little |
| Speaker | Headphones or a laptop | A small speaker behind a class D amplifier and a trimmer. Loudness and colour unknown. |

The file is a preview, not a measurement. Nobody has compared it with a board.

## SPI panel

QEMU models the SPI0 controller but no panel. Writes go out and every byte read is 0, so `tft_read_id()` reports no panel.

`tests/test_tft.py` builds a second kernel into `<build-dir>/tft` with `EXTRA_CFLAGS=-DPIPOS_TFT_TEST`. That build:

- taps every byte sent to the panel with its DC level, and prints `ev=tft_send why x y w h bytes crc` per send. `why` is `full`, `diff`, `retry` for the whole frame sent again after a failed send, `outside` for the strip below a portrait picture filled white by the light or black after it, or `wake` for the sleep out and display on commands that wake a blanked panel. `crc` is the CRC-32 of the stream, each byte fed with its DC level first, as RobCo-Core's `examples/tft` does.
- keeps every byte since `tft_init()` from `0x00D80000`, up to 2.5 MiB.
- answers the `tftdump` script command with that transcript. `C` lines hold command bytes. `D` lines hold data as 16-bit words in hex, with `*<count>` for repeats. An `end bytes=<n> full=<0|1>` line closes it.
- waits after each send until the bytes would have left the wire at the rate set, so timing is not shorter than on a panel.
- accepts `[display] tft_test = panel` to treat the panel as present, and `tft_test = fail` to give `tft_init()` a config it refuses.

What the tests of the light can check and what they cannot:

| Display | What a test checks | What it cannot check |
|---|---|---|
| The framebuffer, HDMI | The QEMU screenshot, pixel for pixel: white everywhere, black everywhere, the frame, the console | The border around the surface. QEMU's 640 by 480 mode has none. |
| The SPI panel | The bytes the kernel sent, read back by `tftdump` and turned into a picture by the panel model, and the `ev=tft_send` markers with their kind and rectangle | A real panel: its white, its backlight, how bright the light is, and what its strip below a portrait picture holds after the start. The model starts black there. Nothing here ran on hardware. |

`test_shipped_image_has_no_hook` checks that `build/pipos.img` holds none of this and answers `tftdump` with an error.

`build/host/panel_model`, from `tests/host/panel_model.c`, feeds the transcript to RobCo-Core's ILI9341 model, `external/robco-core/tests/host/ili9341_model.h`, and prints the picture as the panel shows it. It fails when the byte count differs from the dump's `end` line. The test compares it with the HDMI screenshot of the same frame: every pixel, after scaling down by 2 and conversion to RGB565.

A whole frame is about 150 KiB on the wire. The repeat counts shrink flat colours. After a boot with `backend = both`, the transcript holds 189861 bytes, the boot console frames, and the dump is about 85 KB of text. It takes about 0.4 s in QEMU, whose serial ports have no baud rate. At 115200 baud it would take about 7.4 s. A frame with no repeats would be about 300 KB of hex, about 27 s.

A full-frame `present` takes about 128 ms on a panel at 9.62 MHz, and 200 to 600 ms in QEMU. QEMU's `raspi3b` starts all four cores. RobCo-Core's harness points cores 1 to 3 at its AArch64 shim too, and the firmware stub parks them in `WFI`, for every boot. Its canary V18 checks this. Before it did, they looped through an exception vector and held QEMU's big lock often. The kernel's polled SPI needs that lock on every register access, so a present took 3 s there on a Mac and 8.8 s on a GitHub runner. The streaming test uses 8 s chunks, so a present has a margin of about 20 times.

## Control expander

`tests/test_expander.py` boots with QEMU's `pca9554` model on I2C bus 1 at `0x20`: `device_args()` of RobCo-Core's `harness.pigpiox` gives the QEMU arguments, and every boot has `qtest=True`. `PiGpiox` drives the lines: lines 0 to 4 are the selector, 5 the flashlight and 6 the power button. A line set in `pre_start` is what the kernel reads first. QEMU's model always answers, so a test build with `-DPIPOS_XPAD_TEST`, built into `build/xpadtest`, adds the script command `xpad detach` and `xpad attach`. Each replies `rc=<n>`. Detached, the reads fail and the expander goes lost. This tests QEMU's model only, not a real chip.

## Mode selector and holotapes

`tests/test_mode_exit.py` checks that a new position of the mode selector ends a holotape that still runs 1000 ms later. The ROM `system_events` launches `TAPE.HTP` for the list dial values 31 to 35 and prints `last`, `mode` and `ticks` in its `ev=launched` line. The tape modes are `mode_ignore`, which reads events and never exits, `mode_exit`, which exits with 9 at its `PIP_EV_MODE`, `mode_late`, which spins with no system call past the time and then exits, and `mode_none`, which sleeps 1500 ms and exits with 7. The tests cover a position from the script channel and from a console key, an exit in time and after it, a second position, a position before the tape and in the pass at its start, the next tape, a ROM and the `kill` command. `test_second_position_does_not_restart_the_time` skips with a reason that starts with "host timing:" when the host does not bring the two positions 300 to 900 ms apart.

No QEMU test drops a switch event inside a tape: `sync_switch()` already calls `take()`, so the lost-event repair needs nothing new. No QEMU test shows that a pulled card wins over the selector at the same call. The order of the two checks in `on_svc()` is the proof.

## Holotape slot

QEMU has no SD card on SPI0, so the real slot driver cannot run there. A test build with `-DPIPOS_HOLO_TEST` replaces it with `kernel/slot_test.c`, a card served from RAM. `tests/test_slot.py` builds it into `build/holotest`. The test puts card images in guest RAM with QEMU's `-device loader`, card `n` at `0x02000000 + n * 0x00800000`, and drives the slot with the `holo` script command:

| Command | Effect |
|---|---|
| `holo insert <n> <blocks>` | Card `n` goes in. The backend reports it present after 250 ms, as the driver's debounce. Replies `t_ms`. |
| `holo pull` | The card leaves. Replies `t_ms`. |
| `holo pullin <ms>` | The card leaves `<ms>` from now. It reaches a tape that keeps the script channel from running. Replies `t_ms`. |
| `holo readfail` | The next read fails with the card in |
| `holo readpull` | The next read pulls the card |
| `holo refuse` | The next attach ends in `SD_ERR_CMD` |
| `holo slow` | The next attach ends in `SD_ERR_SLOW` |
| `holo again <k>` | The next `k` attach starts return `SD_ERR_AGAIN` |
| `holo attachpull` | The next attach's first step pulls the card and returns `BLK_ERR_NOMEDIA` |
| `holo delay <ms>` | Every attach steps for `<ms>` before its result, as a slow card. Each step returns at once. |
| `holo pending` | Replies `attaching=<0\|1> t_ms`: 1 while an attach runs |

A card can also be in at boot. The test loads a boot record at `0x04000000`, behind the four card images: three little-endian words, the magic `0x544F4F42`, the card number and its blocks. The backend's `init()` then starts with that card in. `test_boot_with_card_in` and `test_boot_with_bad_card_in` use it to check `PIP_HOLO_EV_AT_BOOT`. A record with a card number out of range leaves the slot empty. A real board needs no record: its slot driver reads card detect at boot.

The backend's attach is stepped like the library's. A start that runs prints `ev=holo_attach_start t_ms`. Each attach, a refused start included, prints at its end `ev=holo_attach rc ms polls steps t0_ms t1_ms pcm0 pos0 pcm1 pos1`. `polls` counts the `pipos_poll()` passes after the start's pass, `steps` the step calls. One step per pass makes them equal. `t0_ms` and `t1_ms` are `tick_ms()` at its start and end, the clock of the audio trace's `t_ms` within one tick. `pcm0` and `pcm1` are `audio_busy()` at its start and end. `pos0` and `pos1` are the samples the current PCM play has output then. Each pair is read with IRQs masked. The slow attach tests judge the sound from these fields. Where they read the audio trace, they first wait for the ROM's `ev=wait` after a marker that comes after the records they need, then send a `holo` command. The trace prints at the start of each `pipos_poll()` pass, so the pass that answers has printed those records. `test_shipped_image_has_no_test_backend` checks that the shipped image holds none of it and answers `holo` with `err unknown command`.

The `slow` case of `test_attach_fails_in_steps_then_card_works` is the test of the late token limit in [ARCHITECTURE.md](ARCHITECTURE.md#a-slow-card): a stepped attach that ends in `SD_ERR_SLOW` makes the card bad.

Some item paths have no test:

- The kernel's check of `dead` between two chunks of one `file_read`. Without it the library answers `FS_ERR_BADF` for the stale handle and the result is the same. The check is there so that the kernel never asks the library about a handle of a detached volume.
- A pull between the search and the open inside one `holo_open`.
- A read error on the boot card through `file_seek`.
- The real slot driver, its card detect at power-on, and a real card.

Both item calls, the dead handle and the boot bit ran in QEMU only, the tape side on the RAM card. Nothing ran on a board. Nobody measured the read speed of a real tape. No ROM of this repository plays or shows an item.

What the backend can fake: card detect, the debounce, each attach result, a read error, a pull at any read or step, a slow attach. What it cannot: the real `holo.h` driver and its step bound, its pins, the bus buffer and supply, SPI0 timing and sharing with the panel, the lock tab, a card that answers slowly in the middle of a read. The real driver has met only RobCo-Core's card model in its own tests. No board with the slot exists yet, so the shipped path is unverified until hardware.

## Host timing

QEMU runs without icount, so the guest clock follows the host. A stalled host stretches guest time, and a test with a time limit can fail with a correct kernel. `tests/hosttiming.py` judges such tests with numbers from the same run.

Host timing may excuse only the check that the evidence explains. A test states its checks with `split_checks()` or `judged_split()`. The strict part holds every check a slow host cannot break, and it fails in every run. Each timed check is a `Timed` with a name and its own evidence. A timed check fails unless its own evidence is present, whatever the other checks show:

- `test_stream_while_redrawing`: the ROM reports `max_gap_ms`, the longest time between two queue calls. Strict: the frame count and the full send count, every chunk once, in order, with its CRC, each chunk played in full, and the end of the stream. Timed `underrun`: excused when the gap plus one 10 ms tick reaches a chunk. Timed `late switch`, more than 500 ms late: excused when the gap reaches a chunk and also the switch's lateness. A fresh start after an underrun starts a new time base.
- `test_sample_queue`: the ROM reports `ev=l_gap max_ms`, the same gap in the long chain of 250 ms chunks. Strict: the whole trace before the long chain, every long chain chunk once, in order, with its length and CRC, and each chunk played in full. Timed: `underrun` and `late switch`, as above. An underrun is the only trace change a slow host can cause: a `pcm_end` then a fresh `pcm` of the same chunk in place of its `pcm_next`.
- The `tft` tests that check exact sends, in `tests/panelsends.py`: a retried present adds one whole-frame send with `why=retry` and cuts the failed send short. The kernel prints `ev=display_error op=present` before the first retry of a run. The tests take out each retry send and check every other send, rectangle and byte count in every run. Timed `bytes of a retried present`: only the byte count of a send the kernel retried, excused by that retry.

The slot tests in `tests/test_slot.py` raise `CannotJudge` themselves. Each checks every result that does not depend on timing first. It excuses a run only when the run did not meet its case, and only with a second piece of evidence that a kernel fault cannot give. `holo insert`, `holo pull` and `holo pullin` reply `t_ms=<tick_ms()>`, the time they took effect:

- `test_pull_while_slot_tape_runs`: the pull must land while the tape runs. The ROM's `ev=launch` carries `t_ms`. A launch that returns before the pull was due fails. A pull before the load is excused only with `-PIP_ENOENT` or `-PIP_EIO` and no `holo_start`. A pull after `holo_start` and before the tape's `ev=tloop` is excused after the kill checks.
- `test_pull_in_debounce`: the pull must land within the 250 ms debounce. An attach is excused only when the pull came 250 ms or more after the insert, by their `t_ms`.
- `test_slow_attach_keeps_main_loop`: strict in every run, the attach's own witness: `rc` 0, `ms` 1200 or more, `steps` 2 or more and `polls` equal to `steps`. A `holo pending` sent during the attach must reply `attaching=1`. A reply of 0 is excused only when its `t_ms` is past the attach's end. The sample must play at the attach's start and end, `pcm0` and `pcm1`. A sample not playing then is excused only when its 7.5 s length says it was due to end by then.
- `test_slow_attach_keeps_a_stream_live`: strict, the same witness, an attach a debounce after the insert and at least 12 chunks queued. A play must run at both ends of the attach, with no `pcm_end` in it and a `pcm_next` every 100 ms through it. A stream that ran dry is excused only when the ROM's `ev=maxgap ms`, its longest time between two queue calls, plus one tick reaches a chunk.
- `test_pending_attach_no_tape_yet` and `test_pull_in_pending_attach_then_second_card`: the attach steps for 3000 ms, and the listing, launch, mask and pull must land inside it. `holo pending` checks that afterwards. A reply of 0 is excused only when the attach's marker shows the stepped witness above and the reply's `t_ms` is 3000 ms or more after the start. A kernel that held the loop fails the witness.

When the timed checks fail and each has its evidence, the test runs again, up to 4 runs. Then it skips with a reason that starts with `host timing:` and prints the numbers. Any other failure fails at once.

A skip must not hide a failure. The session counts `host timing:` skips per board, lists them at the end, and fails when any board has more than one. A skip belongs to the `board` parameter of its test. Skips of tests without one count together under `no board`. `--timing-skips-max=<n>` allows n skips per board. `make test-target` prints every skip reason with `-rs`. `tests/tools/test_hosttiming.py` tests the judgement and the rule without QEMU.

## Test ROMs

`tests/roms/` holds small ROMs in C. `make` finds them by wildcard and builds each one through `sdk/pipos-app.mk` into `build/roms/<name>/<name>.rom`. They share one `libpip.a`. `rt.h` gives its self-check markers, `pipos/selftest.h`, the short `rt_` names. The `test_rom` fixture reads them, and each test puts one on its card as `/PIPBOY/ROM1.ROM`. The ROMs report results through the `log` call as `@RC stage=testrom` lines.

A test that is not about the controls should not depend on which control it uses. Test ROMs use only the list knob and its push: `RT_BTN_PUSH` in `rt.h` is the push, `rt_dial()` reads the list knob, and `rt_wait_push()` waits for a press of the push. In Python, `click(vm)` sends a push, pressed and released in one script command, `turn(vm, detents, dial=0)` sends one dial event, `long_push(vm)` sends a long push, `mode(vm, pos)` sets the mode selector and `volume(vm, detents)` turns the volume wheel. A test reads the ABI version from `sdk/include/pipos/abi.h` with `abi_version()` and does not repeat the number.

### Development keys

The control layout has no up, down, left, right, select or back. The old test lines and console keys still work, as the control each one stands for. `pipos_ctl_alias()` in `kernel/controls.c` holds the table.

| Line on the script port, or key on the console | What an image gets |
|---|---|
| `key up`, `key up 1`, Up | `PIP_EV_DIAL`, list knob, -1 |
| `key down`, `key down 1`, Down | `PIP_EV_DIAL`, list knob, +1 |
| `key left`, `key left 1`, Left | `PIP_EV_DIAL`, submenu wheel, -1 |
| `key right`, `key right 1`, Right | `PIP_EV_DIAL`, submenu wheel, +1 |
| `key select`, `key select 1`, Enter | A press, a release and a click of the push, all at one time. Nothing while the push is down. |
| `key back`, `key back 1`, Backspace, a lone Escape | A press of the push, its long push after the hold time, then its release. Nothing while the push is down. No other event ends the hold first, and `key dial_push 0` during it does nothing. |
| `key <any of those six> 0` | Nothing |
| `key dial_push`, `key dial_push 1`, `key dial_push 0` | The push itself, timed as sent |
| `dial <n>`, `dial <i> <n>` for `i` 0 to 2 | `PIP_EV_DIAL` on that dial |
| `dial 3 <n>`, `-`, `=` | The volume wheel: the master moves by the detents times the volume step, and an image gets `PIP_EV_SYSTEM` |
| `key light`, `key light 1`, `l` | A press of the flashlight button: the screen state changes and an image gets `PIP_EV_SYSTEM`. `key light 0` does nothing. |
| `key power`, `key power 1`, `key power 0` | The power button itself, timed as sent: a click at a release before `[input] power_hold_ms`, a halt once it is down that long |
| `p` | A power click at once. Nothing while the power button is down. |
| `P` | A press of the power button that only the halt ends. With a hold time of 0, a click at once. Nothing while the power button is down. |
| `switch 0 <pos>` for 0 to 4, the characters `1` to `5` | `PIP_EV_MODE` when the position is new |
| `switch 0 <pos>` for 5 to 31 | Nothing. The line still answers `ok`. |
| `[`, `]` | `PIP_EV_DIAL`, tuner, -1 and +1 |

So `key <name> 1` no longer holds a button for the six old names. Only `key dial_push 1` holds the push. A press of the push has one owner, the source that started it, and only that source ends it: while the GPIO pin holds the push, Enter or `key dial_push` sends nothing, and `test_script_push_while_pin_held` in `test_holo.py` checks it. The library stamps the press and the release of `key dial_push` one right after the other, so their times are the same millisecond or one apart.

A development key reaches the kernel only as an event in RobCo-Core's queue of 32, and the library keeps no state for it. When more than 32 events arrive between two polls, the queue drops the oldest, and a dropped development key is lost: its turn moves no dial position and its mode key sets no mode. The real dials and the real switch do not have this limit, since the library keeps their totals and position. A mode key that comes after a dropped switch event keeps its mode. When the queue drops the press of the real push while it stays held, `test_lost_press` checks that the image still gets a press, a long push after the hold time and the release, in that order.

| ROM | Does |
|---|---|
| `hello` | Logs a line, then `exit(7)` |
| `ret5` | Returns 5 from `pip_main` |
| `exit300`, `retneg` | Exit with 300 and return a negative value, for the low 8 bits of the status in `test_rom.py` |
| `tramp` | Returns through the `lr` it got at entry |
| `entry` | Reports the registers at entry and the startup block |
| `calls` | Calls each system call, with good and bad arguments, `sleep_ms` with `0x80000000` and `0xFFFFFFFF`, and sleeps from 1 ms to 50 ms timed with `ticks_ms`. `regs.S` checks r4 to r11, sp and lr across a call. |
| `fault_<case>` | One fault each, from `fault.c`: `wrkern`, `rdperiph`, `jmpkern`, `undef`, `priv`, `null`. It logs the faulting address first. |
| `sleep`, `spin` | Never end, with and without `sleep_ms`. With the hang rule on, `spin` restarts the board after `hang_ms`. |
| `enosys` | Calls each number of `PIP_SYSCALLS` that the kernel does not serve. `test_syscalls.py` writes the served numbers into the ROM's `served_map` and reseals it before the boot. |
| `sdkcheck` | A ROM project of its own in `tests/roms/sdkcheck/`, built only with `pipos-app.mk` and `libpip.a`. It checks printf through `log`, the string functions, and heap exhaustion and recovery, and prints one `ev=check name=<name> ok=<0\|1>` line per check. |
| `gfx_*` | The graphics calls, the scenes of the screen goldens, a ROM that never presents, and exit and fault after drawing |
| `input` | The input calls, driven step by step from `test_input_calls.py`: the start state, bad pointers, every development key, the dials, timed waits, the overflow, the stamps, the click, the hold, the release after a long push and the flood |
| `system_events` | Prints every event with the master read after it, and takes values of the list dial as commands: a tone, a spin with no input call, a call of `power` with op 2, a launch of the test tape in its mode `wheel`, `push_spin`, `screen 2` or `screen 0`, and the end. It presents one frame of a known colour first, and prints `read_buttons` with each event. For `test_system_controls.py`. The tape mode `screen <state>` waits for one `PIP_SYSEV_SCREEN` with that state and checks that its own `power` call gets `-PIP_EPERM`. The tape mode `wheel` sets a trim of 40 and checks that the wheel sends it the master and leaves its trim. |
| `push_image`, `push_pending`, `mode_image` | The push held across a holotape's start and end, a press that waits in RobCo-Core's queue when a holotape ends, and the mode after a dropped switch event, for `test_holo.py` |
| `lost_input` | Reads the mode and the push after the test made RobCo-Core's queue drop a switch event and a release of the push, driven by `test_lost_input` and `test_mode_key_after_lost_switch` in `test_input_calls.py` |
| `lost_press` | Reads the push events, in order, after the test made RobCo-Core's queue drop the press of a held push, driven by `test_lost_press` in `test_input_calls.py`. `test_script_push_while_pin_held` in `test_holo.py` uses it too, with the push pin held |
| `input_gpio` | Prints each input event with the held push and the angles of the three dials of the ABI, skips the long push and the click, and ends at a `PIP_EV_MODE` event, for `test_input_gpio.py` |
| `blank_end` | Blanks the screen with `power`, then exits with status 7 on a press of the push or faults on a dial event, for `test_boot_scroll.py` |
| `audio_*` | The audio calls and `sample`, and sounds the kernel must stop at exit |
| `levels_*` | `levels_kinds` reads the five levels into one marker and plays a 40 ms tone of each kind. The others: a kernel click under a radio ROM, `sound_store`, and `sound_store` with the card gone |
| `tft_*` | Panel frames for `test_tft.py`: a scene, small changes and `power`, streaming while redrawing, and changes outside the window the panel shows at 0 degrees |
| `screen_power` | Presents a frame with no pure white and no pure black, then calls `power` with op 2, 3 or 1 on a list knob turn of that many detents, faults on a turn of 5 and exits on a mode event, for `test_screen_states.py`, `test_tft.py` and `test_time.py` |
| `screen_states` | Draws a frame with no pure white and no pure black, then at each button press presents a second rectangle, calls `power` with op 2, then with op 3 |
| `time_*` | The clock with and without an RTC, `power` reboot, halt and screen off and on |
| `storage_*` | Saves, recovery, files, aliases of the save folder, saves over 64 KiB, a card that goes away, a save kept across two boots |
| `side_files` | Prints the holotape listing, `dir_list` of four folders and a save's size, for `test_side_files.py` |
| `holo_*` | Holotape listing, launch, card errors and the state handover. `holo_tapes/tape.c` is the test holotape. `holo_hang` launches `holo_tapes/busy.c`, which spins with no call. |

## Writing a test ROM

1. Add `tests/roms/<name>.c`. It includes `rt.h` and defines `int pip_main(const pipos_startup_t *)`. `make` builds it into `build/roms/<name>/<name>.rom`. A ROM with several files is a folder `tests/roms/<name>/` with its own `Makefile`, like `sdkcheck`.
2. Report each result with a named check. `rt_check(name, ok)` prints `ev=check name=<name> ok=<0|1>`. `rt_check_eq(name, got, expected)` adds `got=` and `expected=`. End with `rt_checks_done()`, which prints `ev=checks total=<n> failed=<n>`. Names have no spaces.
3. Add `tests/test_<topic>.py`. Put the ROM on a card and boot it, then call `assert_rom_checks(vm, names)` from `pipos_helpers.py`. It asserts the list of names, that each passed, and the summary. `rom_checks(vm)` returns the checks as dicts with `name`, `ok`, `got` and `expected`, for tests that look closer.

```c
#include "rt.h"

int pip_main(const pipos_startup_t *startup)
{
    (void)startup;
    rt_check_eq("ticks_positive", pip_ticks_ms() >= 0, 1);
    rt_check_eq("bad_number", pip_syscall(0x7f, 0, 0, 0, 0), -PIP_ENOSYS);
    return rt_checks_done();
}
```

```python
def test_mine(board, kernel_image, test_rom, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {"PIPBOY/ROM1.ROM": test_rom("mine")})
    with booted(kernel_image, board, sd=sd) as vm:
        assert_rom_checks(vm, ["ticks_positive", "bad_number"])
        assert one(vm, "rom_exit")["status"] == "0"
```

On `raspi0` and `raspi1ap` the `jmpkern` test asserts `rom_kill reason=undef` at the kernel's first privileged instruction, read from `pipos.elf` with `arm-none-eabi-objdump`. It fails if QEMU starts to raise the prefetch abort there. See [BOOT.md](BOOT.md#running-the-rom).

Tests read the screen in two ways: the `dump` command on the script channel, which `vm.script("dump")` sends, and a QEMU screenshot. See [BOOT.md](BOOT.md#maintenance-commands) for the commands. `tests/golden/boot_nocard.png` is the screen after a boot without a card. `card_hello_list.png` and `card_beacon.png` show the default card's hello example and tape. `gfx_prims.png`, `gfx_text.png` and `gfx_blits.png` are the graphics scenes. `boot_nocard.png` must match on every board, pixel for pixel. Run the tests with `PIPOS_UPDATE_GOLDEN=1` to write it again after a deliberate change to the boot screen.

## Testing a ROM project

A ROM project that has Pip-OS as a submodule tests its ROM with the same helpers. They are the `pipos_testing` package in `sdk/testing/`. Its plugin loads RobCo-Core's `harness.plugin`, which adds `--board`, the `board` fixture and `need_mtools`. Importing the package puts RobCo-Core's harness and `rimg.py` on `sys.path`, so the project's `tests/conftest.py` needs only the Pip-OS root:

```python
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "external", "pip-os", "sdk", "testing"))
pytest_plugins = ["pipos_testing.plugin"]
```

Build the kernel and the ROM first with `make -C external/pip-os kernel BUILD=<absolute folder>` and the project's own `make`, see [ROM_DEVELOPMENT.md](ROM_DEVELOPMENT.md#using-pip-os-from-another-repository). The package needs the Python packages of RobCo-Core's `tests/requirements.txt`: pytest and Pillow.

The main helpers:

| Helper | Does |
|---|---|
| `booted(image, board, sd=None, wait="ready")` | Boots the kernel in QEMU with the script channel and yields the VM. `wait="ready"` waits for `ev=ready`, which the kernel prints only when no ROM runs. `wait="jump"` waits for `ev=jump`, printed right before the kernel enters the ROM: use it for a ROM that never exits. `wait=None` does not wait. |
| `make_card(path, files)` | An SD card image with the given files, such as `{"PIPBOY/ROM1.ROM": data}` |
| `script(vm, command)`, `press(vm, key)` | One script command, checked to answer `ok`, and `key <key> 1` then `key <key> 0`. Only six names still act: `dial_push` is the push, pressed then released. `up` and `down` turn the list knob -1 and +1, `left` and `right` the submenu wheel. `select` is a click of the push, `back` a long push. `light` and `power` press the two buttons. No other key reaches an image. |
| `click(vm)`, `turn(vm, detents, dial=0)` | A push of the list knob, pressed and released in one command, and one event of `detents` detents on `dial`: 0 the list knob, 1 the submenu wheel, 2 the tuner, positive clockwise. `turn` raises `ValueError` for 0. |
| `volume(vm, detents)` | One event of `detents` detents on the volume wheel, the script line `dial 3 <detents>`, positive clockwise. Raises `ValueError` for 0. |
| `light(vm)`, `power(vm)` | A press and a release of the flashlight button, `key light`, and of the power button, `key power`, each in one command |
| `long_push(vm)`, `mode(vm, pos)` | A long push of the list knob: the press, the long push after the hold time, then the release. And the mode selector set to `pos`, 0 to 4. |
| `abi_version()` | `PIP_ABI_VERSION` from `sdk/include/pipos/abi.h`, as an int |
| `screenshot(vm, tmp_path)`, `check_golden(img, path)` | A 640x480 screenshot, and its pixel compare with a PNG. With `PIPOS_UPDATE_GOLDEN=1` set, `check_golden` writes the PNG first. Pass another variable name as `update_var`. |
| `rom_checks(vm)`, `assert_rom_checks(vm, names)` | The checks a ROM printed with `pipos/selftest.h` |
| `pipos_markers(vm, ev)`, `one(vm, ev)`, `no_exception(vm)` | The kernel's `@RC stage=pipos` markers, and a check that nothing faulted |

`vm.wait_for(text)` waits for a line on the serial console. A ROM logs with `pip_printf`, which goes there. A test that boots the project's ROM on the four boards, waits for its first line, sends a push and compares the screen:

```python
import pathlib

from pipos_testing import booted, check_golden, click, make_card, no_exception, screenshot

ROOT = pathlib.Path(__file__).resolve().parent.parent
KERNEL = ROOT / "build" / "pipos" / "pipos.img"
ROM = ROOT / "build" / "ROM1.ROM"


def test_menu(board, tmp_path, need_mtools):
    sd = make_card(tmp_path / "sd.img", {"PIPBOY/ROM1.ROM": ROM.read_bytes()})
    with booted(KERNEL, board, sd=sd, wait="jump") as vm:
        vm.wait_for("myrom: ready\n")
        click(vm)
        vm.wait_for("myrom: menu\n")
        check_golden(screenshot(vm, tmp_path), ROOT / "tests" / "golden" / "menu.png")
        no_exception(vm)
```

Run it with `pytest tests --board all`. `tests/test_outside_project.py` proves the import: it builds a small project in a temporary folder and runs its own pytest on one board.

For self-checks inside the ROM, include `<pipos/selftest.h>`. `pip_check(name, ok)` and `pip_check_eq(name, got, expected)` print one `@RC stage=testrom ev=check` line each, and `pip_checks_done()` prints the summary that `assert_rom_checks` reads. The test ROMs of Pip-OS use the same functions through `tests/roms/rt.h`.

## Conformance ROM

`conformance/` holds a ROM that runs every system call of the [ABI](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md) and shows a PASS/FAIL table. It runs in QEMU and on a real Pi. The steps for a real board are in [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md).

| File | Is |
|---|---|
| `conformance/rom/` | `CONFORM.ROM`: the checks, the prompts and the result screens |
| `conformance/tape/` | `CONFTAPE.HTP`: the companion holotape. Its argument picks a self-check, an exit status, a fault, a small job for a ROM check: `rate`, `kind` or `trim`, or `mode`, a wait for the mode selector to end it. |
| `CONFDATA.HTP` | A data item of kind 2, built by `make conformance` with RobCo-Core's `tools/rimg.py data`. Its payload is `CONFTAPE.HTP`. `holo_enumerate` must list it and `holo_launch` must refuse it. |

Both images build with `sdk/pipos-app.mk` and `libpip.a` only, like a third-party project.

```sh
make conformance          # build/conformance/: the ROM, the tape and the data item
make conformance-card     # build/conformance.img
make sdimage ROM=build/conformance/rom/CONFORM.ROM TAPE=build/conformance/tape/CONFTAPE.HTP
```

`make conformance-card` writes the card through `make sdimage`, so `build/sd.img` holds the same card afterwards. It carries `PIPOS.CFG`, the ROM as `ROM1.ROM`, the tape and the data item. The plain `make sdimage` line gives a card without the data item: its two data-tape checks show ABSENT. To run the card in QEMU:

```sh
make conformance-card
make run BOARD=raspi2b
```

`make run` rebuilds `build/sd.img` from the default rules, so boot the card with the harness instead: `PYTHONPATH=external/robco-core/tests python3 -m harness.run build/pipos.img --board raspi2b --sd build/conformance.img`.

### What it covers

The ROM's table is built from `PIP_SYSCALLS` in `abi.h`, with one `check_<call>()` function per call. A call added to `abi.h` without its function fails the link, and a `_Static_assert` compares the table with `PIP_SYSCALL_COUNT`.

The automatic part needs no person. Each call runs on its main path and on the error paths the spec names: bad limits, bad pointers to kernel memory and across the end of the stack, missing files and saves. Drawing calls are checked by return value. A save named `CONFTEST` is written, read back, compared and deleted. The ROM reads `CONFTAPE.HTP` through the file calls and compares the bytes read with the size from `dir_list`. It launches the tape to check the tape's entry state and memory limits, the calls a holotape may not make, `exit`, and a fault in the ROM slot that must return `-PIP_EFAULT`.

The sound calls have checks on both sides. The ROM checks that its kind is sfx at start, that each kind sets and returns the kind before, that bad kinds return `-PIP_EINVAL` and keep the kind, and that a change while a tone plays leaves the tone playing. It reads the five levels, sets one level and the master, checks that `volume` and the master are one number, and checks `which` 5 and level 101. After each tape launch the ROM has its kind and its levels back, and two launches each find the trim at 100. The ROM puts every level back, then calls `sound_store` twice and checks that no sound plays. The tape checks that it starts as games, may set games and recordings only, may read all five levels and set none, gets `-PIP_EINVAL` before `-PIP_EPERM` for `sound_level(5, 50)`, gets `-PIP_EPERM` from `sound_store`, and that its `volume` sets a trim that starts at 100 and leaves the master alone.

What the run leaves behind: it deletes `CONFTEST` again, but the save write creates `/PIPBOY/SAVE` if it was missing, and the folder stays. `set_time` also writes the real-time clock chip when one answers. The ROM restores a valid old time within about a second. A chip with no valid time keeps 2023-11-14.

`power` runs only `op` 2 and 3. Reboot and halt would end the run. `exit` is checked through the tape: the ROM's own exit ends the run.

The interactive part starts with an intro screen. It says what comes next and waits 10 minutes for a push of the list knob, which starts the part, or a long push, which skips it. A long push or no answer makes every interactive check SKIP. The interactive part asks a person to press and hold the list push, turn each of the three dials both ways, work the other controls, say whether a tone, a tune, a sample and a sample in two chained halves were heard and whether a test picture is right. A push is yes, a long push is no. Each prompt waits 30 s, then the check is SKIP. While the push is held, `read_buttons` must show it down, and after the release up. A tap released before the ROM reads asks again: it proves nothing. A sound starts once its prompt shows, and a turn of the list knob plays it again. `answer_of()` in `conformance/rom/interact.c` holds the meaning of each event: yes, no, back, next or other. The hints that name a control are macros in `conformance/rom/conform.h`. The button and dial prompts come from the tables `buttons[]` and `dials[]` in the same file, and the skip path walks the same tables, so both give the checks in the same order.

After the dials come the other controls, one prompt each. The table `controls[]` in `interact.c` lists their checks for the skip path. QEMU's run answers each prompt through the script channel.

| Prompt | What a person does | QEMU's answer | Checks |
|---|---|---|---|
| `push_click` | Pushes the list knob in and lets go at once | `key dial_push 1`, `dial 1 1`, `key dial_push 0`: a turn of the submenu wheel comes between the press and the release | `push_click`: press, release and click in a row among the push's events, the click with the stamp of the release. Other events between them are ignored. |
| `push_long` | Pushes the list knob in, holds it until the screen says to let go, then lets go | `key dial_push 1`, `dial 1 1`, then `key dial_push 0` once `push_long_time` shows | `push_long`: the long push is the next event of the push after the press. Other events are ignored. `push_long_time`: it comes 300 ms or more after the press, the lowest hold time `PIPOS.CFG` can set. `push_long_release`: the release comes, with no other event of the push before it and no click within 300 ms after it. A click, a second long push or a second press before the release fails it. Events of other controls are ignored. |
| `mode_stat`, `mode_inv`, `mode_data`, `mode_map`, `mode_radio` | Turns the mode selector to the named position | `switch 0 <pos>`. The test sends `switch 0 4` before the intro answer, so the prompts start at STAT. | One check each: `PIP_EV_MODE` with that position comes, and `read_mode` returns it. When `read_mode` gives another position, the ROM waits 200 ms for a later mode event: one comes when the person turned on past the position, and the prompt waits on for it. With none, the check fails with the read position. The script sends `switch 0 1` and `switch 0 2` in one write for `mode_inv`, then `switch 0 1`: the ROM can read DATA after the INV event, and the check must still pass. The ROM starts one position after the one `read_mode` returns, or at STAT for `-PIP_ENODEV`, and goes round, so each prompt is a change. |
| `volume_up`, `volume_down` | Turns the volume wheel up, then down, by one click | `dial 1` and `dial 3 1`, then `dial 3 -1` | `PIP_EV_SYSTEM` with `PIP_SYSEV_MASTER` comes, its level above, or below, the master read before the prompt shows, or equal to it only at 100 up or 0 down, and `sound_level` reads it. `volume_no_dial`: no `PIP_EV_DIAL` came for the turn up with a code other than the three dials. Such a dial event with no master event fails `volume_no_dial`, and `volume_up` is SKIP. A turn of the list knob, the submenu wheel or the tuner is ignored. |
| `light_on`, `light_off`, `light_no_button` | Presses the flashlight button twice. The second prompt shows no screen, since the light hides it. | A click of the push, then `key light` twice at once for `light_on`, nothing for `light_off` | `PIP_SYSEV_SCREEN` with `PIP_SCREEN_LIGHT`, then with `PIP_SCREEN_ON`. A second screen event within 300 ms of the first is kept for the next step. `light_no_button`, after `light_off`: no `PIP_EV_BUTTON` other than the push came in either step of the pair. A push event is the person's, even with the stamp of the screen event. A foreign button fails it, also when `light_on` got no screen event. It passes when the pair saw a screen event and no foreign button, and is SKIP when it saw neither. A kernel that queued the flashlight as the list push itself would pass this check. When `light_on` got no event or the wrong state, `light_off` is SKIP at once, with no prompt and no wait: the screen still asks for the first press. `test_conformance_missed_light_on` sends nothing for `light_on` and checks it. After the pair the ROM always turns the screen on with `power` op 3, which does nothing to a screen that is on. It prints `ev=screen_on name=light_off` when the last screen state seen is not on, or a step of the pair got no event or the wrong state. |
| `power_off`, `power_on`, `power_no_button` | Presses the power button briefly twice: the screen goes dark, then on | `key power`, then a second `key power` as soon as the check of `power_off` shows, with no wait for the `power_on` marker; nothing for `power_on`. The second press lands in the 300 ms window or in the hidden prompt's wait, depending on the host | `PIP_SYSEV_SCREEN` with `PIP_SCREEN_OFF`, then with `PIP_SCREEN_ON`. `power_no_button`, after `power_on`, follows the rule of `light_no_button` for the power pair, and `power_on` is SKIP at once when `power_off` missed. The hidden second prompt of each pair drops no screen event, so a press between the 300 ms window and its marker still answers it. The script port cannot hit that gap of microseconds; the ROM's single path for the pair's next screen event covers it. After the pair the ROM always turns the screen on with `power` op 3, so the next prompts show, and prints `ev=screen_on name=power_on` by the rule of the flashlight pair. A missed check stays SKIP. `test_conformance_missed_power_on` sends nothing for `power_on` and waits out its 30 s. |
| `tape_mode` | Turns the mode selector to another position while the tape asks for it | `switch 0 0` | The ROM launches `CONFTAPE.HTP` with the argument `mode`. The tape prints the marker itself and waits for events in steps of 50 ms. It notes a `PIP_EV_MODE` and never exits for it. `launch_canceled` and `last_canceled`: `holo_launch` and `holo_last_status` return `-PIP_ECANCELED`. `cancel_delay`: the time from the turn to the return of `holo_launch` is at least 850 ms and below 2150 ms, `PIP_MODE_EXIT_MS` with 150 ms for a tape that notes the turn late. The tape writes the save `CONFTURN` with -1 before its marker, then with the `ticks_ms` of the first turn it notes: the event's `time_ms`, or the clock when it sees the position change. The ROM removes the save before the launch, reads it after and removes it again. A -1 left means the kernel ended the tape at its first call after the turn: FAIL with `got=0`. With no save, as on a card that cannot be written, or a launch that did not return -43, `cancel_delay` is SKIP. `mode_after_tape`: `read_mode` returns a position. A mode event, or a position other than the one the tape read at its start, is a turn. A tape not ended exits with 44 two seconds after the first turn, even past its 30 s: the kernel failed to end it, and the checks run, so `launch_canceled` fails. With no turn it exits after 30 s with 0, and the four checks are SKIP. The two values are in `conformance/rom/conform.h` and `conformance/tape/main.c`. |

A turn of the selector made before the tape runs starts no time, and the tape gets no event for it, so the tape waits its 30 s, exits with 0, and the three tape checks are SKIP, whatever the position is then. After the tape, the ROM gets no `PIP_EV_MODE` for the turn that ended it, since the queue is empty after a launch: it reads `read_mode`.

The ROM cannot check these, so they belong to a check on the real board:

- A power button held for `power_hold_ms`, which halts. The ROM never halts the device.
- The position of the mode selector at power-on.
- A button held at power-on.
- An expander lost while Pip-OS runs.
- Contact bounce of the push, the buttons and the selector.

### Mode

ROMs get no argument string from the kernel. A file `/PIPBOY/CONFORM.CFG` that starts with `auto` makes the run automatic: the interactive checks are SKIP without a prompt, and every page and the summary go by on their own. Without the file, the run is interactive.

### Reading the results

| Result | Means |
|---|---|
| PASS | The call answered as the spec says |
| FAIL | It did not. The serial line, and a second row on screen, show the value it returned and the one expected. |
| SKIP | A prompt got no answer, or the run is automatic |
| ABSENT | The hardware is not there and the call said so as the spec requires, for example `-PIP_ENODEV` from a sensor |

The screen shows 12 rows per page: the check number, its name and the result. In an interactive run, the pages open on the first page with a FAIL, or on page 1. A clockwise turn of the list knob turns the page, a turn back or a long push goes back, a push jumps to the summary. Each page waits for an answer, at most 10 minutes. The summary shows the four counts and, after a FAIL, the pages that hold one. From the summary, a turn back or a long push goes back to the last page, a clockwise turn does nothing, and a push ends the run. The summary also ends the run after 10 minutes. In auto mode, each page shows for 0.3 s and the summary for 1 s. The ROM exits with status 0 when no check failed, 1 otherwise.

On the serial port, each check prints one line:

```
@RC stage=conform ev=check n=86 call=get_time name=time_at_boot result=ABSENT got=-41 expected=0
```

Then `ev=intro` when the intro screen shows and `ev=intro_answer start=<0|1>` once it is answered, `ev=prompt name=<check>` when a prompt is on screen, `ev=screen_on name=<check>` when the ROM turns the screen on after a pair with a missed or wrong screen step, `ev=page n=<n> of=<pages>` per results page, and `ev=summary total= pass= fail= skip= absent= mode=` each time the summary shows. The tape prints `ev=tape_check name=<name> ok=<0|1>` for each of its own checks.

### Test

`tests/test_conformance.py` builds the card with `make conformance-card` and boots it on each board. One run sends a push on the intro, answers every prompt through the script channel, turns every page with a clockwise turn, goes back from the summary to the last page once, then ends with a push. A second run, on `raspi0` and `raspi2b` only, sends a long push on the intro: every interactive check must be SKIP. It asserts the exact list of check names, no FAIL, the ABSENT and SKIP sets, exit status 0, one results row per serial check line with the last check on the last page, and golden screens of the intro, the picture prompt, the first results page and the summary, `tests/golden/conform_intro.png`, `conform_picture.png`, `conform_page1.png` and `conform_summary.png`. The ROM has room for 319 results. A check past that is not shown: the ROM adds a FAIL named `results_overflow` instead, so the run fails. QEMU plays no sound a person can hear, so the "heard" answers are scripted and prove only that the prompts work. The script holds the push until its `_state` check shows, sends `key up`, a turn of the list knob back, once to see the ROM ask again, and replays the sample once. A third run in auto mode must end by itself with every interactive check SKIP. A fourth run in auto mode adds QEMU's DS1338 clock chip: `sensor_rtc` and `time_at_boot` pass instead of ABSENT, and `hw_flags` has bits 0 and 2 set. Without the chip it has bit 2 only. The `sysinfo_hw_*` checks follow the spec rules in `conformance/rom/hw_flags.h`. `PIP_HW_RTC` says only that a chip answered, so `get_time` may return 0 or `-PIP_ENODEV` with the bit set or clear. With `PIP_HW_AUDIO` set, a short tone must start and `audio_status` must read 1. With the bit clear, the tone may play or return `-PIP_EIO`. The reserved bits must be 0. `tests/host/test_conform_hw.c` tests these rules on the host. It covers a chip with an invalid time, which QEMU's DS1338 cannot hold. A fifth run in auto mode boots a kernel built with the PWM audio backend forced. On `raspi0` and `raspi1ap`, QEMU's PWM registers abort, so `audio_init()` fails and the trace backend plays the sound. `hw_flags` must still have bit 2 set. A full run records 294 checks, and the tape prints 42 checks of its own. The 15 checks of the item calls are `seek_*` for `file_seek` and `hopen_*` for `holo_open`, with `hopen_data_payload`, which reads the payload of `CONFDATA.HTP` through the kernel and compares it with `CONFTAPE.HTP`. The tape checks `holo_open` and `file_seek` from a program. The interactive run also ends the tape once by the mode selector. The file passes 165 seconds on one board, so a run on one board goes in three parts: `-k interactive`, `-k missed` and `-k "not interactive and not missed"`.

## Hardware results

Each run on a real board is recorded here, with the commit that ran. A result holds only for that board and that commit.

Every run below used Pip-OS `2d10c2c` with RobCo-Core `f5bba36`. No later commit of Pip-OS has run on a board, so `hw_flags`, the holotape slot calls, the controls, the SPI panel backend, the holotape slot and this tree with RobCo-Core `712db81` have not run on a board. RobCo-Core records its own hardware runs in its docs.

### Hardware checklist

| Item | Status |
|---|---|
| Boot to the ROM on a Pi Zero or Zero W | Done on a Zero W 1.1 at `2d10c2c`, see [Zero W 1.1 run](#zero-w-11-run-2026-11-24) |
| Boot on a Pi Zero, Pi 1, Pi 2 or Pi 3 | Open |
| MMU, heap and 100 Hz tick start | Done on a Zero W 1.1 at `2d10c2c` |
| Serial console: boot log and markers on the PL011 | Done on a Zero W 1.1 at `2d10c2c` |
| Serial console keys as ROM input | Done on a Zero W 1.1 at `2d10c2c`: arrow keys, select and back, one press at a time |
| Card: mount, `PIPOS.CFG`, ROM check and load | Done on a Zero W 1.1 at `2d10c2c`, with the default `PIPOS.CFG` on one FAT32 partition |
| Holotapes | Partly done on a Zero W 1.1 at `2d10c2c`: one holotape ran from the ROM, took serial keys and exited with status 0, and the ROM went on. See [run 2](#zero-w-11-run-2-2026-11-24). No holotape fault or kill. |
| ROM in user mode with system calls | Partly done on a Zero W 1.1 at `2d10c2c`: file reads, saves, input, the system information, a holotape launch. No fault was tested. |
| Saves on the card | Partly done on a Zero W 1.1 at `2d10c2c`: the kernel made `PIPBOY/SAVE/`, five saves left no work file, and the save was read back at the next boot. A power cut during a save and a save by a holotape are not tested. |
| HDMI picture | Open |
| The four encoders and the list push on GPIO | Open. See [Checks still open](HARDWARE_VALIDATION.md#checks-still-open). |
| The control expander: the mode selector, the flashlight button and the power button | Open. See [Checks still open](HARDWARE_VALIDATION.md#checks-still-open). |
| Sound on the PWM output | Open. The PWM registers answered the probe; nobody listened. |
| RTC chip | Open. Only `rtc=absent` with no chip is seen. |
| SPI panel | Open |
| The conformance ROM, see [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md) | Open |
| Holotape slot | Open. No board with the slot exists. To check: insert, list, launch and pull on the real driver, a slow card's attach time, and SPI0 shared with the panel. |
| Hardware random generator | Open. To check from power-on with the stock `PIPOS.CFG`: `ev=rng rc=0` on the serial line, with `us` and `wait_us` written down for the board. Then `rand_range` and `rand_varies` pass in the conformance ROM. |
| The rescue screen from a push held at power-on | Open. To check: hold the list push, power on, keep it down for two seconds. The rescue screen shows on HDMI and on the panel, with `ev=rescue why=control`. Let go, turn the knob, push on Start. Note how long the push must be held. |
| `hw_flags` from `sys_info` | Open. `2d10c2c` predates `hw_flags`. To check: `PIP_HW_RTC` set with a clock chip fitted and clear without one, and `PIP_HW_AUDIO` set when the audio driver starts. |

### Zero W 1.1 run, 2026-11-24

| Field | Value |
|---|---|
| Board | Raspberry Pi Zero W rev 1.1, BCM2835 |
| Revision code | `0x009000c1` |
| Pip-OS | [`2d10c2c`](https://github.com/RobCo-Industries/Pip-OS/commit/2d10c2c), before the SPI panel backend |
| RobCo-Core | `f5bba36`, the submodule of that commit |
| ROM | Deitrix `ba21d5a`, built against Pip-OS `2d10c2c`, as `PIPBOY/ROM1.ROM` |
| Firmware | Tag `1.20260915` |
| Date | 2026-11-24 |
| Card | 16 GB SDHC, one FAT32 partition with an MBR. 22 files from Deitrix `make bootdir`: the firmware, `PIPOS.IMG`, `config.txt`, the default `PIPBOY/PIPOS.CFG`, `PIPBOY/ROM1.ROM`, `PIPBOY/HOLO/CULVERT.HTP` and the `PIPBOY/DATA` tree. No `.dtb` and no `overlays/`. |
| Serial | CP2102 USB adapter at 3.3 V on header pins 6, 8 and 10, 115200 8N1 |
| Nothing else wired | No HDMI screen, speaker, buttons, dial or clock chip |

The boot log, exact:

```
@RC stage=pipos ev=boot midr=0x410fb767 soc=bcm2835 base=0x20000000 board_rev=0x009000c1 mem=0x1c000000 entry_mode=svc
@RC stage=pipos ev=mmu on=1
@RC stage=pipos ev=heap base=0x0006f8d0 size=3737392
@RC stage=pipos ev=tick hz=100
@RC stage=pipos ev=input gpio=0 dials=4 serial=0 mini=0 script=0 expander=absent addr=0x20 mode=none
@RC stage=pipos ev=audio_init rc=0 backend=pwm probe=ok
@RC stage=pipos ev=clock rtc=absent time=unset
@RC stage=pipos ev=card rc=ok
@RC stage=pipos ev=mount part=0 type=0x0b lba=8192 blocks=31107072 marker=1
@RC stage=pipos ev=config rc=ok path=/PIPBOY/PIPOS.CFG line=0 scheme=green line_delay_ms=150 volume=80 beep=1
@RC stage=pipos ev=gfx bb=0x00c00000 size=307200 user=0 heap_end=0x00400000
@RC stage=pipos ev=syscalls served=0000000f00ff07ff0003007f000ffffe
*************** PIP-OS(R) V7.1.0.8 ***************
COPYRIGHT 2075 ROBCO IND.
**************************************************
LOADER V1.1
EXEC VERSION 41.10
64K RAM SYSTEM
38911 BYTES FREE
@RC stage=pipos ev=holo count=1
1 HOLOTAPE FOUND
@RC stage=pipos ev=load path=/PIPBOY/ROM1.ROM size=71672 crc=0xacfaddef addr=0x00400000 name=DEITRIX
@RC stage=pipos ev=rom rc=ok name=DEITRIX version=0.1.0 size=71672 crc=0xacfaddef
LOAD ROM(1): DEITRIX 0.1.0
**************************************************
PIP-OS KERNEL INITIALIZED
PIP-OS READY
**************************************************
@RC stage=pipos ev=jump entry=0x00400000
deitrix: load PROFILE.INI gauges=4 attrs=6 about=3
deitrix: load ITEMS.INI items=14 categories=4
deitrix: load NOTES notes=4
deitrix: load MAP.INI maps=2 lines=16 places=12
deitrix: load RADIO.INI stations=5
deitrix: load RADIO/MORNING.TUN notes=49 ms=28800
deitrix: load RADIO/WALK.TUN notes=56 ms=14530
deitrix: load RADIO/LULLABY.TUN notes=19 ms=19994
deitrix: load RADIO/HEARTH.PCM bytes=256000
deitrix: load RADIO/DRIFT.PCM bytes=256000
deitrix: load DEITRIX.SAV missing tab=0 volume=80 sound=1 station=0
deitrix: load INV.SAV missing
deitrix: ready
```

Key lines:

- `ev=boot ... board_rev=0x009000c1 entry_mode=svc`: the firmware started the kernel on a Zero W 1.1.
- `ev=mmu on=1`: the MMU enable bit was set after `mmu_enable()`.
- `ev=input gpio=0 dials=4 serial=0 mini=0 script=0 expander=absent addr=0x20 mode=none`: each input backend's start returned 0, which is success. `dials` is the count of encoders the kernel asked for. No control expander answered, and no mode is kept.
- `ev=audio_init rc=0 backend=pwm probe=ok`: the PWM registers answered and kept a write.
- `ev=mount part=0 type=0x0b ... marker=1`: the kernel mounted MBR slot 0, FAT32, and found a Pip-OS file on it.
- `ev=rom rc=ok` and `ev=jump entry=0x00400000`: the ROM passed the check and the kernel entered it.
- The `deitrix:` lines: the ROM read its files from the card.

Then 19 keys went to the PL011 as ANSI sequences, about 1.5 s apart. Each key gave `ev=key type=key src=serial code=<key> value=1`, then `value=0`, then an answer from Deitrix. Deitrix changed tabs, moved rows, opened and closed an item, picked two radio stations and set the volume to 70, then 60. Its system page showed `ABI=1.2 | SoC=BCM2835 | RAM=448 MiB` and `Time=no clock`, and its uptime moved from `0d 00:01:01` to `0d 00:01:09`. Deitrix logged `save DEITRIX.SAV ok` five times. No `ev=exception` line and no `deitrix: radio underrun` line appeared. The capture ended about 15 s after the second station started.

The card afterwards, read on a computer:

- `PIPBOY/SAVE/` exists. The copied files did not hold it, so the kernel made it.
- `PIPBOY/SAVE/DEITRIX.SAV` is 20 bytes: `44 58 53 54 01 00 01 00 d0 6b 77 b0 04 3c 01 04 00 00 00 00`. In Deitrix's format, that is the `DXST` header, version 1, one record and a CRC, then last tab 4, volume 60, UI sound on and station 4. It matches the last keys.
- No `~DEITRIX.SAV` or `#DEITRIX.SAV` work file is left. There is no `INV.SAV`, as the inventory did not change.
- The folder and the file are dated 1 January 2026, as no clock chip was fitted.

What this run confirms, on this board at `2d10c2c` only:

- The kernel boots from the Pi firmware, turns the MMU on and starts the heap and the tick.
- The serial console prints the boot log and the markers.
- The input backends start with no error. Serial keys reach the ROM as press and release events.
- The PWM audio registers answer the probe.
- The SD driver reads the card, mounts the FAT32 boot volume and reads `PIPOS.CFG`.
- The ROM check passes on a real ROM and the kernel runs it in user mode. The ROM reads files, takes input, reads the system information and writes saves through system calls. `ev=syscalls` lists the calls the kernel serves, one bit per call.
- `write_save` creates `PIPBOY/SAVE/` and replaces a save five times with no work file left.

What it does not show:

- Any picture, on HDMI or a panel. No screen was connected.
- Any sound. No speaker was connected. `backend=pwm`, `probe=ok` and "Playing" show only that the calls did not fail.
- GPIO buttons or the dial. `gpio=0` shows the backend started with nothing wired.
- The RTC chip.
- A holotape run, and a power cut during a save.
- Any other board, or any other commit. Pip-OS `master` has the SPI panel backend and later work that did not run here.

`64K RAM SYSTEM` and `38911 BYTES FREE` are presentation text, see [Lore numbers](BOOT.md#lore-numbers).

### Zero W 1.1 run 2, 2026-11-24

The same board, card, files, firmware, serial setup and commits as [run 1](#zero-w-11-run-2026-11-24): Pip-OS `2d10c2c`, RobCo-Core `f5bba36`, Deitrix `ba21d5a`. This was the second power-on of the card. Between the runs, a computer only read `PIPBOY/SAVE/DEITRIX.SAV`.

The kernel lines of the boot match run 1. The ROM's lines after `ev=jump`, exact:

```
deitrix: load PROFILE.INI gauges=4 attrs=6 about=3
deitrix: load ITEMS.INI items=14 categories=4
deitrix: load NOTES notes=4
deitrix: load MAP.INI maps=2 lines=16 places=12
deitrix: load RADIO.INI stations=5
deitrix: load RADIO/MORNING.TUN notes=49 ms=28800
deitrix: load RADIO/WALK.TUN notes=56 ms=14530
deitrix: load RADIO/LULLABY.TUN notes=19 ms=19994
deitrix: load RADIO/HEARTH.PCM bytes=256000
deitrix: load RADIO/DRIFT.PCM bytes=256000
deitrix: load DEITRIX.SAV ok tab=4 volume=60 sound=1 station=4
deitrix: load INV.SAV missing
deitrix: ready
```

Then the keys went to the PL011 as in run 1. LEFT five times went through `tab=MAP`, `tab=DATA`, `tab=INV`, `tab=STAT` and back to `tab=RADIO`. Then the holotape, exact:

```
@RC stage=pipos ev=key type=key src=serial code=left value=1
@RC stage=pipos ev=key type=key src=serial code=left value=0
deitrix: tab=MAP
@RC stage=pipos ev=key type=key src=serial code=left value=1
@RC stage=pipos ev=key type=key src=serial code=left value=0
deitrix: data notes sel=0 top=0 count=4
deitrix: tab=DATA
@RC stage=pipos ev=key type=key src=serial code=right value=1
@RC stage=pipos ev=key type=key src=serial code=right value=0
deitrix: data tapes sel=0 top=0 count=1 | 
deitrix: save DEITRIX.SAV ok
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
deitrix: data launch CULVERT.HTP
@RC stage=pipos ev=holo_start name=CULVERT.HTP
culvert: load rc=-2
culvert: title
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
culvert: level n=1 w=5 h=4 seed=0x128f528f
@RC stage=pipos ev=key type=key src=serial code=right value=1
@RC stage=pipos ev=key type=key src=serial code=right value=0
culvert: cursor x=3 y=2
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
culvert: turn x=3 y=2 connected=7
@RC stage=pipos ev=key type=key src=serial code=down value=1
@RC stage=pipos ev=key type=key src=serial code=down value=0
culvert: cursor x=3 y=3
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
culvert: turn x=3 y=3 connected=7
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
culvert: turn x=3 y=3 connected=7
@RC stage=pipos ev=key type=key src=serial code=left value=1
@RC stage=pipos ev=key type=key src=serial code=left value=0
culvert: cursor x=2 y=3
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
culvert: turn x=2 y=3 connected=6
@RC stage=pipos ev=key type=key src=serial code=back value=1
@RC stage=pipos ev=key type=key src=serial code=back value=0
culvert: pause
@RC stage=pipos ev=key type=key src=serial code=down value=1
@RC stage=pipos ev=key type=key src=serial code=down value=0
culvert: menu item=1
@RC stage=pipos ev=key type=key src=serial code=down value=1
@RC stage=pipos ev=key type=key src=serial code=down value=0
culvert: menu item=2
@RC stage=pipos ev=key type=key src=serial code=select value=1
@RC stage=pipos ev=key type=key src=serial code=select value=0
culvert stats: grid draws=8 ms=70
culvert: exit rc=0
@RC stage=pipos ev=holo_exit status=0
deitrix: data tape rc=0
deitrix: data tapes sel=0 top=0 count=1 | Tape ended, status 0.
@RC stage=pipos ev=key type=key src=serial code=left value=1
@RC stage=pipos ev=key type=key src=serial code=left value=0
deitrix: data notes sel=0 top=0 count=4
```

Key lines:

- `deitrix: load DEITRIX.SAV ok tab=4 volume=60 sound=1 station=4`: the ROM read back the save run 1 wrote, through `read_save`, call `0x50`.
- `ev=holo_start name=CULVERT.HTP`: the ROM called `holo_launch` and the kernel entered the holotape.
- The `culvert:` lines between them: the holotape ran, took serial keys and logged.
- `ev=holo_exit status=0`: the holotape called `exit` or returned, with exit status 0.
- `deitrix: data tape rc=0` and the last LEFT: `holo_launch` returned 0 to the ROM, and the ROM kept taking keys.

No `ev=exception`, `ev=panic`, `ev=rom_kill` or `ev=holo_kill` line appeared.

What this run confirms, on this board at `2d10c2c` only:

- A save written in one boot is read back with `read_save` at the next.
- `holo_launch` loads a holotape from `PIPBOY/HOLO/` into the holotape slot at `0x00800000` and runs it in user mode inside the ROM's call, on the same `umode_run()` path as the ROM.
- A holotape gets serial key events and makes system calls.
- When the holotape exits, the kernel prints `ev=holo_exit`, `holo_launch` returns the exit status to the ROM, and the ROM goes on.

What it does not show:

- A fault or a `kill` in a holotape, so neither the kill path nor the sandbox's protection.
- A `write_save` by a holotape. No level was solved, so `CULVERT.SAV` was neither written nor read.
- Any picture or sound. Culvert's drawing calls ran, but nobody saw the result.
- GPIO buttons, the dial, the RTC chip, and any other board or commit.
- The card after this run. Nobody read it on a computer.

## CI

`.github/workflows/ci.yml` calls RobCo-Core's reusable workflow. It builds with `make CI=1 all test-host` in the RobCo CI container, uploads `build/pipos.img`, then runs `make CI=1 test-target BOARD=<board>` on each of the four boards.

A reusable workflow takes only literal inputs. So the workflow repeats two values from the submodule: the commit of the reusable workflow, which must be the pinned submodule commit, and the image tag, which must equal `external/robco-core/ci/IMAGE_TAG`. `make check-pins` fails when either differs. After you move the submodule, update both values in the workflow.

The CI job runs as root on a checkout owned by another user, so git refuses every command on the work tree. `make check-pins` runs RobCo-Core's `tools/check_pins.sh` on the workflow. It reads the submodule commit from `external/robco-core/.git` and its git directory instead. It uses git only as a cross-check when git works. `make check-pins-test` runs the check with a `git` that always fails.

`make check-pins` also runs RobCo-Core's `tools/check_doc_links.sh` through `make check-doc-links`. It fails when a Markdown file links to `github.com/RobCo-Industries/RobCo-Core/(blob|tree|commit)/<ref>` with a full hash other than the submodule's, or with a short hash. Branch and tag names pass. It skips `CHANGELOG.md`, `CLAUDE.md`, `AGENTS.md` and folders named `build`, `.venv` or `.git`. It reads the commit the same way, without git. `tests/host/check_doc_links_test.sh` proves the wiring on a copy with a stale link.
