#ifndef PDB_TYPES_H
#define PDB_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/* The enum numbers are I2C register values. Do not change them. */
typedef enum {
  ST_INIT = 0,
  ST_USB_ONLY,
  ST_PD,
  ST_BATTERY,
  ST_LOW_BATT,
  ST_FAULT
} pdb_state_t;

typedef enum {
  FLT_NONE = 0,
  FLT_12V_UV,
  FLT_12V_OV,
  FLT_WATCHDOG
} pdb_fault_t;

typedef enum {
  CHG_UNKNOWN = 0,
  CHG_NO_BATTERY,
  CHG_CHARGING,
  CHG_DONE,
  CHG_IDLE
} charge_state_t;

typedef struct {
  pdb_state_t state;
  pdb_fault_t fault;
  charge_state_t charge;
  bool en_12v;
  bool pd_good;
  bool inhibit;
  bool adc_valid;
  uint16_t bt_mv;
  uint16_t v12_mv;
  uint16_t v5_mv;
  uint16_t vdda_mv;
  uint8_t retry;
  uint32_t uptime_s;
} pdb_status_t;

#endif
