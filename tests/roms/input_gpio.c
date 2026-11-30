/*
 * Prints every input event it reads, with the held buttons and the
 * positions of the three dials of the ABI read right after it, for
 * tests/test_input_gpio.py. It skips the long push and the click: the
 * test holds a line until it sees the event, however long the host takes.
 * A PIP_EV_MODE event ends the ROM.
 */
#include "rt.h"

static void reads(void)
{
    rt_dec("buttons", pip_read_buttons());
    rt_dec("list", pip_read_dial(PIP_DIAL_LIST));
    rt_dec("sub", pip_read_dial(PIP_DIAL_SUB));
    rt_dec("tune", pip_read_dial(PIP_DIAL_TUNE));
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    rt_begin("gpio_ready");
    reads();
    rt_end();
    for (;;) {
        if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1) {
            return 1;
        }
        if (ev.type == PIP_EV_MODE) {
            return 0;
        }
        if (ev.type == PIP_EV_BUTTON && ev.value > PIP_EV_PRESS) {
            continue;
        }
        rt_begin("event");
        rt_dec("type", (int32_t)ev.type);
        rt_dec("code", (int32_t)ev.code);
        rt_dec("value", ev.value);
        reads();
        rt_end();
    }
}
