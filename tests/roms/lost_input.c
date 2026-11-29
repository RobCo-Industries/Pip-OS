/*
 * Input that RobCo-Core's queue drops while an image runs, driven by
 * test_lost_input and test_mode_key_after_lost_switch in
 * tests/test_input_calls.py. Each round: the test holds the push down.
 * While the ROM spins with no input call, the test sends a long "text"
 * line, a switch position, the release of the push and a second long
 * "text" line, then in the second test a mode key. When the second line
 * comes before the kernel took the two events, the library's queue
 * drops them. The ROM
 * then lets the kernel poll, reads what it got and prints it. A tap of
 * the push follows, which must make a fresh click. A turn of the list
 * knob starts the next round, a turn back ends the ROM.
 */
#include "rt.h"

#define SPIN_MS     1000    /* the test's bytes reach the UARTs meanwhile */
#define SETTLE_MS   1500    /* the kernel polls past the hold time of 2000 ms */
#define FRESH_MS    3000

static void phase(const char *name)
{
    rt_begin(name);
    rt_end();
}

/* The value of the next push event, or -1 when none comes in FRESH_MS. */
static int32_t next_push(void)
{
    pip_event_t ev;

    while (pip_wait_event(&ev, FRESH_MS) == 1) {
        if (ev.type == PIP_EV_BUTTON && ev.code == RT_BTN_PUSH) {
            return ev.value;
        }
    }
    return -1;
}

static void round_once(void)
{
    pip_event_t ev;
    int32_t t0, n_mode = 0, last_mode = -1, n[4] = { 0, 0, 0, 0 };
    int32_t a, b, c;

    phase("ph_press");
    rt_wait_push();
    phase("ph_flood");
    t0 = pip_ticks_ms();
    while (pip_ticks_ms() - t0 < SPIN_MS) {
    }
    pip_sleep_ms(SETTLE_MS);
    while (pip_poll_event(&ev) == 1) {
        if (ev.type == PIP_EV_MODE) {
            n_mode++;
            last_mode = ev.value;
        } else if (ev.type == PIP_EV_BUTTON && ev.value >= 0 && ev.value < 4) {
            n[ev.value]++;
        }
    }
    rt_begin("round");
    rt_dec("mode", pip_read_mode());
    rt_dec("mode_events", n_mode);
    rt_dec("mode_last", last_mode);
    rt_dec("release", n[PIP_EV_RELEASE]);
    rt_dec("press", n[PIP_EV_PRESS]);
    rt_dec("long", n[PIP_EV_LONG]);
    rt_dec("click", n[PIP_EV_CLICK]);
    rt_dec("buttons", pip_read_buttons());
    rt_end();

    phase("ph_fresh");
    a = next_push();
    b = next_push();
    c = next_push();
    rt_begin("fresh");
    rt_dec("a", a);
    rt_dec("b", b);
    rt_dec("c", c);
    rt_end();
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    for (;;) {
        round_once();
        phase("ph_next");
        for (;;) {
            if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1 || ev.type != PIP_EV_DIAL) {
                continue;
            }
            if (ev.value < 0) {
                return 0;
            }
            break;
        }
    }
}
