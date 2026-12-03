/* First, so its stage name wins over the default of robco/exc.h. */
#include "robco_config.h"

#include <robco/exc.h>
#include <robco/klibc.h>
#include <robco/rng.h>

#include "sysabi.h"

uint32_t pipos_version_pack(unsigned major, unsigned minor, unsigned patch)
{
    return ((uint32_t)(major & 0xffffu) << 16) | ((uint32_t)(minor & 0xffu) << 8) |
           (uint32_t)(patch & 0xffu);
}

void pipos_startup_rom(pipos_startup_t *s)
{
    k_memset(s, 0, sizeof(*s));
    s->abi_version = PIP_ABI_VERSION;
    s->size = sizeof(*s);
    s->heap_base = PIP_ROM_HEAP_BASE;
    s->heap_size = PIP_ROM_HEAP_SIZE;
    s->stack_top = PIP_ROM_STACK_TOP;
    s->kind = PIP_KIND_ROM;
}

void pipos_mem_info_rom(pip_mem_info_t *m)
{
    m->heap_base = PIP_ROM_HEAP_BASE;
    m->heap_size = PIP_ROM_HEAP_SIZE;
    m->stack_top = PIP_ROM_STACK_TOP;
    m->stack_size = PIP_STACK_SIZE;
}

void pipos_sys_info_fill(pip_sys_info_t *s, uint32_t pipos_version, uint32_t board_rev,
                         uint32_t soc, uint32_t mem_size, uint32_t hw_flags,
                         uint32_t start_flags)
{
    k_memset(s, 0, sizeof(*s));
    s->size = sizeof(*s);
    s->abi_version = PIP_ABI_VERSION;
    s->pipos_version = pipos_version;
    s->board_rev = board_rev;
    s->soc = soc;
    s->mem_size = mem_size;
    s->hw_flags = hw_flags;
    s->start_flags = start_flags;
}

uint32_t pipos_hw_flags(int rtc_present, int audio_ok, int tape_slot, int rest_mid, int controls)
{
    return (rtc_present ? PIP_HW_RTC : 0u) | (audio_ok ? PIP_HW_AUDIO : 0u) |
           (tape_slot ? PIP_HW_TAPE : 0u) | (audio_ok && rest_mid ? PIP_HW_AUDIO_MID : 0u) |
           (controls ? PIP_HW_CONTROLS : 0u);
}

char pipos_log_char(char c)
{
    unsigned char u = (unsigned char)c;

    if ((u >= 0x20 && u < 0x7f) || c == '\n' || c == '\t') {
        return c;
    }
    return '?';
}

long pipos_str_check(long strnlen_result, int whole_range_ok)
{
    if (strnlen_result >= 0) {
        return strnlen_result;
    }
    /* All the bytes were readable, so no NUL; otherwise a byte was outside. */
    return whole_range_ok ? -PIP_EINVAL : -PIP_EFAULT;
}

int32_t pipos_sleep_check(uint32_t ms)
{
    return ms > 0x7fffffffu ? -PIP_ERANGE : 0;
}

uint64_t pipos_sleep_deadline_us(uint64_t now_us, uint32_t ms)
{
    return now_us + (uint64_t)ms * 1000u;
}

int32_t pipos_rand(pipos_rng_read_t read)
{
    uint32_t v;

    if (read(&v, PIPOS_RAND_LIMIT_US) != 0) {
        return -PIP_EIO;
    }
    return (int32_t)(v & 0x7fffffffu);
}

uint32_t pipos_rng_boot_step_us(uint64_t start_us, uint64_t now_us)
{
    uint64_t used = now_us > start_us ? now_us - start_us : 0;
    uint64_t left;

    if (used >= RNG_TIMEOUT_US) {
        return 0;
    }
    left = RNG_TIMEOUT_US - used;
    return left < PIPOS_RNG_BOOT_STEP_US ? (uint32_t)left : PIPOS_RNG_BOOT_STEP_US;
}

int pipos_rng_boot_done(int rc, uint32_t step_us, uint64_t before_us,
                        uint64_t after_us)
{
    if (rc != RNG_ERR_TIMEOUT || step_us == 0) {
        return 1;
    }
    /* The read guard ended a step on a stopped timer: no step will end. */
    return after_us <= before_us;
}

const char *pipos_fault_reason(unsigned type)
{
    switch (type) {
    case ROBCO_EXC_UNDEF: return "undef";
    case ROBCO_EXC_PABT:  return "prefetch_abort";
    case ROBCO_EXC_DABT:  return "data_abort";
    case ROBCO_EXC_SVC:   return "thumb_svc";
    default:              return "other";
    }
}

int pipos_fault_line(unsigned type, uint32_t pc, char *buf, size_t size)
{
    const char *what;

    switch (type) {
    case ROBCO_EXC_UNDEF: what = "UNDEFINED INSTRUCTION"; break;
    case ROBCO_EXC_PABT:  what = "PREFETCH ABORT"; break;
    case ROBCO_EXC_DABT:  what = "DATA ABORT"; break;
    case ROBCO_EXC_SVC:   what = "SYSTEM CALL IN THUMB STATE"; break;
    default:              what = "FAULT"; break;
    }
    return k_snprintf(buf, size, "ROM(1) %s AT 0x%08X", what, (unsigned)pc);
}

int32_t pipos_exit_status(int code)
{
    return (int32_t)((unsigned)code & 0xffu);
}
