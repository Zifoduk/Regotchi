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
    board_card.cpp
    board_imu.cpp
    board_power.cpp
    board_voice.cpp
    board_watchdog.cpp
    board_wifi.cpp
    board_lvgl_memory.cpp
    ${SHARED_SOURCES}
    ${GEN_DIR}/sprites.c
    ${GEN_DIR}/clips.c
    ${GEN_DIR}/release_notes.cpp
  INCLUDE_DIRS . ${ROOT}/src ${GEN_DIR}
  REQUIRES waveshare__esp32_s3_touch_amoled_1_75 waveshare__qmi8658 lvgl__lvgl
           nvs_flash esp_timer esp_driver_i2c esp_driver_usb_serial_jtag
           esp_wifi esp_netif esp_event esp_http_client mbedtls fatfs sdmmc esp_driver_sdmmc app_update
  # Link every file here, even ones nothing in main calls: LVGL calls board_lvgl_memory.cpp.
  WHOLE_ARCHIVE)

# Sprites: the same PNG -> C conversion as the desktop build (needs Pillow in ESP-IDF's Python).
# "fallback" builds in only a small set and takes the rest from the asset pack on the memory card
# (Documentation/Storage_and_speed_plan.md, step 4), which keeps the firmware small enough for two app slots. "all"
# builds every picture and sound in, for a board without the pack: idf.py -DPET_BUILTIN_ART=all.
if(NOT DEFINED PET_BUILTIN_ART)
  set(PET_BUILTIN_ART fallback)
endif()
file(GLOB SPRITE_PNGS CONFIGURE_DEPENDS ${ROOT}/assets/sprites/art/*.png ${ROOT}/assets/sprites/placeholder/*.png)
add_custom_command(
  OUTPUT ${GEN_DIR}/sprites.c ${GEN_DIR}/sprites.h
  COMMAND ${python} -I ${ROOT}/tools/png2c.py --out ${GEN_DIR} --builtin ${PET_BUILTIN_ART}
  DEPENDS ${SPRITE_PNGS} ${ROOT}/tools/png2c.py
  COMMENT "Converting sprites")

# Sound clips: src/audio/*.wav -> mono 16-bit 22050 Hz C arrays (standard library only).
file(GLOB AUDIO_WAVS CONFIGURE_DEPENDS ${ROOT}/src/audio/*.wav)
add_custom_command(
  OUTPUT ${GEN_DIR}/clips.c ${GEN_DIR}/clips.h
  COMMAND ${python} -I ${ROOT}/tools/wav2c.py --out ${GEN_DIR} --builtin ${PET_BUILTIN_ART}
  DEPENDS ${AUDIO_WAVS} ${ROOT}/tools/wav2c.py
  COMMENT "Converting sound clips")

# What each release changed (CHANGELOG.md), for the What's new screen.
add_custom_command(
  OUTPUT ${GEN_DIR}/release_notes.cpp
  COMMAND ${python} -I ${ROOT}/tools/changelog.py --out ${GEN_DIR}/release_notes.cpp
  DEPENDS ${ROOT}/CHANGELOG.md ${ROOT}/tools/changelog.py
  COMMENT "Converting the changelog")

# The look-only build (tools/esp32.sh look SAVE): a firmware to time the screens on a device without touching its
# game. It runs the game in SAVE, built in, never saves, and never passes its update trial, so the next restart goes
# back to the firmware before it (and its asset pack).
if(DEFINED PET_LOOK_ONLY)
  file(READ ${PET_LOOK_ONLY} LOOK_ONLY_SAVE)
  file(WRITE ${GEN_DIR}/look_only_save.h
       "// Made by the look-only build from ${PET_LOOK_ONLY}\nstatic const char kLookOnlySave[] = R\"LOOK(${LOOK_ONLY_SAVE})LOOK\";\n")
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PET_LOOK_ONLY=1)
endif()

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
