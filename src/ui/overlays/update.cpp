// Update: an update is on the memory card (ui/updates.cpp). Opened at start-up when one is waiting and it is a good
// time (updates::good_time()). It asks first; "Update" then shows each step until the device restarts into the new
// firmware. "Later" closes it: it is offered again at the next start-up.
#include "ui/page.hpp"
#include "ui/updates.hpp"

namespace ui {

// ============================================================ Widgets
static lv_obj_t* s_heading;
static lv_obj_t* s_details;
static lv_obj_t* s_bar;
static lv_obj_t* s_install;
static lv_obj_t* s_later;

static void create(lv_obj_t* layer) {
  s_heading = label(layer, &lv_font_montserrat_28, colors::gold, "Update ready");
  lv_obj_align(s_heading, LV_ALIGN_TOP_MID, 0, 96);
  s_details = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_set_width(s_details, 320);
  lv_obj_set_style_text_align(s_details, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(s_details, LV_LABEL_LONG_WRAP);
  lv_obj_align(s_details, LV_ALIGN_TOP_MID, 0, 150);
  s_bar = bar(layer, 240, 12, colors::gold);
  lv_obj_align(s_bar, LV_ALIGN_TOP_MID, 0, 262);
  s_install = button(layer, "Update", colors::gold, 140, 44);
  lv_obj_align(s_install, LV_ALIGN_TOP_MID, -78, 300);
  on_click(s_install, [] { updates::apply(); });
  s_later = button(layer, "Later", colors::dim, 140, 44);
  lv_obj_align(s_later, LV_ALIGN_TOP_MID, 78, 300);
  on_click(s_later, [] { close_overlay(update_overlay); });
}

static const char* step_name(updates::Stage stage) {
  switch (stage) {
  case updates::Stage::Checking:
    return "Checking the files";
  case updates::Stage::Saving:
    return "Saving your cat";
  case updates::Stage::Firmware:
    return "Installing";
  case updates::Stage::Assets:
    return "Putting the new art in place";
  case updates::Stage::Done:
    return "Restarting";
  default:
    return "";
  }
}

static void refresh() {
  updates::Progress progress = updates::progress();
  const hal::UpdateManifest* manifest = updates::offered();
  bool asking = progress.stage == updates::Stage::Offered, failed = progress.stage == updates::Stage::Failed;
  show(s_install, asking || failed);
  show(s_later, asking || failed);
  show(s_bar, !asking && !failed);
  if (asking) {
    set_text(s_heading, "Update ready");
    set_text(s_details, "Version %s is on the memory card.\nIt takes about a minute; your cat is saved first.",
             manifest ? manifest->version.c_str() : "");
  } else if (failed) {
    set_text(s_heading, "Update stopped");
    set_text(s_details, "Nothing was changed: %s.", progress.problem.c_str());
    set_text(button_label(s_install), "Try again");
  } else {
    set_text(s_heading, "Updating");
    set_text(s_details, "%s...\nKeep the device plugged in or charged.", step_name(progress.stage));
    lv_bar_set_value(s_bar, progress.percent, LV_ANIM_OFF);
  }
}

const Overlay update_overlay = {
    .name = "Update",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
