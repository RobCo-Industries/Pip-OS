/*
 * The mode after a switch event that the image start dropped, driven by
 * test_mode_after_a_dropped_switch_event in tests/test_holo.py. Each round
 * spins with no input call while the test fills both UART FIFOs, then
 * launches TAPE.HTP, which reads the mode first. The ROM reads it after
 * the launch. A turn of the list knob starts the next round, a turn of the
 * tuner ends the ROM. A click does nothing: Enter bytes that come late
 * make one, and the next rounds must still run.
 */
#include "rt.h"

#define SPIN_MS     2000    /* the test's bytes reach the UARTs meanwhile */

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;
    int32_t t0;

    (void)startup;
    for (;;) {
        rt_begin("spin");
        rt_end();
        t0 = pip_ticks_ms();
        while (pip_ticks_ms() - t0 < SPIN_MS) {
        }
        pip_holo_launch("TAPE.HTP", "mode_start");
        rt_begin("rom_mode");
        rt_dec("value", pip_read_mode());
        rt_end();
        for (;;) {
            if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1) {
                continue;
            }
            if (ev.type == PIP_EV_DIAL && ev.code == PIP_DIAL_LIST) {
                break;
            }
            if (ev.type == PIP_EV_DIAL && ev.code == PIP_DIAL_TUNE) {
                return 0;
            }
        }
    }
}
