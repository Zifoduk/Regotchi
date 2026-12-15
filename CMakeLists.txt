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
target_compile_options(pet_core PRIVATE -Wall -Wextra)
if(WARNINGS_AS_ERRORS)
  target_compile_options(pet_core PRIVATE -Werror)
endif()

if(BUILD_TESTS)
  enable_testing()
  add_executable(core_tests tests/test_core.cpp)
  target_link_libraries(core_tests PRIVATE pet_core)
  # Saves written by earlier firmware, which must keep loading (tests/saves/README.md).
  target_compile_definitions(core_tests PRIVATE SAVES_DIR="${CMAKE_SOURCE_DIR}/tests/saves")
  add_test(NAME core_tests COMMAND core_tests)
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
  add_library(lvgl STATIC ${LVGL_SOURCES})
  target_include_directories(lvgl SYSTEM PUBLIC ${lvgl_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/config)
  target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)

  # ---------------------------------------------------------------- sprites
  set(GEN_DIR ${CMAKE_BINARY_DIR}/generated)
  file(GLOB SPRITE_PNGS CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/assets/sprites/art/*.png
    ${CMAKE_SOURCE_DIR}/assets/sprites/placeholder/*.png)
  add_custom_command(
    OUTPUT ${GEN_DIR}/sprites.c ${GEN_DIR}/sprites.h
    COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tools/png2c.py --out ${GEN_DIR}
    DEPENDS ${SPRITE_PNGS} ${CMAKE_SOURCE_DIR}/tools/png2c.py
    COMMENT "Converting sprites")
  add_library(sprites STATIC ${GEN_DIR}/sprites.c)
  target_include_directories(sprites PUBLIC ${GEN_DIR})
  target_link_libraries(sprites PUBLIC lvgl)

  # ---------------------------------------------------------------- sound clips
  file(GLOB AUDIO_WAVS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/audio/*.wav)
  add_custom_command(
    OUTPUT ${GEN_DIR}/clips.c ${GEN_DIR}/clips.h
    COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tools/wav2c.py --out ${GEN_DIR}
    DEPENDS ${AUDIO_WAVS} ${CMAKE_SOURCE_DIR}/tools/wav2c.py
    COMMENT "Converting sound clips")
  add_library(clips STATIC ${GEN_DIR}/clips.c)
  target_include_directories(clips PUBLIC ${GEN_DIR})

  # ---------------------------------------------------------------- app + UI
  # Every .cpp file in src/ui/, src/ui/pages/ and src/ui/overlays/ is built automatically.
  file(GLOB UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/ui/pages/*.cpp src/ui/overlays/*.cpp)
  add_library(pet_app STATIC src/app.cpp ${UI_SOURCES})
  target_link_libraries(pet_app PUBLIC pet_core lvgl sprites clips)
  target_compile_options(pet_app PRIVATE -Wall -Wextra)
  if(WARNINGS_AS_ERRORS)
    target_compile_options(pet_app PRIVATE -Werror)
  endif()

  # ---------------------------------------------------------------- simulator
  find_package(SDL2 REQUIRED)
  add_executable(tamagotchi_sim platform/sim/main_sim.cpp)
  target_link_libraries(tamagotchi_sim PRIVATE pet_app SDL2::SDL2)

  if(BUILD_TESTS)
    # Visits every page and overlay headless and checks the screenshots (screenshots in build/smoke/).
    add_test(NAME smoke_test
      COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/smoke_test.py
              $<TARGET_FILE:tamagotchi_sim> ${CMAKE_BINARY_DIR}/smoke)
  endif()
endif()
