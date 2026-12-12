#include "usb_port.h"

#define RX_SIZE     256u  /* both sizes must be powers of two */
#define TX_SIZE     1024u
#define PACKET_SIZE 64u

static usb_send_fn send_packet;

/* The counters run freely: head - tail is the number of bytes waiting. */
static volatile uint8_t rx_ring[RX_SIZE];
static volatile uint32_t rx_head; /* written by the interrupt only */
static volatile uint32_t rx_tail; /* written by the main loop only */

static uint8_t tx_ring[TX_SIZE];
static uint32_t tx_head;
static uint32_t tx_tail;

/* One packet may still be on its way to the host while the next one is prepared. */
static uint8_t packets[2][PACKET_SIZE];
static uint8_t next_packet;

void usb_port_init(usb_send_fn send)
{
  send_packet = send;
  rx_head = rx_tail = 0;
  tx_head = tx_tail = 0;
  next_packet = 0;
}

void usb_port_rx_isr(const uint8_t *data, uint32_t len)
{
  uint32_t head = rx_head;

  for (; len > 0 && head - rx_tail < RX_SIZE; len--)
    rx_ring[head++ % RX_SIZE] = *data++;
  rx_head = head;
}

bool usb_port_getc(char *ch)
{
  if (rx_tail == rx_head)
    return false;
  *ch = (char)rx_ring[rx_tail % RX_SIZE];
  rx_tail = rx_tail + 1;
  return true;
}

bool usb_port_write(const char *s, size_t n)
{
  if (n > TX_SIZE - (tx_head - tx_tail))
    return false;
  while (n-- > 0)
    tx_ring[tx_head++ % TX_SIZE] = (uint8_t)*s++;
  return true;
}

void usb_port_task(void)
{
  uint8_t *packet = packets[next_packet];
  uint16_t len = 0;

  while (len < PACKET_SIZE && tx_tail + len != tx_head) {
    packet[len] = tx_ring[(tx_tail + len) % TX_SIZE];
    len++;
  }
  if (len > 0 && send_packet(packet, len) == 0) {
    tx_tail += len;
    next_packet ^= 1;
  }
}
