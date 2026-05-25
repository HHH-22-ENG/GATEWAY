#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include "log_manager.h"

typedef struct {
    /* Modbus */
    char   modbus_device[64];
    int    modbus_baud;
    int    modbus_slave;
    int    modbus_gpio;
    int    modbus_interval_ms;

    /* CAN */
    char   can_interface[16];
    int    can_bitrate;

    /* TCP */
    int    tcp_port;

    /* MQTT */
    char   mqtt_broker[128];
    int    mqtt_port;
    char   mqtt_topic[128];
    char   mqtt_client_id[64];
    int    mqtt_interval_ms;

    /* Logging */
    char   log_file[256];
    int    log_level;
    int    log_max_size;

    /* Storage */
    char   db_path[256];
} AppConfig_t;

/* 默认配置 */
extern const AppConfig_t g_default_config;

int  Config_Load(const char *filepath, AppConfig_t *cfg);
int  Config_Save(const char *filepath, const AppConfig_t *cfg);
void Config_Print(const AppConfig_t *cfg);

#endif
