/* A tape for the runner ROM test: prints one line, then sleeps in steps
 * of 20 ms until the kernel ends it. */
#include <pipos/pip.h>

int pip_main(const pipos_startup_t *startup)
{
    (void)startup;
    pip_printf("tape: spin\n");
    for (;;) {
        pip_sleep_ms(20);
    }
}
