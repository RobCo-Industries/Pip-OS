#include <robco/console.h>
#include <robco/ini.h>

#include "rc_test.h"
#include "settings.h"

typedef struct {
    int count;
    char text[8][64];
} issues_t;

static void record(const char *rc, const char *key, unsigned line, void *ctx)
{
    issues_t *is = ctx;

    if (is->count < 8) {
        snprintf(is->text[is->count], sizeof(is->text[0]), "%s %s %u", rc, key, line);
    }
    is->count++;
}

static int parse(const char *text, pipos_settings_t *s, issues_t *is, unsigned *line)
{
    pipos_settings_default(s);
    memset(is, 0, sizeof(*is));
    return pipos_settings_parse(text, strlen(text), s, record, is, line);
}

TEST(defaults)
{
    pipos_settings_t s;

    pipos_settings_default(&s);
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_GREEN);
    CHECK_EQ(s.line_delay_ms, 0);
    CHECK_EQ(s.volume, 100);
    CHECK_EQ(s.beep, 1);
    CHECK_EQ(s.char_delay_ms, 0);
    CHECK_EQ(s.system_sound, 0);
}

TEST(empty_text_keeps_defaults)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 99;

    CHECK_EQ(parse("", &s, &is, &line), 0);
    CHECK_EQ(line, 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.scheme, 0);
    CHECK_EQ(s.volume, 100);
}

TEST(every_key)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;
    const char *text =
        "# comment\n"
        "[display]\n"
        "scheme = Amber\n"
        "line_delay_ms = 150\n"
        "[audio]\n"
        "volume = 40\n"
        "beep = off\n";

    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_AMBER);
    CHECK_EQ(s.line_delay_ms, 150);
    CHECK_EQ(s.volume, 40);
    CHECK_EQ(s.beep, 0);
}

TEST(scheme_names)
{
    CHECK_EQ(pipos_scheme_from_name("green"), CONSOLE_SCHEME_GREEN);
    CHECK_EQ(pipos_scheme_from_name("AMBER"), CONSOLE_SCHEME_AMBER);
    CHECK_EQ(pipos_scheme_from_name("Blue"), CONSOLE_SCHEME_BLUE);
    CHECK_EQ(pipos_scheme_from_name("white"), CONSOLE_SCHEME_WHITE);
    CHECK_EQ(pipos_scheme_from_name("pink"), -1);
    CHECK_EQ(pipos_scheme_from_name(""), -1);
    CHECK_EQ(pipos_scheme_from_name("greenish"), -1);
    CHECK_STR(pipos_scheme_name(1), "amber");
    CHECK_STR(pipos_scheme_name(4), "unknown");
}

TEST(bad_values_are_reported_and_ignored)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;
    const char *text =
        "[display]\n"
        "scheme = pink\n"
        "line_delay_ms = 2001\n"
        "[audio]\n"
        "volume = -1\n"
        "beep = maybe\n";

    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 4);
    CHECK_STR(is.text[0], "badvalue display.scheme 2");
    CHECK_STR(is.text[1], "badvalue display.line_delay_ms 3");
    CHECK_STR(is.text[2], "badvalue audio.volume 5");
    CHECK_STR(is.text[3], "badvalue audio.beep 6");
    CHECK_EQ(s.scheme, 0);
    CHECK_EQ(s.line_delay_ms, 0);
    CHECK_EQ(s.volume, 100);
    CHECK_EQ(s.beep, 1);
}

TEST(number_edges)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\nline_delay_ms = 2000\n[audio]\nvolume = 0\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.line_delay_ms, 2000);
    CHECK_EQ(s.volume, 0);

    CHECK_EQ(parse("[audio]\nvolume = 101\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(parse("[audio]\nvolume = 1x\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(parse("[audio]\nvolume =\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(parse("[display]\nline_delay_ms = 99999999999\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(s.line_delay_ms, 0);
}

TEST(unknown_keys_and_sections)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;
    const char *text =
        "top = 1\n"
        "[display]\n"
        "brightness = 3\n"
        "[network]\n"
        "scheme = blue\n"
        "[display]\n"
        "scheme = blue\n";

    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 3);
    CHECK_STR(is.text[0], "unknown .top 1");
    CHECK_STR(is.text[1], "unknown display.brightness 3");
    CHECK_STR(is.text[2], "unknown network.scheme 5");
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_BLUE);
}

TEST(syntax_error_applies_nothing)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\nscheme = amber\nnot a key line\n", &s, &is, &line),
             INI_ERR_SYNTAX);
    CHECK_EQ(line, 3);
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_GREEN);
}

TEST(later_key_wins)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\nscheme = amber\nscheme = white\n", &s, &is, &line), 0);
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_WHITE);
}

TEST(null_report_is_allowed)
{
    pipos_settings_t s;
    unsigned line = 0;
    const char *text = "[x]\ny = 1\n";

    pipos_settings_default(&s);
    CHECK_EQ(pipos_settings_parse(text, strlen(text), &s, NULL, NULL, &line), 0);
}

/* The panel keys: defaults are TFT_CONFIG_DEFAULT of RobCo-Core's tft.h. */
TEST(display_backend_defaults)
{
    pipos_settings_t s;

    pipos_settings_default(&s);
    CHECK_EQ(s.backend, PIPOS_BACKEND_HDMI);
    CHECK_EQ(s.tft.cs, 0);
    CHECK_EQ(s.tft.dc, 25);
    CHECK_EQ(s.tft.reset, 4);
    CHECK_EQ(s.tft.backlight, PIPOS_PIN_NONE);
    CHECK_EQ(s.tft.hz, 10000000);
    CHECK_EQ(s.tft.rotation, 90);
    CHECK_EQ(s.tft.bgr, 1);
    CHECK_EQ(s.tft.invert, 0);
    CHECK_EQ(s.tft_bad, 0);
    CHECK_STR(pipos_backend_name(PIPOS_BACKEND_HDMI), "hdmi");
    CHECK_STR(pipos_backend_name(PIPOS_BACKEND_TFT), "tft");
    CHECK_STR(pipos_backend_name(PIPOS_BACKEND_BOTH), "both");
    CHECK_STR(pipos_backend_name(3), "unknown");
}

TEST(display_backend_every_key)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;
    const char *text =
        "[display]\n"
        "backend = BOTH\n"
        "tft_cs = 1\n"
        "tft_dc = 12\n"
        "tft_reset = none\n"
        "tft_backlight = 13\n"
        "tft_hz = 32000000\n"
        "tft_rotation = 270\n"
        "tft_bgr = no\n"
        "tft_invert = on\n";

    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.backend, PIPOS_BACKEND_BOTH);
    CHECK_EQ(s.tft.cs, 1);
    CHECK_EQ(s.tft.dc, 12);
    CHECK_EQ(s.tft.reset, PIPOS_PIN_NONE);
    CHECK_EQ(s.tft.backlight, 13);
    CHECK_EQ(s.tft.hz, 32000000);
    CHECK_EQ(s.tft.rotation, 270);
    CHECK_EQ(s.tft.bgr, 0);
    CHECK_EQ(s.tft.invert, 1);
    CHECK_EQ(s.tft_bad, 0);
    CHECK_EQ(parse("[display]\nbackend = tft\ntft_rotation = 0\n", &s, &is, &line), 0);
    CHECK_EQ(s.backend, PIPOS_BACKEND_TFT);
    CHECK_EQ(s.tft.rotation, 0);
    CHECK_EQ(parse("[display]\nbackend = hdmi\ntft_rotation = 180\n", &s, &is, &line), 0);
    CHECK_EQ(s.backend, PIPOS_BACKEND_HDMI);
    CHECK_EQ(s.tft.rotation, 180);
}

TEST(display_backend_bad_values)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;
    const char *text =
        "[display]\n"
        "backend = spi\n"           /* 2 */
        "tft_cs = 2\n"              /* 3 */
        "tft_dc = none\n"           /* 4: DC has no "none" */
        "tft_reset = 28\n"          /* 5: past the header */
        "tft_backlight = -1\n"      /* 6 */
        "tft_rotation = 45\n"       /* 7 */
        "tft_rotation = 360\n"      /* 8 */
        "tft_bgr = maybe\n"         /* 9 */
        "tft_invert = 2\n"          /* 10 */
        "tft_hz = fast\n";          /* 11 */

    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 10);
    CHECK_EQ(s.tft_bad, 10);
    CHECK_STR(is.text[0], "badvalue display.backend 2");
    CHECK_STR(is.text[1], "badvalue display.tft_cs 3");
    CHECK_STR(is.text[2], "badvalue display.tft_dc 4");
    CHECK_STR(is.text[3], "badvalue display.tft_reset 5");
    CHECK_STR(is.text[7], "badvalue display.tft_bgr 9");
    CHECK_EQ(s.backend, PIPOS_BACKEND_HDMI);
    CHECK_EQ(s.tft.cs, 0);
    CHECK_EQ(s.tft.dc, 25);
    CHECK_EQ(s.tft.reset, 4);
    CHECK_EQ(s.tft.backlight, PIPOS_PIN_NONE);
    CHECK_EQ(s.tft.rotation, 90);
    CHECK_EQ(s.tft.bgr, 1);
    CHECK_EQ(s.tft.invert, 0);
    CHECK_EQ(s.tft.hz, 10000000);
}

TEST(display_tft_hz_clamps)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\ntft_hz = 1000000\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.tft.hz, 1000000);
    CHECK_EQ(parse("[display]\ntft_hz = 64000000\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.tft.hz, 64000000);
    CHECK_EQ(parse("[display]\ntft_hz = 999999\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(s.tft_bad, 1);
    CHECK_EQ(s.tft.hz, 1000000);
    CHECK_EQ(parse("[display]\ntft_hz = 64000001\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(s.tft.hz, 64000000);
    CHECK_EQ(parse("[display]\ntft_hz = 0\n", &s, &is, &line), 0);
    CHECK_EQ(s.tft.hz, 1000000);
}

/* Every pin the input layer, audio and the buses use is refused by name. */
TEST(display_pins_in_use_are_refused)
{
    static const int input[] = { 5, 6, 17, 22, 26, 27, 23, 24, 16 };
    static const int audio[] = { 18 };
    static const int bus[] = { 2, 3, 7, 8, 9, 10, 11, 14, 15 };
    static const char *const keys[] = { "tft_dc", "tft_reset", "tft_backlight" };
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;
    unsigned i, k;
    char text[96], want[64];
    int free_pins = 0;

    for (k = 0; k < 3; k++) {
        for (i = 0; i < sizeof(input) / sizeof(input[0]); i++) {
            snprintf(text, sizeof(text), "[display]\n%s = %d\n", keys[k], input[i]);
            CHECK_EQ(parse(text, &s, &is, &line), 0);
            CHECK_EQ(is.count, 1);
            snprintf(want, sizeof(want), "pin_input display.%s 2", keys[k]);
            CHECK_STR(is.text[0], want);
        }
        for (i = 0; i < sizeof(bus) / sizeof(bus[0]); i++) {
            snprintf(text, sizeof(text), "[display]\n%s = %d\n", keys[k], bus[i]);
            CHECK_EQ(parse(text, &s, &is, &line), 0);
            snprintf(want, sizeof(want), "pin_bus display.%s 2", keys[k]);
            CHECK_STR(is.text[0], want);
        }
        snprintf(text, sizeof(text), "[display]\n%s = %d\n", keys[k], audio[0]);
        CHECK_EQ(parse(text, &s, &is, &line), 0);
        snprintf(want, sizeof(want), "pin_audio display.%s 2", keys[k]);
        CHECK_STR(is.text[0], want);
        CHECK_EQ(s.tft.dc, 25);
        CHECK_EQ(s.tft.reset, 4);
        CHECK_EQ(s.tft.backlight, PIPOS_PIN_NONE);
    }
    CHECK_STR(pipos_tft_pin_refusal(40), "badvalue");
    CHECK_STR(pipos_tft_pin_refusal(-1), "badvalue");
    for (i = 0; i <= 27; i++) {
        free_pins += pipos_tft_pin_refusal((int)i) == NULL;
    }
    /* 0, 1, 4, 12, 13, 19, 20, 21, 25 */
    CHECK_EQ(free_pins, 9);
}

TEST(display_pins_must_differ)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\nbackend = tft\ntft_backlight = 4\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "pin_twice display.tft_backlight 0");
    CHECK_EQ(s.tft.backlight, PIPOS_PIN_NONE);
    CHECK_EQ(s.backend, PIPOS_BACKEND_TFT);
    CHECK_EQ(parse("[display]\nbackend = both\ntft_dc = 4\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "pin_twice display.tft_reset 0");
    CHECK_EQ(s.backend, PIPOS_BACKEND_HDMI);
    CHECK_EQ(s.tft_bad, 1);
    CHECK_EQ(parse("[display]\nbackend = both\ntft_dc = 4\ntft_reset = none\n", &s, &is, &line),
             0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.backend, PIPOS_BACKEND_BOTH);
}

TEST(display_test_key_is_unknown_when_shipped)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\ntft_test = panel\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "unknown display.tft_test 2");
}

TEST(holotape_slot)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    pipos_settings_default(&s);
    CHECK_EQ(s.holo_slot, 0);
    CHECK_EQ(parse("[holotape]\nslot = on\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.holo_slot, 1);
    CHECK_EQ(parse("[holotape]\nslot = OFF\n", &s, &is, &line), 0);
    CHECK_EQ(s.holo_slot, 0);
    CHECK_EQ(parse("[holotape]\nslot = yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "badvalue holotape.slot 2");
    CHECK_EQ(s.holo_slot, 0);
}

/* One clash: the slot goes off with one slot_clash report on `key`. */
static void check_clash(const char *display, const char *key)
{
    char text[160];
    char want[64];
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    snprintf(text, sizeof(text), "[holotape]\nslot = on\n[display]\n%s", display);
    snprintf(want, sizeof(want), "slot_clash display.%s 0", key);
    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], want);
    CHECK_EQ(s.holo_slot, 0);
    CHECK_STR(pipos_slot_clash(&s, 0), key);
    CHECK(pipos_slot_clash(&s, 1) == NULL);
}

/* No clash: the slot stays on and nothing is reported. */
static void check_apart(const char *display)
{
    char text[160];
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    snprintf(text, sizeof(text), "[holotape]\nslot = on\n[display]\n%s", display);
    CHECK_EQ(parse(text, &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.holo_slot, 1);
    CHECK(pipos_slot_clash(&s, 0) == NULL);
}

TEST(slot_clash_defaults)
{
    pipos_settings_t s;

    pipos_settings_default(&s);
    CHECK(pipos_slot_clash(&s, 0) == NULL);
    s.backend = PIPOS_BACKEND_BOTH;
    CHECK(pipos_slot_clash(&s, 0) == NULL);
    s.backend = PIPOS_BACKEND_TFT;
    CHECK(pipos_slot_clash(&s, 0) == NULL);
    check_apart("");
    check_apart("backend = tft\n");
    check_apart("backend = both\n");
    /* Free pins off the slot. */
    check_apart("backend = both\ntft_dc = 19\ntft_reset = 0\ntft_backlight = 1\n");
}

TEST(slot_clash_each)
{
    static const char *const backends[] = { "tft", "both" };
    static const int pins[] = { 12, 13, 20, 21 };
    char text[96];
    unsigned b, i;

    for (b = 0; b < 2; b++) {
        snprintf(text, sizeof(text), "backend = %s\ntft_cs = 1\n", backends[b]);
        check_clash(text, "tft_cs");
        for (i = 0; i < 4; i++) {
            snprintf(text, sizeof(text), "backend = %s\ntft_dc = %d\n", backends[b], pins[i]);
            check_clash(text, "tft_dc");
            snprintf(text, sizeof(text), "backend = %s\ntft_reset = %d\n", backends[b], pins[i]);
            check_clash(text, "tft_reset");
            snprintf(text, sizeof(text), "backend = %s\ntft_backlight = %d\n", backends[b],
                     pins[i]);
            check_clash(text, "tft_backlight");
        }
    }
}

TEST(slot_clash_rules)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    /* With hdmi, the panel keys are not used: no clash. */
    check_apart("tft_cs = 1\ntft_dc = 12\n");
    /* With the slot off, nothing to refuse. */
    CHECK_EQ(parse("[display]\nbackend = tft\ntft_cs = 1\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.holo_slot, 0);
    /* Several clashes: one report each, in key order. */
    CHECK_EQ(parse("[holotape]\nslot = on\n[display]\nbackend = both\ntft_cs = 1\n"
                   "tft_dc = 20\ntft_reset = 21\ntft_backlight = 13\n",
                   &s, &is, &line),
             0);
    CHECK_EQ(is.count, 4);
    CHECK_STR(is.text[0], "slot_clash display.tft_cs 0");
    CHECK_STR(is.text[1], "slot_clash display.tft_dc 0");
    CHECK_STR(is.text[2], "slot_clash display.tft_reset 0");
    CHECK_STR(is.text[3], "slot_clash display.tft_backlight 0");
    CHECK_EQ(s.holo_slot, 0);
    CHECK_EQ(s.backend, PIPOS_BACKEND_BOTH);
    /* A D/C clash between panel lines turns the panel off first: no slot clash. */
    CHECK_EQ(parse("[holotape]\nslot = on\n[display]\nbackend = tft\ntft_dc = 12\n"
                   "tft_reset = 12\n",
                   &s, &is, &line),
             0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "pin_twice display.tft_reset 0");
    CHECK_EQ(s.holo_slot, 1);
}

TEST(typing_keys)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[display]\nchar_delay_ms = 20\n[audio]\nkey_click = Yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.char_delay_ms, 20);
    CHECK_EQ(s.system_sound, 1);

    CHECK_EQ(parse("[display]\nchar_delay_ms = 100\n[audio]\nkey_click = off\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.char_delay_ms, 100);
    CHECK_EQ(s.system_sound, 0);

    CHECK_EQ(parse("[display]\nchar_delay_ms = 101\n[audio]\nkey_click = loud\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 2);
    CHECK_STR(is.text[0], "badvalue display.char_delay_ms 2");
    CHECK_STR(is.text[1], "badvalue audio.key_click 4");
    CHECK_EQ(s.char_delay_ms, 0);
    CHECK_EQ(s.system_sound, 0);

    CHECK_EQ(parse("[display]\nchar_delay_ms = -5\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(s.char_delay_ms, 0);
}

TEST(system_sound)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[audio]\nsystem_sound = yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.system_sound, 1);

    CHECK_EQ(parse("[audio]\nsystem_sound = Off\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.system_sound, 0);

    /* Bad values: reported once each, the default stays. */
    CHECK_EQ(parse("[audio]\nsystem_sound = loud\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "badvalue audio.system_sound 2");
    CHECK_EQ(s.system_sound, 0);
    CHECK_EQ(parse("[audio]\nsystem_sound =\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_EQ(s.system_sound, 0);

    /* Not in [display]. */
    CHECK_EQ(parse("[display]\nsystem_sound = yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "unknown display.system_sound 2");
    CHECK_EQ(s.system_sound, 0);
}

TEST(system_sound_wins_over_the_old_name)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[audio]\nkey_click = yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.system_sound, 1);

    /* Both given, in either order: system_sound decides, nothing is reported. */
    CHECK_EQ(parse("[audio]\nsystem_sound = no\nkey_click = yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.system_sound, 0);
    CHECK_EQ(parse("[audio]\nkey_click = yes\nsystem_sound = no\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 0);
    CHECK_EQ(s.system_sound, 0);
    CHECK_EQ(parse("[audio]\nkey_click = no\nsystem_sound = yes\n", &s, &is, &line), 0);
    CHECK_EQ(s.system_sound, 1);

    /* A bad old name is still reported, and changes nothing. */
    CHECK_EQ(parse("[audio]\nsystem_sound = yes\nkey_click = loud\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "badvalue audio.key_click 3");
    CHECK_EQ(s.system_sound, 1);

    /* A bad system_sound does not win: the old name's value stays. */
    CHECK_EQ(parse("[audio]\nsystem_sound = loud\nkey_click = yes\n", &s, &is, &line), 0);
    CHECK_EQ(is.count, 1);
    CHECK_STR(is.text[0], "badvalue audio.system_sound 2");
    CHECK_EQ(s.system_sound, 1);
}

/* [input]: the three control settings. */
static int input_ok(const char *text, pipos_settings_t *s, issues_t *is)
{
    unsigned line = 0;

    return parse(text, s, is, &line) == 0 && is->count == 0;
}

static int input_bad(const char *text, pipos_settings_t *s, issues_t *is)
{
    unsigned line = 0;

    return parse(text, s, is, &line) == 0 && is->count == 1;
}

TEST(input_defaults)
{
    pipos_settings_t s;

    pipos_settings_default(&s);
    CHECK_EQ(s.long_push_ms, 600);
    CHECK_EQ(s.power_hold_ms, 3000);
    CHECK_EQ(s.volume_step, 5);
}

TEST(input_every_key)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_ok("[input]\nlong_push_ms = 900\npower_hold_ms = 5000\nvolume_step = 10\n",
                   &s, &is));
    CHECK_EQ(s.long_push_ms, 900);
    CHECK_EQ(s.power_hold_ms, 5000);
    CHECK_EQ(s.volume_step, 10);
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_GREEN);
    CHECK_EQ(s.volume, 100);
    CHECK_EQ(s.beep, 1);
    CHECK_EQ(s.levels[PIPOS_SND_RADIO], 30);
}

TEST(input_long_push_edges)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_ok("[input]\nlong_push_ms = 300\n", &s, &is));
    CHECK_EQ(s.long_push_ms, 300);
    CHECK(input_ok("[input]\nlong_push_ms = 2000\n", &s, &is));
    CHECK_EQ(s.long_push_ms, 2000);
    CHECK(input_bad("[input]\nlong_push_ms = 299\n", &s, &is));
    CHECK_EQ(s.long_push_ms, 600);
    CHECK(input_bad("[input]\nlong_push_ms = 2001\n", &s, &is));
    CHECK_EQ(s.long_push_ms, 600);
}

TEST(input_power_hold_edges)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_ok("[input]\npower_hold_ms = 0\n", &s, &is));
    CHECK_EQ(s.power_hold_ms, 0);
    CHECK(input_ok("[input]\npower_hold_ms = 1000\n", &s, &is));
    CHECK_EQ(s.power_hold_ms, 1000);
    CHECK(input_ok("[input]\npower_hold_ms = 10000\n", &s, &is));
    CHECK_EQ(s.power_hold_ms, 10000);
    CHECK(input_bad("[input]\npower_hold_ms = 1\n", &s, &is));
    CHECK_EQ(s.power_hold_ms, 3000);
    CHECK(input_bad("[input]\npower_hold_ms = 999\n", &s, &is));
    CHECK_EQ(s.power_hold_ms, 3000);
    CHECK(input_bad("[input]\npower_hold_ms = 10001\n", &s, &is));
    CHECK_EQ(s.power_hold_ms, 3000);
}

TEST(input_volume_step_edges)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_ok("[input]\nvolume_step = 1\n", &s, &is));
    CHECK_EQ(s.volume_step, 1);
    CHECK(input_ok("[input]\nvolume_step = 25\n", &s, &is));
    CHECK_EQ(s.volume_step, 25);
    CHECK(input_bad("[input]\nvolume_step = 0\n", &s, &is));
    CHECK_EQ(s.volume_step, 5);
    CHECK(input_bad("[input]\nvolume_step = 26\n", &s, &is));
    CHECK_EQ(s.volume_step, 5);
}

TEST(input_text_is_no_number)
{
    static const char *const keys[] = { "long_push_ms", "power_hold_ms", "volume_step" };
    static const char *const values[] = { "", "600ms", "-1" };
    pipos_settings_t s;
    issues_t is;
    char text[64];
    unsigned k;
    unsigned v;

    for (k = 0; k < 3; k++) {
        for (v = 0; v < 3; v++) {
            snprintf(text, sizeof(text), "[input]\n%s =%s%s\n", keys[k], v ? " " : "",
                     values[v]);
            CHECK(input_bad(text, &s, &is));
            CHECK_EQ(s.long_push_ms, 600);
            CHECK_EQ(s.power_hold_ms, 3000);
            CHECK_EQ(s.volume_step, 5);
        }
    }
}

TEST(input_bad_value_is_reported)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[input]\nlong_push_ms = 1\npower_hold_ms = 500\nvolume_step = 26\n",
                   &s, &is, &line), 0);
    CHECK_EQ(is.count, 3);
    CHECK_STR(is.text[0], "badvalue input.long_push_ms 2");
    CHECK_STR(is.text[1], "badvalue input.power_hold_ms 3");
    CHECK_STR(is.text[2], "badvalue input.volume_step 4");
    CHECK_EQ(s.long_push_ms, 600);
    CHECK_EQ(s.power_hold_ms, 3000);
    CHECK_EQ(s.volume_step, 5);
}

TEST(input_bad_line_keeps_the_good_one)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[input]\nlong_push_ms = 900\npower_hold_ms = 0\nvolume_step = 10\n"
                   "long_push_ms = 5\npower_hold_ms = 5\nvolume_step = 50\n",
                   &s, &is, &line), 0);
    CHECK_EQ(is.count, 3);
    CHECK_STR(is.text[0], "badvalue input.long_push_ms 5");
    CHECK_EQ(s.long_push_ms, 900);
    CHECK_EQ(s.power_hold_ms, 0);
    CHECK_EQ(s.volume_step, 10);
}

TEST(input_later_key_wins)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_ok("[input]\nvolume_step = 10\nvolume_step = 20\n"
                   "long_push_ms = 900\nlong_push_ms = 1200\n"
                   "power_hold_ms = 0\npower_hold_ms = 4000\n", &s, &is));
    CHECK_EQ(s.volume_step, 20);
    CHECK_EQ(s.long_push_ms, 1200);
    CHECK_EQ(s.power_hold_ms, 4000);
}

TEST(input_sections)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_bad("[audio]\nvolume_step = 7\n", &s, &is));
    CHECK_STR(is.text[0], "unknown audio.volume_step 2");
    CHECK_EQ(s.volume_step, 5);
    CHECK_EQ(s.volume, 100);
    CHECK(input_bad("[display]\nlong_push_ms = 900\n", &s, &is));
    CHECK_STR(is.text[0], "unknown display.long_push_ms 2");
    CHECK_EQ(s.long_push_ms, 600);
    CHECK(input_bad("[input]\nvolume = 5\n", &s, &is));
    CHECK_STR(is.text[0], "unknown input.volume 2");
    CHECK_EQ(s.volume, 100);
    CHECK_EQ(s.volume_step, 5);
}

TEST(input_syntax_error_applies_nothing)
{
    pipos_settings_t s;
    issues_t is;
    unsigned line = 0;

    CHECK_EQ(parse("[input]\nlong_push_ms = 900\npower_hold_ms = 0\nvolume_step = 10\n"
                   "not a key line\n", &s, &is, &line), INI_ERR_SYNTAX);
    CHECK_EQ(line, 5);
    CHECK_EQ(s.long_push_ms, 600);
    CHECK_EQ(s.power_hold_ms, 3000);
    CHECK_EQ(s.volume_step, 5);
}

TEST(input_and_other_sections)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_ok("[display]\nscheme = amber\nline_delay_ms = 150\n"
                   "[input]\nlong_push_ms = 900\npower_hold_ms = 0\nvolume_step = 10\n"
                   "[audio]\nvolume = 40\nsfx = 20\nbeep = off\n", &s, &is));
    CHECK_EQ(s.scheme, CONSOLE_SCHEME_AMBER);
    CHECK_EQ(s.line_delay_ms, 150);
    CHECK_EQ(s.volume, 40);
    CHECK_EQ(s.levels[PIPOS_SND_SFX], 20);
    CHECK_EQ(s.beep, 0);
    CHECK_EQ(s.long_push_ms, 900);
    CHECK_EQ(s.power_hold_ms, 0);
    CHECK_EQ(s.volume_step, 10);
}

TEST(watchdog_defaults)
{
    pipos_settings_t s;

    pipos_settings_default(&s);
    CHECK_EQ(s.hang_ms, 10000);
    CHECK_EQ(s.hw_watchdog, 0);
    CHECK_EQ(s.power_restart_ms, 10000);
}

TEST(watchdog_hang_ms_edges)
{
    static const uint32_t good[] = { 0, 5000, 60000 };
    static const char *const bad[] = { "1", "4999", "60001", "", "10s", "-1" };
    pipos_settings_t s;
    issues_t is;
    char text[64];
    unsigned i;

    for (i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
        snprintf(text, sizeof(text), "[watchdog]\nhang_ms = %u\n", (unsigned)good[i]);
        CHECK(input_ok(text, &s, &is));
        CHECK_EQ(s.hang_ms, good[i]);
    }
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        snprintf(text, sizeof(text), "[watchdog]\nhang_ms = %s\n", bad[i]);
        CHECK(input_bad(text, &s, &is));
        CHECK_STR(is.text[0], "badvalue watchdog.hang_ms 2");
        CHECK_EQ(s.hang_ms, 10000);
    }
}

TEST(watchdog_hardware_values)
{
    static const char *const bad[] = { "", "yes", "1", "maybe" };
    pipos_settings_t s;
    issues_t is;
    char text[64];
    unsigned i;

    CHECK(input_ok("[watchdog]\nhardware = on\n", &s, &is));
    CHECK_EQ(s.hw_watchdog, 1);
    CHECK(input_ok("[watchdog]\nhardware = ON\n", &s, &is));
    CHECK_EQ(s.hw_watchdog, 1);
    CHECK(input_ok("[watchdog]\nhardware = on\nhardware = Off\n", &s, &is));
    CHECK_EQ(s.hw_watchdog, 0);
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        snprintf(text, sizeof(text), "[watchdog]\nhardware = %s\n", bad[i]);
        CHECK(input_bad(text, &s, &is));
        CHECK_STR(is.text[0], "badvalue watchdog.hardware 2");
        CHECK_EQ(s.hw_watchdog, 0);
    }
}

TEST(watchdog_keys_elsewhere_are_unknown)
{
    pipos_settings_t s;
    issues_t is;

    CHECK(input_bad("[input]\nhang_ms = 5000\n", &s, &is));
    CHECK_STR(is.text[0], "unknown input.hang_ms 2");
    CHECK_EQ(s.hang_ms, 10000);
    CHECK(input_bad("[watchdog]\npower_restart_ms = 20000\n", &s, &is));
    CHECK_STR(is.text[0], "unknown watchdog.power_restart_ms 2");
    CHECK_EQ(s.power_restart_ms, 10000);
}

TEST(input_power_restart_edges)
{
    static const char *const bad[] = { "30001", "", "20s", "-1" };
    pipos_settings_t s;
    issues_t is;
    char text[64];
    unsigned i;

    CHECK(input_ok("[input]\npower_restart_ms = 0\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 0);
    CHECK(input_ok("[input]\npower_restart_ms = 3001\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 3001);
    CHECK(input_ok("[input]\npower_restart_ms = 30000\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 30000);
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        snprintf(text, sizeof(text), "[input]\npower_restart_ms = %s\n", bad[i]);
        CHECK(input_bad(text, &s, &is));
        CHECK_STR(is.text[0], "badvalue input.power_restart_ms 2");
        CHECK_EQ(s.power_restart_ms, 10000);
    }
}

TEST(input_power_restart_against_hold)
{
    pipos_settings_t s;
    issues_t is;

    /* At and below the built-in hold of 3000. */
    CHECK(input_bad("[input]\npower_restart_ms = 3000\n", &s, &is));
    CHECK_STR(is.text[0], "badvalue input.power_restart_ms 2");
    CHECK_EQ(s.power_restart_ms, 10000);
    CHECK(input_bad("[input]\npower_restart_ms = 1\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 10000);

    /* The hold first, then the restart. */
    CHECK(input_ok("[input]\npower_hold_ms = 5000\npower_restart_ms = 5001\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 5001);
    CHECK(input_bad("[input]\npower_hold_ms = 5000\npower_restart_ms = 5000\n", &s, &is));
    CHECK_STR(is.text[0], "badvalue input.power_restart_ms 3");
    CHECK_EQ(s.power_restart_ms, 10000);

    /* The restart first, then the hold. */
    CHECK(input_ok("[input]\npower_restart_ms = 5001\npower_hold_ms = 5000\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 5001);
    CHECK(input_bad("[input]\npower_restart_ms = 5000\npower_hold_ms = 5000\n", &s, &is));
    CHECK_STR(is.text[0], "badvalue input.power_restart_ms 2");
    CHECK_EQ(s.power_restart_ms, 10000);
    CHECK(input_bad("[input]\npower_restart_ms = 4000\npower_hold_ms = 5000\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 10000);

    /* 0 turns it off whatever the hold; a hold of 0 never halts. */
    CHECK(input_ok("[input]\npower_hold_ms = 10000\npower_restart_ms = 0\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 0);
    CHECK(input_ok("[input]\npower_hold_ms = 0\npower_restart_ms = 1\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 1);
}

TEST(input_power_restart_default_against_hold)
{
    pipos_settings_t s;
    issues_t is;

    /* No line asks for a restart: the built-in 10000 is not above a hold of 10000, so it is off. */
    CHECK(input_ok("[input]\npower_hold_ms = 10000\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 0);
    CHECK(input_ok("[input]\npower_hold_ms = 9999\n", &s, &is));
    CHECK_EQ(s.power_restart_ms, 10000);
    /* A refused line and a hold the built-in value cannot pass. */
    CHECK(input_bad("[input]\npower_restart_ms = 9000\npower_hold_ms = 10000\n", &s, &is));
    CHECK_STR(is.text[0], "badvalue input.power_restart_ms 2");
    CHECK_EQ(s.power_restart_ms, 0);
}
