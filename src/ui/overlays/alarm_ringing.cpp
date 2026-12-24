// Alarm ringing: covers everything while the alarm rings.
// Stroke the sleeping cat to wake up (and dismiss the alarm), or tap Snooze.
// It opens and closes by itself, following game().state.alarm.ringing.
#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets
static lv_obj_t* s_time;
static lv_obj_t* s_cat;

static void create(lv_obj_t* layer) {
  s_time = label(layer, &lv_font_montserrat_48, colors::text);
  lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 44);
  lv_obj_t* disc = backdrop(layer, 280);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 30);

  s_cat = sprite(layer, "cat_sleep_s0", kSpriteScale);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, 10);
  lv_obj_add_flag(s_cat, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(s_cat, LV_OBJ_FLAG_SCROLL_CHAIN); // keep the stroke on the cat
  on_stroke(s_cat, 200, [] {
    if (!game().state.alarm.ringing) return;
    game().alarm_dismiss(now());
    game().pet(now());
    toast("Good morning!");
  });

  lv_obj_t* icon = sprite(layer, "icon_alarm", 2);
  lv_obj_align(icon, LV_ALIGN_CENTER, 110, -90);
  lv_obj_t* hint = label(layer, &lv_font_montserrat_16, colors::pink, "Stroke the cat to wake up");
  lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 104);
  lv_obj_t* snooze = button(layer, "Snooze", colors::accent, 140, 46);
  lv_obj_align(snooze, LV_ALIGN_BOTTOM_MID, 0, -40);
  on_click(snooze, [] {
    game().alarm_snooze(now());
    toast(format("Snoozing for %d minutes", pet::balance::kSnoozeMinutes));
  });
}

static void refresh() {
  set_text(s_time, "%s", clock_text(pet::minute_of_day(now())).c_str());
  set_sprite(s_cat, cat_sprite("sleep", game().state.shown_stage));
  dress_cat(s_cat, game());
}

static bool alarm_is_ringing() {
  return game().state.alarm.ringing;
}

const Overlay alarm_ringing_overlay = {
    .name = "Alarm ringing",
    .create = create,
    .refresh = refresh,
    .show_when = alarm_is_ringing,
};

} // namespace ui
