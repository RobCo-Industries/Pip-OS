/*
 * Blanks the screen with power, prints "ev=dark", then waits for a press
 * of the push or a dial event. The push ends the ROM with exit status 7.
 * A dial event runs an undefined instruction. Other events are ignored.
 * For tests/test_boot_scroll.py.
 */
#include "rt.h"

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    rt_check_eq("off", pip_power(PIP_POWER_SCREEN_OFF), 0);
    rt_checks_done();
    rt_begin("dark");
    rt_end();
    for (;;) {
        if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1) {
            continue;
        }
        if (ev.type == PIP_EV_BUTTON && ev.code == RT_BTN_PUSH && ev.value == PIP_EV_PRESS) {
            return 7;
        }
        if (ev.type == PIP_EV_DIAL) {
            break;
        }
    }
    __asm__ volatile(".word 0xe7f000f0");
    return 1;
}
