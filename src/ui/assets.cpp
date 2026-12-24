#include "assets.hpp"

#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <new>

#include "clips.h"
#include "hal/asset_pack.hpp"
#include "page.hpp"
#include "sprites.h"
#include "src/misc/cache/instance/lv_image_cache.h" // lv_image_cache_drop(), not in lvgl.h

namespace ui::assets {

// Sprites no image shows are kept up to this much PSRAM (the ones images show don't count). Less than one page
// background (424 KB): the backgrounds of the pages near the one showing are held (ui.cpp), and the rest are read
// again when they are needed. Small sprites (cats, icons, items) fit many times over.
constexpr size_t kAssetBudgetBytes = 256 * 1024;

namespace {

enum class LoadState { Loading, Ready, Failed };

// One asset read from the pack. The storage task writes data, then state; the LVGL task reads state, then data.
struct Loaded {
  hal::PackEntry entry;
  std::unique_ptr<uint8_t[]> data;
  std::atomic<LoadState> state{LoadState::Loading};
  uint32_t load_ms = 0;
  lv_image_dsc_t dsc{};   // sprites: filled in once Ready
  bool described = false; // dsc is filled in
  bool reported = false;  // a damaged asset has been reported
  int users = 0;          // images showing it
  uint32_t last_used = 0; // lv_tick_get() when last found
};

hal::AssetPack s_pack;
const hal::CardFolder* s_card = nullptr; // set while the pack is open
std::map<std::string, Loaded> s_loaded;  // by name; an entry never moves (the storage task holds a pointer)
void (*s_drop_listener)(const lv_image_dsc_t*) = nullptr;
uint32_t s_loads = 0, s_failed = 0, s_slowest_ms = 0;
std::string s_slowest;

lv_color_format_t color_format(hal::PackPixels pixels) {
  switch (pixels) {
  case hal::PackPixels::I4:
    return LV_COLOR_FORMAT_I4;
  case hal::PackPixels::I8:
    return LV_COLOR_FORMAT_I8;
  case hal::PackPixels::Argb8888:
    return LV_COLOR_FORMAT_ARGB8888;
  case hal::PackPixels::Rgb565:
    return LV_COLOR_FORMAT_RGB565;
  default:
    return LV_COLOR_FORMAT_UNKNOWN;
  }
}

// Queues an asset's loading on the storage task (the simulator loads it there and then).
Loaded& start_loading(const hal::PackEntry& entry) {
  Loaded& item = s_loaded[entry.name];
  item.entry = entry;
  item.last_used = lv_tick_get();
  s_loads++;
  const hal::CardFolder* card = s_card;
  hw().run_storage_job([&item, card] {
    uint32_t start = lv_tick_get();
    std::unique_ptr<uint8_t[]> data(new (std::nothrow) uint8_t[item.entry.size]);
    bool ok = data && hal::AssetPack::read(*card, item.entry, data.get());
    if (ok) item.data = std::move(data);
    item.load_ms = lv_tick_elaps(start);
    item.state.store(ok ? LoadState::Ready : LoadState::Failed, std::memory_order_release);
  });
  return item;
}

size_t idle_bytes() { // sprites only: clips are kept or dropped by want_clip() and drop_clip()
  size_t bytes = 0;
  for (auto& [name, item] : s_loaded)
    if (item.users == 0 && item.entry.kind == hal::PackKind::Sprite &&
        item.state.load(std::memory_order_acquire) == LoadState::Ready)
      bytes += item.entry.size;
  return bytes;
}

// A sprite found this recently isn't dropped: the image that asked for it may not hold it yet (widgets.cpp polls
// for loaded sprites every 50 ms).
constexpr uint32_t kJustFoundMs = 1000;

// Drops the least recently used sprites no image shows, until those left fit the budget.
void trim() {
  while (idle_bytes() > kAssetBudgetBytes) {
    auto oldest = s_loaded.end();
    for (auto it = s_loaded.begin(); it != s_loaded.end(); ++it) {
      Loaded& item = it->second;
      if (item.users == 0 && item.entry.kind == hal::PackKind::Sprite &&
          item.state.load(std::memory_order_acquire) == LoadState::Ready &&
          lv_tick_elaps(item.last_used) >= kJustFoundMs &&
          (oldest == s_loaded.end() || item.last_used < oldest->second.last_used))
        oldest = it;
    }
    if (oldest == s_loaded.end()) { // over the budget, but only with sprites just found: try again once they aren't
      static lv_timer_t* s_retry = nullptr;
      if (!s_retry) {
        s_retry = lv_timer_create(
            [](lv_timer_t*) {
              lv_timer_delete(s_retry);
              s_retry = nullptr;
              trim();
            },
            kJustFoundMs, nullptr);
      }
      return;
    }
    if (oldest->second.described) {
      if (s_drop_listener) s_drop_listener(&oldest->second.dsc);
      lv_image_cache_drop(&oldest->second.dsc);
    }
    s_loaded.erase(oldest);
  }
}

Loaded* loaded_for(const lv_image_dsc_t* picture) {
  for (auto& [name, item] : s_loaded)
    if (item.described && &item.dsc == picture) return &item;
  return nullptr;
}

} // namespace

void init() {
  s_card = nullptr;
  const hal::CardFolder* card = hw().card();
  if (!card) {
    std::printf("[assets] no memory card: only the built-in art\n");
    return;
  }
  if (!s_pack.open(*card)) {
    std::printf("[assets] no usable %s on the card: only the built-in art\n", hal::kPackPath);
    return;
  }
  s_card = card;
  std::printf("[assets] %s: %zu assets, build %08x\n", hal::kPackPath, s_pack.entries.size(), (unsigned)s_pack.build);
}

Sprite find_sprite(const std::string& name) {
  Sprite found;
  if (const lv_image_dsc_t* built_in = sprite_get(name.c_str())) {
    found.picture = built_in;
    found.width = built_in->header.w;
    found.height = built_in->header.h;
    return found;
  }
  const hal::PackEntry* entry = s_card ? s_pack.find(name) : nullptr;
  if (!entry || entry->kind != hal::PackKind::Sprite) return found;
  found.width = entry->width;
  found.height = entry->height;
  auto it = s_loaded.find(name);
  Loaded& item = it != s_loaded.end() ? it->second : start_loading(*entry);
  LoadState state = item.state.load(std::memory_order_acquire);
  if (state == LoadState::Loading) {
    found.coming = true;
    return found;
  }
  if (state == LoadState::Failed) {
    if (!item.reported) { // count it and say so once
      item.reported = true;
      s_failed++;
      std::printf("[assets] %s is damaged in the pack: not shown\n", name.c_str());
    }
    return found;
  }
  if (!item.described) {
    item.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    item.dsc.header.cf = color_format(entry->pixels);
    item.dsc.header.w = entry->width;
    item.dsc.header.h = entry->height;
    item.dsc.header.stride = entry->stride;
    item.dsc.data_size = entry->size;
    item.dsc.data = item.data.get();
    item.described = true;
    if (item.load_ms > s_slowest_ms) {
      s_slowest_ms = item.load_ms;
      s_slowest = name;
    }
  }
  item.last_used = lv_tick_get();
  found.picture = &item.dsc;
  return found;
}

void hold(const lv_image_dsc_t* picture) {
  if (Loaded* item = loaded_for(picture)) item->users++;
}

void release(const lv_image_dsc_t* picture) {
  Loaded* item = loaded_for(picture);
  if (!item || item->users == 0) return;
  item->users--;
  if (item->users == 0) trim();
}

void on_drop(void (*listener)(const lv_image_dsc_t* picture)) {
  s_drop_listener = listener;
}

bool find_clip(const char* name, const int16_t*& samples, uint32_t& count) {
  if (const clip_entry_t* built_in = clip_get(name)) {
    samples = built_in->samples;
    count = built_in->count;
    return true;
  }
  auto it = s_loaded.find(name);
  if (it == s_loaded.end() || it->second.entry.kind != hal::PackKind::Clip ||
      it->second.state.load(std::memory_order_acquire) != LoadState::Ready)
    return false;
  samples = (const int16_t*)it->second.data.get();
  count = it->second.entry.size / 2;
  return true;
}

void want_clip(const char* name) {
  if (!s_card || clip_get(name) || s_loaded.count(name)) return;
  const hal::PackEntry* entry = s_pack.find(name);
  if (entry && entry->kind == hal::PackKind::Clip) start_loading(*entry);
}

void drop_clip(const char* name) {
  auto it = s_loaded.find(name);
  // Never while it loads: the storage task is writing into it.
  if (it == s_loaded.end() || it->second.entry.kind != hal::PackKind::Clip ||
      it->second.state.load(std::memory_order_acquire) == LoadState::Loading)
    return;
  s_loaded.erase(it);
}

std::string report() {
  if (!s_card) return "[assets] built-in art only (no card, or no usable pack)";
  size_t bytes = 0, shown_bytes = 0;
  int ready = 0, loading = 0, shown = 0;
  for (auto& [name, item] : s_loaded) {
    LoadState state = item.state.load(std::memory_order_acquire);
    if (state == LoadState::Loading) loading++;
    if (state != LoadState::Ready) continue;
    ready++;
    bytes += item.entry.size;
    if (item.users > 0) {
      shown++;
      shown_bytes += item.entry.size;
    }
  }
  char line[256];
  std::snprintf(line, sizeof line,
                "[assets] pack build %08x, %zu assets | in memory %d (%zu KB), %d shown (%zu KB), %d loading | "
                "budget for the rest %zu KB | loads %u, damaged %u, slowest %u ms (%s)",
                (unsigned)s_pack.build, s_pack.entries.size(), ready, bytes / 1024, shown, shown_bytes / 1024, loading,
                kAssetBudgetBytes / 1024, (unsigned)s_loads, (unsigned)s_failed, (unsigned)s_slowest_ms,
                s_slowest.c_str());
  return line;
}

} // namespace ui::assets
