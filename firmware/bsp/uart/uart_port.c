/**
 * @file uart_port.c
 * @author Kevin Ding
 * @brief Interrupt-driven UART reception into static queues.
 */

#include "uart_port.h"
#include "usart.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

_Static_assert(USE_HAL_UART_REGISTER_CALLBACKS == 0U,
               "uart_port owns the project's global HAL UART RX callbacks.");

enum { UART_PORT_RX_BUFFER_SIZE = 256U };

struct uart_port {
    UART_HandleTypeDef *handle;
    IRQn_Type irq;

    StaticQueue_t rx_control;
    uint8_t rx_storage[UART_PORT_RX_BUFFER_SIZE * sizeof(uart_rx_byte_t)];
    QueueHandle_t rx_queue;
    uint8_t rx_byte;

    // The interrupt updates these values. Tasks read them in short critical sections.
    volatile bool rx_active;
    volatile uint32_t rx_dropped_bytes;
    volatile uint32_t rx_errors;
};

uart_port_t usart3_port;
uart_port_t lpuart1_port;

static uart_port_t *port_for_handle(const UART_HandleTypeDef *handle)
{
    if (handle == usart3_port.handle) {
        return &usart3_port;
    }
    if (handle == lpuart1_port.handle) {
        return &lpuart1_port;
    }
    return NULL;
}

static bool is_task_context(void)
{
    return __get_IPSR() == 0U && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING;
}

bool uart_port_init(uart_port_t *port)
{
    if (port == NULL || __get_IPSR() != 0U ||
        xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        return false;
    }
    if (port->rx_queue != NULL) {
        return true;
    }

    // Bind during startup so the queue storage stays zero-initialized in RAM.
    if (port == &usart3_port) {
        port->handle = &huart3;
        port->irq = USART3_IRQn;
    } else if (port == &lpuart1_port) {
        port->handle = &hlpuart1;
        port->irq = LPUART1_IRQn;
    } else {
        return false;
    }

    const UART_HandleTypeDef *handle = port->handle;
    if (handle->Instance == NULL || handle->gState != HAL_UART_STATE_READY ||
        handle->RxState != HAL_UART_STATE_READY || (handle->Init.Mode & UART_MODE_RX) == 0U ||
        handle->Init.WordLength != UART_WORDLENGTH_8B ||
        handle->Init.Parity != UART_PARITY_NONE || handle->FifoMode != UART_FIFOMODE_DISABLE) {
        return false;
    }

    /* All implemented priority bits must be preemption bits, as HAL_Init sets. */
    configASSERT(NVIC_GetPriorityGrouping() == NVIC_PRIORITYGROUP_4);

    port->rx_queue = xQueueCreateStatic(UART_PORT_RX_BUFFER_SIZE,
        sizeof(uart_rx_byte_t), port->rx_storage, &port->rx_control);
    return port->rx_queue != NULL;
}

bool uart_port_start_rx(uart_port_t *port)
{
    if (!is_task_context() || port == NULL || port->rx_queue == NULL ||
        NVIC_GetEnableIRQ(port->irq) == 0U ||
        NVIC_GetPriority(port->irq) < configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY) {
        return false;
    }

    /* Receive_IT only sets state/registers. Mask the UART IRQ until rx_active
     * is published, including when an already pending byte arrives immediately. */
    taskENTER_CRITICAL();
    if (!port->rx_active) {
        port->rx_active = HAL_UART_Receive_IT(port->handle, &port->rx_byte, 1U) == HAL_OK;
        if (!port->rx_active) {
            ++port->rx_errors;
        }
    }

    bool active = port->rx_active;
    taskEXIT_CRITICAL();

    return active;
}

size_t uart_port_read(uart_port_t *port, uint8_t *destination, size_t capacity,
                     uint32_t timeout_ms)
{
    if (!is_task_context() || port == NULL || port->rx_queue == NULL ||
        destination == NULL || capacity == 0U) {
        return 0U;
    }

    TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    size_t count = 0U;
    uart_rx_byte_t received;
    while (count < capacity &&
           xQueueReceive(port->rx_queue, &received, count == 0U ? timeout_ticks : 0U) == pdPASS) {
        destination[count++] = received.byte;
    }
    return count;
}

size_t uart_port_read_timestamped(uart_port_t *port, uart_rx_byte_t *destination,
                                 size_t capacity, uint32_t timeout_ms)
{
    if (!is_task_context() || port == NULL || port->rx_queue == NULL ||
        destination == NULL || capacity == 0U) {
        return 0U;
    }

    TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    size_t count = 0U;
    while (count < capacity &&
           xQueueReceive(port->rx_queue, &destination[count],
                         count == 0U ? timeout_ticks : 0U) == pdPASS) {
        ++count;
    }
    return count;
}

uart_rx_status_t uart_port_get_rx_status(const uart_port_t *port)
{
    uart_rx_status_t status = {0};

    if (!is_task_context() || port == NULL || port->rx_queue == NULL) {
        return status;
    }

    taskENTER_CRITICAL();
    status.active = port->rx_active;
    status.dropped_bytes = port->rx_dropped_bytes;
    status.errors = port->rx_errors;
    taskEXIT_CRITICAL();

    return status;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *handle)
{
    uart_port_t *port = port_for_handle(handle);
    if (port == NULL || !port->rx_active) {
        return;
    }

    /* HAL may report completion before its error callback. Rearming here would
     * clear ErrorCode and hide the error. Leave recovery to ErrorCallback. */
    if (handle->ErrorCode != HAL_UART_ERROR_NONE) {
        return;
    }

    BaseType_t woken = pdFALSE;
    uart_rx_byte_t received = {
        .tick_ms = HAL_GetTick(),
        .byte = port->rx_byte
    };
    if (xQueueSendFromISR(port->rx_queue, &received, &woken) != pdPASS) {
        ++port->rx_dropped_bytes;
    }

    port->rx_active = HAL_UART_Receive_IT(handle, &port->rx_byte, 1U) == HAL_OK;
    if (!port->rx_active) {
        ++port->rx_errors;
    }

    portYIELD_FROM_ISR(woken);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *handle)
{
    uart_port_t *port = port_for_handle(handle);
    if (port == NULL || !port->rx_active) {
        return;
    }

    ++port->rx_errors;

    /* HAL clears the hardware error flags. Restart reception only if HAL stopped
     * it. Noise and framing errors can leave reception running. A failed restart
     * counts as part of this error. */
    if (handle->RxState == HAL_UART_STATE_READY) {
        port->rx_active = HAL_UART_Receive_IT(handle, &port->rx_byte, 1U) == HAL_OK;
    }
}
