#ifndef CAN_COLLECTOR_H
#define CAN_COLLECTOR_H

#include <stdint.h>
#include <pthread.h>
#include <linux/can.h>

typedef struct {
    int sock;
    int ifindex;
    pthread_t thread;
    volatile int running;
    void (*on_frame)(struct can_frame *frame);
} CanCollector_t;

int  CanCollector_Init(CanCollector_t *cc, const char *ifname);
int  CanCollector_Start(CanCollector_t *cc);
void CanCollector_Stop(CanCollector_t *cc);
int  CanCollector_SendFrame(CanCollector_t *cc, struct can_frame *frame);

#endif
