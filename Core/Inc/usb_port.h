#ifndef USB_PORT_H
#define USB_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Starts sending buf and returns 0, or returns anything else if it cannot now.
   buf stays unchanged until a later call returns 0. */
typedef uint8_t (*usb_send_fn)(uint8_t *buf, uint16_t len);

void usb_port_init(usb_send_fn send);

/* Called from the USB interrupt. Bytes that do not fit are dropped. */
void usb_port_rx_isr(const uint8_t *data, uint32_t len);

bool usb_port_getc(char *ch);

/* Never waits. Returns false and sends nothing if s does not fit as a whole. */
bool usb_port_write(const char *s, size_t n);

/* Call from the main loop to pass written data on to the host. */
void usb_port_task(void);

#endif
