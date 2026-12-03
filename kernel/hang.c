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
