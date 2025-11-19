# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2 CACHE STRING "Board type")

cmake_minimum_required(VERSION 3.13)
include(pico_sdk_import.cmake)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(pico_hub75_pio_fastfps C CXX ASM)
pico_sdk_init()

add_executable(pico_hub75_pio_fastfps
  src/main.c
  src/kr_patterns.c
  src/kr_render_timing.c
  src/kr_pixel_art.c
)

pico_generate_pio_header(pico_hub75_pio_fastfps ${CMAKE_CURRENT_LIST_DIR}/hub75_shift.pio)
pico_generate_pio_header(pico_hub75_pio_fastfps ${CMAKE_CURRENT_LIST_DIR}/hub75_timing.pio)

target_link_libraries(pico_hub75_pio_fastfps
  pico_stdlib
  pico_multicore

  hardware_pio
  hardware_dma
  hardware_gpio
  hardware_timer
  hardware_clocks
)

pico_enable_stdio_usb(pico_hub75_pio_fastfps 1)
pico_enable_stdio_uart(pico_hub75_pio_fastfps 0)

pico_add_extra_outputs(pico_hub75_pio_fastfps)
