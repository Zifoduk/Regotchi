// LVGL's memory on the board: every widget, style and image goes in PSRAM (8 MB), not internal RAM.
//
// Internal RAM is scarce (about 90 KB once the display and sound are running), and the display needs
// a free 46 KB block of it for every frame it sends. With the default C library malloc, allocations
// under 1 KB (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL), which is nearly every LVGL widget, landed in
// internal RAM, and with Wi-Fi running too there was no room left: the screen stayed black.
//
// Turned on by CONFIG_LV_USE_CUSTOM_MALLOC in sdkconfig.defaults. The simulator uses LVGL's own.
#include <atomic>
#include <cstddef>

#include "esp_heap_caps.h"
#include "lvgl.h"

namespace {

// PSRAM first, internal RAM only if PSRAM is full.
constexpr uint32_t kPsram = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr uint32_t kAnywhere = MALLOC_CAP_DEFAULT;

// LVGL's memory now, and the most since the last lvgl_memory_peak(): for the `mem` console command.
std::atomic<size_t> s_bytes{0}, s_peak{0};

void count(void* p, bool add) {
  if (!p) return;
  size_t size = heap_caps_get_allocated_size(p);
  if (!add) {
    s_bytes -= size;
    return;
  }
  size_t now = s_bytes += size;
  size_t peak = s_peak.load();
  while (now > peak && !s_peak.compare_exchange_weak(peak, now)) {
  }
}

} // namespace

size_t lvgl_memory_bytes() {
  return s_bytes;
}
size_t lvgl_memory_peak() {
  return s_peak.exchange(s_bytes);
}

extern "C" {

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void* mem, size_t bytes) {
  (void)mem, (void)bytes;
  return nullptr; // not needed: there is one heap
}

void lv_mem_remove_pool(lv_mem_pool_t pool) {
  (void)pool;
}

void* lv_malloc_core(size_t size) {
  void* p = heap_caps_malloc_prefer(size, 2, kPsram, kAnywhere);
  count(p, true);
  return p;
}

void* lv_realloc_core(void* p, size_t new_size) {
  size_t old = p ? heap_caps_get_allocated_size(p) : 0;
  void* moved = heap_caps_realloc_prefer(p, new_size, 2, kPsram, kAnywhere);
  if (moved || new_size == 0) {
    s_bytes -= old;
    count(moved, true);
  }
  return moved;
}

void lv_free_core(void* p) {
  count(p, false);
  heap_caps_free(p);
}

void lv_mem_monitor_core(lv_mem_monitor_t* monitor) {
  (void)monitor;
}

lv_result_t lv_mem_test_core(void) {
  return LV_RESULT_OK;
}

} // extern "C"
