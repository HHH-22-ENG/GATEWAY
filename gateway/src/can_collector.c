#include "can_collector.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/can.h>
#include <linux/can/raw.h>

int CanCollector_Init(CanCollector_t *cc, const char *ifname) {
    cc->running = 0;
    cc->on_frame = NULL;

    cc->sock = socket(AF_CAN, SOCK_RAW, CAN_RAW);
    if (cc->sock < 0) {
        perror("socket CAN");
        return -1;
    }

    struct ifreq ifr;
    strcpy(ifr.ifr_name, ifname);
    int ret = ioctl(cc->sock, SIOCGIFINDEX, &ifr);
    if (ret < 0) {
        perror("ioctl SIOCGIFINDEX");
        close(cc->sock);
        return -1;
    }
    cc->ifindex = ifr.ifr_ifindex;

    struct sockaddr_can addr = {
        .can_family = AF_CAN,
        .can_ifindex = cc->ifindex,
    };

    ret = bind(cc->sock, (struct sockaddr *)&addr, sizeof(addr));
    if (ret < 0) {
        perror("bind CAN");
        close(cc->sock);
        return -1;
    }

    return 0;
}

static void *can_read_thread(void *arg) {
    CanCollector_t *cc = (CanCollector_t *)arg;
    struct can_frame frame;
    fd_set fds;
    struct timeval tv;

    while (cc->running) {
        FD_ZERO(&fds);
        FD_SET(cc->sock, &fds);
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int rv = select(cc->sock + 1, &fds, NULL, NULL, &tv);
        if (rv <= 0) continue;

        int n = read(cc->sock, &frame, sizeof(frame));
        if (n == sizeof(frame) && cc->on_frame) {
            cc->on_frame(&frame);
        }
    }
    return NULL;
}

int CanCollector_Start(CanCollector_t *cc) {
    cc->running = 1;
    return pthread_create(&cc->thread, NULL, can_read_thread, cc);
}

void CanCollector_Stop(CanCollector_t *cc) {
    cc->running = 0;
    pthread_join(cc->thread, NULL);
    close(cc->sock);
}

int CanCollector_SendFrame(CanCollector_t *cc, struct can_frame *frame) {
    int n = write(cc->sock, frame, sizeof(*frame));
    return (n == sizeof(*frame)) ? 0 : -1;
}
