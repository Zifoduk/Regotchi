// The building blocks declared in widgets.hpp.
#include "ui/widgets.hpp"

#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

#include "game/time_util.hpp"
#include "sprites.h"                                // generated from assets/sprites/ by tools/png2c.py
#include "src/misc/cache/instance/lv_image_cache.h" // lv_image_cache_drop(), not in lvgl.h
#include "ui/assets.hpp"
#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_color_t color, int width, int height) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, width, height);
  lv_obj_set_style_bg_color(b, colors::panel, 0);
  lv_obj_set_style_border_color(b, color, 0);
  lv_obj_set_style_border_width(b, 2, 0);
  lv_obj_set_style_radius(b, height / 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, color, LV_STATE_PRESSED); // lights up while pressed
  lv_obj_t* l = label(b, &lv_font_montserrat_16, colors::text, text);
  lv_obj_center(l);
  return b;
}

lv_obj_t* button_label(lv_obj_t* button) {
  return lv_obj_get_child(button, 0);
}

void button_fill(lv_obj_t* button, lv_color_t fill, lv_color_t text_color) {
  set_bg_color(button, fill);
  for (uint32_t i = 0; i < lv_obj_get_child_count(button); i++) {
    lv_obj_t* child = lv_obj_get_child(button, (int32_t)i);
    if (lv_obj_check_type(child, &lv_label_class)) set_text_color(child, text_color);
  }
}

// The sprite's stored name at scale 1 or 2. LVGL can't scale indexed images quickly, so png2c.py stores each size
// ready-made: cats as "cat_x" (192 px, scale 2) and "cat_x_half" (128 px, scale 1); icons as "icon_x" (scale 1) and
// "icon_x_2x" (scale 2); boss_ and item_ sprites the same way as icons.
static std::string sized_name(const std::string& name, int scale) {
  bool cat = name.rfind("cat_", 0) == 0;
  if (scale == 2) return cat ? name : name + "_2x";
  return cat ? name + "_half" : name;
}

// The picture for a sprite (assets.cpp: built in, or from the memory card). Without a card only a few cats are built
// in: a cat's other moods then show its idle pose ("cat_happy_s2" -> "cat_idle_s2"). A boss not drawn yet shows the
// blob ("boss_yeti_hurt" -> "boss_blob_hurt").
static assets::Sprite sprite_picture(const std::string& name, int scale) {
  assets::Sprite found = assets::find_sprite(sized_name(name, scale));
  bool boss = name.rfind("boss_", 0) == 0 && name.rfind("boss_blob", 0) != 0;
  if (!found.picture && !found.coming && boss) {
    size_t look_end = name.find('_', 5);
    return assets::find_sprite(
        sized_name("boss_blob" + (look_end == std::string::npos ? "" : name.substr(look_end)), scale));
  }
  size_t stage = name.rfind("_s");
  if (found.picture || found.coming || name.rfind("cat_", 0) != 0 || stage == std::string::npos) return found;
  assets::Sprite idle = assets::find_sprite(sized_name("cat_idle" + name.substr(stage), scale));
  return idle.picture || idle.coming ? idle : found;
}

// Says why a sprite can't be shown: art that is on the memory card, without a card, is expected (said once); a name
// the art doesn't have is a mistake (an LVGL warning, which the smoke test fails on).
static void missing_sprite(const std::string& name, int scale) {
  static bool said = false;
  if (!sprite_known(sized_name(name, scale).c_str())) {
    LV_LOG_WARN("missing sprite %s", name.c_str());
  } else if (!said) {
    said = true;
    std::printf("[ui] some art is on the memory card only, and there is no card: it is not shown (first: %s)\n",
                name.c_str());
  }
}

// ------------------------------------------------------------ Fast copies of the big sprites
//
// Speed: the big cats are stored indexed (4 bits a pixel, see png2c.py) to save flash, but LVGL then
// decodes every row to 32-bit colour each time it draws one. While a cat is on screen we keep a copy in
// RGB565A8 instead (the screen's own 16-bit colour plus an 8-bit alpha plane), which LVGL draws directly.
// 192 KB each, in PSRAM on the board; copies no image uses any more are freed once there are too many.
//
// A fur colour from the shop is painted into the cat's copies as they are made (its pink coat colours swapped for
// the coat's), so a coloured cat draws exactly as fast as a plain one and needs no more memory.

constexpr size_t kMaxFastCopies = 4; // Home, Activity and the alarm each show one cat

struct FastCopy {
  lv_image_dsc_t dsc{};
  std::unique_ptr<uint8_t[]> pixels;
  int users = 0;          // images showing it
  uint32_t last_used = 0; // lv_tick_get() when last given to an image
  bool cat = false;       // a cat picture: painted with the coat
  uint32_t coat = 0;      // the coat it was painted with (0xRRGGBB, 0 = the cat's own)
};
static std::map<const lv_image_dsc_t*, FastCopy> s_fast; // by the indexed original
static uint32_t s_coat = 0;                              // the coat cats are drawn with now (set_cat_coat)

// The cat's coat colours are its pinks: red well above green. Each becomes the coat colour, as much darker as it
// was darker than the main pink, so the shading stays. The outline, eyes and highlights keep their colours.
static void paint_coat(uint8_t& b, uint8_t& g, uint8_t& r, uint32_t coat) {
  if (coat == 0 || r < 150 || r < g + 25) return;
  constexpr int kMainPinkBrightness = (253 * 3 + 218 * 6 + 227) / 10; // the coat's main colour in the art
  int brightness = (r * 3 + g * 6 + b) / 10;
  auto shade = [&](uint32_t channel) {
    return (uint8_t)std::min(255, (int)channel * brightness / kMainPinkBrightness);
  };
  r = shade((coat >> 16) & 0xFF);
  g = shade((coat >> 8) & 0xFF);
  b = shade(coat & 0xFF);
}

static bool wants_fast_copy(const lv_image_dsc_t* picture) {
  lv_color_format_t cf = (lv_color_format_t)picture->header.cf;
  return (cf == LV_COLOR_FORMAT_I4 || cf == LV_COLOR_FORMAT_I8) && picture->header.w >= 128;
}

// Indexed (I4 or I8: a BGRA palette, then rows of colour numbers) to RGB565A8.
static void convert_to_rgb565a8(const lv_image_dsc_t* in, FastCopy& out) {
  uint32_t w = in->header.w, h = in->header.h;
  int bits = in->header.cf == LV_COLOR_FORMAT_I4 ? 4 : 8;
  const uint8_t* palette = in->data;
  const uint8_t* rows = in->data + 4 * (1 << bits);
  out.pixels.reset(new uint8_t[w * h * 3]);
  uint16_t* rgb = (uint16_t*)out.pixels.get();
  uint8_t* alpha = out.pixels.get() + w * h * 2;
  for (uint32_t y = 0; y < h; y++) {
    const uint8_t* row = rows + y * in->header.stride;
    for (uint32_t x = 0; x < w; x++) {
      int i = bits == 8 ? row[x] : (x & 1) ? row[x / 2] & 0x0F : row[x / 2] >> 4;
      const uint8_t* c = palette + 4 * i; // B, G, R, A
      uint8_t b = c[0], g = c[1], r = c[2];
      if (out.cat) paint_coat(b, g, r, s_coat);
      rgb[y * w + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
      alpha[y * w + x] = c[3];
    }
  }
  out.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  out.dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
  out.dsc.header.w = w;
  out.dsc.header.h = h;
  out.dsc.header.stride = w * 2;
  out.dsc.data_size = w * h * 3;
  out.dsc.data = out.pixels.get();
  out.coat = out.cat ? s_coat : 0;
}

// Free the least recently used copies that no image shows, down to kMaxFastCopies.
static void trim_fast_copies() {
  while (s_fast.size() > kMaxFastCopies) {
    auto oldest = s_fast.end();
    for (auto it = s_fast.begin(); it != s_fast.end(); ++it)
      if (it->second.users == 0 && (oldest == s_fast.end() || it->second.last_used < oldest->second.last_used))
        oldest = it;
    if (oldest == s_fast.end()) return; // all in use
    lv_image_cache_drop(&oldest->second.dsc);
    s_fast.erase(oldest);
  }
}

// assets.cpp is about to free picture: its fast copy (made from it, and found by its address) goes too.
static void drop_fast_copy(const lv_image_dsc_t* picture) {
  auto it = s_fast.find(picture);
  if (it == s_fast.end()) return;
  lv_image_cache_drop(&it->second.dsc);
  s_fast.erase(it);
}

// What to give LVGL for picture (the sprite called name): its fast copy if it is a big indexed sprite, else
// picture itself.
static const lv_image_dsc_t* take_picture(const lv_image_dsc_t* picture, const std::string& name) {
  assets::hold(picture);
  if (!wants_fast_copy(picture)) return picture;
  FastCopy& copy = s_fast[picture];
  copy.cat = name.rfind("cat_", 0) == 0;
  if (!copy.pixels || copy.coat != (copy.cat ? s_coat : 0)) convert_to_rgb565a8(picture, copy);
  copy.users++;
  copy.last_used = lv_tick_get();
  trim_fast_copies();
  return &copy.dsc;
}

// The image no longer shows shown (a picture from take_picture()).
static void release_picture(const void* shown) {
  if (!shown) return;
  const lv_image_dsc_t* original = (const lv_image_dsc_t*)shown;
  for (auto& [picture, copy] : s_fast)
    if (&copy.dsc == shown) {
      copy.users--;
      original = picture;
    }
  assets::release(original);
}

// ------------------------------------------------------------ Sprites still loading from the memory card
//
// An image whose sprite is loading is given its size now (the pack knows it) and its picture when it arrives:
// a timer looks every 50 ms while any image waits.

namespace {
struct WaitingSprite {
  lv_obj_t* img;
  std::string name;
};
} // namespace
static std::vector<WaitingSprite> s_waiting;
static lv_timer_t* s_waiting_timer = nullptr;

static void stop_waiting(lv_obj_t* img) {
  std::erase_if(s_waiting, [img](const WaitingSprite& waiting) { return waiting.img == img; });
}

static void check_waiting(lv_timer_t*) {
  std::vector<WaitingSprite> still;
  for (const WaitingSprite& waiting : s_waiting) {
    int scale = (int)(intptr_t)lv_obj_get_user_data(waiting.img);
    assets::Sprite found = sprite_picture(waiting.name, scale);
    if (found.picture) { // hold the new picture before letting the old one go, which may free what isn't held
      const void* old = lv_image_get_src(waiting.img);
      lv_image_set_src(waiting.img, take_picture(found.picture, waiting.name));
      release_picture(old);
    } else if (found.coming) {
      still.push_back(waiting);
    } else {
      missing_sprite(waiting.name, scale); // the load failed
    }
  }
  s_waiting = std::move(still);
  if (s_waiting.empty()) lv_timer_pause(s_waiting_timer);
}

static void wait_for(lv_obj_t* img, const std::string& name) {
  stop_waiting(img);
  s_waiting.push_back({img, name});
  if (!s_waiting_timer) s_waiting_timer = lv_timer_create(check_waiting, 50, nullptr);
  lv_timer_resume(s_waiting_timer);
}

// A sprite image is going away: it no longer shows its picture or waits for one.
static void on_sprite_deleted(lv_event_t* e) {
  lv_obj_t* img = (lv_obj_t*)lv_event_get_target(e);
  stop_waiting(img);
  release_picture(lv_image_get_src(img));
}

lv_obj_t* sprite(lv_obj_t* parent, const std::string& name, int scale) {
  static bool started = false;
  if (!started) {
    started = true;
    assets::on_drop(drop_fast_copy);
  }
  lv_obj_t* img = lv_image_create(parent);
  lv_obj_set_user_data(img, (void*)(intptr_t)scale); // set_sprite() needs it
  lv_obj_add_event_cb(img, on_sprite_deleted, LV_EVENT_DELETE, nullptr);
  if (name.empty()) return img; // nothing yet: set_sprite() gives it a picture
  assets::Sprite found = sprite_picture(name, scale);
  if (found.width > 0) lv_obj_set_size(img, found.width, found.height); // drawn 1:1, never scaled
  if (found.picture)
    lv_image_set_src(img, take_picture(found.picture, name));
  else if (found.coming)
    wait_for(img, name);
  else
    missing_sprite(name, scale);
  return img;
}

void set_sprite(lv_obj_t* img, const std::string& name) {
  int scale = (int)(intptr_t)lv_obj_get_user_data(img);
  assets::Sprite found = sprite_picture(name, scale);
  if (!found.picture) {
    if (found.coming)
      wait_for(img, name); // keeps showing the old picture until then
    else
      missing_sprite(name, scale);
    return;
  }
  stop_waiting(img);
  const void* shown = lv_image_get_src(img);
  auto fast = s_fast.find(found.picture);
  if (shown == found.picture || (fast != s_fast.end() && shown == &fast->second.dsc)) return; // unchanged
  lv_image_set_src(img, take_picture(found.picture, name)); // held before the old one goes (see check_waiting())
  release_picture(shown);
}

void clear_sprite(lv_obj_t* img) {
  stop_waiting(img);
  release_picture(lv_image_get_src(img));
  lv_image_set_src(img, nullptr);
}

// ------------------------------------------------------------ What the cat wears

// The fur colours' coats (0xRRGGBB), by catalogue key. A coat without one here leaves the cat as drawn.
struct Coat {
  const char* key;
  uint32_t rgb;
};
static const Coat kCoats[] = {
    {"fur_ginger", 0xF2A65A}, {"fur_grey", 0xBFC3CC},   {"fur_cream", 0xFAEBC8},
    {"fur_night", 0x6E6E96},  {"fur_golden", 0xFFD25A},
};

static uint32_t coat_of(int item) {
  if (item < 0 || item >= pet::kCatalogCount) return 0;
  for (const Coat& coat : kCoats)
    if (std::strcmp(coat.key, pet::kCatalog[item].key) == 0) return coat.rgb;
  return 0;
}

// Paints every cat with coat from now on: the copies on screen are made again once (not every frame).
static void set_cat_coat(uint32_t coat) {
  if (coat == s_coat) return;
  s_coat = coat;
  for (auto& [picture, copy] : s_fast) {
    if (!copy.cat) continue;
    lv_image_cache_drop(&copy.dsc);
    convert_to_rgb565a8(picture, copy);
  }
  lv_obj_invalidate(lv_screen_active());
  lv_obj_invalidate(lv_layer_top());
}

// Where each wear slot sits on the cat, as a share of its picture's height (all the cats' heads are in the same
// place): the hat's bottom on the top of the head, the glasses' middle on the eyes, a collar's top under the chin.
static const float kHatBottom = 0.27f, kEyes = 0.41f, kNeckTop = 0.5f;

void dress_cat(lv_obj_t* cat, const pet::Game& game) {
  set_cat_coat(coat_of(game.fur()));
  int scale = (int)(intptr_t)lv_obj_get_user_data(cat);
  int size = scale >= 2 ? 192 : 128; // the cat pictures (tools/png2c.py)
  // Each slot's picture is made on the cat the first time something is worn there (the pages' cats are never
  // deleted, so they are kept by the cat's address), and only changed when what is worn there changes.
  struct Worn {
    lv_obj_t* picture = nullptr;
    int item = -1;
  };
  static std::map<lv_obj_t*, std::array<Worn, pet::kWearSlots>> s_worn;
  std::array<Worn, pet::kWearSlots>& slots = s_worn[cat];
  for (int slot = 0; slot < pet::kWearSlots; slot++) {
    int item = game.worn((pet::WearSlot)slot);
    Worn& worn = slots[slot];
    if (worn.picture) show(worn.picture, item >= 0);
    if (item < 0 || item == worn.item) continue;
    worn.item = item;
    if (!worn.picture) {
      worn.picture = sprite(cat, item_sprite(item), scale);
      lv_obj_remove_flag(worn.picture, LV_OBJ_FLAG_CLICKABLE);
    }
    set_sprite(worn.picture, item_sprite(item));
    lv_obj_set_size(worn.picture, LV_SIZE_CONTENT, LV_SIZE_CONTENT); // pictures differ in size
    switch ((pet::WearSlot)slot) {
    case pet::WearSlot::Head:
      lv_obj_align(worn.picture, LV_ALIGN_BOTTOM_MID, 0, -(int)(size * (1 - kHatBottom)));
      break;
    case pet::WearSlot::Face:
      lv_obj_align(worn.picture, LV_ALIGN_CENTER, 0, (int)(size * (kEyes - 0.5f)));
      break;
    case pet::WearSlot::Neck:
      lv_obj_align(worn.picture, LV_ALIGN_TOP_MID, 0, (int)(size * kNeckTop));
      break;
    }
  }
}

lv_obj_t* background(lv_obj_t* parent, const std::string& name) {
  lv_obj_t* img = sprite(parent, name, 1); // already screen-sized (tools/png2c.py): drawn 1:1, no scaling
  lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);
  lv_obj_move_background(img);
  return img;
}

lv_obj_t* backdrop(lv_obj_t* parent, int diameter) {
  lv_obj_t* disc = lv_obj_create(parent);
  lv_obj_remove_style_all(disc);
  lv_obj_set_size(disc, diameter, diameter);
  lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(disc, colors::backdrop, 0);
  lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
  lv_obj_remove_flag(disc, LV_OBJ_FLAG_CLICKABLE);
  return disc;
}

// Speed: a ring is a screen-sized arc, and LVGL draws an arc by walking every row of its whole square box
// with per-pixel masks, even where nothing is drawn (the hole, the far side). On the board that was half of
// every redraw on Home. Before LVGL draws a ring, shrink the area it may draw to the box around the ring's
// actual sweep, and skip it entirely when the area being redrawn doesn't reach it (e.g. inside the hole).
static lv_area_t s_saved_clip; // the clip area while a ring is drawn (LVGL draws one object at a time)

// The box around the part of a circle between start and end (degrees, 0 = 3 o'clock, clockwise),
// between radius inner and outer, centred on (cx, cy).
static lv_area_t sweep_box(int32_t cx, int32_t cy, int32_t inner, int32_t outer, int32_t start, int32_t end) {
  while (end < start) end += 360;
  lv_area_t box = {INT16_MAX, INT16_MAX, INT16_MIN, INT16_MIN};
  auto add = [&](int32_t deg, int32_t r) {
    int32_t x = cx + (lv_trigo_cos((int16_t)(deg % 360)) * r >> LV_TRIGO_SHIFT);
    int32_t y = cy + (lv_trigo_sin((int16_t)(deg % 360)) * r >> LV_TRIGO_SHIFT);
    box.x1 = LV_MIN(box.x1, x), box.y1 = LV_MIN(box.y1, y);
    box.x2 = LV_MAX(box.x2, x), box.y2 = LV_MAX(box.y2, y);
  };
  for (int32_t r : {inner, outer}) {
    add(start, r);
    add(end, r);
  }
  for (int32_t axis = 0; axis <= 720; axis += 90) // the circle's outermost points the sweep passes
    if (axis > start && axis < end) add(axis, outer);
  return box;
}

static void ring_draw_begin(lv_event_t* e) {
  lv_obj_t* arc = lv_event_get_target_obj(e);
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t coords;
  lv_obj_get_coords(arc, &coords);
  int32_t cx = (coords.x1 + coords.x2) / 2, cy = (coords.y1 + coords.y2) / 2;
  int32_t pad = lv_obj_get_style_pad_left(arc, LV_PART_MAIN);
  int32_t width =
      LV_MAX(lv_obj_get_style_arc_width(arc, LV_PART_MAIN), lv_obj_get_style_arc_width(arc, LV_PART_INDICATOR));
  int32_t outer = LV_MIN(lv_area_get_width(&coords), lv_area_get_height(&coords)) / 2 - pad;
  int32_t rotation = lv_arc_get_rotation(arc);
  lv_area_t box = sweep_box(cx, cy, LV_MAX(outer - width, 0), outer, lv_arc_get_bg_angle_start(arc) + rotation,
                            lv_arc_get_bg_angle_end(arc) + rotation);
  lv_area_increase(&box, width / 2 + 2, width / 2 + 2); // the rounded ends stick out half a width
  s_saved_clip = layer->_clip_area;
  lv_area_t clip = {LV_MAX(box.x1, s_saved_clip.x1), LV_MAX(box.y1, s_saved_clip.y1), LV_MIN(box.x2, s_saved_clip.x2),
                    LV_MIN(box.y2, s_saved_clip.y2)};
  if (clip.x1 > clip.x2 || clip.y1 > clip.y2) {
    lv_event_stop_processing(e); // nothing of the ring in the area being redrawn
    return;
  }
  // Inside the hole: the farthest corner of the redrawn area is closer to the centre than the inner edge.
  int32_t hole = outer - width - 2;
  int32_t dx = LV_MAX(LV_ABS(clip.x1 - cx), LV_ABS(clip.x2 - cx));
  int32_t dy = LV_MAX(LV_ABS(clip.y1 - cy), LV_ABS(clip.y2 - cy));
  if (hole > 0 && dx * dx + dy * dy < hole * hole) {
    lv_event_stop_processing(e);
    return;
  }
  layer->_clip_area = clip;
}

static void ring_draw_end(lv_event_t* e) {
  lv_event_get_layer(e)->_clip_area = s_saved_clip;
}

lv_obj_t* ring(lv_obj_t* parent, int size, int width, int start_deg, int end_deg, lv_color_t color) {
  lv_obj_t* arc = lv_arc_create(parent);
  lv_obj_add_event_cb(arc, ring_draw_begin, (lv_event_code_t)(LV_EVENT_DRAW_MAIN | LV_EVENT_PREPROCESS), nullptr);
  lv_obj_add_event_cb(arc, ring_draw_end, LV_EVENT_DRAW_MAIN, nullptr);
  lv_obj_set_size(arc, size, size);
  lv_obj_center(arc);
  lv_arc_set_bg_angles(arc, start_deg, end_deg);
  lv_arc_set_range(arc, 0, 100);
  lv_arc_set_value(arc, 0);
  lv_obj_remove_style(arc, nullptr, LV_PART_KNOB); // no draggable knob: it only shows progress
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, color, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, color, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(arc, LV_OPA_20, LV_PART_MAIN); // the empty part is faint
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
  return arc;
}

lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color) {
  return ring(parent, kPageRingSize, kPageRingWidth, 115, 425, color);
}

lv_obj_t* bar(lv_obj_t* parent, int width, int height, lv_color_t color) {
  lv_obj_t* b = lv_bar_create(parent);
  lv_obj_set_size(b, width, height);
  lv_bar_set_range(b, 0, 100);
  lv_obj_set_style_bg_color(b, color, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_bg_color(b, color, LV_PART_INDICATOR);
  return b;
}

lv_obj_t* page_title(lv_obj_t* parent, const char* text) {
  lv_obj_t* title = label(parent, &lv_font_montserrat_20, colors::pink, text);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 44);
  return title;
}

lv_obj_t* make_switch(lv_obj_t* parent) {
  lv_obj_t* sw = lv_switch_create(parent);
  // The colour of the switch when it is on.
  lv_obj_set_style_bg_color(sw, colors::accent, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
  return sw;
}

void set_switch(lv_obj_t* sw, bool on) {
  if (on == lv_obj_has_state(sw, LV_STATE_CHECKED)) return;
  if (on)
    lv_obj_add_state(sw, LV_STATE_CHECKED);
  else
    lv_obj_remove_state(sw, LV_STATE_CHECKED);
}

lv_obj_t* container(lv_obj_t* parent) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box); // no background, border or padding
  lv_obj_set_size(box, kScreen, kScreen);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE); // let touches through to what's behind
  return box;
}

lv_obj_t* plain_row(lv_obj_t* list, const char* name) {
  lv_obj_t* row = lv_obj_create(list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, 330, 52);
  lv_obj_set_style_bg_color(row, colors::panel, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(row, 14, 0);
  lv_obj_set_style_pad_hor(row, 12, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* name_label = label(row, &lv_font_montserrat_16, colors::text, name);
  lv_obj_align(name_label, LV_ALIGN_LEFT_MID, 0, 0);
  return row;
}

SettingRow stepper_row(lv_obj_t* list, const char* name, int step, std::function<void(int)> change) {
  SettingRow r;
  r.row = plain_row(list, name);
  r.value = label(r.row, &lv_font_montserrat_16, colors::pink);
  lv_obj_t* minus = button(r.row, LV_SYMBOL_MINUS, colors::accent, 40, 36);
  lv_obj_align(minus, LV_ALIGN_RIGHT_MID, -136, 0);
  on_click_and_repeat(minus, [change, step] { change(-step); });
  lv_obj_t* plus = button(r.row, LV_SYMBOL_PLUS, colors::accent, 40, 36);
  lv_obj_align(plus, LV_ALIGN_RIGHT_MID, 0, 0);
  on_click_and_repeat(plus, [change, step] { change(+step); });
  lv_obj_set_width(r.value, 92);
  lv_obj_align(r.value, LV_ALIGN_RIGHT_MID, -42, 0);
  return r;
}

void show(lv_obj_t* widget, bool visible) {
  bool hidden = lv_obj_has_flag(widget, LV_OBJ_FLAG_HIDDEN);
  if (visible == !hidden) return;
  if (visible)
    lv_obj_remove_flag(widget, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(widget, LV_OBJ_FLAG_HIDDEN);
}

void set_text(lv_obj_t* l, const char* fmt, ...) {
  char text[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(text, sizeof text, fmt, args);
  va_end(args);
  if (std::strcmp(lv_label_get_text(l), text) != 0) lv_label_set_text(l, text); // avoid needless redraws
}

void set_text_color(lv_obj_t* l, lv_color_t color) {
  if (!lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), color)) lv_obj_set_style_text_color(l, color, 0);
}

void set_bg_color(lv_obj_t* w, lv_color_t color) {
  if (!lv_color_eq(lv_obj_get_style_bg_color(w, LV_PART_MAIN), color)) lv_obj_set_style_bg_color(w, color, 0);
}

void set_bg_opa(lv_obj_t* w, lv_opa_t opa) {
  if (lv_obj_get_style_bg_opa(w, LV_PART_MAIN) != opa) lv_obj_set_style_bg_opa(w, opa, 0);
}

void set_border_color(lv_obj_t* w, lv_color_t color) {
  if (!lv_color_eq(lv_obj_get_style_border_color(w, LV_PART_MAIN), color)) lv_obj_set_style_border_color(w, color, 0);
}

// ------------------------------------------------------------ Flashing
// An endless animation from 0 to 1000 each second: lit for the second half, faint for the first.
// The opacity only changes (and the widget only redraws) twice a second.
constexpr uint32_t kFlashPeriodMs = 1000;
constexpr lv_opa_t kFlashFaint = LV_OPA_20;

static void flash_step(void* widget, int32_t step) {
  lv_obj_t* w = (lv_obj_t*)widget;
  lv_opa_t opa = step >= 500 ? (lv_opa_t)LV_OPA_COVER : kFlashFaint;
  if (lv_obj_get_style_opa(w, LV_PART_MAIN) != opa) lv_obj_set_style_opa(w, opa, 0);
}

void set_flashing(lv_obj_t* widget, bool flashing) {
  bool running = lv_anim_get(widget, flash_step) != nullptr;
  if (flashing == running) return;
  if (!flashing) {
    lv_anim_delete(widget, flash_step);
    flash_step(widget, 1000); // back to fully lit
    return;
  }
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, widget);
  lv_anim_set_exec_cb(&a, flash_step);
  lv_anim_set_values(&a, 0, 1000);
  lv_anim_set_duration(&a, kFlashPeriodMs);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);
}

// ------------------------------------------------------------ Chevrons along a ring
// One chevron is the brightest, the one behind it half lit, the rest faint. Each step moves the
// brightest one along. Only the chevrons whose brightness changes redraw.
constexpr int kChevronSpacing = 48;  // pixels between chevrons, along the ring
constexpr int kChaseStepMs = 110;    // time each chevron stays the brightest
constexpr int kChevronLength = 4;    // from the middle to the tip, along the ring (pixels)
constexpr int kChevronHalfWidth = 4; // across the ring: fits inside a 12 px ring
constexpr lv_opa_t kChevronDim = LV_OPA_30;
constexpr lv_opa_t kChevronTrail = LV_OPA_60; // the one just behind the brightest

static void chase_step(void* chevrons, int32_t step) {
  lv_obj_t* box = (lv_obj_t*)chevrons;
  int count = (int)lv_obj_get_child_count(box);
  for (int i = 0; i < count; i++) {
    int behind = (step % count - i + count) % count; // 0 = the brightest
    lv_opa_t opa = behind == 0 ? (lv_opa_t)LV_OPA_COVER : behind == 1 ? kChevronTrail : kChevronDim;
    lv_obj_t* chevron = lv_obj_get_child(box, i);
    if (lv_obj_get_style_opa(chevron, LV_PART_MAIN) != opa) lv_obj_set_style_opa(chevron, opa, 0);
  }
}

static void delete_chevron_points(lv_event_t* e) {
  delete[] (lv_point_precise_t*)lv_event_get_user_data(e);
}

lv_obj_t* ring_chevrons(lv_obj_t* parent, lv_obj_t* ring) {
  lv_obj_t* box = container(parent);
  int32_t start = lv_arc_get_bg_angle_start(ring), end = lv_arc_get_bg_angle_end(ring);
  if (end <= start) end += 360; // LVGL keeps angles in 0..359: 425 comes back as 65
  float radius = lv_obj_get_style_width(ring, LV_PART_MAIN) / 2.0f - lv_obj_get_style_pad_left(ring, LV_PART_MAIN) -
                 lv_obj_get_style_arc_width(ring, LV_PART_MAIN) / 2.0f; // the middle line of the ring
  float sweep = (end - start) * 3.14159265f / 180.0f;
  int count = LV_MAX(1, (int)std::lround(sweep * radius / kChevronSpacing));

  // LVGL keeps a pointer to each line's points: they live as long as the box.
  lv_point_precise_t* points = new lv_point_precise_t[count * 3];
  lv_obj_add_event_cb(box, delete_chevron_points, LV_EVENT_DELETE, points);

  const int size = 2 * (kChevronLength + kChevronHalfWidth); // each chevron's own square, centred on it
  const float mid = size / 2.0f;
  for (int i = 0; i < count; i++) {
    float rad = start * 3.14159265f / 180.0f + sweep * (i + 0.5f) / count;
    float nx = std::cos(rad), ny = std::sin(rad); // outwards (y points down, angles go clockwise)
    float tx = -ny, ty = nx;                      // along the ring, clockwise
    lv_point_precise_t* p = points + i * 3;
    p[0] = {(lv_value_precise_t)(mid - tx * kChevronLength + nx * kChevronHalfWidth),
            (lv_value_precise_t)(mid - ty * kChevronLength + ny * kChevronHalfWidth)};
    p[1] = {(lv_value_precise_t)(mid + tx * kChevronLength), (lv_value_precise_t)(mid + ty * kChevronLength)};
    p[2] = {(lv_value_precise_t)(mid - tx * kChevronLength - nx * kChevronHalfWidth),
            (lv_value_precise_t)(mid - ty * kChevronLength - ny * kChevronHalfWidth)};

    lv_obj_t* line = lv_line_create(box);
    lv_line_set_points(line, p, 3);
    lv_obj_set_size(line, size, size);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_color(line, colors::text, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_obj_set_pos(line, (int32_t)std::lround(kScreen / 2.0f + nx * radius - mid),
                   (int32_t)std::lround(kScreen / 2.0f + ny * radius - mid));
  }
  show(box, false);
  return box;
}

void set_chasing(lv_obj_t* chevrons, bool chasing, float speed) {
  bool running = lv_anim_get(chevrons, chase_step) != nullptr;
  if (chasing == running) return;
  show(chevrons, chasing);
  if (!chasing) {
    lv_anim_delete(chevrons, chase_step);
    return;
  }
  int count = (int)lv_obj_get_child_count(chevrons);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, chevrons);
  lv_anim_set_exec_cb(&a, chase_step);
  lv_anim_set_values(&a, 0, count); // linear: each value for an equal time (count wraps to 0)
  lv_anim_set_duration(&a, (uint32_t)std::lround(count * kChaseStepMs / speed));
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);
}

// ============================================================ Reacting to touches
//
// LVGL calls a plain C function when something happens to a widget, and passes it one
// pointer ("user data") of our choosing. We store the Action in that pointer, so the
// one function run_action() can run any Action. The Action is deleted with its widget.

static void run_action(lv_event_t* e) {
  Action* action = (Action*)lv_event_get_user_data(e);
  (*action)();
  update();
}

static void delete_action(lv_event_t* e) {
  delete (Action*)lv_event_get_user_data(e);
}

void on_lv_event(lv_obj_t* widget, lv_event_code_t event, Action action) {
  Action* kept = new Action(std::move(action));
  lv_obj_add_event_cb(widget, run_action, event, kept);
  lv_obj_add_event_cb(widget, delete_action, LV_EVENT_DELETE, kept);
}

void on_click(lv_obj_t* widget, Action action) {
  on_lv_event(widget, LV_EVENT_CLICKED, std::move(action));
}

void on_click_and_repeat(lv_obj_t* widget, Action action) {
  on_lv_event(widget, LV_EVENT_CLICKED, action);
  on_lv_event(widget, LV_EVENT_LONG_PRESSED_REPEAT, std::move(action));
}

void on_hold(lv_obj_t* widget, const char* hint, Action action) {
  // SHORT_CLICKED, not CLICKED: LVGL sends CLICKED after a long press too.
  on_lv_event(widget, LV_EVENT_SHORT_CLICKED, [hint] { toast(hint); });
  on_lv_event(widget, LV_EVENT_LONG_PRESSED, std::move(action));
}

void on_toggle(lv_obj_t* sw, std::function<void(bool on)> action) {
  on_lv_event(sw, LV_EVENT_VALUE_CHANGED, [sw, action] { action(lv_obj_has_state(sw, LV_STATE_CHECKED)); });
}

// A stroke adds up how far the finger has moved since it touched down.
struct Stroke {
  int distance_needed;
  int moved = 0;
  Action action;
};

static void stroke_event(lv_event_t* e) {
  Stroke* stroke = (Stroke*)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    stroke->moved = 0; // finger down: start counting
  } else if (code == LV_EVENT_PRESSING) {
    lv_point_t step;
    lv_indev_get_vect(lv_indev_active(), &step); // how far the finger moved since last time
    stroke->moved += std::abs(step.x) + std::abs(step.y);
    if (stroke->moved > stroke->distance_needed) {
      stroke->moved = 0;
      stroke->action();
      update();
    }
  } else if (code == LV_EVENT_DELETE) {
    delete stroke;
  }
}

void on_stroke(lv_obj_t* widget, int distance, Action action) {
  Stroke* stroke = new Stroke{distance, 0, std::move(action)};
  lv_obj_add_event_cb(widget, stroke_event, LV_EVENT_PRESSED, stroke);
  lv_obj_add_event_cb(widget, stroke_event, LV_EVENT_PRESSING, stroke);
  lv_obj_add_event_cb(widget, stroke_event, LV_EVENT_DELETE, stroke);
}

using DragAction = std::function<void(int x, int y, bool moved)>;

static void drag_event(lv_event_t* e) {
  DragAction* action = (DragAction*)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_DELETE) {
    delete action;
    return;
  }
  bool moved = code == LV_EVENT_PRESSING;
  lv_point_t step, finger;
  lv_indev_get_vect(lv_indev_active(), &step);
  if (moved && step.x == 0 && step.y == 0) return; // PRESSING comes many times a second, even from a still finger
  lv_indev_get_point(lv_indev_active(), &finger);
  lv_area_t area;
  lv_obj_get_coords((lv_obj_t*)lv_event_get_current_target(e), &area);
  (*action)(finger.x - (area.x1 + area.x2) / 2, finger.y - (area.y1 + area.y2) / 2, moved);
  update();
}

void on_drag(lv_obj_t* widget, DragAction action) {
  DragAction* kept = new DragAction(std::move(action));
  lv_obj_add_event_cb(widget, drag_event, LV_EVENT_PRESSED, kept);
  lv_obj_add_event_cb(widget, drag_event, LV_EVENT_PRESSING, kept);
  lv_obj_add_event_cb(widget, drag_event, LV_EVENT_DELETE, kept);
}

// ============================================================ Text

std::string format(const char* fmt, ...) {
  char text[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(text, sizeof text, fmt, args);
  va_end(args);
  return text;
}

std::string clock_text(int minute) {
  minute = ((minute % 1440) + 1440) % 1440; // 1440 minutes in a day: 25:00 -> 01:00
  return format("%02d:%02d", minute / 60, minute % 60);
}

std::string date_text(int game_day) {
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  int year, month, day;
  pet::date_of(pet::day_start(game_day), year, month, day);
  return format("%d %s", day, kMonths[(month - 1) % 12]);
}

std::string cat_sprite(const char* mood, int body_stage) {
  return format("cat_%s_s%d", mood, body_stage);
}

// The flame grows at 3 and at 7 days: a week-long streak gets the biggest one.
std::string flame_sprite(int streak) {
  if (streak <= 0) return "";
  if (streak < 3) return "icon_flame_1";
  if (streak < 7) return "icon_flame_2";
  return "icon_flame_3";
}

std::string item_sprite(int item) {
  if (item < 0 || item >= pet::kCatalogCount) return "";
  return std::string("item_") + pet::kCatalog[item].key;
}

std::string wallpaper_sprite(int item) {
  if (item < 0 || item >= pet::kCatalogCount) return "view_home";
  return std::string("view_") + pet::kCatalog[item].key;
}

std::string needs_text(pet::Missing missing, bool short_form) {
  static const char* const kStages[] = {"kitten", "young cat", "adult", "elder"};
  int n = missing.need;
  switch (missing.gate) {
  case pet::Gate::None:
    return "";
  case pet::Gate::Level:
    return short_form ? format("Lv %d", n) : format("Unlocks at level %d", n);
  case pet::Gate::Bond:
    return short_form ? format("Bond %d", n) : format("Needs bond %d", n);
  case pet::Gate::Streak:
    return short_form ? format("%d days", n) : format("Needs a %d-day streak", n);
  case pet::Gate::Bosses:
    return short_form ? format("%d bosses", n) : format("Needs %d bosses beaten", n);
  case pet::Gate::Stage:
    if (n < 0 || n > 3) n = 3;
    return short_form ? format("%c%s", kStages[n][0] - 32, kStages[n] + 1)
                      : format("Unlocks when the cat is %s %s", n == 2 || n == 3 ? "an" : "a", kStages[n]);
  case pet::Gate::Trophies:
    return short_form ? format("%d trophies", n) : format("Needs %d trophies", n);
  case pet::Gate::Treasures:
    return short_form ? format("%d treasures", n) : format("Needs %d expedition treasures found", n);
  case pet::Gate::Trait: {
    pet::Trait trait = (pet::Trait)n;
    std::string name = pet::trait_name(trait);
    if (short_form) return name.empty() ? name : (char)(name[0] - 32) + name.substr(1);
    return format("For %s %s cat: %s on %d of %d days", name[0] == 'a' ? "an" : "a", name.c_str(),
                  pet::trait_habit(trait), pet::balance::kTraitDaysNeeded, pet::balance::kTraitWindowDays);
  }
  case pet::Gate::Base: // an upgrade: the thing it upgrades, first
    if (n < 0 || n >= pet::kCatalogCount) return "";
    return short_form ? std::string("Upgrade") : format("Needs the %s first", pet::kCatalog[n].name);
  case pet::Gate::Season: // seasonal stock: sold only in its season
    return short_form ? std::string(pet::season_name(n))
                      : format("Sold in %s (%s)", pet::season_name(n), pet::season_months(n));
  }
  return "";
}

// Healthy above two thirds of its HP, then hurt, then battered for the last third. Each boss has its own look.
std::string boss_sprite(int week, int hp, int max_hp) {
  std::string name = std::string("boss_") + pet::boss_look(week);
  if (max_hp <= 0 || 3 * hp > 2 * max_hp) return name;
  if (3 * hp > max_hp) return name + "_hurt";
  return name + "_beaten";
}

// ============================================================ Scroll hints

ScrollHints scroll_hints(lv_obj_t* list, lv_color_t color, int row_pitch) {
  ScrollHints hints;
  hints.list = list;
  hints.row_pitch = row_pitch;
  lv_obj_t* parent = lv_obj_get_parent(list);
  hints.more = button(parent, "", color, 104, 24);
  button_fill(hints.more, color, colors::ink);
  lv_obj_set_style_text_font(button_label(hints.more), &lv_font_montserrat_14, 0);
  hints.up = button(parent, LV_SYMBOL_UP, color, 32, 18);
  button_fill(hints.up, color, colors::ink);
  lv_obj_set_style_text_font(button_label(hints.up), &lv_font_montserrat_14, 0);
  int page = row_pitch * 2; // a tap scrolls two rows
  on_click(hints.more, [list, page] { lv_obj_scroll_by_bounded(list, 0, -page, LV_ANIM_ON); });
  on_click(hints.up, [list, page] { lv_obj_scroll_by_bounded(list, 0, page, LV_ANIM_ON); });
  on_lv_event(list, LV_EVENT_SCROLL_END, [] {}); // the screen refresh after it updates the hints
  return hints;
}

void refresh_scroll_hints(const ScrollHints& hints) {
  bool shown = !lv_obj_has_flag(hints.list, LV_OBJ_FLAG_HIDDEN);
  lv_obj_update_layout(hints.list);
  int below = shown ? lv_obj_get_scroll_bottom(hints.list) : 0;
  int rows_below = below > 0 ? (below + hints.row_pitch - 1) / hints.row_pitch : 0;
  show(hints.more, rows_below > 0);
  show(hints.up, shown && lv_obj_get_scroll_top(hints.list) > 0);
  if (rows_below > 0) set_text(button_label(hints.more), LV_SYMBOL_DOWN "  %d more", rows_below);
  // Over the right end of the list's bottom and top edges, clear of the rows' text (which starts on the left).
  lv_obj_align_to(hints.more, hints.list, LV_ALIGN_BOTTOM_RIGHT, -12, 6);
  lv_obj_align_to(hints.up, hints.list, LV_ALIGN_TOP_RIGHT, -12, -6);
}

} // namespace ui
