// The art and sounds: built into the firmware, or loaded from the asset pack on the memory card
// (hal/asset_pack.hpp, made by tools/make_pack.py). widgets.cpp and sound.cpp are the only users.
//
// What is built in is drawn straight away. Anything else is read from the pack on the storage task, never on the
// LVGL task, into PSRAM, and kept while an image shows it (sound clips while want_clip() keeps them). Sprites no image
// shows are dropped, oldest first, once they take more than kAssetBudgetBytes. Without a card (or with a damaged pack)
// only the built-in art exists.
#pragma once
#include <cstdint>
#include <string>

#include "lvgl.h"

namespace ui::assets {

// Opens the pack, if the card has one. Called by ui::init() before any page.
void init();

struct Sprite {
  const lv_image_dsc_t* picture = nullptr; // ready to draw; nullptr if not (yet)
  bool coming = false;                     // not ready, but it is in the pack and loading
  int width = 0, height = 0;               // known even while it loads
};
// Looks a sprite up by name, and starts loading it from the pack if it isn't ready.
Sprite find_sprite(const std::string& name);

// An image shows picture (from find_sprite): keep it in memory. release() when it no longer does.
void hold(const lv_image_dsc_t* picture);
void release(const lv_image_dsc_t* picture);
// Called with a picture just before it is freed, so copies made from it (widgets.cpp's fast copies) can go too.
void on_drop(void (*listener)(const lv_image_dsc_t* picture));

// A sound clip: built in, or loaded from the pack once want_clip() asked for it. False if there is none (yet).
bool find_clip(const char* name, const int16_t*& samples, uint32_t& count);
// Clips are big (the alarm's is 1 MB), so they are only in memory while they may be played: want_clip() starts
// loading one from the pack, drop_clip() frees it. Only drop a clip that has stopped playing.
void want_clip(const char* name);
void drop_clip(const char* name);

// For the `assets` console command: the pack, what is loaded, and how loading went.
std::string report();

} // namespace ui::assets
