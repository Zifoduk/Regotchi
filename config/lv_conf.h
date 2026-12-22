/* LVGL configuration shared by the simulator and the ESP32 build.
 * Anything not set here uses LVGL's default (see lv_conf_internal.h). */
#ifndef LV_CONF_H
#define LV_CONF_H

/* The CO5300 AMOLED panel is driven in RGB565, so the simulator renders the same. */
#define LV_COLOR_DEPTH 16

/* 3 MB: room for the two 434 KB page snapshots taken while swiping (ui.cpp), the sprite copies and every page's
 * widgets. At 2 MB the swipes ran within 50 KB of the end, so a new page tipped them over. Only the simulator
 * uses this pool: the board allocates from its 8 MB of PSRAM (platform/esp32/main/board_lvgl_memory.cpp). */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_MEM_SIZE (3072U * 1024U)

#define LV_USE_OS LV_OS_NONE
#define LV_DEF_REFR_PERIOD 16
#define LV_DPI_DEF 200

#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_48 1
#define LV_FONT_DEFAULT &lv_font_montserrat_16

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1

/* Sprites are indexed (tools/png2c.py) and are stored at the size they are drawn, so LVGL draws them 1:1
 * straight from flash. LV_BIN_DECODER_RAM_LOAD stays off: it would decode every sprite into a 32-bit copy
 * in RAM (256 KB for a cat), which is slow and overflows the cache. Never scale a sprite at run time. */
#define LV_CACHE_DEF_SIZE (256 * 1024)

/* Pages are drawn once into a picture while swiping (ui.cpp, "Fast swiping"). */
#define LV_USE_SNAPSHOT 1

#endif
