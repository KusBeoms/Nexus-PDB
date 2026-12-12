#include "usb_cli.h"

#include <stdio.h>
#include <string.h>

static const struct {
  const char *text;
  cli_cmd_t cmd;
} commands[] = {
    {"status", CLI_STATUS},           {"12v on", CLI_12V_ON},
    {"12v off", CLI_12V_OFF},         {"fault clear", CLI_FAULT_CLEAR},
    {"stream off", CLI_STREAM_OFF},   {"version", CLI_VERSION},
    {"help", CLI_HELP},
};

static cli_cmd_t parse_stream(const char *digits, uint32_t *arg)
{
  uint32_t value = 0;

  for (; *digits; digits++) {
    if (*digits < '0' || *digits > '9')
      return CLI_ERR_RANGE;
    value = value * 10u + (uint32_t)(*digits - '0');
    if (value > CLI_STREAM_MAX_MS)
      return CLI_ERR_RANGE;
  }
  if (value < CLI_STREAM_MIN_MS)
    return CLI_ERR_RANGE;
  *arg = value;
  return CLI_STREAM_ON;
}

static cli_cmd_t parse(const char *line, uint32_t *arg)
{
  static const char stream[] = "stream ";

  for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
    if (strcmp(line, commands[i].text) == 0)
      return commands[i].cmd;
  if (strncmp(line, stream, sizeof stream - 1) == 0)
    return parse_stream(line + sizeof stream - 1, arg);
  return CLI_ERR_UNKNOWN;
}

cli_cmd_t cli_feed(cli_t *c, char ch, uint32_t *arg)
{
  if (ch == '\r' || ch == '\n') {
    cli_cmd_t cmd = CLI_NONE; /* an empty line, also the LF of a CRLF pair */
    c->line[c->len] = '\0';
    if (c->overflow)
      cmd = CLI_ERR_TOO_LONG;
    else if (c->len > 0)
      cmd = parse(c->line, arg);
    c->len = 0;
    c->overflow = false;
    return cmd;
  }

  if (ch == '\b' || ch == 0x7F) {
    if (c->len > 0)
      c->len--;
  } else if (c->len < sizeof c->line - 1) {
    c->line[c->len++] = ch;
  } else {
    c->overflow = true;
  }
  return CLI_NONE;
}

int cli_format_status(char *buf, size_t n, const pdb_status_t *s)
{
  static const char *const states[] = {"INIT", "USB_ONLY", "PD", "BATTERY", "LOW_BATT", "FAULT"};
  static const char *const charges[] = {"UNKNOWN", "NO_BATTERY", "CHARGING", "DONE", "IDLE"};
  static const char *const faults[] = {"none", "12v_uv", "12v_ov", "watchdog"};
  char volts[64];

  if (s->adc_valid)
    snprintf(volts, sizeof volts, "bt=%u v12=%u v5=%u vdda=%u", (unsigned)s->bt_mv,
             (unsigned)s->v12_mv, (unsigned)s->v5_mv, (unsigned)s->vdda_mv);
  else
    strcpy(volts, "bt=- v12=- v5=- vdda=-");

  int length = snprintf(buf, n, "state=%s 12v=%s %s pg=%d chg=%s inhibit=%d fault=%s\r\n",
                        states[s->state], s->en_12v ? "on" : "off", volts, s->pd_good,
                        charges[s->charge], s->inhibit, faults[s->fault]);
  return (length > 0 && (size_t)length < n) ? length : 0;
}
