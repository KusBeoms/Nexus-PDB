#include <string.h>

#include "usb_cli.h"
#include "usb_port.h"
#include "ut.h"

/* A fake host. While an accepted packet is in flight its buffer must not change. */
static bool host_reads;
static uint8_t received[200000];
static size_t received_len;
static const uint8_t *in_flight;
static uint8_t in_flight_copy[64];
static uint16_t in_flight_len;
static uint32_t now_ms;

static void check_in_flight(void)
{
  if (in_flight)
    CHECK(memcmp(in_flight, in_flight_copy, in_flight_len) == 0);
}

static uint8_t fake_send(uint8_t *buf, uint16_t len)
{
  check_in_flight();
  if (!host_reads)
    return 1;
  CHECK(len > 0 && len <= sizeof in_flight_copy);
  CHECK(received_len + len <= sizeof received);
  memcpy(received + received_len, buf, len);
  received_len += len;
  in_flight = buf;
  in_flight_len = len;
  memcpy(in_flight_copy, buf, len);
  return 0;
}

static void start(void)
{
  host_reads = true;
  received_len = 0;
  in_flight = NULL;
  usb_port_init(fake_send);
  usb_port_task(now_ms); /* the main loop has been running for a while */
}

static void drain(void)
{
  host_reads = true;
  for (int i = 0; i < 100; i++)
    usb_port_task(now_ms);
}

static void nothing_to_send(void)
{
  start();
  drain();
  CHECK(received_len == 0);
}

static void blocked_host_loses_whole_lines_only(void)
{
  char line[91], expected[2000] = "";
  int accepted = 0;

  start();
  host_reads = false;
  for (int i = 0; i < 1000; i++) {
    snprintf(line, sizeof line, "%04d%084d\r\n", i, 0); /* 90 characters */
    if (usb_port_write(line, 90)) {
      CHECK(accepted == i); /* once full it stays full */
      strcat(expected, line);
      accepted++;
    }
    usb_port_task(now_ms);
  }
  CHECK(accepted == 1024 / 90);

  drain();
  CHECK(received_len == strlen(expected));
  CHECK(memcmp(received, expected, received_len) == 0);
  CHECK(usb_port_write("ok", 2));
  drain();
  CHECK(memcmp(received + received_len - 2, "ok", 2) == 0);
}

static void buffer_is_stable_while_in_flight(void)
{
  char expected[100000];
  size_t expected_len = 0;

  start();
  for (int i = 0; i < 3000; i++) {
    char text[40];
    int n = snprintf(text, sizeof text, "line %d %x\r\n", i, i * 7919);
    if (usb_port_write(text, (size_t)n)) {
      memcpy(expected + expected_len, text, (size_t)n);
      expected_len += (size_t)n;
    }
    host_reads = i % 3 == 0;
    usb_port_task(now_ms);
    check_in_flight();
  }
  drain();
  CHECK(received_len == expected_len);
  CHECK(memcmp(received, expected, expected_len) == 0);
}

static void rx_overflow_keeps_the_first_bytes(void)
{
  uint8_t data[300];
  char ch;
  int count = 0;

  for (int i = 0; i < 300; i++)
    data[i] = (uint8_t)(i * 7);
  start();
  usb_port_rx_isr(data, sizeof data);
  while (usb_port_getc(&ch))
    CHECK((uint8_t)ch == data[count++]);
  CHECK(count >= 255 && count < 300);

  usb_port_rx_isr(data, 1);
  CHECK(usb_port_getc(&ch) && (uint8_t)ch == data[0]);
}

static void rx_wrap(void)
{
  uint8_t value = 0;
  char ch;

  start();
  for (int round = 0; round < 100; round++) {
    uint8_t data[10];
    for (int i = 0; i < 10; i++)
      data[i] = (uint8_t)(value + i);
    usb_port_rx_isr(data, sizeof data);
    for (int i = 0; i < 10; i++)
      CHECK(usb_port_getc(&ch) && (uint8_t)ch == value++);
    CHECK(!usb_port_getc(&ch));
  }
}

/* The host sends 64-byte packets as fast as the port accepts them. */
static void long_line_does_not_swallow_the_next_command(void)
{
  static const char commands[] = "\n12v off\nstatus\n";
  static const cli_cmd_t want[] = {CLI_ERR_TOO_LONG, CLI_12V_OFF, CLI_STATUS};
  uint8_t text[3000];
  size_t sent = 0, length = sizeof text - 1;
  bool accepts = true;
  cli_t cli = {0};
  uint32_t arg;
  int count = 0;

  memset(text, 'a', sizeof text);
  memcpy(text + length - (sizeof commands - 1), commands, sizeof commands - 1);
  start();
  for (int i = 0; i < 10000; i++) {
    char ch;
    if (accepts && sent < length) {
      uint32_t n = length - sent < 64 ? (uint32_t)(length - sent) : 64;
      accepts = usb_port_rx_isr(text + sent, n);
      sent += n;
    }
    if (usb_port_getc(&ch)) {
      cli_cmd_t cmd = cli_feed(&cli, ch, &arg);
      if (cmd != CLI_NONE) {
        CHECK(count < 3 && cmd == want[count]);
        count++;
      }
    }
    if (usb_port_take_rx_resume()) {
      CHECK(!accepts); /* only once for each refusal */
      accepts = true;
    }
  }
  CHECK(count == 3);
}

static void opening_the_port_forgets_the_last_session(void)
{
  char ch;

  start();
  CHECK(!usb_port_take_opened());
  usb_port_rx_isr((const uint8_t *)"12v o", 5);
  CHECK(usb_port_getc(&ch));
  host_reads = false;
  CHECK(usb_port_write("old\r\n", 5));

  usb_port_dtr_isr(true);
  usb_port_rx_isr((const uint8_t *)"s", 1);
  CHECK(usb_port_take_opened());
  CHECK(!usb_port_take_opened());
  CHECK(usb_port_getc(&ch) && ch == 's');
  CHECK(!usb_port_getc(&ch));
  drain();
  CHECK(received_len == 0);

  usb_port_dtr_isr(true); /* still open */
  CHECK(!usb_port_take_opened());
  usb_port_dtr_isr(false);
  CHECK(!usb_port_take_opened());
  usb_port_dtr_isr(true);
  CHECK(usb_port_take_opened());
  usb_port_connect_isr(); /* the host never closed it: the cable was pulled */
  usb_port_dtr_isr(true);
  CHECK(usb_port_take_opened());
}

/* The very first line may be cut: one packet of it was already on its way. */
static void unread_output_gets_dropped_when_old(void)
{
  char line[91];

  start();
  snprintf(line, sizeof line, "%04d%084d\r\n", 9999, 0);
  CHECK(usb_port_write(line, 90));
  usb_port_task(now_ms);
  host_reads = false;
  for (int i = 0; i < 305; i++) {
    now_ms += 100;
    snprintf(line, sizeof line, "%04d%084d\r\n", i, 0);
    usb_port_write(line, 90);
    usb_port_task(now_ms);
  }
  drain();

  char *text = (char *)received;
  text[received_len] = '\0';
  char *next = strstr(text, "\r\n");
  CHECK(next != NULL && next - text == 64);
  int expected = -1;
  for (next += 2; *next; next += 90) {
    int number = -1;
    CHECK(sscanf(next, "%4d", &number) == 1);
    CHECK(number >= 295);
    CHECK(expected == -1 || number == expected);
    expected = number + 1;
    CHECK(strncmp(next + 88, "\r\n", 2) == 0);
  }
  CHECK(expected == 305);
}

static void slow_host_loses_nothing(void)
{
  char text[601];

  start();
  memset(text, 'x', 600);
  CHECK(usb_port_write(text, 600));
  for (int i = 0; i < 20; i++) {
    host_reads = false;
    usb_port_task(now_ms += 400);
    host_reads = true;
    usb_port_task(now_ms += 400);
  }
  CHECK(received_len == 600);
}

int main(void)
{
  now_ms = UINT32_MAX - 5000; /* also check that the counter may come round */
  long_line_does_not_swallow_the_next_command();
  opening_the_port_forgets_the_last_session();
  unread_output_gets_dropped_when_old();
  slow_host_loses_nothing();
  nothing_to_send();
  blocked_host_loses_whole_lines_only();
  buffer_is_stable_while_in_flight();
  rx_overflow_keeps_the_first_bytes();
  rx_wrap();
  return 0;
}
