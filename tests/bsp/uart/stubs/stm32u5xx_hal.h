#ifndef TEST_UART_HAL_H
#define TEST_UART_HAL_H

#include <stdint.h>

#define USE_HAL_UART_REGISTER_CALLBACKS 0U
#define UART_MODE_RX 1U
#define UART_MODE_TX 2U
#define UART_WORDLENGTH_8B 8U
#define UART_PARITY_NONE 0U
#define UART_FIFOMODE_DISABLE 0U
#define HAL_UART_STATE_READY 0U
#define HAL_UART_ERROR_NONE 0U
#define NVIC_PRIORITYGROUP_4 4U

typedef enum { USART1_IRQn, USART3_IRQn, UART4_IRQn, LPUART1_IRQn } IRQn_Type;
#ifndef TEST_HAL_STATUS_DEFINED
#define TEST_HAL_STATUS_DEFINED
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
#endif
typedef struct {
    uint32_t WordLength;
    uint32_t Parity;
    uint32_t Mode;
} UART_InitTypeDef;
typedef struct {
    void *Instance;
    UART_InitTypeDef Init;
    uint32_t gState;
    uint32_t RxState;
    uint32_t FifoMode;
    uint32_t ErrorCode;
} UART_HandleTypeDef;

uint32_t __get_IPSR(void);
uint32_t HAL_GetTick(void);
uint32_t NVIC_GetPriorityGrouping(void);
uint32_t NVIC_GetEnableIRQ(IRQn_Type irq);
uint32_t NVIC_GetPriority(IRQn_Type irq);
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *uart, uint8_t *byte, uint16_t length);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *uart, const uint8_t *data,
                                   uint16_t length, uint32_t timeout);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart);

#endif
