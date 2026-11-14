#ifndef TEST_SUPPORT_TASK_H
#define TEST_SUPPORT_TASK_H

#include "FreeRTOS.h"

#define taskSCHEDULER_NOT_STARTED 0
#define taskSCHEDULER_RUNNING 2
#define taskSCHEDULER_SUSPENDED 3

#ifdef __cplusplus
extern "C" {
#endif
TaskHandle_t xTaskCreateStatic(TaskFunction_t function, const char *name, uint32_t depth,
                              void *argument, UBaseType_t priority, StackType_t *stack,
                              StaticTask_t *control);
TickType_t xTaskGetTickCount(void);
void vTaskSuspend(TaskHandle_t task);
BaseType_t xTaskGetSchedulerState(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t *last_wake, TickType_t interval);
#ifdef __cplusplus
}
#endif

#endif
