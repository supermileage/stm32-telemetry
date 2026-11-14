#include "uart/uart_port.h"
#include "task.h"
#include "usart.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

UART_HandleTypeDef huart1;
UART_HandleTypeDef huart3;
UART_HandleTypeDef huart4;
UART_HandleTypeDef hlpuart1;

static uart_port_t port;
static uart_port_t fcc_port;
static uint32_t tick_ms;
static uint32_t irq_number;
static unsigned critical_depth;
static BaseType_t scheduler_state = taskSCHEDULER_NOT_STARTED;
static uint8_t *receive_target;
static uint8_t *fcc_receive_target;
static uint32_t fcc_irq_enabled;
static uint32_t fcc_irq_priority = 5U;
static HAL_StatusTypeDef next_receive_result = HAL_OK;
static TickType_t first_receive_wait;
static unsigned receive_calls;

uint32_t __get_IPSR(void) { return irq_number; }
uint32_t HAL_GetTick(void) { return tick_ms; }
uint32_t NVIC_GetPriorityGrouping(void) { return NVIC_PRIORITYGROUP_4; }
uint32_t NVIC_GetEnableIRQ(IRQn_Type irq)
{
    return irq == LPUART1_IRQn ? fcc_irq_enabled : 1U;
}
uint32_t NVIC_GetPriority(IRQn_Type irq)
{
    return irq == LPUART1_IRQn ? fcc_irq_priority : 5U;
}
BaseType_t xTaskGetSchedulerState(void) { return scheduler_state; }
void test_enter_critical(void) { ++critical_depth; }
void test_exit_critical(void) { assert(critical_depth > 0U); --critical_depth; }

QueueHandle_t xQueueCreateStatic(UBaseType_t capacity, UBaseType_t item_size,
                                uint8_t *storage, StaticQueue_t *control)
{
    *control = (StaticQueue_t){.storage = storage, .capacity = capacity, .item_size = item_size};
    return control;
}

BaseType_t xQueueSendFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken)
{
    assert(irq_number != 0U);
    (void)woken;
    if (queue->count == queue->capacity) {
        return pdFALSE;
    }
    UBaseType_t tail = (queue->head + queue->count) % queue->capacity;
    memcpy(queue->storage + tail * queue->item_size, item, queue->item_size);
    ++queue->count;
    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *out, TickType_t wait)
{
    if (receive_calls++ == 0U) {
        first_receive_wait = wait;
    } else {
        assert(wait == 0U);
    }
    if (queue->count == 0U) {
        return pdFALSE;
    }
    memcpy(out, queue->storage + queue->head * queue->item_size, queue->item_size);
    queue->head = (queue->head + 1U) % queue->capacity;
    --queue->count;
    return pdPASS;
}

SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *control)
{
    control->available = pdTRUE;
    return control;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t wait)
{
    (void)wait;
    BaseType_t available = semaphore->available;
    semaphore->available = pdFALSE;
    return available;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore)
{
    semaphore->available = pdTRUE;
    return pdPASS;
}

HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *uart, uint8_t *byte, uint16_t length)
{
    assert(length == 1U);
    HAL_StatusTypeDef result = next_receive_result;
    next_receive_result = HAL_OK;
    if (result == HAL_OK) {
        if (uart == &hlpuart1) {
            fcc_receive_target = byte;
        } else {
            receive_target = byte;
        }
        uart->ErrorCode = HAL_UART_ERROR_NONE;
        uart->RxState = 1U;
    }
    return result;
}

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *uart, const uint8_t *data,
                                   uint16_t length, uint32_t timeout)
{
    (void)uart;
    (void)data;
    (void)length;
    (void)timeout;
    return HAL_OK;
}

static void inject_byte(uint8_t byte, uint32_t received_ms)
{
    assert(port.rx_active && receive_target != NULL);
    *receive_target = byte;
    tick_ms = received_ms;
    huart3.RxState = HAL_UART_STATE_READY;
    irq_number = 1U;
    HAL_UART_RxCpltCallback(&huart3);
    irq_number = 0U;
}

static void test_receive_times(void)
{
    inject_byte('$', UINT32_MAX);
    inject_byte('A', 0U);
    tick_ms = 500U;
    uart_rx_byte_t bytes[4];
    receive_calls = 0U;
    assert(uart_port_read_timed(&port, bytes, 4U, 20U) == 2U);
    assert(first_receive_wait == 20U);
    assert(bytes[0].byte == '$' && bytes[0].tick_ms == UINT32_MAX);
    assert(bytes[1].byte == 'A' && bytes[1].tick_ms == 0U);

    inject_byte('B', 501U);
    uint8_t plain[2];
    receive_calls = 0U;
    assert(uart_port_read(&port, plain, sizeof(plain), 10U) == 1U);
    assert(first_receive_wait == 10U && plain[0] == 'B');
    puts("PASS: UART receive timestamps and plain reads");
}

static void test_overflow(void)
{
    for (unsigned i = 0U; i < UART_PORT_RX_BUFFER_SIZE; ++i) {
        inject_byte((uint8_t)i, 1000U + i);
    }
    inject_byte('Z', 2000U);
    uart_rx_status_t status = uart_port_rx_status(&port);
    assert(status.active && status.dropped_bytes == 1U && status.errors == 0U);

    uart_rx_byte_t bytes[UART_PORT_RX_BUFFER_SIZE];
    receive_calls = 0U;
    assert(uart_port_read_timed(&port, bytes, UART_PORT_RX_BUFFER_SIZE, 0U) ==
           UART_PORT_RX_BUFFER_SIZE);
    for (unsigned i = 0U; i < UART_PORT_RX_BUFFER_SIZE; ++i) {
        assert(bytes[i].byte == (uint8_t)i && bytes[i].tick_ms == 1000U + i);
    }
    inject_byte('N', 2001U);
    receive_calls = 0U;
    assert(uart_port_read_timed(&port, bytes, 1U, 0U) == 1U);
    assert(bytes[0].byte == 'N' && bytes[0].tick_ms == 2001U);
    puts("PASS: UART overflow preserves queued bytes and timestamps");
}

static void test_error_recovery(void)
{
    huart3.ErrorCode = 1U;
    inject_byte('X', 3000U);
    irq_number = 1U;
    HAL_UART_ErrorCallback(&huart3);
    irq_number = 0U;
    uart_rx_status_t status = uart_port_rx_status(&port);
    assert(status.active && status.errors == 1U);

    uart_rx_byte_t bytes[2];
    receive_calls = 0U;
    assert(uart_port_read_timed(&port, bytes, 2U, 0U) == 0U);
    next_receive_result = HAL_ERROR;
    inject_byte('R', 3001U);
    status = uart_port_rx_status(&port);
    assert(!status.active && status.errors == 2U);
    assert(uart_port_start_rx(&port));
    inject_byte('S', 3002U);
    receive_calls = 0U;
    assert(uart_port_read_timed(&port, bytes, 2U, 0U) == 2U);
    assert(bytes[0].byte == 'R' && bytes[0].tick_ms == 3001U);
    assert(bytes[1].byte == 'S' && bytes[1].tick_ms == 3002U);
    puts("PASS: UART error and restart handling");
}

static void test_independent_fcc_uart(void)
{
    assert(!uart_port_start_rx(&fcc_port));
    fcc_irq_enabled = 1U;
    fcc_irq_priority = 4U;
    assert(!uart_port_start_rx(&fcc_port));
    fcc_irq_priority = 5U;
    assert(uart_port_start_rx(&fcc_port));

    inject_byte('G', 4000U);
    assert(fcc_receive_target != NULL);
    *fcc_receive_target = 'F';
    tick_ms = 4001U;
    hlpuart1.RxState = HAL_UART_STATE_READY;
    irq_number = 1U;
    HAL_UART_RxCpltCallback(&hlpuart1);
    irq_number = 0U;

    uart_rx_byte_t byte;
    receive_calls = 0U;
    assert(uart_port_read_timed(&fcc_port, &byte, 1U, 0U) == 1U);
    assert(byte.byte == 'F' && byte.tick_ms == 4001U);
    receive_calls = 0U;
    assert(uart_port_read_timed(&port, &byte, 1U, 0U) == 1U);
    assert(byte.byte == 'G' && byte.tick_ms == 4000U);

    const uart_rx_status_t gps_before = uart_port_rx_status(&port);
    hlpuart1.ErrorCode = 1U;
    hlpuart1.RxState = HAL_UART_STATE_READY;
    irq_number = 1U;
    HAL_UART_ErrorCallback(&hlpuart1);
    irq_number = 0U;
    const uart_rx_status_t fcc_status = uart_port_rx_status(&fcc_port);
    const uart_rx_status_t gps_after = uart_port_rx_status(&port);
    assert(fcc_status.active && fcc_status.errors == 1U);
    assert(gps_after.active && gps_after.errors == gps_before.errors &&
           gps_after.dropped_bytes == gps_before.dropped_bytes);
    puts("PASS: independent GPS/FCC UART reception, IRQ checks and error recovery");
}

int main(void)
{
    huart3.Instance = &huart3;
    huart3.Init.WordLength = UART_WORDLENGTH_8B;
    huart3.Init.Mode = UART_MODE_RX | UART_MODE_TX;
    assert(uart_port_init(&port, &huart3));
    hlpuart1.Instance = &hlpuart1;
    hlpuart1.Init.WordLength = UART_WORDLENGTH_8B;
    hlpuart1.Init.Mode = UART_MODE_RX | UART_MODE_TX;
    assert(uart_port_init(&fcc_port, &hlpuart1));
    scheduler_state = taskSCHEDULER_RUNNING;
    assert(uart_port_start_rx(&port));
    test_receive_times();
    test_overflow();
    test_error_recovery();
    test_independent_fcc_uart();
    assert(critical_depth == 0U);
    return 0;
}
