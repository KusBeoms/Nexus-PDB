#ifndef APP_H
#define APP_H

/* Call once after the peripherals are set up, then call app_task in an endless loop. */
void app_init(void);
void app_task(void);

#endif
