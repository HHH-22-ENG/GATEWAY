#define _GNU_SOURCE
#include "tcp_server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define MAX_EVENTS 64

static int add_epoll(int epoll_fd, int fd, uint32_t events) {
    struct epoll_event ev = { .events = events, .data.fd = fd };
    return epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &ev);
}

static void close_client(int epoll_fd, int fd) {
    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
    close(fd);
}

int TcpServer_Init(TcpServer_t *srv, int port, on_request_t handler, void *ctx) {
    srv->port = port;
    srv->on_request = handler;
    srv->ctx = ctx;
    srv->running = 0;

    srv->server_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (srv->server_fd < 0) return -1;

    int opt = 1;
    setsockopt(srv->server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(port),
    };

    if (bind(srv->server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(srv->server_fd);
        return -1;
    }

    if (listen(srv->server_fd, 128) < 0) {
        close(srv->server_fd);
        return -1;
    }

    srv->epoll_fd = epoll_create1(0);
    if (srv->epoll_fd < 0) {
        close(srv->server_fd);
        return -1;
    }

    add_epoll(srv->epoll_fd, srv->server_fd, EPOLLIN | EPOLLET);
    return 0;
}

void TcpServer_Run(TcpServer_t *srv) {
    srv->running = 1;
    struct epoll_event events[MAX_EVENTS];

    while (srv->running) {
        int nfds = epoll_wait(srv->epoll_fd, events, MAX_EVENTS, 500);
        if (nfds < 0) break;

        for (int i = 0; i < nfds; i++) {
            if (events[i].data.fd == srv->server_fd) {
                for (;;) {
                    struct sockaddr_in cli_addr;
                    socklen_t cli_len = sizeof(cli_addr);
                    int cli_fd = accept4(srv->server_fd,
                        (struct sockaddr *)&cli_addr, &cli_len,
                        SOCK_NONBLOCK);
                    if (cli_fd < 0) break;

                    if (add_epoll(srv->epoll_fd, cli_fd, EPOLLIN | EPOLLET | EPOLLRDHUP) < 0) {
                        close(cli_fd);
                    }
                }
            } else {
                int fd = events[i].data.fd;

                if (events[i].events & (EPOLLRDHUP | EPOLLHUP | EPOLLERR)) {
                    close_client(srv->epoll_fd, fd);
                    continue;
                }

                char buf[8192];
                int total = 0;
                for (;;) {
                    int n = read(fd, buf + total, sizeof(buf) - total - 1);
                    if (n > 0) {
                        total += n;
                        if (total >= (int)sizeof(buf) - 1) break;
                    } else {
                        break;
                    }
                }

                if (total > 0) {
                    buf[total] = '\0';
                    if (srv->on_request)
                        srv->on_request(fd, buf, srv->ctx);
                }

                close_client(srv->epoll_fd, fd);
            }
        }
    }
}

void TcpServer_Stop(TcpServer_t *srv) {
    srv->running = 0;
    close(srv->epoll_fd);
    close(srv->server_fd);
}
