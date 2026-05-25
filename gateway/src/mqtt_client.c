#include "mqtt_client.h"
#include "log_manager.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mosquitto.h>

struct mosquitto *g_mosq = NULL;

static void on_connect(struct mosquitto *mosq, void *obj, int rc) {
    (void)obj;
    if (rc == 0) {
        LOG_INFO("MQTT 已连接 broker");
    } else {
        LOG_ERROR("MQTT 连接失败 (rc=%d)", rc);
    }
}

static void on_disconnect(struct mosquitto *mosq, void *obj, int rc) {
    (void)obj, (void)mosq;
    if (rc != 0) {
        LOG_WARN("MQTT 断开 (rc=%d)，将自动重连", rc);
    }
}

static void publish_data(MqttClient_t *mc, struct mosquitto *mosq) {
    char payload[2048];
    int pos = 0;

    pos += snprintf(payload + pos, sizeof(payload) - pos,
        "{\"timestamp\":%llu,\"device\":\"rk3566_gateway\",\"data\":[",
        (unsigned long long)Utils_GetTimeMs());

    /* 从 SQLite 取最近数据 */
    if (mc->db && mc->db->db) {
        int64_t now = Utils_GetTimeMs();
        DataResult_t result = SqliteStorage_Query(mc->db, -1, now - 60000, now, 10, 0);

        for (int i = 0; i < result.count && pos < (int)sizeof(payload) - 128; i++) {
            DataRow_t *r = &result.rows[i];
            pos += snprintf(payload + pos, sizeof(payload) - pos,
                "%s{\"ts\":%lld,\"type\":%d,\"addr\":%d,\"len\":%d}",
                i > 0 ? "," : "",
                (long long)r->timestamp, r->type, r->addr, r->payload_len);
        }
        SqliteStorage_FreeResult(&result);

        if (result.count == 0) {
            pos += snprintf(payload + pos, sizeof(payload) - pos,
                "{\"ts\":%llu,\"type\":0,\"addr\":0,\"info\":\"no_data\"}",
                (unsigned long long)now);
        }
    } else {
        pos += snprintf(payload + pos, sizeof(payload) - pos,
            "{\"ts\":%llu,\"type\":0,\"addr\":0,\"info\":\"db_unavailable\"}",
            (unsigned long long)Utils_GetTimeMs());
    }

    pos += snprintf(payload + pos, sizeof(payload) - pos, "]}");

    int ret = mosquitto_publish(mosq, NULL, mc->topic, strlen(payload), payload, 0, false);
    if (ret == MOSQ_ERR_SUCCESS) {
        LOG_INFO("MQTT 已发布到 %s (%zu bytes)", mc->topic, strlen(payload));
    } else {
        LOG_WARN("MQTT 发布失败 (ret=%d)", ret);
    }
}

static void *mqtt_thread(void *arg) {
    MqttClient_t *mc = (MqttClient_t *)arg;

    mosquitto_lib_init();

    g_mosq = mosquitto_new(mc->client_id, true, NULL);
    if (!g_mosq) {
        LOG_ERROR("MQTT mosquitto_new 失败");
        return NULL;
    }

    mosquitto_connect_callback_set(g_mosq, on_connect);
    mosquitto_disconnect_callback_set(g_mosq, on_disconnect);

    LOG_INFO("MQTT 正在连接 %s:%d (client_id=%s, topic=%s)",
             mc->broker, mc->port, mc->client_id, mc->topic);

    int ret = mosquitto_connect_async(g_mosq, mc->broker, mc->port, 60);
    if (ret != MOSQ_ERR_SUCCESS) {
        LOG_ERROR("MQTT connect_async 失败 (ret=%d)", ret);
        mosquitto_destroy(g_mosq);
        g_mosq = NULL;
        return NULL;
    }

    mosquitto_loop_start(g_mosq);

    /* 等待连接建立 */
    Utils_SleepMs(500);

    while (mc->running) {
        publish_data(mc, g_mosq);
        Utils_SleepMs(mc->interval_ms);
    }

    LOG_INFO("MQTT 线程退出中...");
    mosquitto_loop_stop(g_mosq, true);
    mosquitto_disconnect(g_mosq);
    mosquitto_destroy(g_mosq);
    g_mosq = NULL;
    mosquitto_lib_cleanup();

    return NULL;
}

int MqttClient_Init(MqttClient_t *mc, const AppConfig_t *cfg, SqliteStorage_t *db) {
    mc->running = 0;
    strncpy(mc->broker, cfg->mqtt_broker, sizeof(mc->broker) - 1);
    mc->port = cfg->mqtt_port;
    strncpy(mc->topic, cfg->mqtt_topic, sizeof(mc->topic) - 1);
    strncpy(mc->client_id, cfg->mqtt_client_id, sizeof(mc->client_id) - 1);
    mc->interval_ms = cfg->mqtt_interval_ms;
    mc->db = db;
    return 0;
}

void MqttClient_Start(MqttClient_t *mc) {
    mc->running = 1;
    pthread_create(&mc->thread, NULL, mqtt_thread, mc);
}

void MqttClient_Stop(MqttClient_t *mc) {
    mc->running = 0;
    pthread_join(mc->thread, NULL);
}
