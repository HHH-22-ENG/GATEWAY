#ifndef LOG_MANAGER_H
#define LOG_MANAGER_H

#include <stddef.h>

typedef enum {
    LOG_DEBUG = 0,
    LOG_INFO  = 1,
    LOG_WARN  = 2,
    LOG_ERROR = 3,
    LOG_NONE  = 4,
} LogLevel_t;

int  Log_Init(const char *filepath, LogLevel_t level, size_t max_size);
void Log_Close(void);
void Log_SetLevel(LogLevel_t level);
void Log_Write(LogLevel_t level, const char *file, int line,
               const char *fmt, ...) __attribute__((format(printf,4,5)));

#define LOG_DEBUG(fmt, ...)  Log_Write(LOG_DEBUG, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...)   Log_Write(LOG_INFO,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)   Log_Write(LOG_WARN,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...)  Log_Write(LOG_ERROR, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#endif
