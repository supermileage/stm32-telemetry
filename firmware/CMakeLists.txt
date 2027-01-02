cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME telemetry)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

#create version.h
set(VERSION_HEADER_DIRECTORY ${CMAKE_BINARY_DIR}/generated)

add_custom_target(firmware_version
    COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DOUTPUT_FILE=${VERSION_HEADER_DIRECTORY}/version.h
            -P ${CMAKE_SOURCE_DIR}/cmake/version-header.cmake
    BYPRODUCTS ${VERSION_HEADER_DIRECTORY}/version.h
    VERBATIM
)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    #main
    app/app.cpp

    #logging
    app/logging/csv_file.cpp
    app/logging/csv_format.cpp
    app/logging/logger.cpp
    app/logging/logging_control.cpp

    #sensors
    app/sensors/fc_controller/fcc_parser.cpp
    app/sensors/fc_controller/fcc_task.cpp

    app/sensors/fc_current_sensor/current_sensor_task.c
    app/sensors/fc_current_sensor/ina228.c

    app/sensors/gnss/gnss_parser.cpp
    app/sensors/gnss/gnss_task.cpp

    app/sensors/imu/imu_task.c
    app/sensors/imu/ism330dhcx.c

    app/sensors/urban_bms/orion_bms.c

    #storage
    app/storage/storage.cpp

    #time
    app/time/sample_clock.cpp

    #misc
    app/exti.c

    #bsp
    bsp/can/can.c
    bsp/i2c/i2c_bus.c
    bsp/sd/sd_spi.c
    bsp/uart/uart_port.c
)



# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    app
    app/sensors

    bsp

    ${VERSION_HEADER_DIRECTORY}
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
    can_common
    fatfs
    minmea
)

add_dependencies(${CMAKE_PROJECT_NAME} 
    firmware_version
)

# Targets for libraries

#can common
add_library(can_common INTERFACE)
target_include_directories(can_common INTERFACE ${CMAKE_SOURCE_DIR}/../lib/can-common/src)

#fatfs
add_library(fatfs STATIC
    ${CMAKE_SOURCE_DIR}/../lib/fatfs/source/ff.c
    ${CMAKE_SOURCE_DIR}/../lib/fatfs/source/ffunicode.c
)
target_include_directories(fatfs PUBLIC
    ${CMAKE_SOURCE_DIR}/../lib/fatfs/source
    ${CMAKE_SOURCE_DIR}/config
)

#libraries which have their own cmake

#minmea
set(MINMEA_ENABLE_TESTING OFF CACHE BOOL "" FORCE) #force testing off so we don't need to download testing packges
add_subdirectory(${CMAKE_SOURCE_DIR}/../lib/minmea ${CMAKE_BINARY_DIR}/minmea EXCLUDE_FROM_ALL)
target_compile_definitions(minmea PRIVATE timegm=mktime) #no timegm avaialble, use this substitute as per their readme
target_include_directories(minmea PUBLIC ${CMAKE_SOURCE_DIR}/../lib/minmea) #header files

# Flash using openocd
add_custom_target(flash
    COMMAND openocd -f ${CMAKE_SOURCE_DIR}/openocd.cfg
        -c "program $<TARGET_FILE:${CMAKE_PROJECT_NAME}> verify reset exit"
    USES_TERMINAL
    VERBATIM
)
add_dependencies(flash ${CMAKE_PROJECT_NAME})

#create bin after building
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${CMAKE_PROJECT_NAME}> ${CMAKE_PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
)

#name release builds with the version name
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DFIRMWARE_NAME=${CMAKE_PROJECT_NAME}
                -DBINARY_FILE=${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin
                -DOUTPUT_DIRECTORY=${CMAKE_SOURCE_DIR}/releases
                -P ${CMAKE_SOURCE_DIR}/cmake/name_release.cmake
        VERBATIM
    )
endif()