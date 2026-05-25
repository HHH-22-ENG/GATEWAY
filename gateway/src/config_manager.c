#include "config_manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cjson/cJSON.h>

const AppConfig_t g_default_config = {
    .modbus_device   = "/dev/ttyS3",
    .modbus_baud     = 9600,
    .modbus_slave    = 1,
    .modbus_gpio     = 17,
    .modbus_interval_ms = 2000,

    .can_interface   = "can0",
    .can_bitrate     = 500000,

    .tcp_port        = 8080,

    .mqtt_broker     = "broker.emqx.io",
    .mqtt_port       = 1883,
    .mqtt_topic      = "rk3566/gateway/data",
    .mqtt_client_id  = "rk3566_gateway",
    .mqtt_interval_ms = 10000,

    .log_file        = "/tmp/gateway.log",
    .log_level       = LOG_INFO,
    .log_max_size    = 2 * 1024 * 1024,

    .db_path         = "gateway.db",
};

static int cfg_get_string(const cJSON *root, const char *key, char *out, size_t out_size) {
    cJSON *item = cJSON_GetObjectItem(root, key);
    if (cJSON_IsString(item)) {
        strncpy(out, item->valuestring, out_size - 1);
        return 0;
    }
    return -1;
}

static int cfg_get_int(const cJSON *root, const char *key, int *out) {
    cJSON *item = cJSON_GetObjectItem(root, key);
    if (cJSON_IsNumber(item)) {
        *out = item->valuedouble;
        return 0;
    }
    return -1;
}

int Config_Load(const char *filepath, AppConfig_t *cfg) {
    FILE *fp = fopen(filepath, "r");
    if (!fp) {
        LOG_WARN("配置文件 %s 不存在，使用默认配置", filepath);
        *cfg = g_default_config;
        return 0;
    }

    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    char *json = (char *)malloc(len + 1);
    if (!json) {
        fclose(fp);
        return -1;
    }
    fread(json, 1, len, fp);
    json[len] = '\0';
    fclose(fp);

    cJSON *root = cJSON_Parse(json);
    free(json);

    if (!root) {
        LOG_WARN("配置文件解析失败，使用默认配置");
        *cfg = g_default_config;
        return 0;
    }

    /* 读取各个字段，失败则用默认值 */
    *cfg = g_default_config;

    cfg_get_string(root, "modbus_device", cfg->modbus_device, sizeof(cfg->modbus_device));
    cfg_get_int(root, "modbus_baud", &cfg->modbus_baud);
    cfg_get_int(root, "modbus_slave", &cfg->modbus_slave);
    cfg_get_int(root, "modbus_gpio", &cfg->modbus_gpio);
    cfg_get_int(root, "modbus_interval_ms", &cfg->modbus_interval_ms);

    cfg_get_string(root, "can_interface", cfg->can_interface, sizeof(cfg->can_interface));
    cfg_get_int(root, "can_bitrate", &cfg->can_bitrate);

    cfg_get_int(root, "tcp_port", &cfg->tcp_port);

    cfg_get_string(root, "mqtt_broker", cfg->mqtt_broker, sizeof(cfg->mqtt_broker));
    cfg_get_int(root, "mqtt_port", &cfg->mqtt_port);
    cfg_get_string(root, "mqtt_topic", cfg->mqtt_topic, sizeof(cfg->mqtt_topic));
    cfg_get_string(root, "mqtt_client_id", cfg->mqtt_client_id, sizeof(cfg->mqtt_client_id));
    cfg_get_int(root, "mqtt_interval_ms", &cfg->mqtt_interval_ms);

    cfg_get_string(root, "log_file", cfg->log_file, sizeof(cfg->log_file));
    cfg_get_int(root, "log_level", &cfg->log_level);
    cfg_get_int(root, "log_max_size", &cfg->log_max_size);

    cfg_get_string(root, "db_path", cfg->db_path, sizeof(cfg->db_path));

    cJSON_Delete(root);
    LOG_INFO("配置已加载: %s", filepath);
    return 0;
}

int Config_Save(const char *filepath, const AppConfig_t *cfg) {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddStringToObject(root, "modbus_device", cfg->modbus_device);
    cJSON_AddNumberToObject(root, "modbus_baud", cfg->modbus_baud);
    cJSON_AddNumberToObject(root, "modbus_slave", cfg->modbus_slave);
    cJSON_AddNumberToObject(root, "modbus_gpio", cfg->modbus_gpio);
    cJSON_AddNumberToObject(root, "modbus_interval_ms", cfg->modbus_interval_ms);

    cJSON_AddStringToObject(root, "can_interface", cfg->can_interface);
    cJSON_AddNumberToObject(root, "can_bitrate", cfg->can_bitrate);

    cJSON_AddNumberToObject(root, "tcp_port", cfg->tcp_port);

    cJSON_AddStringToObject(root, "mqtt_broker", cfg->mqtt_broker);
    cJSON_AddNumberToObject(root, "mqtt_port", cfg->mqtt_port);
    cJSON_AddStringToObject(root, "mqtt_topic", cfg->mqtt_topic);
    cJSON_AddStringToObject(root, "mqtt_client_id", cfg->mqtt_client_id);
    cJSON_AddNumberToObject(root, "mqtt_interval_ms", cfg->mqtt_interval_ms);

    cJSON_AddStringToObject(root, "log_file", cfg->log_file);
    cJSON_AddNumberToObject(root, "log_level", cfg->log_level);
    cJSON_AddNumberToObject(root, "log_max_size", cfg->log_max_size);

    cJSON_AddStringToObject(root, "db_path", cfg->db_path);

    char *json = cJSON_Print(root);
    if (!json) {
        cJSON_Delete(root);
        return -1;
    }

    FILE *fp = fopen(filepath, "w");
    if (!fp) {
        free(json);
        cJSON_Delete(root);
        return -1;
    }

    fprintf(fp, "%s\n", json);
    fclose(fp);

    free(json);
    cJSON_Delete(root);
    LOG_INFO("配置已保存: %s", filepath);
    return 0;
}

void Config_Print(const AppConfig_t *cfg) {
    printf("=== 当前配置 ===\n");
    printf("  Modbus: %s %dbps slave=%d gpio=%d interval=%dms\n",
           cfg->modbus_device, cfg->modbus_baud, cfg->modbus_slave,
           cfg->modbus_gpio, cfg->modbus_interval_ms);
    printf("  CAN:    %s %d\n", cfg->can_interface, cfg->can_bitrate);
    printf("  TCP:    port %d\n", cfg->tcp_port);
    printf("  MQTT:   %s:%d topic=%s\n",
           cfg->mqtt_broker, cfg->mqtt_port, cfg->mqtt_topic);
    printf("  Log:    %s level=%d max=%dKB\n",
           cfg->log_file, cfg->log_level, cfg->log_max_size / 1024);
    printf("  DB:     %s\n", cfg->db_path);
    printf("=================\n");
}
