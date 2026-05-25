#include "log_manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <pthread.h>

static struct {
    FILE        *fp;
    LogLevel_t   level;
    size_t       max_size;
    size_t       current_size;
    char         filepath[512];
    pthread_mutex_t lock;
    int          initialized;
} g_log = { .fp = NULL, .level = LOG_INFO, .max_size = 2 * 1024 * 1024, .initialized = 0 };

static const char *level_str(LogLevel_t lv) {
    switch (lv) {
        case LOG_DEBUG: return "DEBUG";
        case LOG_INFO:  return "INFO";
        case LOG_WARN:  return "WARN";
        case LOG_ERROR: return "ERROR";
        default:        return "?";
    }
}

static void rotate(void) {
    if (!g_log.fp) return;
    fclose(g_log.fp);

    char oldpath[520];
    snprintf(oldpath, sizeof(oldpath), "%s.old", g_log.filepath);
    rename(g_log.filepath, oldpath);

    g_log.fp = fopen(g_log.filepath, "w");
    g_log.current_size = 0;
    if (g_log.fp) {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        char ts[64];
        strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm);
        fprintf(g_log.fp, "[%s] [SYSTEM] 日志滚动，旧日志已保存到 %s\n", ts, oldpath);
        long sz = ftell(g_log.fp);
        g_log.current_size = sz > 0 ? (size_t)sz : 0;
    }
}

int Log_Init(const char *filepath, LogLevel_t level, size_t max_size) {
    pthread_mutex_init(&g_log.lock, NULL);
    pthread_mutex_lock(&g_log.lock);

    strncpy(g_log.filepath, filepath, sizeof(g_log.filepath) - 1);
    g_log.level = level;
    g_log.max_size = max_size > 0 ? max_size : 2 * 1024 * 1024;

    g_log.fp = fopen(filepath, "a");
    if (!g_log.fp) {
        pthread_mutex_unlock(&g_log.lock);
        return -1;
    }

    fseek(g_log.fp, 0, SEEK_END);
    long sz = ftell(g_log.fp);
    g_log.current_size = sz > 0 ? (size_t)sz : 0;
    g_log.initialized = 1;

    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm);
    fprintf(g_log.fp, "\n[%s] [SYSTEM] === 日志启动 ===\n", ts);
    fflush(g_log.fp);

    pthread_mutex_unlock(&g_log.lock);
    return 0;
}

void Log_Close(void) {
    pthread_mutex_lock(&g_log.lock);
    if (g_log.fp) {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        char ts[64];
        strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm);
        fprintf(g_log.fp, "[%s] [SYSTEM] === 日志关闭 ===\n", ts);
        fclose(g_log.fp);
        g_log.fp = NULL;
    }
    g_log.initialized = 0;
    pthread_mutex_unlock(&g_log.lock);
    pthread_mutex_destroy(&g_log.lock);
}

void Log_SetLevel(LogLevel_t level) {
    pthread_mutex_lock(&g_log.lock);
    g_log.level = level;
    pthread_mutex_unlock(&g_log.lock);
}

void Log_Write(LogLevel_t level, const char *file, int line,
               const char *fmt, ...) {
    if (!g_log.initialized || !g_log.fp) return;

    pthread_mutex_lock(&g_log.lock);

    if (level < g_log.level) {
        pthread_mutex_unlock(&g_log.lock);
        return;
    }

    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm);

    /* 先在栈上格式化消息 */
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    int n = fprintf(g_log.fp, "[%s] [%s] [%s:%d] %s\n",
                    ts, level_str(level), file, line, msg);
    if (n > 0) g_log.current_size += n;

    /* 同时输出到 stderr 方便终端查看 */
    fprintf(stderr, "[%s] [%s] %s\n", level_str(level), ts, msg);

    /* 日志滚动检查 */
    if (g_log.current_size >= g_log.max_size) {
        rotate();
    }

    fflush(g_log.fp);
    pthread_mutex_unlock(&g_log.lock);
}
