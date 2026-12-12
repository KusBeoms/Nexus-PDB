#ifndef FAULT_GUARD_H
#define FAULT_GUARD_H

#include <stdint.h>

/* Cuts the 12V output, then waits for the watchdog to reset the MCU.
   Safe to call from any fault handler, even before peripherals are set up. */
void fault_halt(void) __attribute__((noreturn));

/* Call once at boot. Returns the number of consecutive watchdog resets;
   power-on, NRST and software resets start the count from zero. */
uint8_t fault_guard_boot(void);

/* Forgets earlier watchdog resets. */
void fault_guard_clear(void);

#endif
