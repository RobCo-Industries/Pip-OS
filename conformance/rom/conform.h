/*
 * The conformance ROM: shared declarations.
 *
 * Every check records one result and prints one serial line:
 *   @RC stage=conform ev=check n=<n> call=<call> name=<name> result=<R>
 *       [got=<n> expected=<n>]
 * R is PASS, FAIL, SKIP or ABSENT.
 */
#ifndef CONFORM_H
#define CONFORM_H

#include <stdint.h>

#include <pipos/pip.h>

enum { R_PASS, R_FAIL, R_SKIP, R_ABSENT };

/* Addresses no image may pass to a call. */
#define BAD_KERNEL   0x00008000u                 /* kernel code */
#define BAD_STRADDLE (PIP_ROM_STACK_TOP - 4u)    /* 4 bytes in, the rest past the region */

/* The holotapes the card carries. */
#define TAPE_FILE    "CONFTAPE.HTP"
#define DATA_FILE    "CONFDATA.HTP"
#define TAPE_PATH    "/PIPBOY/HOLO/" TAPE_FILE
#define TAPE_OK      42      /* the tape's exit status when all its checks pass */
/* The exit status of the tape's "mode" when not ended. conformance/tape/main.c has the same values. */
#define TAPE_MODE_NONE 0     /* no PIP_EV_MODE came while it ran */
#define TAPE_MODE_SEEN 44    /* a PIP_EV_MODE came while it ran */
#define SAVE_NAME    "CONFTEST"
/* The tape's mode run writes TURN_NONE here at its start, then the ticks_ms
 * of the first turn it noticed, 4 bytes each time. */
#define TURN_SAVE    "CONFTURN"
#define TURN_NONE    (-1)    /* no turn noticed yet: ticks_ms is never negative */

/* 1 when nobody answers prompts: interactive checks are SKIP. */
extern int auto_mode;
/* The call the current checks belong to, for the serial line. */
extern const char *cur_call;
/* holo_last_status() before the ROM's first holo_launch. */
extern int32_t first_last_status;

/* A check that passes when ok is non-zero. */
void ck(const char *name, int ok);
/* A check that got == expected. */
void ck_eq(const char *name, int32_t got, int32_t expected);
/* A check with an explicit result. has_values adds got and expected. */
void ck_res(const char *name, int res, int has_values, int32_t got, int32_t expected);

/* Elapsed milliseconds from a to b, across the ticks_ms wrap. */
static inline int32_t elapsed_ms(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)(b - a) & 0x7FFFFFFFu);
}

/* Interactive part, in interact.c. */
void run_interactive(void);
/* Empties the event queue. */
void drain_events(void);
/* What a person answered. wait_answer() ignores every event that is no answer. */
enum { ANS_TIMEOUT = -1, ANS_YES, ANS_NO, ANS_PREV, ANS_NEXT };
/* Waits up to ms for an answer. answer_of() in interact.c maps the events. */
int wait_answer(uint32_t ms);

/* Every hint that names a control. */
#define HINT_YES_NO     "PUSH = yes    HOLD = no"
#define HINT_AGAIN      "TURN: play again"
#define HINT_START      "PUSH: start   HOLD: skip this part"
#define HINT_PAGE       "TURN: next or back   PUSH: summary"
#define HINT_SUMMARY    "TURN back or HOLD: back   PUSH: end"
#define HINT_SUMMARY_2  "TURN clockwise does nothing"
/* Draws the scene of the "is the picture right" prompt. */
void draw_scene(void);

/*
 * One check function per system call, named check_<call>. The runner's
 * table is built from PIP_SYSCALLS in abi.h, so a call added there and
 * not here fails the build.
 */
#define CONFORM_DECLARE(NAME, name) void check_##name(void);
PIP_SYSCALLS(CONFORM_DECLARE)
#undef CONFORM_DECLARE

/* Checks that belong to no single call. */
void check_unknown(void);

#endif
