#include <string.h>

#include "usb_port.h"
#include "ut.h"

/* A fake host. While an accepted packet is in flight its buffer must not change. */
static bool host_reads;
static uint8_t received[200000];
static size_t received_len;
static const uint8_t *in_flight;
static uint8_t in_flight_copy[64];
static uint16_t in_flight_len;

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
}

static void drain(void)
{
  host_reads = true;
  for (int i = 0; i < 100; i++)
    usb_port_task();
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
    usb_port_task();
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
    usb_port_task();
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

int main(void)
{
  nothing_to_send();
  blocked_host_loses_whole_lines_only();
  buffer_is_stable_while_in_flight();
  rx_overflow_keeps_the_first_bytes();
  rx_wrap();
  return 0;
}
