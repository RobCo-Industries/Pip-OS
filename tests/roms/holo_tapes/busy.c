/* A tape for test_hang.py: prints one line, then spins with no system call. */
#include <pipos/pip.h>

int pip_main(const pipos_startup_t *startup)
{
    (void)startup;
    pip_printf("tape: busy\n");
    for (;;) {
        __asm__ volatile("");
    }
}
