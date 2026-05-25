#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include <stddef.h>

typedef void (*on_request_t)(int client_fd, const char *request, void *ctx);

typedef struct {
    int  server_fd;
    int  epoll_fd;
    int  port;
    on_request_t on_request;
    void *ctx;
    volatile int running;
} TcpServer_t;

int  TcpServer_Init(TcpServer_t *srv, int port, on_request_t handler, void *ctx);
void TcpServer_Run(TcpServer_t *srv);
void TcpServer_Stop(TcpServer_t *srv);

#endif
