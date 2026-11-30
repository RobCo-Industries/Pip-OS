/*
 * The interactive part: a person pushes the list knob, turns the three
 * dials, the mode selector and the volume wheel, presses the flashlight
 * and power buttons, ends a tape with the mode selector, and judges sound
 * and picture. Each prompt waits PROMPT_MS, then the check
 * is SKIP. A wrong answer is FAIL. In auto mode every check here is SKIP
 * without a prompt.
 *
 * Each prompt drops stale events, shows its screen, starts its sound if it
 * has one, then prints "@RC stage=conform ev=prompt name=<check>", so a
 * test script knows when to answer. Nothing drains after the marker: an
 * answer is never lost.
 */
#include "conform.h"

#define PROMPT_MS   30000u
#define DIAL_QUIET  500u     /* the dial is still for this long: the turn is over */

static uint32_t fg = 0x33E066, dim;

void drain_events(void)
{
    pip_event_t ev;
    int i;

    for (i = 0; i < 256 && pip_poll_event(&ev) == 1; i++) {
    }
}

/* Waits for one event until the deadline. Returns 1 with *ev, or 0. */
static int next_event(pip_event_t *ev, int32_t start, uint32_t ms)
{
    int32_t left = (int32_t)ms - elapsed_ms(start, pip_ticks_ms());

    if (left <= 0) {
        return pip_wait_event(ev, 0) == 1;
    }
    return pip_wait_event(ev, (uint32_t)left) == 1;
}

/*
 * The meaning of an event: a click is yes, a long push no, a turn of the
 * list knob back or next. Any other event is no answer: -1.
 */
static int answer_of(const pip_event_t *ev)
{
    if (ev->type == PIP_EV_BUTTON && ev->code == PIP_BTN_PUSH) {
        if (ev->value == PIP_EV_CLICK) {
            return ANS_YES;
        }
        if (ev->value == PIP_EV_LONG) {
            return ANS_NO;
        }
        return -1;
    }
    if (ev->type == PIP_EV_DIAL && ev->code == PIP_DIAL_LIST && ev->value != 0) {
        return ev->value < 0 ? ANS_PREV : ANS_NEXT;
    }
    return -1;
}

int wait_answer(uint32_t ms)
{
    pip_event_t ev;
    int32_t start = pip_ticks_ms();
    int a;

    while (next_event(&ev, start, ms)) {
        a = answer_of(&ev);
        if (a >= 0) {
            return a;
        }
    }
    return ANS_TIMEOUT;
}

/* The position of a dial. */
static int32_t rd_dial(int dial)
{
    return pip_read_dial((uint32_t)dial);
}

/* 1 when ev is a turn of the dial. */
static int is_dial(const pip_event_t *ev, int dial)
{
    return ev->type == PIP_EV_DIAL && ev->code == (uint32_t)dial;
}

/* The master level, for a baseline. arg is unused. */
static int32_t rd_master(int arg)
{
    (void)arg;
    return pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK);
}

/*
 * Drain, read the state, then poll: input comes in at each call, so an
 * empty queue after the read means no change is both in the result and
 * queued. An event means a change came in around the read: start again.
 */
static int32_t baseline(int32_t (*rd)(int), int arg)
{
    pip_event_t ev;
    int32_t d;
    int i;

    for (i = 0; i < 64; i++) {
        drain_events();
        d = rd(arg);
        if (pip_poll_event(&ev) != 1) {
            return d;
        }
    }
    return d;   /* the control never stopped; the check may be off */
}

/* Draws a prompt screen: up to three lines and a hint. Presents nothing.
 * With no hint, the two bottom lines stay empty. */
static void prompt_draw(const char *l1, const char *l2, const char *l3, const char *hint)
{
    int32_t w;

    pip_clear(0);
    pip_set_color(fg, PIP_COLOR_NONE);
    w = (int32_t)PIP_TM_WIDTH(pip_text_metrics("CHECK BY HAND", 2));
    pip_draw_text((PIP_SCREEN_W - w) / 2, 8, "CHECK BY HAND", 2);
    if (l1 != NULL) {
        pip_draw_text(8, 80, l1, 1);
    }
    if (l2 != NULL) {
        pip_draw_text(8, 100, l2, 1);
    }
    if (l3 != NULL) {
        pip_draw_text(8, 120, l3, 1);
    }
    if (hint != NULL) {
        pip_set_color(dim, PIP_COLOR_NONE);
        pip_draw_text(8, 184, hint, 1);
        pip_draw_text(8, 204, "No answer in 30 s: SKIP", 1);
    }
}

/*
 * Shows a prompt: drain, present, then play (a sound, may be NULL), then
 * the marker. With d0 not NULL, *d0 is the baseline rd(arg) taken with the
 * drain, before the screen shows.
 */
static void prompt_full(const char *name, const char *l1, const char *l2, const char *l3,
                        const char *hint, int32_t (*rd)(int), int arg, int32_t *d0,
                        void (*play)(void))
{
    /* A button pressed during an earlier prompt can have left the screen
     * white or off. Every prompt a person must read starts with it on. */
    (void)pip_power(PIP_POWER_SCREEN_ON);
    prompt_draw(l1, l2, l3, hint);
    if (d0 != NULL) {
        *d0 = baseline(rd, arg);
    } else {
        drain_events();
    }
    pip_present();
    if (play != NULL) {
        play();
    }
    pip_printf("@RC stage=conform ev=prompt name=%s\n", name);
}

static void prompt_dial(const char *name, const char *l1, const char *l2, const char *hint,
                        int dial, int32_t *d0)
{
    prompt_full(name, l1, l2, NULL, hint, rd_dial, dial, d0, NULL);
}

static void prompt(const char *name, const char *l1, const char *l2, const char *hint)
{
    prompt_full(name, l1, l2, NULL, hint, NULL, 0, NULL, NULL);
}

static void skip(const char *name)
{
    ck_res(name, R_SKIP, 0, 0, 0);
}

#define HOLD_READ_MS 200u   /* read_buttons may lag the press event by this much */

static const struct {
    const char *name;
    const char *state;
    const char *clear;
    const char *label;
    int code;
} buttons[] = {
    { "btn_push", "btn_push_state", "btn_push_clear", "Press and hold the list knob in",
      PIP_BTN_PUSH },
};

static int is_button(const pip_event_t *ev, int code, int32_t value)
{
    return ev->type == PIP_EV_BUTTON && (int)ev->code == code && ev->value == value;
}

/* 1 when the queue holds the release of code. Drops what it reads. */
static int release_queued(int code)
{
    pip_event_t ev;
    int i, found = 0;

    for (i = 0; i < 64 && pip_poll_event(&ev) == 1; i++) {
        found |= is_button(&ev, code, PIP_EV_RELEASE);
    }
    return found;
}

/*
 * After the press event: 1 when read_buttons shows the button down, 0 when
 * it never does while the button is held, -1 for a tap released before the
 * read. read_buttons takes input in first, so a release that came before
 * the read is in the queue after it.
 */
static int held_state(int code, int32_t *mask)
{
    int32_t start = pip_ticks_ms();

    do {
        *mask = pip_read_buttons();
        if (*mask >= 0 && (*mask & PIP_BTN_BIT(code))) {
            return 1;
        }
        if (release_queued(code)) {
            return -1;
        }
    } while (elapsed_ms(start, pip_ticks_ms()) < (int32_t)HOLD_READ_MS);
    return 0;
}

#define HOLD_L2 "until the screen says to let go."

/* Shows one line of the button step, with no marker. */
static void button_screen(int i, const char *l1)
{
    prompt_draw(l1, buttons[i].label, HOLD_L2, "Turns are ignored.");
    pip_present();
}

/*
 * Three checks. The press event comes, its stamp not after ticks_ms
 * (wait_event). read_buttons shows the button down after the press
 * (state), then up after the release (clear). A tap let go before the read
 * proves nothing: the screen asks again, until PROMPT_MS passes with no
 * hold, then state and clear are SKIP. Other events are ignored.
 */
static void ask_button(int i)
{
    pip_event_t ev;
    int32_t start, mask = 0;
    int code = buttons[i].code, pressed = 0, held = -1;

    prompt(buttons[i].name, buttons[i].label, HOLD_L2, "Turns are ignored.");
    start = pip_ticks_ms();
    while (held < 0 && next_event(&ev, start, PROMPT_MS)) {
        if (!is_button(&ev, code, PIP_EV_PRESS)) {
            continue;
        }
        if (!pressed) {
            int32_t late = elapsed_ms((int32_t)ev.time_ms, pip_ticks_ms());

            /* The stamp is never after the ticks_ms read after the event. */
            ck_res(buttons[i].name, late < 0x40000000 ? R_PASS : R_FAIL, 1, late, 0);
            pressed = 1;
        }
        held = held_state(code, &mask);
        if (held < 0) {
            /* A tap: ask for a hold again, with a fresh wait. */
            button_screen(i, "Too quick. Again:");
            pip_printf("@RC stage=conform ev=retry name=%s\n", buttons[i].name);
            start = pip_ticks_ms();
        }
    }
    if (!pressed) {
        skip(buttons[i].name);
    }
    cur_call = "read_buttons";
    if (held < 0) {
        skip(buttons[i].state);
        skip(buttons[i].clear);
        cur_call = "wait_event";
        return;
    }
    ck_res(buttons[i].state, held ? R_PASS : R_FAIL, 1, mask, (int32_t)PIP_BTN_BIT(code));
    prompt_draw("Now let go.", NULL, NULL, "Turns are ignored.");
    pip_present();
    start = pip_ticks_ms();
    while (next_event(&ev, start, PROMPT_MS)) {
        if (is_button(&ev, code, PIP_EV_RELEASE)) {
            mask = pip_read_buttons();
            ck_res(buttons[i].clear, mask >= 0 && !(mask & PIP_BTN_BIT(code)) ? R_PASS : R_FAIL,
                   1, mask, 0);
            cur_call = "wait_event";
            return;
        }
    }
    skip(buttons[i].clear);
    cur_call = "wait_event";
}

/* The dial position pos moved by detents, 0 to 359. */
static int32_t dial_add(int32_t pos, int32_t detents)
{
    return ((pos + detents % 24 * PIP_DIAL_DETENT_DEG) % 360 + 360) % 360;
}

/* Each dial: its number, its four checks and the words that name it. */
static const struct {
    int dial;
    const char *cw;
    const char *cw_pos;
    const char *ccw;
    const char *ccw_pos;
    const char *words;
} dials[] = {
    { PIP_DIAL_LIST, "list_clockwise", "list_cw_position", "list_counter", "list_ccw_position",
      "the list knob" },
    { PIP_DIAL_SUB, "sub_clockwise", "sub_cw_position", "sub_counter",
      "sub_ccw_position", "the submenu wheel" },
    { PIP_DIAL_TUNE, "tune_clockwise", "tune_cw_position", "tune_counter",
      "tune_ccw_position", "the tuner" },
};

/*
 * One turn of dial row i in direction dir (1 or -1). Sums the detents until
 * the dial is still, then compares the change of read_dial.
 */
static void ask_dial(int i, int dir)
{
    pip_event_t ev;
    int32_t start, d0, d1, sum = 0, want;
    int got = 0, dial = dials[i].dial;
    const char *name = dir > 0 ? dials[i].cw : dials[i].ccw;
    const char *pos_name = dir > 0 ? dials[i].cw_pos : dials[i].ccw_pos;
    char label[48];

    pip_snprintf(label, sizeof(label), "Turn %s %s", dials[i].words,
                 dir > 0 ? "clockwise" : "counter-clockwise");
    /* The baseline comes before the screen: a turn after it is a queued event. */
    prompt_dial(name, label, "by a few clicks.", "Turning the other way is ignored.", dial, &d0);
    start = pip_ticks_ms();
    while (!got && next_event(&ev, start, PROMPT_MS)) {
        if (is_dial(&ev, dial) && ev.value * dir > 0) {
            got = 1;
            sum = ev.value;
        } else if (is_dial(&ev, dial)) {
            d0 = dial_add(d0, ev.value);   /* the wrong way: ignored, but read_dial counts it */
        }
    }
    if (!got) {
        skip(name);
        skip(pos_name);
        return;
    }
    ck(name, 1);
    while (pip_wait_event(&ev, DIAL_QUIET) == 1) {
        if (is_dial(&ev, dial)) {
            sum += ev.value;
        }
    }
    d1 = rd_dial(dial);
    want = dial_add(d0, sum);
    ck_eq(pos_name, d1, want);
}

/*
 * The list push. Only the push's own events count; other events between
 * them are dropped. A click: press, release and click in a row, the click
 * with the stamp of the release. A long push: the long event right after the
 * press, the hold time or more after it, then a release with no click.
 */
#define LONG_MIN_MS   300u    /* the lowest hold time PIPOS.CFG can set */
#define LONG_WAIT_MS  3000u   /* above the highest hold time, 2000 ms */
#define AFTER_MS      300u    /* a click, a button or a dial event that follows comes within this */

static int is_push(const pip_event_t *ev, int32_t value)
{
    return is_button(ev, PIP_BTN_PUSH, value);
}

/*
 * Waits up to ms for the next event of the push, any value, dropping other
 * events. Returns 1 with *ev, or 0.
 */
static int next_push(pip_event_t *ev, uint32_t ms)
{
    int32_t start = pip_ticks_ms();

    while (next_event(ev, start, ms)) {
        if (ev->type == PIP_EV_BUTTON && ev->code == PIP_BTN_PUSH) {
            return 1;
        }
    }
    return 0;
}

/* Waits up to PROMPT_MS for a press of the push, dropping other events. */
static int wait_press(pip_event_t *ev)
{
    int32_t start = pip_ticks_ms();

    while (next_event(ev, start, PROMPT_MS)) {
        if (is_push(ev, PIP_EV_PRESS)) {
            return 1;
        }
    }
    return 0;
}

static void ask_click(void)
{
    pip_event_t ev, rel = { 0 }, clk = { 0 };
    int ok;

    prompt("push_click", "Push the list knob in", "and let go at once.", "Turns are ignored.");
    if (!wait_press(&ev)) {
        skip("push_click");
        return;
    }
    /* The next two events of the push; a turn or any other event between is ignored. */
    ok = next_push(&rel, LONG_WAIT_MS) && is_push(&rel, PIP_EV_RELEASE) &&
         next_push(&clk, AFTER_MS) && is_push(&clk, PIP_EV_CLICK) &&
         clk.time_ms == rel.time_ms;
    ck_res("push_click", ok ? R_PASS : R_FAIL, 1, clk.value, PIP_EV_CLICK);
}

static void ask_long(void)
{
    pip_event_t ev, lg = { 0 };
    int32_t start, held;
    int clicked = 0, extra = 0;

    prompt("push_long", "Push the list knob in and hold it", HOLD_L2, "Turns are ignored.");
    if (!wait_press(&ev)) {
        skip("push_long");
        skip("push_long_time");
        skip("push_long_release");
        return;
    }
    if (!next_push(&lg, LONG_WAIT_MS) || !is_push(&lg, PIP_EV_LONG)) {
        ck_res("push_long", R_FAIL, 1, lg.value, PIP_EV_LONG);
        skip("push_long_time");
        skip("push_long_release");
        return;
    }
    ck("push_long", 1);
    held = elapsed_ms((int32_t)ev.time_ms, (int32_t)lg.time_ms);
    ck_res("push_long_time", held >= (int32_t)LONG_MIN_MS ? R_PASS : R_FAIL, 1, held,
           (int32_t)LONG_MIN_MS);
    prompt_draw("Now let go.", NULL, NULL, "Turns are ignored.");
    pip_present();
    /* Up to the release, any other event of the push is a fault: a click,
     * a second long push or a second press. Other controls are ignored. */
    start = pip_ticks_ms();
    while (next_event(&ev, start, PROMPT_MS)) {
        if (ev.type != PIP_EV_BUTTON || ev.code != PIP_BTN_PUSH) {
            continue;
        }
        if (ev.value != PIP_EV_RELEASE) {
            extra = 1;
            continue;
        }
        start = pip_ticks_ms();
        while (next_event(&ev, start, AFTER_MS)) {
            clicked |= is_push(&ev, PIP_EV_CLICK);
        }
        ck("push_long_release", !clicked && !extra);
        return;
    }
    if (extra) {
        ck("push_long_release", 0);
    } else {
        skip("push_long_release");
    }
}

/* The mode selector: one prompt per position, each one a change. */
static const struct {
    const char *name;
    const char *label;
} modes[PIP_MODE_COUNT] = {
    { "mode_stat", "to STAT." },
    { "mode_inv", "to INV." },
    { "mode_data", "to DATA." },
    { "mode_map", "to MAP." },
    { "mode_radio", "to RADIO." },
};

#define MODE_LATER_MS 200u  /* a later turn shows its event within this */

/* Waits up to MODE_LATER_MS for another mode event. Returns 1 with *ev, or 0. */
static int later_mode(pip_event_t *ev)
{
    int32_t start = pip_ticks_ms();

    while (next_event(ev, start, MODE_LATER_MS)) {
        if (ev->type == PIP_EV_MODE) {
            return 1;
        }
    }
    return 0;
}

/*
 * The event of the asked position, then read_mode. A person who turns
 * through the position and on reads the later one: its event follows
 * within MODE_LATER_MS, and the prompt waits on for the asked position.
 * With no later event, read_mode must give the asked position.
 */
static void ask_mode(int pos)
{
    pip_event_t ev;
    int32_t start, m;
    int have = 0;

    prompt(modes[pos].name, "Turn the mode selector", modes[pos].label,
           "Other positions are ignored.");
    start = pip_ticks_ms();
    while (have || next_event(&ev, start, PROMPT_MS)) {
        have = 0;
        if (ev.type != PIP_EV_MODE || ev.value != pos) {
            continue;
        }
        if (ev.code != 0) {
            ck(modes[pos].name, 0); /* a mode event carries code 0 */
            return;
        }
        m = pip_read_mode();
        if (m != pos) {
            have = later_mode(&ev);
            if (have) {
                continue;   /* turned on: this event is looked at next */
            }
            m = pip_read_mode();
        }
        ck_eq(modes[pos].name, m, pos);
        return;
    }
    skip(modes[pos].name);
}

static void ask_modes(void)
{
    int32_t now = pip_read_mode();
    int first = now < 0 ? PIP_MODE_STAT : (int)(now + 1) % PIP_MODE_COUNT;
    int i;

    for (i = 0; i < PIP_MODE_COUNT; i++) {
        ask_mode((first + i) % PIP_MODE_COUNT);
    }
}

/*
 * 1 for a dial event none of the three dials sends: the wheel, wrongly
 * queued. A turn of the list knob, the submenu wheel or the tuner is not.
 */
static int foreign_dial(const pip_event_t *ev)
{
    return ev->type == PIP_EV_DIAL && ev->code != PIP_DIAL_LIST && ev->code != PIP_DIAL_SUB &&
           ev->code != PIP_DIAL_TUNE;
}

/*
 * One click of the volume wheel, dir 1 up or -1 down. The master event's
 * value moves the right way, or stays at the limit of that way: 100 up,
 * 0 down. An unchanged level elsewhere is a broken wheel. sound_level
 * reads the event's value.
 * *dial is set when a PIP_EV_DIAL came that none of the three dials sends.
 * Returns 0 when nothing came.
 */
static int ask_volume(const char *name, const char *l1, int dir, int *dial)
{
    pip_event_t ev;
    int32_t start, m0, m1, lim, v = -1;
    int got = 0, moved;

    /* The baseline comes before the screen: a turn after it is a queued event. */
    prompt_full(name, l1, "by one click.", NULL, "Other controls are ignored.", rd_master, 0,
                &m0, NULL);
    start = pip_ticks_ms();
    while (!got && next_event(&ev, start, PROMPT_MS)) {
        *dial |= foreign_dial(&ev);
        if (ev.type == PIP_EV_SYSTEM && ev.code == PIP_SYSEV_MASTER) {
            got = 1;
            v = ev.value;
        }
    }
    if (!got) {
        skip(name);
        return 0;
    }
    /* got is the event's level, expected the level sound_level reads. */
    cur_call = "sound_level";
    m1 = pip_sound_level(PIP_LEVEL_MASTER, PIP_LEVEL_ASK);
    lim = dir > 0 ? PIP_VOLUME_MAX : 0;
    moved = (v - m0) * dir > 0 || (v == lim && m0 == lim);
    ck_res(name, moved && m1 == v ? R_PASS : R_FAIL, 1, v, m1);
    start = pip_ticks_ms();
    while (next_event(&ev, start, AFTER_MS)) {
        *dial |= foreign_dial(&ev);
    }
    return 1;
}

static void ask_volumes(void)
{
    int dial = 0;

    cur_call = "sound_level";
    if (ask_volume("volume_up", "Turn the volume wheel up", 1, &dial)) {
        cur_call = "wait_event";
        ck("volume_no_dial", !dial);
    } else if (dial) {
        /* No master event, but the wheel's turn came as a dial: the fault itself. */
        cur_call = "wait_event";
        ck("volume_no_dial", 0);
    } else {
        cur_call = "wait_event";
        skip("volume_no_dial");
    }
    cur_call = "sound_level";
    ask_volume("volume_down", "Turn the volume wheel down", -1, &dial);
}

/*
 * The events seen in the steps of one pair. Any button other than the push
 * is one the flashlight or the power button caused. A push event is the
 * person's, even with the stamp of the screen event: the two can come in
 * the same ms.
 */
typedef struct {
    int other;              /* a button that is not the push came */
    int screen;             /* a screen event came */
} seen_t;

static int is_screen(const pip_event_t *ev);

static void note_button(const pip_event_t *ev, seen_t *b)
{
    if (ev->type == PIP_EV_BUTTON && ev->code != PIP_BTN_PUSH) {
        b->other = 1;
    }
    if (is_screen(ev)) {
        b->screen = 1;
    }
}

/* FAIL on a foreign button, PASS on a screen event, SKIP when neither came. */
static void ck_no_button(const char *name, const seen_t *b)
{
    if (b->other) {
        ck(name, 0);
    } else if (b->screen) {
        ck(name, 1);
    } else {
        skip(name);
    }
}

/*
 * A screen event that came in the window after another one: a quick second
 * press. The next step takes it instead of waiting.
 */
static pip_event_t held_screen;
static int held_valid;
static int32_t last_screen;     /* the state of the last screen event the ROM saw */
static int pair_missed;         /* a step of the pair got no event or the wrong state */

static int is_screen(const pip_event_t *ev)
{
    return ev->type == PIP_EV_SYSTEM && ev->code == PIP_SYSEV_SCREEN;
}

/*
 * Waits for a PIP_SYSEV_SCREEN event and checks its state. Button and
 * screen events go in *b. Returns 1 when the state was right, 0 when it was
 * wrong or nothing came.
 */
static int wait_screen(const char *name, int32_t want, seen_t *b)
{
    pip_event_t ev;
    int32_t start = pip_ticks_ms();
    int got = 0;

    if (held_valid) {
        ev = held_screen;
        held_valid = 0;
        got = 1;
    }
    while (!got && next_event(&ev, start, PROMPT_MS)) {
        note_button(&ev, b);
        got = is_screen(&ev);
        if (got) {
            last_screen = ev.value;
        }
    }
    if (!got) {
        pair_missed = 1;
        skip(name);
        return 0;
    }
    pair_missed |= ev.value != want;
    ck_eq(name, ev.value, want);
    got = ev.value == want;
    start = pip_ticks_ms();
    while (next_event(&ev, start, AFTER_MS)) {
        note_button(&ev, b);
        if (is_screen(&ev)) {
            last_screen = ev.value;
        }
        if (is_screen(&ev) && !held_valid) {
            held_screen = ev;
            held_valid = 1;
        }
    }
    return got;
}

/*
 * The marker alone: the screen hides what the ROM would show. This is the
 * second step of a pair. The first step drained, so a screen event queued
 * since then is the person's answer to this step: it stays. The first one
 * goes where wait_screen looks first, after a kept event from the window.
 * Other events are dropped once *b has them.
 */
static void prompt_hidden(const char *name, seen_t *b)
{
    pip_event_t ev;
    int i;

    for (i = 0; i < 256 && pip_poll_event(&ev) == 1; i++) {
        note_button(&ev, b);
        if (is_screen(&ev)) {
            last_screen = ev.value;
        }
        if (is_screen(&ev) && !held_valid) {
            held_screen = ev;
            held_valid = 1;
        }
    }
    pip_printf("@RC stage=conform ev=prompt name=%s\n", name);
}

/*
 * After a pair of screen steps the ROM always turns the screen on: a kernel
 * may change the display and fail to send the event. power does nothing to
 * a screen that is on and sends no event. The marker comes only when the
 * last state seen is not on or a step of the pair got no event or the wrong
 * state. The kept second press belongs to this pair only.
 */
static void screen_back_on(const char *after)
{
    held_valid = 0;
    (void)pip_power(PIP_POWER_SCREEN_ON);
    if (last_screen != PIP_SCREEN_ON || pair_missed) {
        pip_printf("@RC stage=conform ev=screen_on name=%s\n", after);
    }
    last_screen = PIP_SCREEN_ON;
    pair_missed = 0;
    drain_events();
}

/*
 * The second step of a pair, when the first one saw its screen change.
 * Otherwise the screen still shows the first prompt, and a late first press
 * would be judged as this step's: it is SKIP at once.
 */
static void second_step(int first_ok, const char *name, int32_t want, seen_t *b)
{
    if (!first_ok) {
        skip(name);
        return;
    }
    prompt_hidden(name, b);
    wait_screen(name, want, b);
}

/*
 * The flashlight button and a power click: each sends the new screen state.
 * light_no_button and power_no_button come after their pair: a button event
 * in either step fails them, also when the first step got no screen event.
 */
static void ask_screen(void)
{
    seen_t light = { 0 }, power = { 0 };
    int ok;

    held_valid = 0;
    last_screen = PIP_SCREEN_ON;
    pair_missed = 0;
    /* The first step of a pair drains: a stale event from before the prompt
     * must not answer it. The second step keeps every screen event. */
    prompt_full("light_on", "Press the flashlight button.", "The screen turns white.",
                "Then press it again.", "Other controls are ignored.", NULL, 0, NULL, NULL);
    ok = wait_screen("light_on", PIP_SCREEN_LIGHT, &light);
    second_step(ok, "light_off", PIP_SCREEN_ON, &light);
    ck_no_button("light_no_button", &light);
    screen_back_on("light_off");
    prompt_full("power_off", "Press the power button briefly.", "The screen goes dark.",
                "Press it again to go on.", "Do not hold it: a hold halts.", NULL, 0, NULL, NULL);
    ok = wait_screen("power_off", PIP_SCREEN_OFF, &power);
    second_step(ok, "power_on", PIP_SCREEN_ON, &power);
    ck_no_button("power_no_button", &power);
    screen_back_on("power_on");
}

#define CANCEL_LATE_MS 150   /* the tape polls every 50 ms: it may note a turn late */

/*
 * cancel_delay: from the turn the tape saw to the return of the launch.
 * The tape wrote TURN_NONE to TURN_SAVE at its start, which the ROM had
 * removed before the launch, then the turn's ticks_ms. TURN_NONE left
 * means the kernel ended the tape at its first call after the turn: FAIL
 * with got 0. SKIP when the launch did not end by the mode or the save is
 * missing, as on a card that cannot be written.
 */
static void ck_cancel_delay(int32_t rc, int32_t back)
{
    int32_t first = TURN_NONE, d;

    if (rc != -PIP_ECANCELED || pip_read_save(TURN_SAVE, &first, sizeof(first)) !=
                                    (int32_t)sizeof(first)) {
        skip("cancel_delay");
        return;
    }
    d = first == TURN_NONE ? 0 : elapsed_ms(first, back);
    ck_res("cancel_delay",
           d >= PIP_MODE_EXIT_MS - CANCEL_LATE_MS && d < 2 * PIP_MODE_EXIT_MS + CANCEL_LATE_MS
               ? R_PASS : R_FAIL,
           1, d, PIP_MODE_EXIT_MS);
}

/*
 * The tape draws its own prompt and prints its marker. A new position ends
 * it 1000 ms later: holo_launch returns -PIP_ECANCELED. A tape not ended
 * exits after 30 s and tells whether a mode event came while it ran.
 * TAPE_MODE_NONE: nobody turned the selector while its code ran, even if
 * the position changed in the load, which starts no time; the checks are
 * SKIP. TAPE_MODE_SEEN: the kernel failed to end the tape; the checks run.
 */
static void ask_tape_mode(void)
{
    int32_t rc, m, back;

    (void)pip_save_delete(TURN_SAVE);   /* no value from an earlier run */
    drain_events();
    rc = pip_holo_launch(TAPE_FILE, "mode");
    back = pip_ticks_ms();
    m = pip_read_mode();
    if (rc == TAPE_MODE_NONE) {
        cur_call = "holo_launch";
        skip("launch_canceled");
        cur_call = "holo_last_status";
        skip("last_canceled");
        cur_call = "holo_launch";
        skip("cancel_delay");
        cur_call = "read_mode";
        skip("mode_after_tape");
        (void)pip_save_delete(TURN_SAVE);
        return;
    }
    cur_call = "holo_launch";
    ck_eq("launch_canceled", rc, -PIP_ECANCELED);
    cur_call = "holo_last_status";
    ck_eq("last_canceled", pip_holo_last_status(), -PIP_ECANCELED);
    cur_call = "holo_launch";
    ck_cancel_delay(rc, back);
    (void)pip_save_delete(TURN_SAVE);
    cur_call = "read_mode";
    ck_res("mode_after_tape", m >= 0 && m < PIP_MODE_COUNT ? R_PASS : R_FAIL, 1, m, 0);
}

/* The control checks after the dials, in the order skip_all() reports them. */
static const struct {
    const char *name;
    const char *call;
} controls[] = {
    { "push_click", "wait_event" },
    { "push_long", "wait_event" },
    { "push_long_time", "wait_event" },
    { "push_long_release", "wait_event" },
    { "mode_stat", "read_mode" },
    { "mode_inv", "read_mode" },
    { "mode_data", "read_mode" },
    { "mode_map", "read_mode" },
    { "mode_radio", "read_mode" },
    { "volume_up", "sound_level" },
    { "volume_no_dial", "wait_event" },
    { "volume_down", "sound_level" },
    { "light_on", "wait_event" },
    { "light_off", "wait_event" },
    { "light_no_button", "wait_event" },
    { "power_off", "wait_event" },
    { "power_on", "wait_event" },
    { "power_no_button", "wait_event" },
    { "launch_canceled", "holo_launch" },
    { "last_canceled", "holo_last_status" },
    { "cancel_delay", "holo_launch" },
    { "mode_after_tape", "read_mode" },
};

/*
 * A yes or no question about a sound. The prompt shows first, then the
 * sound starts. A yes or a no answers; a turn plays the sound again
 * and starts the wait over.
 */
static void ask_heard(const char *name, const char *l1, void (*play)(void))
{
    int32_t start;
    pip_event_t ev;
    int a;

    prompt_full(name, l1, "Did you hear it?", HINT_AGAIN, HINT_YES_NO, NULL, 0, NULL, play);
    start = pip_ticks_ms();
    while (next_event(&ev, start, PROMPT_MS)) {
        a = answer_of(&ev);
        if (a == ANS_PREV || a == ANS_NEXT) {
            play();
            start = pip_ticks_ms();
        } else if (a == ANS_YES || a == ANS_NO) {
            pip_audio_stop();
            ck(name, a == ANS_YES);
            return;
        }
    }
    pip_audio_stop();
    skip(name);
}

void draw_scene(void)
{
    static const int16_t tri[] = { 230, 130, 290, 130, 260, 80 };
    pip_arc_t circle = { 80, 100, 40, 0, 360, PIP_ARC_OUTLINE };

    pip_clear(0);
    pip_set_color(fg, PIP_COLOR_NONE);
    pip_rect_xywh(0, 0, PIP_SCREEN_W, PIP_SCREEN_H, PIP_RECT_OUTLINE);
    pip_arc(&circle);
    pip_rect_xywh(140, 80, 50, 50, PIP_RECT_FILLED);
    pip_polyline(tri, 3, 1);
    pip_draw_line(10, 150, 309, 150);
    pip_draw_text(8, 8, "Is the picture right?", 1);
    pip_set_color(dim, PIP_COLOR_NONE);
    pip_draw_text(8, 156, "A frame, a circle, a filled square", 1);
    pip_draw_text(8, 172, "and a triangle above one line.", 1);
    pip_draw_text(8, 196, HINT_YES_NO, 1);
    pip_draw_text(8, 214, "No answer in 30 s: SKIP", 1);
}

static void ask_picture(void)
{
    int a;

    draw_scene();
    drain_events();
    pip_present();
    pip_printf("@RC stage=conform ev=prompt name=picture_right\n");
    do {
        a = wait_answer(PROMPT_MS);
    } while (a != ANS_YES && a != ANS_NO && a != ANS_TIMEOUT);
    if (a == ANS_TIMEOUT) {
        skip("picture_right");
    } else {
        ck("picture_right", a == ANS_YES);
    }
}

static const pip_note_t tune[] = {
    { 392, 200 }, { 523, 200 }, { 659, 200 }, { 784, 400 },
    { PIP_NOTE_REST, 200 }, { 392, 200 }, { 523, 200 }, { 659, 200 }, { 784, 400 },
};
static uint8_t pcm[8000];
static uint8_t chain[8000];

static void play_tone(void)
{
    pip_tone(440, 3000);
}

static void play_tune(void)
{
    pip_play_seq(tune, sizeof(tune) / sizeof(tune[0]));
}

static void play_sample(void)
{
    pip_sample(pcm, sizeof(pcm));
}

/* One sound in two halves: the second waits in the queue and follows with no gap. */
static void play_chain(void)
{
    pip_sample(chain, sizeof(chain) / 2);
    pip_sample_queue(chain + sizeof(chain) / 2, sizeof(chain) / 2);
}

#define INTRO_MS 600000u   /* the intro waits 10 minutes, then the part is SKIP */

/*
 * Says what comes next and waits. Returns 1 for a yes, 0 for a no or no
 * answer: the whole interactive part is then SKIP. Other answers are
 * ignored.
 */
static int intro(void)
{
    int a;

    prompt_draw("Next: the knob, three dials,",
                "the mode selector, the volume wheel,",
                "two buttons, four sounds, a picture.", NULL);
    pip_draw_text(8, 140, "Each step waits 30 s, then is SKIP.", 1);
    pip_set_color(fg, PIP_COLOR_NONE);
    pip_draw_text(8, 160, HINT_START, 1);
    pip_set_color(dim, PIP_COLOR_NONE);
    pip_draw_text(8, 204, "No answer in 10 min: all SKIP", 1);
    drain_events();
    pip_present();
    pip_printf("@RC stage=conform ev=intro\n");
    do {
        a = wait_answer(INTRO_MS);
    } while (a != ANS_TIMEOUT && a != ANS_YES && a != ANS_NO);
    pip_printf("@RC stage=conform ev=intro_answer start=%d\n", a == ANS_YES);
    return a == ANS_YES;
}

/* The fixed checks after the buttons and the dials, with their calls. */
static const struct {
    const char *name;
    const char *call;
} fixed[] = {
    { "heard_tone", "tone" },
    { "heard_tune", "play_seq" },
    { "heard_sample", "sample" },
    { "heard_chain", "sample_queue" },
    { "picture_right", "present" },
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

/* Every interactive check is SKIP, in the order the prompts would ask. */
static void skip_all(void)
{
    unsigned i;

    for (i = 0; i < COUNT(buttons); i++) {
        cur_call = "wait_event";
        skip(buttons[i].name);
        cur_call = "read_buttons";
        skip(buttons[i].state);
        skip(buttons[i].clear);
    }
    cur_call = "read_dial";
    for (i = 0; i < COUNT(dials); i++) {
        skip(dials[i].cw);
        skip(dials[i].cw_pos);
        skip(dials[i].ccw);
        skip(dials[i].ccw_pos);
    }
    for (i = 0; i < COUNT(controls); i++) {
        cur_call = controls[i].call;
        skip(controls[i].name);
    }
    for (i = 0; i < COUNT(fixed); i++) {
        cur_call = fixed[i].call;
        skip(fixed[i].name);
    }
}

void run_interactive(void)
{
    pip_gfx_info_t gi;
    unsigned i;

    if (pip_gfx_info(&gi) == 0) {
        fg = gi.fg_default;
    }
    dim = (fg >> 1) & 0x7F7F7Fu;
    if (auto_mode || !intro()) {
        skip_all();
        return;
    }
    cur_call = "wait_event";
    for (i = 0; i < COUNT(buttons); i++) {
        ask_button((int)i);
    }
    cur_call = "read_dial";
    for (i = 0; i < COUNT(dials); i++) {
        ask_dial((int)i, 1);
        ask_dial((int)i, -1);
    }
    cur_call = "wait_event";
    ask_click();
    ask_long();
    cur_call = "read_mode";
    ask_modes();
    ask_volumes();
    cur_call = "wait_event";
    ask_screen();
    ask_tape_mode();

    cur_call = fixed[0].call;
    ask_heard(fixed[0].name, "A 440 Hz tone plays for 3 s.", play_tone);
    cur_call = fixed[1].call;
    ask_heard(fixed[1].name, "A short rising tune plays twice.", play_tune);
    cur_call = fixed[2].call;
    for (i = 0; i < sizeof(pcm); i++) {
        /* A 250 Hz square wave for 1 s, then the same at 500 Hz below. */
        pcm[i] = (uint8_t)(((i / (i < 4000 ? 16u : 8u)) & 1) ? 176 : 80);
    }
    ask_heard(fixed[2].name, "A low buzz, then a higher one, plays.", play_sample);
    cur_call = fixed[3].call;
    for (i = 0; i < sizeof(chain); i++) {
        /* A 250 Hz square wave for 1 s: 32 bytes a period, so the halves meet on an edge. */
        chain[i] = (uint8_t)(((i / 16u) & 1) ? 176 : 80);
    }
    ask_heard(fixed[3].name, "One buzz in two halves, no click.", play_chain);
    cur_call = fixed[4].call;
    ask_picture();
}
