#include <string.h>

#include "usb_cli.h"
#include "ut.h"

static cli_t cli;
static cli_cmd_t got[8];
static int got_count;
static uint32_t arg;

static void feed(const char *text)
{
  memset(&cli, 0, sizeof cli);
  got_count = 0;
  arg = 0;
  for (; *text; text++) {
    cli_cmd_t cmd = cli_feed(&cli, *text, &arg);
    if (cmd != CLI_NONE) {
      CHECK(got_count < 8);
      got[got_count++] = cmd;
    }
  }
}

static bool gives(const char *text, cli_cmd_t expected)
{
  feed(text);
  return got_count == 1 && got[0] == expected;
}

static void test_commands(void)
{
  CHECK(gives("status\r\n", CLI_STATUS));
  CHECK(gives("fault clear\r", CLI_FAULT_CLEAR));
  CHECK(gives("version\n", CLI_VERSION));
  CHECK(gives("help\n", CLI_HELP));
  CHECK(gives("hello\n", CLI_ERR_UNKNOWN));
  CHECK(gives("STATUS\n", CLI_ERR_UNKNOWN));

  feed("12v on\n12v off\n");
  CHECK(got_count == 2 && got[0] == CLI_12V_ON && got[1] == CLI_12V_OFF);

  feed("\r\n\r\n");
  CHECK(got_count == 0);
}

static void test_stream(void)
{
  CHECK(gives("stream 100\n", CLI_STREAM_ON) && arg == 100);
  CHECK(gives("stream 10000\n", CLI_STREAM_ON) && arg == 10000);
  CHECK(gives("stream off\n", CLI_STREAM_OFF));
  CHECK(gives("stream 99\n", CLI_ERR_RANGE));
  CHECK(gives("stream 10001\n", CLI_ERR_RANGE));
  CHECK(gives("stream abc\n", CLI_ERR_RANGE));
  CHECK(gives("stream 100x\n", CLI_ERR_RANGE));
  CHECK(gives("stream -100\n", CLI_ERR_RANGE));
  CHECK(gives("stream \n", CLI_ERR_RANGE));
  CHECK(gives("stream 99999999999\n", CLI_ERR_RANGE));
  CHECK(gives("stream 4294967396\n", CLI_ERR_RANGE)); /* 2^32 + 100 */
}

static void test_long_lines(void)
{
  char text[400];
  memset(text, 'a', 63);
  strcpy(text + 63, "\n");
  CHECK(gives(text, CLI_ERR_UNKNOWN));

  memset(text, 'a', 300);
  strcpy(text + 300, "\nstatus\n");
  feed(text);
  CHECK(got_count == 2 && got[0] == CLI_ERR_TOO_LONG && got[1] == CLI_STATUS);

  strcpy(text + 64, "\r\n");
  CHECK(gives(text, CLI_ERR_TOO_LONG));
}

static void test_editing(void)
{
  CHECK(gives("statux\bs\n", CLI_STATUS));
  CHECK(gives("statux\x7Fs\n", CLI_STATUS));
  CHECK(gives("\b\bstatus\n", CLI_STATUS));
}

static void test_status_line(void)
{
  char buf[160];
  pdb_status_t s = {
      .state = ST_BATTERY, .charge = CHG_IDLE, .en_12v = true, .adc_valid = true,
      .bt_mv = 15210, .v12_mv = 12030, .v5_mv = 5012, .vdda_mv = 3298,
  };
  int length = cli_format_status(buf, sizeof buf, &s);
  CHECK(strcmp(buf, "state=BATTERY 12v=on bt=15210 v12=12030 v5=5012 vdda=3298 pg=0 "
                    "chg=IDLE inhibit=0 fault=none\r\n") == 0);
  CHECK(length == (int)strlen(buf));

  s = (pdb_status_t){.state = ST_INIT, .fault = FLT_WATCHDOG, .charge = CHG_NO_BATTERY,
                     .pd_good = true, .inhibit = true, .bt_mv = 1};
  cli_format_status(buf, sizeof buf, &s);
  CHECK(strcmp(buf, "state=INIT 12v=off bt=- v12=- v5=- vdda=- pg=1 "
                    "chg=NO_BATTERY inhibit=1 fault=watchdog\r\n") == 0);

  char small[20];
  CHECK(cli_format_status(small, sizeof small, &s) == 0); /* nothing to send */
}

static void test_names(void)
{
  static const char *const states[] = {"INIT", "USB_ONLY", "PD", "BATTERY", "LOW_BATT", "FAULT"};
  static const char *const charges[] = {"UNKNOWN", "NO_BATTERY", "CHARGING", "DONE", "IDLE"};
  static const char *const faults[] = {"none", "12v_uv", "12v_ov", "watchdog"};
  char buf[160], expected[40];

  for (int i = 0; i < 6; i++) {
    pdb_status_t s = {.state = (pdb_state_t)i};
    cli_format_status(buf, sizeof buf, &s);
    snprintf(expected, sizeof expected, "state=%s ", states[i]);
    CHECK(strstr(buf, expected) != NULL);
  }
  for (int i = 0; i < 5; i++) {
    pdb_status_t s = {.charge = (charge_state_t)i};
    cli_format_status(buf, sizeof buf, &s);
    snprintf(expected, sizeof expected, "chg=%s ", charges[i]);
    CHECK(strstr(buf, expected) != NULL);
  }
  for (int i = 0; i < 4; i++) {
    pdb_status_t s = {.fault = (pdb_fault_t)i};
    cli_format_status(buf, sizeof buf, &s);
    snprintf(expected, sizeof expected, "fault=%s\r\n", faults[i]);
    CHECK(strstr(buf, expected) != NULL);
  }
}

int main(void)
{
  test_commands();
  test_stream();
  test_long_lines();
  test_editing();
  test_status_line();
  test_names();
  return 0;
}
