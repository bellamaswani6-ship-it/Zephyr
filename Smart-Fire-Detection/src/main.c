/*
 * STM32F401RB  -  temperature monitor with RTC time-stamp and MQTT alert
 *
 *   sensor_thread : ADC -> NORMAL / WARNING / DANGER (thresholds in app_config.h)
 *                   green / yellow / red LEDs indicate each state
 *                   ONLY when the temperature rises past the threshold:
 *                   reads hh:mm from the RTC (custom I2C) and queues one
 *                   message for the Wi-Fi thread
 *   wifi_thread   : ESP8266 over the custom interrupt-driven UART (USART6),
 *                   publishes every queued message to the Mosquitto broker
 *   display_thread: ILI9341 shows NORMAL / WARNING / DANGER and the temperature
 *
 * IPC / synchronisation
 *   alert_q      k_msgq   sensor_thread -> wifi_thread   (message incl. RTC time)
 *   state_lock   k_mutex  protects `shared` (written by sensor, read by display)
 *   display_sem  k_sem    "something changed, redraw"    (sensor -> display)
 *   rx_sem       k_sem    USART6 RX ISR -> wifi_thread   (inside usart.c)
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "app_config.h"
#include "adc.h"
#include "gpio_custom.h"
#include "i2c_custom.h"
#include "rtc_time.h"
#include "esp8266_at.h"
#include "ili9341.h"
#include "temp_logic.h"
#include "alert_format.h"
#include "app_mqtt.h"

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

/* ------------------------------------------------------------------ */
/* Shared state and IPC objects                                        */
/* ------------------------------------------------------------------ */
static struct {
	int32_t temp_centi_c;
	enum temp_level level;
} shared;

K_MSGQ_DEFINE(alert_q, sizeof(struct alert_msg), ALERT_QUEUE_DEPTH, 4);
K_MUTEX_DEFINE(state_lock);
K_SEM_DEFINE(display_sem, 0, 1);

static bool lcd_ok;
static adc_driver_t pot_adc;
#define POT_ADC_CHANNEL 0U   /* PA0 = ADC1_IN0 */

#define THREAD_STACK 2048
#define WIFI_THREAD_STACK 5120   /* MQTT packet buffers + snprintf + logging live on this stack */
K_THREAD_STACK_DEFINE(sensor_stack,  THREAD_STACK);
K_THREAD_STACK_DEFINE(wifi_stack,    WIFI_THREAD_STACK);
K_THREAD_STACK_DEFINE(display_stack, THREAD_STACK);
static struct k_thread sensor_td, wifi_td, display_td;

/* ------------------------------------------------------------------ */
/* Thread 1: sample, evaluate, LEDs, time-stamp on threshold crossing  */
/* ------------------------------------------------------------------ */
static void sensor_thread(void *a, void *b, void *c)
{
	uint16_t adc_raw = 0U;
	int32_t temp = 0;
	struct temp_state ts;
	uint32_t seq = 0U;

	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);

	temp_state_init(&ts);

	for (;;) {
		int ret = adc_read_channel(&pot_adc, POT_ADC_CHANNEL, &adc_raw);

		if (ret == 0) {
			ret = adc_raw_to_simulated_centi_c(adc_raw, &temp);
		}
		if (ret < 0) {
			LOG_ERR("ADC error: %d", ret);
			k_msleep(SAMPLE_INTERVAL_MS);
			continue;
		}

		struct temp_result res = temp_state_update(&ts, temp);

		/* Green = NORMAL, yellow = WARNING, red = DANGER. */
		gpio_led_set_level(ts.level);

		if (res.level != res.prev) {
			LOG_WRN("%s -> %s at %d.%02d C", temp_level_name(res.prev),
				temp_level_name(res.level), (int)(temp / 100), (int)(temp % 100));
		}

		/* The RTC (I2C) is read, and a message created, ONLY here:
		 * only when the temperature enters DANGER. WARNING does not send an alert. */
		if (res.crossed_up) {
			struct alert_msg msg = { 0 };

			msg.seq = ++seq;
			msg.temp_centi_c = temp;
			msg.adc_raw = adc_raw;

			ret = rtc_get_hhmm(&msg.hour, &msg.min);
			msg.time_valid = (ret == 0);
			if (ret < 0) {
				LOG_ERR("RTC read failed: %d (message sent without time)", ret);
			} else {
				LOG_INF("DANGER #%u at %02u:%02u (RTC)", (unsigned int)msg.seq,
					(unsigned int)msg.hour, (unsigned int)msg.min);
			}

			/* hand the message over to the Wi-Fi thread (IPC) */
			if (k_msgq_put(&alert_q, &msg, K_NO_WAIT) != 0) {
				LOG_ERR("Message queue full, event #%u dropped", (unsigned int)msg.seq);
			}
		}

		k_mutex_lock(&state_lock, K_FOREVER);
		shared.temp_centi_c = temp;
		shared.level = ts.level;
		k_mutex_unlock(&state_lock);

		LOG_INF("ADC=%u | Temperature=%d.%02d C | %s | LED=%s",
			(unsigned int)adc_raw, (int)(temp / 100), (int)(temp % 100),
			temp_level_name(temp_state_level(&ts)), (ts.level == TEMP_DANGER) ? "RED" :
			(ts.level == TEMP_WARNING) ? "YELLOW" : "GREEN");

		k_sem_give(&display_sem);
		k_msleep(SAMPLE_INTERVAL_MS);
	}
}

/* ------------------------------------------------------------------ */
/* Thread 2: ESP8266 / MQTT                                            */
/* ------------------------------------------------------------------ */
static void wifi_thread(void *a, void *b, void *c)
{
	struct alert_msg m;

	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);

	/* Warm up: bring the ESP8266 + Wi-Fi up now so the first alert is fast.
	 * A failure here is only logged; every alert retries the link itself, so a
	 * missing ESP8266 can never block the queue or the rest of the firmware. */
	(void)app_mqtt_link_up();

	for (;;) {
		/* sleeps here until sensor_thread posts a message */
		k_msgq_get(&alert_q, &m, K_FOREVER);

		if (app_mqtt_deliver(&m) == 0) {
			LOG_INF("DANGER #%u delivered to the broker", (unsigned int)m.seq);
		} else {
			LOG_ERR("DANGER #%u NOT delivered", (unsigned int)m.seq);
		}
	}
}

/* ------------------------------------------------------------------ */
/* Thread 3: LCD (NORMAL / WARNING / DANGER + temperature)                  */
/* ------------------------------------------------------------------ */
static void display_thread(void *a, void *b, void *c)
{
	int32_t last_temp = INT32_MIN;
	enum temp_level last_level = TEMP_NORMAL;

	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);

	for (;;) {
		k_sem_take(&display_sem, K_FOREVER);

		struct ili9341_dash d;

		k_mutex_lock(&state_lock, K_FOREVER);
		d.temp_centi_c = shared.temp_centi_c;
		d.level = shared.level;
		k_mutex_unlock(&state_lock);

		/* skip the slow SPI redraw when nothing changed */
		if ((d.temp_centi_c == last_temp) && (d.level == last_level)) {
			continue;
		}

		int ret = ili9341_draw_dashboard(&d);

		if (ret < 0) {
			LOG_ERR("LCD update failed: %d", ret);
		} else {
			last_temp = d.temp_centi_c;
			last_level = d.level;
		}
	}
}

/* ------------------------------------------------------------------ */
int main(void)
{
	int ret;

	LOG_INF("STM32F401RB TEMPERATURE MONITOR + RTC TIME-STAMP + MQTT ALERT");
	LOG_INF("ADC PA0 | I2C1 PB6/PB7 (RTC) | SPI1 PA4-7 + DC PB0 RST PB1 (LCD)");
	LOG_INF("USART6 PC6 TX / PC7 RX (ESP8266) | LED green PB13, red PB14, yellow PB15");

	gpio_custom_init();

	adc_create(&pot_adc, ADC1);
	adc_config_pin(&pot_adc, GPIOA, 0U);
	adc_init(&pot_adc);

	i2c_gpio_init();

	ret = esp8266_uart_init(ESP_UART_BAUD);
	if (ret < 0) {
		LOG_ERR("UART init failed: %d", ret);
		return ret;
	}

	ret = ili9341_init();
	if (ret < 0) {
		/* monitoring + alerts must keep working without a display */
		LOG_ERR("ILI9341 init failed: %d (continuing without LCD)", ret);
	} else {
		lcd_ok = true;
	}

	k_thread_create(&sensor_td, sensor_stack, K_THREAD_STACK_SIZEOF(sensor_stack),
			sensor_thread, NULL, NULL, NULL, 5, 0, K_NO_WAIT);
	k_thread_name_set(&sensor_td, "sensor");

	k_thread_create(&wifi_td, wifi_stack, K_THREAD_STACK_SIZEOF(wifi_stack),
			wifi_thread, NULL, NULL, NULL, 6, 0, K_NO_WAIT);
	k_thread_name_set(&wifi_td, "wifi");

	if (lcd_ok) {
		k_thread_create(&display_td, display_stack, K_THREAD_STACK_SIZEOF(display_stack),
				display_thread, NULL, NULL, NULL, 7, 0, K_NO_WAIT);
		k_thread_name_set(&display_td, "display");
	}

	LOG_INF("Initialization complete. Monitoring started.");
	return 0;
}
