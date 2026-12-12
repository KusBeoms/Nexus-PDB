#ifndef STATUS_REGS_H
#define STATUS_REGS_H

#include "pdb_types.h"

/* Register map version 1. Values longer than a byte are little-endian. */
#define STATUS_REGS_SIZE 20u

void status_regs_build(uint8_t out[STATUS_REGS_SIZE], const pdb_status_t *s);

/* The register side of the I2C slave, without any hardware access. */
typedef struct {
  uint8_t live[STATUS_REGS_SIZE]; /* latest status */
  uint8_t snap[STATUS_REGS_SIZE]; /* copy taken when a read starts */
  uint8_t reg;                    /* register selected by the master */
  uint8_t pos;
  bool got_reg;
} reg_port_t;

void reg_port_init(reg_port_t *p);

/* Call with the I2C interrupts blocked. */
void reg_port_publish(reg_port_t *p, const uint8_t regs[STATUS_REGS_SIZE]);

void reg_port_begin_write(reg_port_t *p);
void reg_port_write(reg_port_t *p, uint8_t byte);
void reg_port_begin_read(reg_port_t *p);
uint8_t reg_port_read(reg_port_t *p);

#endif
