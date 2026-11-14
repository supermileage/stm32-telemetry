#ifndef TEST_SUPPORT_FREERTOS_H
#define TEST_SUPPORT_FREERTOS_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef uint32_t TickType_t;
typedef uint32_t StackType_t;
typedef struct { unsigned unused; } StaticTask_t;
typedef StaticTask_t *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);

#define portMAX_DELAY UINT32_MAX
#define portYIELD_FROM_ISR(woken) ((void)(woken))
#define pdFALSE 0
#define pdTRUE 1
#define pdPASS 1
#define tskIDLE_PRIORITY 0U
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define configASSERT(condition) assert(condition)

#ifdef __cplusplus
extern "C" {
#endif
void test_enter_critical(void);
void test_exit_critical(void);
#ifdef __cplusplus
}
#endif

#define taskENTER_CRITICAL() test_enter_critical()
#define taskEXIT_CRITICAL() test_exit_critical()

#endif
