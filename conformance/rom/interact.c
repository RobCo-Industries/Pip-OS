/*
 * The interactive part: a person presses buttons, turns the dial and
 * judges sound and picture. Each prompt waits PROMPT_MS, then the check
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

/* The meaning of each button press. Any other event is no answer: -1. */
static int answer_of(const pip_event_t *ev)
{
    if (ev->type != PIP_EV_BUTTON || ev->value != PIP_EV_PRESS) {
        return -1;
    }
    switch (ev->code) {
    case PIP_BTN_SELECT:
        return ANS_YES;
    case PIP_BTN_LEFT:
        return ANS_NO;
    case PIP_BTN_UP:
        return ANS_PREV;
    case PIP_BTN_DOWN:
    case PIP_BTN_RIGHT:
        return ANS_NEXT;
    default:
        return ANS_OTHER;
    }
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

/* The position of a dial. There is one dial, so dial is not read. */
static int32_t rd_dial(int dial)
{
    (void)dial;
    return pip_read_dial();
}

/* 1 when ev is a turn of the dial. There is one dial, so dial is not read. */
static int is_dial(const pip_event_t *ev, int dial)
{
    (void)dial;
    return ev->type == PIP_EV_DIAL;
}

/*
 * Drain, read the dial, then poll: input comes in at each call, so an empty
 * queue after the read means no turn is both in the result and queued. An
 * event means a turn came in around the read: start again.
 */
static int32_t dial_baseline(int dial)
{
    pip_event_t ev;
    int32_t d;
    int i;

    for (i = 0; i < 64; i++) {
        drain_events();
        d = rd_dial(dial);
        if (pip_poll_event(&ev) != 1) {
            return d;
        }
    }
    return d;   /* the dial never stopped; the position check may be off */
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
 * the marker. With d0 not NULL, *d0 is the dial baseline taken with the
 * drain.
 */
static void prompt_full(const char *name, const char *l1, const char *l2, const char *l3,
                        const char *hint, int dial, int32_t *d0, void (*play)(void))
{
    prompt_draw(l1, l2, l3, hint);
    if (d0 != NULL) {
        *d0 = dial_baseline(dial);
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
    prompt_full(name, l1, l2, NULL, hint, dial, d0, NULL);
}

static void prompt(const char *name, const char *l1, const char *l2, const char *hint)
{
    prompt_full(name, l1, l2, NULL, hint, 0, NULL, NULL);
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
    { "btn_up", "btn_up_state", "btn_up_clear", "Press and hold UP", PIP_BTN_UP },
    { "btn_down", "btn_down_state", "btn_down_clear", "Press and hold DOWN", PIP_BTN_DOWN },
    { "btn_left", "btn_left_state", "btn_left_clear", "Press and hold LEFT", PIP_BTN_LEFT },
    { "btn_right", "btn_right_state", "btn_right_clear", "Press and hold RIGHT", PIP_BTN_RIGHT },
    { "btn_select", "btn_select_state", "btn_select_clear", "Press and hold SELECT",
      PIP_BTN_SELECT },
    { "btn_dial_press", "btn_dial_state", "btn_dial_clear", "Press and hold the dial in",
      PIP_BTN_DIAL },
    { "btn_back", "btn_back_state", "btn_back_clear", "Press and hold BACK", PIP_BTN_BACK },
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
    prompt_draw(l1, buttons[i].label, HOLD_L2, "Other buttons are ignored.");
    pip_present();
}

/*
 * Three checks. The press event comes, its stamp not after ticks_ms
 * (wait_event). read_buttons shows the button down after the press
 * (state), then up after the release (clear). A tap let go before the read
 * proves nothing: the screen asks again, until PROMPT_MS passes with no
 * hold, then state and clear are SKIP. Other buttons are ignored.
 */
static void ask_button(int i)
{
    pip_event_t ev;
    int32_t start, mask = 0;
    int code = buttons[i].code, pressed = 0, held = -1;

    prompt(buttons[i].name, buttons[i].label, HOLD_L2, "Other buttons are ignored.");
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
    prompt_draw("Now let go.", NULL, NULL, "Other buttons are ignored.");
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
    { 0, "dial_clockwise", "dial_cw_position", "dial_counter", "dial_ccw_position", "the dial" },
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
 * A yes or no question about a sound. The prompt shows first, then the
 * sound starts. A yes or a no answers; a step back plays the sound again
 * and starts the wait over.
 */
static void ask_heard(const char *name, const char *l1, void (*play)(void))
{
    int32_t start;
    pip_event_t ev;
    int a;

    prompt_full(name, l1, "Did you hear it?", HINT_AGAIN, HINT_YES_NO, 0, NULL, play);
    start = pip_ticks_ms();
    while (next_event(&ev, start, PROMPT_MS)) {
        a = answer_of(&ev);
        if (a == ANS_PREV) {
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

    prompt_draw("Next: press buttons, turn the dial,",
                "hear four sounds, judge a picture.",
                "Each step waits 30 s, then is SKIP.", NULL);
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
