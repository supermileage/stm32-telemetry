#ifndef TEST_FREERTOS_H
#define TEST_FREERTOS_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef uint32_t TickType_t;

#define pdFALSE 0
#define pdTRUE 1
#define pdPASS 1
#define configASSERT(condition) assert(condition)
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5U
#define portYIELD_FROM_ISR(woken) ((void)(woken))

void test_enter_critical(void);
void test_exit_critical(void);
#define taskENTER_CRITICAL() test_enter_critical()
#define taskEXIT_CRITICAL() test_exit_critical()

#endif
