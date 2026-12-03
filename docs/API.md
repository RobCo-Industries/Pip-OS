# System call reference

A running image calls the kernel with `svc #0`. The call number goes in r7, the arguments in r0 to r3, and the result comes back in r0. A negative result is `-PIP_E*`. The kernel keeps every register except r0. The contract is RobCo-Core's [PIPOS_ABI.md](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md). This page lists what Pip-OS does on top of it.

[`sdk/include/pipos/abi.h`](../sdk/include/pipos/abi.h) holds the call numbers, the error codes, the structs and every limit. [`sdk/include/pipos/syscall.h`](../sdk/include/pipos/syscall.h) declares a `pip_<name>()` wrapper for every call, plus a raw `pip_syscall()`. They live in `libpip.a`. See [ROM_DEVELOPMENT.md](ROM_DEVELOPMENT.md).

Pip-OS implements ABI 1.0, `PIP_ABI_VERSION` `0x00010000`. The SDK seals images with it. The loader checks only the major version, so an image of another major is refused at load. Such an image meets the boot line `ROM(1) NOT LOADED: WRONG ABI VERSION`, or `-PIP_ENOEXEC` from `holo_launch` for a holotape, and never runs. An image built with an earlier tree of this repository says major 2: build it again with this SDK. The kernel serves all 58 calls of the spec's table. A number outside the table returns `-PIP_ENOSYS` (-38). The boot prints the served numbers in the `ev=syscalls` marker.

| Error | Value |
|---|---|
| `-PIP_EPERM` | -1 |
| `-PIP_ENOENT` | -2 |
| `-PIP_EIO` | -5 |
| `-PIP_EBADF` | -9 |
| `-PIP_ENOMEM` | -12 |
| `-PIP_EFAULT` | -14 |
| `-PIP_EBUSY` | -16 |
| `-PIP_EINVAL` | -22 |
| `-PIP_ENOSPC` | -28 |
| `-PIP_ERANGE` | -34 |
| `-PIP_ENOSYS` | -38 |
| `-PIP_ENOEXEC` | -40 |
| `-PIP_ENODEV` | -41 |
| `-PIP_ETIMEDOUT` | -42 |
| `-PIP_ECANCELED` | -43: the mode selector ended the holotape |

The tables below drop the `-PIP_` prefix in the error column.

## Pointer checks

The kernel checks every pointer against the caller's regions before it reads or writes. A bad pointer returns `-PIP_EFAULT` and the kernel writes nothing. The regions are in the spec's [Sandbox](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#sandbox) section.

| Case | Result |
|---|---|
| An out struct or buffer not entirely inside the caller's slot or its heap and stack region | `-PIP_EFAULT` |
| A string that reaches a byte outside the regions before its NUL | `-PIP_EFAULT` |
| A string with no NUL within its limit, all inside the regions | `-PIP_EINVAL` |

A holotape's input pointers may also point into the ROM slot. Its output pointers must point into its own slot or heap.

## System

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x42` | `ticks_ms` | none | Milliseconds since the tick started at boot, masked to 31 bits | none |
| `0x43` | `sleep_ms` | `uint32 ms` | 0 | `ERANGE` for `ms` above `0x7FFFFFFF`, at once |
| `0x44` | `exit` | `int32 status` | Does not return | none |
| `0x45` | `sys_info` | `pip_sys_info_t *out` | 0 | `EFAULT` |
| `0x46` | `mem_info` | `pip_mem_info_t *out` | 0 | `EFAULT` |
| `0x48` | `log` | `const char *text` | 0 | `EFAULT`, `EINVAL` with no NUL in the first 256 bytes |
| `0x49` | `rand` | none | 0 to 2^31 - 1 from the hardware generator. Waits at most 10 ms for a word. | `EIO` when no word came in 10 ms or the board has no generator. A later call may work. |

The rules are in the spec's [System information](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#system-information) section.

- `ticks_ms` moves in steps of 10 ms, the 100 Hz tick.
- `sleep_ms` waits on the 1 MHz system timer, so it never ends early. The tick wakes it, so it can run up to 10 ms long. IRQs stay on, and the kernel runs its main-loop work while it waits.
- The exit status is the low 8 bits of `status`. `exit` prints it as `ev=rom_exit status=<0 to 255>` for the ROM. For a holotape, `holo_launch` returns it.
- `sys_info` writes `size` 32, `abi_version` `0x00010000`, `pipos_version` `(major << 16) | (minor << 8) | patch`, the firmware `board_rev`, `soc` as `0x2835`, `0x2836` or `0x2837`, `mem_size` in bytes, `hw_flags` and `start_flags`.
- `hw_flags` sits at offset `0x18`. Bit 0, `PIP_HW_RTC`, is set when a clock chip answered at boot. Bit 2, `PIP_HW_AUDIO`, is set when the audio driver started at boot, so the sound calls can play. When the PWM output fails at boot and the trace backend takes over, the bit is set too. Bit 3, `PIP_HW_TAPE`, is set when `PIPOS.CFG` sets `[holotape] slot = on` and the slot backend started at boot. Bit 4, `PIP_HW_AUDIO_MID`, is set when `PIPOS.CFG` sets `[audio] system_sound = yes` and the rest ramp reached its end at boot. It tells an image that the output rests at its midpoint, so a sample that starts and ends at 128 plays with no thump and a tone is a square centred on that level. It is clear with the sound off, after a failed ramp, and whenever `PIP_HW_AUDIO` is clear. It never changes while an image runs. See the spec's [Rest level](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#rest-level) section. Bit 1 and bits 6 to 31 are 0. Bit 5, `PIP_HW_CONTROLS`, is set when the control expander answered at boot. It stays set when the chip is lost later.
- `start_flags` sits at offset `0x1C`. It was the reserved word. Bit 0, `PIP_START_DEFAULTS`, is set only when the user chose "Start with defaults" on the rescue screen, see [BOOT.md](BOOT.md#rescue-start). Every other run reads 0. Bits 1 to 31 are 0. Pip-OS only sets the bit: a ROM must read it itself, at start, and then read no save file. The suite's ROM does not read it yet.
- What a ROM can tell its user: a set time lasts past power-off only when `PIP_HW_RTC` is set, the time lies in 946684800 to 4102444799, and `set_time` returns 0. With the bit clear the time is lost at power-off. The full rule is in the spec's [System information](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#system-information) section.
- `mem_info` reports the caller's own region. For the ROM: `heap_base` `0x01000000`, `heap_size` `0x007F0000`, `stack_top` `0x01800000`, `stack_size` `0x00010000`. For a holotape: `0x01800000`, `0x007F0000`, `0x02000000`, `0x00010000`.
- `log` prints on the PL011 with no newline added. Printable ASCII, `\n` and `\t` print as they are, every other byte as `?`.

## Graphics

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x01` | `draw_line` | `int32 x0, y0, x1, y1` | 0 | none |
| `0x02` | `draw_point` | `int32 x, y`, `uint32 color` | 0 | none |
| `0x03` | `draw_text` | `int32 x, y`, `const char *text`, `uint32 scale` | Width in pixels, 8 x `scale` per byte | `EINVAL` for `scale` outside 1 to 8 or more than 255 bytes, `EFAULT` |
| `0x04` | `clear` | `uint32 color` | 0 | none |
| `0x05` | `gfx_info` | `pip_gfx_info_t *out` | 0 | `EFAULT` |
| `0x06` | `rect` | `int32 x, y`, `uint32 wh`, `uint32 fill` | 0 | `EINVAL` for `fill` above 1 |
| `0x07` | `polyline` | `const int16 *xy`, `uint32 count`, `uint32 closed` | 0 | `EINVAL` for `count` outside 2 to 256 or `closed` above 1, `EFAULT` |
| `0x08` | `arc` | `const pip_arc_t *a` | 0 | `EINVAL` for `radius` outside 1 to 512, `start_deg` above 359, `end_deg` above 360 or `fill` above 1, `EFAULT` |
| `0x09` | `blit_1bpp` | `const pip_blit_t *b` | 0 | `EINVAL` for `w` outside 1 to 320, `h` outside 1 to 240, `stride` below one row or `flags` not 0, `EFAULT` |
| `0x0A` | `blit_rgb` | `const pip_blit_t *b` | 0 | As `blit_1bpp` |
| `0x0B` | `set_clip` | `int32 x, y`, `uint32 wh` | 0 | `EINVAL` when `wh` is not 0 but `w` or `h` is 0 |
| `0x0C` | `set_color` | `uint32 fg, bg` | 0 | none |
| `0x0D` | `text_metrics` | `const char *text`, `uint32 scale` | `(width << 16) \| height` | As `draw_text` |
| `0x0E` | `present` | none | 0 | `ENODEV` with no framebuffer, or one smaller than 320x240. `EIO` when the panel refused the frame. |
| `0x0F` | `set_font` | `uint32 font_id` | 0 | `EINVAL` for any font but 0 |

The drawing rules, the pixel rules of lines, rectangles, arcs and text, and the check order are in the spec's [Display](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#display) section.

- `gfx_info` reports `backend` 1, `PIP_GFX_BACKEND_SPI`, while the panel takes frames, else 0, HDMI. The ABI has no value for both, so `backend = both` reports 1. It reports `fg_default` as the normal text colour of the `PIPOS.CFG` scheme. Green is `0x33E066`.
- Text uses one font, `PIP_FONT_SYSTEM`, font 0. Its cell is `PIP_FONT_W` by `PIP_FONT_H`, 8 by 16 pixels, times `scale`. A 320-pixel line holds 40 cells at scale 1, and the screen holds 15 rows.
- The back buffer is 320x240 words at `0x00C00000`, in kernel-only memory. The boot prints `ev=gfx bb=0x00c00000 size=307200 user=0 heap_end=...` and panics if an image could reach that memory or the kernel heap overlaps it.
- `present` scales the back buffer by 2 onto the 640x480 framebuffer and centres it on black. Each `present` takes about 1.4 ms in QEMU.
- When the ROM starts, the back buffer is cleared to black and the drawing state is reset. The boot screen stays until the ROM's first `present`.
- When the ROM ends, by exit, return or fault, the console redraws the whole boot screen and the kernel prints its exit or fault line below it. This shows only when the screen is on. The screen state stays as the ROM left it, see [Screen states](#screen-states).
- A holotape gets a fresh drawing state when it starts. The ROM's state comes back when the holotape ends.
- With the SPI panel, `present` sends the smallest rectangle that changed since the last frame sent. A full frame is 153611 bytes: about 128 ms at 9.62 MHz, the rate set for the default 10 MHz. A 40-character line of text, 320x16 pixels, is 10251 bytes, about 8.5 ms. An unchanged frame sends nothing. The call returns when the bytes are out, so it blocks the ROM that long. Sound keeps playing: it runs from a timer interrupt. A ROM that streams with `sample_queue` must queue chunks that last longer than one `present`. See [ARCHITECTURE.md](ARCHITECTURE.md#display-path).

## Input

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x10` | `read_buttons` | none | Bit 0, `PIP_BTN_PUSH`, while the list push is down | none |
| `0x11` | `read_dial` | `uint32 dial`, `PIP_DIAL_LIST`, `PIP_DIAL_SUB` or `PIP_DIAL_TUNE` | That dial's position in degrees, 0 to 359 | `EINVAL` for a dial above 2 |
| `0x12` | `poll_event` | `pip_event_t *out` | 1 with the oldest event in `*out`, 0 when the queue is empty | `EFAULT` |
| `0x13` | `wait_event` | `pip_event_t *out`, `uint32 timeout_ms` | 1 with the oldest event in `*out` | `ETIMEDOUT`, `ERANGE` for a timeout above `0x7FFFFFFF` other than `PIP_WAIT_FOREVER`, `EFAULT` |
| `0x14` | `read_mode` | none | The kept position of the mode selector, 0 to 4. With the selector on the control expander, the ROM's first `read_mode` gives the position at power-on, and no image gets an event for it. | `ENODEV` while no position was set since boot |

Pip-OS implements the input of the ABI. What works: the list push with its press, release, click and long push, timed by the kernel; the list knob, the submenu wheel and the tuner, each with its events and its position; the kept mode with `read_mode` and `PIP_EV_MODE`, from the mode selector on the control expander or from the development keys; the volume wheel, which moves the master and sends `PIP_EV_SYSTEM`; the flashlight button and the power button on the control expander, the script channel and the serial console, see [System controls](#system-controls); and the development keys of the serial console and the script channel, see [TESTING.md](TESTING.md#development-keys); and the end of a holotape by the mode selector, see [The mode selector and holotapes](#the-mode-selector-and-holotapes). That is every row of the spec's input and system control tables. No part of the input is missing. None of it has run on a real board.

The list knob, its push, the submenu wheel and the tuner have pins, see [HARDWARE.md](HARDWARE.md#pins). They also come from the serial console and the script channel. A push held since power-on is down in `read_buttons` at the ROM's start and sends the ROM nothing: before its first ROM the kernel waits for the end of the GPIO backend's 100 ms stuck-line guard, at most 200 ms, so the boot can reach the ROM up to 100 ms later.

The queue, the event layout and the time stamps are in the spec's [Input](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#input) section.

| Input | Event |
|---|---|
| The list push | `PIP_EV_BUTTON`, `code` 0, `PIP_BTN_PUSH`: press, then release and click, or press, long push and release |
| One turn of a knob | `PIP_EV_DIAL`, `code` the dial, 0 to 2, the signed detent count |
| A new position of the mode selector | `PIP_EV_MODE`, `code` 0, `value` the position, 0 to 4 |
| One holotape slot change | `PIP_EV_TAPE`, `code` 0, `value` the `PIP_HOLO_EV_*` bits of that change, `PIP_HOLO_EV_AT_BOOT` included. The ROM's queue only. |
| The volume wheel | `PIP_EV_SYSTEM`, `code` `PIP_SYSEV_MASTER`, `value` the master after the turn, 0 to 100. See [The volume wheel](#the-volume-wheel). |
| A flashlight press or a power click | `PIP_EV_SYSTEM`, `code` `PIP_SYSEV_SCREEN`, `value` the new screen state. See [System controls](#system-controls). |
| F1 to F4, characters | Nothing. Only the kernel sees them. |

- Events come from the GPIO encoders and push, the serial console and the script channel alike.
- Each event carries a stamp in ms on the clock of `ticks_ms`: the time the library got its input. A click has the stamp of its release. A long push has the stamp of the poll that found it. Stamps never go backwards.
- Every input call and the wait in `sleep_ms` take new input first. `wait_event` runs the kernel's main-loop work while it blocks, so script commands still answer.
- RobCo-Core keeps a 32-event queue in front of the image's queue. It fills while the kernel does not poll, or when one script line brings many events at once. Pip-OS sets it to drop its oldest event too, so when more than 32 events arrive between two polls, the image gets the newest 32 in order. Characters and kernel-only keys count toward the 32.
- When that queue drops a release of the push or a switch event, the kernel reads the library's state once no event waits there. A push that is up there ends with a release, never a long push, since the release time is lost. It sends no click either, as the spec says for a lost release. A lost release of the power button ends its press the same way, with no click and no halt. When that queue drops a press of the push and the push stays down there, the kernel takes a press when it notices, stamped then. From there it is a press like any other: a long push after the hold time from that stamp, or a click at an earlier release. A push already down at an image start or end stays the image before's, with its press dropped or not. A new library switch position sets the mode with one `PIP_EV_MODE`, as if its event had come. A position set by a development key stays until the library's own position changes. While the library shows the push up, the kernel sends no long push by time: the release still waits in the queue with its own stamp, or was dropped.
- A development key reaches the kernel only as an event in that queue, and the library keeps no state for it. So a dropped development key is lost: its turn moves no dial position and its mode key sets no mode. The real dials, the real push and the real switch do not have this limit, since the library keeps their totals, the held push and the position.
- At image start the kernel reads every byte that waits in the UARTs and keeps those events. Bytes that reach a UART later belong to the image, even if the host sent them earlier. The mini UART holds 8 bytes and the console UART 16. QEMU keeps the rest until the kernel reads.
- No button repeats.
- A push that is down at an image start or end sends nothing more, as the spec says. `read_buttons` still shows it until the release.
- An image end treats waiting input the way an image start does. Input that waits in RobCo-Core or in the UARTs when an image ends happened before the hand-back: the kernel takes it with no image running, so the image that runs on, the ROM after a holotape, gets none of it. A push down at that point, its press taken then or read from the library's state, sends nothing more to the ROM. A holotape slot change found then still reaches the ROM.
- `read_buttons` shows the push while any source holds it. A release clears only what its own source pressed.
- A press of the push has one owner, the source that started it: the GPIO pin, the serial console or the script channel. Only its owner ends it. While the push is down, a press from any source does nothing, and a release from another source does nothing too. So a serial Enter or a `key dial_push 0` while the pin holds the push sends no click, and the long push still comes after the hold time. A press that the kernel read from the library's state has no known source: the first release from any source ends it. A push that is dead after an image start or end keeps its owner and goes up at its owner's release.
- The development key for a long push holds the push until its long push, then releases it. Events from the sources do not end that hold, and a release during it sends no click.
- The development keys for a tap and for a long push do nothing while the push is down, from any source, also when it is dead after an image start or end. So a tap never ends a held push and never sends a click for it.
- Each dial starts at 0 at boot. Its position counts the turns of the development keys too.
- The kernel keeps the mode across image starts and ends. At an image start it reads the switch position from the library the same way, so a switch event that the start dropped still sets the mode. It prints `ev=control what=mode value=<position>` for each new mode.
- The kernel prints an `ev=key` marker for every input event, also while an image runs.


### The volume wheel

Pip-OS turns the volume wheel into the master itself, as the spec's [The volume wheel](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#the-volume-wheel) says. No image reads the wheel.

- On each pass of its input poll that leaves RobCo-Core's queue empty, the kernel looks at the wheel's net count since the last look. A pass that leaves events waiting skips the look, so an older event keeps its time, and the next look takes the turn. The count is RobCo-Core's total of dial 3, from the pins and from `dial 3 <n>`, plus the turns of the console keys `-` and `=`. For a net count other than 0 it moves the master by the count times `[input] volume_step`, keeps it in 0 to 100, gives a sound that plays its gain again and prints `ev=control what=master value=<n>`.
- While an image runs, that image gets one `PIP_EV_SYSTEM` event with `PIP_SYSEV_MASTER` and the master after the change, also at a limit. A ROM and a holotape get it alike.
- With no image the master moves and no event goes out. A turn that waits when an image starts or ends moves the master in that pass and sends no event. A ROM reads the master after `holo_launch` returns.
- The library's total holds the turns whose events wait or were dropped, so a full queue never loses a turn on the pins or by `dial 3`. A `-` or `=` that the library's queue drops is lost, as every development key is.
- The wheel never changes a holotape's trim or one of the four levels, and never writes the card. `volume`, `sound_level` and `sound_store` still send no event.

### System controls

Pip-OS handles the flashlight button and the power button itself, as the spec's [System controls](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#system-controls) says, the same with a ROM, a holotape or no image. Both buttons come from the control expander, from the script channel, `key light` and `key power`, and from the serial console, `l`, `p` and `P`. A press has one owner: a `key power` line or a `p` does not end a press the expander holds. When the expander goes lost, a press it held ends with no click and no halt.

| Button | What Pip-OS does | What the running image gets |
|---|---|---|
| Flashlight, at each press | Changes the screen state: to on from the light, to the light from on and off. Prints `ev=control what=screen value=<state>`. | `PIP_EV_SYSTEM`, `PIP_SYSEV_SCREEN`, the new state |
| Flashlight, held or released | Nothing | Nothing |
| Power, released before `[input] power_hold_ms` | A click at the release: to on from off, to off from on and the light. Prints `ev=control what=screen value=<state>`. | `PIP_EV_SYSTEM`, `PIP_SYSEV_SCREEN`, the new state |
| Power, down for `[input] power_hold_ms` | Prints `ev=control what=halt`, then halts as `power` with op 1 does | Nothing |

| Question | Flashlight | Power button |
|---|---|---|
| Source and owner | No owner and no held state. Every press toggles the light, from any source. | One owner per press: the source that pressed it, the key `P`, or the repair. Only the owner ends it. |
| The push | Neither button touches the push, `read_buttons` or `PIP_EV_BUTTON`. | The same |
| A development key | `l` is a press. | `p` is a click at once and does nothing while the button is down. `P` holds the button until the halt, or is a click at once with a hold time of 0. |
| The stamp | The stamp of the press | The click has the stamp of the release. The halt check looks at the time without moving the stamps. |
| An image start or end, a key that waits | Taken with no image running: the screen changes, the marker prints, no event goes out. | The same for a click. A hold that completes then halts. |
| An image start or end, a button that is down | Nothing to keep | The press goes on. Its click goes to the image that runs at the release. |
| A lost event | A press that the library's queue dropped is missed. | A lost release ends the press with no click and no halt. A lost press starts when the kernel notices, and its hold counts from there. |
| A development key that the library's queue drops | Lost | Lost |
| The boot text | A key sent then acts at the ROM's start, or in the main loop with no ROM, and sends no event. | The same |

The spec is silent on two points, and Pip-OS takes these rules:

- The flashlight keeps no held state and no owner. A press from a second source while the first still holds the key toggles the light again. A press that the library's queue dropped is missed.
- A release of the power button that the library's queue dropped ends the press with no click and no halt, as a lost release of the push sends no click.
- The library says that the button is down, not which source holds it. When two sources hold the power button and the queue drops the owner's release, the first press stays and its hold time goes on. A board has one power button, so this takes a development key.

A power button that is up in the library never halts by time: its release waits in the queue or was dropped. `power` and the `screen` command still send no event.

## Audio

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x20` | `tone` | `uint32 freq_hz, duration_ms` | 0 | `EINVAL` for `freq_hz` outside 20 to 20000 or `duration_ms` outside 1 to 60000, `EIO` |
| `0x21` | `sample` | `const uint8 *data`, `uint32 length`, played at the rate of `sample_rate` | 0 | `EINVAL` for `length` outside 1 to 65536, `EFAULT`, `EIO` |
| `0x22` | `audio_stop` | none | 0, also when nothing plays | none |
| `0x23` | `volume` | `uint32 level`. A ROM sets the master, a holotape its own trim. | The previous master or trim | `EINVAL` for `level` above 100 |
| `0x24` | `audio_status` | none | 1 while a sound the image started plays or a queued sample waits, else 0 | none |
| `0x25` | `play_seq` | `const pip_note_t *notes`, `uint32 count` | 0 | `EINVAL` for `count` outside 1 to 256 or any bad note, `EFAULT`, `EIO` |
| `0x26` | `sample_queue` | `const uint8 *data`, `uint32 length` | 0 | `EINVAL` for `length` outside 1 to 65536, `EFAULT`, `EBUSY` when a sample already waits, `EIO` |
| `0x27` | `sample_rate` | `uint32 hz`, 8000 or 37500 | The previous rate | `EINVAL` for any other value |
| `0x28` | `sound_kind` | `uint32 kind`, a `PIP_SND_*` value, 0 to 3 | The previous kind | `EINVAL` for a kind above 3, `EPERM` for radio or sfx from a holotape |
| `0x29` | `sound_level` | `uint32 which`, a kind or `PIP_LEVEL_MASTER`. `uint32 level`, 0 to 100, or `PIP_LEVEL_ASK` to read. | The previous level | `EINVAL` for a `which` above 4 or a bad level, `EPERM` when a holotape sets a level |
| `0x2A` | `sound_store` | none | 0 | `EPERM` for a holotape, `ENOSPC` for a full card, `EIO` for any other card error |

`EIO` means the audio driver refused the sound. The rules are in the spec's [Audio](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#audio) section.

- The level starts at the `volume` key of `PIPOS.CFG`, 100 without one. See [CONFIG.md](CONFIG.md). It is a percentage of the square wave's duty cycle for tones. For a sample it scales each byte around 128.
- With `[audio] system_sound` on, the pin rests at the midpoint, so a ROM's tones are squares centred on it. Their height follows the volume: 127 steps each side at 100, set by `ROBCO_AUDIO_TONE_PEAK` in `kernel/robco_config.h`. A volume change reaches a tone that plays within 20 ms, with no step. With the setting off, tones are the pulse as before.
- A ROM that wants its own level sets it and restores the old one before it exits.
- `sample` stops the current sound before it copies the data. An argument error returns before that, so the current sound plays on.
- When several errors apply, a call returns the first in this order: a number out of its limits, a call or value this caller may not use with `EPERM`, a bad pointer, a bad note, a waiting sample for `sample_queue`, the driver's `EIO`, then a storage error for `sound_store`. So a holotape's `sound_level(5, 50)` returns `EINVAL`.
- `sample_queue` checks the length, then the pointer, then whether a sample waits. When a sample plays, it copies the data and queues it behind, with no gap. When none plays, it acts as `sample`. [ROM_DEVELOPMENT.md](ROM_DEVELOPMENT.md#playing-long-audio) has a streaming loop.
- `tone`, `sample`, `play_seq` and `audio_stop` drop the waiting sample with the one that plays. Image start and end stop both.
- With `[audio] system_sound` on, the kernel may play a short disk click between the ROM's sounds, owed by the ROM's card and slot calls. See [BOOT.md](BOOT.md#clicks-under-a-rom). A ROM's sound always wins: a call that starts or stops a sound first stops a click that plays, and `sample_queue` never queues behind one. `audio_status` and `volume` cut no click. `audio_status` reads a click as silence: it returns 0 while only a click plays. `volume` sets the level for what plays next, and a click that plays moves to the new level within 20 ms, so it may change level midway. Nothing a ROM can observe shows a click. Each click prints its own `op=pcm len=789` record on the trace backend. A ROM cannot switch the clicks off in this version. The owner turns them off with `system_sound = no` in `PIPOS.CFG`, the default.
- `sample_rate` sets the rate of `sample` and `sample_queue`: 8000 or 37500 Hz. It returns the rate before. Any other value returns `-PIP_EINVAL` and changes nothing. A valid value never fails, whatever plays, and also with `PIP_HW_AUDIO` clear. It starts, stops and drops nothing, and cuts no click, like `volume`. See [Sample rate](#sample-rate).
- `sound_kind`, `sound_level` and `sound_store`: like `sample_rate` they start, stop and drop nothing, cut no click and answer the same with `PIP_HW_AUDIO` clear. See [Sound kinds and levels](#sound-kinds-and-levels).
- On PWM the sound goes out on the audio pins in [HARDWARE.md](HARDWARE.md). Samples are not tried on real hardware yet.

### Sample rate

A play takes the rate in force when it starts and keeps it to its end. A call to `sample_rate` never changes a sound that plays.

| Call | Rate it plays at |
|---|---|
| `sample` | The rate in force at the call |
| `sample_queue` behind a play | The rate of the play it joins, whatever the rate in force |
| `sample_queue` with no sample playing | The rate in force at the call: it starts a new play |
| `tone`, `play_seq` | Not affected |

So a ROM may set the rate, call `sample`, and set the old rate back at once. A ROM that streams with `sample_queue` keeps its rate set until the stream ends: a late chunk starts a new play at the rate in force.

The rate belongs to the image. Every image starts at 8000 Hz, a ROM and a holotape alike. A holotape's rate ends with it: when it ends, the ROM gets back the rate it had at `holo_launch`. The kernel keeps both in the audio group's per-image hooks. The volume belongs to the device and does not reset.

The limits stay in bytes at both rates: 1 to 65536 bytes per call and one waiting sample.

### Sound kinds and levels

The device has five levels: the master, which `volume` sets, and one level for each kind of sound, `PIP_SND_RADIO`, `PIP_SND_SFX`, `PIP_SND_RECORDINGS` and `PIP_SND_GAMES`. The built-in levels are 100 for the master, 30 for radio, 100 for sfx, 80 for recordings and 50 for games. `PIPOS.CFG` and `PIPOS.SET` can replace them, see [CONFIG.md](CONFIG.md), and the user can change them. So an image reads a level with `PIP_LEVEL_ASK` and never assumes its value. The kernel gives each play one gain, `(master * level * level * trim + 5000) / 10000`, from the level of the play's kind. The rules are in the spec's [Sound kinds and levels](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#sound-kinds-and-levels) section.

- The kind belongs to the image, like the sample rate. A ROM starts as sfx, a holotape as games. `sound_kind` sets the kind of the plays that start after it and returns the kind before. A play keeps its kind to its end, and a queued sample keeps the kind of the play it joins.
- A holotape may set games and recordings only. When it ends, the ROM gets back the kind it had at `holo_launch`.
- `sound_level` reads a level with `PIP_LEVEL_ASK` and changes nothing. A ROM may set any of the five. `which` 4, `PIP_LEVEL_MASTER`, is the master. A holotape may only read.
- `volume` from a ROM sets the master. From a holotape it sets the holotape's trim, 0 to 100. The trim is 100 at each launch, ends with the holotape and scales only the holotape's own sounds.
- A set of the master or of the level of the playing sound's kind moves that sound to its new gain within 20 ms, with one `op=gain` line on the trace backend. A set for another kind prints nothing.
- `tone` and `play_seq` stop a sound of another gain before they start, so the old sound never moves to the new gain. The trace shows one `op=stop` and the new start line.
- The kernel's own sounds are sfx at a trim of 100, whichever image runs.
- `sound_store` writes the master and the four levels in force to `/PIPBOY/PIPOS.SET` with RobCo-Core's atomic write. A ROM only. `volume` and `sound_level` never write the card. A failed store changes no level.

| Rate | One second takes | 65536 bytes last |
|---|---|---|
| 8000 Hz | 8000 bytes | 8.192 s |
| 37500 Hz | 37500 bytes | About 1.748 s |

37500 Hz is one sample per period of the PWM carrier, `AUDIO_PCM_RATE_MAX` in RobCo-Core. The trace shows the rate of each play in `op=pcm rate=`.

QEMU has no PWM model. There Pip-OS uses RobCo-Core's trace backend: each change of sound prints one line on the UART instead of playing it.

```
@RC stage=pipos ev=audio op=tone hz=1050 vol=40 t_ms=408
@RC stage=pipos ev=audio op=stop hz=0 vol=40 t_ms=508
```

A sample prints two lines. `crc` is the CRC-32 of the copied data. `op=pcm_end` marks the natural end. A queued sample prints `op=pcm_next` with its `len` and `crc` when it takes over, and `op=pcm_end` comes once, after the last one. A stop or a replacement prints `op=stop` instead.

```
@RC stage=pipos ev=audio op=pcm rate=8000 len=800 vol=70 crc=eb779ef4 t_ms=179
@RC stage=pipos ev=audio op=pcm_end n=78 last=795 t_ms=280
```

`t_ms` is the audio driver's millisecond clock. When a note ends on its own, `op=stop` carries the asked end, not the tick that stopped it. The sound itself changes only on the 100 Hz tick, so a 4 ms note shows a 4 ms gap in the trace but sounds about 10 ms. A rest in a sequence prints `op=stop`. So does every sound cut by another one, once. On some hosts QEMU delivers far fewer timer interrupts than samples, so `n` can be much smaller than `len`.

## Time, sensors and power

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x30` | `read_sensor` | `uint32 sensor`, `uint32 *value` | 0 | `EINVAL` for `sensor` above 6, `EFAULT`, `ENODEV` for sensors 1 to 6 and for sensor 0 while the clock is not set |
| `0x31` | `sensor_available` | `uint32 sensor` | 1 for sensor 0 while the clock is set, else 0 | `EINVAL` for `sensor` above 6 |
| `0x40` | `get_time` | `uint32 *unix_seconds` | 0 | `EFAULT`, `ENODEV` while the clock is not set |
| `0x41` | `get_battery` | none | none | Always `ENODEV` |
| `0x47` | `power` | `uint32 op` | 0 for ops 2 and 3. Ops 0 and 1 do not return. | `EINVAL` for `op` above 3, `EPERM` for a holotape |
| `0x4A` | `set_time` | `uint32 unix_seconds` | 0 | `EIO` when the RTC chip write fails, `EPERM` for a holotape |

The clock and sensor rules are in the spec's [Time, sensors and power](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#time-sensors-and-power) section.

- At boot the clock takes the time from the RTC chip when `ev=clock` says `rtc=present` and a time. See [HARDWARE.md](HARDWARE.md) for the chip. `set_time` also writes the chip when one answered at boot, so the time survives a reboot. It prints `ev=rtc_set rc=<n>` after each chip write. A failed write returns `-PIP_EIO` and the clock keeps the new value. The chip holds years 2000 to 2099. A time outside that range sets the clock only and returns 0. Without a chip the time is lost at power-off.
- No sensor other than the clock and no battery monitor is supported.

| `op` | What Pip-OS does |
|---|---|
| 0 | Prints `ev=reboot`, then resets the board through the watchdog |
| 1 | Prints `ev=halt`, stops the sound, writes `PIP-OS HALTED. SAFE TO POWER OFF.` on the console, sets the screen on and shows the console on every display, then stops with interrupts masked |
| 2 | Sets the screen off from on and from the light. The screen turns black. Drawing and `present` keep working on the back buffer. The panel gets display off, then sleep in. The backlight line goes low. When the screen is off already, nothing changes. |
| 3 | Sets the screen on from off and from the light. It shows the back buffer as it is now, or the console when the image has not called `present`. From off the panel gets sleep out and display on first, then the whole frame. When the screen is on already, nothing changes and the panel gets nothing. |

`power` sends no event. Ops 2 and 3 return 0 whether they change the state or not.

### Screen states

The screen has one state: off, on or light, a white screen. It is on at boot. The rules are in the spec's [Screen states](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#screen-states) section.

- The state belongs to the device. An image start or end does not change it. A ROM that ends with the screen off leaves the device dark, and a ROM that ends in the light leaves it white.
- The flashlight press, the power click, the `screen` script command and a `power` call change the state. Only the two buttons send `PIP_SYSEV_SCREEN`.
- Text the kernel writes while the screen is off or in the light, such as a fault line or the boot text after a ROM, goes into the console and stays hidden. The next change to on shows the console with every line in one frame, on HDMI and on the panel. The console draws straight into the HDMI framebuffer, so HDMI can show hidden text for the few milliseconds of its write. The panel never does.
- A halt sets the screen on. A panic shows on every display and changes no state.

## Saves and files

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x50` | `read_save` | `const char *name, void *buf, uint32 size` | Bytes copied: the save's size, or `size` if smaller | `EINVAL`, `EFAULT`, `ENOENT`, `ERANGE`, `EIO` |
| `0x51` | `write_save` | `const char *name, const void *buf, uint32 size` | `size` | `EINVAL`, `EFAULT`, `ERANGE`, `ENOSPC`, `EIO` |
| `0x52` | `save_info` | `const char *name, uint32 *size` | 0, and the save's size in `*size` | `EINVAL`, `EFAULT`, `ENOENT`, `ERANGE`, `EIO` |
| `0x53` | `save_delete` | `const char *name` | 0 | `EINVAL`, `EFAULT`, `ENOENT`, `EIO` |
| `0x54` | `file_open` | `const char *path` | Handle 0 to 7 | `EINVAL`, `EFAULT`, `EPERM`, `ENOENT`, `ENOMEM`, `EIO` |
| `0x55` | `file_read` | `int32 handle, void *buf, uint32 size` | Bytes read, 0 at the end | `EBADF`, `EFAULT`, `EIO`, `ENODEV` |
| `0x56` | `file_close` | `int32 handle` | 0 | `EBADF` |
| `0x57` | `dir_list` | `const char *path, pip_dirent_t *out, uint32 max, uint32 start` | Entries written, 0 past the end | `EINVAL`, `EFAULT`, `EPERM`, `ENOENT`, `EIO` |
| `0x58` | `file_seek` | `int32 handle, uint32 offset` | 0 | `EBADF`, `EINVAL`, `EIO`, `ENODEV` |

The name and path rules, the 64 KiB save limit and the read-only card rules are in the spec's [Save files](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#save-files) and [Files](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#files) sections. The work-file recovery is in RobCo-Core's [storage guide](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/guide/api/storage.md#whole-files).

- Saves live in `/PIPBOY/SAVE`. `write_save` copies the data in first, then creates the folder when it is missing.
- `/PIPBOY/SAVE` and everything in it return `-PIP_EPERM` to the file calls. A PC tool can give `PIPBOY` or `SAVE` an 8.3 alias such as `SAVE~1`, so Pip-OS also looks the first two components up on the card by long and short name. That costs one scan of the root for a path with two or more components, and one more scan of `/PIPBOY` when the first component is that folder. A path with one component costs no scan.
- `file_read` takes any `size` and reads through a 4 KiB kernel buffer. It runs the kernel's main-loop work between chunks, so script commands keep working during long reads.
- `file_seek` sets the position of the next `file_read` on any open handle, from 0 to the size of the file. At the size the next `file_read` returns 0. A larger offset returns `-PIP_EINVAL`. A refused call does not move the position.
- `file_open` and `holo_open` share one table of 8 handles per image. `file_read`, `file_seek` and `file_close` work on a handle of either call.
- `file_read` and `file_seek` judge the handle first: a handle that is not open returns `-PIP_EBADF`, a dead one `-PIP_ENODEV`. Then `file_read` checks the buffer and `file_seek` the offset.
- A handle that `holo_open` opened on the tape goes dead when the tape leaves. Pip-OS marks it before it detaches the volume. `file_read` and `file_seek` then return `-PIP_ENODEV`, and `file_close` returns 0 and frees it. It stays dead when a tape goes in again. A handle of a boot card file never goes dead.
- A read error on a tape handle with the tape still in returns `-PIP_EIO` for that call and makes the tape bad. The tape's handles are dead from then on. A `file_read` that already has bytes when the error comes returns them, and the next call returns the error.
- `file_seek` and `holo_open` do no slot work.
- `dir_list` shows the save folder under the name that returns `-PIP_EPERM`.
- A listing skips an entry whose long name starts with a dot, and an entry with the hidden, system or volume label attribute. A card written from a Mac holds `._<name>` side files and folders such as `.Spotlight-V100`, `.fseventsd` and `.Trashes`; FAT gives `._CULVERT.HTP` the 8.3 alias `_CULVE~1.HTP`, so the rule reads the long name. `dir_list` skips them too, and `start` counts only the entries it shows. `file_open` still opens such a file by its path.
- Pip-OS keeps a 64 KiB static buffer for saves and file reads, 8 file handles of 640 bytes each, and a 1280-byte buffer for `dir_list`.
- On a missing card each call can take about 3 seconds before it returns `-PIP_EIO`: the SD driver's time-out.
- In QEMU a 64 KiB `write_save` takes 20 to 120 ms, depending on the board.

## Holotapes

| Number | Name | Arguments | Result | Errors |
|---|---|---|---|---|
| `0x60` | `holo_enumerate` | `pip_holo_info_t *out, uint32 max` | Entries written | `EINVAL` for `max` outside 1 to 32, `EFAULT`, `EIO` |
| `0x61` | `holo_launch` | `const char *name, const char *args` | The holotape's exit status, 0 to 255 | `EPERM`, `EINVAL`, `EFAULT`, `ENOENT`, `ENOEXEC`, `EIO`, `ENODEV` when the slot card of a running slot tape left, `ECANCELED` when the mode selector ended the tape |
| `0x62` | `holo_last_status` | none | What the ROM's last `holo_launch` returned, `-PIP_ECANCELED` included | `ENOENT` before the first launch |
| `0x63` | `holo_eject_event` | none | The ROM's `PIP_HOLO_EV_*` bits since its last call, then cleared. Bit 3, `PIP_HOLO_EV_AT_BOOT`, comes beside `INSERTED` or `BAD` for a tape that was in at boot. 0 for a holotape and with `PIP_HW_TAPE` clear. | none |
| `0x64` | `holo_open` | `const char *name` | A read-only file handle, 0 to 7, at byte 0 of the item's file | `EFAULT`, `EINVAL`, `ENOENT`, `ENOEXEC`, `ENOMEM`, `EIO` |

The listing, the launch steps, the name rules and what a holotape may touch are in the spec's [Holotapes](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#holotapes) and [Sandbox](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#sandbox) sections. [ROM_DEVELOPMENT.md](ROM_DEVELOPMENT.md#writing-a-holotape) shows how to build one.

- `holo_enumerate` skips a file smaller than 288 bytes, the stub, header and META block it reads.
- `holo_enumerate` lists an item of any kind and gives the kind in `subtype`: `PIP_HOLO_GAME` 0, `PIP_HOLO_UTILITY` 1, `PIP_HOLO_DATA` 2, `PIP_HOLO_AUDIO` 3, `PIP_HOLO_TEXT` 4 and `PIP_HOLO_LABEL` 5. The values 6 to 255 are kinds this version does not know. The spec's [Item kinds](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#item-kinds) has the rules.
- `holo_enumerate` skips a data item shorter than 320 bytes, and a file whose subtype is above 255.
- `holo_launch` runs kinds 0 and 1 only. For a data item and for an unknown kind it returns `-PIP_ENOEXEC` and prints `ev=holo_error code=bounds`.
- `holo_enumerate` and `holo_launch` skip the entries `dir_list` skips, see [Saves and files](#saves-and-files). A hidden tape is not listed, and `holo_launch` returns `-PIP_ENOENT` for it.
- `holo_launch` copies both strings in before it checks anything else. A `NULL` `args` returns `-PIP_EFAULT`.
- The holotape runs inside the ROM's call, loaded at `0x00800000`. `exit` and a return from `pip_main` end the holotape only. A fault or a `kill` script command ends it with `-PIP_EFAULT`, and the ROM goes on.
- When `umode_run()` refuses the holotape task, `holo_launch` returns `-PIP_ENOEXEC` and the kernel prints `ev=error code=umode`.
- A holotape fault prints `ev=holo_kill` and is not shown on the screen.
- The volume a holotape sets is its own trim. The trim ends with the holotape, and the next one starts at 100.

### The mode selector and holotapes

The spec's [The mode selector and holotapes](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#the-mode-selector-and-holotapes) table holds every rule. Pip-OS follows it:

- A new position taken while a holotape runs starts a time of 1000 ms, `PIP_MODE_EXIT_MS`, from the `time_ms` of its `PIP_EV_MODE`. It comes from the control expander, the script channel, a mode key of the serial console, or a switch event the library's queue dropped.
- A holotape that still runs when the time has passed ends at its next system call of any kind, before the call runs. The kernel prints `ev=holo_kill reason=mode pc=<pc>`, and `holo_launch` and `holo_last_status` return `-PIP_ECANCELED`, -43. A tape that calls `exit` after the time gets `-PIP_ECANCELED` too.
- A call in progress when the time passes, such as a `sleep_ms`, runs to its end first. A tape that makes no system call runs on.
- A second position within the time sends its own event and neither restarts nor stops the time.
- A position taken before the tape runs its code, in the load or in the pass at its start, starts no time. Nor does one taken at its end. The time ends with the tape, so the next tape starts with none.
- When a slot tape's card has left and the time has passed at the same call, the eject wins: `-PIP_ENODEV` and `reason=eject`.
- The mode selector never ends a ROM. No call and no key of `PIPOS.CFG` turns the rule off.

### The holotape slot

The holotape slot is a second place for tapes: the root folder of the card in the holotape slot. `[holotape] slot = on` in `PIPOS.CFG` turns it on, see [CONFIG.md](CONFIG.md#keys). With the default `off`, no slot pin is touched and every call behaves as on a Pip-Boy with no slot.

- `holo_enumerate` lists the slot tapes first, with `PIP_HOLO_SLOT` in `flags`, then the boot card tapes whose name the slot card does not hold. A slot file shadows by name alone, also when its header fails. The 32 entries count both places.
- `holo_launch` looks on the slot card first while its volume is mounted. A name the slot card does not hold goes to the boot card. A read error on the slot card returns `-PIP_EIO` and makes the card bad. A pull returns `-PIP_ENOENT` or `-PIP_EIO`, never a boot card tape.
- A slot tape whose card leaves ends at its next system call of any kind. The kernel prints `ev=holo_kill reason=eject pc=<pc>` and `holo_launch` returns `-PIP_ENODEV`. A tape from the boot card runs on.
- `holo_eject_event` returns `PIP_HOLO_EV_INSERTED`, `PIP_HOLO_EV_REMOVED`, `PIP_HOLO_EV_BAD` and `PIP_HOLO_EV_AT_BOOT`. The fourth bit comes once, beside `INSERTED` or `BAD`, in the report of a tape that was in when Pip-OS started. A tape that comes in later never has it. Each change also queues `PIP_EV_TAPE` for the ROM, never for a holotape.
- Slot work runs inside `sleep_ms`, `poll_event`, `wait_event`, `read_buttons`, `read_dial`, `file_read`, `holo_enumerate` and `holo_eject_event`.
- A card attaches in small steps, one per pass of that work, so these calls return at their usual pace while it attaches. Until `INSERTED`, the slot is settling: no slot tape is listed or launched and no bit is set. A slow card only takes longer to report. See [ARCHITECTURE.md](ARCHITECTURE.md#the-stepped-attach).
- `file_open`, `dir_list` and the save calls never reach the slot card. `holo_open` is the one call that opens a file there.
- `holo_open` looks where `holo_launch` looks: on the tape first while its volume is mounted, then on the boot card. A tape file shadows a boot card item of its name, also a damaged one. It checks what the listing checks on the first `0x120` bytes: magic, header version and size. It checks no CRC and does not look at the kind, so it opens a program and a kind it does not know. A ROM and a program may call it.
- The errors of `holo_open` come in this order: a bad pointer `-PIP_EFAULT`, a bad name `-PIP_EINVAL`, a missing item `-PIP_ENOENT`, a file that fails the checks `-PIP_ENOEXEC`, no free handle `-PIP_ENOMEM`, then a card error `-PIP_EIO`. So a full table still tells a missing item from a bad one.
- A folder named like a tape, such as `SLOT.HTP`, in the root of the slot card counts as missing, as on the boot card. `holo_enumerate` skips it and it shadows nothing, and `holo_launch` looks on the boot card next.

## Limits

- An image that makes no system call for `[watchdog] hang_ms`, 10000 ms by default, ends. A ROM restarts the board with `ev=hang`. A tape ends with `ev=holo_kill reason=hang`, and `holo_launch` and `holo_last_status` return `-PIP_ETIMEDOUT`. With `hang_ms = 0` an image can run for ever. See [BOOT.md](BOOT.md#the-hang-rule).
- The kernel runs its main-loop work, such as script commands, only inside `sleep_ms`, the input calls, `file_read` and `holo_enumerate`. An image that calls none of them blocks the maintenance commands. See [BOOT.md](BOOT.md#running-the-rom).
- The automated tests run in QEMU. On a Pi Zero W 1.1, Pip-OS `2d10c2c` ran a ROM and one holotape with serial keys as input, see [Hardware results](TESTING.md#hardware-results).
