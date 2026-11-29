/*
 * A push that is down across an image start and an image end, driven by
 * test_push_across_images in tests/test_holo.py. The press that launches
 * TAPE.HTP belongs to no image: the tape gets no long push and no release
 * of it. The press that ends the tape belongs to no image either: the ROM
 * gets nothing more of it. A press after that starts fresh.
 */
#include "rt.h"

#define WAIT_MS     30000
#define HOLD_MS     1000    /* longer than the hold time of a long push */
#define QUIET_MS    300
#define UP_MS       5000

static int is_push(const pip_event_t *ev, int32_t value)
{
    return ev->type == PIP_EV_BUTTON && ev->code == RT_BTN_PUSH && ev->value == value;
}

/* Waits until read_buttons shows the push up, for UP_MS at most. */
static int wait_up(void)
{
    int32_t t0 = pip_ticks_ms();

    while (pip_read_buttons() != 0 && pip_ticks_ms() - t0 < UP_MS) {
        pip_sleep_ms(20);
    }
    return pip_read_buttons() == 0;
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;
    int ok;

    (void)startup;
    rt_wait_push();
    rt_check_eq("start_down", pip_read_buttons(), 1);
    rt_check_eq("launch_start", pip_holo_launch("TAPE.HTP", "push_start"), 0);
    rt_check_eq("start_empty", pip_poll_event(&ev), 0);
    rt_begin("again");
    rt_end();

    ok = pip_wait_event(&ev, WAIT_MS) == 1 && is_push(&ev, PIP_EV_PRESS);
    ok = ok && pip_wait_event(&ev, WAIT_MS) == 1 && is_push(&ev, PIP_EV_RELEASE);
    ok = ok && pip_wait_event(&ev, WAIT_MS) == 1 && is_push(&ev, PIP_EV_CLICK);
    rt_check("fresh_click", ok);

    rt_check_eq("launch_end", pip_holo_launch("TAPE.HTP", "push_end"), 0);
    rt_check_eq("end_down", pip_read_buttons(), 1);
    rt_check_eq("end_no_long", pip_wait_event(&ev, HOLD_MS), -PIP_ETIMEDOUT);
    rt_begin("rom_release");
    rt_end();
    rt_check("end_up", wait_up());
    rt_check_eq("end_no_release", pip_wait_event(&ev, QUIET_MS), -PIP_ETIMEDOUT);
    rt_checks_done();
    return 0;
}
