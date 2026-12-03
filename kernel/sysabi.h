/*
 * Pure pieces of the ROM runner and the system calls: no hardware, also
 * built for the host tests.
 */
#ifndef PIPOS_SYSABI_H
#define PIPOS_SYSABI_H

#include <stddef.h>
#include <stdint.h>

#include <pipos/abi.h>

/* Where the kernel puts the startup block and the umode return stub. */
#define PIPOS_ROM_STARTUP   (PIP_ROM_STACK_TOP - PIP_STACK_SIZE)
#define PIPOS_ROM_STUB      (PIPOS_ROM_STARTUP + 128u)

/* (major << 16) | (minor << 8) | patch, each part masked to its width. */
uint32_t pipos_version_pack(unsigned major, unsigned minor, unsigned patch);

/* The startup block of a ROM. */
void pipos_startup_rom(pipos_startup_t *s);

/* mem_info and sys_info contents. */
void pipos_mem_info_rom(pip_mem_info_t *m);
void pipos_sys_info_fill(pip_sys_info_t *s, uint32_t pipos_version, uint32_t board_rev,
                         uint32_t soc, uint32_t mem_size, uint32_t hw_flags,
                         uint32_t start_flags);

/*
 * sys_info's hw_flags: PIP_HW_RTC when a clock chip answered at boot,
 * PIP_HW_AUDIO when the audio driver started, PIP_HW_TAPE when the slot
 * started. PIP_HW_AUDIO_MID when the boot rest ramp reached its end, and
 * only with PIP_HW_AUDIO. PIP_HW_CONTROLS when the control expander
 * answered at boot. Every other bit is 0.
 */
uint32_t pipos_hw_flags(int rtc_present, int audio_ok, int tape_slot, int rest_mid, int controls);

/*
 * An image's exit status: the low 8 bits of the value it passed to exit
 * or returned from its entry function. Both ev=rom_exit and holo_launch use it.
 */
int32_t pipos_exit_status(int code);

/* The byte log prints for c: printable ASCII, '\n' and '\t' stay, the rest is '?'. */
char pipos_log_char(char c);

/*
 * A string's verdict from umode_strnlen_ok(ptr, size) and from
 * umode_range_ok(ptr, size, 0): the length, -PIP_EINVAL when the `size`
 * readable bytes hold no NUL, or -PIP_EFAULT. pipos_user_strlen() uses it.
 */
long pipos_str_check(long strnlen_result, int whole_range_ok);

/*
 * sleep_ms's verdict on its argument: 0, or -PIP_ERANGE when ms is above
 * 0x7FFFFFFF. A longer wait could never end: tick_ms() wraps at 2^32.
 */
int32_t pipos_sleep_check(uint32_t ms);

/*
 * When a sleep_ms of `ms` that starts at `now_us` on the 1 MHz system
 * timer may end: never before `ms` whole milliseconds passed.
 */
uint64_t pipos_sleep_deadline_us(uint64_t now_us, uint32_t ms);

/*
 * How long one rand call may wait for a word: one tick period, 10000 us
 * at 100 Hz. The main-loop work is paced by the tick, so a call that
 * holds it for one tick period adds no more than the pacing it already
 * has. After the boot check a healthy generator only makes a call wait
 * for its next word, far less than a tick. Limit 0 would be wrong: a ROM
 * that calls rand in a loop can take words faster than the generator
 * makes them, and would get -PIP_EIO from a healthy generator.
 * PIPOS_TICK_HZ comes from robco_config.h.
 */
#define PIPOS_RAND_LIMIT_US (1000000u / PIPOS_TICK_HZ)

/* The step of the boot check of the generator: at most 100 ms between polls. */
#define PIPOS_RNG_BOOT_STEP_US 100000u

/* A generator read: rng_u32_within() on the target, a fake on the host. */
typedef int (*pipos_rng_read_t)(uint32_t *out, uint32_t limit_us);

/*
 * rand: one read with the limit PIPOS_RAND_LIMIT_US. The low 31 bits of
 * the word, or -PIP_EIO for any error. No retry and no latch: the next
 * call reads again.
 */
int32_t pipos_rand(pipos_rng_read_t read);

/*
 * The next wait of the boot check, for a generator started at start_us:
 * at most PIPOS_RNG_BOOT_STEP_US, the rest of RNG_TIMEOUT_US when less
 * is left, and 0 once RNG_TIMEOUT_US has passed since the start.
 */
uint32_t pipos_rng_boot_step_us(uint64_t start_us, uint64_t now_us);

/*
 * 1 when the boot check ends after a step of step_us that returned rc,
 * with the clock read at before_us and after_us around it: on any rc but
 * RNG_ERR_TIMEOUT, on a step of 0, and on a timeout while the clock made
 * no progress. 0 to take another step.
 */
int pipos_rng_boot_done(int rc, uint32_t step_us, uint64_t before_us,
                        uint64_t after_us);

/* rom_kill reason for a ROBCO_EXC_* fault type. */
const char *pipos_fault_reason(unsigned type);

/* "ROM(1) <reason> AT 0x<pc>" for the screen. Returns the k_snprintf length. */
int pipos_fault_line(unsigned type, uint32_t pc, char *buf, size_t size);

#endif
