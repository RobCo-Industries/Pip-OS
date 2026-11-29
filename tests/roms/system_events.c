/*
 * The system controls, for tests/test_system_controls.py. Prints
 * "ev=sys_ready master=<m>" at start, then every event it reads as
 * "ev=event type code value master", the master read right after it.
 * An event of the list dial is a command by its value:
 *
 *   8   plays a tone of 440 Hz for 10 s
 *   9   spins 2 s with no call but ticks_ms, then prints ev=spun
 *   7   launches TAPE.HTP with the argument "wheel"
 *   10  launches TAPE.HTP with the argument "push_spin"
 *   99  returns 0
 *
 * After a launch it prints "ev=launched rc master queued", where queued is
 * the result of one poll_event right after. An event that poll reads is
 * printed too.
 */
#include "rt.h"

static int32_t master(void)
{
    return pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK);
}

static void print_event(const pip_event_t *ev)
{
    rt_begin("event");
    rt_dec("type", (int32_t)ev->type);
    rt_dec("code", (int32_t)ev->code);
    rt_dec("value", ev->value);
    rt_dec("master", master());
    rt_end();
}

static void launch(const char *args)
{
    pip_event_t ev;
    int32_t rc = pip_holo_launch("TAPE.HTP", args);
    int32_t m = master();
    int32_t queued = pip_poll_event(&ev);

    rt_begin("launched");
    rt_dec("rc", rc);
    rt_dec("master", m);
    rt_dec("queued", queued);
    rt_end();
    if (queued == 1) {
        print_event(&ev);
    }
}

static void spin(void)
{
    int32_t t0 = pip_ticks_ms();

    while (pip_ticks_ms() - t0 < 2000) {
    }
    rt_begin("spun");
    rt_end();
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    rt_begin("sys_ready");
    rt_dec("master", master());
    rt_end();
    for (;;) {
        if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1) {
            return 1;
        }
        print_event(&ev);
        if (ev.type != PIP_EV_DIAL || ev.code != PIP_DIAL_LIST) {
            continue;
        }
        switch (ev.value) {
        case 7:
            launch("wheel");
            break;
        case 8:
            (void)pip_tone(440, 10000);
            break;
        case 9:
            spin();
            break;
        case 10:
            launch("push_spin");
            break;
        case 99:
            return 0;
        default:
            break;
        }
    }
}
