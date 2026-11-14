#ifndef TEST_QUEUE_H
#define TEST_QUEUE_H

#include "FreeRTOS.h"

typedef struct {
    uint8_t *storage;
    UBaseType_t capacity;
    UBaseType_t item_size;
    UBaseType_t head;
    UBaseType_t count;
} StaticQueue_t;
typedef StaticQueue_t *QueueHandle_t;

QueueHandle_t xQueueCreateStatic(UBaseType_t capacity, UBaseType_t item_size,
                                uint8_t *storage, StaticQueue_t *control);
BaseType_t xQueueReceive(QueueHandle_t queue, void *out, TickType_t wait);
BaseType_t xQueueSendFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken);

#endif
