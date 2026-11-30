/*
 * The system controls, for tests/test_system_controls.py. Presents one
 * frame of 0x203040, neither black nor white, then prints
 * "ev=sys_ready master=<m> hw=<hw_flags> mode=<read_mode>", then every
 * event it reads as "ev=event type code value master buttons mode", the
 * master, read_buttons and read_mode read right after it. An event of the
 * list dial is a command by its value:
 *
 *   4   prints ev=state hw=<hw_flags> mode=<read_mode>
 *   5   launches TAPE.HTP with the argument "screen 2"
 *   6   calls power with op 2, then prints ev=power_rc rc=<rc>
 *   8   plays a tone of 440 Hz for 10 s
 *   9   spins 2 s with no call but ticks_ms, then prints ev=spun
 *   7   launches TAPE.HTP with the argument "wheel"
 *   10  launches TAPE.HTP with the argument "push_spin"
 *   12  launches TAPE.HTP with the argument "screen 0"
 *   31  launches TAPE.HTP with the argument "mode_ignore"
 *   32  launches TAPE.HTP with the argument "mode_exit"
 *   33  launches TAPE.HTP with the argument "mode_late"
 *   34  launches TAPE.HTP with the argument "mode_none"
 *   35  spins 2 s with no call but ticks_ms, then launches "mode_none"
 *   99  returns 0
 *
 * After a launch it prints "ev=launched rc master queued last mode ticks",
 * where queued is the result of one poll_event right after, last is
 * holo_last_status, mode is read_mode and ticks is ticks_ms. An event that poll reads is
 * printed too.
 */
#include "rt.h"

static int32_t master(void)
{
    return pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK);
}

static int32_t hw_flags(void)
{
    pip_sys_info_t si;

    return pip_sys_info(&si) == 0 ? (int32_t)si.hw_flags : -1;
}

static void print_event(const pip_event_t *ev)
{
    rt_begin("event");
    rt_dec("type", (int32_t)ev->type);
    rt_dec("code", (int32_t)ev->code);
    rt_dec("value", ev->value);
    rt_dec("master", master());
    rt_dec("buttons", pip_read_buttons());
    rt_dec("mode", pip_read_mode());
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
    rt_dec("last", pip_holo_last_status());
    rt_dec("mode", pip_read_mode());
    rt_dec("ticks", pip_ticks_ms());
    rt_end();
    if (queued == 1) {
        print_event(&ev);
    }
}

static void spin_quiet(void)
{
    int32_t t0 = pip_ticks_ms();

    while (pip_ticks_ms() - t0 < 2000) {
    }
}

static void spin(void)
{
    spin_quiet();
    rt_begin("spun");
    rt_end();
}

int pip_main(const pipos_startup_t *startup)
{
    pip_event_t ev;

    (void)startup;
    pip_clear(0x203040);
    pip_present();
    rt_begin("sys_ready");
    rt_dec("master", master());
    rt_dec("hw", hw_flags());
    rt_dec("mode", pip_read_mode());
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
        case 4:
            rt_begin("state");
            rt_dec("hw", hw_flags());
            rt_dec("mode", pip_read_mode());
            rt_end();
            break;
        case 5:
            launch("screen 2");
            break;
        case 6:
            rt_begin("power_rc");
            rt_dec("rc", pip_power(PIP_POWER_SCREEN_OFF));
            rt_end();
            break;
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
        case 12:
            launch("screen 0");
            break;
        case 31:
            launch("mode_ignore");
            break;
        case 32:
            launch("mode_exit");
            break;
        case 33:
            launch("mode_late");
            break;
        case 34:
            launch("mode_none");
            break;
        case 35:
            spin_quiet();
            launch("mode_none");
            break;
        case 99:
            return 0;
        default:
            break;
        }
    }
}
