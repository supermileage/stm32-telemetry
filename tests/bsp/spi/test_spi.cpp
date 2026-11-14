
extern "C" {
#include "spi/spi_bus.h"
#include "task.h"
}
#include "storage/sd_spi_port.h"
#include "storage/sd_card.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

static int task_a, task_b;
static TaskHandle_t current = &task_a;
static int scheduler = taskSCHEDULER_RUNNING;
static uint32_t ipsr;
static unsigned takes, gives, writes, transfers, creates;
static TickType_t last_wait;
static uint32_t last_timeout;
static uint16_t last_cs_pin;
static bool fail_create, fail_take;
static HAL_StatusTypeDef hal_result = HAL_OK;
static spi_bus_t *checked_bus;
static SD_IO sd_io;
static unsigned high_clocks, low_clocks;
static bool expect_high;
GPIO_TypeDef cs = {0xffff};
SPI_HandleTypeDef hspi1 = {
    &task_a, {SPI_MODE_MASTER, SPI_DIRECTION_2LINES, SPI_DATASIZE_8BIT,
    SPI_FIRSTBIT_MSB, SPI_NSS_SOFT, SPI_TIMODE_DISABLE,
    SPI_CRCCALCULATION_DISABLE, 5, SPI_POLARITY_LOW, SPI_PHASE_1EDGE}, HAL_SPI_STATE_READY
};

extern "C" {
uint32_t __get_IPSR(void) { return ipsr; }
int xTaskGetSchedulerState(void) { assert(!ipsr); return scheduler; }
TaskHandle_t xTaskGetCurrentTaskHandle(void) { assert(!ipsr); return current; }
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *s) {
    checked_bus = reinterpret_cast<spi_bus_t *>(reinterpret_cast<uint8_t *>(s) - offsetof(spi_bus_t, mutex_storage));
    ++creates; s->owner = nullptr; return fail_create ? nullptr : s;
}
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t m) { assert(!ipsr); return m->owner; }
int xSemaphoreTake(SemaphoreHandle_t m, TickType_t ticks) {
    assert(!ipsr && scheduler == taskSCHEDULER_RUNNING);
    ++takes; last_wait = ticks;
    if (fail_take || m->owner) return pdFALSE;
    m->owner = current; return pdTRUE;
}
int xSemaphoreGive(SemaphoreHandle_t m) {
    assert(m->owner == current && checked_bus->active_device == nullptr);
    assert((cs.high & last_cs_pin) != 0U); // Deselect before making the bus available.
    ++gives; m->owner = nullptr; return pdTRUE;
}
void HAL_GPIO_WritePin(GPIO_TypeDef *gpio, uint16_t pin, GPIO_PinState state) {
    assert(checked_bus->mutex->owner == current);
    ++writes;
    last_cs_pin = pin;
    if (state == GPIO_PIN_SET) gpio->high |= pin; else gpio->high &= ~pin;
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, const uint8_t *tx,
                                         uint8_t *rx, uint16_t n, uint32_t timeout) {
    assert(checked_bus->mutex->owner == current);
    assert(checked_bus->active_device);
    assert(!!(cs.high & checked_bus->active_device->cs_pin) == expect_high);
    ++transfers; last_timeout = timeout;
    if (expect_high) high_clocks += n * 8U; else low_clocks += n * 8U;
    if (h->State != HAL_SPI_STATE_READY) return HAL_BUSY;
    if (hal_result == HAL_OK) std::memcpy(rx, tx, n);
    return hal_result;
}
uint32_t HAL_GetTick(void) { return 1; }
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t) { return 16000000; }
int SD_Card_BindIO(SD_Card *card, const SD_IO *io) { sd_io = *io; card->io = *io; return SD_OK; }
void SD_DeInit_Card(SD_Card *card) { card->info.initialized = 0; }
const SD_CardInfo *SD_Get_Info_Card(const SD_Card *card) { return &card->info; }
}

int main() {
    spi_bus_t bus = {}, second_bus = {};
    spi_device_t a = {&bus, &cs, 1}, b = {&bus, &cs, 2};
    uint8_t tx[] = {0x9f, 0xff}, rx[2] = {};
    assert(!spi_bus_init(nullptr, &hspi1));
    assert(!spi_bus_init(&bus, nullptr));
    SPI_HandleTypeDef bad = hspi1;
    bad.Instance = nullptr; assert(!spi_bus_init(&bus, &bad));
    bad = hspi1; bad.State = 0; assert(!spi_bus_init(&bus, &bad));
    ipsr = 1; assert(!spi_bus_init(&bus, &hspi1)); ipsr = 0;
    fail_create = true; assert(!spi_bus_init(&bus, &hspi1)); fail_create = false;
    assert(spi_bus_init(&bus, &hspi1));
    unsigned count = creates;
    assert(spi_bus_init(&bus, &hspi1) && creates == count);
    bad = hspi1; assert(!spi_bus_init(&bus, &bad));
    checked_bus = &bus;
    assert(!spi_begin(nullptr, 1));
    spi_device_t invalid = a;
    invalid.cs_pin = 0; assert(!spi_begin(&invalid, 1));
    invalid.cs_pin = 3; assert(!spi_begin(&invalid, 1));
    invalid = a; invalid.cs_port = nullptr; assert(!spi_begin(&invalid, 1));
    invalid = a; invalid.bus = nullptr; assert(!spi_begin(&invalid, 1));
    invalid.bus = &second_bus; assert(!spi_begin(&invalid, 1));
    for (int state : {taskSCHEDULER_NOT_STARTED, taskSCHEDULER_SUSPENDED}) {
        scheduler = state; assert(!spi_begin(&a, 1));
        assert(!spi_transfer(&a, tx, rx, 2, 1)); spi_end(&a);
    }
    scheduler = taskSCHEDULER_RUNNING;
    ipsr = 1; assert(!spi_begin(&a, 1)); assert(!spi_transfer(&a, tx, rx, 2, 1)); spi_end(&a); ipsr = 0;
    fail_take = true; count = writes;
    assert(!spi_begin(&a, 17) && last_wait == 17 && writes == count && !bus.active_device);
    fail_take = false;
    assert(spi_begin(&a, 17) && !(cs.high & 1) && bus.active_device == &a);
    count = takes;
    assert(!spi_begin(&a, 100) && !spi_begin(&b, 100) && !spi_acquire(&a, 100));
    assert(takes == count); // Reject nesting before entering the non-recursive mutex.
    count = writes;
    assert(!spi_transfer(&b, tx, rx, 2, 10)); spi_end(&b);
    current = &task_b;
    assert(!spi_transfer(&a, tx, rx, 2, 10) && !spi_select(&a, false)); spi_end(&a);
    assert(!spi_begin(&b, 19) && last_wait == 19 && writes == count);
    assert(bus.mutex->owner == &task_a && bus.active_device == &a);
    current = &task_a;
    assert(!spi_transfer(&a, nullptr, rx, 2, 10));
    assert(!spi_transfer(&a, tx, nullptr, 2, 10));
    assert(!spi_transfer(&a, tx, rx, 0, 10));
    assert(spi_transfer(&a, tx, rx, 2, 25) && last_timeout == 25 && !std::memcmp(tx, rx, 2));
    assert(spi_transfer(&a, tx, rx, 1, 0) && last_timeout == 0 && writes == count);
    for (HAL_StatusTypeDef failure : {HAL_ERROR, HAL_BUSY, HAL_TIMEOUT}) {
        hal_result = failure; assert(!spi_transfer(&a, tx, rx, 2, 25));
        assert(bus.mutex->owner == current && !(cs.high & 1));
    }
    hspi1.State = 0; spi_end(&a); // Cleanup must not depend on HAL readiness.
    assert(!bus.mutex->owner && !bus.active_device && (cs.high & 1));
    count = gives; spi_end(&a); assert(gives == count);
    hspi1.State = HAL_SPI_STATE_READY; hal_result = HAL_OK;
    current = &task_b; assert(spi_begin(&b, 0)); spi_end(&b);
    bad = hspi1; bad.Instance = &task_b;
    assert(spi_bus_init(&second_bus, &bad)); checked_bus = &bus;
    spi_device_t other = {&second_bus, &cs, 4};
    assert(spi_begin(&a, 0)); checked_bus = &second_bus;
    assert(spi_begin(&other, 0)); spi_end(&other);
    checked_bus = &bus; spi_end(&a);

    assert(sd_card_configure());
    SD_Card *card = sd_spi_port_acquire();
    assert(card && (cs.high & 1) && checked_bus->mutex->owner == current);
    expect_high = true;
    sd_io.cs_high(sd_io.context);
    for (int i = 0; i < 10; ++i) assert(sd_io.spi_byte(sd_io.context, 0xff) == 0xff);
    assert(high_clocks >= 80);
    sd_io.cs_low(sd_io.context); expect_high = false;
    assert(sd_io.spi_byte(sd_io.context, 0x9f) == 0x9f);
    uint8_t buffer[70] = {};
    assert(sd_io.receive(sd_io.context, buffer, sizeof(buffer)) == SD_OK);
    assert(sd_io.send(sd_io.context, buffer, sizeof(buffer)) == SD_OK);
    expect_high = true; sd_io.cs_high(sd_io.context);
    assert(sd_spi_port_release() && !checked_bus->mutex->owner);
    card = sd_spi_port_acquire(); assert(card);
    sd_io.cs_low(sd_io.context); expect_high = false;
    hal_result = HAL_TIMEOUT;
    (void)sd_io.spi_byte(sd_io.context, 0xff);
    assert(!sd_spi_port_release() && !checked_bus->mutex->owner && (cs.high & 1));
    puts("SPI safety, transaction, and SD compatibility checks passed");
}
