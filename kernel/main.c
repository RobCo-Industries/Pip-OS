/*
 * Pip-OS kernel start-up: hardware, configuration, boot screen, ROM
 * check, the ROM itself, then the main loop.
 */
#include <stdint.h>

#include <robco/alloc.h>
#include <robco/audio.h>
#include <robco/board.h>
#include <robco/boot.h>
#include <robco/console.h>
#include <robco/datetime.h>
#include <robco/fb.h>
#include <robco/gpio.h>
#include <robco/gpiox.h>
#include <robco/i2c.h>
#include <robco/input.h>
#include <robco/irq.h>
#include <robco/klibc.h>
#include <robco/mmu.h>
#include <robco/power.h>
#include <robco/rimg.h>
#include <robco/rng.h>
#include <robco/rtc.h>
#include <robco/tick.h>
#include <robco/timer.h>
#include <robco/uart.h>
#include <robco/uart_mini.h>
#include <robco/umode.h>

#include "bootlines.h"
#include "controls.h"
#include "display.h"
#include "hang.h"
#include "pipos.h"
#include "rescue.h"
#include "slot_backend.h"
#include "sound_table.h"
#include "storage.h"
#include "sys.h"
#include "sysabi.h"

/* State the script command "state" reports. */
static int ready_flag;
static int rom_loaded;
static input_script_reply_t *dump_reply;
/* The push of the list knob since power-on, for the rescue check. */
static pipos_rescue_hold_t push_hold;
/* The rescue screen while it shows, else NULL. */
static pipos_rescue_t *rescue_cur;
static const pipos_rescue_info_t *rescue_info;
static unsigned rescue_act;

static const char *mode_name(uint32_t mode)
{
    switch (mode) {
    case 0x13: return "svc";
    case 0x1a: return "hyp";
    default:   return "other";
    }
}

static void start_display(void)
{
    int rc = mmu_init();

    if (rc != 0) {
        pipos_panic("mmu_init failed");
    }
    mmu_enable();
    k_printf("@RC stage=" PIPOS_STAGE " ev=mmu on=%d\n", mmu_enabled());

    if (fb_init(640, 480, 32) != 0) {
        pipos_panic("framebuffer init failed");
    }
    if (console_init(CONSOLE_SCHEME_GREEN) != 0) {
        pipos_panic("console init failed");
    }
}

static void start_heap(void)
{
    void *base;
    size_t size = robco_heap_slot(&base);

    if (size == 0) {
        pipos_panic("no heap region");
    }
    k_heap_init(base, size);
    k_printf("@RC stage=" PIPOS_STAGE " ev=heap base=0x%08x size=%u\n",
             (unsigned)(uintptr_t)base, (unsigned)size);
}

static void start_tick(void)
{
    irq_init();
    if (tick_init(PIPOS_TICK_HZ) != 0) {
        pipos_panic("tick init failed");
    }
    irq_cpu_enable();
    k_printf("@RC stage=" PIPOS_STAGE " ev=tick hz=%u\n", (unsigned)tick_hz());
}

static void dump_char(char c)
{
    char s[2] = { c, '\0' };

    dump_reply->write(s);
}

/* The umode_request_kill() reason of the kill script command. */
#define PIPOS_KILL_SCRIPT 1

/*
 * Project commands on the script channel: dump, state, rtc, kill,
 * screen [off|on|light], panic <reason>, and tftdump and holo in test
 * builds. screen reads or sets the screen state and replies state=<name>.
 */
static int script_command(int argc, char *argv[], input_script_reply_t *reply, void *ctx)
{
    static char why[PIPOS_LINE_MAX];
    k_heap_stats_t heap;
    char line[64];
    size_t n = 0;
    int i;

    (void)ctx;
    /* After ev=halt only the power button acts: no project command runs. */
    if (pipos_input_halt_wait()) {
        reply->reason = "halted";
        return -1;
    }
    if (k_strcmp(argv[0], "dump") == 0 && argc == 1) {
        dump_reply = reply;
        console_dump(dump_char);
        return 0;
    }
    if (k_strcmp(argv[0], "state") == 0 && argc == 1) {
        k_heap_stats(&heap);
        k_snprintf(line, sizeof(line), "ready=%d rom=%d heap_free=%u files=%u holo=%d slot=%s\n",
                   ready_flag, rom_loaded, (unsigned)heap.free, pipos_storage_open_count(),
                   pipos_holo_running(), pipos_slot_state_name());
        reply->write(line);
        return 0;
    }
    /* Reads the clock chip itself, not the software clock. */
    if (k_strcmp(argv[0], "rtc") == 0 && argc == 1) {
        datetime_t dt;
        char iso[DT_ISO_SIZE];
        int rc = rtc_present() ? rtc_get(&dt) : RTC_ERR_ABSENT;

        if (rc != 0 || dt_format_iso(&dt, iso, sizeof(iso)) <= 0) {
            k_snprintf(line, sizeof(line), "rc=%d time=none\n", rc);
        } else {
            k_snprintf(line, sizeof(line), "rc=0 time=%s\n", iso);
        }
        reply->write(line);
        return 0;
    }
    /* Ends the innermost running image, as a watchdog would. */
    if (k_strcmp(argv[0], "kill") == 0 && argc == 1) {
        umode_request_kill(PIPOS_KILL_SCRIPT);
        return 0;
    }
    if (k_strcmp(argv[0], "screen") == 0) {
        static const char *const names[] = { "off", "on", "light" }; /* by PIP_SCREEN_ value */
        int s;

        if (argc == 2) {
            for (s = 0; s < 3 && k_strcmp(argv[1], names[s]) != 0; s++) {
            }
            if (s == 3) {
                reply->reason = "bad screen state";
                return -1;
            }
            pipos_gfx_screen_set(s);
        } else if (argc != 1) {
            reply->reason = "bad screen state";
            return -1;
        }
        k_snprintf(line, sizeof(line), "state=%s\n", names[pipos_gfx_screen()]);
        reply->write(line);
        return 0;
    }
    /* Test builds: the panel transcript since tft_init(). */
    if (k_strcmp(argv[0], "tftdump") == 0 && argc == 1 && pipos_display_dump(reply) == 0) {
        return 0;
    }
#ifdef PIPOS_HOLO_TEST
    /* Test builds: drives the RAM slot backend, see slot_test.c. */
    if (k_strcmp(argv[0], "holo") == 0) {
        return pipos_slot_test_command(argc, argv, reply);
    }
#endif
#ifdef PIPOS_XPAD_TEST
    /* Test builds: QEMU's expander always answers, so a test makes it lost. */
    if (k_strcmp(argv[0], "xpad") == 0 && argc == 2) {
        int rc;

        if (k_strcmp(argv[1], "detach") == 0) {
            rc = gpiox_detach(PIPOS_XPAD_CHIP);
        } else if (k_strcmp(argv[1], "attach") == 0) {
            rc = gpiox_attach(PIPOS_XPAD_CHIP, PIPOS_XPAD_ADDR);
        } else {
            reply->reason = "bad xpad command";
            return -1;
        }
        k_snprintf(line, sizeof(line), "rc=%d\n", rc);
        reply->write(line);
        return 0;
    }
#endif
    if (k_strcmp(argv[0], "panic") == 0 && argc >= 2) {
        for (i = 1; i < argc; i++) {
            n += (size_t)k_snprintf(why + n, sizeof(why) - n, "%s%s", i > 1 ? " " : "",
                                    argv[i]);
            if (n >= sizeof(why)) {
                break;
            }
        }
        pipos_panic(why);
    }
    reply->reason = "unknown command";
    return -1;
}

/* `i2c` is the result of start_i2c(). */
static void start_input(int i2c)
{
    int mini = uart_mini_init(115200);
    int gpio = 0;
    int serial;
    int script = INPUT_ERR_NO_UART;
    int xpad;
    int xmode;
    char xmode_s[8];

    /* input_init() sets INPUT_DROP_NEWEST: choose the policy after it. */
    input_init();
    input_set_overflow(INPUT_DROP_OLDEST);
    _Static_assert(PIP_DIAL_LIST == 0 && PIP_DIAL_SUB == 1 && PIP_DIAL_TUNE == 2 &&
                   PIPOS_CTL_DIAL_VOLUME == 3, "the order of the dials is their index");
    gpio = input_gpio_add_dial(PIPOS_PIN_LIST_A, PIPOS_PIN_LIST_B, PIPOS_PIN_LIST_PUSH,
                               PIPOS_LIST_PER_DETENT);
    if (gpio == 0) {
        gpio = input_gpio_add_dial(PIPOS_PIN_SUB_A, PIPOS_PIN_SUB_B, INPUT_GPIO_NO_PIN,
                                   PIPOS_SUB_PER_DETENT);
    }
    if (gpio == 0) {
        gpio = input_gpio_add_dial(PIPOS_PIN_TUNE_A, PIPOS_PIN_TUNE_B, INPUT_GPIO_NO_PIN,
                                   PIPOS_TUNE_PER_DETENT);
    }
    if (gpio == 0) {
        gpio = input_gpio_add_dial(PIPOS_PIN_VOL_A, PIPOS_PIN_VOL_B, INPUT_GPIO_NO_PIN,
                                   PIPOS_VOL_PER_DETENT);
    }
    if (gpio == 0) {
        gpio = input_gpio_start(PIPOS_TICK_HZ, PIPOS_DEBOUNCE_MS);
    }
    /* The rescue check needs the push as it was at power-on. A read changes no state. */
    pipos_rescue_hold_start(&push_hold, gpio == 0 && gpio_read(PIPOS_PIN_LIST_PUSH) == 0);
    serial = input_serial_start(INPUT_SERIAL_MAIN);
    input_script_set_handler(script_command, NULL);
    if (mini == 0) {
        script = input_script_start();
    }
    if (script == 0) {
        uart_mini_puts("ready\n");
    }
    /*
     * The control expander, looked for once. Each call runs also when one
     * before it failed: the start then finds no chip. The start reads the
     * port at once, so the selector's position at power-on is known here.
     */
    (void)gpiox_attach(PIPOS_XPAD_CHIP, PIPOS_XPAD_ADDR);
    (void)input_gpiox_add_switch(PIPOS_XPIN_MODE, PIP_MODE_COUNT);
    (void)input_gpiox_add_button(PIPOS_XPIN_LIGHT, INPUT_KEY_LIGHT);
    (void)input_gpiox_add_button(PIPOS_XPIN_POWER, INPUT_KEY_POWER);
    xpad = input_gpiox_start(PIPOS_XPAD_CHIP, PIPOS_XPAD_PERIOD_MS, PIPOS_XPAD_DEBOUNCE_MS);
    if (xpad == 0) {
        pipos_input_controls_found();
        pipos_input_mode_boot();
    }
    pipos_input_xpad_status(input_gpiox_status());
    xmode = pipos_input_mode();
    if (xmode == PIPOS_CTL_MODE_NONE) {
        k_snprintf(xmode_s, sizeof(xmode_s), "none");
    } else {
        k_snprintf(xmode_s, sizeof(xmode_s), "%d", xmode);
    }
    k_printf("@RC stage=" PIPOS_STAGE " ev=input gpio=%d dials=4 serial=%d mini=%d script=%d "
             "expander=%s addr=0x%02x mode=%s\n",
             gpio, serial, mini, script,
             xpad == 0 ? "ok" : (i2c != 0 ? "bus" : "absent"), PIPOS_XPAD_ADDR, xmode_s);
}

static void start_audio(void)
{
    int rc = audio_init();

    /*
     * A probe or pin error still leaves the trace backend, which plays every
     * sound. The spec sets PIP_HW_AUDIO when the sound calls can play, so the
     * backend decides, not rc.
     */
    pipos_audio_driver_result(k_strcmp(audio_backend(), "none") != 0);

    k_printf("@RC stage=" PIPOS_STAGE " ev=audio_init rc=%d backend=%s probe=%s\n", rc,
             audio_backend(), audio_probe_name(audio_probe_result()));
}

/* The bus belongs to more than the clock, so it starts on its own. */
static int start_i2c(void)
{
    return i2c_init(100000);
}

/* `i2c` is the result of start_i2c(). */
static void start_clock(int i2c)
{
    datetime_t now;
    char iso[DT_ISO_SIZE];
    const char *rtc = "absent";

    if (i2c == 0 && rtc_init() == 0) {
        rtc = "present";
    }
    if (clock_get(&now) == 0 && dt_format_iso(&now, iso, sizeof(iso)) > 0) {
        k_printf("@RC stage=" PIPOS_STAGE " ev=clock rtc=%s time=%s\n", rtc, iso);
    } else {
        k_printf("@RC stage=" PIPOS_STAGE " ev=clock rtc=%s time=unset\n", rtc);
    }
}

/*
 * The system sound: the rest ramp, then the soft beep if beep is on.
 * Returns 1 when the ramp played. If the ramp fails, it prints ev=sound and
 * returns 0: the boot goes on as with the system sound off.
 */
static int start_sound(int beep)
{
    int rc = audio_rest_mid();

    if (rc != 0) {
        k_printf("@RC stage=" PIPOS_STAGE " ev=sound rc=%d\n", rc);
        return 0;
    }
    audio_wait();
    if (beep) {
        audio_play_pcm(sound_beep, SOUND_BEEP_LEN, SOUND_RATE_HZ, 0);
    }
    return 1;
}

/* Returns 1 when the system sound runs. */
static int apply_settings(const pipos_settings_t *s)
{
    console_set_scheme(s->scheme);
    pipos_audio_start_levels(s->volume, s->levels); /* the gain of an sfx play */
    pipos_screen_delay(s->line_delay_ms);
    pipos_screen_typing(s->char_delay_ms);
    if (s->system_sound && start_sound(s->beep)) {
        return 1;
    }
    if (s->beep) {
        audio_beep();
    }
    return 0;
}

/*
 * Returns the rimg_err_t code of the ROM. preloaded: the result of a pipos_rom_check() that already ran, so the
 * ROM is not read twice; NULL loads it here.
 */
static int boot_screen(int card, loader_result_t *res, const int *preloaded)
{
    char line[PIPOS_LINE_MAX];
    char name[PIPOS_ROM_NAME_MAX + 1];
    unsigned i;
    int rc;

    for (i = 0; pipos_boot_head[i] != NULL; i++) {
        if (i == 1) {
            pipos_screen_note_next();
        }
        pipos_screen_line(pipos_boot_head[i]);
    }
    pipos_holo_line(pipos_holo_count(card), line, sizeof(line));
    pipos_screen_line(line);

    rc = preloaded != NULL ? pipos_rom_report(card, *preloaded, res) : pipos_rom_load(card, res);
    if (rc == RIMG_OK) {
        pipos_fmt_name(res->hdr->name, sizeof(res->hdr->name), name, sizeof(name), 1);
        pipos_rom_line(name, res->hdr->image_version, line, sizeof(line));
    } else {
        pipos_rom_error_line(card, rc, line, sizeof(line));
    }
    pipos_screen_line(line);

    for (i = 0; pipos_boot_tail[i] != NULL; i++) {
        if (pipos_boot_tail[i + 1] == NULL) {
            pipos_screen_last_next();
        }
        pipos_screen_line(pipos_boot_tail[i]);
    }
    return rc;
}

static const char *source_name(unsigned source)
{
    switch (source) {
    case INPUT_SRC_GPIO:   return "gpio";
    case INPUT_SRC_SERIAL: return "serial";
    case INPUT_SRC_SCRIPT: return "script";
    case INPUT_SRC_GPIOX:  return "gpiox";
    default:               return "other";
    }
}

static void rescue_draw(void);

/* The list knob on the rescue screen: a turn moves the mark, a push chooses. */
static void rescue_event(const input_event_t *ev)
{
    uint8_t sel = rescue_cur->sel;
    uint8_t armed = rescue_cur->armed;

    if (ev->type == INPUT_EV_DIAL && ev->code == PIP_DIAL_LIST) {
        pipos_rescue_turn(rescue_cur, ev->value);
    } else if (ev->type == INPUT_EV_KEY && ev->code == INPUT_KEY_DIAL_PUSH &&
               (ev->value == INPUT_PRESS || ev->value == INPUT_RELEASE)) {
        rescue_act = pipos_rescue_push(rescue_cur, ev->source == INPUT_SRC_GPIO,
                                       ev->value);
    }
    if (rescue_act == PIPOS_RESCUE_ACT_NONE &&
        (sel != rescue_cur->sel || armed != rescue_cur->armed)) {
        rescue_draw();
    }
}

static void report_event(const input_event_t *ev)
{
    const char *name;

    if (ev->type == INPUT_EV_KEY && ev->code == INPUT_KEY_DIAL_PUSH &&
        (ev->value == INPUT_PRESS || ev->value == INPUT_RELEASE)) {
        pipos_rescue_hold_key(&push_hold, ev->source == INPUT_SRC_GPIO, ev->value);
    }
    if (rescue_cur != NULL && rescue_act == PIPOS_RESCUE_ACT_NONE) {
        rescue_event(ev);
    }
    pipos_input_event(ev);
    if (ev->type == INPUT_EV_KEY) {
        name = input_key_name(ev->code);
        k_printf("@RC stage=" PIPOS_STAGE " ev=key type=key src=%s code=%s value=%d\n",
                 source_name(ev->source), name != NULL ? name : "unknown", (int)ev->value);
    } else if (ev->type == INPUT_EV_DIAL) {
        k_printf("@RC stage=" PIPOS_STAGE " ev=key type=dial src=%s code=%u value=%d\n",
                 source_name(ev->source), (unsigned)ev->code, (int)ev->value);
    } else if (ev->type == INPUT_EV_SWITCH) {
        k_printf("@RC stage=" PIPOS_STAGE " ev=key type=switch src=%s code=%u value=%d\n",
                 source_name(ev->source), (unsigned)ev->code, (int)ev->value);
    } else {
        k_printf("@RC stage=" PIPOS_STAGE " ev=key type=char src=%s code=%u value=%d\n",
                 source_name(ev->source), (unsigned)ev->code, (int)ev->value);
    }
}

static uint32_t poll_passes;

uint32_t pipos_poll_passes(void)
{
    return poll_passes;
}

/*
 * Reports the events that wait now, at most one full queue of them. Events
 * that arrive while these are taken wait for the next pass, so a steady
 * stream of input cannot keep the group polls from running.
 */
static void take_events(void)
{
    input_event_t ev;
    unsigned n;

    for (n = 0; n < INPUT_QUEUE_LEN && input_poll(&ev); n++) {
        report_event(&ev);
    }
}

/*
 * First the waiting events, then the group polls: a poll that acts on time
 * must not run while an older event still waits. main_loop() keeps the
 * same order.
 */
void pipos_poll(void)
{
    poll_passes++;
    pipos_hang_mark();
    audio_poll();
    take_events();
    pipos_sys_poll();
}

/*
 * First the waiting events, then the group polls: a poll that acts on time
 * must not run while an older event still waits. pipos_poll() keeps the
 * same order.
 */
static void main_loop(void)
{
    input_event_t ev;

    /* With no ROM, the rule is armed here; after a ROM it watches the kernel again. */
    pipos_hang_watch(PIPOS_HANG_RUN_KERNEL);
    for (;;) {
        pipos_hang_mark();
        if (input_wait(&ev, 20)) {
            report_event(&ev);
            take_events();
        }
        audio_poll();
        pipos_sys_poll();
    }
}

/*
 * Reads one word before any image runs, so a generator that still warms
 * up delays the boot, not the ROM. Waits at most RNG_TIMEOUT_US from the
 * start of the generator, in steps of at most 100 ms with a sound poll
 * after each. The word is dropped: no marker carries it.
 */
static void check_rng(uint64_t start_us)
{
    uint64_t begin = timer_now_us();
    uint64_t before;
    uint64_t end;
    uint32_t word;
    uint32_t step;
    int rc;

    for (;;) {
        before = timer_now_us();
        step = pipos_rng_boot_step_us(start_us, before);
        rc = rng_u32_within(&word, step);
        if (pipos_rng_boot_done(rc, step, before, timer_now_us())) {
            break;
        }
        pipos_dsound_poll();
    }
    end = timer_now_us();
    k_printf("@RC stage=" PIPOS_STAGE " ev=rng rc=%d us=%u wait_us=%u\n", rc,
             (unsigned)(end - start_us), (unsigned)(end - begin));
}

/*
 * The GPIO backend reports a push held since power-on only when its
 * stuck-line guard ends. A ROM that starts before then would get that
 * press as a live one. So the first ROM waits for the guard, at most twice
 * its length, and the image start then takes the press as dead. The usual
 * polls run meanwhile. With the backend off or stuck there is no wait.
 */
static void wait_input_guard(void)
{
    uint32_t start = tick_ms();

    while (pipos_ctl_guard_wait(input_gpio_status(), tick_ms() - start,
                                2 * INPUT_GPIO_GUARD_MS)) {
        pipos_poll();
    }
}

/*
 * The rescue check, after the card and PIPOS.CFG. It waits for the GPIO
 * guard as the first ROM always did, takes the waiting events, then asks
 * whether the push was held from power-on until now. Reading the pin
 * changes nothing, so the dials stay on for the rest of the boot.
 */
static int rescue_check(void)
{
    wait_input_guard();
    pipos_poll();
    return pipos_rescue_held(&push_hold, input_gpio_status() == INPUT_GPIO_ACTIVE,
                             gpio_read(PIPOS_PIN_LIST_PUSH) == 0);
}

/*
 * Writes the text to the console and the panel's buffer. With the screen
 * off or in the light, it stays hidden as pipos_screen_ready() keeps it:
 * the next change to on shows the current text.
 */
static void rescue_draw(void)
{
    static char text[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    const char *lines[PIPOS_RESCUE_LINES];
    unsigned n = pipos_rescue_lines(rescue_cur, rescue_info, text);
    unsigned i;

    console_clear();
    for (i = 0; i < n; i++) {
        console_puts(text[i]);
        console_putc('\n');
        lines[i] = text[i];
    }
    if (pipos_gfx_screen() == PIP_SCREEN_ON) {
        pipos_display_text(lines, n);
    } else {
        pipos_display_set_text(lines, n);
        pipos_gfx_cover();
    }
}

static pipos_rescue_t rescue;

/*
 * Draws the screen. rescue_loop() then runs it. The events queued before
 * it are taken first with no screen open: the power button and the
 * flashlight act as usual, but no old turn or push reaches a row. Only
 * the pin of the push, read after those events, decides whether the rows
 * wait for a release: the reason the screen opened and a key of another
 * source have no say. With the GPIO backend off the pin decides nothing.
 */
static void rescue_show(unsigned why, int rom_ok, const pipos_rescue_info_t *info)
{
    take_events();
    pipos_rescue_open(&rescue, why, rom_ok,
                      input_gpio_status() == INPUT_GPIO_ACTIVE &&
                      gpio_read(PIPOS_PIN_LIST_PUSH) == 0);
    rescue_cur = &rescue;
    rescue_info = info;
    rescue_act = PIPOS_RESCUE_ACT_NONE;
    pipos_screen_typing(0);
    rescue_draw();
}

/*
 * The rescue screen: a loop of the main context that polls as the main
 * loop does, so the hang rule sees progress for as long as it shows. It
 * arms the rule and starts the chip's watchdog, as the idle loop does.
 * The power button, the flashlight, the volume wheel and the selector act
 * as with no image. Returns the action of the chosen row.
 */
static unsigned rescue_loop(void)
{
    input_event_t ev;

    pipos_hang_watch(PIPOS_HANG_RUN_KERNEL);
    while (rescue_act == PIPOS_RESCUE_ACT_NONE) {
        pipos_hang_mark();
        if (input_wait(&ev, 20)) {
            report_event(&ev);
            take_events();
        }
        audio_poll();
        pipos_sys_poll();
    }
    rescue_cur = NULL;
    return rescue_act;
}

/* The Restart row: the restart of the power call. Never returns. */
static void rescue_restart(void)
{
    k_printf("@RC stage=" PIPOS_STAGE " ev=reboot source=rescue\n");
    uart_flush();
    power_reboot();
}

static void rescue_info_fill(pipos_rescue_info_t *info, int card, int rc,
                             const loader_result_t *res, char *name, size_t name_size)
{
    info->card = card;
    info->rom_rc = rc;
    info->rom_name = NULL;
    info->rom_version = 0;
    if (rc == RIMG_OK) {
        pipos_fmt_name(res->hdr->name, sizeof(res->hdr->name), name, name_size, 1);
        info->rom_name = name;
        info->rom_version = res->hdr->image_version;
    }
    pipos_config_status(&info->cfg, &info->levels, &info->levels_why);
}

void robco_main(void)
{
    const robco_board_t *b = board_get();
    pipos_settings_t settings;
    loader_result_t res;
    int card;
    int rom;
    int sound;
    int i2c;
    uint64_t rng_start;
    pipos_rescue_info_t info;
    char name[PIPOS_ROM_NAME_MAX + 1];
    const int *preloaded = NULL;
    int rom_rc = RIMG_OK;
    unsigned act;

    uart_init(115200);
    k_printf("\n@RC stage=" PIPOS_STAGE " ev=boot midr=0x%08x soc=%s base=0x%08x "
             "board_rev=0x%08x mem=0x%08x entry_mode=%s\n",
             (unsigned)b->midr, b->soc_name, (unsigned)b->periph_base,
             (unsigned)b->board_rev, (unsigned)b->mem_size,
             mode_name(robco_boot_args()->entry_mode));
    /* The raw PM_RSTS. Its meaning per value is not specified yet. */
    k_printf("@RC stage=" PIPOS_STAGE " ev=reset rsts=0x%08x\n", (unsigned)power_reset_status());
    /* The generator warms up during the rest of the boot. */
    rng_init();
    rng_start = timer_now_us();

    start_display();
    start_heap();
    start_tick();
    i2c = start_i2c();
    start_input(i2c);
    start_audio();
    start_clock(i2c);

    card = pipos_card_mount();
    pipos_config_load(card, &settings);
    sound = apply_settings(&settings);
    /* The ramp and its wait ended: the rest level is the midpoint. */
    pipos_audio_rest_result(sound);
    pipos_dsound_start(sound);
    pipos_display_start(&settings);
    pipos_slot_start(settings.holo_slot);
    pipos_sys_init();
    pipos_input_settings(&settings);
    pipos_hang_start(settings.hang_ms, settings.hw_watchdog);

    if (rescue_check()) {
        /* One read: boot_screen() reports this result, good or bad. */
        rom_rc = pipos_rom_check(card, &res);
        preloaded = &rom_rc;
        /* A ROM that fails opens the screen below, with why=rom, after its lines. */
        if (rom_rc == RIMG_OK) {
            k_printf("@RC stage=" PIPOS_STAGE " ev=rescue why=control\n");
            rescue_info_fill(&info, card, rom_rc, &res, name, sizeof(name));
            rescue_show(PIPOS_RESCUE_WHY_CONTROL, 1, &info);
            act = rescue_loop();
            if (act == PIPOS_RESCUE_ACT_RESTART) {
                rescue_restart();
            }
            if (act == PIPOS_RESCUE_ACT_DEFAULTS) {
                /* PIPOS.CFG stays: it describes the wiring. Only the stored levels go. */
                pipos_config_no_levels(&settings);
                pipos_audio_start_levels(settings.volume, settings.levels);
                pipos_start_flags_set(PIP_START_DEFAULTS);
            }
            /* The boot goes on: the rule sleeps again until the ROM starts. */
            pipos_hang_sleep();
            /* Off or in the light, the panel keeps its frame: the next on shows the text. */
            console_clear();
            if (pipos_gfx_screen() == PIP_SCREEN_ON) {
                pipos_display_text(NULL, 0);
            } else {
                pipos_display_set_text(NULL, 0);
                pipos_gfx_cover();
            }
            pipos_screen_typing(settings.char_delay_ms);
        }
    }

    rom_rc = boot_screen(card, &res, preloaded);
    rom = rom_rc == RIMG_OK;
    pipos_screen_end(rom);
    check_rng(rng_start);
    pipos_screen_typing(0); /* later lines, a fault for one, appear at once */
    rom_loaded = rom;
    if (rom) {
        wait_input_guard();
        pipos_dsound_jump();
        pipos_rom_run(&res);
        pipos_dsound_rom_ended();
    } else {
        /* A missing or damaged ROM: the screen opens by itself, Restart only. */
        k_printf("@RC stage=" PIPOS_STAGE " ev=rescue why=rom\n");
        rescue_info_fill(&info, card, rom_rc, &res, name, sizeof(name));
        rescue_show(PIPOS_RESCUE_WHY_ROM, 0, &info);
    }
    ready_flag = 1;
    pipos_dsound_poll();
    k_printf("@RC stage=" PIPOS_STAGE " ev=ready rom=%d\n", rom);
    if (!rom) {
        (void)rescue_loop();
        rescue_restart();
    }
    main_loop();
}
