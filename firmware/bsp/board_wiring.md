# Board wiring

## CAN

| Peripheral | Signal | STM32 pin | Board pin |
| --- | --- | --- | --- |
| FDCAN1 | TX | PB9 | CN13 pin 9 (D14/SDA) |
| FDCAN1 | RX | PB8 | CN13 pin 10 (D15/SCL) |

## SPI

| Device | Peripheral | Signal | STM32 pin | Board pin |
| --- | --- | --- | --- | --- |
| SD card | SPI1 | SCK | PE13 | CN13 pin 6 (D13) |
| SD card | SPI1 | MISO | PE14 | CN13 pin 5 (D12) |
| SD card | SPI1 | MOSI | PE15 | CN13 pin 4 (D11) |
| SD card | SPI1 | CS | PE12 | CN13 pin 3 (D10) |
| Current sensor | SPI2 | SCK | PD1 | Onboard Wi-Fi module; no Arduino/STMod+ header pin |
| Current sensor | SPI2 | MISO | PD3 | Onboard Wi-Fi module; no Arduino/STMod+ header pin |
| Current sensor | SPI2 | MOSI | PD4 | Onboard Wi-Fi module; no Arduino/STMod+ header pin |
| Current sensor | SPI2 | CS | PB12 | Onboard Wi-Fi module; no Arduino/STMod+ header pin |

The current sensor rows describe the existing firmware configuration. On the
B-U585I-IOT02A, these SPI2 pins connect to the onboard EMW3080 Wi-Fi module.
Connecting an external current sensor through the board headers requires changing
the firmware to use an accessible SPI peripheral/pin mapping and a separate CS GPIO.
PB12 is currently configured as a software-controlled, active-low CS output.

Source: [ST UM2839, Table 14: WLAN module I/O configuration](https://www.st.com/resource/en/user_manual/um2839-discovery-kit-for-iot-node-with-stm32u5-series-stmicroelectronics.pdf).

## UART

| Device | Peripheral | Signal | STM32 pin | Board pin |
| --- | --- | --- | --- | --- |
| GPS | USART3 | TX | PD8 | CN14 pin 2 (D1) |
| GPS | USART3 | RX | PD9 | CN14 pin 1 (D0) |
| Fuel-cell controller | LPUART1 | TX | PC1 | CN13 pin 1 (D8) |
| Fuel-cell controller | LPUART1 | RX | PC0 | CN16 pin 1 (A0) |

## I2C

| Peripheral | Signal | STM32 pin | Board pin |
| --- | --- | --- | --- |
| I2C2 | SCL | PH4 | CN2 pin 7 (STMod+) |
| I2C2 | SDA | PH5 | CN2 pin 10 (STMod+) |
