/*
 * kernel/rescue.c: when the rescue screen opens, its rows, the list knob
 * on them, each row's action and the screen text.
 */
#include <stdint.h>
#include <string.h>

#include <robco/rimg.h>

#include "rescue.h"
#include "rc_test.h"

static int held(int down_at_start, int released, int gpio_on, int down_now)
{
    pipos_rescue_hold_t h;

    pipos_rescue_hold_start(&h, down_at_start);
    if (released) {
        pipos_rescue_hold_key(&h, 1, 0);
        pipos_rescue_hold_key(&h, 1, 1);
    }
    return pipos_rescue_held(&h, gpio_on, down_now);
}

TEST(held_at_the_check_opens_with_control)
{
    CHECK_EQ(held(1, 0, 1, 1), 1);
    CHECK_EQ(pipos_rescue_why(1, 0, 1), PIPOS_RESCUE_WHY_CONTROL);
    CHECK_STR(pipos_rescue_why_name(PIPOS_RESCUE_WHY_CONTROL), "control");
}

TEST(not_held_does_not_open)
{
    CHECK_EQ(held(0, 0, 1, 0), 0);
    CHECK_EQ(pipos_rescue_why(0, 0, 1), PIPOS_RESCUE_WHY_NONE);
}

TEST(released_before_the_check_does_not_open)
{
    /* Down at power-on, up at the check. */
    CHECK_EQ(held(1, 0, 1, 0), 0);
    /* Released, then pressed again before the check. */
    CHECK_EQ(held(1, 1, 1, 1), 0);
}

TEST(a_script_release_does_not_count)
{
    pipos_rescue_hold_t h;

    /* Only the pin decides: a release from the script channel is not one. */
    pipos_rescue_hold_start(&h, 1);
    pipos_rescue_hold_key(&h, 0, 1);
    pipos_rescue_hold_key(&h, 0, 0);
    CHECK_EQ(pipos_rescue_held(&h, 1, 1), 1);
    /* Nor does a script press open the screen with the pin up. */
    pipos_rescue_hold_start(&h, 0);
    pipos_rescue_hold_key(&h, 0, 1);
    CHECK_EQ(pipos_rescue_held(&h, 1, 0), 0);
}

TEST(pressed_after_power_on_does_not_open)
{
    CHECK_EQ(held(0, 0, 1, 1), 0);
}

TEST(gpio_backend_off_does_not_open)
{
    /* QEMU with no lines driven: every line low, the guard turns the backend off. */
    CHECK_EQ(held(1, 0, 0, 1), 0);
}

TEST(lost_expander_has_no_say)
{
    CHECK_EQ(pipos_rescue_why(0, 1, 1), PIPOS_RESCUE_WHY_NONE);
    CHECK_EQ(pipos_rescue_why(1, 1, 1), PIPOS_RESCUE_WHY_CONTROL);
}

TEST(bad_rom_opens_with_rom_and_restart_only)
{
    int push;
    int xpad;

    for (push = 0; push < 2; push++) {
        for (xpad = 0; xpad < 2; xpad++) {
            pipos_rescue_t r;
            unsigned why = pipos_rescue_why(push, xpad, 0);

            CHECK_EQ(why, PIPOS_RESCUE_WHY_ROM);
            pipos_rescue_open(&r, why, 0, push);
            CHECK_EQ(r.count, 1);
            CHECK_EQ(r.rows[0], PIPOS_RESCUE_ROW_RESTART);
        }
    }
    CHECK_STR(pipos_rescue_why_name(PIPOS_RESCUE_WHY_ROM), "rom");
}

TEST(good_rom_shows_three_rows)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 1);
    CHECK_EQ(r.count, 3);
    CHECK_EQ(r.rows[0], PIPOS_RESCUE_ROW_START);
    CHECK_EQ(r.rows[1], PIPOS_RESCUE_ROW_DEFAULTS);
    CHECK_EQ(r.rows[2], PIPOS_RESCUE_ROW_RESTART);
    CHECK_EQ(r.sel, 0);
}

TEST(turn_moves_and_stops_at_the_ends)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 0);
    pipos_rescue_turn(&r, -1);
    CHECK_EQ(r.sel, 0);
    pipos_rescue_turn(&r, 1);
    CHECK_EQ(r.sel, 1);
    pipos_rescue_turn(&r, 1);
    CHECK_EQ(r.sel, 2);
    pipos_rescue_turn(&r, 1);
    CHECK_EQ(r.sel, 2);
    pipos_rescue_turn(&r, -5);
    CHECK_EQ(r.sel, 0);
    pipos_rescue_turn(&r, 7);
    CHECK_EQ(r.sel, 2);
    pipos_rescue_turn(&r, 0);
    CHECK_EQ(r.sel, 2);
    pipos_rescue_turn(&r, INT32_MIN);
    CHECK_EQ(r.sel, 0);
}

TEST(turn_on_one_row_stays)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_ROM, 0, 0);
    pipos_rescue_turn(&r, 1);
    CHECK_EQ(r.sel, 0);
    pipos_rescue_turn(&r, -1);
    CHECK_EQ(r.sel, 0);
}

TEST(push_down_from_power_on_chooses_nothing)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 1);
    /* A press while it is still down, such as a second source, does nothing. */
    CHECK_EQ(pipos_rescue_push(&r, 1, 1), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 1, 0), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 1, 1), PIPOS_RESCUE_ACT_START);
}

TEST(push_up_at_open_chooses_at_once)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_ROM, 0, 0);
    CHECK_EQ(pipos_rescue_push(&r, 1, 1), PIPOS_RESCUE_ACT_RESTART);
}

TEST(release_chooses_nothing)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 0);
    CHECK_EQ(pipos_rescue_push(&r, 1, 0), PIPOS_RESCUE_ACT_NONE);
}

TEST(a_script_release_does_not_arm_the_rows)
{
    pipos_rescue_t r;

    /* Held at the check: only a release on the pin arms the rows. */
    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 1);
    CHECK_EQ(pipos_rescue_push(&r, 0, 0), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 0, 1), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(r.armed, 0);
    CHECK_EQ(pipos_rescue_push(&r, 1, 0), PIPOS_RESCUE_ACT_NONE);
    /* Once armed, a press of either source chooses. */
    CHECK_EQ(pipos_rescue_push(&r, 0, 1), PIPOS_RESCUE_ACT_START);
}

TEST(each_row_action)
{
    pipos_rescue_t r;
    unsigned i;
    static const unsigned want[] = { PIPOS_RESCUE_ACT_START, PIPOS_RESCUE_ACT_DEFAULTS,
                                     PIPOS_RESCUE_ACT_RESTART };

    for (i = 0; i < 3; i++) {
        pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 1);
        pipos_rescue_push(&r, 1, 0);
        pipos_rescue_turn(&r, (int32_t)i);
        CHECK_EQ(pipos_rescue_push(&r, 1, 1), want[i]);
        CHECK_EQ(pipos_rescue_action(r.rows[i]), want[i]);
    }
    CHECK_EQ(pipos_rescue_action(99), PIPOS_RESCUE_ACT_NONE);
    CHECK_STR(pipos_rescue_row_name(PIPOS_RESCUE_ROW_DEFAULTS), "START WITH DEFAULTS");
}

static int has_line(char lines[][PIPOS_RESCUE_COLS + 1], unsigned n, const char *want)
{
    unsigned i;

    for (i = 0; i < n; i++) {
        if (strcmp(lines[i], want) == 0) {
            return 1;
        }
    }
    return 0;
}

TEST(screen_text_for_a_held_push)
{
    char out[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    pipos_rescue_info_t info = { 1, RIMG_OK, "DEITRIX", 0x030003u, "ok",
                                 PIPOS_RESCUE_LEVELS_READ, NULL };
    pipos_rescue_t r;
    unsigned n;
    unsigned i;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 1);
    pipos_rescue_turn(&r, 1);
    n = pipos_rescue_lines(&r, &info, out);
    CHECK(n <= PIPOS_RESCUE_LINES);
    for (i = 0; i < n; i++) {
        CHECK(strlen(out[i]) <= PIPOS_RESCUE_COLS);
    }
    CHECK(has_line(out, n, "PIP-OS RESCUE START"));
    CHECK(has_line(out, n, "OPENED BY: PUSH HELD AT POWER-ON"));
    CHECK(has_line(out, n, "ROM(1): VALID"));
    CHECK(has_line(out, n, "  DEITRIX 3.0.3"));
    CHECK(has_line(out, n, "PIPOS.CFG: READ"));
    CHECK(has_line(out, n, "STORED LEVELS: READ"));
    CHECK(has_line(out, n, "  START"));
    CHECK(has_line(out, n, "> START WITH DEFAULTS"));
    CHECK(has_line(out, n, "  RESTART"));
    CHECK(has_line(out, n, "RELEASE THE PUSH, THEN CHOOSE"));
}

TEST(control_with_the_pin_up_at_open_chooses_on_the_first_press)
{
    char out[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    pipos_rescue_info_t info = { 1, RIMG_OK, "DEITRIX", 0x030003u, "ok",
                                 PIPOS_RESCUE_LEVELS_READ, NULL };
    pipos_rescue_t r;
    unsigned n;

    /* The push was let go before the screen opened: the pin reads up. */
    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 0);
    n = pipos_rescue_lines(&r, &info, out);
    CHECK(has_line(out, n, "TURN TO MOVE, PUSH TO CHOOSE"));
    CHECK(!has_line(out, n, "RELEASE THE PUSH, THEN CHOOSE"));
    CHECK_EQ(pipos_rescue_push(&r, 1, 1), PIPOS_RESCUE_ACT_START);
}

TEST(rom_with_the_pin_down_at_open_waits_for_a_pin_release)
{
    pipos_rescue_t r;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_ROM, 0, 1);
    CHECK_EQ(pipos_rescue_push(&r, 1, 1), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 0, 0), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 0, 1), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 1, 0), PIPOS_RESCUE_ACT_NONE);
    CHECK_EQ(pipos_rescue_push(&r, 0, 1), PIPOS_RESCUE_ACT_RESTART);
}

TEST(screen_text_keeps_valid_for_the_longest_name)
{
    char out[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    pipos_rescue_info_t info = { 1, RIMG_OK, "ABCDEFGHIJKLMNOP", 0xFFFFFFFFu, "ok",
                                 PIPOS_RESCUE_LEVELS_NONE, NULL };
    pipos_rescue_t r;
    unsigned n;
    unsigned i;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_CONTROL, 1, 1);
    n = pipos_rescue_lines(&r, &info, out);
    CHECK(n <= PIPOS_RESCUE_LINES);
    for (i = 0; i < n; i++) {
        CHECK(strlen(out[i]) <= PIPOS_RESCUE_COLS);
    }
    CHECK(has_line(out, n, "ROM(1): VALID"));
    CHECK(has_line(out, n, "  ABCDEFGHIJKLMNOP 65535.255.255"));
}

TEST(screen_text_for_a_missing_rom)
{
    char out[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    pipos_rescue_info_t info = { 1, RIMG_E_NOFILE, NULL, 0, "nofile",
                                 PIPOS_RESCUE_LEVELS_BAD, "magic" };
    pipos_rescue_t r;
    unsigned n;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_ROM, 0, 0);
    n = pipos_rescue_lines(&r, &info, out);
    CHECK(has_line(out, n, "OPENED BY: ROM NOT USABLE"));
    CHECK(has_line(out, n, "ROM(1): MISSING"));
    CHECK(has_line(out, n, "PIPOS.CFG: NOT FOUND"));
    CHECK(has_line(out, n, "STORED LEVELS: NOT USED, MAGIC"));
    CHECK(has_line(out, n, "> RESTART"));
    CHECK(!has_line(out, n, "  START"));
    CHECK(has_line(out, n, "TURN TO MOVE, PUSH TO CHOOSE"));
}

TEST(screen_text_for_a_damaged_rom)
{
    char out[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    pipos_rescue_info_t info = { 1, RIMG_E_CRC, NULL, 0, "ok", PIPOS_RESCUE_LEVELS_NONE, NULL };
    pipos_rescue_t r;
    unsigned n;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_ROM, 0, 0);
    n = pipos_rescue_lines(&r, &info, out);
    CHECK(has_line(out, n, "ROM(1): PRESENT, NOT VALID"));
    CHECK(has_line(out, n, "  CHECKSUM MISMATCH"));
    CHECK(has_line(out, n, "STORED LEVELS: NONE"));
}

TEST(screen_text_with_no_card)
{
    char out[PIPOS_RESCUE_LINES][PIPOS_RESCUE_COLS + 1];
    pipos_rescue_info_t info = { 0, RIMG_E_IO, NULL, 0, "nocard", PIPOS_RESCUE_LEVELS_NONE, NULL };
    pipos_rescue_t r;
    unsigned n;

    pipos_rescue_open(&r, PIPOS_RESCUE_WHY_ROM, 0, 0);
    n = pipos_rescue_lines(&r, &info, out);
    CHECK(has_line(out, n, "ROM(1): NO SD CARD"));
    CHECK(has_line(out, n, "PIPOS.CFG: NO SD CARD"));
}
