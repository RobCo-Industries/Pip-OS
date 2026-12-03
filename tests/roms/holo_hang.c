/*
 * Launches /PIPBOY/HOLO/BUSY.HTP, a tape test_hang.py fills, logs what
 * holo_launch and holo_last_status returned, then sleeps forever in 1 s
 * steps so the kernel still answers script commands.
 */
#include "rt.h"

int pip_main(const pipos_startup_t *startup)
{
    int32_t rc;

    (void)startup;
    rc = pip_holo_launch("BUSY.HTP", "");
    rt_begin("hang_tape");
    rt_dec("rc", rc);
    rt_dec("last", pip_holo_last_status());
    rt_end();
    for (;;) {
        pip_sleep_ms(1000);
    }
}
