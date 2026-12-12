#ifndef USB_PORT_H
#define USB_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Starts sending buf and returns 0, or returns anything else if it cannot now.
   buf stays unchanged until a later call returns 0. */
typedef uint8_t (*usb_send_fn)(uint8_t *buf, uint16_t len);

void usb_port_init(usb_send_fn send);

/* Called from the USB interrupt. Bytes that do not fit are dropped, so do not accept
   another packet after false until usb_port_take_rx_resume returns true. */
bool usb_port_rx_isr(const uint8_t *data, uint32_t len);

/* Called from the USB interrupt when the host configures the device. */
void usb_port_connect_isr(void);

/* Called from the USB interrupt when the host sets DTR, which it does on opening the port. */
void usb_port_dtr_isr(bool dtr);

/* True once when there is room again. Call with the USB interrupt blocked. */
bool usb_port_take_rx_resume(void);

/* True once after the host opened the port. Anything left from before is dropped. */
bool usb_port_take_opened(void);

bool usb_port_getc(char *ch);

/* Never waits. Returns false and sends nothing if s does not fit as a whole. */
bool usb_port_write(const char *s, size_t n);

/* Call from the main loop to pass written data on to the host. Data that the host does
   not read for a second is dropped, so that it never gets an old status as a new one. */
void usb_port_task(uint32_t now);

#endif
