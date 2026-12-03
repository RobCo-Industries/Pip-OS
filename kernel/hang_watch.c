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
 *   line goes to the serial port only, best effort and bounded: a hang
 *   can come from a stalled transmit, and uart_putc() and uart_flush()
 *   wait on the port with no limit. The restart happens in every case.
 *
 * The same tick kicks the chip's watchdog when [watchdog] hardware is on.
 * pipos_hang_watch() starts it once, at the end of the boot, and
 * pipos_hang_stop() stops it at a halt. A panic masks interrupts, so the
 * kicks stop and the watchdog restarts the device about 16 s later.
 */
#include <robco/irq.h>
#include <robco/board.h>
#include <robco/klibc.h>
#include <robco/mmio.h>
#include <robco/power.h>
#include <robco/tick.h>
#include <robco/umode.h>
#include <robco/wdog.h>

#include "hang.h"
#include "pipos.h"
#include "robco_config.h"

_Static_assert(1000 % PIPOS_TICK_HZ == 0, "a tick is a whole number of milliseconds");

/*
 * The PL011 registers uart_init() sets up. The library has no call that
 * sends without waiting, so the line reads the flags itself.
 */
#define HANG_UART_OFFSET    0x201000u
#define HANG_UART_DR        0x00u
#define HANG_UART_FR        0x18u
#define HANG_FR_BUSY        (1u << 3)
#define HANG_FR_TXFF        (1u << 5)

/*
 * Register reads for the whole line and its drain. The line is under 64
 * bytes, about 6 ms at 115200 baud. One read takes well under a
 * microsecond on a Pi, so this is far more than a working port needs and
 * at most about a second when the port takes nothing.
 */
#define HANG_UART_TRIES     1000000u

static pipos_hang_t state;
static int started;

/* tick_ms() is not for IRQ context, so both sides count ticks. */
static uint32_t now_ms(void)
{
    return tick_count() * (1000u / PIPOS_TICK_HZ);
}

static int hang_uart_put(void *ctx, char c)
{
    uint32_t base = *(const uint32_t *)ctx;

    if (mmio_read(base + HANG_UART_FR) & HANG_FR_TXFF) {
        return 0;
    }
    mmio_write(base + HANG_UART_DR, (uint32_t)(unsigned char)c);
    return 1;
}

/* The ev=hang line, then a wait for the port to drain, both bounded. */
static void hang_say(unsigned what, uint32_t ms)
{
    char line[96];
    uint32_t base = board_get()->periph_base;
    uint32_t tries = HANG_UART_TRIES;

    if (base == 0) {
        return;
    }
    base += HANG_UART_OFFSET;
    k_snprintf(line, sizeof(line), "\n@RC stage=" PIPOS_STAGE " ev=hang what=%s ms=%u\n",
               pipos_hang_what_name(what), (unsigned)ms);
    (void)pipos_hang_send(line, hang_uart_put, &base, &tries);
    while (tries > 0 && (mmio_read(base + HANG_UART_FR) & HANG_FR_BUSY)) {
        tries--;
    }
}

static void hang_tick(void)
{
    unsigned what = PIPOS_HANG_RUN_KERNEL;
    uint32_t ms = 0;
    unsigned answer;

    if (pipos_hang_hw_kick(&state)) {
        (void)wdog_kick();
    }
    answer = pipos_hang_tick(&state, now_ms(), &what, &ms);

    if (answer == PIPOS_HANG_END_TAPE) {
        /* A tape that already left is past the reach of a kill: the ROM is not one. */
        if (pipos_holo_running()) {
            umode_request_kill(PIPOS_KILL_HANG);
        }
    } else if (answer == PIPOS_HANG_RESTART) {
        hang_say(what, ms);
        power_reboot();
    }
}

void pipos_hang_start(uint32_t hang_ms, int hw_watchdog)
{
    pipos_hang_init(&state, hang_ms);
    pipos_hang_hw(&state, hw_watchdog);
    if (!pipos_hang_ticks(&state)) {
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

void pipos_hang_stop(void)
{
    uint32_t irq;
    int hw;

    if (!started) {
        return;
    }
    irq = irq_save();
    pipos_hang_disarm(&state);
    hw = pipos_hang_hw_stop(&state);
    irq_restore(irq);
    if (hw) {
        wdog_stop();
    }
}

/* Main context: wdog_start() is not for an IRQ. */
static void hw_start(void)
{
    int rc = wdog_start(WDOG_TIMEOUT_MAX_MS);
    uint32_t irq;

    if (rc == 0) {
        return;
    }
    irq = irq_save();
    pipos_hang_hw_failed(&state);
    irq_restore(irq);
    /* The keys of the wdog row that are not the terminal OS's alone. */
    k_printf("@RC stage=" PIPOS_STAGE " ev=wdog result=off timeout_ms=%u\n",
             (unsigned)WDOG_TIMEOUT_MAX_MS);
}

void pipos_hang_watch(unsigned run)
{
    uint32_t irq;
    int hw;

    if (!started) {
        return;
    }
    irq = irq_save();
    pipos_hang_run(&state, run);
    if (!state.armed && state.hang_ms != 0) {
        pipos_hang_arm(&state, now_ms());
    }
    hw = pipos_hang_hw_arm(&state);
    irq_restore(irq);
    if (hw) {
        hw_start();
    }
}

void pipos_hang_sleep(void)
{
    uint32_t irq;

    if (!started) {
        return;
    }
    irq = irq_save();
    pipos_hang_disarm(&state);
    irq_restore(irq);
}
