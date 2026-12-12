#ifndef I2C_SLAVE_H
#define I2C_SLAVE_H

#include "pdb_types.h"

/* Read-only status over I2C1. CubeMX sets up the peripheral and the address;
   the master decides how much to read, which the HAL slave functions do not support. */
void i2c_slave_init(void);

/* Makes s visible to the next read. */
void i2c_slave_publish(const pdb_status_t *s);

/* Call from the main loop. Frees the bus if a transfer does not end. */
void i2c_slave_task(uint32_t now);

void i2c_slave_ev_irq(void);
void i2c_slave_er_irq(void);

#endif
