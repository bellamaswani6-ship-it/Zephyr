#ifndef APP_MQTT_H
#define APP_MQTT_H

#include "alert_format.h"

int app_mqtt_link_up(void);

int app_mqtt_deliver(const struct alert_msg *m);

int app_mqtt_publish_alert(const struct alert_msg *m);

#endif
