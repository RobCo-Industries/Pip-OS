/*
 * A press of the push that waits in RobCo-Core's queue when a holotape
 * ends, driven by test_press_waiting_at_tape_end in tests/test_holo.py.
 * TAPE.HTP spins with no input call while the test drives the push pin
 * down, so the press waits in the library's queue at the hand-back. That
 * press belongs to the tape: the ROM gets no press, no long push, no
 * release and no click of it. read_buttons still shows the push.
 */
#include "rt.h"

#define HOLD_MS     1000    /* longer than the hold time of a long push */
#define QUIET_MS    300
#define UP_MS       5000

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;
    int32_t t0;

    (void)startup;
    rt_check_eq("launch", pip_holo_launch("TAPE.HTP", "push_spin"), 0);
    rt_check_eq("down", pip_read_buttons(), 1);
    rt_check_eq("no_event", pip_wait_event(&ev, HOLD_MS), -PIP_ETIMEDOUT);
    rt_begin("rom_release");
    rt_end();
    t0 = pip_ticks_ms();
    while (pip_read_buttons() != 0 && pip_ticks_ms() - t0 < UP_MS) {
        pip_sleep_ms(20);
    }
    rt_check_eq("up", pip_read_buttons(), 0);
    rt_check_eq("no_release", pip_wait_event(&ev, QUIET_MS), -PIP_ETIMEDOUT);
    rt_checks_done();
    return 0;
}
