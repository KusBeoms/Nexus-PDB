#include "app.h"

#include <stdio.h>
#include <string.h>

#include "adc_monitor.h"
#include "board_config.h"
#include "charger.h"
#include "fault_guard.h"
#include "i2c_slave.h"
#include "led.h"
#include "main.h"
#include "power_manager.h"
#include "usb_cli.h"
#include "usb_port.h"
#include "usbd_cdc_if.h"

#define POWER_PERIOD_MS 10u
#define LED_PERIOD_MS   20u

extern IWDG_HandleTypeDef hiwdg;
extern USBD_HandleTypeDef hUsbDeviceFS;

static pm_t power;
static charger_t charger;
static cli_t cli;
static pdb_status_t status;

/* Commands waiting for the next power decision. */
static bool cmd_on;
static bool cmd_off;
static bool cmd_clear;

static uint32_t stream_ms; /* 0 = off */
static uint32_t stream_last;

/* Written by the pin interrupt. */
static volatile uint8_t chrg_falls;
static volatile bool charger_edge;
static volatile bool chrg_was_high;

static bool is_low(GPIO_TypeDef *port, uint16_t pin)
{
  return HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET;
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  charger_edge = true;
  if (pin != BT_CHRG_Pin)
    return;

  /* High before and high now means a low pulse ended before we could see it. */
  bool high = !is_low(BT_CHRG_GPIO_Port, BT_CHRG_Pin);
  if ((!high || chrg_was_high) && chrg_falls < UINT8_MAX)
    chrg_falls++;
  chrg_was_high = high;
}

static charge_state_t read_charger(uint32_t now)
{
  HAL_NVIC_DisableIRQ(EXTI9_5_IRQn);
  uint8_t falls = chrg_falls;
  bool edge = charger_edge;
  chrg_falls = 0;
  charger_edge = false;
  HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

  return charger_update(&charger, is_low(BT_CHRG_GPIO_Port, BT_CHRG_Pin),
                        is_low(BT_DONE_GPIO_Port, BT_DONE_Pin), falls, edge, now);
}

/* The only place that may drive 12V_EN high. */
static void write_12v_enable(bool on)
{
  bool high = on && PDB_ENABLE_12V_OUTPUT;
  HAL_GPIO_WritePin(EN_12V_GPIO_Port, EN_12V_Pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void count_uptime(uint32_t now)
{
  static uint32_t last_second;

  while ((uint32_t)(now - last_second) >= 1000u) {
    last_second += 1000u;
    status.uptime_s++;
  }
}

static void power_task(uint32_t now)
{
  adc_reading_t adc;
  pm_output_t out;

  adc_monitor_get(now, &adc);
  pm_input_t in = {
      .now_ms = now,
      .adc_valid = adc.valid,
      .bt_mv = adc.bt_mv,
      .v12_mv = adc.v12_mv,
      .pg_low = is_low(CH224Q_PG_GPIO_Port, CH224Q_PG_Pin),
      .cmd_on = cmd_on,
      .cmd_off = cmd_off,
      .cmd_clear = cmd_clear,
  };
  cmd_on = cmd_off = cmd_clear = false;

  pm_step(&power, &in, &out);
  write_12v_enable(out.en_12v);

  if (out.clear_wdt)
    fault_guard_clear();
  fault_guard_save_fault(out.fault);
  fault_guard_save_inhibit(out.inhibit);

  status.state = out.state;
  status.fault = out.fault;
  status.charge = read_charger(now);
  status.en_12v = out.en_12v;
  status.pd_good = out.pd_good;
  status.inhibit = out.inhibit;
  status.retry = out.retry;
  status.adc_valid = adc.valid;
  status.bt_mv = adc.bt_mv;
  status.v12_mv = adc.v12_mv;
  status.v5_mv = adc.v5_mv;
  status.vdda_mv = adc.vdda_mv;
  count_uptime(now);
  i2c_slave_publish(&status);

  /* Refreshed here and nowhere else: if the decision above stops running, the watchdog
     resets the MCU and the 12V output goes off. */
  HAL_IWDG_Refresh(&hiwdg);
}

static void led_task(uint32_t now)
{
  led_out_t led = led_pattern(&status, now);

  HAL_GPIO_WritePin(LED_PB0_GPIO_Port, LED_PB0_Pin, led.led_12v ? GPIO_PIN_RESET : GPIO_PIN_SET);
  HAL_GPIO_WritePin(LED_PB1_GPIO_Port, LED_PB1_Pin, led.led_power ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static uint8_t send_to_host(uint8_t *buf, uint16_t len)
{
  uint8_t result = USBD_BUSY;

  /* A bus reset in the USB interrupt frees the class data that is used here. */
  HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
  if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED && hUsbDeviceFS.pClassData != NULL)
    result = CDC_Transmit_FS(buf, len);
  HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
  return result;
}

static void accept_more_from_host(void)
{
  HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
  if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED && hUsbDeviceFS.pClassData != NULL &&
      usb_port_take_rx_resume())
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);
  HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

static void reply(const char *text)
{
  usb_port_write(text, strlen(text));
}

static void send_status(void)
{
  char line[160];
  int length = cli_format_status(line, sizeof line, &status);
  usb_port_write(line, (size_t)length);
}

static void run_command(cli_cmd_t cmd, uint32_t arg, uint32_t now)
{
  switch (cmd) {
    case CLI_NONE:
      break;
    case CLI_STATUS:
      send_status();
      break;
    case CLI_12V_ON:
      if (PDB_ENABLE_12V_OUTPUT) {
        cmd_on = true;
        cmd_off = false;
        reply("OK\r\n");
      } else {
        reply("ERR 12v locked\r\n");
      }
      break;
    case CLI_12V_OFF:
      cmd_off = true;
      cmd_on = false;
      reply("OK\r\n");
      break;
    case CLI_FAULT_CLEAR:
      cmd_clear = true;
      reply("OK\r\n");
      break;
    case CLI_STREAM_ON:
      stream_ms = arg;
      stream_last = now;
      reply("OK\r\n");
      break;
    case CLI_STREAM_OFF:
      stream_ms = 0;
      reply("OK\r\n");
      break;
    case CLI_VERSION:
      reply("NexusPDB " PDB_FW_VERSION "\r\n");
      break;
    case CLI_HELP:
      reply("status | 12v on | 12v off | fault clear | stream <100-10000> | stream off | "
            "version | help\r\n");
      break;
    case CLI_ERR_UNKNOWN:
      reply("ERR unknown command\r\n");
      break;
    case CLI_ERR_RANGE:
      reply("ERR range 100-10000\r\n");
      break;
    case CLI_ERR_TOO_LONG:
      reply("ERR line too long\r\n");
      break;
  }
}

static void usb_task(uint32_t now)
{
  char ch;
  uint32_t arg = 0;

  if (usb_port_take_opened())
    cli = (cli_t){0}; /* forget a command that the last session left unfinished */
  if (usb_port_getc(&ch)) /* one character per loop keeps the loop short */
    run_command(cli_feed(&cli, ch, &arg), arg, now);

  if (stream_ms != 0 && (uint32_t)(now - stream_last) >= stream_ms) {
    stream_last = now;
    send_status();
  }
  accept_more_from_host();
  usb_port_task(now);
}

void app_init(void)
{
  uint32_t now = HAL_GetTick();
  uint8_t wdt_resets = fault_guard_boot();

  bool inhibit = !PDB_ENABLE_12V_OUTPUT || fault_guard_saved_inhibit();

  pm_init(&power, wdt_resets, fault_guard_saved_fault(), inhibit, now);
  charger_init(&charger, now);
  chrg_was_high = !is_low(BT_CHRG_GPIO_Port, BT_CHRG_Pin);
  usb_port_init(send_to_host);
  i2c_slave_init();
}

void app_task(void)
{
  static uint32_t last_power;
  static uint32_t last_led;
  uint32_t now = HAL_GetTick();

  adc_monitor_task(now);
  if ((uint32_t)(now - last_power) >= POWER_PERIOD_MS) {
    last_power = now;
    power_task(now);
  }
  if ((uint32_t)(now - last_led) >= LED_PERIOD_MS) {
    last_led = now;
    led_task(now);
  }
  usb_task(now);
  i2c_slave_task(now);
}
