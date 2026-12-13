cmake_minimum_required(VERSION 3.22.1)

project("hamclock")

set(HC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../ESPHamClock")

add_compile_definitions(
    _WEB_ONLY
    NO_UPGRADE
    NO_SYSTEM_CONTROLS
)

include_directories(
    ${HC_DIR}
    ${HC_DIR}/ArduinoLib
    ${HC_DIR}/wsServer/include
    ${HC_DIR}/zlib-hc
)

file(GLOB HC_SRCS CONFIGURE_DEPENDS
    "${HC_DIR}/*.cpp"
)

file(GLOB ARDUINO_SRCS CONFIGURE_DEPENDS
    "${HC_DIR}/ArduinoLib/*.cpp"
)

file(GLOB WS_SRCS CONFIGURE_DEPENDS
    "${HC_DIR}/wsServer/src/*.cpp"
)

file(GLOB ZLIB_SRCS CONFIGURE_DEPENDS
    "${HC_DIR}/zlib-hc/*.cpp"
)

add_compile_options(
    "-include" "${CMAKE_CURRENT_SOURCE_DIR}/ifaddrs_compat.h"
)

find_library(
    log-lib
    log
)

foreach(HC_RES 1600x960 2400x1440 3200x1920)
    set(HC_TARGET "hamclock_${HC_RES}")
    add_library(
        ${HC_TARGET}
        SHARED
        hamclock_jni.cpp
        ifaddrs_compat.c
        ${HC_SRCS}
        ${ARDUINO_SRCS}
        ${WS_SRCS}
        ${ZLIB_SRCS}
    )

    target_compile_definitions(
        ${HC_TARGET}
        PRIVATE
        "_CLOCK_${HC_RES}"
    )

    target_link_libraries(
        ${HC_TARGET}
        ${log-lib}
    )

    target_link_options(
        ${HC_TARGET}
        PRIVATE
        "-Wl,-z,max-page-size=16384"
        "-Wl,--wrap=_ZN4WiFi10macAddressEv"
        "-Wl,--wrap=accept"
        "-Wl,--wrap=accept4"
    )
endforeach()


