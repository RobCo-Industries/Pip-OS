/*
 * power by the list knob, for tests/test_screen_states.py, tests/test_tft.py
 * and tests/test_time.py. The ROM presents a frame with no pure white and
 * no pure black, prints "ev=drawn", then acts on each list knob event by
 * its value:
 *
 *   2, 3, 1  prints "ev=power op=<n>", calls power with that op, then
 *            prints "ev=power_rc op=<n> rc=<rc>" when the call returns
 *
 *   5        prints "ev=fault", then runs an undefined instruction, so the
 *            kernel writes a fault line on the screen console
 *
 * A mode selector event ends the ROM with status 0. The ROM waits 50 ms at
 * a time, so the script command kill ends it within 50 ms.
 */
#include "rt.h"

#define FAULT_TURN 5

static void power(int32_t op)
{
    int32_t rc;

    rt_begin("power");
    rt_dec("op", op);
    rt_end();
    rc = pip_power((uint32_t)op);
    rt_begin("power_rc");
    rt_dec("op", op);
    rt_dec("rc", rc);
    rt_end();
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    pip_clear(0x203040);
    pip_set_color(0xff8000, PIP_COLOR_NONE);
    pip_rect_xywh(40, 40, 120, 80, PIP_RECT_FILLED);
    pip_present();
    rt_begin("drawn");
    rt_end();
    for (;;) {
        if (pip_wait_event(&ev, 50) != 1) {
            continue;
        }
        if (ev.type == PIP_EV_MODE) {
            return 0;
        }
        if (ev.type == PIP_EV_DIAL && ev.code == PIP_DIAL_LIST &&
            (ev.value == 1 || ev.value == 2 || ev.value == 3)) {
            power(ev.value);
        }
        if (ev.type == PIP_EV_DIAL && ev.code == PIP_DIAL_LIST && ev.value == FAULT_TURN) {
            rt_begin("fault");
            rt_end();
            break;
        }
    }
    /* An undefined instruction, as tests/roms/blank_end.c runs. */
    __asm__ volatile(".word 0xe7f000f0");
    return 1;
}
