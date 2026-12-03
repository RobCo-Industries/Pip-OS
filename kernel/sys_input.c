/*
 * The input group: read_buttons, read_dial, poll_event, wait_event and
 * read_mode (0x10-0x14). main.c hands every RobCo-Core event it takes to
 * pipos_input_event(). controls.c holds the rules of the list push, the
 * mode selector and the development keys; input_events.c keeps the queue.
 * read_buttons asks RobCo-Core's held-key state and read_dial its dial
 * totals; both stay right when RobCo-Core's own queue drops events. The
 * flashlight and power buttons change the screen state here, and a power
 * button held its hold time halts.
 * See docs/API.md.
 */
#include <robco/input.h>
#include <robco/klibc.h>
#include <robco/power.h>
#include <robco/tick.h>
#include <robco/timer.h>
#include <robco/uart.h>

#include "controls.h"
#include "input_events.h"
#include "pipos.h"
#include "sys.h"
#include "sysabi.h"

static pipos_input_state_t state;
static int image_running;
static int holotape_running;
static int tape_to_rom;     /* a holotape ends: its slot events go to the ROM */
static int controls_found;  /* the control expander answered at boot */
static int xpad_status;     /* the expander's status at the last poll */

/* The control state. No image hook resets the kept mode or the totals. */
static struct {
    pipos_ctl_push_t push;
    pipos_ctl_power_t power;
    int mode;                           /* the kept mode, PIPOS_CTL_MODE_NONE before one */
    int seen_switch;                    /* the library position last acted on */
    int32_t key_total[INPUT_DIAL_COUNT]; /* detents the development keys made */
    uint32_t long_push_ms;
    uint32_t power_hold_ms;
    uint32_t power_restart_ms;          /* 0 until the settings: a hold then halts at once */
    unsigned volume_step;
    int32_t wheel_seen;                 /* the wheel's total at the last look */
    pipos_ctl_mode_timer_t mode_timer;  /* a new position ends a running holotape */
} ctl = {
    .mode = PIPOS_CTL_MODE_NONE,
    .seen_switch = INPUT_SWITCH_NONE,
    .long_push_ms = PIP_LONG_PUSH_MS,
    .power_hold_ms = PIP_POWER_HOLD_MS,
    .volume_step = PIP_VOLUME_STEP,
};

void pipos_input_settings(const pipos_settings_t *s)
{
    ctl.long_push_ms = s->long_push_ms;
    ctl.power_hold_ms = s->power_hold_ms;
    ctl.power_restart_ms = s->power_restart_ms;
    ctl.volume_step = s->volume_step;
}

int pipos_input_mode(void)
{
    return ctl.mode;
}

void pipos_input_controls_found(void)
{
    controls_found = 1;
}

int pipos_input_controls(void)
{
    return controls_found;
}

void pipos_input_xpad_status(int status)
{
    xpad_status = status;
}

/* The stamp of an event of age 0, now. */
static uint32_t stamp_now(void)
{
    return pipos_input_stamp(&state, 0, 0, tick_ms());
}

/* An event for the running image. With no image running it goes nowhere. */
static void queue_event(uint32_t type, uint32_t code, int32_t value, uint32_t t_ms)
{
    if (image_running) {
        pipos_input_queue_push(&state, type, code, value, t_ms);
    }
}

/*
 * A button changes the screen state: the next state is set and shown, the
 * marker prints, and the running image gets PIP_SYSEV_SCREEN.
 */
static void screen_by(unsigned cause, uint32_t t_ms)
{
    static const char *const names[] = { "off", "on", "light" }; /* by PIP_SCREEN_ value */
    unsigned next = pipos_ctl_screen_next((unsigned)pipos_gfx_screen(), cause);

    pipos_gfx_screen_set((int)next);
    k_printf("@RC stage=" PIPOS_STAGE " ev=control what=screen value=%s\n",
             next < 3 ? names[next] : "?");
    queue_event(PIP_EV_SYSTEM, PIP_SYSEV_SCREEN, (int32_t)next, t_ms);
}

/*
 * One control event: the push, a dial, the mode selector or one of the two
 * buttons. The flashlight acts at each press, from any source, and keeps
 * no state. The power button has one owner per press, as the push has.
 */
static void take(unsigned source, unsigned type, unsigned code, int32_t value, uint32_t t_ms)
{
    pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX];
    unsigned n;
    unsigned i;

    if (type == INPUT_EV_KEY && code == INPUT_KEY_DIAL_PUSH) {
        n = pipos_ctl_push_key(&ctl.push, source, value, t_ms, ctl.long_push_ms, out);
        for (i = 0; i < n; i++) {
            queue_event(PIP_EV_BUTTON, PIP_BTN_PUSH, out[i].value, out[i].time_ms);
        }
    } else if (type == INPUT_EV_KEY && code == INPUT_KEY_LIGHT) {
        if (pipos_ctl_light_key(value)) {
            screen_by(PIPOS_CTL_BY_LIGHT, t_ms);
        }
    } else if (type == INPUT_EV_KEY && code == INPUT_KEY_POWER) {
        if (pipos_ctl_power_key(&ctl.power, source, value, t_ms, ctl.power_hold_ms) ==
            PIPOS_CTL_POWER_CLICK) {
            screen_by(PIPOS_CTL_BY_POWER_CLICK, t_ms);
        }
    } else if (type == INPUT_EV_DIAL && pipos_ctl_dial_passes(code, value)) {
        queue_event(PIP_EV_DIAL, code, value, t_ms);
    } else if (type == INPUT_EV_SWITCH && code == 0) {
        if (pipos_ctl_mode_take(&ctl.mode, value)) {
            k_printf("@RC stage=" PIPOS_STAGE " ev=control what=mode value=%d\n", ctl.mode);
            queue_event(PIP_EV_MODE, 0, ctl.mode, t_ms);
            pipos_ctl_mode_timer_changed(&ctl.mode_timer, image_running && holotape_running,
                                         t_ms);
        }
    }
}

/* The library's held state of the push. */
static int push_lib_down(void)
{
    return input_key_down(INPUT_KEY_DIAL_PUSH) != 0;
}

/* The library's held state of the power button. */
static int power_lib_down(void)
{
    return input_key_down(INPUT_KEY_POWER) != 0;
}

/*
 * A library switch position the kernel has not seen lost its event: it is
 * taken as if the event had come. A mode key marks the library's position
 * as seen, so the older position never replaces the key's mode.
 */
static void sync_switch(void)
{
    int pos = input_switch_pos(0);

    if (pipos_ctl_switch_seen(&ctl.seen_switch, pos)) {
        take(INPUT_SRC_GPIO, INPUT_EV_SWITCH, 0, pos, stamp_now());
    }
}

/*
 * Called when no event waits in the library's queue: the push repairs of
 * pipos_ctl_push_repair(), the power button's of pipos_ctl_power_repair(),
 * then the switch.
 */
/*
 * The selector's position at power-on, before the boot text. No image
 * runs, so no event is queued. The library also queued the switch event
 * of its first read: the first pass takes it, and pipos_ctl_mode_take()
 * returns 0 for the same position.
 */
void pipos_input_mode_boot(void)
{
    sync_switch();
}

static void sync_with_library(void)
{
    pipos_ctl_ev_t out;
    uint32_t t = stamp_now();

    if (pipos_ctl_push_repair(&ctl.push, push_lib_down(), t, &out)) {
        queue_event(PIP_EV_BUTTON, PIP_BTN_PUSH, out.value, out.time_ms);
    }
    pipos_ctl_power_repair(&ctl.power, power_lib_down(), t);
    sync_switch();
}

static void wheel_look(void);

/*
 * An image start or end, after the waiting input: see
 * pipos_ctl_push_image_change(). A wheel turn that waited moves the master
 * here, with no image running, so no image gets its event. A power button
 * that is down stays down: the controls work the same whatever runs, so
 * its click goes to the image that runs at its release. Only its repairs
 * run here.
 */
static void image_change(void)
{
    uint32_t t = stamp_now();

    pipos_ctl_push_image_change(&ctl.push, push_lib_down(), t, ctl.long_push_ms);
    pipos_ctl_power_repair(&ctl.power, power_lib_down(), t);
    sync_switch();
    wheel_look();
}

void pipos_input_event(const input_event_t *ev)
{
    uint32_t t = pipos_input_stamp(&state, ev->t_ms, timer_now_ms(), tick_ms());
    pipos_ctl_alias_t a;

    switch (pipos_ctl_alias(ev, &a)) {
    case PIPOS_CTL_ALIAS_DROP:
        return;
    case PIPOS_CTL_ALIAS_PASS:
        if (ev->type == INPUT_EV_SWITCH && ev->code == 0) {
            (void)pipos_ctl_switch_seen(&ctl.seen_switch, ev->value);
        }
        take(ev->source, ev->type, ev->code, ev->value, t);
        return;
    default:
        break;
    }
    if (a.type == INPUT_EV_DIAL) {
        if (a.code < INPUT_DIAL_COUNT) {
            ctl.key_total[a.code] += a.value;
        }
        take(ev->source, INPUT_EV_DIAL, a.code, a.value, t);
    } else if (a.type == INPUT_EV_SWITCH) {
        /*
         * The queue drops its oldest events first, so a switch event it
         * dropped is older than this key: the library's position is seen.
         */
        (void)pipos_ctl_switch_seen(&ctl.seen_switch, input_switch_pos(0));
        take(ev->source, INPUT_EV_SWITCH, 0, a.value, t);
    } else if (a.code == INPUT_KEY_DIAL_PUSH) {
        pipos_ctl_ev_t out[PIPOS_CTL_TAP_OUT_MAX];
        unsigned n = a.gesture == PIPOS_CTL_TAP
                         ? pipos_ctl_push_tap(&ctl.push, t, ctl.long_push_ms, out)
                         : pipos_ctl_push_hold(&ctl.push, t, ctl.long_push_ms, out);
        unsigned i;

        for (i = 0; i < n; i++) {
            queue_event(PIP_EV_BUTTON, PIP_BTN_PUSH, out[i].value, out[i].time_ms);
        }
    } else if (a.code == INPUT_KEY_LIGHT) {
        take(ev->source, INPUT_EV_KEY, INPUT_KEY_LIGHT, INPUT_PRESS, t);
    } else if (a.code == INPUT_KEY_POWER) {
        unsigned r = a.gesture == PIPOS_CTL_TAP
                         ? pipos_ctl_power_tap(&ctl.power, t)
                         : pipos_ctl_power_hold(&ctl.power, t, ctl.power_hold_ms);

        if (r == PIPOS_CTL_POWER_CLICK) {
            screen_by(PIPOS_CTL_BY_POWER_CLICK, t);
        }
    }
}

void pipos_input_tape(uint32_t bits)
{
    /* The ROM's queue only: a running holotape never gets PIP_EV_TAPE. */
    if ((image_running && !holotape_running) || tape_to_rom) {
        pipos_input_queue_push(&state, PIP_EV_TAPE, 0, (int32_t)bits, stamp_now());
    }
}

void pipos_input_flush(void)
{
    pipos_input_queue_flush(&state);
}

static int32_t sys_read_buttons(const pipos_sys_ctx_t *ctx, uint32_t a0, uint32_t a1,
                                uint32_t a2, uint32_t a3)
{
    (void)ctx, (void)a0, (void)a1, (void)a2, (void)a3;
    pipos_poll();
    return (int32_t)(pipos_input_buttons(input_key_down) |
                     (ctl.push.key_hold ? PIP_BTN_BIT(PIP_BTN_PUSH) : 0));
}

static int32_t sys_read_dial(const pipos_sys_ctx_t *ctx, uint32_t dial, uint32_t a1, uint32_t a2,
                             uint32_t a3)
{
    uint32_t total;

    (void)ctx, (void)a1, (void)a2, (void)a3;
    pipos_poll();
    if (dial >= PIP_DIAL_COUNT) {
        return -PIP_EINVAL;
    }
    /* Added as unsigned, so the sum wraps. */
    total = (uint32_t)input_dial_total(dial) + (uint32_t)ctl.key_total[dial];
    return (int32_t)pipos_input_dial_deg((int32_t)total);
}

static int32_t sys_read_mode(const pipos_sys_ctx_t *ctx, uint32_t a0, uint32_t a1, uint32_t a2,
                             uint32_t a3)
{
    (void)ctx, (void)a0, (void)a1, (void)a2, (void)a3;
    pipos_poll();
    return ctl.mode == PIPOS_CTL_MODE_NONE ? -PIP_ENODEV : ctl.mode;
}

static int32_t sys_poll_event(const pipos_sys_ctx_t *ctx, uint32_t out, uint32_t a1, uint32_t a2,
                              uint32_t a3)
{
    pip_event_t ev;
    int32_t rc = pipos_user_check_out(ctx, out, sizeof(ev));

    (void)a1, (void)a2, (void)a3;
    if (rc != 0) {
        return rc;
    }
    pipos_poll();
    if (!pipos_input_pop(&state, &ev)) {
        return 0;
    }
    rc = pipos_user_copy_out(ctx, out, &ev, sizeof(ev));
    return rc != 0 ? rc : 1;
}

/*
 * Like sleep_ms: the deadline is on the 1 MHz system timer, so a timeout
 * is never short, and the kernel's main-loop work runs while it waits.
 */
static int32_t sys_wait_event(const pipos_sys_ctx_t *ctx, uint32_t out, uint32_t timeout_ms,
                              uint32_t a2, uint32_t a3)
{
    int forever = timeout_ms == PIP_WAIT_FOREVER;
    uint64_t deadline = 0;
    pip_event_t ev;
    int32_t rc;

    (void)a2, (void)a3;
    if (!forever && timeout_ms > PIP_WAIT_MAX_MS) {
        return -PIP_ERANGE;
    }
    rc = pipos_user_check_out(ctx, out, sizeof(ev));
    if (rc != 0) {
        return rc;
    }
    if (!forever) {
        deadline = pipos_sleep_deadline_us(timer_now_us(), timeout_ms);
    }
    for (;;) {
        pipos_poll();
        if (pipos_input_pop(&state, &ev)) {
            rc = pipos_user_copy_out(ctx, out, &ev, sizeof(ev));
            return rc != 0 ? rc : 1;
        }
        if (!forever && (timeout_ms == 0 || timer_expired(deadline))) {
            return -PIP_ETIMEDOUT;
        }
        __asm__ volatile("wfi");
    }
}

static const pipos_sys_entry_t input_calls[] = {
    PIPOS_SYS_ENTRY(INPUT, READ_BUTTONS, sys_read_buttons),
    PIPOS_SYS_ENTRY(INPUT, READ_DIAL, sys_read_dial),
    PIPOS_SYS_ENTRY(INPUT, POLL_EVENT, sys_poll_event),
    PIPOS_SYS_ENTRY(INPUT, WAIT_EVENT, sys_wait_event),
    PIPOS_SYS_ENTRY(INPUT, READ_MODE, sys_read_mode),
};

const pipos_sys_table_t pipos_input_table = PIPOS_SYS_TABLE(INPUT, "input", input_calls);

void pipos_input_init(void)
{
    pipos_input_state_init(&state);
    pipos_ctl_power_init(&ctl.power);
}

/*
 * Events already waiting in RobCo-Core happened before the image: take
 * them now, as kernel events, so the image never sees them. A pass takes
 * one queue of events at most, so drop what a stream of input left behind.
 * A push that is down now belongs to no image. The flush can drop the
 * press or the release of the push and an event of the mode selector, so
 * read them from the library's state with no image running: a press found
 * there is taken first, then marked as the image before's.
 */
void pipos_input_image_start(int kind)
{
    holotape_running = kind == PIP_KIND_HOLOTAPE;
    image_running = 0;
    pipos_poll();
    input_flush();
    pipos_input_flush();
    image_change();
    image_running = 1;
}

/*
 * After a holotape the ROM still runs and keeps getting events. Input that
 * waits at the end happened before the hand-back, so the end takes it the
 * way the start does: as kernel events, with no image running. A push down
 * then, its press taken now or read from the library's state, belongs to
 * the image that ended. The kernel queue is emptied before that pass, so a
 * slot change the pass finds still reaches the ROM.
 */
void pipos_input_image_end(int kind)
{
    if (kind == PIP_KIND_HOLOTAPE) {
        pipos_ctl_mode_timer_reset(&ctl.mode_timer); /* the time ends with the tape */
    }
    image_running = 0;
    holotape_running = 0;
    tape_to_rom = kind == PIP_KIND_HOLOTAPE;
    pipos_input_flush();
    pipos_poll();
    input_flush();
    image_change();
    tape_to_rom = 0;
    image_running = kind == PIP_KIND_HOLOTAPE;
}

/*
 * The volume wheel, a net count since the last look: the library's total
 * of dial 3, which holds the turns whose events wait or were dropped, and
 * the development keys taken so far. The master moves with or without an
 * image. Only a running image gets PIP_EV_SYSTEM, with the master after it,
 * also at a limit. The look waits while events wait in the library's
 * queue: its event takes the time now, see pipos_ctl_wheel_look().
 */
static void wheel_look(void)
{
    uint32_t total = (uint32_t)input_dial_total(PIPOS_CTL_DIAL_VOLUME) +
                     (uint32_t)ctl.key_total[PIPOS_CTL_DIAL_VOLUME];
    int32_t net = pipos_ctl_wheel_look(&ctl.wheel_seen, (int32_t)total, input_pending());
    unsigned master;

    if (net == 0) {
        return;
    }
    master = pipos_audio_master_turn(net, ctl.volume_step);
    k_printf("@RC stage=" PIPOS_STAGE " ev=control what=master value=%u\n", master);
    if (image_running) {
        queue_event(PIP_EV_SYSTEM, PIP_SYSEV_MASTER, (int32_t)master, stamp_now());
    }
}

/*
 * Looks at the mode selector's time like the push's: with
 * pipos_input_stamp_peek(), so no stamp moves. Only a running holotape
 * has a time; a ROM is never ended.
 */
int pipos_input_mode_due(void)
{
    return image_running && holotape_running &&
           pipos_ctl_mode_timer_due(&ctl.mode_timer, pipos_input_stamp_peek(&state, tick_ms()));
}

/*
 * The halt of a long hold of the power button, pressed at press_ms. The
 * halt screen and ev=halt come first. Then, while pipos_ctl_power_wait()
 * says to keep waiting, this loop of the main context reads the library's
 * input and nothing else: no image, no sound, no other control acts, and
 * the events it takes go nowhere. The hang rule is off from the halt on.
 * A press of a development key never ends, so it always restarts.
 */
static void wait_poll(void *ctx)
{
    input_event_t ev;
    unsigned n;

    (void)ctx;
    for (n = 0; n < INPUT_QUEUE_LEN && input_poll(&ev); n++) {
    }
}

static int wait_down(void *ctx)
{
    (void)ctx;
    return power_lib_down();
}

static int wait_readable(void *ctx)
{
    (void)ctx;
    return input_gpiox_status() != INPUT_GPIOX_LOST;
}

static uint32_t wait_now(void *ctx)
{
    (void)ctx;
    return pipos_input_stamp_peek(&state, tick_ms());
}

static int halt_waiting;

int pipos_input_halt_wait(void)
{
    return halt_waiting;
}

/*
 * Each pass polls the sources first, then reads the button, then decides:
 * a release that waited while the halt screen was drawn counts. The poll
 * still runs the script channel: its key, dial, switch and text lines only
 * queue events, which go nowhere here, but a key line changes the
 * library's state of the power button. Project commands are refused, see
 * pipos_input_halt_wait(). Serial development keys reach only the
 * library's queue, which this loop drops.
 */
static void power_hold_wait(uint32_t press_ms, int key_hold) __attribute__((noreturn));
static void power_hold_wait(uint32_t press_ms, int key_hold)
{
    static const pipos_ctl_wait_src_t src = { wait_poll, wait_down, wait_readable, wait_now, 0 };

    halt_waiting = 1;
    pipos_halt_show();
    for (;;) {
        unsigned r = pipos_ctl_power_wait_pass(&src, press_ms, ctl.power_hold_ms,
                                               ctl.power_restart_ms, key_hold);

        if (r == PIPOS_CTL_WAIT_RESTART) {
            k_printf("@RC stage=" PIPOS_STAGE " ev=reboot source=hold\n");
            uart_flush();
            power_reboot();
        }
        if (r != PIPOS_CTL_WAIT_KEEP) {
            pipos_halt_stop();
        }
    }
}

/*
 * After the waiting events: what the library's queue dropped, then a long
 * push found by time. A push that is up in the library gets no long push
 * by time: its release waits in the queue, with its own stamp, or was
 * dropped. A development key that stands for a long push releases right
 * after it. Then the wheel, then the power button: held its hold time, it
 * halts, with no event for the image. A button up in the library never
 * halts by time, for the same reason as the push.
 */
void pipos_input_poll(void)
{
    pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX];
    unsigned n;
    unsigned i;
    int xs = input_gpiox_status();
    uint32_t press_ms;
    int key_hold;

    /* The expander went lost or came back: the library does the rest. */
    if (xs != xpad_status &&
        (xs == INPUT_GPIOX_LOST || xs == INPUT_GPIOX_ACTIVE) &&
        (xpad_status == INPUT_GPIOX_LOST || xpad_status == INPUT_GPIOX_ACTIVE)) {
        k_printf("@RC stage=" PIPOS_STAGE " ev=expander status=%s lost=%u\n",
                 xs == INPUT_GPIOX_LOST ? "lost" : "active", input_gpiox_lost_count());
    }
    xpad_status = xs;
    if (input_pending() == 0) {
        sync_with_library();
    }
    /*
     * Looking at the time must not move the last stamp: an older release
     * that still waits in the library's queue would be held to this later
     * time, and a click would turn into a long push. The stamp moves only
     * when this pass sends an event.
     */
    n = pipos_ctl_push_tick(&ctl.push, push_lib_down(),
                            pipos_input_stamp_peek(&state, tick_ms()), ctl.long_push_ms, out);
    if (n > 0) {
        (void)stamp_now();
    }
    for (i = 0; i < n; i++) {
        queue_event(PIP_EV_BUTTON, PIP_BTN_PUSH, out[i].value, out[i].time_ms);
    }
    wheel_look();
    press_ms = ctl.power.press_ms;
    key_hold = ctl.power.key_hold;
    if (pipos_ctl_power_tick(&ctl.power, power_lib_down(),
                             pipos_input_stamp_peek(&state, tick_ms()),
                             ctl.power_hold_ms) == PIPOS_CTL_POWER_HALT) {
        k_printf("@RC stage=" PIPOS_STAGE " ev=control what=halt\n");
        power_hold_wait(press_ms, key_hold);
    }
}
