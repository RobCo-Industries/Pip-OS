/*
 * The hang rule: see hang.h. No hardware, no globals.
 */
#include "hang.h"

void pipos_hang_init(pipos_hang_t *h, uint32_t hang_ms)
{
    h->hang_ms = hang_ms;
    h->progress_ms = 0;
    h->end_ms = 0;
    h->armed = 0;
    h->run = PIPOS_HANG_RUN_KERNEL;
    h->tape_ending = 0;
    h->hw = PIPOS_HANG_HW_OFF;
}

void pipos_hang_hw(pipos_hang_t *h, int on)
{
    h->hw = on ? PIPOS_HANG_HW_WAIT : PIPOS_HANG_HW_OFF;
}

int pipos_hang_ticks(const pipos_hang_t *h)
{
    return h->hang_ms != 0 || h->hw != PIPOS_HANG_HW_OFF;
}

int pipos_hang_hw_arm(pipos_hang_t *h)
{
    if (h->hw != PIPOS_HANG_HW_WAIT) {
        return 0;
    }
    h->hw = PIPOS_HANG_HW_RUN;
    return 1;
}

void pipos_hang_hw_failed(pipos_hang_t *h)
{
    h->hw = PIPOS_HANG_HW_OFF;
}

int pipos_hang_hw_kick(const pipos_hang_t *h)
{
    return h->hw == PIPOS_HANG_HW_RUN;
}

int pipos_hang_hw_stop(pipos_hang_t *h)
{
    int was = h->hw == PIPOS_HANG_HW_RUN;

    if (h->hw != PIPOS_HANG_HW_OFF) {
        h->hw = PIPOS_HANG_HW_DONE;
    }
    return was;
}

void pipos_hang_arm(pipos_hang_t *h, uint32_t t_ms)
{
    h->armed = 1;
    h->progress_ms = t_ms;
    h->tape_ending = 0;
}

void pipos_hang_disarm(pipos_hang_t *h)
{
    h->armed = 0;
    h->tape_ending = 0;
}

void pipos_hang_progress(pipos_hang_t *h, uint32_t t_ms)
{
    h->progress_ms = t_ms;
    h->tape_ending = 0;
}

void pipos_hang_run(pipos_hang_t *h, unsigned run)
{
    h->run = (uint8_t)run;
}

void pipos_hang_tape_end(pipos_hang_t *h, uint32_t t_ms)
{
    h->tape_ending = 1;
    h->end_ms = t_ms;
}

unsigned pipos_hang_tick(pipos_hang_t *h, uint32_t t_ms, unsigned *what, uint32_t *ms)
{
    /* Unsigned differences stay right across the wrap of the clock. */
    uint32_t idle = t_ms - h->progress_ms;

    if (!h->armed || h->hang_ms == 0) {
        return PIPOS_HANG_NONE;
    }
    if (h->tape_ending) {
        if (t_ms - h->end_ms < h->hang_ms) {
            return PIPOS_HANG_NONE;
        }
        *what = PIPOS_HANG_RUN_TAPE;
        *ms = idle;
        return PIPOS_HANG_RESTART;
    }
    if (idle < h->hang_ms) {
        return PIPOS_HANG_NONE;
    }
    *what = h->run;
    *ms = idle;
    if (h->run == PIPOS_HANG_RUN_TAPE) {
        pipos_hang_tape_end(h, t_ms);
        return PIPOS_HANG_END_TAPE;
    }
    return PIPOS_HANG_RESTART;
}

const char *pipos_hang_what_name(unsigned what)
{
    switch (what) {
    case PIPOS_HANG_RUN_KERNEL:
        return "kernel";
    case PIPOS_HANG_RUN_ROM:
        return "rom";
    case PIPOS_HANG_RUN_TAPE:
        return "tape";
    default:
        return "unknown";
    }
}

uint32_t pipos_hang_send(const char *line, pipos_hang_put_t put, void *ctx, uint32_t *tries)
{
    uint32_t sent = 0;
    int cr_done = 0;

    while (*line != '\0' && *tries > 0) {
        char c = *line;

        if (c == '\n' && !cr_done) {
            c = '\r';
        }
        (*tries)--;
        if (!put(ctx, c)) {
            continue;
        }
        sent++;
        if (c == '\r' && *line == '\n') {
            cr_done = 1;
        } else {
            cr_done = 0;
            line++;
        }
    }
    return sent;
}
