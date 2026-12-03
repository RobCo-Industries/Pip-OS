# Configuration

Pip-OS reads `/PIPBOY/PIPOS.CFG` from the SD card at boot. The file is optional. Every key in it is optional too.

## Format

The file is INI text, parsed by RobCo-Core's `ini.h`. The syntax rules are in the [configuration files reference](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/guide/api/buses.md#configuration-files-inih). Section and key names are case-sensitive. The file may hold at most 4096 bytes.

```
[display]
scheme = amber
line_delay_ms = 150

[audio]
volume = 80
beep = yes
```

`boot/PIPOS.CFG` is the sample that `make sdimage` and `make bootdir` put on the card.

## Keys

| Section | Key | Values | Default | Effect |
|---|---|---|---|---|
| `display` | `scheme` | `green`, `amber`, `blue`, `white`, any case | `green` | Colour scheme of the screen console |
| `display` | `line_delay_ms` | 0 to 2000 | `0` | Pause between two boot lines, in milliseconds |
| `display` | `char_delay_ms` | 0 to 100 | `0` | Pause after each character of the boot text, in milliseconds. See [BOOT.md](BOOT.md#boot-text). |
| `display` | `backend` | `hdmi`, `tft`, `both`, any case | `hdmi` | Where frames go, see [SPI panel](#spi-panel) |
| `audio` | `volume` | 0 to 100 | `100` | Audio volume in percent. It is the master level: every sound follows it. |
| `audio` | `radio` | 0 to 100 | `30` | Level of the radio tunes a ROM marks as such, see [Sound levels](#sound-levels) |
| `audio` | `sfx` | 0 to 100 | `100` | Level of the effects: every sound Pip-OS plays itself and every sound a ROM does not mark as another kind |
| `audio` | `recordings` | 0 to 100 | `80` | Level of the recordings a ROM or a holotape marks as such |
| `audio` | `games` | 0 to 100 | `50` | Level of every sound a holotape does not mark as a recording |
| `holotape` | `slot` | `on`, `off`, any case | `off` | The holotape slot. `off` touches no slot pin. See [API.md](API.md#the-holotape-slot) and [Slot and panel](#slot-and-panel). |
| `audio` | `beep` | `yes`, `no`, `true`, `false`, `on`, `off`, `1`, `0`, any case | `yes` | Beep once at power-on |
| `audio` | `system_sound` | A boolean, as `beep` | `no` | The system sound. At power-on the kernel moves the audio rest level to the midpoint with the library's ramp, then plays the soft beep instead of the square beep if `beep` is on. Card work and typed boot lines then make disk clicks. See [BOOT.md](BOOT.md#the-system-sound) and [the disk click](BOOT.md#the-disk-click). |
| `audio` | `key_click` | A boolean, as `beep` | `no` | The old name of `system_sound`, still read. When both are in the file, a valid `system_sound` line wins, in either order. |
| `input` | `long_push_ms` | 300 to 2000 | `600` | The hold time of a long push, in milliseconds. See [Control settings](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/docs/spec/PIPOS_ABI.md#control-settings). The kernel times the long push of the list push with it. |
| `input` | `power_hold_ms` | 0, or 1000 to 10000 | `3000` | The time the power button stays down before Pip-OS halts, in milliseconds. 0 means the button never halts. Pip-OS uses it for the power button on the control expander, the script channel and the serial console: a press held this long halts, and a shorter one is a click at its release. With 0 every press is a click at its release, however long it lasted, and the key `P` is a click at once. See [API.md](API.md#system-controls). |
| `input` | `volume_step` | 1 to 25 | `5` | The change of the master for one detent of the volume wheel. See [API.md](API.md#the-volume-wheel). |
| `input` | `power_restart_ms` | 0, or above `power_hold_ms` up to 30000 | `10000` | The time from the first press of the power button to a restart after its halt. A button released before it leaves the device halted. It is checked against the `power_hold_ms` in use, in either order of the two lines. A value at or below it is a `badvalue` and `10000` comes back. When `10000` is not above `power_hold_ms` either, the value is 0. |
| `watchdog` | `hang_ms` | 0, or 5000 to 60000 | `10000` | The time with no progress before the kernel ends a tape or restarts the board. 0 turns it off. See [The hang rule](#the-hang-rule). |
| `watchdog` | `hardware` | `on`, `off`, any case | `off` | `on` starts the chip's watchdog at the end of the boot. The tick kicks it and a halt stops it. In QEMU it gives a restart loop. See [The hardware watchdog](BOOT.md#the-hardware-watchdog). |

Numbers are unsigned decimal. A `+` sign is accepted.

For a real device we suggest `char_delay_ms = 20`, `line_delay_ms = 200` and `system_sound = yes`. The boot text then takes about 10 seconds. Every character costs `char_delay_ms`, spaces included, and each line but the first waits `line_delay_ms`. The standard boot text has 15 lines and about 363 characters, so 7.3 s of characters and 2.8 s between lines. Typing makes no sound of its own and waits for none. With the system sound on, each typed line adds disk clicks.

`char_delay_ms` and `system_sound` are off by default, so a card without them boots as before. The `ev=config` summary keeps the field name `key_click=` and prints the resolved value of `system_sound` there.

## The hang rule

With `hang_ms` above 0, a ROM or the kernel that makes no progress for that long restarts the board, and a tape ends with `-PIP_ETIMEDOUT`. Progress is a system call, a control poll, a main-loop pass or a card block. The boot is not judged. See [BOOT.md](BOOT.md#the-hang-rule). The default is 10000 ms. To turn it off:

```ini
[watchdog]
hang_ms = 0
```

`[watchdog] hardware` is `off` by default. With `on`, the chip's watchdog restarts the device about 16 s after the timer tick stops, after a panic for one. QEMU restarts at once when the watchdog starts and never counts, so a card with `hardware = on` loops through restarts in QEMU. Turn it on for a board only. See [BOOT.md](BOOT.md#the-hardware-watchdog).

## Sound levels

Each sound has a kind, and each kind has a level. The four keys `radio`, `sfx`, `recordings` and `games` set them. `volume` stays the master and scales every kind.

- The power-on beep, the boot note, the line blip and the disk clicks are `sfx`.
- A ROM's sounds are `sfx` unless the ROM marks them as radio or a recording with `sound_kind`.
- A holotape's sounds are `games` unless it marks them as a recording. When the holotape ends, the ROM's kind is back.

A level is squared, the master is not. So `sfx = 50` plays the effects at a quarter of their height, 12 dB lower. The gain of a sound is `volume * level * level / 10000` percent, rounded. At 100 a level changes nothing.

The built-in levels are 30 for `radio`, 100 for `sfx`, 80 for `recordings` and 50 for `games`. A long tune at full level is far louder than the short interface sounds, so the kinds that play for seconds start lower. Nobody has heard these levels on a board yet.

A card with no level key and no `PIPOS.SET` gets these values after an update. On such a card:

- Every holotape sound plays at a quarter of its height, 12 dB lower.
- A tune a ROM marks as radio plays at 9 percent of its height, about 21 dB lower. A recording plays at 64 percent, about 4 dB lower.
- The effects do not change: the kernel's own sounds and every sound a ROM does not mark.

To get the old loudness back, set the four keys to 100. A card with a `PIPOS.SET` keeps the levels stored there, see [Stored levels](#stored-levels).

A sound keeps the level of its kind from its start to its end. A `volume` change moves the sound that plays to its new height within 20 ms. The rest ramp of the system sound has no level.

## Stored levels

The device keeps its levels in `/PIPBOY/PIPOS.SET` on the boot card. Nobody needs to write this file by hand. Pip-OS writes it when a ROM calls `sound_store`, and at no other time.

```ini
[audio]
volume = 70
radio = 45
sfx = 100
recordings = 60
games = 55
```

- It holds one section, `[audio]`, and up to five keys: `volume`, `radio`, `sfx`, `recordings` and `games`. It never holds the `[input]` keys. Each is a whole number from 0 to 100 in decimal digits. Leading zeros are fine. Comments and blank lines are fine.
- The kernel reads it right after `PIPOS.CFG` and before its first sound. The values come in this order: the built-in values, 100 for the master, 30 for `radio`, 100 for `sfx`, 80 for `recordings` and 50 for `games`, then `PIPOS.CFG`, then `PIPOS.SET`. A key in `PIPOS.SET` wins. A key it lacks keeps the value of `PIPOS.CFG`.
- The `ev=config` summary shows the values of `PIPOS.CFG` alone. The gain on the next `ev=audio` start line shows the stored levels.
- A stored file keeps its five numbers after an update, so the built-in levels of a new version do not reach that card.
- Delete the file to get the values of `PIPOS.CFG` and the built-in values back at the next boot.
- A missing file is not an error and prints nothing.
- `sound_store` writes the six lines of the example above with RobCo-Core's atomic write. A power cut in the middle leaves the work files `~PIPOS.SET` and `#PIPOS.SET` beside it. The boot then reads, and writes nothing, the file the next store would keep: the new content when both work files exist, else the old one.

The file counts only as a whole. When it is not valid, the kernel keeps every value of `PIPOS.CFG`, even the keys that were good, and prints one line. The boot goes on.

```
@RC stage=pipos ev=levels result=bad reason=<reason>
```

| `reason` | Cause |
|---|---|
| `read` | A card error while reading the file |
| `size` | The file is larger than 512 bytes |
| `syntax` | A line that is not INI |
| `key` | Another section, another key, a key twice, or a key before `[audio]`. Names match with case, as in `PIPOS.CFG`. |
| `value` | A value that is not a whole number from 0 to 100 |

When several apply, the line names the first one in the table.

## SPI panel

These `[display]` keys set up the ILI9341 panel. The kernel reads them only when `backend` is `tft` or `both`. The defaults are RobCo-Core's `TFT_CONFIG_DEFAULT`. [HARDWARE.md](HARDWARE.md#spi-panel) has the wiring.

```
[display]
backend = both
tft_rotation = 270
```

| Key | Values | Default | Effect |
|---|---|---|---|
| `tft_cs` | `0` or `1` | `0` | SPI0 chip select, CE0 or CE1 |
| `tft_dc` | A free GPIO | `25` | Data/command line |
| `tft_reset` | A free GPIO or `none` | `4` | Reset line, active low |
| `tft_backlight` | A free GPIO or `none` | `none` | Backlight line, high when lit |
| `tft_hz` | 1000000 to 64000000 | `10000000` | SPI clock asked for, in Hz. The rate set is never higher. |
| `tft_rotation` | `0`, `90`, `180`, `270` | `90` | Panel rotation in degrees |
| `tft_bgr` | A boolean, as `beep` | `yes` | Blue-green-red colour order |
| `tft_invert` | A boolean, as `beep` | `no` | Inverted colours |

A free GPIO is one of 0, 1, 4, 12, 13, 19, 20, 21 and 25. D/C, reset and backlight need three different pins.

| Backend | HDMI | Panel |
|---|---|---|
| `hdmi` | Boot text, frames, panic text | Not used |
| `both` | Boot text, frames, panic text | The same frames, and a 40 by 15 copy of the boot text and panic text |
| `tft` | Boot text and panic text. It keeps the console after boot and never shows a frame. `power` screen off turns it black. The light turns it white. Back on, it shows the console when no ROM runs or the ROM has not presented, else it stays black or white until the ROM ends. | Frames, boot text and panic text |

## Slot and panel

The holotape slot drives GPIO 7, 12, 13, 20 and 21. GPIO 7 is its card's chip select and SPI0's CE1 pin. It also runs SPI0 with chip select 1. With `backend` set to `tft` or `both`, the kernel refuses the slot in these cases:

| Key | Clash |
|---|---|
| `tft_cs` | `1`: the panel on CE1, the slot's chip select |
| `tft_dc` | 12, 13, 20 or 21 |
| `tft_reset` | 12, 13, 20 or 21 |
| `tft_backlight` | 12, 13, 20 or 21 |

The slot then stays off, `PIP_HW_TAPE` stays clear, and the panel keeps its settings. The kernel prints `ev=config rc=slot_clash key=display.<key> line=0` once per clashing key, and the boot goes on. With `hdmi`, the panel keys are not used and nothing clashes. The buttons, the dial, audio, I2C and the PL011 use no slot pin.

## Errors

No configuration problem stops the boot. The kernel prints one marker per problem, then one summary marker with the settings in use.

| Case | What happens | Marker |
|---|---|---|
| No card | Defaults | `ev=config rc=nocard` |
| No file | Defaults | `ev=config rc=nofile` |
| File larger than 4096 bytes | Defaults | `ev=config rc=toobig` |
| Read error | Defaults | `ev=config rc=io` |
| A line that is not INI | Defaults for every key. `line` names the bad line. | `ev=config rc=syntax line=<n>` |
| Unknown section or key | The key is skipped | `ev=config rc=unknown key=<section>.<key> line=<n>` |
| Bad value | The key keeps its default. `tft_hz` out of range is clamped to 1000000 or 64000000. | `ev=config rc=badvalue key=<section>.<key> line=<n>` |
| A panel pin the four encoders or the list push use | The key keeps its default | `ev=config rc=pin_input key=display.<key> line=<n>` |
| A panel pin audio uses: 18, 40, 41 or 45 | The key keeps its default | `ev=config rc=pin_audio key=display.<key> line=<n>` |
| A panel pin of I2C, SPI0 or the PL011: 2, 3, 7 to 11, 14, 15 | The key keeps its default | `ev=config rc=pin_bus key=display.<key> line=<n>` |
| `[holotape] slot = on` with a panel setting that clashes, see [Slot and panel](#slot-and-panel) | The slot stays off | `ev=config rc=slot_clash key=display.<key> line=0` |
| Two panel lines on one pin | The backlight goes to `none`. A clash with D/C turns the panel off: `backend` goes to `hdmi`. | `ev=config rc=pin_twice key=display.<key> line=0` |

`ev=display` counts the refused `backend` and `tft_*` values in `bad`, see [BOOT.md](BOOT.md#the-display-backend).

The summary marker:

```
@RC stage=pipos ev=config rc=ok path=/PIPBOY/PIPOS.CFG line=0 scheme=amber line_delay_ms=150 volume=80 beep=1 char_delay_ms=0 key_click=0 radio=30 sfx=100 recordings=80 games=50 long_push_ms=600 power_hold_ms=3000 volume_step=5 power_restart_ms=10000 hang_ms=10000 hardware=off
```

The four fields from `radio` to `games` are the four sound levels. The last three are the `[input]` values.

On a syntax error, keys before the bad line may already have printed `unknown` or `badvalue` markers. None of them applies.
