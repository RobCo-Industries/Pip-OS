/*
 * kernel/hang.c: the hang rule, with a clock the tests control.
 */
#include <stdint.h>

#include "hang.h"
#include "rc_test.h"

#define HANG 10000u

static pipos_hang_t armed(uint32_t hang_ms, unsigned run, uint32_t t0)
{
    pipos_hang_t h;

    pipos_hang_init(&h, hang_ms);
    pipos_hang_run(&h, run);
    pipos_hang_arm(&h, t0);
    return h;
}

/* One tick: the answer, and what and ms when it is a restart. */
static unsigned tick(pipos_hang_t *h, uint32_t t, unsigned *what, uint32_t *ms)
{
    *what = 0xFFu;
    *ms = 0xFFFFFFFFu;
    return pipos_hang_tick(h, t, what, ms);
}

TEST(not_armed_never_answers)
{
    pipos_hang_t h;
    unsigned what;
    uint32_t ms;

    pipos_hang_init(&h, HANG);
    pipos_hang_run(&h, PIPOS_HANG_RUN_ROM);
    CHECK_EQ(tick(&h, 0, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 0x7FFFFFFFu, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 0xFFFFFFFFu, &what, &ms), PIPOS_HANG_NONE);
}

TEST(zero_turns_it_off)
{
    static const unsigned runs[] = { PIPOS_HANG_RUN_KERNEL, PIPOS_HANG_RUN_ROM,
                                     PIPOS_HANG_RUN_TAPE };
    unsigned what;
    uint32_t ms;
    unsigned i;

    for (i = 0; i < 3; i++) {
        pipos_hang_t h = armed(0, runs[i], 100);

        CHECK_EQ(tick(&h, 100, &what, &ms), PIPOS_HANG_NONE);
        CHECK_EQ(tick(&h, 100 + HANG, &what, &ms), PIPOS_HANG_NONE);
        CHECK_EQ(tick(&h, 0x80000000u, &what, &ms), PIPOS_HANG_NONE);
    }
}

TEST(rom_hang_restarts)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_ROM, 1000);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, 1000 + HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 1000 + HANG, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(what, PIPOS_HANG_RUN_ROM);
    CHECK_EQ(ms, HANG);
    CHECK_STR(pipos_hang_what_name(what), "rom");
}

TEST(kernel_hang_restarts)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_KERNEL, 1000);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, 1000 + HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 1000 + HANG, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(what, PIPOS_HANG_RUN_KERNEL);
    CHECK_EQ(ms, HANG);
    CHECK_STR(pipos_hang_what_name(what), "kernel");
}

TEST(tape_hang_ends_the_tape_once)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_TAPE, 0);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_END_TAPE);
    CHECK_EQ(ms, HANG);
    CHECK_EQ(tick(&h, HANG + 10, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, HANG + 20, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 2 * HANG - 1, &what, &ms), PIPOS_HANG_NONE);
}

TEST(tape_told_to_end_restarts_with_no_progress)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_TAPE, 0);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_END_TAPE);
    CHECK_EQ(tick(&h, 2 * HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 2 * HANG, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(what, PIPOS_HANG_RUN_TAPE);
    CHECK_EQ(ms, 2 * HANG);
}

TEST(tape_end_by_the_caller)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_TAPE, 0);
    unsigned what;
    uint32_t ms;

    pipos_hang_tape_end(&h, 500);
    CHECK_EQ(tick(&h, 500 + HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 500 + HANG, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(what, PIPOS_HANG_RUN_TAPE);
}

TEST(tape_end_then_progress_in_time)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_TAPE, 0);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_END_TAPE);
    pipos_hang_run(&h, PIPOS_HANG_RUN_ROM);
    pipos_hang_progress(&h, 2 * HANG - 1);
    CHECK_EQ(tick(&h, 2 * HANG, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 3 * HANG - 2, &what, &ms), PIPOS_HANG_NONE);
}

TEST(progress_moves_the_limit)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_ROM, 0);
    unsigned what;
    uint32_t ms;

    pipos_hang_progress(&h, HANG - 1);
    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 2 * HANG - 2, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 2 * HANG - 1, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(ms, HANG);
}

TEST(rom_hang_after_a_tape_hang)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_TAPE, 0);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_END_TAPE);
    pipos_hang_run(&h, PIPOS_HANG_RUN_ROM);
    pipos_hang_progress(&h, HANG + 100);
    CHECK_EQ(tick(&h, 2 * HANG + 99, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 2 * HANG + 100, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(what, PIPOS_HANG_RUN_ROM);
    CHECK_EQ(ms, HANG);
}

TEST(second_tape_hang_ends_again)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_TAPE, 0);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_END_TAPE);
    pipos_hang_progress(&h, HANG + 1);
    CHECK_EQ(tick(&h, 2 * HANG + 1, &what, &ms), PIPOS_HANG_END_TAPE);
}

TEST(wrap_of_the_clock)
{
    uint32_t t0 = 0xFFFFFFFFu - 100u;
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_ROM, t0);
    pipos_hang_t k;
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, 0xFFFFFFFFu, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 5, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, t0 + HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, t0 + HANG, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(ms, HANG);

    k = armed(HANG, PIPOS_HANG_RUN_TAPE, t0);
    CHECK_EQ(tick(&k, t0 + HANG, &what, &ms), PIPOS_HANG_END_TAPE);
    CHECK_EQ(tick(&k, t0 + 2 * HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&k, t0 + 2 * HANG, &what, &ms), PIPOS_HANG_RESTART);
}

TEST(disarm_and_arm)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_ROM, 0);
    unsigned what;
    uint32_t ms;

    pipos_hang_disarm(&h);
    CHECK_EQ(tick(&h, HANG, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 5 * HANG, &what, &ms), PIPOS_HANG_NONE);
    pipos_hang_arm(&h, 5 * HANG);
    CHECK_EQ(tick(&h, 6 * HANG - 1, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(tick(&h, 6 * HANG, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(ms, HANG);
}

TEST(milliseconds_in_the_answer)
{
    pipos_hang_t h = armed(HANG, PIPOS_HANG_RUN_KERNEL, 200);
    unsigned what;
    uint32_t ms;

    CHECK_EQ(tick(&h, 200 + HANG + 1234, &what, &ms), PIPOS_HANG_RESTART);
    CHECK_EQ(ms, HANG + 1234);
}

TEST(what_names)
{
    CHECK_STR(pipos_hang_what_name(PIPOS_HANG_RUN_KERNEL), "kernel");
    CHECK_STR(pipos_hang_what_name(PIPOS_HANG_RUN_ROM), "rom");
    CHECK_STR(pipos_hang_what_name(PIPOS_HANG_RUN_TAPE), "tape");
    CHECK_STR(pipos_hang_what_name(7), "unknown");
}

/* A fake port: it takes `room` bytes, then refuses every one. */
typedef struct {
    char out[128];
    uint32_t len;
    uint32_t room;
    uint32_t calls;
} port_t;

static int port_put(void *ctx, char c)
{
    port_t *p = ctx;

    p->calls++;
    if (p->len >= p->room || p->len >= sizeof(p->out) - 1) {
        return 0;
    }
    p->out[p->len++] = c;
    p->out[p->len] = '\0';
    return 1;
}

TEST(send_dead_port_ends_within_the_bound)
{
    port_t p = { .room = 0 };
    uint32_t tries = 1000;

    CHECK_EQ(pipos_hang_send("\n@RC ev=hang\n", port_put, &p, &tries), 0);
    CHECK_EQ(p.calls, 1000);
    CHECK_EQ(tries, 0);
}

TEST(send_port_that_stops_reports_what_went)
{
    port_t p = { .room = 3 };
    uint32_t tries = 50;

    CHECK_EQ(pipos_hang_send("ab\ncd", port_put, &p, &tries), 3);
    CHECK_STR(p.out, "ab\r");
    CHECK_EQ(p.calls, 50);
    CHECK_EQ(tries, 0);
}

TEST(send_good_port_sends_the_whole_line)
{
    port_t p = { .room = 1000 };
    uint32_t tries = 1000;

    CHECK_EQ(pipos_hang_send("\n@RC ev=hang\n", port_put, &p, &tries), 15);
    CHECK_STR(p.out, "\r\n@RC ev=hang\r\n");
    CHECK_EQ(tries, 1000 - 15);
}

TEST(send_zero_tries_sends_nothing)
{
    port_t p = { .room = 1000 };
    uint32_t tries = 0;

    CHECK_EQ(pipos_hang_send("abc", port_put, &p, &tries), 0);
    CHECK_EQ(p.calls, 0);
}

/* The hardware watchdog: when to start it, kick it and stop it. */

TEST(hw_off_by_default_never_starts_nor_kicks)
{
    pipos_hang_t h;

    pipos_hang_init(&h, HANG);
    CHECK_EQ(pipos_hang_hw_arm(&h), 0);
    CHECK_EQ(pipos_hang_hw_kick(&h), 0);
    CHECK_EQ(pipos_hang_hw_stop(&h), 0);
}

TEST(tick_needed_when_rule_or_watchdog_is_on)
{
    pipos_hang_t h;

    pipos_hang_init(&h, 0);
    CHECK_EQ(pipos_hang_ticks(&h), 0);
    pipos_hang_hw(&h, 1);
    CHECK_EQ(pipos_hang_ticks(&h), 1);
    pipos_hang_init(&h, HANG);
    CHECK_EQ(pipos_hang_ticks(&h), 1);
}

TEST(hw_starts_once_at_the_end_of_the_boot)
{
    pipos_hang_t h;

    pipos_hang_init(&h, 0);
    pipos_hang_hw(&h, 1);
    CHECK_EQ(pipos_hang_hw_kick(&h), 0);
    CHECK_EQ(pipos_hang_hw_arm(&h), 1);
    CHECK_EQ(pipos_hang_hw_kick(&h), 1);
    CHECK_EQ(pipos_hang_hw_arm(&h), 0);
}

TEST(hw_kicks_with_hang_ms_zero)
{
    pipos_hang_t h;
    unsigned what;
    uint32_t ms;

    pipos_hang_init(&h, 0);
    pipos_hang_hw(&h, 1);
    pipos_hang_arm(&h, 0);
    (void)pipos_hang_hw_arm(&h);
    CHECK_EQ(tick(&h, 100000, &what, &ms), PIPOS_HANG_NONE);
    CHECK_EQ(pipos_hang_hw_kick(&h), 1);
}

TEST(hw_stop_at_a_halt_is_for_good)
{
    pipos_hang_t h;

    pipos_hang_init(&h, HANG);
    pipos_hang_hw(&h, 1);
    (void)pipos_hang_hw_arm(&h);
    CHECK_EQ(pipos_hang_hw_stop(&h), 1);
    CHECK_EQ(pipos_hang_hw_kick(&h), 0);
    CHECK_EQ(pipos_hang_hw_arm(&h), 0);
    CHECK_EQ(pipos_hang_hw_stop(&h), 0);
}

TEST(hw_halt_before_the_end_of_the_boot_never_starts_it)
{
    pipos_hang_t h;

    pipos_hang_init(&h, HANG);
    pipos_hang_hw(&h, 1);
    CHECK_EQ(pipos_hang_hw_stop(&h), 0);
    CHECK_EQ(pipos_hang_hw_arm(&h), 0);
}

TEST(hw_failed_start_goes_on_with_none)
{
    pipos_hang_t h;

    pipos_hang_init(&h, HANG);
    pipos_hang_hw(&h, 1);
    CHECK_EQ(pipos_hang_hw_arm(&h), 1);
    pipos_hang_hw_failed(&h);
    CHECK_EQ(pipos_hang_hw_kick(&h), 0);
    CHECK_EQ(pipos_hang_hw_arm(&h), 0);
    CHECK_EQ(pipos_hang_hw_stop(&h), 0);
}
