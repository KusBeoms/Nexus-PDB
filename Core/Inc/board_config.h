#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/* Nexus PDB settings. Voltages are in mV and times in ms. */

/* 0 keeps the 12V output off whatever the state machine decides. */
#define PDB_ENABLE_12V_OUTPUT 0

#define PDB_FW_VERSION        "1.0.0"
#define PDB_I2C_ADDRESS       0x67u /* 7-bit */

/* Resistor dividers: 140k/20k, 140k/20k, 10k/10k */
#define RATIO_BT              8u
#define RATIO_12V             8u
#define RATIO_5V              2u

/* Per-channel calibration, 1000 = 1.000 */
#define GAIN_BT               1000u
#define GAIN_12V              1000u
#define GAIN_5V               1000u

/* Measurements outside this supply range, or older than this, are not trusted. */
#define VDDA_MIN_MV           3000u
#define VDDA_MAX_MV           3600u
#define ADC_STALE_MS          100u

#define PG_DEBOUNCE_MS        200u

/* 4-cell battery: 13.2V = 3.3V/cell, 12.0V = 3.0V/cell */
#define BT_PRESENT_MV         5000u
#define BT_LOW_MV             13200u
#define BT_LOW_MS             2000u
#define BT_CRITICAL_MV        12000u
#define BT_CRITICAL_MS        100u
#define BT_RECOVER_MV         14000u
#define BT_RECOVER_MS         2000u

/* 12V output */
#define ON_STABLE_MS          1000u /* conditions must hold this long before turning on */
#define V12_SETTLE_MS         100u /* undervoltage is ignored this long after turning on */
#define V12_MIN_MV            10800u
#define V12_UV_MS             50u
#define V12_MAX_MV            13200u
#define V12_OV_MS             20u
#define V12_MAX_RETRY         3u
#define V12_GOOD_MS           10000u /* running this long forgets earlier failures */

#define WDT_MAX_RESETS        3u
#define WDT_GOOD_MS           60000u

/* Without a battery the charger pulses CHRG at about 10Hz. */
#define CHG_PULSE_WINDOW_MS   2000u
#define CHG_PULSE_COUNT       3u
#define CHG_STABLE_MS         200u

#define I2C_TIMEOUT_MS        100u

#endif
