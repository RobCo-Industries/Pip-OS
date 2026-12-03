# User manual

This page is for a person with a Raspberry Pi who wants to run Pip-OS. It does not need kernel knowledge.

Pip-OS has run on one real board so far: commit `2d10c2c` on a Pi Zero W 1.1, with serial keys as the controls. The screen, the controls, the control expander, sound and the RTC chip have not been tried on a board. See [Hardware results](TESTING.md#hardware-results).

## What you need

- A Raspberry Pi Zero, Zero W, Pi 1, Pi 2 or Pi 3. The Pi 4 is not supported.
- A micro SD card, or a full-size one for the Pi 1.
- An HDMI display. Pip-OS draws at 640 by 480.
- Optional: a 320 by 240 ILI9341 SPI panel instead of HDMI, or next to it. See [Choosing the display](#choosing-the-display).
- Optional: the controls. Four rotary encoders on GPIO pins, the list knob with its push among them. A control expander on I2C, address `0x20`, for the mode selector, the flashlight button and the power button. The driver is for the PCA9554. The Pip-Boy board fits the TCA9554, its twin with the same registers.
- Optional: a speaker or amplifier on the PWM audio output.
- Optional: an RTC module on I2C, address `0x68`, to keep the time.
- Optional: a 3.3 V USB serial adapter on GPIO 14 and 15, to see the boot log.

[HARDWARE.md](HARDWARE.md) covers the parts. The pins the kernel uses are in `kernel/robco_config.h`.

| Control | GPIO (BCM) |
|---|---|
| List knob A, B, push | 23, 24, 16 |
| Submenu wheel A, B | 17, 27 |
| Radio tuner A, B | 5, 6 |
| Volume wheel A, B | 22, 26 |

Each line connects its pin to ground. The mode selector and the two buttons sit on the expander, see [HARDWARE.md](HARDWARE.md#the-control-expander). Nothing here is tested on hardware. [BUILD.md](BUILD.md#control-pins) shows how to build with other pins.

## Get a card

There is no released card image yet. You build one with the tools in [BUILD.md](BUILD.md#tools).

```sh
git clone --recurse-submodules https://github.com/RobCo-Industries/Pip-OS.git
cd Pip-OS
make bootdir DIR=card
```

`card/` then holds the Pi firmware, `PIPOS.IMG`, `config.txt`, `PIPBOY/PIPOS.CFG`, the example ROM as `PIPBOY/ROM1.ROM` and the example holotape `PIPBOY/HOLO/BEACON.HTP`. Format the card as FAT32 and copy everything in `card/` to it. On a card with several FAT partitions, Pip-OS uses the first one that holds `PIPBOY/PIPOS.CFG` or `PIPBOY/ROM1.ROM`. For another ROM, see [Your own ROM and holotapes](#your-own-rom-and-holotapes), or pass `ROM=<file>` to `make bootdir`. Run it again into the same folder with other settings and it may stop and list old files. Use a new folder, or see [Running bootdir again](BUILD.md#running-bootdir-again).

## Try it in QEMU

No hardware needed:

```sh
make sdimage
make run BOARD=raspi2b
```

`BOARD` is `raspi0`, `raspi1ap`, `raspi2b` or `raspi3b`. `WINDOW=1` also opens the display window. Type in the terminal that runs `make run`, not in the window. Press Ctrl-A, then X, to quit.

## What you see at boot

The screen shows these lines, in green unless the configuration picks another colour. The first line is fixed text, not the version of Pip-OS. A ROM reads the version with `sys_info`, and `rimg.py info` on the kernel image prints it.

```
*************** PIP-OS(R) V7.1.0.8 ***************
COPYRIGHT 2075 ROBCO IND.
**************************************************

LOADER V1.1
EXEC VERSION 41.10
64K RAM SYSTEM
38911 BYTES FREE
1 HOLOTAPE FOUND
LOAD ROM(1): HELLO 0.1.0

**************************************************
PIP-OS KERNEL INITIALIZED
PIP-OS READY
**************************************************
```

With `char_delay_ms` above 0 and a ROM to run, the text scrolls up and off the screen before the ROM starts. With the system sound on, each line that leaves makes a short blip.

The first eight lines never change. [LORE.md](LORE.md) explains them. The speaker beeps once unless the configuration turns the beep off.

The holotape line counts the `.HTP` files in `PIPBOY/HOLO/`:

| Line | Meaning |
|---|---|
| `NO HOLOTAPE FOUND` | No `.HTP` file, or no card |
| `1 HOLOTAPE FOUND`, `<n> HOLOTAPES FOUND` | That many `.HTP` files |

The ROM line says whether `PIPBOY/ROM1.ROM` passed its checks:

| Line | Meaning |
|---|---|
| `LOAD ROM(1): <NAME> <version>` | The ROM is good. It starts after the last line. |
| `PIP-OS RESCUE START` with `ROM NOT USABLE` | The ROM is missing or damaged. The boot log above it has the `ROM(1) NOT LOADED` line. | See the rows below, then choose Restart |
| `ROM(1) NOT LOADED: NO SD CARD` | No card, or no volume on it mounts as FAT |
| `ROM(1) NOT LOADED: NO FILE /PIPBOY/ROM1.ROM` | The file is missing |
| `ROM(1) NOT LOADED: READ ERROR` | The card failed during the read, or the file is too short |
| `ROM(1) NOT LOADED: NOT A ROM IMAGE` | The file is not a ROM, for example a holotape |
| `ROM(1) NOT LOADED: UNKNOWN HEADER VERSION` | The ROM was built for a newer image format |
| `ROM(1) NOT LOADED: FILE SIZE MISMATCH` | The file is cut short or has extra bytes |
| `ROM(1) NOT LOADED: DOES NOT FIT THE ROM SLOT` | The ROM is larger than 4 MiB |
| `ROM(1) NOT LOADED: WRONG ABI VERSION` | The ROM was built for another Pip-OS ABI |
| `ROM(1) NOT LOADED: CHECKSUM MISMATCH` | The file is damaged |

When the ROM starts, it owns the screen. When it ends, the boot text comes back if the screen is on. A ROM that turned the screen off or white leaves it so. A press of the flashlight button or a click of the power button turns it back on. If the ROM crashes, the screen shows a line such as `ROM(1) DATA ABORT AT 0x00400120`. The ROM runs once per boot. To run it again, restart the Pi.

## Controls

The device has seven controls. A ROM or a holotape handles three of them: the list knob, the submenu wheel and the tuner. Pip-OS handles the four others itself, the same with or without a ROM.

| Control | Part | With a ROM or a holotape | With no image running |
|---|---|---|---|
| Mode selector | A switch with five positions | Pip-OS keeps the position and tells the image. A new position ends a holotape that still runs a second later. | Pip-OS keeps the position. The ROM reads it when it starts. |
| List knob | An endless knob with a push | The image gets each turn. A push is a click, a hold of 600 ms, or `[input] long_push_ms`, is a long push. | Nothing, except on the rescue screen. A push held at power-on opens the rescue screen. A push held while a ROM starts does nothing for it. |
| Submenu wheel | An endless wheel | The image gets each turn | Nothing. The image reads the position later. |
| Radio tuner | An endless knob | The image gets each turn | Nothing. The image reads the position later. |
| Volume wheel | An endless wheel | Each detent moves the master volume by 5, or by `[input] volume_step`, and the image gets the new level | The same, with no event. The new level is not saved to the card. |
| Flashlight button | A button | Each press turns the screen white, or back on from white. The image gets the new state. | The same, with no event |
| Power button | A button | A short press turns the screen off, or back on. A press held 3 s, or `[input] power_hold_ms`, halts Pip-OS. Still held at 10 s, or `[input] power_restart_ms`, it restarts the device. | The same |

The four encoders and the push sit on GPIO. The mode selector and the two buttons are read through the control expander. Each knob reports 15 degrees per detent. A ROM reads the controls only while it runs. Each control also has a key in the serial console:

| Control | Key in the serial console |
|---|---|
| List knob, turn | Up and Down arrows |
| List knob, push | Enter |
| List knob, long push | Backspace, or Escape alone |
| Submenu wheel | Left and Right arrows |
| Radio tuner | `[` and `]` |
| Volume wheel | `-` and `=` |
| Mode selector | `1` to `5` |
| Flashlight button | `l` |
| Power button, short press | `p`. It does nothing while the power button is down. |
| Power button, held | `P` |

A console key sets a mode that stays until the selector moves. Turning the mode selector also leaves a running holotape. The tape gets a second to save, then Pip-OS ends it and the ROM shows the new position.

A button held at power-on does nothing until it is released. If the expander stops answering, a held button counts as let go, with no effect. After a halt by the power button, Pip-OS shows `PIP-OS HALTED. SAFE TO POWER OFF.` Keep the button down until 10 s from the press, or `[input] power_restart_ms`, and the device restarts. Let go before that, and it does nothing more: turn the power off and on to start again.

The example ROM ends on a long push.

## The example ROM and holotape

The default card runs the SDK's hello example. It prints system and memory information on the serial console, then lists the holotapes on the card with their titles and icons.

| Key | Effect |
|---|---|
| Turn the list knob | Pick a holotape |
| Push | Run it |
| Long push | End the ROM |

The sample holotape, `BEACON.HTP`, shows its title, draws rings and plays a short tune. A turn of the list knob changes its exit status, a push leaves. Back in the ROM, the screen shows `Last run: exit status <n>`.

## Your own ROM and holotapes

| File | Place | Rule |
|---|---|---|
| The ROM | `PIPBOY/ROM1.ROM` | Only this name. Pip-OS loads one ROM. |
| Holotapes | `PIPBOY/HOLO/<NAME>.HTP` | 1 to 8 characters, then `.HTP`. Up to 32 are listed. |
| Configuration | `PIPBOY/PIPOS.CFG` | Optional |

ROMs and holotapes are `rimg` images built with the SDK. [ROM_DEVELOPMENT.md](ROM_DEVELOPMENT.md) explains how to build one. `make sdimage ROM=<file> TAPE=<file>` puts yours on the QEMU card.

## Make a tape card

A Pip-Boy with a holotape slot can run tapes from a second card. The slot is off by default: add this to `PIPBOY/PIPOS.CFG` on the boot card.

```ini
[holotape]
slot = on
```

To make a tape card:

1. Format a card as FAT, with one partition or none.
2. Copy each tape to the root folder as `<NAME>.HTP`, 1 to 8 characters, then `.HTP`. Folders, hidden files and other names are ignored.
3. Insert it. A slow card takes longer before its tapes show. The Pip-Boy keeps running meanwhile. The ROM lists its tapes first. A tape on the tape card hides a tape of the same name on the boot card until you pull the card.

Pip-OS never writes to the tape card. Saves still go to the boot card. A card that cannot be read is marked bad until you pull it. Pulling the card while one of its tapes runs ends that tape.

## Configuration

`PIPBOY/PIPOS.CFG` is an INI file. These are the common keys. [CONFIG.md](CONFIG.md) has the full table and the error rules.

```
[display]
scheme = amber
line_delay_ms = 150

[audio]
volume = 80
beep = yes
```

| Key | Values | Default |
|---|---|---|
| `scheme` in `[display]` | `green`, `amber`, `blue`, `white` | `green` |
| `line_delay_ms` in `[display]` | 0 to 2000, pause between boot lines | `0` |
| `volume` in `[audio]` | 0 to 100 | `100` |
| `beep` in `[audio]` | `yes` or `no` | `yes` |
| `char_delay_ms` in `[display]` | 0 to 100, pause after each boot text character | `0` |
| `system_sound` in `[audio]` | `yes` or `no`, the system sound: a soft beep at power-on, then disk clicks while the card works. `key_click` is its old name. | `no` |

A bad value keeps the default. A line that is not INI makes Pip-OS ignore the whole file.

## Choosing the display

`backend` in `[display]` picks where the picture goes:

| `backend` | What you get |
|---|---|
| `hdmi` | HDMI only. The default. |
| `both` | The same picture on HDMI and on the SPI panel |
| `tft` | The SPI panel. HDMI shows only the boot text. |

```
[display]
backend = tft
tft_rotation = 270
```

Wire the panel as in [HARDWARE.md](HARDWARE.md#spi-panel). If the picture is upside down, try `tft_rotation = 270` or `90`. If red and blue are swapped, set `tft_bgr = no`. If the colours look inverted, set `tft_invert = yes`. [CONFIG.md](CONFIG.md#spi-panel) lists every panel key.

The panel shows the last 15 boot lines, 40 characters wide, and the panic text. If the panel fails to start, Pip-OS uses HDMI and shows `SPI DISPLAY FAILED, USING HDMI`. If it starts but never answers, Pip-OS sends the picture to both, so HDMI still works. The panel has not been tried on real hardware.

## Saves

A ROM's saves live in `PIPBOY/SAVE/` as `<NAME>.SAV` files of at most 64 KiB. To back them up, copy that folder from the card to a computer. Files whose names start with `~` or `#` are work files from a save in progress. Leave them in place: Pip-OS uses them to finish or undo an interrupted save.

## Clock

With an RTC module that holds a valid time, Pip-OS starts its clock from it at boot. Without one, the clock is unset until the ROM sets it, and the ROM gets no time. A time the ROM sets is written to the RTC module too, so it survives a reboot. Without a module, it is lost at power-off. The module holds years 2000 to 2099 only.

## Sound

Pip-OS plays one sound at a time: tones, short tunes and short recorded clips. `volume` in the configuration sets the start level, and a ROM can change it. On a real board, sound goes out through the PWM output. In QEMU there is no sound: the serial log shows each tone instead.

Each sound also has a kind with its own level: radio tunes 30, effects 100, recordings 80 and games 50, unless you set them. A long tune at full level is far louder than the short interface sounds, so the kinds that play for seconds start lower. After an update, a card with no level key and no `PIPOS.SET` plays holotapes, radio tunes and recordings quieter than before. Effects do not change. Nobody has heard these levels on a board yet. [CONFIG.md](CONFIG.md#sound-levels) says how to set them, and how to get the old loudness back.

## Turning it off

Hold the power button for 3 s, or `[input] power_hold_ms`, and Pip-OS halts. Keep holding it until 10 s, or `[input] power_restart_ms`, and the device restarts instead. A ROM can halt the system too. The screen then turns on and shows `PIP-OS HALTED. SAFE TO POWER OFF.` Avoid pulling the power while a ROM writes a save.

## The rescue screen

The rescue screen helps when the Pip-Boy starts but the ROM cannot be used: a ROM file that is missing or damaged, or a save or a stored volume level that makes the ROM fail.

- To open it, hold down the push of the list knob, power on, and keep the push down for about two seconds, until the screen shows `PIP-OS RESCUE START`.
- With no ROM, or a damaged one, the screen opens by itself.

It says why it opened, whether the ROM file is there and valid with its version, and whether `PIPOS.CFG` and the stored levels were read. Let go of the push, turn the list knob to move the mark `>`, and push to choose:

| Row | What it does |
|---|---|
| Start | Starts the ROM as usual |
| Start with defaults | Starts the ROM with the volume levels of `PIPOS.CFG`, not the stored ones, and asks the ROM to start from its own defaults instead of its saves. Nothing is deleted. The ROM's next save replaces the old one. |
| Restart | Restarts the device |

With no valid ROM only Restart shows: copy a good `PIPBOY/ROM1.ROM` to the card, then restart. The screen writes nothing to the card. The power button, the flashlight and the volume wheel work as always.

A ROM must support "Start with defaults" itself. The suite's ROM does not yet, so for it this row only resets the volume levels for one run.

## Troubleshooting

| What you see | Likely cause | What to do |
|---|---|---|
| Nothing on the screen | Firmware, `PIPOS.IMG` or `config.txt` missing from the card | Check the card has every file from `make bootdir` |
| `KERNEL PANIC: <reason>` and `SYSTEM HALTED` | The kernel could not start the MMU, the display, the heap or the tick | Note the reason and report it |
| `ROM(1) NOT LOADED: NO SD CARD` | No card, or no volume mounts as FAT | Reformat the card as FAT32 |
| `ROM(1) NOT LOADED: NO FILE /PIPBOY/ROM1.ROM` | The ROM is missing or misnamed | Copy the ROM as `PIPBOY/ROM1.ROM` |
| `ROM(1) NOT LOADED: CHECKSUM MISMATCH` or `FILE SIZE MISMATCH` | The copy is damaged | Copy the ROM again |
| `ROM(1) NOT LOADED: WRONG ABI VERSION` | The ROM targets another Pip-OS | Rebuild it with this SDK |
| `NO HOLOTAPE FOUND` with tapes on the card | Wrong folder or extension | Put them in `PIPBOY/HOLO/` with the `.HTP` extension |
| A holotape is missing from the ROM's list | The name is longer than 8 characters, or the file is not a valid holotape | Rename it to 8.3 form and rebuild it |
| `ROM(1) <FAULT> AT 0x<address>` | The ROM crashed | Report it to the ROM's author |
| Panel stays dark | Wiring, or `backend` left at `hdmi` | Check the wiring in [HARDWARE.md](HARDWARE.md#spi-panel). The serial log has an `ev=display` line when `backend` asks for the panel. |
| Colours or delay not applied | A bad value or a syntax error in `PIPOS.CFG` | Check the file against [CONFIG.md](CONFIG.md). The serial log names the bad line. |
| The time is unset or wrong | No RTC module, or its time is not valid | Fit an RTC module and set it |
| The push does nothing | Wrong pins, or the push does not connect the pin to ground | Check the pins above |
| The mode selector and the two buttons do nothing | No control expander answers at `0x20` | The serial log's `ev=input` line shows `expander=absent` or `expander=bus`. Check the wiring in [HARDWARE.md](HARDWARE.md#the-control-expander). |

To check that your Pi runs every system call right, run the conformance ROM. [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md) gives the steps.

The serial console shows the full boot log. Each `@RC stage=pipos` line is one step. [BOOT.md](BOOT.md#markers) lists them.

## Report a problem

Open an issue on the [Pip-OS repository](https://github.com/RobCo-Industries/Pip-OS/issues). Include the board, the screen text and, if you can, the serial log.
