#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>

#include "ring_buffer.h"
#include "modbus_master.h"
#include "can_collector.h"
#include "tcp_server.h"
#include "http_handler.h"
#include "sqlite_storage.h"
#include "config_manager.h"
#include "log_manager.h"
#include "mqtt_client.h"
#include "watchdog.h"
#include "utils.h"

#define RINGBUF_CAPACITY (64 * 1024)
#define CONFIG_PATH "config.json"
#define VERSION "v0.6"

static volatile int g_running = 1;
static AppConfig_t  g_cfg;

static RingBuffer_t   g_ring;
static ModbusMaster_t g_modbus;
static CanCollector_t g_can;
static TcpServer_t    g_srv;
static SqliteStorage_t g_db;
static MqttClient_t   g_mqtt;
static HttpContext_t   g_http_ctx;

static void on_can_frame(struct can_frame *frame) {
    LOG_INFO("CAN ID=0x%03X DLC=%d", frame->can_id, frame->can_dlc);
    RingBuffer_Put(&g_ring, (uint8_t *)frame, sizeof(*frame));
    SqliteStorage_InsertCan(&g_db, frame->can_id, frame->data, frame->can_dlc);
}

static void *modbus_thread(void *arg) {
    (void)arg;
    uint16_t regs[10];
    LOG_INFO("Modbus 采集线程启动");

    while (g_running) {
        int ret = ModbusMaster_ReadHoldingRegisters(&g_modbus, 0, 2, regs);
        if (ret > 0) {
            LOG_INFO("Modbus slave=%d temp=%d.%d hum=%d.%d",
                     g_cfg.modbus_slave,
                     regs[0] / 10, regs[0] % 10,
                     regs[1] / 10, regs[1] % 10);
            SqliteStorage_InsertModbus(&g_db, g_cfg.modbus_slave, regs, 2);
        } else {
            LOG_WARN("Modbus 读取失败");
        }
        Utils_SleepMs(g_cfg.modbus_interval_ms > 0 ? g_cfg.modbus_interval_ms : 2000);
    }
    return NULL;
}

static void *can_thread(void *arg) {
    (void)arg;
    LOG_INFO("CAN 采集线程启动");
    CanCollector_Start(&g_can);
    while (g_running) {
        Utils_SleepMs(100);
    }
    CanCollector_Stop(&g_can);
    return NULL;
}

static void *tcp_thread(void *arg) {
    (void)arg;
    LOG_INFO("TCP 服务器启动 :%d", g_cfg.tcp_port);
    TcpServer_Run(&g_srv);
    return NULL;
}

static void *mqtt_thread_wrapper(void *arg) {
    (void)arg;
    LOG_INFO("MQTT 客户端启动");
    MqttClient_Start(&g_mqtt);
    while (g_running) {
        Utils_SleepMs(500);
    }
    MqttClient_Stop(&g_mqtt);
    return NULL;
}

static void sig_handler(int sig) {
    if (sig == SIGHUP) {
        LOG_INFO("收到 SIGHUP，重新加载配置");
        AppConfig_t new_cfg;
        if (Config_Load(CONFIG_PATH, &new_cfg) == 0) {
            g_cfg = new_cfg;
            Log_SetLevel((LogLevel_t)g_cfg.log_level);
            Config_Print(&g_cfg);
            LOG_INFO("配置已重载");
        }
        return;
    }
    g_running = 0;
}

static void setup_signal_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sig_handler;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
}

int main(int argc, char **argv) {
    /* ─── 看门狗模式 ─── */
    if (argc > 1 && strcmp(argv[1], "--watchdog") == 0) {
        int ret = Watchdog_Fork();
        if (ret > 0) return 0;   /* 父进程退出 */
        /* 子进程继续初始化 */
    }

    /* ─── 正常初始化 ─── */
    Config_Load(CONFIG_PATH, &g_cfg);

    if (Log_Init(g_cfg.log_file, (LogLevel_t)g_cfg.log_level, g_cfg.log_max_size) != 0) {
        fprintf(stderr, "日志初始化失败，使用 stderr\n");
    }

    setup_signal_handlers();

    LOG_INFO("========================================");
    LOG_INFO("RK3566 边缘计算网关 %s", VERSION);
    LOG_INFO("========================================");

    Config_Print(&g_cfg);

    if (RingBuffer_Init(&g_ring, RINGBUF_CAPACITY) != 0) {
        LOG_ERROR("环形缓冲区初始化失败");
        return 1;
    }
    LOG_INFO("RingBuf %d KB", RINGBUF_CAPACITY / 1024);

    if (SqliteStorage_Init(&g_db, g_cfg.db_path) != 0) {
        LOG_WARN("SQLite 初始化失败，无数据持久化");
    }

    int ret = ModbusMaster_Init(&g_modbus, g_cfg.modbus_device,
                                g_cfg.modbus_gpio, g_cfg.modbus_slave,
                                g_cfg.modbus_baud);
    if (ret != 0) {
        LOG_WARN("Modbus 初始化失败 (ret=%d)，仅 CAN+云端", ret);
    } else {
        LOG_INFO("Modbus %s %d slave=%d gpio=%d",
                 g_cfg.modbus_device, g_cfg.modbus_baud,
                 g_cfg.modbus_slave, g_cfg.modbus_gpio);
    }

    g_can.on_frame = on_can_frame;
    ret = CanCollector_Init(&g_can, g_cfg.can_interface);
    if (ret != 0) {
        LOG_WARN("CAN 初始化失败 (ret=%d)，仅 Modbus+云端", ret);
    } else {
        LOG_INFO("CAN %s", g_cfg.can_interface);
    }

    MqttClient_Init(&g_mqtt, &g_cfg, &g_db);
    LOG_INFO("MQTT %s:%d topic=%s interval=%dms",
             g_cfg.mqtt_broker, g_cfg.mqtt_port,
             g_cfg.mqtt_topic, g_cfg.mqtt_interval_ms);

    g_http_ctx.ring = &g_ring;
    g_http_ctx.db = &g_db;

    ret = TcpServer_Init(&g_srv, g_cfg.tcp_port, Http_HandleRequest, &g_http_ctx);
    if (ret != 0) {
        LOG_ERROR("TCP 服务器初始化失败");
        return 1;
    }
    LOG_INFO("TCP :%d", g_cfg.tcp_port);

    pthread_t tid_m, tid_c, tid_t, tid_q;
    pthread_create(&tid_m, NULL, modbus_thread, NULL);
    pthread_create(&tid_c, NULL, can_thread, NULL);
    pthread_create(&tid_t, NULL, tcp_thread, NULL);
    pthread_create(&tid_q, NULL, mqtt_thread_wrapper, NULL);

    LOG_INFO("网关已启动");
    LOG_INFO("  API:  http://<ip>:%d/api/v1/status", g_cfg.tcp_port);
    LOG_INFO("  Web:  http://<ip>:%d/", g_cfg.tcp_port);
    LOG_INFO("  Dash: http://<ip>:%d/dashboard", g_cfg.tcp_port);
    LOG_INFO("  4 线程: Modbus + CAN + TCP + MQTT");
    LOG_INFO("按 Ctrl+C 停止 | kill -HUP %d 重载配置", getpid());

    while (g_running) {
        Utils_SleepMs(500);
    }

    LOG_INFO("正在关闭所有线程...");
    g_running = 0;

    TcpServer_Stop(&g_srv);
    MqttClient_Stop(&g_mqtt);
    SqliteStorage_Close(&g_db);
    ModbusMaster_Deinit(&g_modbus);
    RingBuffer_Deinit(&g_ring);
    Log_Close();

    printf("已退出\n");
    return 0;
}
