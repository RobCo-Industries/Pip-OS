# Hardware

Pip-OS runs on the Pi Zero, Zero W, Pi 1, Pi 2 and Pi 3 in 32-bit mode. The automated tests run in QEMU. One board run so far: Pip-OS `2d10c2c` on a Pi Zero W 1.1, with only a serial adapter wired. See [Hardware results](TESTING.md#hardware-results).

## What the kernel drives

| Part | Driver | Notes |
|---|---|---|
| HDMI framebuffer, 640x480x32 | RobCo-Core `fb.h` | The 320x240 surface is scaled by 2. See [API.md](API.md#graphics). |
| ILI9341 SPI panel, 320x240 | RobCo-Core `tft.h` | Off by default. See [SPI panel](#spi-panel). |
| Serial console, PL011 at 115200 baud | RobCo-Core `uart.h` | GPIO 14 and 15 |
| Script channel, mini UART at 115200 baud | RobCo-Core `uart_mini.h` | The second serial port in QEMU. The mini UART muxes no pin, and on a board its pins are the PL011's GPIO 14 and 15. |
| The four encoders and the list push | RobCo-Core `input.h` | Pins below |
| Audio | RobCo-Core `audio.h` | PWM. On QEMU, a trace on the UART. |
| RTC chip | RobCo-Core `rtc.h` | DS1307, DS1338 or DS3231 at I2C address `0x68`, on BSC1: SDA GPIO 2, SCL GPIO 3 |
| SD card | RobCo-Core `sd.h` and `fs.h` | FAT on the first partition that mounts. See [BOOT.md](BOOT.md#the-card). |

## Pins

The pins are BCM numbers from [`kernel/robco_config.h`](../kernel/robco_config.h). They follow the table "Pip-Boy controls" of RobCo-Core's [BOARD_SUPPORT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/3f252f42d32765ad0489a6e8ffee6db62617a112/docs/spec/BOARD_SUPPORT.md#pip-boy-controls), row for row. Each line ties its pin to ground through the part's contact and uses the internal pull-up. Swapping A and B turns a knob the other way. Override a pin with `-D`, see [BUILD.md](BUILD.md#control-pins).

Nothing here is tested on hardware.

| Control | Signal | Pin |
|---|---|---|
| List knob | A | GPIO 23 |
| List knob | B | GPIO 24 |
| List knob | Push | GPIO 16 |
| Submenu wheel | A | GPIO 17 |
| Submenu wheel | B | GPIO 27 |
| Radio tuner | A | GPIO 5 |
| Radio tuner | B | GPIO 6 |
| Volume wheel | A | GPIO 22 |
| Volume wheel | B | GPIO 26 |
| Mode selector | Position 0, STAT | Expander bit 0 |
| Mode selector | Position 1, INV | Expander bit 1 |
| Mode selector | Position 2, DATA | Expander bit 2 |
| Mode selector | Position 3, MAP | Expander bit 3 |
| Mode selector | Position 4, RADIO | Expander bit 4 |
| Flashlight button | Press | Expander bit 5 |
| Power button | Press | Expander bit 6 |
| Spare | | Expander bit 7 |

The list knob, the submenu wheel and the tuner reach the ROM. The volume wheel moves the master volume, see [API.md](API.md#the-volume-wheel). The mode selector and the two buttons sit on the control expander at I2C address `0x20` on bus 1, GPIO 2 and 3. The driver is for the PCA9554. The Pip-Boy board fits the TCA9554, its twin with the same registers. The clock chip at `0x68` shares that bus. The library reads its port every 20 ms from the main loop, with a 40 ms debounce for the buttons. A new selector position needs three equal reads. The selector and the buttons also come from the serial console and the script channel.

This code was tested against QEMU's `pca9554` model only. It has not met a real chip.

### The control expander

| Fault | What Pip-OS does |
|---|---|
| No chip at boot, or the bus failed | `ev=input` says `expander=absent` or `expander=bus`. Pip-OS does not look again until the next boot. `PIP_HW_CONTROLS` stays clear, and the console and the script channel still work. |
| The chip stops answering | After five failed reads the kernel prints `ev=expander status=lost`. A button that was down goes up with no click and no halt. The flashlight does nothing. The mode stays. The library tries again every second. |
| The chip answers again | The kernel prints `ev=expander status=active`. A button that reads pressed gives no press until it was released once. `PIP_HW_CONTROLS` never changes after boot. |
| A button held at power-on | No press until it was released once, so it never halts the device. |
| No selector line low, or several | The last position stays. |

The GPIO backend samples the pins at 100 Hz with a 20 ms debounce. Each encoder counts 4 A/B transitions per detent: `PIPOS_LIST_PER_DETENT`, `PIPOS_SUB_PER_DETENT`, `PIPOS_TUNE_PER_DETENT` and `PIPOS_VOL_PER_DETENT`, each `PIPOS_DIAL_PER_DETENT` by default. The parts are not chosen, and a wheel may count 2.

RobCo-Core picks the audio pins from the board:

| Board | PWM output |
|---|---|
| Pi Zero, Zero W | GPIO 18, PWM0 at ALT5, mono |
| Pi 1 and Pi 2 | GPIO 40 and 45 at ALT0, the audio jack |
| Pi 3 | GPIO 40 and 41 at ALT0, the audio jack |

## SPI panel

The kernel can drive an ILI9341 panel on SPI0 with RobCo-Core's `tft.h`. `[display] backend` in `PIPOS.CFG` turns it on, see [CONFIG.md](CONFIG.md#spi-panel). The default wiring is RobCo-Core's, from the "SPI display" part of [BOARD_SUPPORT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/3f252f42d32765ad0489a6e8ffee6db62617a112/docs/spec/BOARD_SUPPORT.md#spi-display):

| Panel pin | Pin | Key |
|---|---|---|
| SCK, SDI, SDO | GPIO 11, 10, 9: SPI0 at ALT0 | none |
| CS | GPIO 8, CE0 | `tft_cs = 0`. `1` is CE1, GPIO 7. |
| D/C | GPIO 25 | `tft_dc` |
| RESET | GPIO 4 | `tft_reset`, or `none` |
| LED | 3.3 V | `tft_backlight`, a GPIO that is high when lit, or `none` |

GPIO 0, 1, 4, 12, 13, 19, 20, 21 and 25 are the header pins that the four encoders, the list push, audio, I2C, SPI0 and the PL011 leave free. The kernel refuses any other pin for D/C, reset and backlight, see [CONFIG.md](CONFIG.md#errors).

The SPI clock is 10 MHz by default, the fastest write clock in the ILI9341 data sheet. The divider rounds it down: 9.62 MHz with a 250 MHz core clock. `tft_hz` accepts 1 to 64 MHz. A rate above 10 MHz is outside the data sheet. RobCo-Core fails a send when no byte moves for 20 ms plus four byte times. The kernel then sends the whole frame once more, see [ARCHITECTURE.md](ARCHITECTURE.md#display-path).

How the picture sits on the glass depends on the module. `tft_rotation` turns it, `tft_bgr` swaps red and blue, and `tft_invert` inverts the colours. At 90 and 270 degrees, the default, the panel is 320x240 and shows the whole surface. At 0 and 180 degrees it is 240x320 and shows the left 240 columns and the top 240 rows. The rest of the surface never reaches the panel, and changes there send nothing.

What is validated: nothing on hardware. In QEMU the SPI controller works but no panel answers, so the kernel reports the panel `absent`. The tests rebuild the panel picture from the bytes sent with RobCo-Core's ILI9341 model, see [TESTING.md](TESTING.md#spi-panel). Orientation, colour order, timing and the backlight are not checked.

## Not supported

- Battery monitoring: `get_battery` returns `-PIP_ENODEV`.
- Sensors other than the clock: sensors 1 to 6 return `-PIP_ENODEV`.
- The Raspberry Pi 4 and 64-bit mode.
