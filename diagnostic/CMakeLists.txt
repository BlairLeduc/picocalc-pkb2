cmake_minimum_required(VERSION 3.13)
include("$ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake")

project(picocalc_keyboard_diagnostic C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(picocalc_keyboard_diagnostic main.c)
target_include_directories(picocalc_keyboard_diagnostic PRIVATE ../firmware/picocalc_keyboard)
target_link_libraries(picocalc_keyboard_diagnostic PRIVATE pico_stdlib hardware_i2c)
pico_enable_stdio_uart(picocalc_keyboard_diagnostic 1)
pico_enable_stdio_usb(picocalc_keyboard_diagnostic 1)
pico_add_extra_outputs(picocalc_keyboard_diagnostic)
