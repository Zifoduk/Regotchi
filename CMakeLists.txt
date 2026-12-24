cmake_minimum_required(VERSION 3.16)
project(tamagotchi C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)  # C++20 for designated initializers: {.name = "Home", ...}
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

option(BUILD_SIM "Build the SDL2 desktop simulator" ON)
option(BUILD_TESTS "Build the game-logic unit tests" ON)
option(WARNINGS_AS_ERRORS "Fail the build on any warning in our own code (CI turns this on)" OFF)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# ---------------------------------------------------------------- game logic
# Pure C++ game rules: no LVGL, no hardware. Shared by every target.
# Every .cpp file in src/game/ and src/game/features/ is built automatically:
# add a new file and it is picked up the next time you build.
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS src/game/*.cpp src/game/features/*.cpp)
add_library(pet_core STATIC ${GAME_SOURCES})
target_include_directories(pet_core PUBLIC src)
# The desktop builds also trust the tests' update key (src/hal/update_keys.hpp), so the tests and the smoke test can sign
# the updates they make. The board's firmware is built without it.
target_compile_definitions(pet_core PUBLIC PET_TRUST_TEST_KEY)
target_compile_options(pet_core PRIVATE -Wall -Wextra)
if(WARNINGS_AS_ERRORS)
  target_compile_options(pet_core PRIVATE -Werror)
endif()

if(BUILD_TESTS)
  enable_testing()
  add_executable(core_tests tests/test_core.cpp)
  target_link_libraries(core_tests PRIVATE pet_core)
  # Saves written by earlier firmware, which must keep loading (tests/saves/README.md).
  target_compile_definitions(core_tests PRIVATE SAVES_DIR="${CMAKE_SOURCE_DIR}/tests/saves"
                                                 TEST_KEY_FILE="${CMAKE_SOURCE_DIR}/tests/update_test_key.txt")
  add_test(NAME core_tests COMMAND core_tests)
  # Four players play the real game for 90 days; fails if their coins a day leave the targets (tools/economy_sim).
  add_executable(economy_sim tools/economy_sim/economy_sim.cpp)
  target_link_libraries(economy_sim PRIVATE pet_core)
  target_compile_options(economy_sim PRIVATE -Wall -Wextra)
  add_test(NAME economy_sim COMMAND economy_sim --check)
endif()

if(BUILD_SIM)
  # ---------------------------------------------------------------- LVGL
  include(FetchContent)
  FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.4.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-cmake)  # download only; we build the sources below with our own lv_conf.h
  FetchContent_MakeAvailable(lvgl)
  file(GLOB_RECURSE LVGL_SOURCES ${lvgl_SOURCE_DIR}/src/*.c)
  # LVGL's line charts scale empty points (LV_CHART_POINT_NONE, the largest int32) before skipping them, which
  # overflows. -fwrapv makes that well defined, so CI's sanitizers don't stop there. Only this file: the rest stays
  # checked.
  set_source_files_properties(${lvgl_SOURCE_DIR}/src/widgets/chart/lv_chart.c PROPERTIES COMPILE_OPTIONS -fwrapv)
  add_library(lvgl STATIC ${LVGL_SOURCES})
  target_include_directories(lvgl SYSTEM PUBLIC ${lvgl_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/config)
  target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)

  # ---------------------------------------------------------------- sprites
  # Which sprites are built in: "fallback" (a small set; the rest comes from the asset pack on the memory card,
  # build/card/ASSETS.PAK, which the simulator copies into its card folder) or "all".
  set(PET_BUILTIN_ART "fallback" CACHE STRING "Art built into the simulator: fallback or all")
  set(GEN_DIR ${CMAKE_BINARY_DIR}/generated)
  file(GLOB SPRITE_PNGS CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/assets/sprites/art/*.png
    ${CMAKE_SOURCE_DIR}/assets/sprites/placeholder/*.png)
  add_custom_command(
    OUTPUT ${GEN_DIR}/sprites.c ${GEN_DIR}/sprites.h
    COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tools/png2c.py --out ${GEN_DIR} --builtin ${PET_BUILTIN_ART}
    DEPENDS ${SPRITE_PNGS} ${CMAKE_SOURCE_DIR}/tools/png2c.py
    COMMENT "Converting sprites")
  add_library(sprites STATIC ${GEN_DIR}/sprites.c)
  target_include_directories(sprites PUBLIC ${GEN_DIR})
  target_link_libraries(sprites PUBLIC lvgl)

  # ---------------------------------------------------------------- sound clips
  file(GLOB AUDIO_WAVS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/audio/*.wav)
  add_custom_command(
    OUTPUT ${GEN_DIR}/clips.c ${GEN_DIR}/clips.h
    COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tools/wav2c.py --out ${GEN_DIR} --builtin ${PET_BUILTIN_ART}
    DEPENDS ${AUDIO_WAVS} ${CMAKE_SOURCE_DIR}/tools/wav2c.py
    COMMENT "Converting sound clips")
  add_library(clips STATIC ${GEN_DIR}/clips.c)
  target_include_directories(clips PUBLIC ${GEN_DIR})

  # ---------------------------------------------------------------- the asset pack for the memory card
  set(PACK_FILE ${CMAKE_BINARY_DIR}/card/ASSETS.PAK)
  add_custom_command(
    OUTPUT ${PACK_FILE}
    COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tools/make_pack.py --out ${PACK_FILE}
    DEPENDS ${SPRITE_PNGS} ${AUDIO_WAVS} ${CMAKE_SOURCE_DIR}/tools/make_pack.py ${CMAKE_SOURCE_DIR}/tools/png2c.py
            ${CMAKE_SOURCE_DIR}/tools/wav2c.py
    COMMENT "Building the asset pack")
  add_custom_target(asset_pack ALL DEPENDS ${PACK_FILE})

  # ---------------------------------------------------------------- app + UI
  # Every .cpp file in src/ui/, src/ui/pages/ and src/ui/overlays/ is built automatically.
  file(GLOB UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/ui/pages/*.cpp src/ui/overlays/*.cpp)
  # What each release changed, for the What's new screen.
  add_custom_command(
    OUTPUT ${GEN_DIR}/release_notes.cpp
    COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tools/changelog.py --out ${GEN_DIR}/release_notes.cpp
    DEPENDS ${CMAKE_SOURCE_DIR}/CHANGELOG.md ${CMAKE_SOURCE_DIR}/tools/changelog.py
    COMMENT "Converting the changelog")
  add_library(pet_app STATIC src/app.cpp ${UI_SOURCES} ${GEN_DIR}/release_notes.cpp)
  target_link_libraries(pet_app PUBLIC pet_core lvgl sprites clips)
  target_compile_options(pet_app PRIVATE -Wall -Wextra)
  if(WARNINGS_AS_ERRORS)
    target_compile_options(pet_app PRIVATE -Werror)
  endif()

  # ---------------------------------------------------------------- simulator
  find_package(SDL2 REQUIRED)
  add_executable(tamagotchi_sim platform/sim/main_sim.cpp)
  target_link_libraries(tamagotchi_sim PRIVATE pet_app SDL2::SDL2)
  target_compile_definitions(tamagotchi_sim PRIVATE PET_PACK_FILE="${PACK_FILE}")
  add_dependencies(tamagotchi_sim asset_pack)

  if(BUILD_TESTS)
    # Visits every page and overlay headless and checks the screenshots (screenshots in build/smoke/).
    add_test(NAME smoke_test
      COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/smoke_test.py
              $<TARGET_FILE:tamagotchi_sim> ${CMAKE_BINARY_DIR}/smoke ${PACK_FILE})
  endif()
endif()
