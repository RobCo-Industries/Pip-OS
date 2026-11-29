/*
 * The input group's pure state: the image's event queue and the event
 * timestamps. The button mask comes from RobCo-Core's held-key state and
 * the dial positions from its dial totals.
 * sys_input.c feeds it; the host tests drive it directly.
 */
#ifndef PIPOS_INPUT_EVENTS_H
#define PIPOS_INPUT_EVENTS_H

#include <stdint.h>

#include <pipos/abi.h>
#include <robco/input.h>

typedef struct pipos_input_state {
    pip_event_t queue[PIP_EVENT_QUEUE];
    uint32_t head;                          /* oldest event */
    uint32_t count;
    uint32_t dropped;                       /* events lost to a full queue */
    uint32_t last_ms;                       /* last stamp given, tick_ms() clock */
    uint32_t stamped;                       /* last_ms is valid */
} pipos_input_state_t;

/* Empty queue, no stamp given yet. */
void pipos_input_state_init(pipos_input_state_t *s);

/*
 * The time of a RobCo-Core event on the tick_ms() clock. ev_ms is the
 * event's t_ms, on the timer_now_ms() clock. timer_now and tick_now are
 * both clocks read now. The result is tick_now minus the event's age,
 * never later than tick_now, and never earlier than the last result, so
 * stamps do not go backwards. All clocks wrap at 2^32.
 */
uint32_t pipos_input_stamp(pipos_input_state_t *s, uint32_t ev_ms, uint32_t timer_now,
                           uint32_t tick_now);

/*
 * The stamp an event made now would get, without giving it: the last
 * result stays as it is. A poll that only looks at the time uses this, so
 * an older event that still waits keeps its own, earlier stamp.
 */
uint32_t pipos_input_stamp_peek(const pipos_input_state_t *s, uint32_t tick_now);

/*
 * Queues one event, with time_ms masked to 31 bits. A full queue drops its
 * oldest event.
 */
void pipos_input_queue_push(pipos_input_state_t *s, uint32_t type, uint32_t code, int32_t value,
                            uint32_t time_ms);

/* Removes the oldest event into *out. Returns 1, or 0 when empty. */
int pipos_input_pop(pipos_input_state_t *s, pip_event_t *out);

/* Empties the queue. */
void pipos_input_queue_flush(pipos_input_state_t *s);

/*
 * The PIP_BTN_BIT mask of the buttons down now: bit 0 while the list push
 * is down, INPUT_KEY_DIAL_PUSH. key_down(code) is
 * RobCo-Core's input_key_down(): non-zero while any source holds the key.
 * It follows every KEY event pushed, even the ones RobCo-Core's full queue
 * dropped.
 */
uint32_t pipos_input_buttons(int (*key_down)(unsigned code));

/*
 * The dial position, 0 to 359, for RobCo-Core's input_dial_total(): the
 * signed sum of detents since boot, PIP_DIAL_DETENT_DEG degrees each.
 */
uint32_t pipos_input_dial_deg(int32_t total);

#endif
