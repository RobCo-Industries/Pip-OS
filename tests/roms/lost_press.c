/*
 * A press of the push that RobCo-Core's queue drops while the push stays
 * held, driven by test_lost_press in tests/test_input_calls.py. Each
 * round: while the ROM spins with no input call, the test sends a long
 * "text" line, the press of the push and a second long line. When the
 * second line comes before the kernel took the press, the library's queue
 * drops it. The ROM then waits
 * for a long push, says so, and waits for the release the test sends. It
 * prints the push events it got in order and the time from the press to
 * the long push. A turn of the list knob starts the next round, a turn
 * back ends the ROM.
 */
#include "rt.h"

#define SPIN_MS     1000    /* the test's bytes reach the UARTs meanwhile */
#define LONG_MS     4000    /* longer than the hold time of 1000 ms after the spin */
#define UP_MS       4000

static void phase(const char *name)
{
    rt_begin(name);
    rt_end();
}

static void spin(void)
{
    int32_t t0 = pip_ticks_ms();

    while (pip_ticks_ms() - t0 < SPIN_MS) {
    }
}

/*
 * Waits up to ms for push events until one of value stop. Each event adds
 * its value plus 1 as a decimal digit to *seq.
 */
static void collect(int32_t *seq, int32_t stop, uint32_t ms, uint32_t *press_ms,
                    uint32_t *long_ms)
{
    pip_event_t ev;

    while (pip_wait_event(&ev, ms) == 1) {
        if (ev.type != PIP_EV_BUTTON || ev.code != RT_BTN_PUSH) {
            continue;
        }
        *seq = *seq * 10 + ev.value + 1;
        if (ev.value == PIP_EV_PRESS) {
            *press_ms = ev.time_ms;
        } else if (ev.value == PIP_EV_LONG) {
            *long_ms = ev.time_ms;
        }
        if (ev.value == stop) {
            return;
        }
    }
}

static void round_once(void)
{
    int32_t seq = 0;
    uint32_t press_ms = 0, long_ms = 0;

    phase("ph_spin");
    spin();
    collect(&seq, PIP_EV_LONG, LONG_MS, &press_ms, &long_ms);
    phase("ph_long");
    collect(&seq, PIP_EV_RELEASE, UP_MS, &press_ms, &long_ms);
    rt_begin("round");
    rt_dec("seq", seq);
    rt_dec("held", (int32_t)(long_ms - press_ms));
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
