#ifndef LAB6_C_POWER_H
#define LAB6_C_POWER_H

/** Reboot through the watchdog; remain halted if the platform does not reset. */
void power_reboot(void) __attribute__((noreturn));

#endif
