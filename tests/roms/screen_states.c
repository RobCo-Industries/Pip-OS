/*
 * A frame for tests/test_screen_states.py and tests/test_tft.py, then one
 * step at each button press:
 *
 *   drawn   the frame is presented
 *   n=1     a second rectangle, presented
 *   n=2     power with op 2
 *   n=3     power with op 3
 *
 * The frame has no pure white and no pure black, so a test can tell it
 * from the light and from off.
 */
#include "rt.h"

/* Waits for a press of any button. */
static void press(void)
{
    pip_event_t ev;

    for (;;) {
        if (pip_wait_event(&ev, 60000) == 1 && ev.type == PIP_EV_BUTTON &&
            ev.value == PIP_EV_PRESS) {
            return;
        }
    }
}

static void step(int32_t n)
{
    rt_begin("step");
    rt_dec("n", n);
    rt_end();
}

int pip_main(const pipos_startup_t *startup)
{
    (void)startup;
    pip_clear(0x203040);
    pip_set_color(0xff8000, PIP_COLOR_NONE);
    pip_rect_xywh(40, 40, 120, 80, PIP_RECT_FILLED);
    pip_present();
    rt_begin("drawn");
    rt_end();
    press();
    pip_rect_xywh(200, 150, 40, 40, PIP_RECT_FILLED);
    rt_check_eq("present", pip_present(), 0);
    step(1);
    press();
    rt_check_eq("off", pip_power(PIP_POWER_SCREEN_OFF), 0);
    step(2);
    press();
    rt_check_eq("on", pip_power(PIP_POWER_SCREEN_ON), 0);
    rt_checks_done();
    step(3);
    for (;;) {
        pip_sleep_ms(1000);
    }
}
