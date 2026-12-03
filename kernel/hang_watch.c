/*
 * The hang rule in the kernel. One state, made from the hang_ms of the
 * settings. The main context moves the stamp: at each system call entry
 * and return, each pipos_poll(), each pass of the main loop and each
 * block transfer of the card. The tick asks the rule and acts:
 *
 * - End the tape: umode_request_kill() with PIPOS_KILL_HANG, the forced
 *   end the kill script command uses. It is safe in an IRQ. A tape that
 *   spins in USR mode ends at once; a tape inside a call ends when the
 *   call returns. sys_holo.c prints holo_kill reason=hang.
 * - Restart: the line ev=hang, then the restart of the power call. The
 *   line goes out the way pipos_panic() prints, with IRQs masked.
 */
#include <robco/irq.h>
#include <robco/klibc.h>
#include <robco/power.h>
#include <robco/tick.h>
#include <robco/uart.h>
#include <robco/umode.h>

#include "hang.h"
#include "pipos.h"
#include "robco_config.h"

_Static_assert(1000 % PIPOS_TICK_HZ == 0, "a tick is a whole number of milliseconds");

static pipos_hang_t state;
static int started;

/* tick_ms() is not for IRQ context, so both sides count ticks. */
static uint32_t now_ms(void)
{
    return tick_count() * (1000u / PIPOS_TICK_HZ);
}

static void hang_tick(void)
{
    unsigned what = PIPOS_HANG_RUN_KERNEL;
    uint32_t ms = 0;
    unsigned answer = pipos_hang_tick(&state, now_ms(), &what, &ms);

    if (answer == PIPOS_HANG_END_TAPE) {
        /* A tape that already left is past the reach of a kill: the ROM is not one. */
        if (pipos_holo_running()) {
            umode_request_kill(PIPOS_KILL_HANG);
        }
    } else if (answer == PIPOS_HANG_RESTART) {
        k_printf("\n@RC stage=" PIPOS_STAGE " ev=hang what=%s ms=%u\n",
                 pipos_hang_what_name(what), (unsigned)ms);
        uart_flush();
        power_reboot();
    }
}

void pipos_hang_start(uint32_t hang_ms)
{
    pipos_hang_init(&state, hang_ms);
    if (hang_ms == 0) {
        return;
    }
    if (tick_register(hang_tick) != 0) {
        pipos_panic("hang rule: no tick slot");
    }
    started = 1;
}

void pipos_hang_mark(void)
{
    uint32_t irq;

    if (!started) {
        return;
    }
    irq = irq_save();
    pipos_hang_progress(&state, now_ms());
    irq_restore(irq);
}

void pipos_hang_watch(unsigned run)
{
    uint32_t irq;

    if (!started) {
        return;
    }
    irq = irq_save();
    pipos_hang_run(&state, run);
    if (!state.armed) {
        pipos_hang_arm(&state, now_ms());
    }
    irq_restore(irq);
}
