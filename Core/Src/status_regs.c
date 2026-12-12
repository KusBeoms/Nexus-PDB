#include "status_regs.h"

#include <string.h>

#define DEVICE_ID   0x50u
#define MAP_VERSION 1u
#define NO_DATA     0xFFu

static void put_u16(uint8_t *out, uint16_t value)
{
  out[0] = (uint8_t)value;
  out[1] = (uint8_t)(value >> 8);
}

void status_regs_build(uint8_t out[STATUS_REGS_SIZE], const pdb_status_t *s)
{
  out[0x00] = DEVICE_ID;
  out[0x01] = MAP_VERSION;
  out[0x02] = (uint8_t)s->state;
  out[0x03] = (uint8_t)s->fault;
  out[0x04] = (uint8_t)s->charge;
  out[0x05] = (uint8_t)(s->en_12v | s->pd_good << 1 | s->inhibit << 2 | s->adc_valid << 3);
  put_u16(&out[0x06], s->adc_valid ? s->bt_mv : UINT16_MAX);
  put_u16(&out[0x08], s->adc_valid ? s->v12_mv : UINT16_MAX);
  put_u16(&out[0x0A], s->adc_valid ? s->v5_mv : UINT16_MAX);
  put_u16(&out[0x0C], s->adc_valid ? s->vdda_mv : UINT16_MAX);
  out[0x0E] = s->retry;
  out[0x0F] = 0;
  put_u16(&out[0x10], (uint16_t)s->uptime_s);
  put_u16(&out[0x12], (uint16_t)(s->uptime_s >> 16));
}

void reg_port_init(reg_port_t *p)
{
  const pdb_status_t booting = {.state = ST_INIT};

  memset(p, 0, sizeof *p);
  status_regs_build(p->live, &booting);
}

void reg_port_publish(reg_port_t *p, const uint8_t regs[STATUS_REGS_SIZE])
{
  memcpy(p->live, regs, STATUS_REGS_SIZE);
}

void reg_port_begin_write(reg_port_t *p)
{
  p->got_reg = false;
}

void reg_port_write(reg_port_t *p, uint8_t byte)
{
  if (p->got_reg)
    return; /* the map is read-only */
  p->reg = byte;
  p->got_reg = true;
}

void reg_port_begin_read(reg_port_t *p)
{
  memcpy(p->snap, p->live, STATUS_REGS_SIZE);
  p->pos = p->reg;
}

uint8_t reg_port_read(reg_port_t *p)
{
  uint8_t value = (p->pos < STATUS_REGS_SIZE) ? p->snap[p->pos] : NO_DATA;

  if (p->pos < UINT8_MAX)
    p->pos++;
  return value;
}
