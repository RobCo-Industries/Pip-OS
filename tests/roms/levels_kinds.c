/*
 * The levels in force at start, and one tone of each kind. The ROM prints
 * the five levels as one marker, then plays a 40 ms tone as radio, sfx,
 * recordings and games, at 400, 500, 600 and 700 Hz, one after another.
 * tests/test_levels.py and tests/test_levels_file.py read the marker and
 * the start lines. Each card that runs it sets beep = no.
 */
#include "rt.h"

#define WAIT_MAX_MS 3000u

#define CK(name, expr, expected) rt_check_eq(name, (int32_t)(expr), (int32_t)(expected))

static void quiet(const char *name)
{
    uint32_t t0 = pip_ticks_ms();

    while (pip_audio_status() == 1) {
        if (pip_ticks_ms() - t0 > WAIT_MAX_MS) {
            rt_check(name, 0);
            return;
        }
        pip_sleep_ms(5);
    }
    rt_check(name, 1);
}

int pip_main(const pipos_startup_t *startup)
{
    static const char *const tone_names[4] = {
        "tone_radio", "tone_sfx", "tone_recordings", "tone_games",
    };
    static const char *const wait_names[4] = {
        "wait_radio", "wait_sfx", "wait_recordings", "wait_games",
    };
    static const char *const kind_names[4] = {
        "kind_radio", "kind_sfx", "kind_recordings", "kind_games",
    };
    /* sound_kind returns the kind before the call: sfx at start. */
    static const int32_t before[4] = {
        PIP_SND_SFX, PIP_SND_RADIO, PIP_SND_SFX, PIP_SND_RECORDINGS,
    };
    uint32_t k;

    (void)startup;

    rt_begin("levels_read");
    rt_dec("master", pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK));
    rt_dec("radio", pip_sound_level(PIP_SND_RADIO, PIP_LEVEL_ASK));
    rt_dec("sfx", pip_sound_level(PIP_SND_SFX, PIP_LEVEL_ASK));
    rt_dec("recordings", pip_sound_level(PIP_SND_RECORDINGS, PIP_LEVEL_ASK));
    rt_dec("games", pip_sound_level(PIP_SND_GAMES, PIP_LEVEL_ASK));
    rt_end();

    for (k = 0; k < 4; k++) {
        CK(kind_names[k], pip_sound_kind(k), before[k]);
        CK(tone_names[k], pip_tone(400 + 100 * k, 40), 0);
        quiet(wait_names[k]);
    }

    rt_checks_done();
    return 0;
}
