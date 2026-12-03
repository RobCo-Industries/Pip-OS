/*
 * The hang rule as pure functions. The kernel keeps one stamp, the last
 * time the main context made progress, and the tick asks the rule what
 * to do. State lives in a struct the caller owns. Times are on the
 * tick_ms() clock, wrap at 2^32 and compare by their difference.
 * The same state says when the chip's watchdog starts, gets kicked and
 * stops. hang_watch.c drives it; the host tests drive it too.
 */
#ifndef PIPOS_HANG_H
#define PIPOS_HANG_H

#include <stdint.h>

/* What runs in the main context. */
#define PIPOS_HANG_RUN_KERNEL   0u      /* the kernel, with no ROM */
#define PIPOS_HANG_RUN_ROM      1u      /* the ROM, no tape */
#define PIPOS_HANG_RUN_TAPE     2u      /* a tape */

/* The answers of pipos_hang_tick(). */
#define PIPOS_HANG_NONE         0u
#define PIPOS_HANG_END_TAPE     1u      /* end the tape, with the reason hang */
#define PIPOS_HANG_RESTART      2u      /* restart the device */

typedef struct pipos_hang {
    uint32_t hang_ms;       /* the limit; 0 turns the rule off */
    uint32_t progress_ms;   /* the stamp of the last progress */
    uint32_t end_ms;        /* when the tape was told to end */
    uint8_t armed;          /* 1: the rule watches */
    uint8_t run;            /* a PIPOS_HANG_RUN_* */
    uint8_t tape_ending;    /* a tape was told to end, with no progress since */
    uint8_t hw;             /* a PIPOS_HANG_HW_* */
} pipos_hang_t;

/* The chip's watchdog, [watchdog] hardware. */
#define PIPOS_HANG_HW_OFF       0u      /* off, or its start failed */
#define PIPOS_HANG_HW_WAIT      1u      /* on, waits for the end of the boot */
#define PIPOS_HANG_HW_RUN       2u      /* started: the tick kicks it */
#define PIPOS_HANG_HW_DONE      3u      /* stopped by a halt, for good */

/* Disarmed, the kernel runs, hang_ms is the limit. */
void pipos_hang_init(pipos_hang_t *h, uint32_t hang_ms);

/* [watchdog] hardware: 1 on, 0 off. Call after pipos_hang_init(). */
void pipos_hang_hw(pipos_hang_t *h, int on);

/* 1 when the tick has work: the rule or the watchdog is on. */
int pipos_hang_ticks(const pipos_hang_t *h);

/* 1 once, at the end of the boot, when the watchdog must start now. */
int pipos_hang_hw_arm(pipos_hang_t *h);

/* The start failed: no watchdog from now on. */
void pipos_hang_hw_failed(pipos_hang_t *h);

/* 1 when the tick must kick the watchdog. */
int pipos_hang_hw_kick(const pipos_hang_t *h);

/* A halt: 1 when the watchdog runs and must stop. It never starts again. */
int pipos_hang_hw_stop(pipos_hang_t *h);

/* Starts the watch: the count starts at t_ms. */
void pipos_hang_arm(pipos_hang_t *h, uint32_t t_ms);

/* Stops the watch. Ticks answer PIPOS_HANG_NONE until the next arm. */
void pipos_hang_disarm(pipos_hang_t *h);

/* The main context made progress at t_ms. Clears a tape end. */
void pipos_hang_progress(pipos_hang_t *h, uint32_t t_ms);

/* What runs now: a PIPOS_HANG_RUN_*. */
void pipos_hang_run(pipos_hang_t *h, unsigned run);

/* A tape was told to end at t_ms. A tick answers PIPOS_HANG_END_TAPE this way too. */
void pipos_hang_tape_end(pipos_hang_t *h, uint32_t t_ms);

/*
 * The tick at t_ms. Returns a PIPOS_HANG_* answer. With PIPOS_HANG_RESTART
 * or PIPOS_HANG_END_TAPE, *what gets what ran, a PIPOS_HANG_RUN_*, and
 * *ms the milliseconds since the last progress. A tape hang answers
 * PIPOS_HANG_END_TAPE once; with no progress for hang_ms more, the
 * answer is a restart with PIPOS_HANG_RUN_TAPE.
 */
unsigned pipos_hang_tick(pipos_hang_t *h, uint32_t t_ms, unsigned *what, uint32_t *ms);

/* "kernel", "rom", "tape" or "unknown": the what= word of a marker. */
const char *pipos_hang_what_name(unsigned what);

/* Tries to send one byte. Returns 1 when it went, 0 when the port is full. */
typedef int (*pipos_hang_put_t)(void *ctx, char c);

/*
 * Sends `line` best effort, '\n' as "\r\n". Each call of `put` uses one of
 * *tries, sent or not, so it ends after at most *tries calls even when the
 * port takes nothing. Returns the bytes that went; *tries keeps the rest.
 */
uint32_t pipos_hang_send(const char *line, pipos_hang_put_t put, void *ctx, uint32_t *tries);

#endif
