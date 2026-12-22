# The game, UI and sprites are shared with the simulator; only this folder is board-specific.
set(ROOT ${CMAKE_CURRENT_LIST_DIR}/../../..)
set(GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GEN_DIR})

# Every .cpp in these folders is built, just like the desktop build: new files are picked up by themselves.
# (ESP-IDF first reads this file in a quick pass that only looks at REQUIRES, where
# CONFIGURE_DEPENDS is not allowed, so it is only added in the real pass.)
set(GLOB_OPTIONS CONFIGURE_DEPENDS)
if(CMAKE_BUILD_EARLY_EXPANSION)
  set(GLOB_OPTIONS "")
endif()
file(GLOB SHARED_SOURCES ${GLOB_OPTIONS}
  ${ROOT}/src/app.cpp
  ${ROOT}/src/game/*.cpp
  ${ROOT}/src/game/features/*.cpp
  ${ROOT}/src/ui/*.cpp
  ${ROOT}/src/ui/pages/*.cpp
  ${ROOT}/src/ui/overlays/*.cpp)

idf_component_register(
  SRCS
    main_esp32.cpp
    board_clock.cpp
    board_display_turn.cpp
    board_audio.cpp
    board_battery_log.cpp
    board_imu.cpp
    board_power.cpp
    board_wifi.cpp
    board_lvgl_memory.cpp
    ${SHARED_SOURCES}
    ${GEN_DIR}/sprites.c
    ${GEN_DIR}/clips.c
  INCLUDE_DIRS . ${ROOT}/src ${GEN_DIR}
  REQUIRES waveshare__esp32_s3_touch_amoled_1_75 waveshare__qmi8658 lvgl__lvgl
           nvs_flash esp_timer esp_driver_i2c esp_driver_usb_serial_jtag
           esp_wifi esp_netif esp_event
  # Link every file here, even ones nothing in main calls: LVGL calls board_lvgl_memory.cpp.
  WHOLE_ARCHIVE)

# Sprites: the same PNG -> C conversion as the desktop build (needs Pillow in ESP-IDF's Python).
file(GLOB SPRITE_PNGS CONFIGURE_DEPENDS ${ROOT}/assets/sprites/art/*.png ${ROOT}/assets/sprites/placeholder/*.png)
add_custom_command(
  OUTPUT ${GEN_DIR}/sprites.c ${GEN_DIR}/sprites.h
  COMMAND ${python} -I ${ROOT}/tools/png2c.py --out ${GEN_DIR}
  DEPENDS ${SPRITE_PNGS} ${ROOT}/tools/png2c.py
  COMMENT "Converting sprites")

# Sound clips: src/audio/*.wav -> mono 16-bit 22050 Hz C arrays (standard library only).
file(GLOB AUDIO_WAVS CONFIGURE_DEPENDS ${ROOT}/src/audio/*.wav)
add_custom_command(
  OUTPUT ${GEN_DIR}/clips.c ${GEN_DIR}/clips.h
  COMMAND ${python} -I ${ROOT}/tools/wav2c.py --out ${GEN_DIR}
  DEPENDS ${AUDIO_WAVS} ${ROOT}/tools/wav2c.py
  COMMENT "Converting sound clips")

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
