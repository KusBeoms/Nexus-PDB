#ifndef FAULT_GUARD_H
#define FAULT_GUARD_H

#include <stdint.h>

#include "pdb_types.h"

/* Cuts the 12V output, then waits for the watchdog to reset the MCU.
   Safe to call from any fault handler, even before peripherals are set up. */
void fault_halt(void) __attribute__((noreturn));

/* Call once at boot. Returns the number of consecutive watchdog resets;
   power-on, NRST and software resets start the count from zero. */
uint8_t fault_guard_boot(void);

/* A latched fault and a user's `12v off` are kept across watchdog resets. Saving is allowed
   at any time after fault_guard_boot, which forgets both after any other kind of reset. */
void fault_guard_save_fault(pdb_fault_t fault);
pdb_fault_t fault_guard_saved_fault(void);
void fault_guard_save_inhibit(bool inhibit);
bool fault_guard_saved_inhibit(void);

/* Forgets earlier watchdog resets. */
void fault_guard_clear(void);

#endif
