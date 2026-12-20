#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef const char *esp_event_base_t;
typedef enum { MQTT_EVENT_CONNECTED, MQTT_EVENT_DISCONNECTED, MQTT_EVENT_DATA } esp_mqtt_event_id_t;
typedef struct esp_mqtt_client *esp_mqtt_client_handle_t;
typedef struct {
    esp_mqtt_client_handle_t client;
    const char *topic; int topic_len;
    const char *data; int data_len, total_data_len, current_data_offset;   // longer messages come in parts
    bool retain;
} esp_mqtt_event_t, *esp_mqtt_event_handle_t;
#define ESP_EVENT_ANY_ID (-1)
typedef struct {
    struct { struct { const char *uri; } address; } broker;
    struct { const char *username; const char *client_id; struct { const char *password; } authentication; } credentials;
    struct { struct { const char *topic; const char *msg; int qos; int retain; } last_will; int keepalive; } session;
    struct { int stack_size; } task;
    struct { int size; } buffer;
    struct { unsigned long long limit; } outbox;
} esp_mqtt_client_config_t;
typedef void (*esp_event_handler_t)(void *, esp_event_base_t, int32_t, void *);
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t *c);
int esp_mqtt_client_register_event(esp_mqtt_client_handle_t c, int id, esp_event_handler_t h, void *a);
int esp_mqtt_client_start(esp_mqtt_client_handle_t c);
int esp_mqtt_client_stop(esp_mqtt_client_handle_t c);
int esp_mqtt_client_destroy(esp_mqtt_client_handle_t c);
int esp_mqtt_client_publish(esp_mqtt_client_handle_t c, const char *topic, const char *data, int len, int qos, int retain);
int esp_mqtt_client_subscribe(esp_mqtt_client_handle_t c, const char *topic, int qos);
