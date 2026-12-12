#include <string.h>

#include "status_regs.h"
#include "ut.h"

static const pdb_status_t sample = {
    .state = ST_BATTERY, .fault = FLT_12V_OV, .charge = CHG_DONE,
    .en_12v = true, .inhibit = true, .adc_valid = true,
    .bt_mv = 15210, .v12_mv = 12030, .v5_mv = 5012, .vdda_mv = 3298,
    .retry = 2, .uptime_s = 0x01020304,
};
static const uint8_t want[STATUS_REGS_SIZE] = {
    0x50, 0x01, 0x03, 0x02, 0x03, 0x0D, 0x6A, 0x3B, 0xFE, 0x2E,
    0x94, 0x13, 0xE2, 0x0C, 0x02, 0x00, 0x04, 0x03, 0x02, 0x01,
};

static reg_port_t port;

static void start(void)
{
  uint8_t regs[STATUS_REGS_SIZE];
  status_regs_build(regs, &sample);
  reg_port_init(&port);
  reg_port_publish(&port, regs);
}

static void select_reg(uint8_t reg)
{
  reg_port_begin_write(&port);
  reg_port_write(&port, reg);
}

static void test_build(void)
{
  uint8_t regs[STATUS_REGS_SIZE];
  status_regs_build(regs, &sample);
  CHECK(memcmp(regs, want, sizeof want) == 0);

  pdb_status_t pd_only = {.state = ST_PD, .pd_good = true};
  status_regs_build(regs, &pd_only);
  CHECK(regs[0x05] == 0x02);
}

static void test_invalid_adc(void)
{
  uint8_t regs[STATUS_REGS_SIZE];
  pdb_status_t s = sample;
  s.adc_valid = false;
  status_regs_build(regs, &s);
  for (int i = 0x06; i <= 0x0D; i++)
    CHECK(regs[i] == 0xFF);
  CHECK(regs[0x05] == 0x05);
  CHECK(regs[0x0E] == 2);
}

static void test_partial_read(void)
{
  start();
  select_reg(0x06);
  reg_port_begin_read(&port);
  CHECK(reg_port_read(&port) == 0x6A);
  CHECK(reg_port_read(&port) == 0x3B);
}

static void test_full_read_and_beyond(void)
{
  start();
  select_reg(0x00);
  reg_port_begin_read(&port);
  for (size_t i = 0; i < STATUS_REGS_SIZE; i++)
    CHECK(reg_port_read(&port) == want[i]);
  for (int i = 0; i < 300; i++)
    CHECK(reg_port_read(&port) == 0xFF);
}

static void test_read_right_after_init(void)
{
  reg_port_init(&port);
  reg_port_begin_read(&port);
  CHECK(reg_port_read(&port) == 0x50);
  CHECK(reg_port_read(&port) == 0x01);
}

static void test_read_again_without_selecting(void)
{
  start();
  select_reg(0x02);
  for (int round = 0; round < 2; round++) {
    reg_port_begin_read(&port);
    for (int i = 2; i < 5; i++)
      CHECK(reg_port_read(&port) == want[i]);
  }
}

static void test_extra_written_bytes_are_ignored(void)
{
  start();
  select_reg(0x02);
  for (int i = 0; i < 300; i++)
    reg_port_write(&port, 0x99);
  reg_port_begin_read(&port);
  CHECK(reg_port_read(&port) == want[2]);
  CHECK(memcmp(port.live, want, sizeof want) == 0);
}

static void test_address_probe_keeps_the_register(void)
{
  start();
  select_reg(0x02);
  reg_port_begin_write(&port); /* a bus scan writes no data */
  reg_port_begin_read(&port);
  CHECK(reg_port_read(&port) == want[2]);
}

static void test_out_of_range(void)
{
  start();
  for (int reg = STATUS_REGS_SIZE; reg <= 0xFF; reg++) {
    select_reg((uint8_t)reg);
    reg_port_begin_read(&port);
    for (int i = 0; i < 300; i++) /* must not wrap round to register 0 */
      CHECK(reg_port_read(&port) == 0xFF);
  }
}

static void test_one_read_is_one_moment(void)
{
  uint8_t other[STATUS_REGS_SIZE];
  memset(other, 0xAA, sizeof other);
  start();
  select_reg(0x00);
  reg_port_begin_read(&port);
  CHECK(reg_port_read(&port) == want[0]);
  reg_port_publish(&port, other);
  for (size_t i = 1; i < STATUS_REGS_SIZE; i++)
    CHECK(reg_port_read(&port) == want[i]);
  reg_port_begin_read(&port);
  CHECK(reg_port_read(&port) == 0xAA);
}

int main(void)
{
  test_build();
  test_invalid_adc();
  test_partial_read();
  test_full_read_and_beyond();
  test_read_right_after_init();
  test_read_again_without_selecting();
  test_extra_written_bytes_are_ignored();
  test_address_probe_keeps_the_register();
  test_out_of_range();
  test_one_read_is_one_moment();
  return 0;
}
