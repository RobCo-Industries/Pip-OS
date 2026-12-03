/*
 * What a ROM reads at start: sys_info's start_flags and the five levels
 * in force. Prints them as one marker, then calls exit(0).
 * tests/test_rescue.py reads it.
 */
#include "rt.h"

int pip_main(const pipos_startup_t *startup)
{
    pip_sys_info_t si;
    int32_t rc;

    (void)startup;
    rc = pip_sys_info(&si);
    rt_begin("start");
    rt_dec("rc", rc);
    rt_hex("start_flags", si.start_flags);
    rt_dec("master", pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK));
    rt_dec("radio", pip_sound_level(PIP_SND_RADIO, PIP_LEVEL_ASK));
    rt_dec("sfx", pip_sound_level(PIP_SND_SFX, PIP_LEVEL_ASK));
    rt_dec("recordings", pip_sound_level(PIP_SND_RECORDINGS, PIP_LEVEL_ASK));
    rt_dec("games", pip_sound_level(PIP_SND_GAMES, PIP_LEVEL_ASK));
    rt_end();
    pip_exit(0);
}
