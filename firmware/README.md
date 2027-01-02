# Firmware

This folder contains the STM32 firmware for the **B-U585I-IOT02A** development board, built using **CMake**.
The project is organized to keep application code separate from hardware-specific code, making it easier to add new features, integrate peripherals, and maintain the firmware.

## Build and Flash

Before building, install [dependencies](../README.md#dependencies) and initialize the repository submodules. See the [repository setup](../README.md#build-and-run).
**One time setup**
1. Run preset config for each" `cmake --preset Debug` and `cmake --preset Release`

**Build**
1.  Run `cmake --build --preset <preset>`, `<preset>` = Debug or Release

**Flash (builds if necessary)**
1. Run `cmake --build --preset <preset> --target flash`, `<preset>` = Debug or Release  

**Debug (flashes)**
1. In a terminal run `openocd -f interface/stlink.cfg -f target/stm32u5x.cfg`
2. In another terminal run `arm-none-eabi-gdb build/<preset>/telemetry.elf -ex "target extended-remote :3333" -ex "monitor reset halt" -ex "load" -ex "break main"`  

**Shortcuts**
- Use vscode CMake plugin, build using F7
- Use vscode tasks.json to flash, run task, add desired shortcut in settings (such as F6)
- Use vscode launch.json, debug using F5 (builds and flashes)

## Project Structure

| Folder | Description |
|---|---|
| `Core/` | CubeMX-generated initialization, interrupts, and RTOS setup |
| `Drivers/` | STM32 HAL and CMSIS drivers |
| `Middlewares/` | FreeRTOS and other middleware |
| `app/` | Application logic, tasks, and features |
| `bsp/` | Board-specific drivers and hardware interfaces |
| `config/` | Project-specific library configuration |
| `../lib/` | Third-party submodules |

Ideally don't modify CubeMX generated files, even in the user code sections. Bad generation could overwrite them and they code gets buried.

### Application (`app/`)

Contains the main application code, including tasks, sensor handling, data processing, and other application features.

Application initialization starts in `app.cpp`.

### Board Support Package (`bsp/`)

Contains hardware-specific code and interfaces between the application and STM32 peripherals.

This keeps hardware details separate from application logic and makes drivers easier to reuse.

## Firmware Startup

1. `main()` initializes the MCU, clocks, and peripherals.
2. `MX_FREERTOS_Init()` initializes the RTOS and calls `app_init()`.
3. `app_init()` sets up application resources and tasks.
4. The FreeRTOS scheduler starts and the application tasks begin running.
