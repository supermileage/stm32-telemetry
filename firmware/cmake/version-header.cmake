include (${CMAKE_CURRENT_LIST_DIR}/version.cmake)

if(NOT FW_VERSION)
    set(FW_VERSION "unknown")
endif()

file(CONFIGURE OUTPUT ${OUTPUT_FILE}
    CONTENT "#define FW_VERSION \"@FW_VERSION@\"\n" @ONLY)

message(STATUS "Version: ${FW_VERSION}")