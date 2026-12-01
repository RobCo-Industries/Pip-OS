# ROM development

A ROM is the program Pip-OS runs after boot. It is one file, `/PIPBOY/ROM1.ROM` on the SD card. Pip-OS loads it at `0x00400000`, checks it and runs it in user mode. The ROM talks to the kernel only through system calls.

The file uses the `rimg` format with the `ROM1` magic and a META block for the title and icon. RobCo-Core specifies it in [IMAGE_FORMAT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/cfe925ff13f79bfd5718be1d034ddaa72cc3ca3a/docs/spec/IMAGE_FORMAT.md). The SDK in `sdk/` builds and seals it for you.

## A first ROM

Start from [`sdk/examples/hello`](../sdk/examples/hello). It prints a few lines, shows `sys_info` and `mem_info` and sleeps half a second. Then it lists the holotapes on the card and runs the one you pick, see [Writing a holotape](#writing-a-holotape). The list knob moves through the list, a push runs the tape, and a long push ends the ROM with status 0.

1. Copy the folder somewhere: `cp -R sdk/examples/hello ~/myrom`.
2. Build it, pointing `PIPOS_SDK` at the `sdk/` folder of a Pip-OS checkout with its submodule:

   ```sh
   make -C ~/myrom PIPOS_SDK=/path/to/Pip-OS/sdk
   ```

3. The result is `~/myrom/build/ROM1.ROM`. The build already ran `rimg.py verify` on it.
4. Run it in QEMU from the Pip-OS folder:

   ```sh
   make run ROM=$HOME/myrom/build/ROM1.ROM WINDOW=1
   ```

The tools are the ones Pip-OS needs, see [BUILD.md](BUILD.md#tools). In a ROM project that has Pip-OS as a submodule at `external/pip-os`, set `PIPOS_SDK := external/pip-os/sdk` in the Makefile instead.

## The Makefile

```make
PIPOS_SDK := external/pip-os/sdk
IMAGE     := ROM1.ROM
KIND      := rom
NAME      := DEITRIX
SRCS      := src/main.c src/ui.c
include $(PIPOS_SDK)/pipos-app.mk
```

| Variable | Meaning |
|---|---|
| `PIPOS_SDK` | The `sdk/` folder, relative or absolute. Required. |
| `IMAGE` | Output file name inside `BUILD`. Required. |
| `KIND` | `rom` or `holotape`. Sets the magic, `ROM1` or `ROBCO78`, the link script and the slot. |
| `NAME` | Name in the header, at most 16 bytes. Required. |
| `SRCS` | C and assembly sources. Required. |
| `TITLE` | META title, ASCII, at most 64 bytes |
| `ICON` | META icon: a 32x32 PBM, P1 or P4, or 128 raw bytes |
| `VERSION` | Image version, such as `1.2.0` |
| `SUBTYPE` | Holotape subtype: `game` or `0`, the default, or `utility` or `1`. A data tape, `2`, has no slot, so the build refuses it. A data item is no program: the library's `tools/rimg.py data` builds one, see [IMAGE_FORMAT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/cfe925ff13f79bfd5718be1d034ddaa72cc3ca3a/docs/spec/IMAGE_FORMAT.md#data). A ROM takes only `0`. A change reseals the image. |
| `ABI` | The lowest Pip-OS ABI the image needs, `MAJOR.MINOR`, such as `2.0`. See [The target ABI](#the-target-abi). Not set, the image targets the ABI of the headers, 2.0. |
| `BUILD` | Output folder, `build` by default |
| `CFLAGS_EXTRA` | More compiler flags |
| `ROBCO_CORE` | RobCo-Core, `$(PIPOS_SDK)/../external/robco-core` by default |
| `CI=1` | Warnings become errors |
| `FLAGS_JSON` | Where `flags-json` writes, `$(BUILD)/flags.json` by default |

Targets are `all`, `clean` and `flags-json`. The fragment compiles with the kernel's CPU flags: ARMv6, ARM state, soft float, `-ffreestanding -nostdlib`. It builds `libpip.a` in `$(BUILD)/libpip`, links with `-lgcc` for division and other compiler helpers, seals with `rimg.py seal` and checks the result with `rimg.py verify`.

`make` rebuilds what a change affects: an edited source or header, a new setting, a source added to or removed from `SRCS`, a move of `BUILD` or of the SDK folder. Every object lands under `$(BUILD)/obj` with its source extension, so `start.c` and `start.S` can sit side by side. If sealing or verifying fails, no image is left behind. Paths with spaces are not supported.

A holotape builds the same way with `KIND=holotape`. It links at `0x00800000`.

`libpip.a` is archived with `ar rcsD`, which stores no dates or ids, so two builds from one commit give the same archive.

### The target ABI

`ABI := 2.0` states the lowest ABI the image needs. `pipos-app.mk` passes `-DPIPOS_ABI_TARGET=0x00020000` to `crt0.S` and to every source of `SRCS`, never to `libpip.a`.

- `crt0.S` writes the value into the header's `abi_version`. The loader checks only the major, so the image loads on every 2.x Pip-OS and on no 1.x one.
- The one major is 2. A target above the headers' ABI fails to compile, with both versions in the error. So does a target of major 1, such as `-DPIPOS_ABI_TARGET=0x00010006`.
- Make refuses a value that is not `MAJOR.MINOR` in decimal, a leading zero, a major other than 2 or a minor above 65535, before it compiles anything.
- Without `ABI`, no define is passed and the image has the same bytes as before the variable existed.

Up to 1.6 the headers hid each call newer than the target, and the sections below still name the ABI that added each call. With one major and nothing newer than 2.0, the headers now hide no call. The headers of 2.0 define none of the button names of 1.x and no `PIP_EV_REPEAT`, and `pip_read_dial()` takes the dial, so a source written for 1.x fails to compile until it moves to 2.0. A change of `ABI` rebuilds the startup code and every source.

### flags.json

`make flags-json` writes the build flags as the section "flags.json" of RobCo-Core's `docs/spec/SDK_PACKAGE.md` describes them, for a tool that builds without `make`. It writes the variables the build rules use, so the file and the build cannot drift apart. Paths are relative to a package root: `include`, `lib/crt0.S`, `lib/holotape.ld`, `lib/rom.ld`, `lib/libpip.a`. No flag holds a path.

The file leaves out what is the project's or `make`'s own: `CFLAGS_EXTRA`, `-Werror` of `CI=1`, `-MMD -MP` and the map file. `-Wl,--no-warn-rwx-segments` is in `ldflags` only when the linker of the machine that writes the file knows it.

`tests/host/flags_json_test.sh` builds the example tape and the example ROM twice, by `make` and by `tests/host/flags_json_build.py`, which follows the spec's build order and reads only `flags.json` and a package folder. Both give the same SHA-256. This is tested on one machine only.

`make sdk-package` puts `flags.json` in the SDK package with the headers, `libpip.a`, `crt0.S`, the linker scripts and the kernel. See [SDK_PACKAGE.md](SDK_PACKAGE.md).

## Writing a holotape

A holotape is a small program the ROM starts. Start from [`sdk/examples/tape`](../sdk/examples/tape), a tape named `BEACON`. It shows its title and argument string, draws a few shapes, plays a short tune and waits. A turn of the list knob changes the exit status it shows, a push ends it with that status.

What differs from a ROM:

- `KIND=holotape` in the Makefile. The image gets the `ROBCO78` magic and links at `0x00800000` in the 4 MiB holotape slot. Its subtype is game, 0, unless `SUBTYPE=utility` makes it a utility, 1. `holo_enumerate` reports it.
- It starts with sp at `0x02000000` and its own heap from `0x01800000`. `pip_mem_info()` reports them.
- It can read the ROM slot but not write it. The ROM's heap, stack and file handles are out of reach.
- `holo_launch`, `power`, `set_time` and `sound_store` return `-PIP_EPERM`. So do `sound_level` when it sets a level and `sound_kind` with radio or sfx.
- `pip_volume()` sets a trim for the tape's own sounds. It starts at 100 at each launch and ends with the tape.
- A holotape's sounds are games. That level is 50 unless the user changed it, so they play at a quarter of full height.
- Its arguments are the string the ROM passed to `holo_launch`, at most 99 bytes, in `startup->args`.
- The return value of `pip_main`, or the value given to `pip_exit()`, is the exit status, 0 to 255. The ROM gets it back from `pip_holo_launch()`. A fault ends the tape and the ROM gets `-PIP_EFAULT`.
- Pip-OS stops the sound, empties the event queue and resets the drawing state before and after the tape. The ROM redraws its screen when the tape ends.
- A new position of the mode selector ends the tape. The tape gets `PIP_EV_MODE`, saves what it keeps and calls `exit` within 1000 ms. A tape that still runs then ends at its next system call, and the ROM gets `-PIP_ECANCELED`. A ROM takes that result as an ordinary end: it calls `read_mode` and shows the tab of the new position. See [API.md](API.md#the-mode-selector-and-holotapes).
- A program may call `holo_open` and `file_seek` to read an item, such as its own data. It has its own 8 handles. It gets no `PIP_EV_TAPE`, so it learns of a pull from `-PIP_ENODEV` on a handle of the tape.

To put a tape on the card, copy it to `/PIPBOY/HOLO/` under an 8.3 name ending in `.HTP`. `make sdimage` already puts the example there as `/PIPBOY/HOLO/BEACON.HTP`. The rules are in RobCo-Core's [PIPOS_ABI.md](https://github.com/RobCo-Industries/RobCo-Core/blob/cfe925ff13f79bfd5718be1d034ddaa72cc3ca3a/docs/spec/PIPOS_ABI.md#holotapes).

### The holotape slot

Since ABI 1.4, tapes can also sit in the root folder of a removable card in the holotape slot. A ROM that offers them runs this loop:

1. At start, read `hw_flags` with `pip_sys_info()`. With `PIP_HW_TAPE` clear, the tape list changes only when the boot card does.
2. Call `pip_holo_enumerate()` and show the list. `PIP_HOLO_SLOT` in `flags` marks the slot tapes. The list holds items of every kind, with the kind in `subtype`. Show kinds 0, 1, 3 and 4 and every kind you do not know, and hide kinds 2 and 5. Launch kinds 0 and 1 only. For a kind you do not know, say that it needs a newer system. The spec's [Item kinds](https://github.com/RobCo-Industries/RobCo-Core/blob/cfe925ff13f79bfd5718be1d034ddaa72cc3ca3a/docs/spec/PIPOS_ABI.md#item-kinds) has the rules.
3. On each `PIP_EV_TAPE` event, and after each `pip_holo_launch()` returns, call `pip_holo_eject_event()`. A mask with `PIP_HOLO_EV_AT_BOOT` is a tape that was in at power-on. Test each bit with `&`, never the whole mask with `==`, so the boot bit does not hide `INSERTED`.
4. When it returns a non-zero mask, call `pip_holo_enumerate()` again. Show a message on `PIP_HOLO_EV_BAD` and drop it on `PIP_HOLO_EV_REMOVED`.

```c
pip_event_t ev;

if (pip_wait_event(&ev, PIP_WAIT_FOREVER) == 1 && ev.type == PIP_EV_TAPE) {
    if (pip_holo_eject_event() != 0) {
        n = pip_holo_enumerate(list, PIP_HOLO_ENUM_MAX);
    }
}
```

The event is a hint: the queue is emptied around `holo_launch` and can drop events. `pip_holo_eject_event()` is the truth. `pip_holo_launch()` returns `-PIP_ENODEV` when the slot card of the running tape was pulled. The kernel does its slot work only inside `sleep_ms`, `poll_event`, `wait_event`, `read_buttons`, `read_dial`, `file_read`, `holo_enumerate` and `holo_eject_event`. A ROM that calls none of them sees no change.

A ROM reads an item, such as an audio item, with `pip_holo_open()`. It looks on the tape first, then on the boot card, and returns a file handle at byte 0 of the item's file. Read the first `0x140` bytes: the data block at `0x120` holds `data_offset` and `data_size`, two little-endian words. Seek to `data_offset` with `pip_file_seek()`, then read `data_size` bytes in chunks with `pip_file_read()`. A read that returns `-PIP_ENODEV` means the tape left: close the handle and stop.

```c
static uint8_t head[0x140];
static uint8_t chunk[4096];

void play_item(const char *name)
{
    int32_t fd = pip_holo_open(name);
    uint32_t off, size;
    int32_t n;

    if (fd < 0) {
        return;
    }
    if (pip_file_read(fd, head, sizeof head) == (int32_t)sizeof head) {
        memcpy(&off, head + 0x120, 4);
        memcpy(&size, head + 0x124, 4);
        if (pip_file_seek(fd, off) == 0) {
            while (size > 0 && (n = pip_file_read(fd, chunk, sizeof chunk)) > 0) {
                n = (uint32_t)n < size ? n : (int32_t)size;
                while (pip_sample_queue(chunk, (uint32_t)n) == -PIP_EBUSY) {
                    pip_sleep_ms(20);
                }
                size -= (uint32_t)n;
            }
        }
    }
    pip_file_close(fd);   /* also frees a dead handle */
}
```

## Start-up and entry state

`crt0.S` puts the branch, the `rimg` header and an empty META block at the start of the image. On entry it saves r0 to r3, sp and lr in `pip_entry_regs`, clears BSS and calls `int pip_main(const pipos_startup_t *startup)`. The return value of `pip_main` goes to `exit`.

The ROM starts in user mode with sp at `0x01800000` and r0 pointing at the startup block. The block names the heap: `0x007F0000` bytes from `0x01000000`. The details are in [PIPOS_ABI.md](https://github.com/RobCo-Industries/RobCo-Core/blob/cfe925ff13f79bfd5718be1d034ddaa72cc3ca3a/docs/spec/PIPOS_ABI.md#entry-state).

## System calls

Include `<pipos/pip.h>` for everything, or the single headers in `sdk/include/pipos/`. `libpip.a` has a `pip_<name>()` wrapper for every call of the ABI, declared in `pipos/syscall.h` with the types of the spec. The kernel serves every call. [API.md](API.md) has the results, the errors and the limits of each.

| Number | Call | Wrapper |
|---|---|---|
| `0x01` | `draw_line` | `pip_draw_line()` |
| `0x02` | `draw_point` | `pip_draw_point()` |
| `0x03` | `draw_text` | `pip_draw_text()` |
| `0x04` | `clear` | `pip_clear()` |
| `0x05` | `gfx_info` | `pip_gfx_info()` |
| `0x06` | `rect` | `pip_rect()` |
| `0x07` | `polyline` | `pip_polyline()` |
| `0x08` | `arc` | `pip_arc()` |
| `0x09` | `blit_1bpp` | `pip_blit_1bpp()` |
| `0x0A` | `blit_rgb` | `pip_blit_rgb()` |
| `0x0B` | `set_clip` | `pip_set_clip()` |
| `0x0C` | `set_color` | `pip_set_color()` |
| `0x0D` | `text_metrics` | `pip_text_metrics()` |
| `0x0E` | `present` | `pip_present()` |
| `0x0F` | `set_font` | `pip_set_font()` |
| `0x10` | `read_buttons` | `pip_read_buttons()` |
| `0x11` | `read_dial` | `pip_read_dial(dial)` |
| `0x12` | `poll_event` | `pip_poll_event()` |
| `0x13` | `wait_event` | `pip_wait_event()` |
| `0x14` | `read_mode` | `pip_read_mode()` |
| `0x20` | `tone` | `pip_tone()` |
| `0x21` | `sample` | `pip_sample()` |
| `0x22` | `audio_stop` | `pip_audio_stop()` |
| `0x23` | `volume` | `pip_volume()` |
| `0x24` | `audio_status` | `pip_audio_status()` |
| `0x25` | `play_seq` | `pip_play_seq()` |
| `0x26` | `sample_queue` | `pip_sample_queue()` |
| `0x27` | `sample_rate` | `pip_sample_rate()` |
| `0x28` | `sound_kind` | `pip_sound_kind()` |
| `0x29` | `sound_level` | `pip_sound_level()` |
| `0x2A` | `sound_store` | `pip_sound_store()` |
| `0x30` | `read_sensor` | `pip_read_sensor()` |
| `0x31` | `sensor_available` | `pip_sensor_available()` |
| `0x40` | `get_time` | `pip_get_time()` |
| `0x41` | `get_battery` | `pip_get_battery()` |
| `0x42` | `ticks_ms` | `pip_ticks_ms()` |
| `0x43` | `sleep_ms` | `pip_sleep_ms()` |
| `0x44` | `exit` | `pip_exit()` |
| `0x45` | `sys_info` | `pip_sys_info()` |
| `0x46` | `mem_info` | `pip_mem_info()` |
| `0x47` | `power` | `pip_power()` |
| `0x48` | `log` | `pip_log()` |
| `0x49` | `rand` | `pip_rand()` |
| `0x4A` | `set_time` | `pip_set_time()` |
| `0x50` | `read_save` | `pip_read_save()` |
| `0x51` | `write_save` | `pip_write_save()` |
| `0x52` | `save_info` | `pip_save_info()` |
| `0x53` | `save_delete` | `pip_save_delete()` |
| `0x54` | `file_open` | `pip_file_open()` |
| `0x55` | `file_read` | `pip_file_read()` |
| `0x56` | `file_close` | `pip_file_close()` |
| `0x57` | `dir_list` | `pip_dir_list()` |
| `0x58` | `file_seek` | `pip_file_seek()` |
| `0x60` | `holo_enumerate` | `pip_holo_enumerate()` |
| `0x61` | `holo_launch` | `pip_holo_launch()` |
| `0x62` | `holo_last_status` | `pip_holo_last_status()` |
| `0x63` | `holo_eject_event` | `pip_holo_eject_event()` |
| `0x64` | `holo_open` | `pip_holo_open()` |

`pip_syscall(nr, a0, a1, a2, a3)` makes any call by number. A number outside the table returns `-PIP_ENOSYS`.

`rect` and `set_clip` take the width and height packed as `PIP_WH(w, h)`. `pip_rect_xywh()` and `pip_set_clip_xywh()` take them apart. `PIP_TM_WIDTH()` and `PIP_TM_HEIGHT()` unpack the result of `text_metrics`. `abi.h` names every limit of the spec, such as `PIP_TEXT_MAX` and `PIP_SAVE_MAX`.

## Playing long audio

`sample` plays at most 65536 bytes, 8.192 s at 8000 Hz. For longer sounds, read the data in chunks and pass each one to `pip_sample_queue()`. The kernel copies the chunk, so one buffer is enough. It plays the chunk right after the one that plays. When a chunk already waits, the call returns `-PIP_EBUSY`: do other work or sleep, then call again with the same chunk.

```c
static uint8_t chunk[4096];

void play_file(const char *path)
{
    int32_t fd = pip_file_open(path);
    int32_t n;

    if (fd < 0) {
        return;
    }
    while ((n = pip_file_read(fd, chunk, sizeof chunk)) > 0) {
        while (pip_sample_queue(chunk, (uint32_t)n) == -PIP_EBUSY) {
            pip_sleep_ms(20);   /* or draw a frame, read input */
        }
    }
    pip_file_close(fd);
}
```

A 4096-byte chunk lasts 512 ms, so a 20 ms sleep leaves plenty of margin. If the ROM comes back too late, the sound ends and the next call starts it again, with a gap.

### Faster samples

`pip_sample_rate(37500)` makes the plays that start after it run at 37500 Hz, so a sound can reach above 4 kHz. The call returns the rate before. A play keeps the rate it started with, so the ROM can set the old rate back right after `pip_sample()`. A chunk queued behind a play takes that play's rate. Every image starts at 8000 Hz. At 37500 Hz the 65536-byte limit lasts about 1.748 s, and a 4096-byte chunk about 109 ms. A streaming ROM keeps the rate set until the stream ends.

`sample_rate` came in ABI 1.5. Every Pip-OS of major 2 has it, so an image built for 2.0 calls it with no version check:

```c
void play_fast(const uint8_t *data, uint32_t length)   /* data made for 37500 Hz */
{
    int32_t prev = pip_sample_rate(37500);

    pip_sample(data, length);
    pip_sample_rate((uint32_t)prev);
}
```

Data made for 37500 Hz played at 8000 Hz lasts 4.6875 times longer and sounds that much lower.

### Sound kinds and levels

The user sets five levels: the master and one for each kind of sound. Tell the kernel which kind a sound is before you start it, and it plays the sound at the level the user chose for that kind. A ROM starts as `PIP_SND_SFX`. The built-in levels are 30 for radio, 100 for sfx, 80 for recordings and 50 for games, so a tune a ROM marks as radio plays at 30 unless the user changed it. A play keeps the kind it started with, so the ROM can set the old kind back right after the start:

```c
void play_tune(const pip_note_t *notes, uint32_t count)
{
    int32_t prev = pip_sound_kind(PIP_SND_RADIO);

    pip_play_seq(notes, count);
    if (prev >= 0) {
        pip_sound_kind((uint32_t)prev);
    }
}
```

`pip_sound_level(which, PIP_LEVEL_ASK)` reads a level and changes nothing. `which` is a kind or `PIP_LEVEL_MASTER`. `pip_sound_level(which, v)` sets it and returns the level before. A sound that plays follows the new level within 20 ms. Levels last until power-off. `pip_sound_store()` writes them to the card, so the device starts at them next time. Call it when you save your own state, not on every step.

The volume wheel moves the master without your ROM. Each turn sends `PIP_EV_SYSTEM` with `PIP_SYSEV_MASTER` and the new master as `value`. A ROM that keeps the master its user set does three things:

1. At start it reads the master with `pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK)`. It does not set the master from a save of its own, since that would undo a turn of the wheel made before it started.
2. On `PIP_SYSEV_MASTER` it shows the new level if it wants. It calls `pip_sound_store()` once the events have stopped for a moment, so that a long turn makes one write and not one for each detent.
3. After each `pip_holo_launch()` returns, it reads the master again, and stores it if it changed. The events of that time went to the holotape.

The three calls came in ABI 1.6, and every Pip-OS of major 2 has them. A holotape may set only `PIP_SND_GAMES` and `PIP_SND_RECORDINGS`, may only read levels, and its `pip_volume()` sets a trim of its own that ends with it.

The flashlight button and the power button change the screen state without your ROM. Each press of the flashlight and each power click sends `PIP_EV_SYSTEM` with `PIP_SYSEV_SCREEN` and the new state as `value`: `PIP_SCREEN_OFF`, `PIP_SCREEN_ON` or `PIP_SCREEN_LIGHT`. Off is not a lock: every control still works, events still come and sound still plays. A ROM that wants a standby makes it itself when it gets `PIP_SCREEN_OFF`: it can stop its sound, store its state and drop the other events until `PIP_SCREEN_ON` comes. It takes the screen as on at its start, and does not learn a change made while a holotape ran. A power button held for `[input] power_hold_ms` halts with no event, so store what must last when it changes. In tests, `light(vm)` and `power(vm)` of the SDK's test package press the two buttons through the script channel. See [API.md](API.md#system-controls).

Play short sample effects only when `PIP_HW_AUDIO_MID` is set in `sys_info`'s `hw_flags`. With the bit clear the output rests at its low level, so every sample play starts and ends with a step that a speaker turns into a thump. A short effect would then sound like two clicks. See [API.md](API.md#system).

With the system sound on, the kernel may click between your sounds while the ROM reads files. Your sound always wins and the queue behaves as if the click were silence. See [API.md](API.md#audio).

## A ROM for ABI 2.0

This ROM shows every part of the input of ABI 2.0, from start to end. It has a list of five rows, a tab per mode, a master level on screen, and it runs a holotape on a click.

`ABI := 2.0` in the Makefile, or no `ABI` at all, which is the same.

```c
#include <pipos/pip.h>

static int mode;            /* the tab, 0 to 4 */
static int row;             /* the row of the list, 0 to 4 */
static int master;          /* the master level, 0 to 100 */
static int screen_on = 1;   /* the ROM takes the screen as on at its start */

static void draw(void)
{
    char line[40];

    if (!screen_on) {
        return;
    }
    pip_clear(0);
    pip_snprintf(line, sizeof line, "TAB %d ROW %d VOL %d", mode, row, master);
    pip_draw_text(0, 0, line, 1);
    /* draw the tab of `mode` here */
    pip_present();
}

/* The position and the master, read at start and after each tape. */
static void read_state(void)
{
    int32_t m = pip_read_mode();
    int32_t v = pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK);

    if (m >= 0) {
        mode = m;
    }   /* -PIP_ENODEV: no position yet, keep the one we have */
    if (v >= 0) {
        master = v;
    }
}

static void run_tape(void)
{
    int32_t rc = pip_holo_launch("BEACON.HTP", "");

    /* -PIP_ECANCELED: the mode selector ended the tape, an ordinary end. */
    (void)rc;
    read_state();           /* the selector and the wheel may have moved */
    pip_holo_eject_event();
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    read_state();
    draw();
    for (;;) {
        if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1) {
            continue;
        }
        if (ev.type == PIP_EV_BUTTON && ev.value == PIP_EV_CLICK) {
            run_tape();
        } else if (ev.type == PIP_EV_BUTTON && ev.value == PIP_EV_LONG) {
            return 0;       /* a long push goes back, here it ends the ROM */
        } else if (ev.type == PIP_EV_DIAL && ev.code == PIP_DIAL_LIST) {
            row = ((row + ev.value) % 5 + 5) % 5;
        } else if (ev.type == PIP_EV_MODE) {
            int32_t m = pip_read_mode();    /* the event is a hint, read_mode the truth */

            mode = m >= 0 ? m : ev.value;
        } else if (ev.type == PIP_EV_SYSTEM && ev.code == PIP_SYSEV_MASTER) {
            master = ev.value;
        } else if (ev.type == PIP_EV_SYSTEM && ev.code == PIP_SYSEV_SCREEN) {
            screen_on = ev.value != PIP_SCREEN_OFF;
        }
        draw();
    }
}
```

- The target: `ABI := 2.0`. The image loads on every Pip-OS of major 2 and on no other.
- The event loop selects on `PIP_EV_CLICK` and goes back on `PIP_EV_LONG`. It keeps no state from one event to the next, so a lost event cannot turn a back into a select. `PIP_EV_PRESS` and `PIP_EV_RELEASE` are for a ROM that shows or times the push itself.
- The mode at start comes from `pip_read_mode()`. With `-PIP_ENODEV` the device has no position yet: the ROM picks one, such as the last it saved. `PIP_HW_CONTROLS` in `sys_info`'s `hw_flags` tells whether a selector exists at all.
- After each `pip_holo_launch()` returns, whatever it returned, the ROM reads the mode and the master again. The events of that time went to the tape.
- The master: the ROM reads it at start and after a tape, and takes it from `PIP_SYSEV_MASTER`. It never sets it from a save of its own. See [Sound kinds and levels](#sound-kinds-and-levels).
- The screen: the ROM takes it as on at start, and learns a change from `PIP_SYSEV_SCREEN`. It need not draw while the screen is off.
- `-PIP_ECANCELED` from `pip_holo_launch()` means the mode selector ended the tape. The ROM shows the tab of the new position, as after any other end.
- An event with an unknown `type`, or a `PIP_EV_SYSTEM` with an unknown `code`, is ignored.

### Moving a ROM from ABI 1.x

An image built for 1.x does not load on this Pip-OS. Rebuild it with the SDK of 2.0. The compiler names each part that left.

| Name of 1.x | In 2.0 |
|---|---|
| `PIP_BTN_UP`, `PIP_BTN_DOWN` and their `_BIT` forms | `PIP_EV_DIAL` with `PIP_DIAL_LIST`, the list knob |
| `PIP_BTN_LEFT`, `PIP_BTN_RIGHT` and their `_BIT` forms | `PIP_EV_DIAL` with `PIP_DIAL_SUB`, the submenu wheel, or the mode selector for a tab |
| `PIP_BTN_SELECT`, `PIP_BTN_DIAL` and their `_BIT` forms | `PIP_BTN_PUSH`, with `PIP_EV_CLICK` |
| `PIP_BTN_BACK` and its `_BIT` form | `PIP_BTN_PUSH`, with `PIP_EV_LONG` |
| `PIP_EV_REPEAT` | None. No button repeats. The value 2 is now `PIP_EV_LONG`. |
| `pip_read_dial()` with no argument | `pip_read_dial(dial)`, with `PIP_DIAL_LIST`, `PIP_DIAL_SUB` or `PIP_DIAL_TUNE` |
| A ROM's own tab keys | `pip_read_mode()` and `PIP_EV_MODE` |
| A ROM's own volume keys | None. The volume wheel moves the master, and the ROM gets `PIP_SYSEV_MASTER`. |
| A check such as `abi_version >= 0x00010006` | None. Every call of 1.1 to 1.6 exists on every Pip-OS of major 2, so the check is always true. |

## Library functions

| Header | Functions |
|---|---|
| `pipos/string.h` | `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strnlen`, `strcmp`, `strncmp`, `strchr`, `strlcpy` |
| `pipos/printf.h` | `pip_snprintf`, `pip_vsnprintf`, `pip_printf` |
| `pipos/heap.h` | `pip_malloc`, `pip_calloc`, `pip_free`, `pip_heap_free`, `pip_heap_init` |
| `pipos/ini.h` | `pip_ini_parse`, `pip_ini_get`, `pip_ini_get_int`, `pip_ini_get_bool`, `pip_ini_strerror` |
| `pipos/crc32.h` | `pip_crc32`, `pip_crc32_update` |
| `pipos/selftest.h` | `pip_check`, `pip_check_eq`, `pip_checks_done`, `pip_marker_begin`, `pip_marker_hex`, `pip_marker_dec`, `pip_marker_end`, `pip_marker_time` |

The printf functions know `%d %u %x %X %c %s %p %%` with the `-` and `0` flags, a width and a precision, as in C. `*` takes the width or precision from an `int` argument. There are no `l` modifiers and no floating point. `pip_printf` prints up to 1023 bytes per call, split into `log` calls of 255 bytes.

The heap sets itself up on the first call. Blocks are 8-byte aligned and cost 16 bytes of header each. `pip_malloc` returns NULL when no free block fits. The headers list every limit.

The INI functions read a config file held in memory, such as one read with `file_read`. They allocate nothing. Keys before the first `[section]` belong to the section `""`. `pip_ini_get_int` takes decimal or `0x` hex within a range, and `pip_ini_get_bool` takes `true`, `yes`, `on`, `1` and their opposites. A line holds at most 255 bytes, a value 127. `pipos/ini.h` gives the full syntax and the error codes.

`pip_crc32` is CRC-32/ISO-HDLC, the zlib `crc32()` and the CRC of the image header. `pip_crc32("123456789", 9)` is `0xCBF43926`. To checksum data in pieces, start `pip_crc32_update` with 0 and pass each result back in.

The `selftest.h` functions print the check lines that the tests read, see [TESTING.md](TESTING.md#testing-a-rom-project).

Do not include `<robco/...>` headers. The `pipos/` headers are the whole interface.

## Put the ROM on a card

`make sdimage` writes `build/sd.img` with the hello example as `/PIPBOY/ROM1.ROM` and the tape example as `/PIPBOY/HOLO/BEACON.HTP`. `ROM=<file>` puts another image there, and `ROM=none` leaves it out. The tape stays on the card in both cases. `TAPE=<files>` puts other holotapes there under their own names, and `TAPE=none` leaves it out. `CARD_DIR=<dir>` copies a folder tree onto the card, see [Using Pip-OS from another repository](#using-pip-os-from-another-repository). `make run` builds the card and boots it in QEMU. `BOARD` picks the board, `WINDOW=1` opens the screen. The keys are in [BUILD.md](BUILD.md#sd-card-image-for-qemu).

```sh
make run ROM=$HOME/myrom/build/ROM1.ROM BOARD=raspi3b WINDOW=1
```

For a real card, copy the file to `PIPBOY/ROM1.ROM` on the boot partition. See [BUILD.md](BUILD.md#a-real-card).

## Using Pip-OS from another repository

A ROM project in a repository of its own adds Pip-OS as a git submodule, for example in `external/pip-os`, and fetches it with `git submodule update --init --recursive`. It builds its ROM with `pipos-app.mk`, then calls Pip-OS's own Makefile for the kernel, the card and QEMU:

```sh
make -C external/pip-os <target> BUILD=<absolute folder> ...
```

Pass absolute paths. `make -C` runs in the Pip-OS folder, so a relative path would point inside it. With `ROM=<file>` and `TAPE=none` or `TAPE=<files>`, none of these targets builds the bundled examples, the test ROMs or the conformance ROM.

| Target | What it does |
|---|---|
| `kernel` | `$(BUILD)/pipos.img` and `$(BUILD)/pipos.elf` only |
| `sdimage` | `$(BUILD)/sd.img`, the card for QEMU |
| `run` | Builds the card and boots it in QEMU on this terminal |
| `bootdir DIR=<dir>` | The files of the card for a real one, firmware included |

| Variable | Meaning |
|---|---|
| `BUILD` | Output folder. Use an absolute path outside the Pip-OS tree. |
| `ROM` | The card's `PIPBOY/ROM1.ROM`. `none` leaves it out. The hello example by default. |
| `TAPE` | One or more holotapes for `PIPBOY/HOLO/`, separated by spaces. Each keeps its file name. Two names that differ only in case stop the build, because FAT ignores case. A name that does not end in `.HTP` stops it too, since `holo_enumerate` never lists it. A longer name than 8.3 `NAME.HTP` gets a warning: ROMs see it under a FAT short name such as `LONGNA~1.HTP`. `none` leaves the folder empty. The tape example by default. |
| `CARD_DIR` | A folder whose tree is copied onto the card root after the standard files, such as `content/PIPBOY/DATA/README.TXT`. |
| `BOARD`, `WINDOW` | The QEMU board for `run`, and `WINDOW=1` for the display window |
| `DIR`, `FIRMWARE`, `CLEAN` | The folder for `bootdir`, `FIRMWARE=0` to leave the firmware out, and `CLEAN=1` to remove files an earlier `bootdir` run wrote, see [Running bootdir again](BUILD.md#running-bootdir-again) |

The standard files are `PIPOS.IMG`, `config.txt`, `PIPBOY/PIPOS.CFG`, `PIPBOY/ROM1.ROM`, the `TAPE` files and, for `bootdir`, the firmware. When a file in `CARD_DIR` has the path of a standard file, the build stops and writes nothing. FAT ignores case, so `pipboy/rom1.rom` counts as `PIPBOY/ROM1.ROM`. A folder in `CARD_DIR` that differs from a standard folder only in case also stops the build. `BOOTDIR.LST` at the root of `CARD_DIR`, in any case, stops `sdimage`, `run` and `bootdir`: that name is reserved for the manifest `bootdir` writes there, and deeper paths such as `DATA/BOOTDIR.LST` are fine. Folders with the same name merge, so `CARD_DIR` can add tapes to `PIPBOY/HOLO/`. `CARD_DIR` holds regular files and folders only: a symbolic link, a device, a FIFO or a socket inside it stops the build, and so does a `ROM` or `TAPE` file that is one. A `ROM` or `TAPE` that is a folder stops the build too. `CARD_DIR` itself may be a link to a folder, see [Links and special files](BUILD.md#links-and-special-files). Use `TAPE` for the tapes you build and `CARD_DIR` for files you keep in the repository.

After staging, the build checks the whole card at once, for `sdimage`, `run` and `bootdir` alike. Two paths that differ only in case, such as `NAME.TXT` and `name.txt`, or a file and a folder such as `Data` and `DATA/`, stop it: FAT would keep only one. A ROM opens these files with `file_open`, which takes 8.3 names and upper-cases the path. So case does not matter: `content/data/level1.bin` opens as `/DATA/LEVEL1.BIN`. A longer name, such as `LongLevelName.bin`, is stored under a FAT alias such as `LONGLE~1.BIN`. A ROM can open it only by that alias, which it finds with `dir_list`, so the build warns and names the file. Use 8.3 names for files a ROM reads.

`bootdir` keeps a `PIPBOY/PIPOS.CFG` that is already in `DIR`, because it holds the user's settings.

A complete Makefile for such a project:

```make
PIP_OS     := external/pip-os
BUILD      ?= build
BOARD      ?= raspi2b

PIPOS_SDK  := $(PIP_OS)/sdk
IMAGE      := ROM1.ROM
KIND       := rom
NAME       := MYROM
TITLE      := My ROM
VERSION    := 0.1.0
SRCS       := $(sort $(wildcard src/*.c))
include $(PIPOS_SDK)/pipos-app.mk

PIPOS_MAKE := $(MAKE) --no-print-directory -C $(PIP_OS) BUILD=$(abspath $(BUILD))/pipos
CARD_VARS  := ROM=$(abspath $(PIP_OUT)) TAPE=none CARD_DIR=$(abspath content)

.PHONY: kernel sdimage run bootdir
kernel:
	$(PIPOS_MAKE) kernel

sdimage: all
	$(PIPOS_MAKE) sdimage $(CARD_VARS)

run: all
	$(PIPOS_MAKE) run $(CARD_VARS) BOARD=$(BOARD) WINDOW=$(WINDOW)

bootdir: all
	$(PIPOS_MAKE) bootdir $(CARD_VARS) DIR=$(abspath $(DIR)) FIRMWARE=$(FIRMWARE) CLEAN=$(CLEAN)
```

`$(PIP_OUT)` is the sealed image that `pipos-app.mk` builds. The card lands in `build/pipos/sd.img`. For tests, see [TESTING.md](TESTING.md#testing-a-rom-project).

## Faults

If the ROM touches memory it does not own or runs an undefined or privileged instruction, the kernel stops it. The serial console prints `ev=rom_kill` with the reason and the pc, and the screen shows a line such as `ROM(1) DATA ABORT AT 0x00400140`. The kernel then goes on to its main loop. Look the pc up in `build/<image>.map` or with `arm-none-eabi-addr2line -e build/ROM1.elf`. [BOOT.md](BOOT.md#running-the-rom) has the details.

## Limits today

- A ROM that calls none of `sleep_ms`, the input calls, `file_read` or `holo_enumerate` keeps the kernel from its main-loop work, so script commands stop, `kill` included.
- `sleep_ms` never ends early, but it can run up to 10 ms long: the 100 Hz tick wakes it.
- `ticks_ms` moves in steps of 10 ms.
- `set_time` writes the RTC chip when one answered at boot. Without a chip the time is lost at power-off. See [API.md](API.md#time-sensors-and-power).
- Battery monitoring, sensors other than the clock and PCM streaming are not supported. See [HARDWARE.md](HARDWARE.md#not-supported).
- One board ran a ROM with serial keys as input. The controls, the screen and sound are not validated on real hardware. See [Hardware results](TESTING.md#hardware-results).
