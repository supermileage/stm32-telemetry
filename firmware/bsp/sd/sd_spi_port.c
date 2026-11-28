/**
 * @file sd_spi_port.c
 * @author Kevin Ding
 * @brief SD card chip select and transfers over the shared SPI1 bus.
 */

#include "sd_spi_port.h"
#include "sd_card.h"
#include "spi/spi_bus.h"
#include "main.h"
#include "spi.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

static const uint32_t bus_wait_ms = 50U;
static const uint32_t transfer_timeout_ms = 50U;
static const uint32_t maximum_sck_hz = 400000U;

typedef struct {
    SD_Card card;
    TaskHandle_t owner;
    uint32_t sck_hz;
    bool bound;
    bool active;
    bool failed;
} sd_spi_port_t;

static sd_spi_port_t port;

static bool is_port_owner(void)
{
    return __get_IPSR() == 0U && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING &&
           port.owner != NULL &&
           port.owner == xTaskGetCurrentTaskHandle();
}

static bool transfer(sd_spi_port_t *p, const uint8_t *tx, uint8_t *rx, uint16_t length)
{
    // The byte callback cannot return errors, so sd_spi_port_end() reports them.
    if (!p->active || p->failed ||
        !spi_bus_transfer(&spi1_bus, tx, rx, length, transfer_timeout_ms)) {
        p->failed = true;
        return false;
    }
    return true;
}

static uint8_t exchange(void *context, uint8_t tx)
{
    sd_spi_port_t *p = context;
    uint8_t rx = 0xFFU;
    (void)transfer(p, &tx, &rx, 1U);
    return rx;
}

static int receive(void *context, uint8_t *rx, uint16_t length)
{
    sd_spi_port_t *p = context;
    uint8_t dummy[32];
    // Small chunks provide read clocks without a sector-sized scratch buffer.
    memset(dummy, 0xFF, sizeof(dummy));
    while (length != 0U) {
        uint16_t chunk = length < sizeof(dummy) ? length : sizeof(dummy);
        if (!transfer(p, dummy, rx, chunk)) {
            return SD_ERR;
        }
        rx += chunk;
        length -= chunk;
    }
    return SD_OK;
}

static int send(void *context, const uint8_t *tx, uint16_t length)
{
    sd_spi_port_t *p = context;
    uint8_t discarded[32];
    while (length != 0U) {
        uint16_t chunk = length < sizeof(discarded) ? length : sizeof(discarded);
        if (!transfer(p, tx, discarded, chunk)) {
            return SD_ERR;
        }
        tx += chunk;
        length -= chunk;
    }
    return SD_OK;
}

static void select(void *context)
{
    sd_spi_port_t *p = context;
    if (!p->active) {
        p->failed = true;
        return;
    }
    HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET);
}

static void deselect(void *context)
{
    sd_spi_port_t *p = context;
    if (!p->active) {
        p->failed = true;
        return;
    }
    HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
    // Supply eight trailing clocks with CS high, as the library requires.
    (void)exchange(context, 0xFFU);
}

static int set_speed(void *context, uint8_t speed)
{
    (void)context;
    (void)speed;
    // The library validates the request. The adapter uses the same clock for both speeds.
    return SD_OK;
}

static uint32_t clock_hz(void *context)
{
    const sd_spi_port_t *p = context;
    return p->sck_hz;
}

static uint32_t tick_ms(void *context)
{
    (void)context;
    return HAL_GetTick();
}

bool sd_card_configure(void)
{
    if (__get_IPSR() != 0U || xTaskGetSchedulerState() != taskSCHEDULER_RUNNING) {
        return false;
    }

    // The logger owns the card state. Other devices can use the SPI bus mutex.
    taskENTER_CRITICAL();
    if (port.owner == NULL) {
        port.owner = xTaskGetCurrentTaskHandle();
    }
    taskEXIT_CRITICAL();
    if (!is_port_owner() || port.active) {
        return false;
    }

    port.bound = false;
    // CFG1.MBR encodes divisors 2, 4, ... 256 as values 0, 1, ... 7.
    uint32_t mbr = (hspi1.Init.BaudRatePrescaler & SPI_CFG1_MBR) >> SPI_CFG1_MBR_Pos;
    uint32_t sck_hz = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI1) / (2U << mbr);
    if (sck_hz == 0U || sck_hz > maximum_sck_hz ||
        hspi1.Init.Mode != SPI_MODE_MASTER ||
        hspi1.Init.FirstBit != SPI_FIRSTBIT_MSB ||
        hspi1.Init.NSS != SPI_NSS_SOFT ||
        hspi1.Init.CLKPolarity != SPI_POLARITY_LOW ||
        hspi1.Init.CLKPhase != SPI_PHASE_1EDGE) {
        return false;
    }
    if (!spi_bus_acquire(&spi1_bus, bus_wait_ms)) {
        return false;
    }
    HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
    if (!spi_bus_release(&spi1_bus)) {
        return false;
    }

    port.sck_hz = sck_hz;
    SD_IO io = {0};
    io.context = &port;
    io.spi_byte = exchange;
    io.receive = receive;
    io.send = send;
    io.cs_low = select;
    io.cs_high = deselect;
    io.set_speed = set_speed;
    io.get_sck_hz = clock_hz;
    io.tick_ms = tick_ms;
    io.crc_check = 1U;
    port.bound = SD_Card_BindIO(&port.card, &io) == SD_OK;
    return port.bound;
}

SD_Card *sd_spi_port_begin(void)
{
    if (!is_port_owner() || !port.bound || port.active ||
        !spi_bus_acquire(&spi1_bus, bus_wait_ms)) {
        return NULL;
    }
    // The SD library can clock SPI while CS is high, then select the card.
    HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
    port.active = true;
    port.failed = false;
    return &port.card;
}

bool sd_spi_port_end(void)
{
    if (!is_port_owner() || !port.active) {
        return false;
    }
    HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);
    port.active = false;
    bool released = spi_bus_release(&spi1_bus);
    return released && !port.failed;
}

bool sd_spi_port_is_ready(void)
{
    return is_port_owner() && port.bound && !port.failed &&
           SD_Get_Info_Card(&port.card)->initialized != 0U;
}
