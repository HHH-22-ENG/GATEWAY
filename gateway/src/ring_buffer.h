#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint8_t  *buf;
    size_t    capacity;
    size_t    head;
    size_t    tail;
    int       full;
} RingBuffer_t;

int  RingBuffer_Init(RingBuffer_t *rb, size_t capacity);
void RingBuffer_Deinit(RingBuffer_t *rb);
int  RingBuffer_Put(RingBuffer_t *rb, const uint8_t *data, size_t len);
int  RingBuffer_Get(RingBuffer_t *rb, uint8_t *out, size_t len);
size_t RingBuffer_Used(RingBuffer_t *rb);
size_t RingBuffer_Free(RingBuffer_t *rb);
void RingBuffer_Reset(RingBuffer_t *rb);

#endif
