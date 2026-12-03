/*
 * Pure rules of the control layout. See controls.h.
 */
#include "controls.h"

/* The time from since to t, 0 when t comes first. */
static uint32_t held_ms(uint32_t since, uint32_t t)
{
    uint32_t d = t - since;

    return (int32_t)d < 0 ? 0 : d;
}

void pipos_ctl_push_init(pipos_ctl_push_t *p)
{
    p->down = 0;
    p->long_sent = 0;
    p->dead = 0;
    p->key_hold = 0;
    p->owner = PIPOS_CTL_OWNER_NONE;
    p->press_ms = 0;
}

static unsigned put(pipos_ctl_ev_t *out, unsigned n, int32_t value, uint32_t t)
{
    out[n].value = value;
    out[n].time_ms = t;
    return n + 1;
}

/* Ends the press: a click, a long push found late or a release alone. */
static unsigned end_press(pipos_ctl_push_t *p, uint32_t t_ms, uint32_t long_push_ms,
                          pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX])
{
    unsigned n = 0;

    p->down = 0;
    p->key_hold = 0;
    p->owner = PIPOS_CTL_OWNER_NONE;
    if (p->dead) {
        p->dead = 0;
        return 0;
    }
    if (p->long_sent) {
        return put(out, 0, PIP_EV_RELEASE, t_ms);
    }
    if (held_ms(p->press_ms, t_ms) < long_push_ms) {
        n = put(out, n, PIP_EV_RELEASE, t_ms);
        return put(out, n, PIP_EV_CLICK, t_ms);
    }
    /* Detected late, at the release: stamped then, so no stamp goes back. */
    n = put(out, n, PIP_EV_LONG, t_ms);
    return put(out, n, PIP_EV_RELEASE, t_ms);
}

/* 1 when an event from source may end the press: its owner's, or any for a found press. */
static int owned_by(const pipos_ctl_push_t *p, unsigned source)
{
    return p->owner == PIPOS_CTL_OWNER_FOUND || p->owner == source;
}

unsigned pipos_ctl_push_key(pipos_ctl_push_t *p, unsigned source, int32_t value, uint32_t t_ms,
                            uint32_t long_push_ms, pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX])
{
    if (value == INPUT_PRESS) {
        if (p->down) {
            return 0; /* the first press keeps its time */
        }
        p->down = 1;
        p->long_sent = 0;
        p->dead = 0;
        p->owner = (uint8_t)source;
        p->press_ms = t_ms;
        return put(out, 0, PIP_EV_PRESS, t_ms);
    }
    if (!p->down || !owned_by(p, source)) {
        return 0; /* only the owner ends a press */
    }
    if (value == INPUT_RELEASE) {
        return end_press(p, t_ms, long_push_ms, out);
    }
    if (value == INPUT_LOST) {
        /* The spec has no rule for a lost push: it sends nothing. */
        p->down = 0;
        p->dead = 0;
        p->key_hold = 0;
        p->owner = PIPOS_CTL_OWNER_NONE;
    }
    return 0;
}

unsigned pipos_ctl_push_hold(pipos_ctl_push_t *p, uint32_t t_ms, uint32_t long_push_ms,
                             pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX])
{
    unsigned n;

    if (p->down) {
        return 0;
    }
    n = pipos_ctl_push_key(p, PIPOS_CTL_OWNER_HOLD, INPUT_PRESS, t_ms, long_push_ms, out);
    p->key_hold = 1;
    return n;
}

unsigned pipos_ctl_push_tap(pipos_ctl_push_t *p, uint32_t t_ms, uint32_t long_push_ms,
                            pipos_ctl_ev_t out[PIPOS_CTL_TAP_OUT_MAX])
{
    unsigned n;

    if (p->down) {
        return 0; /* the push has one owner: a tap never ends another's press */
    }
    n = pipos_ctl_push_key(p, PIPOS_CTL_OWNER_KEY, INPUT_PRESS, t_ms, long_push_ms, out);
    return n + end_press(p, t_ms, long_push_ms, out + n);
}

unsigned pipos_ctl_push_poll(pipos_ctl_push_t *p, uint32_t now_ms, uint32_t long_push_ms,
                             pipos_ctl_ev_t *out)
{
    if (!p->down || p->dead || p->long_sent || held_ms(p->press_ms, now_ms) < long_push_ms) {
        return 0;
    }
    p->long_sent = 1;
    return put(out, 0, PIP_EV_LONG, now_ms);
}

unsigned pipos_ctl_push_gone(pipos_ctl_push_t *p, uint32_t t_ms, pipos_ctl_ev_t *out)
{
    if (!p->down) {
        return 0;
    }
    p->down = 0;
    p->key_hold = 0;
    p->owner = PIPOS_CTL_OWNER_NONE;
    if (p->dead) {
        p->dead = 0;
        return 0;
    }
    return put(out, 0, PIP_EV_RELEASE, t_ms);
}

unsigned pipos_ctl_push_found(pipos_ctl_push_t *p, uint32_t t_ms, pipos_ctl_ev_t *out)
{
    if (p->down) {
        return 0;
    }
    p->down = 1;
    p->long_sent = 0;
    p->dead = 0;
    p->owner = PIPOS_CTL_OWNER_FOUND;
    p->press_ms = t_ms;
    return put(out, 0, PIP_EV_PRESS, t_ms);
}

void pipos_ctl_push_image(pipos_ctl_push_t *p)
{
    if (p->down) {
        p->dead = 1;
    }
}

unsigned pipos_ctl_push_repair(pipos_ctl_push_t *p, int lib_down, uint32_t t_ms,
                               pipos_ctl_ev_t *out)
{
    if (p->down && !p->key_hold && !lib_down) {
        return pipos_ctl_push_gone(p, t_ms, out);
    }
    if (!p->down && lib_down) {
        return pipos_ctl_push_found(p, t_ms, out);
    }
    return 0;
}

unsigned pipos_ctl_push_tick(pipos_ctl_push_t *p, int lib_down, uint32_t now_ms,
                             uint32_t long_push_ms, pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX])
{
    pipos_ctl_ev_t rel[PIPOS_CTL_PUSH_OUT_MAX];

    if (p->down && !p->key_hold && !lib_down) {
        return 0;
    }
    if (pipos_ctl_push_poll(p, now_ms, long_push_ms, out) == 0) {
        return 0;
    }
    /* After a long push the release makes one event. */
    if (p->key_hold && end_press(p, now_ms, long_push_ms, rel) != 0) {
        out[1] = rel[0];
        return 2;
    }
    return 1;
}

void pipos_ctl_push_image_change(pipos_ctl_push_t *p, int lib_down, uint32_t t_ms,
                                 uint32_t long_push_ms)
{
    pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX];

    if (p->key_hold) {
        (void)end_press(p, t_ms, long_push_ms, out);
    }
    (void)pipos_ctl_push_repair(p, lib_down, t_ms, out);
    pipos_ctl_push_image(p);
}

unsigned pipos_ctl_screen_next(unsigned state, unsigned cause)
{
    if (state > PIP_SCREEN_LIGHT) {
        return state;
    }
    switch (cause) {
    case PIPOS_CTL_BY_LIGHT:
        return state == PIP_SCREEN_LIGHT ? PIP_SCREEN_ON : PIP_SCREEN_LIGHT;
    case PIPOS_CTL_BY_POWER_CLICK:
        return state == PIP_SCREEN_OFF ? PIP_SCREEN_ON : PIP_SCREEN_OFF;
    case PIPOS_CTL_BY_POWER_OFF:
        return PIP_SCREEN_OFF;
    case PIPOS_CTL_BY_POWER_ON:
        return PIP_SCREEN_ON;
    default:
        return state;
    }
}

int pipos_ctl_screen_event(unsigned cause)
{
    return cause == PIPOS_CTL_BY_LIGHT || cause == PIPOS_CTL_BY_POWER_CLICK;
}

int pipos_ctl_light_key(int32_t value)
{
    return value == INPUT_PRESS;
}

void pipos_ctl_power_init(pipos_ctl_power_t *p)
{
    p->down = 0;
    p->key_hold = 0;
    p->owner = PIPOS_CTL_OWNER_NONE;
    p->press_ms = 0;
}

static void power_start(pipos_ctl_power_t *p, unsigned owner, uint32_t t_ms)
{
    p->down = 1;
    p->key_hold = 0;
    p->owner = (uint8_t)owner;
    p->press_ms = t_ms;
}

unsigned pipos_ctl_power_key(pipos_ctl_power_t *p, unsigned source, int32_t value, uint32_t t_ms,
                             uint32_t power_hold_ms)
{
    uint32_t held;

    if (value == INPUT_PRESS) {
        if (!p->down) {
            power_start(p, source, t_ms);
        }
        return PIPOS_CTL_POWER_NONE;
    }
    if (!p->down || (p->owner != PIPOS_CTL_OWNER_FOUND && p->owner != source)) {
        return PIPOS_CTL_POWER_NONE; /* only the owner ends a press */
    }
    if (value != INPUT_RELEASE && value != INPUT_LOST) {
        return PIPOS_CTL_POWER_NONE;
    }
    held = held_ms(p->press_ms, t_ms);
    pipos_ctl_power_init(p);
    if (value == INPUT_RELEASE && (power_hold_ms == 0 || held < power_hold_ms)) {
        return PIPOS_CTL_POWER_CLICK;
    }
    /* A loss, or held the hold time but no poll saw it: the spec has no rule, nothing happens. */
    return PIPOS_CTL_POWER_NONE;
}

unsigned pipos_ctl_power_tap(pipos_ctl_power_t *p, uint32_t t_ms)
{
    (void)t_ms;
    return p->down ? PIPOS_CTL_POWER_NONE : PIPOS_CTL_POWER_CLICK;
}

unsigned pipos_ctl_power_hold(pipos_ctl_power_t *p, uint32_t t_ms, uint32_t power_hold_ms)
{
    if (p->down) {
        return PIPOS_CTL_POWER_NONE;
    }
    if (power_hold_ms == 0) {
        return PIPOS_CTL_POWER_CLICK;
    }
    power_start(p, PIPOS_CTL_OWNER_HOLD, t_ms);
    p->key_hold = 1;
    return PIPOS_CTL_POWER_NONE;
}

void pipos_ctl_power_repair(pipos_ctl_power_t *p, int lib_down, uint32_t t_ms)
{
    if (p->down && !p->key_hold && !lib_down) {
        pipos_ctl_power_init(p);
    } else if (!p->down && lib_down) {
        power_start(p, PIPOS_CTL_OWNER_FOUND, t_ms);
    }
}

unsigned pipos_ctl_power_poll(pipos_ctl_power_t *p, uint32_t now_ms, uint32_t power_hold_ms)
{
    if (!p->down || power_hold_ms == 0 || held_ms(p->press_ms, now_ms) < power_hold_ms) {
        return PIPOS_CTL_POWER_NONE;
    }
    pipos_ctl_power_init(p);
    return PIPOS_CTL_POWER_HALT;
}

unsigned pipos_ctl_power_tick(pipos_ctl_power_t *p, int lib_down, uint32_t now_ms,
                              uint32_t power_hold_ms)
{
    if (p->down && !p->key_hold && !lib_down) {
        return PIPOS_CTL_POWER_NONE;
    }
    return pipos_ctl_power_poll(p, now_ms, power_hold_ms);
}

unsigned pipos_ctl_power_wait(uint32_t press_ms, uint32_t now_ms, uint32_t power_hold_ms,
                              uint32_t power_restart_ms, int readable, int down)
{
    if (power_hold_ms == 0 || power_restart_ms <= power_hold_ms || !readable || !down) {
        return PIPOS_CTL_WAIT_STOP; /* a restart of 0 is not above the hold either */
    }
    if (held_ms(press_ms, now_ms) >= power_restart_ms) {
        return PIPOS_CTL_WAIT_RESTART;
    }
    return PIPOS_CTL_WAIT_KEEP;
}

unsigned pipos_ctl_power_wait_pass(const pipos_ctl_wait_src_t *src, uint32_t press_ms,
                                   uint32_t power_hold_ms, uint32_t power_restart_ms,
                                   int key_hold)
{
    int down;

    src->poll(src->ctx);
    down = key_hold || src->down(src->ctx);
    return pipos_ctl_power_wait(press_ms, src->now(src->ctx), power_hold_ms, power_restart_ms,
                                src->readable(src->ctx), down);
}

int32_t pipos_ctl_wheel_net(int32_t *seen, int32_t total)
{
    uint32_t d = (uint32_t)total - (uint32_t)*seen;

    *seen = total;
    return (int32_t)d;
}

int32_t pipos_ctl_wheel_look(int32_t *seen, int32_t total, unsigned pending)
{
    if (pending != 0) {
        return 0;
    }
    return pipos_ctl_wheel_net(seen, total);
}

int pipos_ctl_volume_turn(unsigned *master, int32_t net, unsigned step)
{
    int64_t v;

    if (net == 0) {
        return 0;
    }
    v = (int64_t)*master + (int64_t)net * (int64_t)step;
    if (v < 0) {
        v = 0;
    } else if (v > PIP_VOLUME_MAX) {
        v = PIP_VOLUME_MAX;
    }
    *master = (unsigned)v;
    return 1;
}

int pipos_ctl_dial_passes(unsigned code, int32_t value)
{
    return code < PIP_DIAL_COUNT && value != 0;
}

int pipos_ctl_guard_wait(int status, uint32_t waited_ms, uint32_t limit_ms)
{
    return status == INPUT_GPIO_CHECKING && waited_ms < limit_ms;
}

int pipos_ctl_mode_take(int *kept, int32_t pos)
{
    /* The library can send up to 31; the spec has five positions. */
    if (pos < 0 || pos >= PIP_MODE_COUNT || pos == *kept) {
        return 0;
    }
    *kept = (int)pos;
    return 1;
}

int pipos_ctl_switch_seen(int *seen, int pos)
{
    if (pos == *seen) {
        return 0;
    }
    *seen = pos;
    return 1;
}

void pipos_ctl_mode_timer_reset(pipos_ctl_mode_timer_t *t)
{
    t->armed = 0;
    t->start_ms = 0;
}

void pipos_ctl_mode_timer_changed(pipos_ctl_mode_timer_t *t, int tape_running, uint32_t t_ms)
{
    if (!tape_running || t->armed) {
        return;
    }
    t->armed = 1;
    t->start_ms = t_ms;
}

int pipos_ctl_mode_timer_due(const pipos_ctl_mode_timer_t *t, uint32_t now_ms)
{
    return t->armed && held_ms(t->start_ms, now_ms) >= PIP_MODE_EXIT_MS;
}

static int act(pipos_ctl_alias_t *out, uint8_t type, uint8_t gesture, uint16_t code,
               int32_t value)
{
    out->type = type;
    out->gesture = gesture;
    out->code = code;
    out->value = value;
    return PIPOS_CTL_ALIAS_ACT;
}

static int alias_key(const input_event_t *ev, pipos_ctl_alias_t *out)
{
    switch (ev->code) {
    case INPUT_KEY_UP:
    case INPUT_KEY_DOWN:
    case INPUT_KEY_LEFT:
    case INPUT_KEY_RIGHT:
    case INPUT_KEY_SELECT:
    case INPUT_KEY_BACK:
        break;
    default:
        return PIPOS_CTL_ALIAS_PASS;
    }
    if (ev->value != INPUT_PRESS) {
        return PIPOS_CTL_ALIAS_DROP;
    }
    switch (ev->code) {
    case INPUT_KEY_UP:
        return act(out, INPUT_EV_DIAL, 0, PIP_DIAL_LIST, -1);
    case INPUT_KEY_DOWN:
        return act(out, INPUT_EV_DIAL, 0, PIP_DIAL_LIST, 1);
    case INPUT_KEY_LEFT:
        return act(out, INPUT_EV_DIAL, 0, PIP_DIAL_SUB, -1);
    case INPUT_KEY_RIGHT:
        return act(out, INPUT_EV_DIAL, 0, PIP_DIAL_SUB, 1);
    case INPUT_KEY_SELECT:
        return act(out, INPUT_EV_KEY, PIPOS_CTL_TAP, INPUT_KEY_DIAL_PUSH, 0);
    default:
        return act(out, INPUT_EV_KEY, PIPOS_CTL_HOLD, INPUT_KEY_DIAL_PUSH, 0);
    }
}

static int alias_char(uint16_t c, pipos_ctl_alias_t *out)
{
    if (c >= '1' && c <= '5') {
        return act(out, INPUT_EV_SWITCH, 0, 0, (int32_t)(c - '1'));
    }
    switch (c) {
    case '[':
        return act(out, INPUT_EV_DIAL, 0, PIP_DIAL_TUNE, -1);
    case ']':
        return act(out, INPUT_EV_DIAL, 0, PIP_DIAL_TUNE, 1);
    case '-':
        return act(out, INPUT_EV_DIAL, 0, PIPOS_CTL_DIAL_VOLUME, -1);
    case '=':
        return act(out, INPUT_EV_DIAL, 0, PIPOS_CTL_DIAL_VOLUME, 1);
    case 'l':
        return act(out, INPUT_EV_KEY, PIPOS_CTL_TAP, INPUT_KEY_LIGHT, 0);
    case 'p':
        return act(out, INPUT_EV_KEY, PIPOS_CTL_TAP, INPUT_KEY_POWER, 0);
    case 'P':
        return act(out, INPUT_EV_KEY, PIPOS_CTL_HOLD, INPUT_KEY_POWER, 0);
    default:
        return PIPOS_CTL_ALIAS_PASS;
    }
}

int pipos_ctl_alias(const input_event_t *ev, pipos_ctl_alias_t *out)
{
    if (ev->source != INPUT_SRC_SERIAL && ev->source != INPUT_SRC_SCRIPT) {
        return PIPOS_CTL_ALIAS_PASS;
    }
    if (ev->type == INPUT_EV_KEY) {
        return alias_key(ev, out);
    }
    if (ev->type == INPUT_EV_CHAR) {
        return alias_char(ev->code, out);
    }
    return PIPOS_CTL_ALIAS_PASS;
}
