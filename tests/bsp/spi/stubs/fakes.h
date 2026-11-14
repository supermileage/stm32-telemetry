#pragma once
/* Host-only HAL/FreeRTOS model. Production builds use the bundled headers. */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int BaseType_t;
typedef uint32_t TickType_t;
typedef void *TaskHandle_t;
typedef struct { bool taken; TaskHandle_t owner; } StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;
#define pdFALSE 0
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
#define configTICK_RATE_HZ 1000U
#define portMAX_DELAY UINT32_MAX
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5U
#define taskSCHEDULER_NOT_STARTED 1
#define taskSCHEDULER_RUNNING 2
#define taskSCHEDULER_SUSPENDED 0
#define configASSERT(x) assert(x)

uint32_t __get_IPSR(void);
BaseType_t xTaskGetSchedulerState(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *);
BaseType_t xSemaphoreTake(SemaphoreHandle_t, TickType_t);
BaseType_t xSemaphoreGive(SemaphoreHandle_t);
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t);
void enter_critical(void);
void exit_critical(void);
void yield_from_isr(BaseType_t);
#define taskENTER_CRITICAL() enter_critical()
#define taskEXIT_CRITICAL() exit_critical()
#define portYIELD_FROM_ISR(woken) yield_from_isr(woken)

typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint16_t high; } GPIO_TypeDef;
typedef struct {
    uint32_t Mode, Direction, DataSize, FirstBit, NSS, TIMode, CRCCalculation;
    uint32_t BaudRatePrescaler, CLKPolarity, CLKPhase;
} SPI_InitTypeDef;
typedef struct { void *Instance; SPI_InitTypeDef Init; int State; } SPI_HandleTypeDef;
#define HAL_SPI_STATE_READY 1
#define SPI_MODE_MASTER 1
#define SPI_DIRECTION_2LINES 2
#define SPI_DATASIZE_8BIT 8
#define SPI_FIRSTBIT_MSB 0
#define SPI_NSS_SOFT 1
#define SPI_TIMODE_DISABLE 0
#define SPI_CRCCALCULATION_DISABLE 0
#define SPI_CFG1_MBR 7
#define SPI_CFG1_MBR_Pos 0
#define SPI_POLARITY_LOW 0
#define SPI_PHASE_1EDGE 0
#define RCC_PERIPHCLK_SPI1 1
extern SPI_HandleTypeDef hspi1;
void HAL_GPIO_WritePin(GPIO_TypeDef *, uint16_t, GPIO_PinState);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *, const uint8_t *, uint8_t *, uint16_t, uint32_t);
uint32_t HAL_GetTick(void);
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t);

#ifdef __cplusplus
}
#endif
