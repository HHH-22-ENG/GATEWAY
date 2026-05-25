#ifndef SQLITE_STORAGE_H
#define SQLITE_STORAGE_H

#include <stdint.h>
#include <stddef.h>

typedef struct sqlite3 sqlite3;

typedef struct {
    sqlite3 *db;
    char     db_path[256];
} SqliteStorage_t;

/* 数据类型标签 */
typedef enum {
    DATA_TYPE_MODBUS = 0,
    DATA_TYPE_CAN    = 1,
} DataType_t;

/* 查询结果行 */
typedef struct {
    int64_t  id;
    int64_t  timestamp;
    int      type;
    int      addr;
    uint8_t  payload[8];
    int      payload_len;
} DataRow_t;

/* 查询结果集 */
typedef struct {
    DataRow_t *rows;
    int        count;
    int        capacity;
} DataResult_t;

int  SqliteStorage_Init(SqliteStorage_t *store, const char *db_path);
void SqliteStorage_Close(SqliteStorage_t *store);

int  SqliteStorage_InsertModbus(SqliteStorage_t *store, int slave_addr,
                                uint16_t *regs, int count);
int  SqliteStorage_InsertCan(SqliteStorage_t *store, uint32_t can_id,
                             const uint8_t *data, int dlc);

/* history: 按时间范围查询，limit=0 表示不限制 */
DataResult_t SqliteStorage_Query(SqliteStorage_t *store, int type,
                                 int64_t t_start, int64_t t_end,
                                 int limit, int offset);
void SqliteStorage_FreeResult(DataResult_t *result);

/* 保留最近 N 条，删除旧数据 */
int SqliteStorage_Trim(SqliteStorage_t *store, int keep_count);

#endif
