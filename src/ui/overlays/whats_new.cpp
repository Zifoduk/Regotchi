// What's new: after an update, the changes of every release since the version the device had (CHANGELOG.md, built into
// the firmware). ui.cpp opens it at start-up, and again each time the screen wakes until "Got it" dismisses it, so an
// update installed while nobody watches is still told about. With nothing new it shows the newest release's changes.
#include "ui/page.hpp"
#include "ui/updates.hpp"

namespace ui {

static const int kListHeight = 208;
static const int kLineHeight = 22; // about a line of text, to count those hidden below

// ============================================================ Widgets
static lv_obj_t* s_version; // "Updated to v1.0.3"
static lv_obj_t* s_list;    // scrolls
static lv_obj_t* s_changes;
static ScrollHints s_hints;

// One text for all releases, since how many there are is only known on opening. LVGL's recolour strings make each
// version gold when there are several (tools/changelog.py allows no # in the changes themselves).
static std::string changes_text(const std::vector<hal::Release>& releases) {
  std::string text;
  for (const hal::Release& release : releases) {
    if (!text.empty()) text += "\n\n";
    if (releases.size() > 1) text += "#FFD966 " + release.version + "#\n";
    for (size_t i = 0; i < release.changes.size(); i++)
      text += (i > 0 ? "\n" : "") + std::string(LV_SYMBOL_BULLET " ") + release.changes[i];
  }
  return text;
}

static void create(lv_obj_t* layer) {
  lv_obj_t* heading = label(layer, &lv_font_montserrat_28, colors::gold, "What's new");
  lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 46);
  s_version = label(layer, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_version, LV_ALIGN_TOP_MID, 0, 84);

  s_list = lv_obj_create(layer);
  lv_obj_remove_style_all(s_list);
  lv_obj_set_size(s_list, 330, kListHeight);
  lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 118);
  lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
  s_changes = label(s_list, &lv_font_montserrat_16, colors::text);
  lv_label_set_long_mode(s_changes, LV_LABEL_LONG_MODE_WRAP);
  lv_label_set_recolor(s_changes, true);
  lv_obj_set_width(s_changes, lv_pct(100));
  lv_obj_set_style_text_align(s_changes, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_set_style_text_line_space(s_changes, 4, 0);
  s_hints = scroll_hints(s_list, colors::gold, kLineHeight);

  lv_obj_t* done = button(layer, "Got it", colors::gold, 160, 44);
  lv_obj_align(done, LV_ALIGN_TOP_MID, 0, 362);
  on_click(done, [] {
    updates::new_releases_seen();
    close_overlay(whats_new_overlay);
  });
}

static void refresh() {
  refresh_scroll_hints(s_hints);
  lv_obj_align_to(s_hints.more, s_list, LV_ALIGN_OUT_BOTTOM_RIGHT, -12, 4); // below the text, which fills the width
}

static void on_open() {
  std::vector<hal::Release> releases = updates::new_releases();
  bool updated = !releases.empty();
  if (!updated && !hal::kReleases.empty()) releases = {hal::kReleases.front()};
  if (!releases.empty()) set_text(s_version, updated ? "Updated to %s" : "In %s", releases.front().version.c_str());
  lv_label_set_text(s_changes, changes_text(releases).c_str()); // set_text() stops at 255 characters
  lv_obj_scroll_to_y(s_list, 0, LV_ANIM_OFF);
}

const Overlay whats_new_overlay = {
    .name = "What's new",
    .create = create,
    .refresh = refresh,
    .on_open = on_open,
};

} // namespace ui
