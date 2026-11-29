/* Pure input state for the input group. See input_events.h. */
#include "input_events.h"

void pipos_input_state_init(pipos_input_state_t *s)
{
    s->head = 0;
    s->count = 0;
    s->dropped = 0;
    s->last_ms = 0;
    s->stamped = 0;
}

uint32_t pipos_input_dial_deg(int32_t total)
{
    int32_t turns = 360 / PIP_DIAL_DETENT_DEG;
    int32_t d = (total % turns) * PIP_DIAL_DETENT_DEG;

    return (uint32_t)((d + 360) % 360);
}

uint32_t pipos_input_stamp(pipos_input_state_t *s, uint32_t ev_ms, uint32_t timer_now,
                           uint32_t tick_now)
{
    uint32_t age = timer_now - ev_ms;
    uint32_t t;

    if ((int32_t)age < 0) {
        age = 0; /* stamped after timer_now was read */
    }
    t = tick_now - age;
    if (s->stamped && (int32_t)(t - s->last_ms) < 0) {
        t = s->last_ms;
    }
    s->last_ms = t;
    s->stamped = 1;
    return t;
}

uint32_t pipos_input_stamp_peek(const pipos_input_state_t *s, uint32_t tick_now)
{
    if (s->stamped && (int32_t)(tick_now - s->last_ms) < 0) {
        return s->last_ms;
    }
    return tick_now;
}

void pipos_input_queue_push(pipos_input_state_t *s, uint32_t type, uint32_t code, int32_t value,
                            uint32_t time_ms)
{
    pip_event_t *pe;

    if (s->count == PIP_EVENT_QUEUE) {
        s->head = (s->head + 1) % PIP_EVENT_QUEUE;
        s->count--;
        s->dropped++;
    }
    pe = &s->queue[(s->head + s->count) % PIP_EVENT_QUEUE];
    pe->type = type;
    pe->code = code;
    pe->value = value;
    pe->time_ms = time_ms & 0x7fffffffu;
    s->count++;
}

int pipos_input_pop(pipos_input_state_t *s, pip_event_t *out)
{
    if (s->count == 0) {
        return 0;
    }
    *out = s->queue[s->head];
    s->head = (s->head + 1) % PIP_EVENT_QUEUE;
    s->count--;
    return 1;
}

void pipos_input_queue_flush(pipos_input_state_t *s)
{
    s->head = 0;
    s->count = 0;
}

uint32_t pipos_input_buttons(int (*key_down)(unsigned code))
{
    return key_down(INPUT_KEY_DIAL_PUSH) ? PIP_BTN_BIT(PIP_BTN_PUSH) : 0;
}
