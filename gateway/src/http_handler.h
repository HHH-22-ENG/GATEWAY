#ifndef HTTP_HANDLER_H
#define HTTP_HANDLER_H

#include "ring_buffer.h"
#include "sqlite_storage.h"

typedef struct {
    RingBuffer_t    *ring;
    SqliteStorage_t *db;
} HttpContext_t;

void Http_HandleRequest(int client_fd, const char *request, void *ctx);

#endif
