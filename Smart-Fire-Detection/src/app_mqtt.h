#ifndef APP_MQTT_H
#define APP_MQTT_H

#include "alert_format.h"

/* Bring the ESP8266 up and join the Wi-Fi (idempotent; does nothing if already up).
 * Never blocks forever: returns 0 or a negative errno after logging the reason. */
int app_mqtt_link_up(void);

/* Deliver one alert: makes sure the link is up, publishes, retries
 * ALERT_SEND_RETRIES times (re-initialising / re-joining between attempts). */
int app_mqtt_deliver(const struct alert_msg *m);

/* Publish one control-room event to the Mosquitto broker (QoS 1) over the
 * ESP8266. Returns 0 once the broker acknowledged it, or a negative errno. */
int app_mqtt_publish_alert(const struct alert_msg *m);

#endif
