#ifndef ESP_LINK_H
#define ESP_LINK_H

#include "alert_format.h"

int esp_link_init(void);                 /* initializes your custom USART6 driver */
void esp_link_start(void);               /* joins Wi-Fi and opens TCP + MQTT connection */
int esp_link_send_alert(const struct alert_msg *msg);

#endif
