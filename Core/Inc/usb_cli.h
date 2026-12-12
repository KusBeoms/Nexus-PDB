#ifndef USB_CLI_H
#define USB_CLI_H

#include <stddef.h>

#include "pdb_types.h"

#define CLI_STREAM_MIN_MS 100u
#define CLI_STREAM_MAX_MS 10000u

typedef enum {
  CLI_NONE,
  CLI_STATUS,
  CLI_12V_ON,
  CLI_12V_OFF,
  CLI_FAULT_CLEAR,
  CLI_STREAM_ON,
  CLI_STREAM_OFF,
  CLI_VERSION,
  CLI_HELP,
  CLI_ERR_UNKNOWN,
  CLI_ERR_RANGE,
  CLI_ERR_TOO_LONG
} cli_cmd_t;

/* Start with all members zero. */
typedef struct {
  char line[64];
  uint8_t len;
  bool overflow;
} cli_t;

/* Returns something other than CLI_NONE only when ch ends a line.
   *arg is set for CLI_STREAM_ON. */
cli_cmd_t cli_feed(cli_t *c, char ch, uint32_t *arg);

/* Writes one status line including "\r\n". Returns its length, or 0 if it does not fit. */
int cli_format_status(char *buf, size_t n, const pdb_status_t *s);

#endif
