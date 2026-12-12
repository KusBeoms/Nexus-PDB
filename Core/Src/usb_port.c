#include "usb_port.h"

#define RX_SIZE     256u  /* both sizes must be powers of two */
#define TX_SIZE     1024u
#define PACKET_SIZE 64u
#define TX_STALE_MS 1000u

static usb_send_fn send_packet;

/* The counters run freely: head - tail is the number of bytes waiting. */
static volatile uint8_t rx_ring[RX_SIZE];
static volatile uint32_t rx_head; /* written by the interrupt only */
static volatile uint32_t rx_tail; /* written by the main loop only */

static volatile bool rx_paused;     /* the host must wait until there is room */
static volatile bool opened;
static volatile uint32_t opened_at; /* rx_head when the host opened the port */
static bool dtr_was_set;            /* used by the interrupt only */

static uint8_t tx_ring[TX_SIZE];
static uint32_t tx_head;
static uint32_t tx_tail;
static uint32_t tx_progress_ms; /* last time that the ring was empty or something was sent */
static bool tx_mid_line;        /* the last byte that was sent did not end a line */

/* One packet may still be on its way to the host while the next one is prepared. */
static uint8_t packets[2][PACKET_SIZE];
static uint8_t next_packet;

void usb_port_init(usb_send_fn send)
{
  send_packet = send;
  rx_head = rx_tail = 0;
  tx_head = tx_tail = 0;
  next_packet = 0;
  tx_progress_ms = 0;
  tx_mid_line = false;
  rx_paused = false;
  opened = false;
  dtr_was_set = false;
}

static bool rx_has_room(void)
{
  return RX_SIZE - (rx_head - rx_tail) >= PACKET_SIZE;
}

bool usb_port_rx_isr(const uint8_t *data, uint32_t len)
{
  uint32_t head = rx_head;

  for (; len > 0 && head - rx_tail < RX_SIZE; len--)
    rx_ring[head++ % RX_SIZE] = *data++;
  rx_head = head;
  rx_paused = !rx_has_room();
  return !rx_paused;
}

void usb_port_connect_isr(void)
{
  rx_paused = false; /* the USB class accepts the first packet by itself */
  dtr_was_set = false;
}

void usb_port_dtr_isr(bool dtr)
{
  if (dtr && !dtr_was_set) {
    opened_at = rx_head;
    opened = true;
  }
  dtr_was_set = dtr;
}

bool usb_port_take_rx_resume(void)
{
  if (!rx_paused || !rx_has_room())
    return false;
  rx_paused = false;
  return true;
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

static void drop_tx(void)
{
  tx_tail = tx_head;
  if (tx_mid_line)
    usb_port_write("\r\n", 2); /* keeps the cut line apart from the next one */
}

bool usb_port_take_opened(void)
{
  if (!opened)
    return false;
  opened = false;
  if ((int32_t)(opened_at - rx_tail) > 0) /* newer bytes may have been read already */
    rx_tail = opened_at;
  drop_tx();
  return true;
}

void usb_port_task(uint32_t now)
{
  if (tx_head == tx_tail)
    tx_progress_ms = now;
  if ((uint32_t)(now - tx_progress_ms) >= TX_STALE_MS) {
    drop_tx();
    tx_progress_ms = now;
  }

  uint8_t *packet = packets[next_packet];
  uint16_t len = 0;

  while (len < PACKET_SIZE && tx_tail + len != tx_head) {
    packet[len] = tx_ring[(tx_tail + len) % TX_SIZE];
    len++;
  }
  if (len > 0 && send_packet(packet, len) == 0) {
    tx_tail += len;
    tx_mid_line = packet[len - 1] != '\n';
    tx_progress_ms = now;
    next_packet ^= 1;
  }
}
