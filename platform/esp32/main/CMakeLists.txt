# The game, UI and sprites are shared with the simulator; only this folder is board-specific.
set(ROOT ${CMAKE_CURRENT_LIST_DIR}/../../..)
set(GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GEN_DIR})

idf_component_register(
  SRCS
    main_esp32.cpp
    board_clock.cpp
    board_audio.cpp
    board_imu.cpp
    ${ROOT}/src/app.cpp
    ${ROOT}/src/core/time_util.cpp
    ${ROOT}/src/core/game.cpp
    ${ROOT}/src/core/save.cpp
    ${ROOT}/src/core/task_parse.cpp
    ${ROOT}/src/ui/ui.cpp
    ${ROOT}/src/ui/ui_home.cpp
    ${ROOT}/src/ui/ui_pages.cpp
    ${ROOT}/src/ui/ui_overlays.cpp
    ${GEN_DIR}/sprites.c
    ${GEN_DIR}/clips.c
  INCLUDE_DIRS . ${ROOT}/src ${GEN_DIR}
  REQUIRES waveshare__esp32_s3_touch_amoled_1_75 waveshare__qmi8658 lvgl__lvgl
           nvs_flash esp_timer esp_driver_i2c esp_driver_usb_serial_jtag)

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
