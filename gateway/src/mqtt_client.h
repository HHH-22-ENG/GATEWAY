#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <pthread.h>
#include "sqlite_storage.h"
#include "config_manager.h"

typedef struct {
    volatile int running;
    pthread_t     thread;
    char          broker[128];
    int           port;
    char          topic[128];
    char          client_id[64];
    int           interval_ms;
    SqliteStorage_t *db;
} MqttClient_t;

int  MqttClient_Init(MqttClient_t *mc, const AppConfig_t *cfg, SqliteStorage_t *db);
void MqttClient_Start(MqttClient_t *mc);
void MqttClient_Stop(MqttClient_t *mc);

#endif
