/*
 * kernel/controls.c: the rules of the control layout in
 * PIPOS_ABI.md, with a clock the tests control.
 */
#include <stdint.h>

#include <pipos/abi.h>

#include "controls.h"
#include "rc_test.h"

#define N PIPOS_CTL_PUSH_OUT_MAX

static pipos_ctl_push_t push(void)
{
    pipos_ctl_push_t p;

    pipos_ctl_push_init(&p);
    return p;
}

/* Press at t0, release at t1, check a full click. */
static void check_click(pipos_ctl_push_t *p, uint32_t t0, uint32_t t1, uint32_t hold)
{
    pipos_ctl_ev_t o[N];

    CHECK_EQ(pipos_ctl_push_key(p, INPUT_SRC_GPIO, INPUT_PRESS, t0, hold, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_PRESS);
    CHECK_EQ(o[0].time_ms, t0);
    CHECK_EQ(pipos_ctl_push_key(p, INPUT_SRC_GPIO, INPUT_RELEASE, t1, hold, o), 2);
    CHECK_EQ(o[0].value, PIP_EV_RELEASE);
    CHECK_EQ(o[0].time_ms, t1);
    CHECK_EQ(o[1].value, PIP_EV_CLICK);
    CHECK_EQ(o[1].time_ms, t1);
}

/* Press at t0, release at t1 with no poll, check a long push stamped at the release. */
static void check_long(pipos_ctl_push_t *p, uint32_t t0, uint32_t t1, uint32_t hold)
{
    pipos_ctl_ev_t o[N];

    CHECK_EQ(pipos_ctl_push_key(p, INPUT_SRC_GPIO, INPUT_PRESS, t0, hold, o), 1);
    CHECK_EQ(pipos_ctl_push_key(p, INPUT_SRC_GPIO, INPUT_RELEASE, t1, hold, o), 2);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(o[0].time_ms, t1);
    CHECK_EQ(o[1].value, PIP_EV_RELEASE);
    CHECK_EQ(o[1].time_ms, t1);
}

/* Press at t0, polls just before and at the hold time. */
static void check_poll(uint32_t t0, uint32_t hold)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, t0, hold, o);
    CHECK_EQ(pipos_ctl_push_poll(&p, t0 + hold - 1, hold, o), 0);
    CHECK_EQ(pipos_ctl_push_poll(&p, t0 + hold, hold, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(o[0].time_ms, t0 + hold);
    CHECK_EQ(pipos_ctl_push_poll(&p, t0 + hold + 50, hold, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, t0 + hold + 100, hold, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_RELEASE);
}

TEST(constants)
{
    CHECK_EQ(PIP_EV_LONG, 2);
    CHECK_EQ(PIP_EV_CLICK, 3);
    CHECK_EQ(PIP_SCREEN_OFF, 0);
    CHECK_EQ(PIP_SCREEN_ON, 1);
    CHECK_EQ(PIP_SCREEN_LIGHT, 2);
    CHECK_EQ(PIP_LONG_PUSH_MS, 600);
    CHECK_EQ(PIP_POWER_HOLD_MS, 3000);
    CHECK_EQ(PIP_VOLUME_STEP, 5);
    CHECK_EQ(PIP_MODE_EXIT_MS, 1000);
    CHECK_EQ(PIP_MODE_STAT, 0);
    CHECK_EQ(PIP_MODE_INV, 1);
    CHECK_EQ(PIP_MODE_DATA, 2);
    CHECK_EQ(PIP_MODE_MAP, 3);
    CHECK_EQ(PIP_MODE_RADIO, 4);
    CHECK_EQ(PIP_MODE_COUNT, 5);
    CHECK_EQ(PIP_DIAL_LIST, 0);
    CHECK_EQ(PIP_DIAL_SUB, 1);
    CHECK_EQ(PIP_DIAL_TUNE, 2);
    CHECK_EQ(PIP_DIAL_COUNT, 3);
}

TEST(push_click)
{
    pipos_ctl_push_t p = push();

    check_click(&p, 1000, 1599, 600);
}

TEST(push_long_by_poll)
{
    check_poll(1000, 600);
}

TEST(push_late_poll)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_poll(&p, 4000, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(o[0].time_ms, 4000);
}

TEST(push_late_release_stamps)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 5000, 600, o), 2);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(o[0].time_ms, 5000);
    CHECK_EQ(o[1].value, PIP_EV_RELEASE);
    CHECK_EQ(o[1].time_ms, 5000);
}

/* Another event stamped at 3000 between the press and a late poll or release. */
TEST(push_long_not_before_another_stamp)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];
    uint32_t other = 3000;

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_poll(&p, 3500, 600, o), 1);
    CHECK((int32_t)(o[0].time_ms - other) >= 0);
    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 3600, 600, o);

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 10000, 600, o);
    other = 12000;
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 12500, 600, o), 2);
    CHECK((int32_t)(o[0].time_ms - other) >= 0);
    CHECK((int32_t)(o[1].time_ms - o[0].time_ms) >= 0);
}

TEST(push_release_taken_late)
{
    pipos_ctl_push_t p = push();

    check_long(&p, 1000, 5000, 600);
}

TEST(push_edge)
{
    pipos_ctl_push_t p = push();

    check_click(&p, 1000, 1599, 600);
    check_long(&p, 2000, 2600, 600);
}

TEST(push_hold_is_argument)
{
    pipos_ctl_push_t p = push();

    check_click(&p, 1000, 1299, 300);
    check_long(&p, 2000, 2300, 300);
    check_click(&p, 3000, 4999, 2000);
    check_long(&p, 6000, 8000, 2000);
    check_poll(1000, 300);
    check_poll(1000, 2000);
}

TEST(push_across_image)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    pipos_ctl_push_image(&p);
    CHECK_EQ(pipos_ctl_push_poll(&p, 90000, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 91000, 600, o), 0);
    check_click(&p, 92000, 92100, 600);
}

TEST(push_across_image_after_long)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_poll(&p, 1600, 600, o), 1);
    pipos_ctl_push_image(&p);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 2000, 600, o), 0);
    check_click(&p, 3000, 3100, 600);
}

TEST(push_image_while_up)
{
    pipos_ctl_push_t p = push();

    pipos_ctl_push_image(&p);
    check_click(&p, 1000, 1100, 600);
}

TEST(push_lost)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_LOST, 1100, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_poll(&p, 9000, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 9100, 600, o), 0);
    check_click(&p, 10000, 10100, 600);
}

TEST(push_key_hold)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    CHECK_EQ(pipos_ctl_push_hold(&p, 1000, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_PRESS);
    CHECK(p.key_hold);
    /* A second hold while the push is down does nothing. */
    CHECK_EQ(pipos_ctl_push_hold(&p, 1100, 600, o), 0);
    CHECK_EQ(p.press_ms, 1000);
}

/* Library events never end a synthetic hold: it ends by its own time. */
TEST(push_key_hold_owns_its_push)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_hold(&p, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 1100, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_SCRIPT, INPUT_LOST, 1200, 600, o), 0);
    CHECK(p.key_hold);
    CHECK_EQ(pipos_ctl_push_tick(&p, 0, 1600, 600, o), 2);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(o[1].value, PIP_EV_RELEASE);
    CHECK(!p.key_hold);
    CHECK(!p.down);
}

/* A press has one owner, the source that started it, and only its owner ends it. */
TEST(push_serial_enter_while_gpio_held)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o), 1);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_SERIAL, INPUT_PRESS, 1100, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_SERIAL, INPUT_RELEASE, 1100, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_tick(&p, 1, 1600, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 2000, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_RELEASE);
}

TEST(push_script_release_while_gpio_held)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_SCRIPT, INPUT_RELEASE, 1100, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_SCRIPT, INPUT_LOST, 1150, 600, o), 0);
    CHECK(p.down);
    CHECK_EQ(p.press_ms, 1000);
}

TEST(push_gpio_release_ends_gpio_press)
{
    pipos_ctl_push_t p = push();

    check_click(&p, 1000, 1100, 600);
}

/* A press found by the repair has no known source: the first release ends it. */
TEST(push_found_any_release)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_found(&p, 1000, o);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_SCRIPT, INPUT_RELEASE, 1100, 600, o), 2);
    CHECK_EQ(o[1].value, PIP_EV_CLICK);
}

/* A release the kernel never got: a release, never a long push, never a click. */
/* A synthetic tap while the physical push is held is skipped whole. */
TEST(push_tap_while_down)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[PIPOS_CTL_TAP_OUT_MAX];

    CHECK_EQ(pipos_ctl_push_tap(&p, 100, 600, o), 3);
    CHECK_EQ(o[0].value, PIP_EV_PRESS);
    CHECK_EQ(o[1].value, PIP_EV_RELEASE);
    CHECK_EQ(o[2].value, PIP_EV_CLICK);
    CHECK_EQ(o[2].time_ms, 100);
    CHECK_EQ(p.down, 0);
    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_tap(&p, 1100, 600, o), 0);
    CHECK_EQ(p.down, 1);
    CHECK_EQ(p.press_ms, 1000);
    CHECK_EQ(pipos_ctl_push_poll(&p, 1600, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
}

/*
 * The push state machine as one table: each state crossed with each
 * input, the events the image gets and the state after. The press of a
 * state is at T0, an input comes at T1, less than the hold time later,
 * and time passing comes at T0 plus the hold time. The library shows the
 * push down while the physical key or a dead press holds it. A press from
 * a library source belongs to GPIO, the owner source. The other source is
 * the serial console. S_FOUND is a press the lost-press repair found.
 */
#define T0      1000u
#define T1      1100u
#define HOLD    500u
#define OWN     INPUT_SRC_GPIO
#define OTHER   INPUT_SRC_SERIAL

enum { S_UP, S_DOWN, S_HOLD, S_FOUND, S_DEAD, S_DEAD_UP, S_COUNT };
enum { I_PRESS_OWN, I_PRESS_OTHER, I_RELEASE_OWN, I_RELEASE_OTHER, I_LOST_OWN, I_LOST_OTHER,
       I_TAP, I_HOLD, I_TIME, I_GONE, I_FOUND, I_START, I_END, I_COUNT };

static const int state_lib_down[S_COUNT] = { 0, 1, 0, 1, 1, 0 };

static pipos_ctl_push_t make_state(int s)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    if (s == S_HOLD) {
        pipos_ctl_push_hold(&p, T0, HOLD, o);
    } else if (s == S_FOUND) {
        pipos_ctl_push_found(&p, T0, o);
    } else if (s != S_UP) {
        pipos_ctl_push_key(&p, OWN, INPUT_PRESS, T0, HOLD, o);
    }
    if (s == S_DEAD || s == S_DEAD_UP) {
        pipos_ctl_push_image_change(&p, 1, T0, HOLD);
    }
    if (s == S_DEAD_UP) {
        pipos_ctl_push_key(&p, OWN, INPUT_RELEASE, T0 + 50, HOLD, o);
    }
    return p;
}

/* Feeds one input. Returns the events for the image; image hooks send none. */
static unsigned feed(pipos_ctl_push_t *p, int s, int in, pipos_ctl_ev_t o[PIPOS_CTL_TAP_OUT_MAX])
{
    switch (in) {
    case I_PRESS_OWN:
        return pipos_ctl_push_key(p, OWN, INPUT_PRESS, T1, HOLD, o);
    case I_PRESS_OTHER:
        return pipos_ctl_push_key(p, OTHER, INPUT_PRESS, T1, HOLD, o);
    case I_RELEASE_OWN:
        return pipos_ctl_push_key(p, OWN, INPUT_RELEASE, T1, HOLD, o);
    case I_RELEASE_OTHER:
        return pipos_ctl_push_key(p, OTHER, INPUT_RELEASE, T1, HOLD, o);
    case I_LOST_OWN:
        return pipos_ctl_push_key(p, OWN, INPUT_LOST, T1, HOLD, o);
    case I_LOST_OTHER:
        return pipos_ctl_push_key(p, OTHER, INPUT_LOST, T1, HOLD, o);
    case I_TAP:
        return pipos_ctl_push_tap(p, T1, HOLD, o);
    case I_HOLD:
        return pipos_ctl_push_hold(p, T1, HOLD, o);
    case I_TIME:
        return pipos_ctl_push_tick(p, state_lib_down[s], T0 + HOLD, HOLD, o);
    case I_GONE:
        return pipos_ctl_push_repair(p, 0, T1, o);
    case I_FOUND:
        return pipos_ctl_push_repair(p, 1, T1, o);
    default:
        pipos_ctl_push_image_change(p, state_lib_down[s], T1, HOLD);
        return 0;
    }
}

/* Events as digits, value plus 1, in order: 231 is press, long, release. */
#define E_PRESS     2
#define E_RELEASE   1
#define E_LONG      3
#define E_CLICK     4

/* The state after, as down, long_sent, dead, key_hold and the owner while down. */
#define UP              { 0, 0, 0, 0, 0 }
#define DOWN_BY(o)      { 1, 0, 0, 0, o }
#define LONG_SENT       { 1, 1, 0, 0, OWN }
#define HELD            { 1, 0, 0, 1, PIPOS_CTL_OWNER_HOLD }
#define FOUND           { 1, 0, 0, 0, PIPOS_CTL_OWNER_FOUND }
#define DEAD            { 1, 0, 1, 0, OWN }
#define DOWN            DOWN_BY(OWN)

typedef struct cell {
    unsigned events;
    uint8_t next[5];
} cell_t;

static const cell_t push_table[S_COUNT][I_COUNT] = {
    [S_UP] = {
        [I_PRESS_OWN] = { 2, DOWN },
        [I_PRESS_OTHER] = { 2, DOWN_BY(OTHER) },
        [I_RELEASE_OWN] = { 0, UP },
        [I_RELEASE_OTHER] = { 0, UP },
        [I_LOST_OWN] = { 0, UP },
        [I_LOST_OTHER] = { 0, UP },
        [I_TAP] = { 214, UP },
        [I_HOLD] = { 2, HELD },
        [I_TIME] = { 0, UP },
        [I_GONE] = { 0, UP },
        [I_FOUND] = { 2, FOUND },
        [I_START] = { 0, UP },
        [I_END] = { 0, UP },
    },
    [S_DOWN] = {
        [I_PRESS_OWN] = { 0, DOWN },
        [I_PRESS_OTHER] = { 0, DOWN },
        [I_RELEASE_OWN] = { 14, UP },
        [I_RELEASE_OTHER] = { 0, DOWN },
        [I_LOST_OWN] = { 0, UP },
        [I_LOST_OTHER] = { 0, DOWN },
        [I_TAP] = { 0, DOWN },
        [I_HOLD] = { 0, DOWN },
        [I_TIME] = { 3, LONG_SENT },
        [I_GONE] = { 1, UP },
        [I_FOUND] = { 0, DOWN },
        [I_START] = { 0, DEAD },
        [I_END] = { 0, DEAD },
    },
    [S_HOLD] = {
        [I_PRESS_OWN] = { 0, HELD },
        [I_PRESS_OTHER] = { 0, HELD },
        [I_RELEASE_OWN] = { 0, HELD },
        [I_RELEASE_OTHER] = { 0, HELD },
        [I_LOST_OWN] = { 0, HELD },
        [I_LOST_OTHER] = { 0, HELD },
        [I_TAP] = { 0, HELD },
        [I_HOLD] = { 0, HELD },
        [I_TIME] = { 31, UP },
        [I_GONE] = { 0, HELD },
        [I_FOUND] = { 0, HELD },
        [I_START] = { 0, UP },
        [I_END] = { 0, UP },
    },
    [S_FOUND] = {
        [I_PRESS_OWN] = { 0, FOUND },
        [I_PRESS_OTHER] = { 0, FOUND },
        [I_RELEASE_OWN] = { 14, UP },
        [I_RELEASE_OTHER] = { 14, UP },
        [I_LOST_OWN] = { 0, UP },
        [I_LOST_OTHER] = { 0, UP },
        [I_TAP] = { 0, FOUND },
        [I_HOLD] = { 0, FOUND },
        [I_TIME] = { 3, { 1, 1, 0, 0, PIPOS_CTL_OWNER_FOUND } },
        [I_GONE] = { 1, UP },
        [I_FOUND] = { 0, FOUND },
        [I_START] = { 0, { 1, 0, 1, 0, PIPOS_CTL_OWNER_FOUND } },
        [I_END] = { 0, { 1, 0, 1, 0, PIPOS_CTL_OWNER_FOUND } },
    },
    [S_DEAD] = {
        [I_PRESS_OWN] = { 0, DEAD },
        [I_PRESS_OTHER] = { 0, DEAD },
        [I_RELEASE_OWN] = { 0, UP },
        [I_RELEASE_OTHER] = { 0, DEAD },
        [I_LOST_OWN] = { 0, UP },
        [I_LOST_OTHER] = { 0, DEAD },
        [I_TAP] = { 0, DEAD },
        [I_HOLD] = { 0, DEAD },
        [I_TIME] = { 0, DEAD },
        [I_GONE] = { 0, UP },
        [I_FOUND] = { 0, DEAD },
        [I_START] = { 0, DEAD },
        [I_END] = { 0, DEAD },
    },
    [S_DEAD_UP] = {
        [I_PRESS_OWN] = { 2, DOWN },
        [I_PRESS_OTHER] = { 2, DOWN_BY(OTHER) },
        [I_RELEASE_OWN] = { 0, UP },
        [I_RELEASE_OTHER] = { 0, UP },
        [I_LOST_OWN] = { 0, UP },
        [I_LOST_OTHER] = { 0, UP },
        [I_TAP] = { 214, UP },
        [I_HOLD] = { 2, HELD },
        [I_TIME] = { 0, UP },
        [I_GONE] = { 0, UP },
        [I_FOUND] = { 2, FOUND },
        [I_START] = { 0, UP },
        [I_END] = { 0, UP },
    },
};

TEST(push_table)
{
    int s;
    int in;

    for (s = 0; s < S_COUNT; s++) {
        for (in = 0; in < I_COUNT; in++) {
            const cell_t *c = &push_table[s][in];
            pipos_ctl_push_t p = make_state(s);
            pipos_ctl_ev_t o[PIPOS_CTL_TAP_OUT_MAX];
            unsigned n = feed(&p, s, in, o);
            unsigned got = 0;
            unsigned i;

            for (i = 0; i < n; i++) {
                got = got * 10 + (unsigned)o[i].value + 1;
            }
            /* The cell number leads each value, so a failure names its cell. */
            unsigned id = (unsigned)(s * 100 + in) * 10000u;
            /* long_sent and the owner mean nothing once the push is up. */
            unsigned st = p.down * 1000u + (p.down ? p.long_sent : 0) * 100u + p.dead * 10u +
                          p.key_hold;
            unsigned want = c->next[0] * 1000u + c->next[1] * 100u + c->next[2] * 10u +
                            c->next[3];

            CHECK_EQ(id + got, id + c->events);
            CHECK_EQ(id + st, id + want);
            CHECK_EQ(id + (p.down ? p.owner : 0u), id + c->next[4]);
        }
    }
}

TEST(push_gone)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    CHECK_EQ(pipos_ctl_push_gone(&p, 1000, o), 0);
    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_gone(&p, 9000, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_RELEASE);
    CHECK_EQ(o[0].time_ms, 9000);
    CHECK_EQ(pipos_ctl_push_poll(&p, 9600, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 9700, 600, o), 0);
    check_click(&p, 10000, 10100, 600);
}

TEST(push_gone_after_long)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_poll(&p, 1600, 600, o), 1);
    CHECK_EQ(pipos_ctl_push_gone(&p, 2000, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_RELEASE);
}

TEST(push_gone_across_image)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    pipos_ctl_push_image(&p);
    CHECK_EQ(pipos_ctl_push_gone(&p, 2000, o), 0);
    check_click(&p, 3000, 3100, 600);
}

/* A press the kernel never got: a press stamped when found, then as any press. */
TEST(push_found)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    CHECK_EQ(pipos_ctl_push_found(&p, 1000, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_PRESS);
    CHECK_EQ(o[0].time_ms, 1000);
    CHECK_EQ(pipos_ctl_push_poll(&p, 1599, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_poll(&p, 1600, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 2000, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_RELEASE);
    CHECK_EQ(pipos_ctl_push_found(&p, 3000, o), 1);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 3100, 600, o), 2);
    CHECK_EQ(o[1].value, PIP_EV_CLICK);
}

/* A push already down, as a synthetic hold or a dead push, is left alone. */
TEST(push_found_when_down)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_hold(&p, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_found(&p, 1200, o), 0);
    CHECK(p.key_hold);
    CHECK_EQ(p.press_ms, 1000);
    pipos_ctl_push_image(&p);
    CHECK_EQ(pipos_ctl_push_found(&p, 1300, o), 0);
    CHECK(p.dead);
}

/* A press found at an image edge belongs to the image before. */
TEST(push_found_across_image)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_found(&p, 1000, o);
    pipos_ctl_push_image(&p);
    CHECK_EQ(pipos_ctl_push_found(&p, 1100, o), 0);
    CHECK_EQ(pipos_ctl_push_poll(&p, 9000, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_RELEASE, 9100, 600, o), 0);
    check_click(&p, 10000, 10100, 600);
}

TEST(push_repeat_and_second_press)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1000, 600, o);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_REPEAT, 1200, 600, o), 0);
    CHECK_EQ(pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 1500, 600, o), 0);
    CHECK_EQ(p.press_ms, 1000);
    CHECK_EQ(pipos_ctl_push_poll(&p, 1600, 600, o), 1);
    CHECK_EQ(o[0].time_ms, 1600);
}

TEST(push_clock_wrap)
{
    pipos_ctl_push_t p = push();
    pipos_ctl_ev_t o[N];

    pipos_ctl_push_key(&p, INPUT_SRC_GPIO, INPUT_PRESS, 0xFFFFFF00u, 600, o);
    CHECK_EQ(pipos_ctl_push_poll(&p, 0x00000200u, 600, o), 1);
    CHECK_EQ(o[0].value, PIP_EV_LONG);
    CHECK_EQ(o[0].time_ms, 0x00000200u);
}

TEST(push_release_before_press)
{
    pipos_ctl_push_t p = push();

    check_click(&p, 5000, 4000, 600);
}

TEST(screen_table)
{
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_ON, PIPOS_CTL_BY_LIGHT), PIP_SCREEN_LIGHT);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_ON, PIPOS_CTL_BY_POWER_CLICK), PIP_SCREEN_OFF);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_ON, PIPOS_CTL_BY_POWER_OFF), PIP_SCREEN_OFF);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_ON, PIPOS_CTL_BY_POWER_ON), PIP_SCREEN_ON);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_LIGHT, PIPOS_CTL_BY_LIGHT), PIP_SCREEN_ON);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_LIGHT, PIPOS_CTL_BY_POWER_CLICK), PIP_SCREEN_OFF);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_LIGHT, PIPOS_CTL_BY_POWER_OFF), PIP_SCREEN_OFF);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_LIGHT, PIPOS_CTL_BY_POWER_ON), PIP_SCREEN_ON);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_OFF, PIPOS_CTL_BY_LIGHT), PIP_SCREEN_LIGHT);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_OFF, PIPOS_CTL_BY_POWER_CLICK), PIP_SCREEN_ON);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_OFF, PIPOS_CTL_BY_POWER_OFF), PIP_SCREEN_OFF);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_OFF, PIPOS_CTL_BY_POWER_ON), PIP_SCREEN_ON);
    CHECK_EQ(pipos_ctl_screen_next(3, PIPOS_CTL_BY_LIGHT), 3);
    CHECK_EQ(pipos_ctl_screen_next(PIP_SCREEN_ON, 4), PIP_SCREEN_ON);
}

TEST(screen_event)
{
    CHECK_EQ(pipos_ctl_screen_event(PIPOS_CTL_BY_LIGHT), 1);
    CHECK_EQ(pipos_ctl_screen_event(PIPOS_CTL_BY_POWER_CLICK), 1);
    CHECK_EQ(pipos_ctl_screen_event(PIPOS_CTL_BY_POWER_OFF), 0);
    CHECK_EQ(pipos_ctl_screen_event(PIPOS_CTL_BY_POWER_ON), 0);
    CHECK_EQ(pipos_ctl_screen_event(4), 0);
}

TEST(light_key)
{
    CHECK_EQ(pipos_ctl_light_key(INPUT_PRESS), 1);
    CHECK_EQ(pipos_ctl_light_key(INPUT_RELEASE), 0);
    CHECK_EQ(pipos_ctl_light_key(INPUT_REPEAT), 0);
    CHECK_EQ(pipos_ctl_light_key(INPUT_LOST), 0);
}

static pipos_ctl_power_t power(void)
{
    pipos_ctl_power_t p;

    pipos_ctl_power_init(&p);
    return p;
}

TEST(power_click)
{
    pipos_ctl_power_t p = power();

    CHECK_EQ(pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_PRESS, 0, 3000),
             PIPOS_CTL_POWER_NONE);
    CHECK_EQ(pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_RELEASE, 2999, 3000),
             PIPOS_CTL_POWER_CLICK);
}

static void check_halt(uint32_t hold)
{
    pipos_ctl_power_t p = power();

    pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_PRESS, 0, hold);
    CHECK_EQ(pipos_ctl_power_poll(&p, hold - 1, hold), PIPOS_CTL_POWER_NONE);
    CHECK_EQ(pipos_ctl_power_poll(&p, hold, hold), PIPOS_CTL_POWER_HALT);
    CHECK_EQ(pipos_ctl_power_poll(&p, hold + 10, hold), PIPOS_CTL_POWER_NONE);
    CHECK_EQ(pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_RELEASE, hold + 20, hold),
             PIPOS_CTL_POWER_NONE);
}

TEST(power_halt)
{
    check_halt(3000);
}

TEST(power_hold_zero)
{
    pipos_ctl_power_t p = power();

    pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_PRESS, 0, 0);
    CHECK_EQ(pipos_ctl_power_poll(&p, 60000, 0), PIPOS_CTL_POWER_NONE);
    CHECK_EQ(pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_RELEASE, 60001, 0),
             PIPOS_CTL_POWER_CLICK);
}

TEST(power_release_taken_late)
{
    pipos_ctl_power_t p = power();

    pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_PRESS, 0, 3000);
    CHECK_EQ(pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_RELEASE, 3000, 3000),
             PIPOS_CTL_POWER_NONE);
}

TEST(power_lost)
{
    pipos_ctl_power_t p = power();

    pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_PRESS, 0, 3000);
    CHECK_EQ(pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_LOST, 100, 3000),
             PIPOS_CTL_POWER_NONE);
    CHECK_EQ(pipos_ctl_power_poll(&p, 90000, 3000), PIPOS_CTL_POWER_NONE);
}

TEST(power_hold_is_argument)
{
    check_halt(1000);
    check_halt(10000);
}

/* The wait after a halt by the button: press at 1000, hold 3000, restart 10000. */
#define W_PRESS     1000u
#define W_HOLD      3000u
#define W_RESTART   10000u

static unsigned wait_at(uint32_t now, int readable, int down)
{
    return pipos_ctl_power_wait(W_PRESS, now, W_HOLD, W_RESTART, readable, down);
}

TEST(power_wait_released_before_restart)
{
    CHECK_EQ(wait_at(W_PRESS + W_RESTART - 1, 1, 0), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(wait_at(W_PRESS + W_HOLD, 1, 0), PIPOS_CTL_WAIT_STOP);
}

TEST(power_wait_down_at_restart)
{
    CHECK_EQ(wait_at(W_PRESS + W_HOLD, 1, 1), PIPOS_CTL_WAIT_KEEP);
    CHECK_EQ(wait_at(W_PRESS + W_RESTART - 1, 1, 1), PIPOS_CTL_WAIT_KEEP);
    CHECK_EQ(wait_at(W_PRESS + W_RESTART, 1, 1), PIPOS_CTL_WAIT_RESTART);
    CHECK_EQ(wait_at(W_PRESS + W_RESTART + 5000, 1, 1), PIPOS_CTL_WAIT_RESTART);
}

TEST(power_wait_counts_from_the_press)
{
    /* The halt came at W_PRESS + W_HOLD; counted from there it would keep waiting. */
    CHECK_EQ(wait_at(W_RESTART + W_PRESS, 1, 1), PIPOS_CTL_WAIT_RESTART);
    CHECK_EQ(wait_at(W_RESTART + W_HOLD - 1, 1, 1), PIPOS_CTL_WAIT_RESTART);
}

TEST(power_wait_restart_off)
{
    CHECK_EQ(pipos_ctl_power_wait(0, W_HOLD, W_HOLD, 0, 1, 1), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(pipos_ctl_power_wait(0, 60000, W_HOLD, 0, 1, 1), PIPOS_CTL_WAIT_STOP);
}

TEST(power_wait_restart_not_above_hold)
{
    CHECK_EQ(pipos_ctl_power_wait(0, W_HOLD, W_HOLD, W_HOLD, 1, 1), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(pipos_ctl_power_wait(0, W_HOLD, W_HOLD, W_HOLD - 1, 1, 1), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(pipos_ctl_power_wait(0, W_HOLD, W_HOLD, W_HOLD + 1, 1, 1), PIPOS_CTL_WAIT_KEEP);
}

TEST(power_wait_expander_lost)
{
    CHECK_EQ(wait_at(W_PRESS + W_HOLD, 0, 1), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(wait_at(W_PRESS + W_RESTART - 1, 0, 1), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(wait_at(W_PRESS + W_RESTART, 0, 1), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(wait_at(W_PRESS + W_RESTART + 1, 0, 0), PIPOS_CTL_WAIT_STOP);
}

TEST(power_wait_time_wraps)
{
    uint32_t press = 0xFFFFFFFFu - 2000u;

    CHECK_EQ(pipos_ctl_power_wait(press, press + W_HOLD, W_HOLD, W_RESTART, 1, 1),
             PIPOS_CTL_WAIT_KEEP);
    CHECK_EQ(pipos_ctl_power_wait(press, press + W_RESTART - 1, W_HOLD, W_RESTART, 1, 1),
             PIPOS_CTL_WAIT_KEEP);
    CHECK_EQ(pipos_ctl_power_wait(press, press + W_RESTART, W_HOLD, W_RESTART, 1, 1),
             PIPOS_CTL_WAIT_RESTART);
}

/*
 * A fake input source for pipos_ctl_power_wait_pass(). A release that
 * waits in the sources lands in the library's state only at the poll.
 */
typedef struct {
    int down;
    int release_waits;
    uint32_t now;
    char log[8];
    unsigned n;
} fake_src_t;

static void fake_poll(void *ctx)
{
    fake_src_t *f = ctx;

    f->log[f->n++] = 'p';
    if (f->release_waits) {
        f->release_waits = 0;
        f->down = 0;
    }
}

static int fake_down(void *ctx)
{
    fake_src_t *f = ctx;

    f->log[f->n++] = 'd';
    return f->down;
}

static int fake_readable(void *ctx)
{
    (void)ctx;
    return 1;
}

static uint32_t fake_now(void *ctx)
{
    return ((fake_src_t *)ctx)->now;
}

static unsigned pass_at(fake_src_t *f, int key_hold)
{
    pipos_ctl_wait_src_t src = { fake_poll, fake_down, fake_readable, fake_now, f };

    f->n = 0;
    return pipos_ctl_power_wait_pass(&src, W_PRESS, W_HOLD, W_RESTART, key_hold);
}

TEST(power_wait_pass_polls_before_it_decides)
{
    fake_src_t f = { 1, 1, W_PRESS + W_RESTART, { 0 }, 0 };

    /* Released while the halt screen was drawn: the release still waits. */
    CHECK_EQ(pass_at(&f, 0), PIPOS_CTL_WAIT_STOP);
    CHECK_EQ(f.log[0], 'p');
    CHECK_EQ(f.log[1], 'd');
}

TEST(power_wait_pass_still_down)
{
    fake_src_t f = { 1, 0, W_PRESS + W_RESTART - 1, { 0 }, 0 };

    CHECK_EQ(pass_at(&f, 0), PIPOS_CTL_WAIT_KEEP);
    f.now = W_PRESS + W_RESTART;
    CHECK_EQ(pass_at(&f, 0), PIPOS_CTL_WAIT_RESTART);
}

TEST(power_wait_pass_key_hold)
{
    fake_src_t f = { 0, 0, W_PRESS + W_RESTART, { 0 }, 0 };

    /* A development key's hold never ends: the library's state does not count. */
    CHECK_EQ(pass_at(&f, 1), PIPOS_CTL_WAIT_RESTART);
    CHECK_EQ(f.log[0], 'p');
}

TEST(power_wait_hold_zero)
{
    pipos_ctl_power_t p = power();

    /* A hold time of 0 never halts, with a restart time or not, so no wait starts. */
    pipos_ctl_power_key(&p, INPUT_SRC_GPIOX, INPUT_PRESS, 0, 0);
    CHECK_EQ(pipos_ctl_power_tick(&p, 1, 60000, 0), PIPOS_CTL_POWER_NONE);
    CHECK_EQ(pipos_ctl_power_wait(0, 60000, 0, W_RESTART, 1, 1), PIPOS_CTL_WAIT_STOP);
}

/*
 * The power button as one table, in the style of push_table. The press of
 * a state is at T0, an input comes at T0 + 100, and the hold time is 1000.
 * The library shows the button down in PS_DOWN and PS_FOUND. A press from
 * a library source belongs to the expander, the owner source. The other
 * source is the script port. PS_HELD is the development key for a hold.
 */
#define P_HOLD      1000u
#define P_T1        (T0 + 100u)
#define P_OWN       INPUT_SRC_GPIOX
#define P_OTHER     INPUT_SRC_SCRIPT

enum { PS_UP, PS_DOWN, PS_HELD, PS_FOUND, PS_COUNT };
enum { PI_PRESS_OWN, PI_PRESS_OTHER, PI_RELEASE_OWN, PI_RELEASE_OTHER, PI_LOST_OWN,
       PI_LOST_OTHER, PI_TAP, PI_HOLD, PI_TIME, PI_TIME_UP, PI_REPAIR_UP, PI_REPAIR_DOWN,
       PI_RELEASE_LATE, PI_COUNT };

static const int power_lib_down[PS_COUNT] = { 0, 1, 0, 1 };

static pipos_ctl_power_t make_power(int s, uint32_t hold)
{
    pipos_ctl_power_t p = power();

    if (s == PS_DOWN) {
        pipos_ctl_power_key(&p, P_OWN, INPUT_PRESS, T0, hold);
    } else if (s == PS_HELD) {
        pipos_ctl_power_hold(&p, T0, hold);
    } else if (s == PS_FOUND) {
        pipos_ctl_power_repair(&p, 1, T0);
    }
    return p;
}

/* Feeds one input. Returns what the kernel acts on: none, a click or a halt. */
static unsigned feed_power(pipos_ctl_power_t *p, int s, int in, uint32_t hold)
{
    switch (in) {
    case PI_PRESS_OWN:
        return pipos_ctl_power_key(p, P_OWN, INPUT_PRESS, P_T1, hold);
    case PI_PRESS_OTHER:
        return pipos_ctl_power_key(p, P_OTHER, INPUT_PRESS, P_T1, hold);
    case PI_RELEASE_OWN:
        return pipos_ctl_power_key(p, P_OWN, INPUT_RELEASE, P_T1, hold);
    case PI_RELEASE_OTHER:
        return pipos_ctl_power_key(p, P_OTHER, INPUT_RELEASE, P_T1, hold);
    case PI_LOST_OWN:
        return pipos_ctl_power_key(p, P_OWN, INPUT_LOST, P_T1, hold);
    case PI_LOST_OTHER:
        return pipos_ctl_power_key(p, P_OTHER, INPUT_LOST, P_T1, hold);
    case PI_TAP:
        return pipos_ctl_power_tap(p, P_T1);
    case PI_HOLD:
        return pipos_ctl_power_hold(p, P_T1, hold);
    case PI_TIME:
        return pipos_ctl_power_tick(p, power_lib_down[s], T0 + P_HOLD, hold);
    case PI_TIME_UP:
        return pipos_ctl_power_tick(p, 0, T0 + P_HOLD, hold);
    case PI_REPAIR_UP:
        pipos_ctl_power_repair(p, 0, P_T1);
        return PIPOS_CTL_POWER_NONE;
    case PI_REPAIR_DOWN:
        pipos_ctl_power_repair(p, 1, P_T1);
        return PIPOS_CTL_POWER_NONE;
    default:
        return pipos_ctl_power_key(p, P_OWN, INPUT_RELEASE, T0 + P_HOLD, hold);
    }
}

#define P_NONE  PIPOS_CTL_POWER_NONE
#define P_CLICK PIPOS_CTL_POWER_CLICK
#define P_HALT  PIPOS_CTL_POWER_HALT

/* The state after, as down, key_hold and the owner while down. */
#define PW_UP           { 0, 0, 0 }
#define PW_DOWN_BY(o)   { 1, 0, o }
#define PW_DOWN         PW_DOWN_BY(P_OWN)
#define PW_HELD         { 1, 1, PIPOS_CTL_OWNER_HOLD }
#define PW_FOUND        { 1, 0, PIPOS_CTL_OWNER_FOUND }

typedef struct power_cell {
    unsigned result;
    uint8_t next[3];
} power_cell_t;

static const power_cell_t power_table[PS_COUNT][PI_COUNT] = {
    [PS_UP] = {
        [PI_PRESS_OWN] = { P_NONE, PW_DOWN },
        [PI_PRESS_OTHER] = { P_NONE, PW_DOWN_BY(P_OTHER) },
        [PI_RELEASE_OWN] = { P_NONE, PW_UP },
        [PI_RELEASE_OTHER] = { P_NONE, PW_UP },
        [PI_LOST_OWN] = { P_NONE, PW_UP },
        [PI_LOST_OTHER] = { P_NONE, PW_UP },
        [PI_TAP] = { P_CLICK, PW_UP },
        [PI_HOLD] = { P_NONE, PW_HELD },
        [PI_TIME] = { P_NONE, PW_UP },
        [PI_TIME_UP] = { P_NONE, PW_UP },
        [PI_REPAIR_UP] = { P_NONE, PW_UP },
        [PI_REPAIR_DOWN] = { P_NONE, PW_FOUND },
        [PI_RELEASE_LATE] = { P_NONE, PW_UP },
    },
    [PS_DOWN] = {
        [PI_PRESS_OWN] = { P_NONE, PW_DOWN },
        [PI_PRESS_OTHER] = { P_NONE, PW_DOWN },
        [PI_RELEASE_OWN] = { P_CLICK, PW_UP },
        [PI_RELEASE_OTHER] = { P_NONE, PW_DOWN },
        [PI_LOST_OWN] = { P_NONE, PW_UP },
        [PI_LOST_OTHER] = { P_NONE, PW_DOWN },
        [PI_TAP] = { P_NONE, PW_DOWN },
        [PI_HOLD] = { P_NONE, PW_DOWN },
        [PI_TIME] = { P_HALT, PW_UP },
        [PI_TIME_UP] = { P_NONE, PW_DOWN },
        [PI_REPAIR_UP] = { P_NONE, PW_UP },
        [PI_REPAIR_DOWN] = { P_NONE, PW_DOWN },
        [PI_RELEASE_LATE] = { P_NONE, PW_UP },
    },
    [PS_HELD] = {
        [PI_PRESS_OWN] = { P_NONE, PW_HELD },
        [PI_PRESS_OTHER] = { P_NONE, PW_HELD },
        [PI_RELEASE_OWN] = { P_NONE, PW_HELD },
        [PI_RELEASE_OTHER] = { P_NONE, PW_HELD },
        [PI_LOST_OWN] = { P_NONE, PW_HELD },
        [PI_LOST_OTHER] = { P_NONE, PW_HELD },
        [PI_TAP] = { P_NONE, PW_HELD },
        [PI_HOLD] = { P_NONE, PW_HELD },
        [PI_TIME] = { P_HALT, PW_UP },
        [PI_TIME_UP] = { P_HALT, PW_UP },
        [PI_REPAIR_UP] = { P_NONE, PW_HELD },
        [PI_REPAIR_DOWN] = { P_NONE, PW_HELD },
        [PI_RELEASE_LATE] = { P_NONE, PW_HELD },
    },
    [PS_FOUND] = {
        [PI_PRESS_OWN] = { P_NONE, PW_FOUND },
        [PI_PRESS_OTHER] = { P_NONE, PW_FOUND },
        [PI_RELEASE_OWN] = { P_CLICK, PW_UP },
        [PI_RELEASE_OTHER] = { P_CLICK, PW_UP },
        [PI_LOST_OWN] = { P_NONE, PW_UP },
        [PI_LOST_OTHER] = { P_NONE, PW_UP },
        [PI_TAP] = { P_NONE, PW_FOUND },
        [PI_HOLD] = { P_NONE, PW_FOUND },
        [PI_TIME] = { P_HALT, PW_UP },
        [PI_TIME_UP] = { P_NONE, PW_FOUND },
        [PI_REPAIR_UP] = { P_NONE, PW_UP },
        [PI_REPAIR_DOWN] = { P_NONE, PW_FOUND },
        [PI_RELEASE_LATE] = { P_NONE, PW_UP },
    },
};

/* Checks one cell. The cell number leads each value, so a failure names its cell. */
static void check_power_cell(unsigned table, int s, int in, const power_cell_t *c, uint32_t hold)
{
    pipos_ctl_power_t p = make_power(s, hold);
    unsigned got = feed_power(&p, s, in, hold);
    unsigned id = (table * 1000u + (unsigned)(s * 100 + in)) * 10000u;
    unsigned st = p.down * 10u + (p.down ? p.key_hold : 0);
    unsigned want = c->next[0] * 10u + c->next[1];

    CHECK_EQ(id + got, id + c->result);
    CHECK_EQ(id + st, id + want);
    CHECK_EQ(id + (p.down ? p.owner : 0u), id + c->next[2]);
}

TEST(power_table)
{
    int s;
    int in;

    for (s = 0; s < PS_COUNT; s++) {
        for (in = 0; in < PI_COUNT; in++) {
            check_power_cell(1, s, in, &power_table[s][in], P_HOLD);
        }
    }
}

/* A hold time of 0: the time never halts, and the hold key is a click at once. */
static const power_cell_t power_zero_table[PS_COUNT][PI_COUNT] = {
    [PS_UP] = {
        [PI_TIME] = { P_NONE, PW_UP },
        [PI_TIME_UP] = { P_NONE, PW_UP },
        [PI_HOLD] = { P_CLICK, PW_UP },
        [PI_RELEASE_LATE] = { P_NONE, PW_UP },
    },
    [PS_DOWN] = {
        [PI_TIME] = { P_NONE, PW_DOWN },
        [PI_TIME_UP] = { P_NONE, PW_DOWN },
        [PI_HOLD] = { P_NONE, PW_DOWN },
        [PI_RELEASE_LATE] = { P_CLICK, PW_UP },
    },
    [PS_FOUND] = {
        [PI_TIME] = { P_NONE, PW_FOUND },
        [PI_TIME_UP] = { P_NONE, PW_FOUND },
        [PI_HOLD] = { P_NONE, PW_FOUND },
        [PI_RELEASE_LATE] = { P_CLICK, PW_UP },
    },
};

TEST(power_zero_table)
{
    static const int states[] = { PS_UP, PS_DOWN, PS_FOUND };
    static const int inputs[] = { PI_TIME, PI_TIME_UP, PI_HOLD, PI_RELEASE_LATE };
    unsigned i;
    unsigned j;

    for (i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        for (j = 0; j < sizeof(inputs) / sizeof(inputs[0]); j++) {
            int s = states[i];
            int in = inputs[j];

            check_power_cell(2, s, in, &power_zero_table[s][in], 0);
        }
    }
}

TEST(wheel_net)
{
    int32_t seen = 10;

    CHECK_EQ(pipos_ctl_wheel_net(&seen, 13), 3);
    CHECK_EQ(pipos_ctl_wheel_net(&seen, 13), 0);
    seen = INT32_MAX;
    CHECK_EQ(pipos_ctl_wheel_net(&seen, INT32_MIN), 1);
    CHECK_EQ(seen == INT32_MIN, 1);
}

TEST(wheel_look_waits_for_the_queue)
{
    int32_t seen = 10;

    /* Events wait: no look, and the turn stays in the total. */
    CHECK_EQ(pipos_ctl_wheel_look(&seen, 13, 1), 0);
    CHECK_EQ(seen, 10);
    CHECK_EQ(pipos_ctl_wheel_look(&seen, 12, 32), 0);
    CHECK_EQ(seen, 10);
    /* The queue is empty: one net step for both turns. */
    CHECK_EQ(pipos_ctl_wheel_look(&seen, 12, 0), 2);
    CHECK_EQ(seen, 12);
    CHECK_EQ(pipos_ctl_wheel_look(&seen, 12, 0), 0);
}

TEST(volume_master)
{
    unsigned m = 50;

    CHECK_EQ(pipos_ctl_volume_turn(&m, 1, 5), 1);
    CHECK_EQ(m, 55);
    m = 98;
    CHECK_EQ(pipos_ctl_volume_turn(&m, 1, 5), 1);
    CHECK_EQ(m, 100);
    CHECK_EQ(pipos_ctl_volume_turn(&m, -1, 5), 1);
    CHECK_EQ(m, 95);
    CHECK_EQ(pipos_ctl_volume_turn(&m, 0, 5), 0);
    CHECK_EQ(m, 95);
}

TEST(volume_at_limit)
{
    unsigned m = 100;

    CHECK_EQ(pipos_ctl_volume_turn(&m, 3, 5), 1);
    CHECK_EQ(m, 100);
    m = 0;
    CHECK_EQ(pipos_ctl_volume_turn(&m, -1, 5), 1);
    CHECK_EQ(m, 0);
}

TEST(volume_large_counts)
{
    unsigned m = 50;

    CHECK_EQ(pipos_ctl_volume_turn(&m, INT32_MAX, 25), 1);
    CHECK_EQ(m, 100);
    CHECK_EQ(pipos_ctl_volume_turn(&m, INT32_MIN, 25), 1);
    CHECK_EQ(m, 0);
}

TEST(mode_position)
{
    int kept = PIPOS_CTL_MODE_NONE;

    CHECK_EQ(pipos_ctl_mode_take(&kept, 3), 1);
    CHECK_EQ(kept, 3);
    CHECK_EQ(pipos_ctl_mode_take(&kept, 3), 0);
    CHECK_EQ(pipos_ctl_mode_take(&kept, 5), 0);
    CHECK_EQ(pipos_ctl_mode_take(&kept, -1), 0);
    CHECK_EQ(kept, 3);
    CHECK_EQ(pipos_ctl_mode_take(&kept, 0), 1);
    CHECK_EQ(kept, 0);
}

TEST(switch_seen)
{
    int seen = INPUT_SWITCH_NONE;
    int kept = PIPOS_CTL_MODE_NONE;

    /* No position yet from the library: nothing new. */
    CHECK_EQ(pipos_ctl_switch_seen(&seen, INPUT_SWITCH_NONE), 0);
    CHECK_EQ(seen, INPUT_SWITCH_NONE);
    CHECK_EQ(pipos_ctl_switch_seen(&seen, 2), 1);
    CHECK_EQ(seen, 2);
    CHECK_EQ(pipos_ctl_switch_seen(&seen, 2), 0);
    CHECK_EQ(seen, 2);

    /* A library position taken this way changes the kept mode. */
    CHECK_EQ(pipos_ctl_mode_take(&kept, seen), 1);
    CHECK_EQ(kept, 2);
    /* A position above 4 is new to the library but changes no mode. */
    CHECK_EQ(pipos_ctl_switch_seen(&seen, 7), 1);
    CHECK_EQ(seen, 7);
    CHECK_EQ(pipos_ctl_mode_take(&kept, seen), 0);
    CHECK_EQ(kept, 2);
}

TEST(mode_timer)
{
    pipos_ctl_mode_timer_t t;

    pipos_ctl_mode_timer_reset(&t);
    pipos_ctl_mode_timer_changed(&t, 0, 5000);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 90000), 0);
    pipos_ctl_mode_timer_changed(&t, 1, 5000);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 5999), 0);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 6000), 1);
}

TEST(mode_timer_second_change)
{
    pipos_ctl_mode_timer_t t;

    pipos_ctl_mode_timer_reset(&t);
    pipos_ctl_mode_timer_changed(&t, 1, 5000);
    pipos_ctl_mode_timer_changed(&t, 1, 5500);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 6000), 1);
}

TEST(mode_timer_reset)
{
    pipos_ctl_mode_timer_t t;

    pipos_ctl_mode_timer_reset(&t);
    pipos_ctl_mode_timer_changed(&t, 1, 5000);
    pipos_ctl_mode_timer_reset(&t);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 5000), 0);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 6000), 0);
    CHECK_EQ(pipos_ctl_mode_timer_due(&t, 90000), 0);
}

/*
 * The mode timer as one table, in the style of push_table. A state is idle
 * or armed at T0. Each cell holds armed and start after the input, and the
 * answer of due: at the input's time for a look at the time, else much later.
 */
#define MT_T0   5000u
#define MT_LATE (MT_T0 + 90000u)

enum { MT_IDLE, MT_ARMED, MT_S_COUNT };
enum { MT_POS_NO_TAPE, MT_POS_TAPE, MT_TIME_999, MT_TIME_1000, MT_RESET, MT_I_COUNT };

typedef struct mt_cell {
    uint8_t armed;
    uint32_t start_ms;
    uint8_t due;
} mt_cell_t;

static const mt_cell_t mode_timer_cells[MT_S_COUNT][MT_I_COUNT] = {
    [MT_IDLE] = {
        [MT_POS_NO_TAPE] = { 0, 0, 0 },
        [MT_POS_TAPE] = { 1, MT_T0 + 500, 1 },
        [MT_TIME_999] = { 0, 0, 0 },
        [MT_TIME_1000] = { 0, 0, 0 },
        [MT_RESET] = { 0, 0, 0 },
    },
    [MT_ARMED] = {
        [MT_POS_NO_TAPE] = { 1, MT_T0, 1 },
        [MT_POS_TAPE] = { 1, MT_T0, 1 },
        [MT_TIME_999] = { 1, MT_T0, 0 },
        [MT_TIME_1000] = { 1, MT_T0, 1 },
        [MT_RESET] = { 0, 0, 0 },
    },
};

TEST(mode_timer_table)
{
    int s;
    int in;

    for (s = 0; s < MT_S_COUNT; s++) {
        for (in = 0; in < MT_I_COUNT; in++) {
            const mt_cell_t *c = &mode_timer_cells[s][in];
            pipos_ctl_mode_timer_t t;
            uint32_t look = MT_LATE;
            /* The cell number leads each value, so a failure names its cell. */
            unsigned id = (unsigned)(s * 100 + in) * 1000000u;

            pipos_ctl_mode_timer_reset(&t);
            if (s == MT_ARMED) {
                pipos_ctl_mode_timer_changed(&t, 1, MT_T0);
            }
            switch (in) {
            case MT_POS_NO_TAPE:
                pipos_ctl_mode_timer_changed(&t, 0, MT_T0 + 500);
                break;
            case MT_POS_TAPE:
                pipos_ctl_mode_timer_changed(&t, 1, MT_T0 + 500);
                break;
            case MT_TIME_999:
                look = MT_T0 + 999;
                break;
            case MT_TIME_1000:
                look = MT_T0 + 1000;
                break;
            default:
                pipos_ctl_mode_timer_reset(&t);
                /* Not due at any later time. */
                CHECK_EQ(id + (unsigned)pipos_ctl_mode_timer_due(&t, MT_T0 + 1000), id);
                break;
            }
            CHECK_EQ(id + t.armed, id + c->armed);
            CHECK_EQ(id + (t.armed ? t.start_ms - MT_T0 + 1u : 0u),
                     id + (c->armed ? c->start_ms - MT_T0 + 1u : 0u));
            CHECK_EQ(id + (unsigned)pipos_ctl_mode_timer_due(&t, look), id + c->due);
        }
    }
}

static int alias(uint8_t source, uint8_t type, uint16_t code, int32_t value,
                 pipos_ctl_alias_t *out)
{
    input_event_t ev = { .type = type, .source = source, .code = code, .value = value };

    out->type = 0xEE;
    out->gesture = 0xEE;
    out->code = 0xEEEE;
    out->value = 77;
    return pipos_ctl_alias(&ev, out);
}

static void check_act(uint8_t source, uint8_t type, uint16_t code, int32_t value,
                      uint8_t want_type, uint8_t want_gesture, uint16_t want_code,
                      int32_t want_value)
{
    pipos_ctl_alias_t a;

    CHECK_EQ(alias(source, type, code, value, &a), PIPOS_CTL_ALIAS_ACT);
    CHECK_EQ(a.type, want_type);
    CHECK_EQ(a.gesture, want_gesture);
    CHECK_EQ(a.code, want_code);
    CHECK_EQ((int64_t)a.value, (int64_t)want_value);
}

static const uint16_t dev_keys[] = {
    INPUT_KEY_UP, INPUT_KEY_DOWN, INPUT_KEY_LEFT, INPUT_KEY_RIGHT, INPUT_KEY_SELECT,
    INPUT_KEY_BACK,
};

static void check_dev_keys(uint8_t s)
{
    pipos_ctl_alias_t a;
    unsigned i;
    unsigned c;

    check_act(s, INPUT_EV_KEY, INPUT_KEY_UP, INPUT_PRESS, INPUT_EV_DIAL, 0, PIP_DIAL_LIST, -1);
    check_act(s, INPUT_EV_KEY, INPUT_KEY_DOWN, INPUT_PRESS, INPUT_EV_DIAL, 0, PIP_DIAL_LIST, 1);
    check_act(s, INPUT_EV_KEY, INPUT_KEY_LEFT, INPUT_PRESS, INPUT_EV_DIAL, 0, PIP_DIAL_SUB, -1);
    check_act(s, INPUT_EV_KEY, INPUT_KEY_RIGHT, INPUT_PRESS, INPUT_EV_DIAL, 0, PIP_DIAL_SUB, 1);
    check_act(s, INPUT_EV_KEY, INPUT_KEY_SELECT, INPUT_PRESS, INPUT_EV_KEY, PIPOS_CTL_TAP,
              INPUT_KEY_DIAL_PUSH, 0);
    check_act(s, INPUT_EV_KEY, INPUT_KEY_BACK, INPUT_PRESS, INPUT_EV_KEY, PIPOS_CTL_HOLD,
              INPUT_KEY_DIAL_PUSH, 0);
    for (i = 0; i < sizeof(dev_keys) / sizeof(dev_keys[0]); i++) {
        CHECK_EQ(alias(s, INPUT_EV_KEY, dev_keys[i], INPUT_RELEASE, &a), PIPOS_CTL_ALIAS_DROP);
        CHECK_EQ(a.value, 77);
        CHECK_EQ(alias(s, INPUT_EV_KEY, dev_keys[i], INPUT_REPEAT, &a), PIPOS_CTL_ALIAS_DROP);
        CHECK_EQ(alias(s, INPUT_EV_KEY, dev_keys[i], INPUT_LOST, &a), PIPOS_CTL_ALIAS_DROP);
    }
    for (c = '1'; c <= '5'; c++) {
        check_act(s, INPUT_EV_CHAR, (uint16_t)c, 0, INPUT_EV_SWITCH, 0, 0, (int32_t)(c - '1'));
    }
    check_act(s, INPUT_EV_CHAR, '[', 0, INPUT_EV_DIAL, 0, PIP_DIAL_TUNE, -1);
    check_act(s, INPUT_EV_CHAR, ']', 0, INPUT_EV_DIAL, 0, PIP_DIAL_TUNE, 1);
    check_act(s, INPUT_EV_CHAR, '-', 0, INPUT_EV_DIAL, 0, PIPOS_CTL_DIAL_VOLUME, -1);
    check_act(s, INPUT_EV_CHAR, '=', 0, INPUT_EV_DIAL, 0, PIPOS_CTL_DIAL_VOLUME, 1);
    check_act(s, INPUT_EV_CHAR, 'l', 0, INPUT_EV_KEY, PIPOS_CTL_TAP, INPUT_KEY_LIGHT, 0);
    check_act(s, INPUT_EV_CHAR, 'p', 0, INPUT_EV_KEY, PIPOS_CTL_TAP, INPUT_KEY_POWER, 0);
    check_act(s, INPUT_EV_CHAR, 'P', 0, INPUT_EV_KEY, PIPOS_CTL_HOLD, INPUT_KEY_POWER, 0);
    /* Every other event is itself. */
    CHECK_EQ(alias(s, INPUT_EV_KEY, INPUT_KEY_F1, INPUT_PRESS, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_KEY, INPUT_KEY_F4, INPUT_PRESS, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_KEY, INPUT_KEY_DIAL_PUSH, INPUT_PRESS, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_KEY, INPUT_KEY_LIGHT, INPUT_PRESS, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_KEY, INPUT_KEY_POWER, INPUT_RELEASE, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_DIAL, 0, 1, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_SWITCH, 0, 2, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(s, INPUT_EV_CHAR, 'x', 0, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(a.value, 77);
}

TEST(alias_dev_keys)
{
    check_dev_keys(INPUT_SRC_SERIAL);
    check_dev_keys(INPUT_SRC_SCRIPT);
}

TEST(alias_other_sources_pass)
{
    static const uint8_t srcs[] = { INPUT_SRC_GPIO, INPUT_SRC_GPIOX };
    pipos_ctl_alias_t a;
    unsigned i;
    unsigned k;

    for (i = 0; i < 2; i++) {
        for (k = 0; k < sizeof(dev_keys) / sizeof(dev_keys[0]); k++) {
            CHECK_EQ(alias(srcs[i], INPUT_EV_KEY, dev_keys[k], INPUT_PRESS, &a),
                     PIPOS_CTL_ALIAS_PASS);
            CHECK_EQ(alias(srcs[i], INPUT_EV_KEY, dev_keys[k], INPUT_RELEASE, &a),
                     PIPOS_CTL_ALIAS_PASS);
        }
        CHECK_EQ(alias(srcs[i], INPUT_EV_CHAR, '1', 0, &a), PIPOS_CTL_ALIAS_PASS);
        CHECK_EQ(alias(srcs[i], INPUT_EV_CHAR, 'P', 0, &a), PIPOS_CTL_ALIAS_PASS);
        CHECK_EQ(alias(srcs[i], INPUT_EV_CHAR, '=', 0, &a), PIPOS_CTL_ALIAS_PASS);
        CHECK_EQ(a.value, 77);
    }
}

TEST(alias_chars_outside_pass)
{
    pipos_ctl_alias_t a;

    CHECK_EQ(alias(INPUT_SRC_SERIAL, INPUT_EV_CHAR, '0', 0, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(INPUT_SRC_SERIAL, INPUT_EV_CHAR, '6', 0, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(INPUT_SRC_SCRIPT, INPUT_EV_CHAR, '0', 0, &a), PIPOS_CTL_ALIAS_PASS);
    CHECK_EQ(alias(INPUT_SRC_SCRIPT, INPUT_EV_CHAR, '6', 0, &a), PIPOS_CTL_ALIAS_PASS);
}

TEST(dial_passes)
{
    static const int32_t moved[] = { 1, -1, 5 };
    static const int32_t any[] = { 0, 1, -1, 5 };
    static const unsigned others[] = { 3, 4, 0xFFFF };
    unsigned code;
    unsigned i;

    for (code = 0; code < PIP_DIAL_COUNT; code++) {
        for (i = 0; i < sizeof(moved) / sizeof(moved[0]); i++) {
            CHECK_EQ(pipos_ctl_dial_passes(code, moved[i]), 1);
        }
        CHECK_EQ(pipos_ctl_dial_passes(code, 0), 0);
    }
    for (code = 0; code < sizeof(others) / sizeof(others[0]); code++) {
        for (i = 0; i < sizeof(any) / sizeof(any[0]); i++) {
            CHECK_EQ(pipos_ctl_dial_passes(others[code], any[i]), 0);
        }
    }
}

TEST(guard_wait)
{
    CHECK_EQ(pipos_ctl_guard_wait(INPUT_GPIO_CHECKING, 0, 200), 1);
    CHECK_EQ(pipos_ctl_guard_wait(INPUT_GPIO_CHECKING, 199, 200), 1);
    CHECK_EQ(pipos_ctl_guard_wait(INPUT_GPIO_CHECKING, 200, 200), 0);
    CHECK_EQ(pipos_ctl_guard_wait(INPUT_GPIO_ACTIVE, 0, 200), 0);
    CHECK_EQ(pipos_ctl_guard_wait(INPUT_GPIO_OFF, 0, 200), 0);
    CHECK_EQ(pipos_ctl_guard_wait(INPUT_GPIO_DISABLED_STUCK, 0, 200), 0);
}
