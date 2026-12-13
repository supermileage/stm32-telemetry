#include "app.h"
#include "main.h"
#include <stdio.h>
#include "version.h"
#include "i2c/i2c_bus.h"
#include "uart/uart_port.h"
#include "logging/logger.h"
#include "sensors/gnss/gnss_task.h"
#include "sensors/fc_controller/fcc_task.hpp"
#include "sensors/fc_controller/fcc_protocol.hpp"
#include "sensors/imu/imu_task.h"
#include "can/can.h"
#include "sensors/fc_current_sensor/current_sensor_task.h"

void app_init(void) {
	//one time
	printf("Telemetry firwmare starting\r\n");
	printf("%s\r\n", FW_VERSION);

	i2c_bus_init_all();

	//tasks
    logger_start_task();
    //TODO: what to do if doesn't work, just log it cause errors aren't transient so no point in retrying
    bool status = fdcan_init();
    //orion_bms_start_task();
    gnss_start_task(&usart3_port);
    //TODO: is error handler best for this case? can we recover?
    if (!fcc_start_task(&lpuart1_port, fcc_protocol::PacketGapMs)) {
        Error_Handler();
    }
    IMU_start_task();
    FlowMeter_start_task();
}
