# Changelog
All notable changes to PIP-OS will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Changed
- Pip-OS reads the mode selector, the flashlight button and the power button through the control expander, a PCA9554 at `0x20`. The kernel looks for it once at boot, after the I2C bus, and takes the selector's position at power-on before the boot text, with no event. `ev=input` gains `expander=<ok|absent|bus> addr=0x20 mode=<0 to 4|none>`, and `ev=expander status=<lost|active> lost=<n>` prints when the chip goes lost or comes back. `sys_info` sets `PIP_HW_CONTROLS` when the expander answered at boot. The new `tests/test_expander.py` checks it with QEMU's model and a test build with `-DPIPOS_XPAD_TEST`. Not tested on hardware.
- The flashlight button and the power button work from the script channel and the serial console, the same with a ROM, a holotape or no image. A flashlight press toggles the light. A power click at its release turns the screen off or on. A power press held `[input] power_hold_ms` prints `ev=control what=halt` and halts; 0 means it never halts. Each change prints `ev=control what=screen value=<state>`, and the running image gets `PIP_EV_SYSTEM` with `PIP_SYSEV_SCREEN`. A press of the power button has one owner, and a lost release ends it with no click and no halt. The keys are `key light`, `key power`, `l`, `p` and `P`, and the SDK's test package gets `light(vm)` and `power(vm)`. `power_table` in `tests/host/test_controls.c` and the new tests in `tests/test_system_controls.py` check it. Not tested on hardware.
- The screen state follows the rules of ABI 2.0. `power` with op 3 on a screen that is on, or op 2 on a screen that is off, changes nothing and sends nothing to the panel. Before, op 3 woke the panel and sent the frame again, and op 2 cleared the screen again. The end of a ROM keeps the state: a ROM that ends with the screen off leaves the device dark, and one that ends in the light leaves it white. Before, the end of a ROM turned the screen on. Text the kernel writes while the screen is off or in the light, such as a fault line or the boot text after a ROM, stays hidden on HDMI and on the panel, is not typed, and shows at the next change to on. Before, it drew on HDMI, over the white of the light too. A halt turns the screen on and shows the console with its line on both displays. Before, it left the panel as it was. A panic in the light or with the screen off redraws the console first. The new `screen_power` ROM and `screen_show_table` in `tests/host/test_gfx.c` check it, with the tests in `test_screen_states.py`, `test_tft.py`, `test_time.py` and `test_boot_scroll.py`. Not tested on hardware.
- The volume wheel works. On each pass of the input poll that leaves RobCo-Core's queue empty the kernel takes the wheel's net count since the last look, from the pins, `dial 3 <n>` and the console keys `-` and `=`, moves the master by the count times `[input] volume_step`, kept in 0 to 100, and prints `ev=control what=master value=<n>`. A running ROM or holotape gets `PIP_EV_SYSTEM` with `PIP_SYSEV_MASTER` and the new master, also at a limit. With no image, or at an image start or end, the master moves and no event goes out. The wheel never sets a holotape's trim or writes the card. The SDK's test package gets `volume(vm, detents)`. `tests/test_system_controls.py` and `test_four_encoders_and_the_push` check it. Not tested on hardware.
- The GPIO pins follow the table "Pip-Boy controls" of RobCo-Core: four encoders and the list push. The submenu wheel on GPIO 17 and 27 and the tuner on GPIO 5 and 6 now have pins and reach the ROM. The volume wheel on GPIO 22 and 26 is counted and not used yet. The six old buttons are gone, with their `PIPOS_PIN_*` macros. `ev=input` prints `dials=4`. `pipos_ctl_dial_passes()` holds the rule of which dial events reach an image. `tests/test_input_gpio.py` and `dial_passes` in `tests/host/test_controls.c` check it. Not tested on hardware.
- Before its first ROM the kernel waits for the end of the GPIO backend's stuck-line guard, at most 200 ms, so a push held since power-on is dead for the ROM. Before, a ROM that started within the guard got that press as a live one. The boot can reach the ROM up to 100 ms later. `test_push_held_at_power_on` and `guard_wait` in `tests/host/test_controls.c` check it.
- A press of the push has one owner, the source that started it, and only that source ends it. Before, a serial Enter or a `key dial_push 0` from the script channel ended a press held on the pin and sent a click. A release from a source never ends the hold of the development key for a long push. `tests/host/test_controls.c` and `test_script_push_while_pin_held` check it.
- The decisions of the push repairs, the long push by time and the image hooks move from `kernel/sys_input.c` to `kernel/controls.c`, with no change of behaviour. `push_table` in `tests/host/test_controls.c` checks every state of the push against every input.
- A development key for a tap does nothing while the push is down, as the key for a long push already did. Before, its release ended a held physical push and could send a click. `push_tap_while_down` in `tests/host/test_controls.c` checks it.
- An image end takes the input that waits, the way an image start does. A press of the push that waited in the library's queue when a holotape ended reached the ROM as a new press and later a click. Now the push is dead for the ROM. `test_press_waiting_at_tape_end` checks it.
- A press of the push that the library's queue dropped while the push stays held is read from the library's state: the kernel takes a press when it notices, and the long push and release follow as for any press. A push held across an image start or end stays the image before's. `test_lost_press` and `test_controls.c` check it.
- A mode key of the serial console or the script channel keeps its mode when the library's queue dropped an older switch event. `test_mode_key_after_lost_switch` checks it.
- `test_input_calls` checks the click with the time of its release, a held push with one long push and no repeat, no click after a long push, and a flood of 16 Enter bytes and a dial step that the library's queue cuts to the newest 32.
- The docs follow the controls of ABI 2.0: the list knob, its push and long push, the three dials, the mode, the console keys, the pins and `long_push_ms`. They say that a development key the library's queue drops is lost, and what does not work yet.
- Pip-OS implements the input of ABI 2.0 and reports `0x00020000`. An image built for 1.x is refused at load. What works: the list push with its press, release, click and long push, timed by the kernel; the list knob, the submenu wheel and the tuner, with `read_dial(dial)` and `PIP_EV_DIAL` by dial; the kept mode with the new call `read_mode` and `PIP_EV_MODE`; and the development keys of the serial console and the script channel, see [TESTING.md](docs/TESTING.md#development-keys). A push down across an image start or end sends nothing more, and the image start reads the mode from the library's state. While an image runs, a switch event or a release of the push that the library's queue dropped is read from its state too: the release comes without a click or a long push. What does not work yet: the volume wheel, the flashlight and power buttons, the control expander with `PIP_HW_CONTROLS`, and the end of a holotape by the mode selector. Three of the four encoders have no pins yet: only the list knob is wired. The six other buttons reach no image, and no button repeats. The SDK takes `ABI` of major 2 only and drops the button names of 1.x.
- RobCo-Core moves to `7df15b2`. Its image tools hold ABI major 2 for `ROM1` and `ROBCO78` images: `rimg.py seal` and `pack` refuse a header of major 1, and `rimg.pack` and `rimg_pack()` give major 2 by default.
- A switch event prints as `ev=key type=switch src=<source> code=<index> value=<position>`, where it printed as `type=char`. Its source from a port expander prints as `gpiox`. It still reaches no image. `test_script_channel` sends `switch 0 2` and checks it.
- The conformance ROM decides the meaning of each button in one function, `answer_of()`, and takes its button and dial prompts from the tables `buttons[]` and `dials[]`. The hints that name a button are macros in `conform.h`. Prompts, markers and screens do not change.
- Tests that are not about the buttons use only the dial and its push: `click()`, `turn()` and `abi_version()` in `pipos_testing`, and `RT_BTN_PUSH`, `rt_dial()` and `rt_wait_push()` in `tests/roms/rt.h`. The `blank_end`, `holo_slot` and `holo_state` ROMs and their tests follow, and the tests read the ABI version from `abi.h`. `test_rom.py` checks that any minor of the kernel's major runs and that another major is refused.
- The built-in sound levels are now 30 for `radio`, 100 for `sfx`, 80 for `recordings` and 50 for `games`. The master stays 100. A long tune at full level is far louder than the short interface sounds. On a card with no level key and no `PIPOS.SET`, holotapes play 12 dB lower, radio tunes about 21 dB lower and recordings about 4 dB lower. Effects do not change. A card with a `PIPOS.SET` keeps the levels stored there. `tests/host/test_levels.c`, `tests/test_levels.py`, `tests/test_levels_file.py` and the new `levels_kinds` ROM check it. Not heard on a board.
- The kernel starts the hardware random generator right after `ev=boot`, so it warms up during the boot. After the boot text and before any image runs, it reads one word, waits at most 3 s from the start of the generator in steps of 100 ms, drops the word and prints `ev=rng rc=<n> us=<n> wait_us=<n>`.
- `rand` waits at most one tick period, 10 ms, for a word, then returns `-PIP_EIO`. A later call reads again, and the main-loop work waits no longer than one tick.
- `tests/test_dsound.py` now wants two click starts 21 ms apart or more, the length of a click, and leaves the limiter's three ticks to `tests/host/test_dsound.c`. `tests/test_boot_scroll.py` checks each blip against its earliest time after `ev=quiet` instead of the gap to the blip before, and lets only the last click of the boot start more than one tick after `ev=quiet`. A tick the host runs late can no longer fail these checks.
- The conformance ROM and its tape check the sound calls of ABI 1.6 in full: each kind and its errors, the five levels, the master as `volume`, the kind and the levels after a tape, the trim at 100 at each tape start, and `sound_store` twice with no sound. On the tape side, a holotape's allowed kinds, refused sets, the error order of `sound_level(5, 50)` and its `volume` as a trim. A full run records 254 checks, and the tape 40.
- At boot the kernel reads `/PIPBOY/PIPOS.SET` after `PIPOS.CFG` and before its first sound. Its five keys under `[audio]`, `volume`, `radio`, `sfx`, `recordings` and `games`, replace those of `PIPOS.CFG`. A file that is not valid changes nothing and prints `ev=levels result=bad reason=<read|size|syntax|key|value>`. Only `sound_store` of ABI 1.6 writes it, see below. `kernel/levels.c` holds the reader and the writer of its text, checked by `tests/host/test_levels.c` and `tests/test_levels_file.py`. The search for the file adds card reads to the `config` stage of `ev=disk`.
- `[audio]` of `PIPOS.CFG` takes four sound levels, `radio`, `sfx`, `recordings` and `games`, each 0 to 100. The kernel gives each play one gain from the master `volume` and the level of its kind, squared: the kernel's own sounds and a ROM's are `sfx`, a holotape's are `games`. `ev=config` ends with the four levels. At 100 every trace line is the same as before. `tests/test_levels.py` and `tests/host/test_levels.c` check it.
- RobCo-Core moves to `dc51599`. Its input layer takes four dials, a switch with a kept position and buttons on a port expander, and has two new key codes, `light` and `power`. Its spec holds ABI 2.0 for input, which this kernel does not implement yet: it still reports ABI 1.6, wires one dial and six buttons, and drops the new key codes and a turn of any dial but the first, which only the script channel can send.
- RobCo-Core moves to `157d496`. Its RNG driver waits for a word by time, where it gave up after a million status reads: a real generator gives no word while it warms up after its start. It also has reads that take the caller's time limit, `rng_read_within()` and `rng_u32_within()`. Its spec sets the built-in sound levels to 30 for `radio`, 100 for `sfx`, 80 for `recordings` and 50 for `games`.
- RobCo-Core moves to `245590e`. Its driver gains `audio_set_gain()`, and `audio_set_volume(v)` is now `audio_set_gain(v * 100)`. A volume change reaches a tone or a sample that plays within 20 ms with no step, instead of at the next note. A change while a sound plays prints `op=gain` on the trace backend. Nothing else changes at volume 100.
- `make test-host` runs RobCo-Core's workflow guard through `make check-workflows`. Pip-OS drops its own `tools/check_workflow_exprs.py` and its test, so the two copies cannot drift. The library's guard also wants each action pinned by a full commit, so `sdk-package.yml` now pins its four actions.
- RobCo-Core moves to `300e5a3`. Its sound table generator takes `--bed NAME`, for a ROM that plays a quiet loop under its other sounds. No kernel code and no SDK file changes.
- `make boot-sound` runs RobCo-Core's `tools/audio_preview.py`. Pip-OS drops its own `tools/boot_sound.py`, `tools/voice_engine.py`, `tools/tone_square.py` and their tests, so the two copies cannot drift. `tools/sound_table.py` loads the library's voice engine. The boot sound's bytes are the same. `make boot-sound-test` is gone, since the tests live in the library.
- RobCo-Core moves to `c0bee99`. Its driver now ends the `op=pcm` line of a looped play with `loop=1`. Pip-OS plays no looped sample, so no test or doc changes.
- With `[audio] system_sound` on, the disk click goes on while a ROM runs, in the ROM pace. From the jump on, the ROM's card and slot calls, a holotape's included, add to a debt capped at 8, even in the first 700 ms and with the gate closed by the quiet second. Clicks come in groups of 1 to 4 with pauses of 300 to 900 ms more, none in the first 700 ms after `ev=jump`, counted after a boot click that still played has ended, and none until the ROM's last sound is 300 ms old. The debt is dropped once ROM sounds have played over it for 3 s in total, after the first 700 ms, with no click played. The 300 ms after a sound do not count, and short silences in a tune do not reset the count. The 300 ms count from the end of the ROM's last sound. A call that really starts or stops a ROM sound first stops a click that plays, so the ROM's sound always wins with one `op=stop`, and `sample_queue` never queues behind a click. Before the cut the call brings its state of the ROM's play up to date against the driver, so `sample_queue` never answers `EBUSY` when nothing of the ROM's plays. Only such a call restarts the 300 ms: a refused call, a stop with nothing of the ROM's playing and a sample queued behind the ROM's own play do not. `audio_status` and `volume` cut no click: `audio_status` reads a click as silence, and a new volume reaches a click that plays from the next sample. When the ROM returns, the debt drops and no click starts until `ev=ready`. A click that plays then ends, and its records print before the ROM's end marker. Then the boot pace comes back with nothing owed. Kernel audio records now come after `ev=jump`, the first 700 ms or more after it. The kernel prints them at the ROM's card, audio, input and sleep calls. A ROM cannot turn the clicks off in this version. With the setting off nothing changes. `tests/test_click_rom.py` checks it with six new test ROMs. Nobody has heard it on a board yet.
- `kernel/robco_config.h` sets `ROBCO_AUDIO_TONE_PEAK` to 127, the library's default: the height of a tone at volume 100 once the pin rests at the midpoint. With the system sound on, a ROM's tones are squares centred on the midpoint. With it off, tones are the pulse as before. `tools/boot_sound.py` renders a tone after the rest ramp as that centred square, from the new `tools/tone_square.py`, and takes `--tone-peak` for a kernel built with another peak. A test checks it byte for byte against the library's C. Nobody has heard a centred tone on a board yet.
- With typing on, the boot ends with a quiet second and a scroll. With the system sound on, the kernel closes the click gate when the last boot line starts, drops what is owed and prints `ev=quiet dropped=<n> t_ms=<ms>`. With a ROM to run, the text then scrolls up one line every 40 ms, `line_delay_ms` after the last line and never sooner than 1000 ms after the gate closed. Each line that leaves and is not blank plays the 600-byte blip with the system sound on: 13 on the stock text. Then the console and the SPI panel clear once and the kernel prints `ev=scroll lines= blips=`. No click plays from `ev=quiet` on: a click handed to the driver just before the close starts first, and the kernel waits for it. A boot with no ROM does not scroll and opens the gate again. When the ROM ends, however it ends, the kernel writes the boot text back at once, without sound or marker. A screen the ROM left blanked lights first, and the SPI panel gets one wake, then one whole frame. Every panel wake now prints `ev=tft_send why=wake` in the panel test build. With typing off nothing changes. `tests/test_boot_scroll.py` checks it. The `make boot-sound` card now carries the sleep test ROM, so the file holds the scroll. Nobody has heard the blips on a board yet.
- With `[audio] system_sound` on, the boot plays the rising note. It starts with the second boot line, live from RobCo-Core's voice, when the typed text from that line on outlasts it: `271 * char_delay_ms + 13 * line_delay_ms >= 6326` on the stock text, counted by the kernel. The kernel closes the click gate, waits for the voice, starts the note and opens the gate. A click due while the note plays mixes over it as an overlay, and waits in its last 30 ms. A refused click waits a tick and is not lost. After the last line the kernel waits for the note to end. Typing too fast for it plays no note and the clicks as before. With the setting off nothing changes. `tests/test_boot_note.py` checks a boot. `make boot-sound` now holds the note. Nobody has heard it on a board yet.
- With `[audio] system_sound` on, the machine's work makes disk clicks. Each card or holotape slot read or write call adds `2 + blocks / 4` clicks to a debt, and each boot line written with typing on adds `1 + characters / 6`. The debt stops at 40. A tick callback, the last free tick slot, pays it in bursts of 3 to 21 clicks with pauses of 150 to 600 ms, only while the voice is idle. Each click is the next of the table's 12. Reads before `PIPOS.CFG` is parsed wait for the setting. The kernel prints `ev=disk at=<stage> calls= blocks= owed=` after each boot stage. At the jump to a ROM the debt drops to 8. The kernel prints queued click records while it types, waits and reads, so slow typing drops no record. Audio records carry `t_ms` and print in the order they happened. No boot click's record comes after `ev=jump`. One can trail an `ev=disk` or `ev=ready` marker by a poll. The rules are pure code in `kernel/dsound_rules.c`, tested in `tests/host/test_dsound.c`, and `tests/test_dsound.py` checks a boot. With the setting off, the default, the boot is as before. `make boot-sound` now holds the clicks. Nobody has heard them on a board yet.
- The rising note is a table of spans for RobCo-Core's voice engine, `sound_note_spans` in `kernel/sound_table.c` and `.h`: 162 spans, 4536 bytes, `SOUND_NOTE_SPANS` and `SOUND_NOTE_MS`, 6326 ms. It glides from 1890 Hz to 15700 Hz by a constant ratio and ends where its peak falls under half a step. `tools/sound_table.py --dump` writes it as `note.voice` and `--wav` renders it with the engine's integers. `tools/voice_engine.py` is that engine in pure Python, shared by the table tool and `tools/boot_sound.py`, which now renders `op=voice` with its overlays. The kernel plays it, see the boot note above. Nobody has heard the note on a board.
- `[audio] system_sound` turns on the system sound, `no` by default. At power-on the kernel moves the audio rest level to the midpoint with RobCo-Core's `audio_rest_mid()` ramp, waits for it, then plays the soft beep from the sound table, 2250 bytes at 37500 Hz, if `beep` is on. If the ramp fails, it prints `ev=sound rc=<n>` and boots as with the sound off. `key_click` is still read as its old name, and a valid `system_sound` line wins over it. The `ev=config` summary keeps `key_click=` with the resolved value. Typing no longer makes a tone per character. With the setting off, the boot is as before. `make boot-sound` turns it on, so the file holds the ramp and the beep. Nobody has heard the soft beep on a board yet.

### Added
- The display path knows a third screen state, light, a white screen, on HDMI and on the SPI panel. The maintenance command `screen` reads and sets the state. No control sets it yet, and `power` behaves as before. Tested by `tests/host/test_gfx.c`, `tests/test_screen_states.py` with the `screen_states` test ROM, and `test_screen_light_on_the_panel` in `tests/test_tft.py`. At `tft_rotation` 0 or 180 the light also turns the strip below the picture white, and the next frame turns it black again; `test_screen_light_fills_the_whole_panel` checks one landscape and one portrait rotation.
- `PIPOS.CFG` takes `long_push_ms`, `power_hold_ms` and `volume_step` under `[input]`: 300 to 2000 with 600 built in, 0 or 1000 to 10000 with 3000 built in, and 1 to 25 with 5 built in. The kernel reads and checks them, a bad value prints `badvalue` and keeps the value the key had, and `ev=config` ends with the three values. Nothing uses them yet. `tests/host/test_settings.c`, `tests/host/test_levels.c` and `tests/test_input_settings.py` check it.
- `kernel/controls.c` holds the rules of the control layout of ABI 2.0 as pure functions, checked by `tests/host/test_controls.c`. A long push is stamped when it is found, at a poll or at a late release, so no stamp goes back. No kernel code calls them yet: Pip-OS still implements the input of ABI 1.6.
- `tests/test_input_gpio.py` drives the GPIO buttons and the dial through pin levels set over qtest, on every board, with the `input_gpio` test ROM. It holds each line until the ROM prints the event. QEMU has no pulls, no edges and no contact bounce, so real contacts stay on the hardware checklist.
- ABI 1.6: `sound_kind`, `sound_level` and `sound_store`, numbers `0x28` to `0x2A`. `sound_kind` sets the kind of the plays an image starts, `PIP_SND_RADIO`, `PIP_SND_SFX`, `PIP_SND_RECORDINGS` or `PIP_SND_GAMES`, and returns the kind before. A ROM starts as sfx, a holotape as games and may set only games and recordings, and the ROM gets its kind back when the holotape ends. `sound_level` reads or sets the master, `PIP_LEVEL_MASTER`, and the four levels. A holotape may only read. A set moves the playing sound of that kind within 20 ms with one `op=gain` line. `sound_store` writes the five levels to `/PIPBOY/PIPOS.SET` with RobCo-Core's atomic write, for a ROM only: `ENOSPC` for a full card, `EIO` for any other card error. `volume` from a holotape now sets a trim of its own, 100 at each launch, that scales only its sounds and ends with it. `tone` and `play_seq` stop a sound of another gain before they start, so no play sounds at another kind's gain. The boot read of `PIPOS.SET` also reads the work files a power cut can leave in a store, and still writes nothing. `startup.abi_version`, `sys_info` and the SDK report `0x00010006`, and the SDK package is `pipos-1.6.0`. The wrappers and numbers hide below `ABI := 1.6`, the constants stay visible. The conformance ROM checks each call once. `tests/host/test_levels.c`, `tests/test_audio_levels.py` and `tests/test_levels_file.py` check the rules. Not tried on hardware.
- ABI 1.5: `sample_rate`, number `0x27`. It sets the rate of `sample` and `sample_queue` to 8000 or 37500 Hz and returns the rate before. Any other value returns `-PIP_EINVAL` and changes nothing. A play takes the rate when it starts: `sample_queue` behind a play keeps that play's rate, and a new play takes the rate in force. The call is a question for the click rules, like `volume`: it cuts no click. The rate is per image: 8000 Hz at every image start, and a ROM gets its rate back when a holotape ends. The byte limits stay. The rules sit in `kernel/audio_rules.c`, tested by `tests/host/test_audio.c`. `startup.abi_version`, `sys_info` and the SDK report `0x00010005`, and the SDK package is `pipos-1.5.0`. The SDK adds `pip_sample_rate()`, `PIP_SYS_SAMPLE_RATE` and `PIP_SAMPLE_RATE_HI`, hidden below `ABI := 1.5`. The conformance ROM checks the call and a holotape's rate. `tests/test_audio_rate.py` checks the trace in QEMU. ABI 1.5 also adds `PIP_HW_AUDIO_MID`, bit 4 of `hw_flags`: the kernel sets it when `[audio] system_sound = yes` and the boot rest ramp reached its end, and only with `PIP_HW_AUDIO`. The rule sits in `pipos_hw_flags()` of `kernel/sysabi.c`, tested by `tests/host/test_sysabi.c`. The conformance ROM checks that the bit never shows without `PIP_HW_AUDIO`, and `tests/test_conformance.py` checks it set with the sound on and clear with it off. Images sealed for 1.0 to 1.4 still run. Not tried on hardware.
- `make boot-sound` writes `build/boot_sound.wav`, what the audio pin would play during a QEMU boot with the sound on. `tools/boot_sound.py`, standard library only, rebuilds it from the `ev=audio` markers of a serial log and the `.u8` files of `tools/sound_table.py --dump`. It reads the trace lines of the pinned RobCo-Core and the overlay and rest ramp of a newer one. It keeps every overlay of a play and refuses a second overlay while one plays, as the library does. The rest level moves to the midpoint only when the ramp, at 22050 Hz and volume 100, reaches its last sample. It reads `rate=` up to 37500, where each sample fills one output frame. Every number of a line is bounded when read, so a huge `len=` fails at once. `make test-host` runs `tests/tools/test_boot_sound.py`. Nobody has compared the file with a board. See `docs/TESTING.md`.
- System sound tables. `kernel/sound_params.json` states a disk click, a line blip and a soft beep. `tools/sound_table.py`, standard library only, writes them as 8-bit tables at 37500 Hz, the PWM carrier rate, into the committed `kernel/sound_table.c` and `.h`: 12 clicks of 789 bytes at 88 steps, a 600-byte blip at 48 then 40 steps and a 2250-byte beep at 24 steps, 12 318 bytes in all. The same parameters give the same bytes on every system. It refuses a click louder than 90 steps. The rising note is no longer a stored table: a later change plays it live. `make` checks the committed files with `--check` before it compiles the table, so no goal builds an image from a stale one, and `make test-host` runs `tests/tools/test_sound_table.py` and `tests/host/test_sound_table.c`. The kernel does not play them yet, and the image does not grow. Nobody has heard them on a board. See `docs/BUILD.md`.
- Tag names reach workflow scripts only through the environment. The `sdk-package` job compares the tag with the package's file name as a string, and `tools/check_workflow_exprs.py`, run by `make test-host`, passes a workflow line with `${{` only in the shape `KEY: value`, with the whole expression on that line, a key that names no code and no block scalar around it: every value reaches a script through `env:`.
- Boot text that writes itself. `[display] char_delay_ms`, 0 to 100, writes each boot line on the screen one character at a time behind a block cursor. It is off by default. The UART still gets each line whole. The `ev=config` summary ends with `char_delay_ms=` and `key_click=`.
- `tools/sdk_package.py check` knows a second kind of package, `templates`, the project skeletons RobCo-Reel builds. The `name` in `sdk.json` picks the kind and `--kind` forces one. An unknown name fails with one line that names the kinds. The rules of every package are split from the rules of a kind, and a `pipos` archive gets the same lines as before. For `templates` it checks the absent `abi`, `tools` and `firmware`, the three formats, `built_from` of RobCo-Reel, MIT for every path, the layout, `templates.json`, the tokens and the `holotape-c` entry. See `docs/SDK_PACKAGE.md`.
- `make sdk-package` writes `build/pipos-1.4.0.zip`, the SDK package of RobCo-Core's `docs/spec/SDK_PACKAGE.md`, with `sdk.json`: the headers, `libpip.a`, `crt0.S`, the linker scripts, `flags.json`, the kernel and its ELF, the runner ROM as `boot/RUNNER.ROM`, the firmware stub, `boot.json` and the firmware pins. No firmware file. The same commit and compiler give the same archive bytes. It stops unless the compiler prints the version `SDK_GCC_RELEASE` names. `tools/sdk_package.py check` checks the archive rules and searches every file for the build folder, the home folder, the user name as `/home/NAME`, `/Users/NAME`, `\Users\NAME` or `NAME@`, and the host name. It checks the JSON type of every `sdk.json` field it reads, so `true` or `1.0` is not an integer and a number is not a string. It checks that the file is named `<name>-<version>.zip` of its `sdk.json`, and refuses what RobCo Studio refuses to install: a name that is not UTF-8 or not portable to Windows, an entry named `.robco-archive`, a file that is also a folder, an `sdk.json` over 4 MiB. It also refuses `include/pipos/pipos.h` and a GPL licence in `licences`. It refuses a forbidden text under 4 characters; `make sdk-package` passes `--skip-short`, so a short host or user name is left out with a note. It refuses an `sdk.json` string with an unpaired surrogate, and reports an entry it cannot read as a failure. The headers come from `git ls-files`, and an untracked file in an input folder stops the build. `make sdk-boot-test SDK_ZIP=<zip>` boots the package's own kernel, firmware stub, runner ROM and `boot.json` on the simulator card, and the workflow runs it on the four boards. `PATH_MAPS` in `pipos-app.mk` passes `-ffile-prefix-map` to every compile. The package build also maps the compiler's folder to `toolchain`, so its headers' path stays out of the debug info. A failing git call that feeds the package stops the build with git's message. A hit of the search prints the printable run around it. The `sdk-package` workflow builds it with xPack 15.2.1-1.1 and attaches it to the release of a `pipos-*` tag. See `docs/SDK_PACKAGE.md`.
- `ABI := MAJOR.MINOR` in `pipos-app.mk`, the lowest ABI an image needs. It passes `-DPIPOS_ABI_TARGET` to `crt0.S` and every source, `crt0.S` writes it into `abi_version`, and the headers hide calls added after it: below 1.1, `sample_queue`. A target above 1.4 or a bad value fails. Without `ABI` the image bytes do not change. `tests/host/sdk_abi_target_test.sh` checks it.
- `make flags-json` in `pipos-app.mk` writes `flags.json`, the build flags of a project, from the variables the build rules use. `tests/host/flags_json_test.sh` builds the example tape and ROM from it and from `make` and compares their SHA-256.
- `libpip.a` is archived with `ar rcsD`, so two builds give the same archive.
- The runner ROM, `sdk/examples/runner`, built as `build/examples/runner/RUNNER.ROM`. `robco run` and `robco test` boot it as `/PIPBOY/ROM1.ROM`. It reads the tape's name from `/PIPBOY/RUNNER.CFG`, launches the tape and prints `@RC stage=runner` lines signed with a key made by `rand` and kept on its stack, so a tape cannot print a line that passes for the runner's. Its build stops when `main.c` has a static object. `tests/test_runner.py` boots it on the simulator card's layout.
- ABI 1.4, removable holotapes. `[holotape] slot = on | off` in `PIPOS.CFG`, `off` by default, which touches no slot pin and keeps ABI 1.3 behaviour. `holo_enumerate` lists the slot card's tapes first with `PIP_HOLO_SLOT` in the new `flags` field, and a slot file shadows a boot card tape of the same name. `holo_launch` looks on the slot card first and returns `-PIP_ENODEV` when the card of the running tape leaves, with `ev=holo_kill reason=eject`. `holo_eject_event` returns `PIP_HOLO_EV_*` bits to the ROM, and each change queues `PIP_EV_TAPE`. `sys_info` reports `0x00010004` and `PIP_HW_TAPE`. The slot module is `kernel/slot.c` on a pure machine in `kernel/slot_rules.c`. A test build with `-DPIPOS_HOLO_TEST` serves a card from RAM, driven by the `holo` script command, for `tests/test_slot.py`. The SDK seals images for 1.4. Images sealed for 1.0 to 1.3 still run.
- RobCo-Core moved to `ec16779`. It brings the ABI 1.4 spec, the holotape slot driver `holo.h`, removable volumes in `fs.h`, GPIO input injection for QEMU tests, a shared host timing helper and dial decoder fixes. `ROBCO_FS_VOLUMES` is 2 by default: the second slot costs 592 bytes of BSS.
- ABI 1.3: `sys_info` reports `hw_flags` at offset `0x18`. `PIP_HW_RTC`, bit 0, is set when a clock chip answered at boot. `PIP_HW_AUDIO`, bit 2, is set when the audio driver started, also on the trace backend after a PWM error. The conformance ROM checks the flags, and a new conformance run uses QEMU's clock chip.
- The ILI9341 SPI panel. `[display] backend = hdmi | tft | both` in `PIPOS.CFG` and `tft_cs`, `tft_dc`, `tft_reset`, `tft_backlight`, `tft_hz`, `tft_rotation`, `tft_bgr`, `tft_invert`. Pins the input layer, audio or a bus uses are refused by name. `ev=display` reports the panel at boot. A panel that fails to start leaves HDMI in use.
- `present` on the panel sends only the smallest rectangle that changed since the last frame sent. At `tft_rotation = 0` or `180` it looks only at the left 240 columns and top 240 rows the panel shows. `power` drives the panel's display and sleep and the backlight. A panic wakes a blanked panel before it shows.
- With the panel in use, boot text and the panic text also show on it, as 15 lines of 40 characters.
- `gfx_info` reports `backend` 1 while the panel takes frames.
- A test build with `-DPIPOS_TFT_TEST`, the `tftdump` script command in it, and `tests/test_tft.py`, which compares the panel picture rebuilt by RobCo-Core's ILI9341 model with HDMI.
- `make kernel` builds only the kernel image and its ELF, for a ROM project that calls Pip-OS's Makefile from another repository.
- `CARD_DIR=<dir>` copies a folder tree onto the card for `make sdimage`, `run` and `bootdir`. A file at the path of a standard card file stops the build. `TAPE` takes several files.
- "Using Pip-OS from another repository" in `docs/ROM_DEVELOPMENT.md`, with a complete Makefile, and `tests/host/outside_project_test.sh`.
- The test helpers are an importable package, `sdk/testing/pipos_testing`, with a pytest plugin. A ROM project's `conftest.py` needs only the Pip-OS root. `tests/pipos_helpers.py` re-exports it.
- `booted(..., wait="jump")` waits for the jump into the ROM, for a ROM that never exits. `check_golden`, `script` and `press` helpers.
- `pipos/selftest.h` in `libpip.a`: `pip_check`, `pip_check_eq`, `pip_checks_done` and the marker functions the test ROMs used from `rt.c`.
- `pipos/ini.h` and `pipos/crc32.h` in `libpip.a`: RobCo-Core's INI parser as `pip_ini_*` and CRC-32/ISO-HDLC as `pip_crc32` and `pip_crc32_update`.
- ABI 1.2: Back is button 6. Images get its press, release and repeat events with `code` 6 and bit 6 of `read_buttons`, `PIP_BTN_BACK` and `PIP_BTN_BACK_BIT` in `abi.h`. The hello example ends on Back, and the conformance ROM asks for it.
- The `rtc` script command prints the time the RTC chip holds, and `ev=rtc_set` reports each chip write.
- `sample_queue` (0x26) plays a sample right after the one that plays, with no gap. One sample can wait; a second call returns `-PIP_EBUSY`. With no sample playing it acts as `sample`.
- `pip_sample_queue()` in `libpip.a` and `PIP_SYS_SAMPLE_QUEUE` in `abi.h`.
- "Playing long audio" in `docs/ROM_DEVELOPMENT.md`: a streaming loop for a ROM.
- "Hardware results" in `docs/TESTING.md`: the first board run, Pip-OS `2d10c2c` with Deitrix on a Pi Zero W 1.1, and a hardware checklist.
- A second Zero W 1.1 run in "Hardware results": the save read back at the next boot and a holotape that ran and returned to the ROM.
- `SUBTYPE` in `sdk/pipos-app.mk` seals a holotape as a game, 0, or a utility, 1. It refuses data tapes and any non-zero subtype for a ROM.
- Graphics calls `0x01` to `0x0F`: lines, points, text, rectangles, polylines, arcs, 1-bit and RGB blits, clip, colours, font and `present`. They draw on a 320x240 back buffer in kernel-only memory at `0x00C00000`, and `present` scales it by 2 onto the 640x480 framebuffer.
- The console redraws the boot screen when a ROM ends, so the ROM's last frame never stays on screen.
- Input calls `read_buttons`, `read_dial`, `poll_event` and `wait_event`. Events come from a 32-event queue that drops the oldest event when full. Input that happens before a ROM starts never reaches it.
- `wait_event` waits with a timeout or forever, and the kernel keeps answering script commands meanwhile.
- Audio calls `tone`, `sample`, `audio_stop`, `volume`, `audio_status` and `play_seq` (`0x20` to `0x25`). One voice plays in the background, and a new sound replaces the old one. Pip-OS copies notes and samples before it returns.
- `sample` plays up to 65536 bytes of 8-bit unsigned mono PCM at 8000 Hz. Not yet tried on real hardware.
- The volume starts at the `PIPOS.CFG` setting and stays until the next power-on. Pip-OS stops an image's sound when the image starts and when it ends.
- Time and sensor calls `read_sensor`, `sensor_available`, `get_time`, `get_battery` and `set_time`. The clock starts from the RTC chip when one answers. `set_time` sets the software clock only and never writes the chip.
- `power`: reboot through the watchdog, halt, screen off and screen on, with the `ev=reboot` and `ev=halt` markers.
- Saves: `read_save`, `write_save`, `save_info` and `save_delete` keep up to 64 KiB per save in `/PIPBOY/SAVE` with RobCo-Core's atomic write, and recover after a power cut.
- Files: `file_open`, `file_read`, `file_close` and `dir_list` read the card with strict 8.3 paths and 8 handles per image. No spelling of a path reaches the save folder, which returns `-PIP_EPERM`.
- Holotape calls `holo_enumerate`, `holo_launch`, `holo_last_status` and `holo_eject_event` (`0x60` to `0x63`). `holo_launch` runs a holotape from `/PIPBOY/HOLO` inside the ROM's call, in the holotape sandbox. A fault ends the holotape only.
- A holotape gets its own file handles, event queue, sound and drawing state. The ROM gets its own back when the holotape ends.
- The `kill` script command ends the running holotape, or the ROM when none runs. `state` reports `files=` and `holo=`.
- `make check-pins` also fails when a doc links to RobCo-Core at another commit than the submodule's.
- A conformance ROM in `conformance/` that runs every system call and shows a PASS/FAIL table on the screen and the serial port. `make conformance-card` builds its card. `docs/HARDWARE_VALIDATION.md` explains how to run it on a real board.
- A sample holotape in `sdk/examples/tape`. The default card carries it as `/PIPBOY/HOLO/BEACON.HTP`, and the hello example lists the holotapes, runs the one you pick and shows its exit status. `TAPE=<file>` and `TAPE=none` change the card's holotape.
- `abi.h` has every struct, constant and limit of the ABI, with build-time size and offset checks, and the `PIP_SYSCALLS` table.
- `libpip.a` has a `pip_<name>()` wrapper for every call, plus `pip_rect_xywh()` and `pip_set_clip_xywh()`.
- The `ev=syscalls` marker lists the calls the kernel serves.
- A target test checks that every call the kernel does not serve returns `-PIP_ENOSYS`.
- `tests/roms/rt.h` has named checks for test ROMs.
- `libpip.a`: syscall wrappers, `memcpy` and the other string functions, `pip_snprintf` and `pip_printf`, and a heap with `pip_malloc` and `pip_free`.
- `sdk/pipos-app.mk` builds, seals and verifies a ROM or a holotape. `sdk/holotape.ld` links at `0x00800000`.
- `sdk/examples/hello` and the ROM developer guide, [docs/ROM_DEVELOPMENT.md](docs/ROM_DEVELOPMENT.md).
- `make sdimage` and `make run` put the hello example on the card. `ROM=<file>` picks another image, `ROM=none` none.
- The kernel runs the ROM in user mode after the boot screen and reports `ev=jump`, `ev=rom_exit` or `ev=rom_kill`. A fault shows on screen.
- System calls `ticks_ms`, `sleep_ms`, `exit`, `sys_info`, `mem_info`, `log` and `rand`. Other numbers return `-PIP_ENOSYS`.
- `sdk/`: `include/pipos/abi.h`, `include/pipos/syscall.h`, `crt0.S` and `rom.ld`.
- Test ROMs in `tests/roms/` and `tests/test_rom.py`.
- `make run WINDOW=1` opens the QEMU display window.
- MMU and caches, interrupts, a 100 Hz tick and a kernel heap.
- Configuration from `/PIPBOY/PIPOS.CFG`. See [docs/CONFIG.md](docs/CONFIG.md).
- ROM check: the kernel loads and validates `/PIPBOY/ROM1.ROM`. It does not run it.
- Input from GPIO buttons, a dial, the serial console and the mini UART script channel.
- The `state` command on the script channel: ready flag, ROM state and free heap.
- A test for a ROM without the META flag.
- Power-on beep, the RTC and the software clock.
- A panic path, `pipos_panic()`.
- Host unit tests and QEMU target tests with the RobCo-Core harness.
- `make sdimage`, `make run` and `make bootdir`.

### Changed
- RobCo-Core moved to `712db81`. Its shared CI workflow marks the checkout and every submodule as safe for git in the container jobs, so a `git` call in a Makefile works there. `tools/rimg.py` reads PBM header numbers by the spec. Its test harness stops QEMU processes a dead run left, writes `boot.json` with `make boot-json`, and removes a passing test's `tmp_path` when the test ends, `ROBCO_KEEP_TMP=1` keeps them. `mk/robco.mk` rebuilds once when the spelling of `BUILD` changes. The SDK example tapes are byte for byte the same.
- The holotape slot attaches a card in steps, with RobCo-Core's `holo_attach_start()` and `holo_attach_step()`, one step per work pass. A slow card no longer stops the main loop: script commands, input, streamed sound and the ROM's own drawing go on while it attaches. One step holds the loop for about 1.3 ms at most. The ROM sees the same ABI 1.4 states and events, only later in time. A step that ends in `SD_ERR_SLOW` makes the card bad. A card whose CSD or CID data token comes later than the library's step budget ends as a bad card. The budget is `SDSPI_STEP_TOKEN_BYTES` in `sdspi.h`: 29 bytes, token included, about 0.58 ms at 400 kHz, for each of `SDSPI_TOKEN_TRIES`, 4, sends of CMD9 or CMD10. Then the step returns `SD_ERR_SLOW`. The blocking attach of the first ABI 1.4 kernel waited up to 100 ms for that token. No real card has been tried, so nobody knows yet whether such cards exist. The cure belongs in RobCo-Core: a stepped wait for the token by time, up to 100 ms. Tested with the RAM card backend in QEMU only, never on a real card.
- RobCo-Core moved to `cab5f69`. It brings the stepped attach, `SD_PENDING` and `SD_ERR_SLOW` in `sd.h`, and new spec pages that ask nothing of Pip-OS yet. The CI image tag stays `ba6372158e4b`.
- The hardware checklist in `docs/TESTING.md` has an open item for ABI 1.3 `hw_flags` on a board, and says that every recorded run used `2d10c2c`.
- The holotape count at boot, `holo_enumerate`, `holo_launch` and `dir_list` skip entries whose long name starts with a dot, and hidden, system and volume label entries. A card written from a Mac no longer counts its `._<name>.HTP` side files as holotapes, and `dir_list` no longer shows them or `.Spotlight-V100` as `_CULVE~1.HTP` or `SPOTLI~1`.
- The docs describe RobCo-Core's progress-based SPI rule: a send fails when no byte moves for 20 ms plus four byte times, not after a total time. The kernel's one whole-frame retry of a failed send is unchanged.
- RobCo-Core moved to `79cbd82`. Its harness parks the three spare cores of QEMU's `raspi3b` for every boot. Its SPI waits fail only when no byte moves for 20 ms plus four byte times. It adds a watchdog API, which the kernel does not use yet. Its host warning check now also compiles at CI's flags, so `tests/host/libpip_names.h` drops a host libc's macros of the same names before it renames them.
- RobCo-Core's harness parks cores 1 to 3 of `raspi3b` for every boot, so the panel tests no longer park them with `park_args()`. Both together would point two loaders at the same core. The cores spun in an exception loop and made a full present take 8.8 s on a GitHub runner.
- Tests with a time limit judge their claim only when the run's own numbers show the host kept up. Otherwise they run again, up to 4 runs, then skip with a `host timing:` reason. The session fails on more than one such skip per board. `--timing-skips-max` sets the limit, and `make test-target` prints skip reasons.
- A command-line `EXTRA_CFLAGS` now adds to the kernel flags instead of replacing `-Isdk/include`.
- The kernel finds the card's volume with RobCo-Core's `fs_mount_boot()`. It prefers the first FAT volume that holds `/PIPBOY/PIPOS.CFG` or `/PIPBOY/ROM1.ROM`, and falls back to the first that mounts. `ev=mount` gains `marker`. `ev=card rc=nomount` gains `why`. A card with an empty partition table now reports `rc=nomount why=nofat` instead of `rc=nopart`.
- `PIP_ABI_VERSION` is `0x00010003`. Images sealed for 1.0, 1.1 and 1.2 still run.
- `pip_sys_info_t.reserved` is one word, not an array of two. Code that read `reserved[0]` reads `hw_flags` now.
- RobCo-Core moved to `796607f` for ABI 1.3 in the spec, the ILI9341 panel driver, screen adopt calls and `ini_parse_sections()`. Its audio trace now prints one `op=stop` line when a start replaces a playing sound, so the audio tests expect it. Its console scrolls and clears only its grid, and memory copies run a word at a time.
- RobCo-Core moved to `f5bba36` for `fs_mount_boot()`, `board_model_name()`, `rimg_self_check()` and a console backend that leaves bytes in the UART while the input queue is full.
- `make bootdir` writes the same files as `make sdimage`, the example ROM and tape included, plus the firmware. It builds only the kernel and the files it copies, not `all`.
- With `ROM=<file>`, `make sdimage`, `run` and `bootdir` no longer build the hello example. The tape example builds only when `TAPE` is left at its default.
- `SDIMAGE_DIR` stops the build: use `CARD_DIR`.
- The tests build subprocess environments with RobCo-Core's `minimal_env()` instead of a copy of the host environment, so a failing test cannot print it. `tests/test_env_hygiene.py` guards the rule.
- `make check-pins` uses RobCo-Core's shared `tools/check_doc_links.sh` through the new `make check-doc-links`. A short hash in a RobCo-Core link is now an error. Pip-OS's own copy is gone.
- `set_time` writes the RTC chip when one answers, so the time survives a reboot. A failed chip write returns `-PIP_EIO`; the clock keeps the new value. A time outside 2000 to 2099 sets the clock only.
- ABI 1.1: `PIP_ABI_VERSION` is `0x00010001`. The SDK seals images with it, and `sys_info` and the startup block report it. Images sealed for 1.0 still run.
- `tone`, `sample`, `play_seq`, `audio_stop` and image start and end drop a waiting sample too. `audio_status` is 1 while one waits.
- `docs/API.md` is the full system-call reference. The `docs/pending/` fragments are gone.
- RobCo-Core moved to `d6f756d` for the `-` flag, precision and `*` in `k_printf` and the printf functions of `libpip.a`, and the updated `set_time` spec.
- RobCo-Core moved to `222f4e4` for queued PCM playback and the `sample_queue` spec (ABI 1.1).
- RobCo-Core moved to `06316cd` for the updated Pip-OS ABI spec.
- RobCo-Core moved to `891b3a2` for 8-bit PCM playback with `audio_play_pcm()`.
- RobCo-Core moved to `78c9d9e` for nested user tasks, dial totals, a drop-oldest input queue, and a test harness that keeps QEMU awake and dumps guest state when a wait times out.
- The kernel serves system calls from one table per group, in `kernel/sys_<group>.c`. `kernel/syscall.c` keeps the dispatcher. A number listed twice or by the wrong group stops the boot.
- The pure pointer checks for system calls are shared helpers in `kernel/sysdispatch.c`.
- `sleep_ms` returns `-PIP_ERANGE` at once for `ms` above `0x7FFFFFFF`. Before, a value near `UINT32_MAX` slept forever.
- The `pip_*` syscall wrappers are functions in `libpip.a` instead of `static inline` functions in `syscall.h`.
- The test ROMs build through `pipos-app.mk` into `build/roms/<name>/<name>.rom`.
- `ev=ready` now means the kernel reached its main loop. With a ROM, it comes after the ROM ends.
- RobCo-Core moved to `1e0fb65` for user-mode tasks and the full Pip-OS ABI spec.
- Rebuilt the kernel on the RobCo-Core library, added as a git submodule in `external/robco-core`.
- One 32-bit image for the Pi Zero, Pi 1, Pi 2 and Pi 3. The `BCM=` option and the AArch64 build are gone.
- New layout: a top-level `Makefile`, `kernel/` for the sources, `tests/` for the tests.
- The boot text now appears on the HDMI framebuffer and the serial console. The holotape and ROM lines report real checks.
- CI calls the RobCo-Core reusable workflow and tests all four QEMU boards.
- RobCo-Core moved to `061f224`. The host tests, the SD image, the target test setup, `make run` and the pin check now use the library's facilities instead of Pip-OS copies.
- The screen dump and the panic trigger moved from Ctrl-D and Ctrl-P on the console to the `dump` and `panic` commands on the script channel.


### Fixed
- A ROM that ends with the screen blanked no longer leaves it dark with typing off. The kernel wakes the screen after every ROM and shows the console, then a fault's line.
- `sdk/pipos-app.mk` refuses a `SUBTYPE` of more than one word. `SUBTYPE=0 game` built a game tape before.
- After a holotape, the ROM keeps its open files and its input events.
- `mem_info` reports the caller's own heap.
- `read_buttons` stays right when RobCo-Core's input queue overflows, and an event's `time_ms` is the time it came in.
- `ev=rom_exit` prints the exit status as 0 to 255, the low 8 bits, like `holo_launch` returns it.

### Removed
- The old kernel sources in `src/` and `include/`, the old build in `build/` and the old test scripts.
- The stub system calls, power management and audio code.

## [7.1.0.8] - 2025-11-09

Note: this entry overstated the state of the code. Most listed items are stubs. See the Status section in [README.md](README.md#status).

### Added
- Complete PIP-OS V7.1.0.8 implementation from scratch
- Matrix-style boot display with cascading characters
- Boot audio sequence (power-on beep, data stream, relay clicks, ready chime)
- ROM loading system with header verification and CRC32 checksum
- Holotape support with detection and loading framework
- Comprehensive system call interface (13 syscalls)
  - Display operations (draw_line, draw_point, draw_text, clear_screen)
  - Input operations (read_buttons, read_dial)
  - Audio operations (play_tone, play_sample)
  - Sensor operations (read_sensor for RTC, battery, Geiger, GPS, accel, temp, heart rate)
  - System operations (get_time, get_battery)
  - Storage operations (read_save, write_save)
- Power management system with battery monitoring
  - Battery voltage reading and percentage calculation
  - Low battery detection
  - Power modes (Active, Idle, Sleep, Deep Sleep)
- Audio system framework for tone generation
- Memory layout following development plan specifications
- Support for three hardware tiers (BCM2835, BCM2836, BCM2837)

### Documentation
- Comprehensive README with PIP-OS overview and architecture
- API reference for ROM and holotape developers
- Hardware guide with pin assignments for three Pip-Boy tiers
- ROM development guide with examples and best practices
- CHANGELOG for version tracking

### Fixed
- Build system for modern gcc-arm-none-eabi toolchain
- Makefile paths for ARM toolchain (GCC 13.2.1)
- Added k_memcmp to kernel libc for ROM verification

### Changed
- Updated version from V0.1.0.0 to V7.1.0.8 (matching Fallout canon)
- Boot messages now display authentic PIP-OS format
  - LOADER V1.1
  - EXEC VERSION 41.10
  - 64K RAM SYSTEM
  - 38911 BYTES FREE
- Main kernel now initializes all subsystems before entering main loop
- Replaced placeholder boot with proper subsystem initialization

### Technical Details
- Kernel size: ~40KB (within target specifications)
- Text section: 7KB
- BSS: 97KB (stack and buffers)
- Total ROM space for Deitrix: 64KB at 0x00010000

## [0.1.0.0] - Previous

### Initial Release
- Basic kernel implementation
- UART initialization
- Mailbox communication
- Simple framebuffer support
- Build system for multiple BCM variants

---

## Version Numbering

PIP-OS follows the canonical Fallout versioning:
- Major: 7 (PIP-OS 7.x series)
- Minor: 1 (Feature set)
- Patch: 0 (Bug fixes)
- Build: 8 (Build iteration)

Current stable: **V7.1.0.8**

---

*RobCo Industries - "Personal Information at Your Fingertips"*
