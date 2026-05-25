#include "sqlite_storage.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>

int SqliteStorage_Init(SqliteStorage_t *store, const char *db_path) {
    strncpy(store->db_path, db_path, sizeof(store->db_path) - 1);

    int rc = sqlite3_open(db_path, &store->db);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[SQLite] 打开失败: %s\n", sqlite3_errmsg(store->db));
        return -1;
    }

    const char *sql =
        "CREATE TABLE IF NOT EXISTS data ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  timestamp INTEGER NOT NULL,"
        "  type INTEGER NOT NULL,"
        "  addr INTEGER NOT NULL,"
        "  payload BLOB,"
        "  payload_len INTEGER"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_data_ts ON data(timestamp);"
        "CREATE INDEX IF NOT EXISTS idx_data_type ON data(type);";

    char *err = NULL;
    rc = sqlite3_exec(store->db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[SQLite] 建表失败: %s\n", err);
        sqlite3_free(err);
        sqlite3_close(store->db);
        return -1;
    }

    printf("[SQLite] 已打开: %s\n", db_path);
    return 0;
}

void SqliteStorage_Close(SqliteStorage_t *store) {
    if (store->db) {
        sqlite3_close(store->db);
        store->db = NULL;
    }
}

int SqliteStorage_InsertModbus(SqliteStorage_t *store, int slave_addr,
                               uint16_t *regs, int count) {
    sqlite3_stmt *stmt;
    const char *sql =
        "INSERT INTO data (timestamp, type, addr, payload, payload_len) "
        "VALUES (?1, 0, ?2, ?3, ?4)";

    if (sqlite3_prepare_v2(store->db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return -1;

    sqlite3_bind_int64(stmt, 1, Utils_GetTimeMs());
    sqlite3_bind_int(stmt, 2, slave_addr);
    sqlite3_bind_blob(stmt, 3, regs, count * sizeof(uint16_t), SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, count * sizeof(uint16_t));

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return (rc == SQLITE_DONE) ? 0 : -1;
}

int SqliteStorage_InsertCan(SqliteStorage_t *store, uint32_t can_id,
                            const uint8_t *data, int dlc) {
    sqlite3_stmt *stmt;
    const char *sql =
        "INSERT INTO data (timestamp, type, addr, payload, payload_len) "
        "VALUES (?1, 1, ?2, ?3, ?4)";

    if (sqlite3_prepare_v2(store->db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return -1;

    sqlite3_bind_int64(stmt, 1, Utils_GetTimeMs());
    sqlite3_bind_int(stmt, 2, (int)can_id);
    sqlite3_bind_blob(stmt, 3, data, dlc, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, dlc);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return (rc == SQLITE_DONE) ? 0 : -1;
}

DataResult_t SqliteStorage_Query(SqliteStorage_t *store, int type,
                                 int64_t t_start, int64_t t_end,
                                 int limit, int offset) {
    DataResult_t result = { .rows = NULL, .count = 0, .capacity = 0 };

    const char *sql_base =
        "SELECT id, timestamp, type, addr, payload, payload_len "
        "FROM data WHERE type=?1 AND timestamp>=?2 AND timestamp<=?3 "
        "ORDER BY timestamp DESC";
    const char *sql_limit =
        "SELECT id, timestamp, type, addr, payload, payload_len "
        "FROM data WHERE type=?1 AND timestamp>=?2 AND timestamp<=?3 "
        "ORDER BY timestamp DESC LIMIT ?4 OFFSET ?5";

    const char *sql = (limit > 0) ? sql_limit : sql_base;

    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(store->db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return result;

    sqlite3_bind_int(stmt, 1, type);
    sqlite3_bind_int64(stmt, 2, t_start);
    sqlite3_bind_int64(stmt, 3, t_end);
    if (limit > 0) {
        sqlite3_bind_int(stmt, 4, limit);
        sqlite3_bind_int(stmt, 5, offset);
    }

    result.capacity = 64;
    result.rows = (DataRow_t *)malloc(sizeof(DataRow_t) * result.capacity);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (result.count >= result.capacity) {
            result.capacity *= 2;
            result.rows = (DataRow_t *)realloc(result.rows,
                sizeof(DataRow_t) * result.capacity);
        }

        DataRow_t *row = &result.rows[result.count++];
        row->id = sqlite3_column_int64(stmt, 0);
        row->timestamp = sqlite3_column_int64(stmt, 1);
        row->type = sqlite3_column_int(stmt, 2);
        row->addr = sqlite3_column_int(stmt, 3);

        const void *blob = sqlite3_column_blob(stmt, 4);
        row->payload_len = sqlite3_column_bytes(stmt, 4);
        if (blob && row->payload_len > 0) {
            int cp = row->payload_len > 8 ? 8 : row->payload_len;
            memcpy(row->payload, blob, cp);
            row->payload_len = cp;
        } else {
            row->payload_len = 0;
        }
    }

    sqlite3_finalize(stmt);
    return result;
}

void SqliteStorage_FreeResult(DataResult_t *result) {
    free(result->rows);
    result->rows = NULL;
    result->count = 0;
    result->capacity = 0;
}

int SqliteStorage_Trim(SqliteStorage_t *store, int keep_count) {
    char sql[256];
    snprintf(sql, sizeof(sql),
        "DELETE FROM data WHERE id <= (SELECT id FROM data ORDER BY id DESC LIMIT 1 OFFSET %d)",
        keep_count);

    char *err = NULL;
    int rc = sqlite3_exec(store->db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[SQLite] trim 失败: %s\n", err);
        sqlite3_free(err);
        return -1;
    }
    /* VACUUM 回收空间 */
    sqlite3_exec(store->db, "VACUUM", NULL, NULL, NULL);
    return 0;
}
