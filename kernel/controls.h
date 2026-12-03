/*
 * The rules of the control layout as pure functions: the list
 * push, the three screen states, the flashlight and power buttons, the
 * volume wheel, the mode selector and the development keys.
 * State lives in structs the caller owns. Times are on the tick_ms()
 * clock, wrap at 2^32 and compare by their signed difference.
 * The caller feeds every waiting key event before it calls a _poll
 * function, and passes as a key's stamp the time of the first read that
 * showed the key in its new state.
 * The host tests drive these rules directly.
 */
#ifndef PIPOS_CONTROLS_H
#define PIPOS_CONTROLS_H

#include <stdint.h>

#include <pipos/abi.h>
#include <robco/input.h>

#define PIPOS_CTL_DIAL_VOLUME   3       /* the library dial index of the volume wheel: never a dial of the ABI */
#define PIPOS_CTL_MODE_NONE     (-1)    /* no position taken since boot */
#define PIPOS_CTL_PUSH_OUT_MAX  2       /* events one key value of the push can make */
#define PIPOS_CTL_TAP_OUT_MAX   3       /* events a synthetic tap can make */

/* The owners of a press of the push that are no library source. */
#define PIPOS_CTL_OWNER_NONE    0xFFu   /* the push is up */
#define PIPOS_CTL_OWNER_FOUND   0xFEu   /* the lost-press repair: the source is not known */
#define PIPOS_CTL_OWNER_HOLD    0xFDu   /* a development key for a long push */
#define PIPOS_CTL_OWNER_KEY     0xFCu   /* a development key for a tap */

/* The list push. */
typedef struct pipos_ctl_ev {
    int32_t value;      /* PIP_EV_RELEASE, PIP_EV_PRESS, PIP_EV_LONG or PIP_EV_CLICK */
    uint32_t time_ms;
} pipos_ctl_ev_t;

typedef struct pipos_ctl_push {
    uint8_t down;       /* a press is in progress */
    uint8_t long_sent;  /* its PIP_EV_LONG went out */
    uint8_t dead;       /* it was down at an image start or end: it sends nothing more */
    uint8_t key_hold;   /* a development key holds it: see pipos_ctl_push_hold() */
    uint8_t owner;      /* who started the press: an INPUT_SRC_* or a PIPOS_CTL_OWNER_* */
    uint32_t press_ms;  /* the stamp of the press */
} pipos_ctl_push_t;

void pipos_ctl_push_init(pipos_ctl_push_t *p);

/*
 * One key value of the push with its stamp. Writes the events to send in
 * order and returns how many: 0, 1 or 2. A press ends as a click or as a
 * long push, never both. The spec has no rule for a lost push, since it
 * sits on a pin of the board: INPUT_LOST ends the press and sends nothing.
 * A long push found at a release that no poll saw first goes out before
 * the release, both with the release's stamp. A press has one owner:
 * source, the library source that started it. While the push is down, a
 * press from any source does nothing, and a release or a loss ends it only
 * from its owner. A press found by pipos_ctl_push_found() has no known
 * owner: the first release or loss from any source ends it. Nothing here
 * ends a synthetic hold.
 */
unsigned pipos_ctl_push_key(pipos_ctl_push_t *p, unsigned source, int32_t value, uint32_t t_ms,
                            uint32_t long_push_ms, pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX]);

/*
 * A development key that stands for a long push: a press that the push
 * owns as a synthetic hold, so read_buttons shows it. Does nothing while
 * the push is down. Library events never end the hold: it ends by its own
 * time, with its long push and its release, see pipos_ctl_push_tick().
 */
unsigned pipos_ctl_push_hold(pipos_ctl_push_t *p, uint32_t t_ms, uint32_t long_push_ms,
                             pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX]);

/*
 * A development key that stands for a tap: a press and a release at
 * t_ms, so PIP_EV_PRESS, PIP_EV_RELEASE and PIP_EV_CLICK. Skipped whole
 * while any push is in progress, as a synthetic hold is.
 */
unsigned pipos_ctl_push_tap(pipos_ctl_push_t *p, uint32_t t_ms, uint32_t long_push_ms,
                            pipos_ctl_ev_t out[PIPOS_CTL_TAP_OUT_MAX]);

/*
 * Time passed with no key event. Writes at most one event, returns 0 or 1.
 * A long push is stamped now_ms, the time it is found: the press plus the
 * hold time when the poll comes then, later when it comes late.
 */
unsigned pipos_ctl_push_poll(pipos_ctl_push_t *p, uint32_t now_ms, uint32_t long_push_ms,
                             pipos_ctl_ev_t *out);

/*
 * The push is up in the library, but its release never reached the
 * kernel: the library's queue dropped it. Ends the press with a
 * PIP_EV_RELEASE stamped t_ms, or with nothing when the push is dead.
 * Never a long push, since the release time is unknown. The spec has no
 * rule for it, so no click either. Writes at most one event.
 */
unsigned pipos_ctl_push_gone(pipos_ctl_push_t *p, uint32_t t_ms, pipos_ctl_ev_t *out);

/*
 * The push is down in the library, but its press never reached the
 * kernel: the library's queue dropped it. Takes a press stamped t_ms, the
 * time the kernel notices, and from there the push goes on as any press.
 * Does nothing while the push is down, so a synthetic hold or a dead push
 * stays as it is. Writes at most one event.
 */
unsigned pipos_ctl_push_found(pipos_ctl_push_t *p, uint32_t t_ms, pipos_ctl_ev_t *out);

/* An image start or end: a push that is down sends nothing more. */
void pipos_ctl_push_image(pipos_ctl_push_t *p);

/*
 * The repairs, run when no event waits in the library's queue. lib_down
 * is the library's held state of the push. A push down in the kernel, held
 * by no development key and up in the library ends as pipos_ctl_push_gone()
 * says. A push up in the kernel and down in the library starts as
 * pipos_ctl_push_found() says. Writes at most one event.
 */
unsigned pipos_ctl_push_repair(pipos_ctl_push_t *p, int lib_down, uint32_t t_ms,
                               pipos_ctl_ev_t *out);

/*
 * Time passed, after the waiting events and the repairs. A push up in the
 * library and held by no development key gets no long push by time: its
 * release waits in the queue or was dropped. A synthetic hold releases
 * right after its long push. Writes at most two events.
 */
unsigned pipos_ctl_push_tick(pipos_ctl_push_t *p, int lib_down, uint32_t now_ms,
                             uint32_t long_push_ms, pipos_ctl_ev_t out[PIPOS_CTL_PUSH_OUT_MAX]);

/*
 * An image start or end, with no image running, after the waiting input
 * was taken. A synthetic hold ends, the repairs run, then a push still
 * down is dead for the next image. The events go to no image.
 */
void pipos_ctl_push_image_change(pipos_ctl_push_t *p, int lib_down, uint32_t t_ms,
                                 uint32_t long_push_ms);

/* The three screen states. */
enum {
    PIPOS_CTL_BY_LIGHT,         /* a press of the flashlight button */
    PIPOS_CTL_BY_POWER_CLICK,   /* a power click */
    PIPOS_CTL_BY_POWER_OFF,     /* power with op 2 */
    PIPOS_CTL_BY_POWER_ON,      /* power with op 3 */
};

/* The state after cause. A bad state or cause returns state. */
unsigned pipos_ctl_screen_next(unsigned state, unsigned cause);

/* 1 when the image hears of the change: the two buttons. */
int pipos_ctl_screen_event(unsigned cause);

/* The flashlight acts at its press only: 1 for INPUT_PRESS. */
int pipos_ctl_light_key(int32_t value);

enum { PIPOS_CTL_POWER_NONE, PIPOS_CTL_POWER_CLICK, PIPOS_CTL_POWER_HALT };

typedef struct pipos_ctl_power {
    uint8_t down;       /* a press is in progress */
    uint8_t key_hold;   /* a development key holds it: see pipos_ctl_power_hold() */
    uint8_t owner;      /* who started the press: an INPUT_SRC_* or a PIPOS_CTL_OWNER_* */
    uint32_t press_ms;  /* the stamp of the press */
} pipos_ctl_power_t;

void pipos_ctl_power_init(pipos_ctl_power_t *p);

/*
 * One key value of the power button from source. A press has one owner,
 * as a press of the push has: a press while the button is down does
 * nothing, and a release or a loss acts only from the owner, or from any
 * source for a found press. A release is a click when power_hold_ms is 0
 * or the press lasted less than it. A release held power_hold_ms or more
 * that no poll saw does nothing: the kernel cannot know how long the
 * button was down, and a halt cannot be undone. The spec has no rule for
 * it. INPUT_LOST ends the press with no click and no halt.
 */
unsigned pipos_ctl_power_key(pipos_ctl_power_t *p, unsigned source, int32_t value, uint32_t t_ms,
                             uint32_t power_hold_ms);

/* A development key for a click: CLICK, or nothing while the button is down. */
unsigned pipos_ctl_power_tap(pipos_ctl_power_t *p, uint32_t t_ms);

/*
 * A development key for a hold. With a hold time of 0 it is a click at
 * once. Else a press owned by PIPOS_CTL_OWNER_HOLD that library events
 * never end: it ends in a halt, see pipos_ctl_power_tick(). Nothing while
 * the button is down.
 */
unsigned pipos_ctl_power_hold(pipos_ctl_power_t *p, uint32_t t_ms, uint32_t power_hold_ms);

/*
 * The repairs, run when no event waits in the library's queue. lib_down
 * is the library's held state of the button. A press down in the kernel,
 * held by no development key and up in the library lost its release: it
 * ends with no click and no halt. A button up in the kernel and down in
 * the library lost its press: a press starts at t_ms, owned by
 * PIPOS_CTL_OWNER_FOUND, and its hold counts from there.
 */
void pipos_ctl_power_repair(pipos_ctl_power_t *p, int lib_down, uint32_t t_ms);

/* HALT once the button is held power_hold_ms, unless that is 0. */
unsigned pipos_ctl_power_poll(pipos_ctl_power_t *p, uint32_t now_ms, uint32_t power_hold_ms);

/*
 * Time passed, after the waiting events and the repairs: as
 * pipos_ctl_power_poll(). A button up in the library and held by no
 * development key never halts by time: its release waits in the queue or
 * was dropped.
 */
unsigned pipos_ctl_power_tick(pipos_ctl_power_t *p, int lib_down, uint32_t now_ms,
                              uint32_t power_hold_ms);

/* The answers of pipos_ctl_power_wait(). */
enum { PIPOS_CTL_WAIT_KEEP, PIPOS_CTL_WAIT_STOP, PIPOS_CTL_WAIT_RESTART };

/*
 * The wait after a halt by the button, asked at each poll. press_ms is
 * the stamp of the first press, readable is 0 once the expander is lost,
 * down is the button's state now. STOP when the restart is off, that is
 * power_hold_ms or power_restart_ms is 0 or the restart is not above the
 * hold, when the button cannot be read, or when it is up. RESTART when it
 * is still down power_restart_ms after the first press. Else KEEP.
 * A lost expander never restarts. The time wraps.
 */
unsigned pipos_ctl_power_wait(uint32_t press_ms, uint32_t now_ms, uint32_t power_hold_ms,
                              uint32_t power_restart_ms, int readable, int down);

/* The input of one pass of the wait after a halt by the button. */
typedef struct {
    void (*poll)(void *ctx);       /* takes what waits in the input sources */
    int (*down)(void *ctx);        /* the library's state of the button */
    int (*readable)(void *ctx);    /* 0 once the expander is lost */
    uint32_t (*now)(void *ctx);    /* the time now, in event stamps */
    void *ctx;
} pipos_ctl_wait_src_t;

/*
 * One pass of the wait: polls the sources first, then reads the button,
 * then asks pipos_ctl_power_wait(). A release that waited in the sources
 * is in the state the decision reads. key_hold is a development key's
 * hold, which never ends.
 */
unsigned pipos_ctl_power_wait_pass(const pipos_ctl_wait_src_t *src, uint32_t press_ms,
                                   uint32_t power_hold_ms, uint32_t power_restart_ms,
                                   int key_hold);

/* The net detents since the last look, then stores total in *seen. Wraps. */
int32_t pipos_ctl_wheel_net(int32_t *seen, int32_t total);

/*
 * The wheel's look in a poll pass: 0 and *seen kept while `pending` events
 * still wait in the library's queue, else pipos_ctl_wheel_net(). An event
 * of the look takes the time now, and an older event that waits would be
 * held to that later time. A turn made meanwhile stays in the total.
 */
int32_t pipos_ctl_wheel_look(int32_t *seen, int32_t total, unsigned pending);

/*
 * Moves *master by net * step, kept in 0 to PIP_VOLUME_MAX. Returns 0 for
 * net 0, else 1, also at a limit.
 */
int pipos_ctl_volume_turn(unsigned *master, int32_t net, unsigned step);

/* 1 when a dial event goes to the image: a dial of the ABI and a value other than 0. The push has no say. */
int pipos_ctl_dial_passes(unsigned code, int32_t value);

/*
 * 1 while the kernel waits before its first image: the GPIO backend still
 * runs its stuck-line guard and waited_ms is below limit_ms.
 */
int pipos_ctl_guard_wait(int status, uint32_t waited_ms, uint32_t limit_ms);

/*
 * Stores pos and returns 1 when pos is a position of the spec and differs
 * from *kept. Positions above PIP_MODE_COUNT - 1 are ignored.
 */
int pipos_ctl_mode_take(int *kept, int32_t pos);

/*
 * The library's switch position the kernel last acted on. Returns 1 when
 * pos differs from *seen, and stores pos.
 */
int pipos_ctl_switch_seen(int *seen, int pos);

typedef struct pipos_ctl_mode_timer {
    uint8_t armed;
    uint32_t start_ms;
} pipos_ctl_mode_timer_t;

void pipos_ctl_mode_timer_reset(pipos_ctl_mode_timer_t *t);

/* A position taken while a tape runs arms the timer, once. */
void pipos_ctl_mode_timer_changed(pipos_ctl_mode_timer_t *t, int tape_running, uint32_t t_ms);

/* 1 when armed and PIP_MODE_EXIT_MS or more have passed. */
int pipos_ctl_mode_timer_due(const pipos_ctl_mode_timer_t *t, uint32_t now_ms);

/* The development keys of the serial console and the script channel. */
enum { PIPOS_CTL_ALIAS_PASS, PIPOS_CTL_ALIAS_ACT, PIPOS_CTL_ALIAS_DROP };
enum { PIPOS_CTL_TAP = 1, PIPOS_CTL_HOLD };

typedef struct pipos_ctl_alias {
    uint8_t type;       /* INPUT_EV_KEY, INPUT_EV_DIAL or INPUT_EV_SWITCH */
    uint8_t gesture;    /* a key only: PIPOS_CTL_TAP or PIPOS_CTL_HOLD, else 0 */
    uint16_t code;      /* the key code, the dial index or the switch index */
    int32_t value;      /* a dial: -1 or 1. A switch: the position. A key: 0. */
} pipos_ctl_alias_t;

/* ACT writes the control's event to *out. PASS and DROP leave it alone. */
int pipos_ctl_alias(const input_event_t *ev, pipos_ctl_alias_t *out);

#endif
