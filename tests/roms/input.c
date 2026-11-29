/*
 * The input calls, driven from tests/test_input_calls.py. The ROM prints
 * "ev=ph_<name>" when it is ready for the next injected input, and
 * "ev=event ..." for each event of the "seq" phase, with "ev=click_ev",
 * "ev=hold_ev" and "ev=flood_ev" for the events of those phases.
 * Everything else is a named check. Each phase waits for exactly the events the test injects
 * after its marker, so no event can land in another phase.
 */
#include <pipos/string.h>

#include "rt.h"

#define KERNEL_ADDR     0x00008000u
#define PERIPH_BCM2835  0x20000000u
#define PERIPH_BCM2836  0x3F000000u
#define SEQ_EVENTS      23
#define BUSY_MS         2000    /* the test's bytes reach the UARTs meanwhile */
#define HELD_MS         250     /* the test holds the event back 300 ms */
#define QUIET_MS        300     /* no event may come meanwhile */
#define LONG_MS         600     /* the built-in hold time of the long push */
#define LONG_WAIT_MS    2600    /* the longest wait for the long push */
#define LONG_SLACK_MS   2000    /* how late a loaded host may find the long push */
#define REPEAT_MS       1000    /* no repeat may come meanwhile */

static void phase(const char *name)
{
    rt_begin(name);
    rt_end();
}

static int untouched(const pip_event_t *ev)
{
    const uint8_t *p = (const uint8_t *)ev;
    unsigned i;

    for (i = 0; i < sizeof(*ev); i++) {
        if (p[i] != 0x5a) {
            return 0;
        }
    }
    return 1;
}

static pip_event_t *fresh(pip_event_t *ev)
{
    memset(ev, 0x5a, sizeof(*ev));
    return ev;
}

static void start(void)
{
    pip_event_t ev;
    int32_t t0, t1, rc;

    /* The early "dial 2": 2 detents of the list knob, 30 degrees. */
    rt_check_eq("dial_boot", pip_read_dial(PIP_DIAL_LIST), 30);
    rt_check_eq("dial_sub_boot", pip_read_dial(PIP_DIAL_SUB), 0);
    rt_check_eq("dial_tune_boot", pip_read_dial(PIP_DIAL_TUNE), 0);
    rt_check_eq("dial_bad", pip_read_dial(3), -PIP_EINVAL);
    rt_check_eq("dial_bad_big", pip_read_dial(0xFFFFFFFFu), -PIP_EINVAL);
    rt_check_eq("mode_boot", pip_read_mode(), -PIP_ENODEV);
    rt_check_eq("buttons_boot", pip_read_buttons(), 0);
    rt_check_eq("poll_empty", pip_poll_event(fresh(&ev)), 0);
    rt_check("poll_empty_untouched", untouched(&ev));
    rt_check_eq("wait0_empty", pip_wait_event(fresh(&ev), 0), -PIP_ETIMEDOUT);
    rt_check("wait0_untouched", untouched(&ev));

    t0 = pip_ticks_ms();
    rc = pip_wait_event(fresh(&ev), 50);
    t1 = pip_ticks_ms();
    rt_check_eq("wait_short", rc, -PIP_ETIMEDOUT);
    rt_check("wait_short_untouched", untouched(&ev));
    rt_check("wait_short_not_short", t1 - t0 >= 50);
    rt_check("wait_short_not_long", t1 - t0 < 20000);

    rt_check_eq("wait_range_first", pip_wait_event(fresh(&ev), 0x80000000u), -PIP_ERANGE);
    rt_check_eq("wait_range_last", pip_wait_event(&ev, 0xFFFFFFFEu), -PIP_ERANGE);
    rt_check("wait_range_untouched", untouched(&ev));
    rt_check_eq("wait_range_before_fault",
                pip_wait_event((pip_event_t *)0, 0x80000000u), -PIP_ERANGE);
}

/* -PIP_EFAULT with nothing written, before any wait. */
static void faults(void)
{
    volatile uint8_t *top = (volatile uint8_t *)(uintptr_t)(PIP_ROM_STACK_TOP - 8);
    uint8_t keep[8];
    int32_t poll_rc, wait_rc;
    int i, intact = 1;

    rt_check_eq("poll_kernel", pip_poll_event((pip_event_t *)KERNEL_ADDR), -PIP_EFAULT);
    rt_check_eq("poll_null", pip_poll_event((pip_event_t *)0), -PIP_EFAULT);
    rt_check_eq("poll_mmio1", pip_poll_event((pip_event_t *)PERIPH_BCM2835), -PIP_EFAULT);
    rt_check_eq("poll_mmio2", pip_poll_event((pip_event_t *)PERIPH_BCM2836), -PIP_EFAULT);
    rt_check_eq("wait_kernel", pip_wait_event((pip_event_t *)KERNEL_ADDR, 0), -PIP_EFAULT);
    rt_check_eq("wait_null_forever", pip_wait_event((pip_event_t *)0, PIP_WAIT_FOREVER),
                -PIP_EFAULT);
    rt_check_eq("wait_mmio_timed", pip_wait_event((pip_event_t *)PERIPH_BCM2836, 5000),
                -PIP_EFAULT);

    /* The last 8 bytes of the stack: a 16-byte event crosses its end. */
    for (i = 0; i < 8; i++) {
        keep[i] = top[i];
        top[i] = 0x5a;
    }
    poll_rc = pip_poll_event((pip_event_t *)(uintptr_t)top);
    wait_rc = pip_wait_event((pip_event_t *)(uintptr_t)top, PIP_WAIT_FOREVER);
    for (i = 0; i < 8; i++) {
        if (top[i] != 0x5a) {
            intact = 0;
        }
        top[i] = keep[i];
    }
    rt_check_eq("poll_straddle", poll_rc, -PIP_EFAULT);
    rt_check_eq("wait_straddle", wait_rc, -PIP_EFAULT);
    rt_check("straddle_intact", intact);
}

/* Every event the test injects, logged as it comes, waiting forever for each. */
static void sequence(void)
{
    pip_event_t ev;
    int32_t rc;
    int i, all = 1;

    phase("ph_seq");
    for (i = 0; i < SEQ_EVENTS; i++) {
        rc = pip_wait_event(fresh(&ev), PIP_WAIT_FOREVER);
        if (rc != 1) {
            all = 0;
        }
        rt_begin("event");
        rt_dec("type", (int32_t)ev.type);
        rt_dec("code", (int32_t)ev.code);
        rt_dec("value", ev.value);
        rt_dec("time", (int32_t)ev.time_ms);
        rt_end();
    }
    rt_check("seq_rc", all);
    /*
     * List: 2 at boot, then up twice, down once and "dial 3": 2 - 2 + 1 + 3
     * = 4 detents, 60 degrees. Submenu: left twice, right once and
     * "dial 1 -2": -2 + 1 - 2 = -3, 315 degrees. Tuner: "[" twice, "]" once
     * and "dial 2 5": -2 + 1 + 5 = 4, 60 degrees.
     */
    rt_check_eq("dial_seq", pip_read_dial(PIP_DIAL_LIST), 60);
    rt_check_eq("dial_sub_seq", pip_read_dial(PIP_DIAL_SUB), 315);
    rt_check_eq("dial_tune_seq", pip_read_dial(PIP_DIAL_TUNE), 60);
    /* "switch 0 2", then "4" for position 3. "switch 0 7" is no position. */
    rt_check_eq("mode_seq", pip_read_mode(), 3);
    /* "key back" released the push after its long push. */
    rt_check_eq("buttons_seq", pip_read_buttons(), 0);
}

static int32_t wait_one(pip_event_t *ev)
{
    return pip_wait_event(fresh(ev), PIP_WAIT_FOREVER);
}

static void dial(void)
{
    pip_event_t ev;

    phase("ph_dial");
    rt_check_eq("dial_back_rc", wait_one(&ev), 1);
    rt_check_eq("dial_back_value", ev.value, -10);
    /* 4 after the sequence, then -10: -6 detents, 270 degrees. */
    rt_check_eq("dial_back", pip_read_dial(PIP_DIAL_LIST), 270);
    phase("ph_dial2");
    rt_check_eq("dial_big_rc", wait_one(&ev), 1);
    /* -6 + 1000000 = 999994, and 999994 % 24 = 10: 150 degrees. */
    rt_check_eq("dial_big", pip_read_dial(PIP_DIAL_LIST), 150);
}

/*
 * A timed wait that an injected event ends early. The test sends
 * "wait 300" first: the kernel reads it inside this wait and holds the
 * event back, so the wait really blocked. Ticks run at 10 ms steps.
 */
static void timed(void)
{
    pip_event_t ev;
    int32_t t0, t1, rc;

    phase("ph_timed");
    t0 = pip_ticks_ms();
    rc = pip_wait_event(fresh(&ev), 60000);
    t1 = pip_ticks_ms();
    rt_check_eq("timed_rc", rc, 1);
    rt_check("timed_waited", t1 - t0 >= HELD_MS);
    rt_check("timed_early", t1 - t0 < 60000);
    rt_check_eq("timed_event", ev.value, 1);
    phase("ph_max");
    t0 = pip_ticks_ms();
    rc = pip_wait_event(fresh(&ev), PIP_WAIT_MAX_MS);
    t1 = pip_ticks_ms();
    rt_check_eq("max_rc", rc, 1);
    rt_check("max_waited", t1 - t0 >= HELD_MS);
    rt_check_eq("max_event", ev.value, -1);
}

/* 41 events while the ROM sleeps: it reads the newest 32. */
static void overflow(void)
{
    pip_event_t ev;
    int32_t n = 0, first = 0, last_dial = 0, in_order = 1, last_type = 0, last_code = -1;
    int32_t last_value = -1;

    phase("ph_overflow");
    while (pip_read_mode() != 1) {
        pip_sleep_ms(20);
    }
    while (pip_poll_event(fresh(&ev)) == 1) {
        if (ev.type == PIP_EV_DIAL) {
            if (n == 0) {
                first = ev.value;
            } else if (ev.value != last_dial + 1) {
                in_order = 0;
            }
            last_dial = ev.value;
        }
        last_type = (int32_t)ev.type;
        last_code = (int32_t)ev.code;
        last_value = ev.value;
        n++;
    }
    rt_check_eq("overflow_count", n, PIP_EVENT_QUEUE);
    rt_check_eq("overflow_first", first, 10);
    rt_check_eq("overflow_last_dial", last_dial, 40);
    rt_check("overflow_in_order", in_order);
    rt_check_eq("overflow_last_type", last_type, PIP_EV_MODE);
    rt_check_eq("overflow_last_code", last_code, 0);
    rt_check_eq("overflow_last_value", last_value, 1);
    rt_check_eq("overflow_empty", pip_poll_event(fresh(&ev)), 0);
}

/* Spins without a system call that polls input, so RobCo-Core keeps what comes. */
static int32_t busy(int32_t ms)
{
    int32_t t0 = pip_ticks_ms();

    while (pip_ticks_ms() - t0 < ms) {
    }
    return t0;
}

/*
 * The test injects a dial step while the ROM is busy. The kernel reads it
 * in the wait after the busy loop. The stamp lies between the start of
 * the busy phase and the ticks_ms read after the wait.
 */
static void stamp(void)
{
    pip_event_t ev;
    int32_t t0, t1, t2, rc;

    phase("ph_stamp");
    t0 = busy(BUSY_MS);
    t1 = pip_ticks_ms();
    rc = pip_wait_event(fresh(&ev), PIP_WAIT_FOREVER);
    t2 = pip_ticks_ms();
    rt_check_eq("stamp_rc", rc, 1);
    rt_check("stamp_not_before", (int32_t)ev.time_ms - t0 >= 0);
    rt_check("stamp_not_after", t2 - (int32_t)ev.time_ms >= 0);
    rt_begin("stamp");
    rt_dec("t0", t0);
    rt_dec("t1", t1);
    rt_dec("time", (int32_t)ev.time_ms);
    rt_dec("t2", t2);
    rt_end();
}

/* One event of a phase, logged with its time. */
static void log_event(const char *name, const pip_event_t *ev)
{
    rt_begin(name);
    rt_dec("type", (int32_t)ev->type);
    rt_dec("code", (int32_t)ev->code);
    rt_dec("value", ev->value);
    rt_dec("time", (int32_t)ev->time_ms);
    rt_end();
}

static int is_push(const pip_event_t *ev, int32_t value)
{
    return ev->type == PIP_EV_BUTTON && ev->code == PIP_BTN_PUSH && ev->value == value;
}

/* "key dial_push": a press, a release and a click with the release's time. */
static void click(void)
{
    pip_event_t ev[3];
    int i, ok = 1;

    phase("ph_click");
    for (i = 0; i < 3; i++) {
        if (wait_one(&ev[i]) != 1) {
            ok = 0;
        }
        log_event("click_ev", &ev[i]);
    }
    rt_check("click_events", ok && is_push(&ev[0], PIP_EV_PRESS) &&
             is_push(&ev[1], PIP_EV_RELEASE) && is_push(&ev[2], PIP_EV_CLICK));
    rt_check_eq("click_time", (int32_t)(ev[2].time_ms - ev[1].time_ms), 0);
    rt_check_eq("click_quiet", pip_wait_event(fresh(&ev[0]), QUIET_MS), -PIP_ETIMEDOUT);
}

/* "key dial_push 1": the press, one long push by time and no repeat. */
static void hold(void)
{
    pip_event_t press, ev;
    int32_t rc, dt;

    phase("ph_hold");
    rc = wait_one(&press);
    log_event("hold_ev", &press);
    rt_check("hold_press", rc == 1 && is_push(&press, PIP_EV_PRESS));
    rt_check_eq("hold_down", pip_read_buttons(), (int32_t)PIP_BTN_BIT(PIP_BTN_PUSH));
    rc = pip_wait_event(fresh(&ev), LONG_WAIT_MS);
    if (rc == 1) {
        log_event("hold_ev", &ev);
    }
    rt_check("hold_long", rc == 1 && is_push(&ev, PIP_EV_LONG));
    dt = (int32_t)(ev.time_ms - press.time_ms);
    rt_check("hold_not_early", rc == 1 && dt >= LONG_MS);
    rt_check("hold_not_late", rc == 1 && dt < LONG_MS + LONG_SLACK_MS);
    rt_check_eq("hold_still_down", pip_read_buttons(), (int32_t)PIP_BTN_BIT(PIP_BTN_PUSH));
    rt_check_eq("hold_no_repeat", pip_wait_event(fresh(&ev), REPEAT_MS), -PIP_ETIMEDOUT);
}

/* "key dial_push 0": the release and no click after a long push. */
static void hold_release(void)
{
    pip_event_t ev;
    int32_t rc;

    phase("ph_hold_release");
    rc = wait_one(&ev);
    log_event("hold_ev", &ev);
    rt_check("hold_release", rc == 1 && is_push(&ev, PIP_EV_RELEASE));
    rt_check_eq("hold_up", pip_read_buttons(), 0);
    rt_check_eq("hold_no_click", pip_wait_event(fresh(&ev), QUIET_MS), -PIP_ETIMEDOUT);
}

/*
 * 16 Enter bytes and "dial 1" while the ROM spins: 33 library events, so
 * the library drops the first press. The kernel makes 46 events of the
 * rest, and the image's queue keeps the newest 32: a click, ten times a
 * press, a release and a click, then the dial step.
 */
static void flood(void)
{
    pip_event_t ev;
    int32_t n = 0, first = 0, pattern = 1, last_type = 0, last_value = 0;
    static const int32_t cycle[3] = { PIP_EV_PRESS, PIP_EV_RELEASE, PIP_EV_CLICK };

    phase("ph_flood");
    busy(BUSY_MS);
    while (pip_poll_event(fresh(&ev)) == 1) {
        log_event("flood_ev", &ev);
        if (n == 0) {
            first = is_push(&ev, PIP_EV_CLICK);
        } else if (n <= 30 && !is_push(&ev, cycle[(n - 1) % 3])) {
            pattern = 0;
        }
        last_type = (int32_t)ev.type;
        last_value = ev.value;
        n++;
    }
    rt_check_eq("flood_count", n, PIP_EVENT_QUEUE);
    rt_check("flood_first", first);
    rt_check("flood_pattern", pattern);
    rt_check_eq("flood_last_type", last_type, PIP_EV_DIAL);
    rt_check_eq("flood_last_value", last_value, 1);
    rt_check_eq("flood_released", pip_read_buttons(), 0);
}

int pip_main(const pipos_startup_t *startup)
{
    (void)startup;
    start();
    faults();
    sequence();
    dial();
    timed();
    overflow();
    stamp();
    click();
    hold();
    hold_release();
    flood();
    rt_checks_done();
    return 0;
}
