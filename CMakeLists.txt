# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
cmake_minimum_required(VERSION 3.13...3.27)

# Waveshare RP2350-LCD-0.96 by default (the SDK ships its board header).
# The display pins come from that header; for another RP2350 board, set
# DISPLAY_ENABLED 0 in src/config.h and e.g. cmake -B build -DPICO_BOARD=pico2
if(NOT DEFINED PICO_BOARD)
  set(PICO_BOARD waveshare_rp2350_lcd_0.96 CACHE STRING "Board type")
endif()

# Uses PICO_SDK_PATH from the environment or -DPICO_SDK_PATH=...
# (The Raspberry Pi Pico VS Code extension sets this up for you.)
include(pico_sdk_import.cmake)

project(pipedal_stomp C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_executable(pipedal_stomp
  src/main.c
  src/usb_descriptors.c
  src/settings.c
  src/lcd.c
  src/gfx.c
  src/fonts.c
  src/ui.c
  src/ui_render.c
)

target_include_directories(pipedal_stomp PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
target_compile_options(pipedal_stomp PRIVATE -Wall -Wextra)

target_link_libraries(pipedal_stomp PRIVATE
  pico_stdlib
  pico_unique_id
  pico_multicore
  hardware_adc
  hardware_spi
  hardware_pwm
  hardware_flash
  hardware_sync
  tinyusb_device
)

# USB belongs to TinyUSB MIDI. Debug printf goes to UART0 (GP0 TX / GP1 RX, 115200).
pico_enable_stdio_usb(pipedal_stomp 0)
pico_enable_stdio_uart(pipedal_stomp 1)

pico_add_extra_outputs(pipedal_stomp)   # .uf2, .hex, .bin, .dis
