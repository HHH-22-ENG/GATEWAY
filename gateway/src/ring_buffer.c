#include "ring_buffer.h"
#include <stdlib.h>
#include <string.h>

int RingBuffer_Init(RingBuffer_t *rb, size_t capacity) {
    rb->buf = (uint8_t *)malloc(capacity);
    if (!rb->buf) return -1;
    rb->capacity = capacity;
    rb->head = 0;
    rb->tail = 0;
    rb->full = 0;
    return 0;
}

void RingBuffer_Deinit(RingBuffer_t *rb) {
    free(rb->buf);
    rb->buf = NULL;
}

int RingBuffer_Put(RingBuffer_t *rb, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        rb->buf[rb->head] = data[i];
        rb->head = (rb->head + 1) % rb->capacity;
        if (rb->full)
            rb->tail = (rb->tail + 1) % rb->capacity;
        if (rb->head == rb->tail)
            rb->full = 1;
    }
    return 0;
}

int RingBuffer_Get(RingBuffer_t *rb, uint8_t *out, size_t len) {
    size_t used = RingBuffer_Used(rb);
    if (used < len) return -1;
    for (size_t i = 0; i < len; i++) {
        out[i] = rb->buf[rb->tail];
        rb->tail = (rb->tail + 1) % rb->capacity;
    }
    rb->full = 0;
    return (int)len;
}

size_t RingBuffer_Used(RingBuffer_t *rb) {
    if (rb->full) return rb->capacity;
    if (rb->head >= rb->tail)
        return rb->head - rb->tail;
    return rb->capacity - (rb->tail - rb->head);
}

size_t RingBuffer_Free(RingBuffer_t *rb) {
    return rb->capacity - RingBuffer_Used(rb);
}

void RingBuffer_Reset(RingBuffer_t *rb) {
    rb->head = 0;
    rb->tail = 0;
    rb->full = 0;
}
