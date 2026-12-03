# Boot

This page describes what the kernel does from power-on to its main loop, how it runs the ROM, the serial markers it prints and the memory it uses.

## Boot flow

The firmware loads `PIPOS.IMG` at `0x8000` and enters it. RobCo-Core's start-up code sets up the stacks and vectors, detects the board and calls `robco_main()` in `kernel/main.c`. Pip-OS is a first stage: it never trusts a boot info block left in memory.

| Step | What runs | Marker |
|---|---|---|
| 1 | PL011 UART at 115200 baud, then the start of the hardware random generator. It warms up during the rest of the boot. Right after `ev=boot` comes `ev=reset rsts=<hex>`: the raw reset status of the chip, PM_RSTS, from `power_reset_status()`. Every boot prints it. The kernel gives the value no meaning, since the spec does not yet. | `ev=boot`, `ev=reset` |
| 2 | MMU and caches on, identity map | `ev=mmu` |
| 3 | Framebuffer at 640x480x32, screen console in green | none |
| 4 | Heap from the end of the image to `0x003FFFFF` | `ev=heap` |
| 5 | Interrupts and a 100 Hz tick | `ev=tick` |
| 6 | The I2C bus | none |
| 7 | Input: the four encoders and the list push on GPIO, serial console, script channel on the mini UART, then the control expander. A selector position read at power-on is taken here, with its `ev=control what=mode` marker before `ev=input`. | `ev=input gpio=<rc> dials=4 serial=<rc> mini=<rc> script=<rc> expander=<ok\|absent\|bus> addr=0x20 mode=<0 to 4\|none>` |
| 8 | Audio, then the RTC. QEMU has no PWM, so the trace backend is picked there. A clock chip that answers sets the software clock. | `ev=audio_init`, `ev=clock` |
| 9 | SD card and its boot volume, see [The card](#the-card) | `ev=card`, `ev=mount` |
| 10 | `/PIPBOY/PIPOS.CFG`, see [CONFIG.md](CONFIG.md) | `ev=config` |
| 10a | `/PIPBOY/PIPOS.SET`, the stored levels, see [CONFIG.md](CONFIG.md#stored-levels). Its levels replace those of `PIPOS.CFG`. A missing or valid file prints nothing. | `ev=levels` when the file is not valid |
| 11 | Colour scheme, volume, line delay, power-on beep | `ev=audio` |
| 11a | The SPI panel when `[display] backend` asks for it, see [The display backend](#the-display-backend) | `ev=display` |
| 11b | The holotape slot when `[holotape] slot = on`. With `off`, the default, no slot pin is touched and no marker prints. A panel setting that clashes with the slot keeps it off, see [CONFIG.md](CONFIG.md#slot-and-panel). A card in at boot is reported later, from the first slot work. That report carries `PIP_HOLO_EV_AT_BOOT`, so `bits` of its `ev=holo_slot` marker is 9 or 12. | `ev=holo_slot` |
| 11c | The rescue check: the kernel waits for the end of the GPIO guard, takes the waiting events, then asks whether the push of the list knob was held from power-on until now. When it was and the ROM passes the check, the rescue screen opens here, see [Rescue start](#rescue-start). | `ev=rescue why=control` when it opens |
| 12 | Boot text, holotape check, ROM check | `ev=holo`, `ev=load` or `ev=error`, `ev=rom` |
| 12a | The generator check: the kernel reads one word and drops it, see [The generator check](#the-generator-check) | `ev=rng` |
| 13 | The ROM, if it passed the check, see [Running the ROM](#running-the-rom) | `ev=jump`, then `ev=rom_exit` or `ev=rom_kill` |
| 13a | With no ROM, or a ROM that failed the check: the rescue screen with the Restart row only, drawn before `ev=ready`, see [Rescue start](#rescue-start) | `ev=rescue why=rom` |
| 14 | Main loop, or the rescue screen of step 13a in its place | `ev=ready` |

A failed card, file or configuration step never stops the boot. A failure in steps 2 to 5 calls `pipos_panic()`.

## The generator check

After the boot text, and before a ROM runs or `ev=ready` prints, the kernel reads one word from the hardware random generator. A word that is ready costs one status read. That is every boot in QEMU. A real generator gives no word while it warms up, so the boot waits for it, not the ROM's first `rand`. The wait ends `RNG_TIMEOUT_US`, 3 s, after the start of the generator at step 1. It goes in steps of at most 100 ms with a sound poll after each, as the line delay does. A timer that does not advance ends the check at the first step, with the timeout the generator's own read guard returns. Then the kernel prints one line, on every boot:

```
@RC stage=pipos ev=rng rc=0 us=29959 wait_us=175
```

`rc` is `0`, or the library's error: `-1` for no peripheral base, `-2` for no word. `us` is the time from the start of the generator to the end of the check. `wait_us` is the time the check took. When `wait_us` is well above 0, `us` is the time to the first word, the warm-up on a board from power-on. No marker carries a word of the generator. A failed check does not turn `rand` off.

## The display backend

With `backend = tft` or `both` in `PIPOS.CFG`, the kernel calls RobCo-Core's `tft_init()` with the panel keys after the settings. Then it reads the panel id with `tft_read_id()`. It prints one marker:

```
@RC stage=pipos ev=display backend=both tft=absent rc=0 hz=9722222 asked=tft bad=0
```

That line is from QEMU, where nothing answers and the core clock gives 9.72 MHz.

| Key | Meaning |
|---|---|
| `backend` | What is in use: `hdmi`, `tft` or `both` |
| `tft` | `ok`: the panel answered. `absent`: `tft_init()` worked but no id came back. `err`: `tft_init()` failed. |
| `rc` | What `tft_init()` returned, `0` or a negative `TFT_ERR_*` |
| `hz` | The SPI rate set, `0` when `tft_init()` failed |
| `asked` | The `backend` key of `PIPOS.CFG` |
| `bad` | How many `backend` and `tft_*` values the kernel refused |

`tft_init()` runs a second time after `TFT_ERR_BUS`. When it fails, the kernel uses HDMI only and shows `SPI DISPLAY FAILED, USING HDMI` on the boot console and the PL011. A panel that gives no id may still work: a module without its MISO line wired reads the same. So the panel stays in use. With `backend = tft` HDMI then also takes the frames, as with `both`, so a device with a dead panel stays usable on HDMI.

With the default `backend = hdmi` the kernel prints no `ev=display` marker and does not touch SPI0.

## The card

The kernel mounts the card with RobCo-Core's `fs_mount_boot()`. Every RobCo stage uses this rule, see [BOOT_PROTOCOL.md](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/BOOT_PROTOCOL.md#finding-loading-and-entering-the-next-stage). It reads the four primary MBR entries and tries them in this order:

1. Entries with a FAT type byte (`0x01`, `0x04`, `0x06`, `0x0B`, `0x0C`, `0x0E`), in slot order.
2. Then the other entries, in slot order. Some tools write a wrong type byte, and the mount reads the boot sector anyway.

Extended (`0x05`, `0x0F`) and GPT (`0xEE`) entries are skipped. A card with no partition table whose block 0 is a FAT boot sector mounts as a whole.

The kernel uses the first volume that holds `/PIPBOY/PIPOS.CFG` or `/PIPBOY/ROM1.ROM` as a file of at least one byte. A folder or an empty file of that name does not count. When no volume holds one, the kernel uses the first volume that mounts. So a card with one FAT volume boots whatever it holds.

When nothing mounts, `ev=card` reports `rc=nomount` with the last file system error in `fs` and the reason in `why`:

| `why` | Meaning |
|---|---|
| `mount` | FAT entries exist, none mounts |
| `nofat` | No FAT entry, and no other entry mounts. Also a card with no table and no FAT boot sector. |
| `gpt` | A GPT card. GPT is not supported. |
| `release` | A probed volume did not unmount |

When block 0 does not read, `ev=card` reports `rc=nopart` with the error in `part`. The screen shows `ROM(1) NOT LOADED: NO SD CARD` for every card failure.

## Boot text

The kernel prints these lines on the screen and on the UART. With `line_delay_ms` set, it waits that long before each line after the first, so the pause comes after the last character of the line before.

### Text that writes itself

With `[display] char_delay_ms` above 0, the kernel writes each boot line on the HDMI console one character at a time and waits that long after each one. A block cursor shows the writing place while the boot text writes, and goes away after the last boot line. The SPI panel gets each line whole, when it is done. The UART gets each line whole too, in every case, so the serial log keeps its bytes. With `char_delay_ms = 0`, the default, each line appears at once and no cursor shows.

Typing makes no sound of its own. No character waits for a sound. With the system sound on, each typed line adds disk clicks, see [The disk click](#the-disk-click).

### The system sound

With `[audio] system_sound = yes`, or its old name `key_click = yes`, the kernel plays the system sound at power-on instead of the square beep:

1. `audio_rest_mid()` from RobCo-Core moves the pin's rest level from duty 0 to the midpoint with a 40 ms ramp.
2. The kernel waits for the ramp to end.
3. If `beep` is on, it plays the soft beep, `sound_beep` of `kernel/sound_table.c`: a 1000 Hz sine, 60 ms, 2250 bytes at 37500 Hz.

If `audio_rest_mid()` fails, the kernel prints `ev=sound rc=<n>` with the library's error code and boots as with the system sound off: the square beep, if `beep` is on.

The library has no call that reports the rest level. The kernel records its own result instead: the ramp call returned 0 and the wait ended. Only then does `sys_info` set `PIP_HW_AUDIO_MID` in `hw_flags`, and only with `PIP_HW_AUDIO`. With the sound off or after a failed ramp the bit is clear.

In QEMU the boot then prints, before the first boot line:

```
@RC stage=pipos ev=audio op=pcm rate=22050 len=882 vol=100 crc=2d541516 t_ms=30
@RC stage=pipos ev=audio op=pcm_end n=132 last=881 t_ms=216
@RC stage=pipos ev=audio op=pcm rate=37500 len=2250 vol=80 crc=3a2acd1e t_ms=219
@RC stage=pipos ev=audio op=pcm_end n=155 last=2194 t_ms=279
```

The ramp plays at full scale whatever the volume. Times and counts vary with the host. With `system_sound = no`, the default, the boot plays the square beep as before: the same pin levels, trace and UART bytes.

Nobody has heard the soft beep on a board yet.

### The disk click

With the system sound on, the machine's work makes clicks. Two kinds of work add to a debt of clicks:

| Work | Adds |
|---|---|
| A read or write call on the card or the holotape slot | `2 + blocks / 4` |
| A boot line written with typing on | `1 + printable characters / 6` |

The debt stops at 40 clicks. `kernel/dsound_rules.c` holds the rules. `kernel/dsound.c` wraps the card's and the slot's block devices, so drivers, the file system and the loader know nothing of sound. The wrapper counts each call with IRQs masked.

A tick callback, the fourth and last tick slot, asks the limiter every 10 ms. The limiter pays the debt in bursts of 3 to 21 clicks. Inside a burst a click starts every 30 to 80 ms. Between bursts it waits 150 to 600 ms more. Each click is the next of the 12 clicks of `sound_click`, 789 bytes at 37500 Hz, 21 ms. A due click starts as its own play when the voice is idle. While the boot note plays and more than 30 ms of it remain, it mixes over the note with `audio_pcm_mix()`, see [The boot note](#the-boot-note). While the ramp, the beep, a click or the note's last 30 ms play, it waits a tick. A click the driver refuses also waits a tick. None is lost, and the 12 clicks keep their turn across plain and mixed clicks.

Reads before `PIPOS.CFG` is parsed are counted and wait for the setting. After each boot stage the kernel prints what the stage added:

```
@RC stage=pipos ev=disk at=mount calls=4 blocks=4 owed=8
@RC stage=pipos ev=disk at=config calls=7 blocks=7 owed=14
@RC stage=pipos ev=disk at=text calls=0 blocks=0 owed=9
@RC stage=pipos ev=disk at=holo calls=2 blocks=2 owed=4
@RC stage=pipos ev=disk at=rom calls=4 blocks=4 owed=8
```

`at` is `mount`, `config`, `holo`, `rom` or `text`, one `text` line after each boot line written with typing on. The `config` stage counts the reads of `PIPOS.CFG` and of `PIPOS.SET`, so looking for a missing `PIPOS.SET` adds to it too. The `mount` and `config` lines print after the `ev=config` summary, once the setting is known. `owed` is what the stage added before the cap, so the clicks before the jump never outnumber the sum of `owed`. A boot without a ROM keeps paying its debt after `ev=ready`. Card calls a ROM makes print no `ev=disk` line.

With typing on, the gate closes when the last boot line starts, see [The quiet second and the scroll](#the-quiet-second-and-the-scroll). At the jump to a ROM the debt drops to 8, and no new click starts. A click that still plays at the jump ends first. The 700 ms of the ROM start after that wait, right before `ev=jump` prints.

### Clicks under a ROM

The kernel keeps clicking while a ROM runs, in the ROM pace. The ROM's card and slot calls add to the debt as at boot, and a holotape's do too: the holotape runs inside the ROM's call. The cap is 8. Clicks come in groups of 1 to 4, 30 to 80 ms apart, with a pause of 300 to 900 ms more after each group. No click plays in the first 700 ms after the jump. They start right before `ev=jump` prints, after the kernel waited for a boot click that still played.

When work is owed:

| Phase | Work is owed | A click may play |
|---|---|---|
| Boot, gate open | yes, up to 40 | yes |
| Boot, gate closed: the note starts, or from the quiet second to the jump | no | no |
| The jump, while a boot click ends | yes, up to 8 | no |
| The first 700 ms after the jump | yes, up to 8 | no |
| Under the ROM | yes, up to 8 | when nothing plays and the ROM's last sound is 300 ms old |

From the jump on, every card or slot call owes clicks, whatever the gate was at the jump. A ROM that loads its files right after the jump hears their clicks once the 700 ms have passed. Work done while a ROM sound plays, or in the 300 ms after it, is owed too, and plays after them. A ROM that makes no card call gets no click with typing on: the quiet second dropped the boot's debt. With typing off the boot's debt, cut to 8, still plays after those 700 ms.

| When a click is due | What happens |
|---|---|
| Nothing plays and the ROM's last sound ended 300 ms or more ago | The click is its own play. |
| A sound the ROM started plays | The click waits. The debt holds up to 8. See the drop below. |
| A kernel click plays | The click waits a tick. |

The drop rule: the kernel drops the debt once ROM sounds have played over it for 3 s in total, after the first 700 ms, with no click played since the debt began or since the last click. The 300 ms after a sound, the first 700 ms and silence do not count, and silence does not reset the count either. So a 2.9 s sound keeps its debt, and its clicks play 300 ms after it ends. A 3.1 s sound loses it at 3 s. A tune of 2.9 s of sound and 100 ms of silence, over and over, leaves no room for a click: it loses the debt 3.11 s after it started, on the 11th tick of its second sound. Work that arrives late in a long sound stays owed for 3 s more of that sound. `tests/host/test_dsound.c` pins the four cases.

A click never mixes over a ROM's sound. An audio call of the ROM or a holotape that may start or stop a sound first stops a kernel click that plays, right after its argument checks. From that cut to the call's end no click starts. So the ROM's sound always wins: a click it cuts ends with one `op=stop`, then the ROM's own `op=` line follows. Before the cut, the call brings what it knows of the ROM's play up to date against the driver, in the same masked section. A play that ended, long ago or one tick ago, a queued sample that ended, a click that plays and the pending stop of a click just cut all mean the ROM has nothing playing. So `sample_queue` starts a new play there: it never queues behind a click and never answers `EBUSY` when nothing of the ROM's plays. `audio_status` and `audio_stop` run the same step.

The 300 ms count from the end of the ROM's last sound. The tick holds the count at zero while a sound the ROM started plays, so a 2 s tone holds clicks for 2 s plus 300 ms. A call that really starts or stops a ROM sound also restarts the count, which covers a sound shorter than a tick. A call that starts nothing does not.

| Call | Outcome | Cuts a click | Restarts the 300 ms |
|---|---|---|---|
| `tone` | `EINVAL` | no | no |
| `tone` | `EIO` | yes | no |
| `tone` | started | yes | yes |
| `sample` | `EINVAL`, or `EFAULT` on the pointer check | no | no |
| `sample` | `EFAULT` on the copy or `EIO`, nothing of the ROM's played | yes | no |
| `sample` | `EFAULT` on the copy or `EIO`, the ROM's sound stopped | yes | yes |
| `sample` | started | yes | yes |
| `sample_queue` | `EINVAL`, or `EFAULT` on the pointer check | no | no |
| `sample_queue` | `EBUSY` | no click can play then | no |
| `sample_queue` | queued behind the ROM's play | no click can play then | no |
| `sample_queue` | `EFAULT` on the copy or `EIO` while queueing | no click can play then | no |
| `sample_queue` | `EFAULT` on the copy or `EIO`, no play to queue behind | yes | no |
| `sample_queue` | started | yes | yes |
| `play_seq` | `EINVAL` or `EFAULT` | no | no |
| `play_seq` | `EIO` | yes | no |
| `play_seq` | started | yes | yes |
| `audio_stop` | the ROM's sound played and stops | yes | yes |
| `audio_stop` | nothing of the ROM's plays | no, the click plays on | no |
| `volume` | any | no | no |
| `sample_rate` | any | no | no |
| `sound_kind` | any | no | no |
| `sound_level` | any | no | no |
| `sound_store` | any | no | no |
| `audio_status` | any | no | no |

`tests/host/test_dsound.c` holds the same table. `sample_queue` runs its cut before it knows the outcome, but `EBUSY` and a queue need the ROM's own play, and no click plays then.

A question cuts no click. `sample_rate` is one too: it changes no sound that plays, only the next play that starts. So are `sound_kind`, `sound_level` and `sound_store`. The write of `sound_store` goes through the same card device as `write_save`, so it counts as card work and adds to the click debt. A ROM with a UI loop may ask `audio_status` every frame, and the click under it plays whole. `audio_status` reads a click as silence: it runs the same step against the driver first, and a click that plays counts as nothing of the ROM's. `volume` sets the level for what plays next. RobCo-Core moves the level of a play smoothly, so a click that plays reaches the new level within 20 ms.

A click may start from the tick between two ROM calls, for example between `audio_status` and a `tone`. Each call is right on its own. The `audio_status` before it said 0, which was true. A `tone`, `sample` or `play_seq` after it cuts the click and starts on an idle driver. `sample_queue` cuts it and then finds no play to queue behind, so it starts a new one. `audio_stop` finds nothing of the ROM's playing and leaves the click alone. `volume` lets it play on. A second `audio_status` still says 0.

The ROM ends the moment `umode_run()` returns, however it ends: exit, return, fault, kill, or a start that fails. Right then the kernel drops the debt and closes the gate, so no click starts while it writes the boot text back, runs the end hooks and prints `ev=rom_exit`, `ev=rom_kill` or `ev=error`. A click that plays at that moment ends by itself, at most 21 ms, and the kernel prints its records before that marker. Right before `ev=ready` the gate opens in the boot pace with nothing owed, as on a boot with no ROM after its last line. Card work after `ev=ready` still clicks. A holotape that ends under a ROM is not the ROM's end: the ROM pace goes on. A holotape the test shell runs with no ROM gets the boot pace and the same cut.

With the system sound off nothing of this exists: no click, no marker, and the audio calls behave as before.

A click starts from the tick at any moment. On the trace backend its two records, `op=pcm` and `op=pcm_end`, wait in RobCo-Core's queue of 64 until the main context polls. So the kernel polls wherever it waits or works long: after each typed character, every 100 ms of the line delay, after each card or slot call, and before each `ev=disk`, `ev=jump` and `ev=ready` marker. At the jump it waits for a click that still plays, then prints the queue. The fastest boot pace is one click per 30 ms, so 100 ms adds at most 8 records and the queue never fills.

Under a ROM the kernel polls after each card or slot call, at the start of each audio call, in `sleep_ms`, in the input calls, in `file_read` and when the ROM returns. Only a card or slot call adds to the debt, and it polls after the add. So at most 8 clicks, 17 records with the end of one that plays, wait for the next poll, far under 64. A record prints at the next of those calls. A ROM that calls none of them holds the records until it ends.

Order rules. Every audio record carries `t_ms`, the time it happened, so read times there and not from a record's place in the log. Audio records, the kernel's and the ROM's, print in the order they happened, from one queue. Every record of a click that started before the jump prints before `ev=jump`. Records of clicks under the ROM come after it, the first one 700 ms or more after the jump by `t_ms`, and before the ROM's end marker, `ev=rom_exit`, `ev=rom_kill` or `ev=error`. No click record comes between that marker and `ev=ready`. A click the ROM cuts prints `op=stop` right before the ROM's own start line. Against `ev=disk` and `ev=ready` there is no such promise: the kernel polls just before it prints them, but a click that starts or ends between that poll and the print shows up after the marker.

Two waits do not poll. A frame sent to the SPI panel after each boot line takes 128 ms at the default rate, but up to 1.23 s at the 1 MHz minimum: in theory about 37 clicks, 74 records, more than the queue holds. A panic halts with its queued records unprinted. On a board the PWM backend has no queue, and the poll returns at once.

With the system sound off, the default, the wrapper only forwards each call. No tick callback runs, and the boot prints no `ev=disk` and plays no click: the same UART bytes as before. Without a card there is no `PIPOS.CFG`, so the sound is off.

Nobody has heard the clicks on a board yet.

### The boot note

With the system sound on, a rising note starts with the second boot line. It glides from 1890 Hz to 15700 Hz and fades out, 6326 ms in all, `SOUND_NOTE_MS`. The library's voice makes it live in the sample interrupt from the spans of `sound_note_spans`, 162 rows at 37500 Hz. No sample buffer holds it.

It plays only when the text from the second line on outlasts it:

```
chars * char_delay_ms + delays * line_delay_ms >= SOUND_NOTE_MS
```

The kernel counts both from its own boot text. `chars` is the printable characters of every fixed line from the second on: 271 for the stock text. The holotape and ROM lines change from card to card, so they do not count. `delays` is the line delays after the second line starts, one per later line: 13. Typing off plays no note. At the stock 20 ms and 200 ms the text lasts 8020 ms, so the note plays. At 2 ms and no line delay it lasts 542 ms, so it does not, and the clicks play as before.

When the second line starts, after its line delay, the kernel closes the click gate, which drops what is owed. It waits for the voice to be idle, starts the note with `audio_play_voice()` and opens the gate. A due click then mixes over the note, as the disk click says. After the last boot line the kernel waits while the note still plays, polling the trace as the clicks do, and only then scrolls, jumps to a ROM or prints `ev=ready`.

On the trace backend the note is one line before the second line's text, then its overlays, then its end:

```
@RC stage=pipos ev=audio op=voice rate=37500 spans=162 len=237190 vol=80 crc=a1bf89e7 t_ms=1428
@RC stage=pipos ev=audio op=pcm_mix len=789 crc=aeac93c5 t_ms=1525
@RC stage=pipos ev=audio op=pcm_end n=41337 last=237187 t_ms=7754
```

`crc` is the CRC-32 of the spans, 4536 bytes. The note prints no marker of its own: `op=voice` is the evidence. If `audio_play_voice()` fails, the boot goes on without the note and prints nothing.

Nobody has heard the note on a board yet.

### The quiet second and the scroll

With typing on, the last boot line starts the quiet second. With the system sound on, the kernel closes the click gate as the line starts, after its line delay, and drops what is owed. It prints:

```
@RC stage=pipos ev=quiet dropped=0 t_ms=9280
```

`dropped` is the clicks owed at that moment. `t_ms` is `tick_ms()`. The audio clock starts from `tick_ms()`, so it and the trace's `t_ms` agree within one 10 ms tick. A click the last tick handed to the driver starts at the next tick, so the kernel waits for that tick before it prints `ev=quiet`. That click's `t_ms` can lie more than one tick after the marker's `t_ms`, because the kernel reads the marker's time before it waits. A click that plays then ends by itself. No click starts after `ev=quiet`. With typing off the gate never closes and nothing here happens.

After the last line the kernel first waits for the note, if it still plays. Then, if a ROM loaded, the text scrolls away. The scroll starts `line_delay_ms` after the last line ends, and with the system sound on never sooner than 1000 ms after the gate closed. So fast typing waits up to 1 s there. Every 40 ms the kernel moves the text up one line, with `console_set_cursor(0, console_rows() - 1)` and `console_putc('\n')`, until every boot line has left. With the system sound on, each line that leaves and is not blank plays the blip, `sound_blip` of `kernel/sound_table.c`, 600 bytes at 37500 Hz. A blank line has no character from `0x21` to `0x7e`. The stock text has 15 lines and 2 blank ones, so 13 blips. Then the kernel clears the console, sends one clear frame to the SPI panel and prints:

```
@RC stage=pipos ev=scroll lines=15 blips=13
```

The SPI panel gets no frame per step, only the clear. With the system sound off and typing on, the scroll runs the same, in silence, with `blips=0` and no `ev=quiet`. With the sound on, the gate stays closed through the scroll. From the jump on the ROM's work is owed again, and its clicks play 700 ms or more after the jump, see [Clicks under a ROM](#clicks-under-a-rom).

A boot with no ROM never scrolls. Its gate opens again after the last line, so card work after `ev=ready` still clicks.

The kernel keeps the boot lines. When the ROM ends, whether it calls `exit`, returns, faults or is ended by the `kill` command, the kernel writes them again on the console and the panel, at once, with no typing delay, no sound and no marker. It writes them before the ROM's end redraws the console, so that redraw is the one frame the SPI panel gets, and it holds the boot text. No blank frame comes first. A fault's line comes after them. If the ROM left the screen blanked with `power`, the redraw waits: the blank ends, the SPI panel gets one wake and then one whole frame with the boot text. A holotape's end never writes the boot text back. With typing off nothing scrolls and nothing is written back. A screen the ROM left blanked still wakes when the ROM ends. It shows the console with the boot text, then a fault's line.

The first line is fixed text, not the version of Pip-OS. `sys_info` reports the version, and `rimg.py info` on the kernel image prints it as `image_version`.

```
*************** PIP-OS(R) V7.1.0.8 ***************
COPYRIGHT 2075 ROBCO IND.
**************************************************

LOADER V1.1
EXEC VERSION 41.10
64K RAM SYSTEM
38911 BYTES FREE
NO HOLOTAPE FOUND
LOAD ROM(1): DEITRIX 3.0.3

**************************************************
PIP-OS KERNEL INITIALIZED
PIP-OS READY
**************************************************
```

The version numbers, `64K RAM SYSTEM` and `38911 BYTES FREE` are fixed presentation text. Two lines report real checks:

| Line | Rule |
|---|---|
| Holotape line | `NO HOLOTAPE FOUND` when `/PIPBOY/HOLO/` holds no file ending in `.HTP`. Otherwise `1 HOLOTAPE FOUND` or `<n> HOLOTAPES FOUND`. The count skips a name that starts with a dot, such as a Mac's `._CULVERT.HTP`, and a hidden or system file. |
| ROM line | `LOAD ROM(1): <NAME> <version>` with the name and version from the ROM's header, only after the ROM passed every check. Otherwise `ROM(1) NOT LOADED: <reason>`. |

| ROM result | Reason on screen |
|---|---|
| No card | `NO SD CARD` |
| `nofile` | `NO FILE /PIPBOY/ROM1.ROM` |
| `io` | `READ ERROR` |
| `magic` | `NOT A ROM IMAGE` |
| `version` | `UNKNOWN HEADER VERSION` |
| `size` | `FILE SIZE MISMATCH` |
| `bounds` | `DOES NOT FIT THE ROM SLOT` |
| `abi` | `WRONG ABI VERSION` |
| `crc` | `CHECKSUM MISMATCH` |

## ROM check

The kernel loads `/PIPBOY/ROM1.ROM` with RobCo-Core's stage loader into the ROM slot, `0x00400000` to `0x007FFFFF`. The loader accepts only the `ROM1` magic with ABI major 1, and runs the validation steps of [IMAGE_FORMAT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/IMAGE_FORMAT.md#validation): magic, header version, file size, slot bounds, ABI and CRC.

## Rescue start

The rescue screen gives a person a way out of a Pip-Boy that starts and cannot be used: a ROM that is missing or damaged, or a save or a stored level that makes the ROM unusable. The rules are in the spec's [Rescue start](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#rescue-start). The pure rules are in `kernel/rescue.c`, with host tests in `tests/host/test_rescue.c`.

- The trigger is the push of the list knob, held from power-on until the check of step 11c. It is GPIO 16, a native pin, so a lost expander can never open the screen, and a dead one does not stop it. The kernel reads the pin once when it starts the input, in step 7. The push counts as held when it read down then, the GPIO guard ended with the backend on, no release of the pin came since, and the pin reads down at the check. Only the pin decides: a `key dial_push` line of the script channel neither opens the screen nor counts as a release. A push let go before the check, or pressed only after power-on, does not count.
- The check waits for the GPIO guard as the first ROM always did, at most twice `INPUT_GPIO_GUARD_MS`. After the card and `PIPOS.CFG` the guard has almost always ended, so a normal boot waits no longer than before. Reading the pin changes nothing, so the dials stay on.
- On a held push, the kernel loads and checks the ROM without a line, then prints `ev=rescue why=control` and draws the screen. A ROM that fails the check opens no screen here: the boot goes on, prints its `error` and `rom` lines and opens the screen with `why=rom`.
- With no ROM, or a ROM that fails, the boot prints `error` and `rom` as before, then `rescue why=rom`, then `ready rom=0`. The screen shows the Restart row only, whatever opened it.

The screen is text, drawn by the kernel on the console and the SPI panel, at most 40 columns. A missing ROM gives:

```
PIP-OS RESCUE START
OPENED BY: ROM NOT USABLE
ROM(1): MISSING
PIPOS.CFG: READ
STORED LEVELS: NONE

> RESTART

TURN TO MOVE, PUSH TO CHOOSE
```

A held push with a good ROM gives three rows, Start first and marked. The pin of the push decides the last line. When it still reads down as the screen opens, `RELEASE THE PUSH, THEN CHOOSE` shows until a release on the pin; a key of another source does not count. When it reads up, the push was let go during the ROM check, and the first press chooses:

```
PIP-OS RESCUE START
OPENED BY: PUSH HELD AT POWER-ON
ROM(1): VALID
  HELLO 0.1.0
PIPOS.CFG: READ
STORED LEVELS: READ

> START
  START WITH DEFAULTS
  RESTART

RELEASE THE PUSH, THEN CHOOSE
```

A turn of the list knob moves the mark `>` and stops at both ends. A push of the knob chooses the marked row, once the push of the trigger was released. Only a release on the pin counts: a `key dial_push` line of the script channel does not arm the rows while the pin is held. After the release, a press from the pin or the script channel chooses.

| Row | What the kernel does |
|---|---|
| Start | Goes on with the boot from step 12. The lines after the screen are those of a normal boot. The ROM was checked before the screen, so it is not read again. |
| Start with defaults | The same, with the levels of `PIPOS.CFG` alone in force for this run, and `PIP_START_DEFAULTS` set in `sys_info`'s `start_flags`. `PIPOS.CFG` stays, since it holds the wiring. `PIPOS.SET` is not touched. |
| Restart | Prints `ev=reboot source=rescue`, then restarts the board as `power(0)` does |

- The screen never writes to the card.
- Only an event after the screen opens acts on the rows. The events queued before it are taken first: the other controls act on them as usual, but an old turn or push of the list knob moves no mark and chooses no row.
- Only the list knob acts on the rows. The power button, the flashlight, the volume wheel and the mode selector act as they do with no image: a power click turns the screen off or on, and a hold of `power_hold_ms` halts. The spec's [System controls](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#system-controls) say they work whatever runs.
- The screen is a loop of the main context that polls as the main loop does. It arms the hang rule as `kernel` and starts the hardware watchdog when it is on, as the main loop does. Each pass moves the progress stamp and the tick kicks the watchdog, so the screen can stay open for an hour and nothing restarts. Start and Start with defaults put the rule to sleep again until `ev=jump`, since a slow boot text is no hang. The hardware watchdog keeps running: the tick kicks it through the rest of the boot.
- Pip-OS only sets `PIP_START_DEFAULTS`. A ROM must read it itself at start and then read no save file. The suite's ROM, Deitrix, does not read it yet.
- No serial byte opens the screen: a rescue screen that a cable could open would be a way in.

## Running the ROM

After the boot text, the kernel runs a ROM that passed the check. It uses RobCo-Core's [`umode.h`](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/guide/api/umode.md) with the MMU on.

1. It writes the startup block, `pipos_startup_t`, at `0x017F0000`, the bottom of the ROM stack. The umode return stub goes right after it, at `0x017F0080`. The heap is not zeroed.
2. It prints `ev=jump entry=0x00400000` and enters the ROM in USR mode with IRQs on.
3. The ROM runs until it calls `exit`, returns from its entry function or faults. System calls are listed in [API.md](API.md).
4. The kernel prints how the ROM ended, then enters the main loop and prints `ev=ready rom=1`.

| Register or field | Value at entry |
|---|---|
| pc | `0x00400000` |
| sp | `0x01800000` |
| r0 | `0x017F0000`, the startup block |
| r1 to r3 | 0 |
| lr | `0x017F0080`, the return stub. Returning acts like `exit(r0)`. |
| `abi_version`, `size` | `0x00010000`, 128. `sys_info` reports the same `abi_version`. |
| `heap_base`, `heap_size` | `0x01000000`, `0x007F0000` |
| `stack_top`, `kind`, `flags`, `args` | `0x01800000`, 0, 0, empty |

The ROM can touch two regions, both read-write: its slot, `0x00400000` to `0x007FFFFF`, and its heap and stack, `0x01000000` to `0x017FFFFF`. Any other access faults.

| End | Marker | Screen |
|---|---|---|
| `exit(n)` or return `n` | `ev=rom_exit status=<s>`, where `<s>` is the low 8 bits of `n` | nothing new |
| Fault | `ev=rom_kill reason=<undef\|prefetch_abort\|data_abort> pc=0x<pc>`, plus `dfar dfsr` or `ifar ifsr` for aborts | `ROM(1) <fault> AT 0x<pc>` |
| `umode_run()` refused the task | `ev=error code=umode rc=<n>` | nothing new |
| No progress for `hang_ms` | `ev=hang what=rom ms=<n>` as the last line, then a restart | the boot screen of the next boot |

In every case the console holds the boot text again. After a scroll the kernel writes it back, see [The quiet second and the scroll](#the-quiet-second-and-the-scroll).

`pc` is the address of the faulting instruction. A privileged instruction in USR mode is an undefined instruction.

Limits:

- While the ROM runs, the kernel does its main-loop work, such as script commands and input, only inside `sleep_ms`, the input calls, `file_read` and `holo_enumerate`. A ROM that calls none of them blocks every maintenance command, `kill` included.
- A ROM that never ends never reaches the main loop, so `ev=ready` does not appear.

### The hang rule

`[watchdog] hang_ms` of `PIPOS.CFG`, 10000 ms by default, sets how long the kernel waits for progress. See [CONFIG.md](CONFIG.md#the-hang-rule). The kernel keeps one stamp, the time of the last progress. These move it:

- the entry and the return of every system call of the ROM or of a tape,
- every `pipos_poll()`, the control work inside the blocking calls,
- every pass of the main loop,
- every block call of the boot card and of the slot card, so a long load inside one call counts as progress,
- every step of at most 100 ms of a kernel wait for its own text or sound, such as a line delay,
- every line of a `tftdump` reply in test builds, which can take many seconds at 115200 baud.

The rule sleeps during the boot. It wakes at `ev=jump`, at the rescue screen, or at the main loop when no ROM runs. The tick asks it 100 times a second.

- A ROM, or the kernel in its main loop, with no progress for `hang_ms`: the kernel prints `ev=hang what=<rom|kernel> ms=<n>` and restarts the board through the watchdog, as `power(0)` does. No `ev=reboot` line comes first. The next boot starts with `ev=boot`. The line goes to the serial port only, best effort: the tick gives up on it after a fixed number of tries, so a stalled transmit cannot stop the restart. The line can then be cut short or missing.
- A tape with no progress for `hang_ms`: the tick ends it at once with `umode_request_kill()`, also when it spins with no call. The kernel prints `ev=holo_kill reason=hang pc=<pc>`, and `holo_launch` and `holo_last_status` return `-PIP_ETIMEDOUT`. The ROM goes on and gets the screen back, as after an eject. A tape that still gives no progress `hang_ms` later restarts the board with `ev=hang what=tape`.

`hang_ms = 0` turns the rule off. A ROM or a tape can then run with no call for ever.

### The hardware watchdog

`[watchdog] hardware = on` starts the chip's own watchdog, the PM watchdog, at 15999 ms. It is off by default.

- It starts once the boot ends, at the moment the hang rule wakes: at `ev=jump`, or at the main loop when no ROM runs. The boot itself is never reset by it.
- The timer tick kicks it, from the same tick callback as the hang rule. It kicks also with `hang_ms = 0`. So it restarts the device only when the tick itself stops, not when a ROM hangs with the tick alive.
- Every halt stops it before the halt screen: the `power` call and the hold of the power button. A device that waits for the release of the button is not reset 16 s later.
- A panic leaves it running. The panic masks interrupts, so the kicks stop and the device restarts about 16 s after the panic screen.
- A restart by the hang rule, by the long hold or by `power(0)` goes through `power_reboot()` as before. It masks interrupts and writes a short timeout over the running watchdog, so it still restarts at once.
- The watchdog prints no line, except when its start fails: `ev=wdog result=off timeout_ms=15999`. The kernel then goes on with no watchdog.

It is off by default because QEMU cannot run it: QEMU restarts the machine at the moment the watchdog starts and never counts. With `hardware = on` in QEMU the device boots, restarts at the end of the boot, and does it again for ever.
- On the ARM1176 boards in QEMU, `raspi0` and `raspi1ap`, a jump into kernel memory does not fault. The ROM runs the kernel code in USR mode until its first privileged instruction, which faults as `undef`. Data accesses to kernel memory do fault. QEMU 10.1 does not check execute permission on ARMv6 CPUs. Real hardware is not verified yet. The `jmpkern` test asserts this `undef` outcome on these boards.


### A long hold of the power button

The power button can restart a device that nothing else reaches. The kernel does it in two parts:

1. At `[input] power_hold_ms` it prints `ev=control what=halt` and `ev=halt`, stops the sound and draws the halt screen. The processor does not stop yet.
2. A loop of the main context then reads the controls and nothing else. No ROM, tape or sound runs, and no other control acts. Each pass first takes what waits in the input sources, then reads the button, then decides. So a release that came while the halt screen was drawn, or right before the restart time, counts. The script channel's `key`, `dial`, `switch`, `char` and `text` lines still queue events, and the loop drops them, so only a `key power` line changes anything. Every project command, such as `screen`, `panic`, `kill` or `state`, answers `err halted` and does nothing. A serial development key only queues an event the loop drops.
3. Released before `[input] power_restart_ms`, counted from the first press, the processor stops for good. Only a power cycle wakes it.
4. Still down at `power_restart_ms`, the kernel prints `ev=reboot source=hold` as its last line and restarts the board as `power(0)` does.

With `power_restart_ms = 0`, or not above `power_hold_ms`, the processor stops at once at the halt. A lost expander also stops it at once: the button cannot be read, so it never restarts. A development key `P` holds the button for good, so it always restarts. A halt by `power(1)` never waits. The hang rule is off from the halt on: a halt is no hang. The decision is `pipos_ctl_power_wait()` in `kernel/controls.c`, and one pass of the wait is `pipos_ctl_power_wait_pass()`, see `tests/test_power_hold.py` and `tests/host/test_controls.c`.

## Main loop

The main loop waits for input events with `wfi` between ticks. It prints one `ev=key` marker per event and prints queued audio trace records. Each pass first takes the events that wait, at most one full queue of 32, then runs the group polls. So a poll that acts on time does not run while an older event still waits, and a steady stream of input cannot stop the polls. The same work runs inside the blocking calls listed in [Running the ROM](#running-the-rom). Every byte on the serial console is input, control characters included.

## Maintenance commands

The kernel answers its own commands on the mini UART script channel, next to the RobCo-Core commands such as `key` and `dial`. It registers them with `input_script_set_handler()`. Each output line reaches the host with `| ` in front, and the answer ends with a status line, `ok` or `err <reason>`.

| Command | Reply |
|---|---|
| `dump` | The screen as text: an `ev=screen` line, one `\|`-prefixed line per row, an `ev=screen_end` line, then `ok` |
| `state` | One line, `ready=<0\|1> rom=<0\|1> heap_free=<bytes> files=<n> holo=<0\|1> slot=<state>`, then `ok`. `ready=1` once the main loop runs. `files` counts the open file handles of the ROM and the holotape. `holo=1` while a holotape runs. `slot` is `off`, `empty`, `settling`, `mounted` or `bad`. |
| `rtc` | One line, `rc=0 time=<ISO 8601>` with the time the RTC chip holds, or `rc=<error> time=none`, then `ok`. It reads the chip, not the software clock. `rc=-11` means no chip answered at boot. |
| `kill` | Ends the innermost running image: the holotape if one runs, else the ROM. It prints `ev=holo_kill` or `ev=rom_kill` with `reason=killed code=1`. |
| `screen` | One line, `state=<off\|on\|light>` with the screen state, then `ok`. It changes nothing. |
| `screen off`, `screen on`, `screen light` | Sets the screen state, then replies as `screen` with the state after the command. A state the screen already has changes nothing. Any other word, or more than one, gets `err bad screen state`. |
| `panic <reason>` | Takes the panic path with `<reason>` as the message. No status line follows. |

The screen has a third state, light, a white screen. In this version only the `screen` command sets it. No button does. `power` with op 2 or 3 ends it, and so does a ROM's end, which shows the console.

Test builds add `tftdump`, see [TESTING.md](TESTING.md#spi-panel), and `holo`, see [TESTING.md](TESTING.md#holotape-slot). Any other line that is not a RobCo-Core command gets `err unknown command`.

## Panic

`pipos_panic(why)` masks interrupts, prints `ev=panic msg=<why>` with spaces turned into `_`, writes `KERNEL PANIC: <why>` and `SYSTEM HALTED` on the screen and halts. A panel that `power` blanked is woken first, see [ARCHITECTURE.md](ARCHITECTURE.md#display-path). CPU exceptions print `ev=exception` through RobCo-Core and halt.

## Markers

Every marker is one line on the PL011 that starts with `@RC stage=pipos`. The format is in [BOOT_PROTOCOL.md](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/BOOT_PROTOCOL.md#serial-markers).

| Event | Keys | Meaning |
|---|---|---|
| `boot` | `midr soc base board_rev mem entry_mode` | First marker |
| `mmu` | `on` | MMU state |
| `heap` | `base size` | Kernel heap |
| `tick` | `hz` | Tick rate |
| `input` | `gpio dials serial mini script expander addr mode` | Return codes of the input backends, `0` for success. `expander` is `ok` when the control expander answered, `bus` when the I2C bus did not start, else `absent`. `mode` is the kept mode after the expander start, or `none`. |
| `expander` | `status lost` | The control expander went `lost` or `active` again. `lost` counts the losses since boot. |
| `audio_init` | `rc backend probe` | Audio backend, `pwm` or `trace` |
| `clock` | `rtc time` | `rtc=present` or `absent`. `time` in ISO form, or `unset`. |
| `card` | `rc`, then `sd`, `part` or `fs why` | `ok`, `nocard`, `nopart` or `nomount`. See [The card](#the-card). |
| `mount` | `part type lba blocks marker` | The mounted volume. `part` is the MBR slot `0` to `3`, or `whole` for a card without a table. `marker` is `1` when it holds a Pip-OS file. |
| `config` | `rc key line` or `rc path line scheme line_delay_ms volume beep char_delay_ms key_click radio sfx recordings games long_push_ms power_hold_ms volume_step power_restart_ms hang_ms hardware` | A configuration problem, or the summary. `key_click` holds the resolved `system_sound`. See [CONFIG.md](CONFIG.md). |
| `levels` | `result reason` | `PIPOS.SET` is not valid, so its levels do not apply. `result` is `bad`, `reason` is `read`, `size`, `syntax`, `key` or `value`. See [CONFIG.md](CONFIG.md#stored-levels). |
| `disk` | `at calls blocks owed`, or `rc=tickfull` | With the system sound on, what a boot stage added to the click debt. `tickfull`: no tick slot was free, so no click plays. See [The disk click](#the-disk-click). |
| `sound` | `rc` | The rest ramp of the system sound failed with this library error. The boot goes on as with the system sound off. See [The system sound](#the-system-sound). |
| `syscalls` | `served` | The calls the kernel serves: a 128-bit hex number, bit n set for call n |
| `holo` | `count` | `.HTP` files in `/PIPBOY/HOLO/`, without dot names and hidden or system files |
| `load` | `path size crc addr name` | The ROM passed every check |
| `error` | `code path` | The ROM failed. `code` is a `rimg` error name. |
| `rom` | `rc name version size crc` | ROM result. `rc` is `ok` or a `rimg` error name. `name` and `version` are `-` on failure. A ROM sealed for ABI major 1 gives `rc=abi`. |
| `rng` | `rc us wait_us` | The generator check before any image runs. See [The generator check](#the-generator-check). |
| `gfx` | `bb size user heap_end` | The back buffer. `user=0` when no image can reach it. |
| `display` | `backend tft rc hz asked bad` | The SPI panel at boot, `backend = tft` or `both` only. See [The display backend](#the-display-backend). |
| `display_error` | `op rc` | The first panel call that failed after boot. `op` is `present`, `blank` or `wake`. |
| `tft_send` | `why x y w h bytes crc` | Test builds only, one per send to the panel. See [TESTING.md](TESTING.md#spi-panel). |
| `audio` | `op hz vol t_ms`, or `op rate len vol crc t_ms` and `op n last t_ms` for a sample | One sound change, trace backend only. Printed by RobCo-Core. See [API.md](API.md#audio). |
| `audio_drop` | `n` | Trace records the audio driver dropped. Printed by RobCo-Core. |
| `quiet` | `dropped t_ms` | With the system sound and typing on, the last boot line starts and the click gate closes. See [The quiet second and the scroll](#the-quiet-second-and-the-scroll). |
| `scroll` | `lines blips` | With typing on and a ROM, the boot text scrolled away |
| `jump` | `entry` | The kernel enters the ROM |
| `rom_exit` | `status` | The ROM called `exit` or returned. `status` is 0 to 255. |
| `rom_kill` | `reason pc` and `dfar dfsr` or `ifar ifsr`, or `reason=killed code pc` | The ROM faulted, or the `kill` command ended it |
| `holo_start` | `name` | The kernel enters a holotape |
| `holo_exit` | `status` | The holotape called `exit` or returned. `status` is 0 to 255. |
| `holo_kill` | As `rom_kill`, or `reason=eject pc`, `reason=mode pc` or `reason=hang pc` | The holotape faulted, the `kill` command ended it, its slot card left, the mode selector ended it, or the hang rule ended it. For `eject` and `mode`, `pc` is the tape's program counter at the system call where Pip-OS ended it, for `hang` where the tick found it, as `0x` and 8 hex digits like a fault's. Not shown on the screen. |
| `holo_error` | `code name` | The holotape failed to load. `code` is a `rimg` error name. |
| `holo_slot` | `backend rc` | `[holotape] slot = on` only: the slot backend at boot. `backend` is `holo`, or `ram` in a test build. |
| `holo_slot` | `state bits` | One slot change: the new state and the `PIP_HOLO_EV_*` bits it set. `bits` can hold 8 beside 1 or 4: the report of a card that was in at boot. |
| `holo_mount` | `rc` | The slot card's volume did not mount. `rc` is an `fs_strerror()` name. |
| `holo_slot_error` | `rc` | A slot card read failed in `holo_enumerate`. `rc` is an `fs_strerror()` name. |
| `holo_attach_start` | `t_ms` | Test builds only: a stepped attach began, at `tick_ms()`. |
| `holo_attach` | `rc ms polls steps t0_ms t1_ms pcm0 pos0 pcm1 pos1` | Test builds only, one per attach, at its result. `polls` counts the work passes after the start's pass and `steps` the step calls. `t0_ms` and `t1_ms` are `tick_ms()` at its start and end, within one tick of the audio trace's `t_ms`. `pcm0` and `pcm1` are `audio_busy()` at its start and end. `pos0` and `pos1` are the samples the current PCM play has output then. See [TESTING.md](TESTING.md#holotape-slot). |
| `reboot` | `source` | `power(0)`, right before the watchdog reset, with no `source`. `source=hold` when the power button is still down at `[input] power_restart_ms`: it follows `halt` and is the last line. `source=rescue` for the Restart row of the rescue screen. |
| `rescue` | `why` | The rescue screen opens. `why=control` when the push of the list knob was held at power-on, `why=rom` when the ROM is missing or damaged. See [Rescue start](#rescue-start). |
| `hang` | `what ms` | The hang rule restarts the board. `what` is `rom`, `kernel` or `tape`, `ms` the time since the last progress. The last line before the reset. See [The hang rule](#the-hang-rule). |
| `halt` | none | `power(1)`, right before the halt. After a power hold, at the halt screen. See [A long hold of the power button](#a-long-hold-of-the-power-button). |
| `error` | `code=umode rc` | `umode_run()` refused the ROM or holotape task |
| `ready` | `rom` | The kernel is in its main loop, or with `rom=0` on the rescue screen. `rom=1` when the ROM passed the check. |
| `key` | `type src code value` | One input event, also while an image runs. `type` is `key`, `dial`, `switch` or `char`. A `switch` event has the switch index as `code` and its position as `value`. An image never gets it as it is: switch 0 sets the kept mode, and a new mode reaches the image as `PIP_EV_MODE`. `src` is `gpio`, `gpiox`, `serial` or `script`. |
| `control` | `what=mode value` | The kept mode changed. `value` is the new position, 0 to 4. |
| `control` | `what=master value` | The volume wheel moved the master, with or without an image. `value` is the master after it, 0 to 100, also at a limit. |
| `control` | `what=screen value` | A flashlight press or a power click changed the screen state, with or without an image. `value` is the new state: `off`, `on` or `light`. |
| `control` | `what=halt` | The power button was down for `[input] power_hold_ms`. `ev=halt` follows, and `reboot source=hold` may follow it. |
| `screen`, `screen_end` | `cols rows cx cy scheme` | Screen dump |
| `panic` | `msg` | Fatal kernel error |
| `exception` | `type pc lr spsr ...` | A CPU exception in the kernel. Printed by RobCo-Core. |

A boot without a card:

```
@RC stage=pipos ev=card rc=nocard sd=-13
@RC stage=pipos ev=config rc=nocard path=/PIPBOY/PIPOS.CFG line=0 scheme=green line_delay_ms=0 volume=100 beep=1 char_delay_ms=0 key_click=0 radio=30 sfx=100 recordings=80 games=50 long_push_ms=600 power_hold_ms=3000 volume_step=5 power_restart_ms=10000 hang_ms=10000 hardware=off
@RC stage=pipos ev=holo count=0
@RC stage=pipos ev=error code=io path=/PIPBOY/ROM1.ROM
@RC stage=pipos ev=rom rc=io name=- version=- size=0 crc=0x00000000
@RC stage=pipos ev=rng rc=0 us=29959 wait_us=175
@RC stage=pipos ev=rescue why=rom
@RC stage=pipos ev=ready rom=0
```

## Memory map

The kernel follows the Pip-Boy chain map of RobCo-Core's [MEMORY_MAP.md](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/MEMORY_MAP.md#pip-boy-chain).

| Range | Owner | Use today |
|---|---|---|
| `0x00000000`-`0x00007FFF` | Firmware | ATAGS and firmware data |
| `0x00008000`-`0x003FFFFF` | Pip-OS | Kernel image, stacks, MMU table and heap. The link fails if the image and stacks pass `0x00400000`. |
| `0x00400000`-`0x007FFFFF` | ROM slot | `ROM1.ROM` after a successful check. The ROM can write it. |
| `0x00800000`-`0x00BFFFFF` | Holotape slot | The running holotape, loaded by `holo_launch`. It can write it. |
| `0x00C00000`-`0x00FFFFFF` | Pip-OS | Kernel-only. The 320x240 back buffer at `0x00C00000`, the panel's last frame at `0x00C80000`, the panel console frame at `0x00D00000`. Test builds keep the panel transcript from `0x00D80000` to the end. |
| `0x01000000`-`0x017FFFFF` | ROM | ROM heap and stack. The startup block and the return stub sit at `0x017F0000`. |
| `0x01800000`-`0x01FFFFFF` | Holotape | Holotape heap and stack. Its startup block and return stub sit at `0x01FF0000`. |

The framebuffer lives in GPU memory, mapped non-cacheable.

## Lore numbers

`64K RAM SYSTEM` and `38911 BYTES FREE` come from the games. They are presentation only, and no code uses them.
