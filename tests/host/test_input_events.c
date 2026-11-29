#include <stdint.h>
#include <string.h>

#include "input_events.h"
#include "rc_test.h"

static input_event_t key(unsigned code, int32_t value, unsigned source)
{
    input_event_t ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = INPUT_EV_KEY;
    ev.code = (uint16_t)code;
    ev.value = value;
    ev.source = (uint8_t)source;
    return ev;
}

TEST(queue_push_keeps_the_fields)
{
    pipos_input_state_t s;
    pip_event_t out;

    pipos_input_state_init(&s);
    pipos_input_queue_push(&s, PIP_EV_DIAL, PIP_DIAL_SUB, -7, 10);
    pipos_input_queue_push(&s, PIP_EV_BUTTON, PIP_BTN_PUSH, PIP_EV_CLICK, 20);
    pipos_input_queue_push(&s, PIP_EV_MODE, 0, PIP_MODE_RADIO, 30);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.type, (uint32_t)PIP_EV_DIAL);
    CHECK_EQ(out.code, (uint32_t)PIP_DIAL_SUB);
    CHECK_EQ(out.value, -7);
    CHECK_EQ(out.time_ms, 10u);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.type, (uint32_t)PIP_EV_BUTTON);
    CHECK_EQ(out.code, (uint32_t)PIP_BTN_PUSH);
    CHECK_EQ(out.value, PIP_EV_CLICK);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.type, (uint32_t)PIP_EV_MODE);
    CHECK_EQ(out.value, PIP_MODE_RADIO);
    CHECK_EQ(out.time_ms, 30u);
    CHECK_EQ(pipos_input_pop(&s, &out), 0);
}

TEST(queue_push_masks_the_time)
{
    pipos_input_state_t s;
    pip_event_t out;

    pipos_input_state_init(&s);
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, 0x7fffffffu);
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, 0x80000001u);
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, 0xffffffffu);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 0x7fffffffu);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 1u);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 0x7fffffffu);
}

TEST(queue_overflow_drops_oldest)
{
    pipos_input_state_t s;
    pip_event_t out;
    int32_t i;

    pipos_input_state_init(&s);
    for (i = 1; i <= PIP_EVENT_QUEUE + 9; i++) {
        pipos_input_queue_push(&s, PIP_EV_DIAL, 0, i, (uint32_t)i * 10u);
    }
    CHECK_EQ(s.count, (uint32_t)PIP_EVENT_QUEUE);
    CHECK_EQ(s.dropped, 9u);
    for (i = 10; i <= PIP_EVENT_QUEUE + 9; i++) {
        CHECK_EQ(pipos_input_pop(&s, &out), 1);
        CHECK_EQ(out.value, i);
        CHECK_EQ(out.time_ms, (uint32_t)i * 10u);
    }
    CHECK_EQ(pipos_input_pop(&s, &out), 0);
}

TEST(flush)
{
    pipos_input_state_t s;
    pip_event_t out;

    pipos_input_state_init(&s);
    pipos_input_queue_push(&s, PIP_EV_BUTTON, PIP_BTN_PUSH, PIP_EV_PRESS, 0);
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 3, 0);
    pipos_input_queue_flush(&s);
    CHECK_EQ(pipos_input_pop(&s, &out), 0);
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, 7);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.value, 1);
}

TEST(dial_degrees)
{
    CHECK_EQ(pipos_input_dial_deg(0), 0u);
    CHECK_EQ(pipos_input_dial_deg(1), 15u);
    CHECK_EQ(pipos_input_dial_deg(-1), 345u);
    CHECK_EQ(pipos_input_dial_deg(23), 345u);
    CHECK_EQ(pipos_input_dial_deg(24), 0u);
    CHECK_EQ(pipos_input_dial_deg(-24), 0u);
    CHECK_EQ(pipos_input_dial_deg(-25), 345u);
    CHECK_EQ(pipos_input_dial_deg(1000002), 270u);  /* 1000002 % 24 = 18 */
    CHECK_EQ(pipos_input_dial_deg(-999998), 150u);  /* -999998 % 24 = -14 */
    CHECK_EQ(pipos_input_dial_deg(INT32_MAX), 105u); /* % 24 = 7 */
    CHECK_EQ(pipos_input_dial_deg(INT32_MIN), 240u); /* % 24 = -8 */
}

/* RobCo-Core's held keys, as Pip-OS sets them up. */
static input_core_t core;

static void core_init(void)
{
    input_core_init(&core);
    core.policy = INPUT_DROP_OLDEST;
}

static int core_push(input_event_t ev)
{
    return input_core_push(&core, &ev, 0);
}

static int core_key_down(unsigned code)
{
    return input_hold_down(&core.hold, code);
}

/* Bit 0 for the push alone. The six other keys of the board have no bit. */
TEST(buttons_push_only)
{
    unsigned code;

    core_init();
    CHECK_EQ(pipos_input_buttons(core_key_down), 0u);
    for (code = 0; code < INPUT_KEY_COUNT; code++) {
        if (code != INPUT_KEY_DIAL_PUSH) {
            core_push(key(code, INPUT_PRESS, INPUT_SRC_GPIO));
        }
    }
    CHECK_EQ(pipos_input_buttons(core_key_down), 0u);
    core_push(key(INPUT_KEY_DIAL_PUSH, INPUT_PRESS, INPUT_SRC_GPIO));
    CHECK_EQ(pipos_input_buttons(core_key_down), PIP_BTN_BIT(PIP_BTN_PUSH));
    CHECK_EQ(PIP_BTN_BIT(PIP_BTN_PUSH), 0x1u);
    /* Held by two sources: down until both let go. */
    core_push(key(INPUT_KEY_DIAL_PUSH, INPUT_PRESS, INPUT_SRC_SCRIPT));
    core_push(key(INPUT_KEY_DIAL_PUSH, INPUT_RELEASE, INPUT_SRC_GPIO));
    CHECK_EQ(pipos_input_buttons(core_key_down), 0x1u);
    core_push(key(INPUT_KEY_DIAL_PUSH, INPUT_RELEASE, INPUT_SRC_SCRIPT));
    CHECK_EQ(pipos_input_buttons(core_key_down), 0u);
}

TEST(stamp_uses_event_age)
{
    pipos_input_state_t s;

    pipos_input_state_init(&s);
    /* The timer runs 1000 ms ahead of the tick: the age carries over. */
    CHECK_EQ(pipos_input_stamp(&s, 1500, 1800, 800), 500u);
    CHECK_EQ(pipos_input_stamp(&s, 1800, 1800, 800), 800u);
    /* An event pushed after timer_now was read gets tick_now. */
    CHECK_EQ(pipos_input_stamp(&s, 2005, 2000, 1000), 1000u);
}

TEST(stamp_never_goes_back)
{
    pipos_input_state_t s;

    pipos_input_state_init(&s);
    CHECK_EQ(pipos_input_stamp(&s, 100, 100, 100), 100u);
    /* The tick reads 3 ms behind this time: the stamp holds at 100. */
    CHECK_EQ(pipos_input_stamp(&s, 101, 101, 98), 100u);
    CHECK_EQ(pipos_input_stamp(&s, 110, 110, 110), 110u);
    /* Older than the last stamp: held there too. */
    CHECK_EQ(pipos_input_stamp(&s, 50, 120, 120), 110u);
}

TEST(stamp_peek_moves_nothing)
{
    pipos_input_state_t s;

    pipos_input_state_init(&s);
    /* Before any stamp, the tick as it is. */
    CHECK_EQ(pipos_input_stamp_peek(&s, 5), 5u);
    CHECK_EQ(pipos_input_stamp(&s, 1000, 1000, 1000), 1000u);
    /* A poll looks at the time while an event from 1300 still waits. */
    CHECK_EQ(pipos_input_stamp_peek(&s, 1700), 1700u);
    CHECK_EQ(pipos_input_stamp(&s, 1300, 1700, 1700), 1300u);
    /* Never earlier than the last stamp. */
    CHECK_EQ(pipos_input_stamp_peek(&s, 1200), 1300u);
}

TEST(stamp_clock_wraps)
{
    pipos_input_state_t s;

    pipos_input_state_init(&s);
    /* The event is 20 ms old across the wrap of the timer. */
    CHECK_EQ(pipos_input_stamp(&s, 0xfffffff0u, 4, 1000), 980u);
    pipos_input_state_init(&s);
    /* The tick wraps between the event and now. */
    CHECK_EQ(pipos_input_stamp(&s, 500, 520, 5), 0xfffffff1u);
    /* The last stamp is just below the wrap: a stamp past it still moves on. */
    CHECK_EQ(pipos_input_stamp(&s, 530, 530, 15), 15u);
}

TEST(stamp_is_31_bit_in_events)
{
    pipos_input_state_t s;
    pip_event_t out;

    pipos_input_state_init(&s);
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, pipos_input_stamp(&s, 90, 100, 0x7ffffff5u));
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, pipos_input_stamp(&s, 100, 100, 0x80000001u));
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, pipos_input_stamp(&s, 100, 100, 0xffffffffu));
    pipos_input_queue_push(&s, PIP_EV_DIAL, 0, 1, pipos_input_stamp(&s, 100, 100, 0x00000002u));
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 0x7fffffebu);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 1u);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 0x7fffffffu);
    CHECK_EQ(pipos_input_pop(&s, &out), 1);
    CHECK_EQ(out.time_ms, 2u);
}
