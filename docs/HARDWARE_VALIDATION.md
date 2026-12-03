# Hardware validation

The conformance ROM has not run on a real Raspberry Pi yet. One run of Pip-OS `2d10c2c` with another ROM is in [Hardware results](TESTING.md#hardware-results). This page tells you how to run the conformance ROM on a real board and what to send back. The ROM itself is described in [TESTING.md](TESTING.md#conformance-rom).

## What you need

- A Raspberry Pi Zero, 1, 2 or 3, and a micro SD card.
- An HDMI screen.
- The controls, if you have them: the four encoders on the pins in `kernel/robco_config.h`, and the control expander with the mode selector and the two buttons, see [HARDWARE.md](HARDWARE.md#pins). Without them, the prompts time out and their checks show SKIP.
- A 3.3 V USB serial adapter, if you want the serial log. Connect its RX to GPIO 14 (pin 8), its TX to GPIO 15 (pin 10) and GND to pin 6. The port runs at 115200 baud, 8N1.

## Write the card

1. Build the card's files into a new folder, here `card`:

```sh
make conformance-bootdir DIR=card
```

If `card` already holds files from another `bootdir` run, the target may stop and list them. Use a new folder, or see [Running bootdir again](BUILD.md#running-bootdir-again).

2. Format the card as FAT32 and copy everything in `card/` to it.

`card/` then holds the Pi firmware, `PIPOS.IMG`, `config.txt`, `PIPBOY/PIPOS.CFG`, the conformance ROM as `PIPBOY/ROM1.ROM`, and `PIPBOY/HOLO/CONFTAPE.HTP` and `CONFDATA.HTP`. The make target downloads the firmware. `build/conformance.img` from `make conformance-card` has the same files without the firmware, so it boots only in QEMU.

For a run with no prompts, also write a file `PIPBOY/CONFORM.CFG` that holds the word `auto`.

The `set_time` check writes the real-time clock chip. If the chip held a valid time, the ROM puts it back within about a second. If it held none, the chip keeps the test date 2023-11-14: set the time again after the run.

## Run it

1. If you use the serial adapter, open a terminal on it at 115200 baud and start logging to a file.
2. Put the card in the Pi and power it on.
3. The automatic checks run first. The screen shows which call runs. This takes a few seconds.
4. A screen then says what comes next. Push the list knob to start the checks by hand, or hold it for a long push to skip them all. With no answer in 10 minutes, they are all SKIP.
5. Answer the prompts. Each one waits 30 s, then moves on and marks its check SKIP.
   - "Press and hold the list knob in": push it and keep it down until the screen says "Now let go", then let go. A tap that ends too soon shows "Too quick" and asks again.
   - "Turn the list knob clockwise" and "counter-clockwise", then the same for the submenu wheel and the tuner: turn it a few clicks that way.
   - "Push the list knob in and let go at once": a short push, `push_click`. Turns and other controls are ignored here and in the next step.
   - "Push the list knob in and hold it": keep it down until the screen says "Now let go", then let go. Checks `push_long`, `push_long_time` and `push_long_release`. Any other event of the push before the release fails `push_long_release`.
   - "Turn the mode selector to STAT", then the other positions in turn: turn it there. Checks `mode_stat`, `mode_inv`, `mode_data`, `mode_map` and `mode_radio`. The first prompt names the position after the one the selector rests in. Turning past the position and on is fine: the prompt waits for it again.
   - "Turn the volume wheel up by one click", then down: `volume_up`, `volume_no_dial` and `volume_down`. A turn of the three dials does not fail `volume_no_dial`. The level must move one way, or stay at 100 up and at 0 down; an unchanged level elsewhere is a FAIL. A turn up that comes as a dial event and moves no master fails `volume_no_dial`.
   - "Press the flashlight button": the screen turns white. Press it again: the screen comes back. A quick second press counts for the next step. A push of the list knob does not fail `light_no_button`. Checks `light_on`, `light_off` and `light_no_button`. When the first press is missed, `light_off` is SKIP at once.
   - "Press the power button briefly": the screen goes dark. Press it again to turn it on. Do not hold it: a hold halts the board. Checks `power_off`, `power_on` and `power_no_button`. When the first press is missed, `power_on` is SKIP at once. After each pair the ROM turns the screen on itself, here and after the flashlight, so a missed press leaves no dark or white screen.
   - "Turn the mode selector to another position": the tape asks this, and the selector ends it about 1 s later. Checks `launch_canceled`, `last_canceled`, `cancel_delay` and `mode_after_tape`. `cancel_delay` wants about 1 s from the turn to the end of the tape; the tape leaves the time of the turn in the save `CONFTURN`, so on a card that cannot be written it is SKIP. When the tape still runs 2 s after the selector turned while it ran, `launch_canceled` is a FAIL; with no turn while it ran, the four are SKIP.
   - "Did you hear it?" for a tone, a tune, a buzz and a buzz in two halves with no click between: the sound starts once the prompt shows. A turn of the list knob plays it again. A push for yes, a long push for no.
   - "Is the picture right?": a push for yes, a long push for no. You should see a frame around the screen, a circle on the left, a filled square in the middle, a triangle on the right, and a line under them.
   - The serial terminal works as the controls too: Up and Down turn the list knob, Left and Right the submenu wheel, `[` and `]` the tuner, `-` and `=` the volume wheel, `1` to `5` set the mode, `l` presses the flashlight button and `p` is a power click. Enter is a push and Backspace a long push. Its keys cannot be held, so the hold check of the push stays SKIP with it.
6. Read the results pages. If a check failed, the pages open on the first page with a FAIL. A clockwise turn of the list knob turns the page, a turn back or a long push goes back, a push jumps to the summary. A page waits for an answer, at most 10 minutes.
7. The summary shows four counts and, after a FAIL, the pages that hold one. A turn back or a long push goes back to the last page. A clockwise turn does nothing. A push ends the run. With no answer, the run ends after 10 minutes.

## What the results mean

| Result | Means |
|---|---|
| PASS | The call answered as the spec says |
| FAIL | It did not. The row under it shows the value the call returned and the one expected. |
| SKIP | Nobody answered the prompt in time, or the run was in auto mode |
| ABSENT | The board lacks that hardware and the call said so correctly, for example a sensor or a battery gauge. This is not a failure. |

A sound check answered "no" is a FAIL. The four tape checks of the mode selector are SKIP when the selector was turned before the tape showed its prompt. A FAIL on a real board is what we want to hear about.

## What to send back

- A photo of the summary screen.
- A photo of each results page that shows a FAIL.
- The serial log, if you captured it. Every check is one line that starts with `@RC stage=conform ev=check`. Its `ev=rng` line tells whether the generator gave a word and how long the boot waited for it.
- The board model, the parts of each control, the expander chip and the screen you used.

## Checks still open

The controls have run only in QEMU. A real board must still show each row below. This table records no result. Each row is one check: what to do and what must show. The serial log gives the markers.

| Check | What to do | What must show |
|---|---|---|
| The four encoders, direction | Turn each one click clockwise | `ev=key type=dial` with code 0, 1, 2 and 3, and value 1. A knob that counts the other way has A and B swapped. |
| Transitions per click | Turn each one click at a time, 24 times | 24 events of value 1 for each. A wheel that gives 12 or 48 needs its `_PER_DETENT` macro changed. |
| A fast spin | Spin the tuner as fast as a hand can | The count the knob's clicks give, with no lost or reversed click. Note the speed where it fails. |
| Contact bounce | Push the list knob 50 times, press each button 50 times | One press and one release each. No double click. |
| The list push, click and long push | Answer the two prompts of the push in the conformance ROM | PASS. Note how 600 ms feels. |
| The push held at power-on | Hold it, power on, keep it down for two seconds | The rescue screen with `ev=rescue why=control`. Turns move the mark. A push chooses nothing until the push was let go once. Start runs the ROM as usual. |
| The push let go early | Hold it, power on, let go at once | No rescue screen. Note how long a hold must last to open it. |
| The mode selector, each position | Answer the five prompts of the mode selector in the conformance ROM | PASS |
| The mode selector between two positions | Turn it slowly and stop between two stops | No `ev=control what=mode` marker until it rests. Never a wrong position. |
| The position at power-on | Power on in each of the five positions | `mode=<n>` in `ev=input`, and the ROM starts with it |
| A broken selector wire | Lift the common wire, then one position line | `mode=none` at boot for the first. The last position kept for the second. |
| The expander chip | Boot with the chip and read the `ev=input` line | `expander=ok`. Note the part fitted. |
| No expander | Boot with the chip out | `expander=absent`, and the boot takes no longer |
| A lost expander | Pull SDA while Pip-OS runs, wait, put it back | `ev=expander status=lost`, the mode kept, no screen change, no halt. Then `status=active`. Note what the list knob and the sound do while the bus is dead. |
| The clock chip on the same bus | Read the time while the selector turns | The time reads right |
| The flashlight | Press its button | White on the whole panel, the border included. Note the brightness. |
| The power button | Press it briefly, twice | The picture goes black, then comes back. With `tft_backlight` set to a wired line, the backlight goes off and comes back too. |
| The power hold | Hold it for the hold time, then let go | The halt line on the panel. Letting go does nothing more. Only a power cycle wakes it. |
| The power restart | Hold it past `[input] power_restart_ms` | The halt line on the panel, then the device restarts. |
| The hardware watchdog expires | Set `[watchdog] hardware = on`, boot a ROM, send `panic` on the script channel | The panic screen, then a restart about 16 s later. With `hardware = off` the panic screen stays. |
| The hardware watchdog stops at a halt | With `hardware = on`, hold the power button to halt and let go, then wait 30 s. Also halt through the `power` call. | The halt screen stays. No restart. |
| The reset status values | Read `ev=reset rsts=` after a power-on, after `power(0)`, after a watchdog expiry and after a halt and power cycle | Note each value. The spec gives them no meaning yet. |
| A button held at power-on | Hold the power button, power on, wait 5 s | No halt. The button works after one release. |
| The volume wheel | Turn it while a tone plays | The level follows with no click. One `ev=control what=master` per look. |
| A press during a long call | Press the flashlight button briefly while a ROM writes a large save | Note whether the press is missed. The spec allows it. |
| A power click during a long call | Hold the power button for one second while a ROM writes a large save, then let go | A click or nothing. Never a halt. |
| The mode selector inside a holotape | Start a tape, turn the selector | The tape ends about one second later and the ROM shows the new tab |
| An item from a real tape | Put a tape with a data item in the slot. A ROM opens it with `holo_open` and reads it with `file_read` and `file_seek`. | The bytes of the item's file, the same as a PC reads. Note how long a read of 64 KiB takes. |
| A pull while a ROM reads | Pull the tape while a ROM reads an item from it | `ev=holo_slot state=empty bits=2`. The ROM's next read returns `-PIP_ENODEV`, and `file_close` returns 0. No fault. |
| A tape in at power-on | Power on with a tape in the slot. A ROM reads the mask of `holo_eject_event`. | `ev=holo_slot state=mounted bits=9`, and the mask holds bit 3 beside `INSERTED` |
| The whole run | Run the conformance ROM with its prompts | No FAIL |
