
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "MQTTClient.h"

#define DEFAULT_BROKER  "tcp://localhost:1883"
#define CLIENT_ID       "SmartFireMonitor"
#define TOPIC_PREFIX    "campus"                  /* = MQTT_TOPIC_PREFIX */
#define TOPIC_ALERT     TOPIC_PREFIX "/+/+/alert"
#define TOPIC_STATUS    TOPIC_PREFIX "/+/+/status"
#define QOS             0                         /* STM32 publishes with QoS 0 */
#define TIMEOUT         10000L
#define RETRY_SECONDS   3

static volatile sig_atomic_t running = 1;
static volatile sig_atomic_t connected = 0;

static void on_signal(int sig)
{
    (void)sig;
    running = 0;
}
static int parse_topic(const char *topic, char *block, size_t bsz,
                       char *room, size_t rsz, char *leaf, size_t lsz)
{
    char prefix[64];
    char b[32], r[32], l[32];

    if (sscanf(topic, "%63[^/]/block%31[^/]/room%31[^/]/%31s", prefix, b, r, l) != 4)
        return -1;
    snprintf(block, bsz, "%s", b);
    snprintf(room, rsz, "%s", r);
    snprintf(leaf, lsz, "%s", l);
    return 0;
}

static void handle_alert(const char *block, const char *room, const char *payload)
{
    unsigned int seq = 0, adc = 0;
    char pblock[16] = "?", proom[16] = "?", ptime[16] = "--:--";
    double temp = 0.0;

    printf("\n========== FIRE ALERT ==========\n");
    if (sscanf(payload,
               "DANGER #%u | Block %15s Room %15s | Time %15s | Temp %lf C | ADC %u",
               &seq, pblock, proom, ptime, &temp, &adc) == 6) {
        printf("Alert #   : %u\n", seq);
        printf("Location  : Block %s, Room %s\n", pblock, proom);
        printf("Time      : %s\n", ptime);
        printf("Temp      : %.2f C\n", temp);
        printf("ADC raw   : %u\n", adc);
    } else {
        /* unknown format: still show everything */
        printf("Location  : Block %s, Room %s (from topic)\n", block, room);
        printf("Message   : %s\n", payload);
    }
    printf("================================\n");
    fflush(stdout);
}

static int message_arrived(void *context, char *topicName, int topicLen,
                           MQTTClient_message *message)
{
    char block[32], room[32], leaf[32];
    char *payload;

    (void)context;
    (void)topicLen;

    payload = malloc(message->payloadlen + 1);
    if (payload != NULL) {
        memcpy(payload, message->payload, message->payloadlen);
        payload[message->payloadlen] = '\0';

        if (parse_topic(topicName, block, sizeof(block), room, sizeof(room),
                        leaf, sizeof(leaf)) == 0) {
            if (strcmp(leaf, "alert") == 0) {
                handle_alert(block, room, payload);
            } else if (strcmp(leaf, "status") == 0) {
                printf("[STATUS] Block %s Room %s device is %s%s\n", block, room,
                       payload, message->retained ? " (retained)" : "");
                fflush(stdout);
            }
        } else {
            printf("[INFO] unexpected topic %s: %s\n", topicName, payload);
        }
        free(payload);
    }

    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);
    return 1;
}

static void connection_lost(void *context, char *cause)
{
    (void)context;
    printf("Connection lost: %s - will reconnect\n", cause ? cause : "unknown");
    connected = 0;
}

static int connect_and_subscribe(MQTTClient client)
{
    MQTTClient_connectOptions options = MQTTClient_connectOptions_initializer;
    char *topics[2] = { TOPIC_ALERT, TOPIC_STATUS };
    int qos[2] = { QOS, QOS };
    int rc;

    options.keepAliveInterval = 30;
    options.cleansession = 1;          /* so we must subscribe again after each reconnect */

    rc = MQTTClient_connect(client, &options);
    if (rc != MQTTCLIENT_SUCCESS)
        return rc;

    rc = MQTTClient_subscribeMany(client, 2, topics, qos);
    if (rc != MQTTCLIENT_SUCCESS) {
        MQTTClient_disconnect(client, TIMEOUT);
        return rc;
    }
    connected = 1;
    return MQTTCLIENT_SUCCESS;
}

int main(int argc, char **argv)
{
    MQTTClient client;
    const char *broker = (argc > 1) ? argv[1] : getenv("MQTT_BROKER");
    int rc;

    if (broker == NULL || broker[0] == '\0')
        broker = DEFAULT_BROKER;

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    rc = MQTTClient_create(&client, broker, CLIENT_ID,
                           MQTTCLIENT_PERSISTENCE_NONE, NULL);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("Client create failed: %d\n", rc);
        return EXIT_FAILURE;
    }
    MQTTClient_setCallbacks(client, NULL, connection_lost, message_arrived, NULL);

    printf("Broker: %s\n", broker);
    while (running) {
        if (!connected) {
            rc = connect_and_subscribe(client);
            if (rc == MQTTCLIENT_SUCCESS) {
                printf("Connected. Subscribed to %s and %s\nWaiting for fire alerts...\n",
                       TOPIC_ALERT, TOPIC_STATUS);
                fflush(stdout);
            } else {
                printf("Broker connection/subscribe failed (%d), retrying in %d s\n",
                       rc, RETRY_SECONDS);
                fflush(stdout);
                sleep(RETRY_SECONDS);
                continue;
            }
        }
        sleep(1);   /* callbacks run on the Paho thread */
    }

    printf("\nShutting down...\n");
    if (MQTTClient_isConnected(client))
        MQTTClient_disconnect(client, TIMEOUT);
    MQTTClient_destroy(&client);
    return EXIT_SUCCESS;
}
