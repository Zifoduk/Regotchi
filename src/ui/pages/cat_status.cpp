// Cat (pull down from Home, or tap Home's pull-tab or the icon by the cat): how the cat feels and why.
// An arrow at the bottom points back down to Home (swipe up).
//
// At the top, its mood and what caused it (or a warning while a weigh-in is overdue, which cuts every stat).
// Under it, its four stats as bars, health first. Each says what is behind it, the good with a tick and the bad
// with a warning, and on the line below what would raise it: "Every dose for 4 days to get well". At the bottom the
// pantry: the meals left (red when few or none); a tap opens the Shop's pantry.
// The game works out every number (Game::cat_report); this page only puts it into words.
#include <algorithm>
#include <cmath>

#include "ui/page.hpp"

namespace ui {

namespace balance = pet::balance;

static const int kMoodY = 74;    // the mood, under the title
static const int kReasonY = 100; // what caused it
static const int kRowTop = 128;  // the first stat row's top
static const int kRowStep = 66;  // from one stat row to the next
static const int kTextWidth = 340;
static const int kPantryY = 390;    // the pantry button, under the last row
static const int kBackArrowY = 426; // under it: swipe up for Home

enum StatRow { kHealthRow, kHydrationRow, kEnergyRow, kMoodRow, kStatRows };

// ============================================================ Widgets
struct RowWidgets {
  lv_obj_t* value; // the stat, 0..100
  lv_obj_t* bar;
  lv_obj_t* cause; // what is behind it, good or bad
  lv_obj_t* fix;   // what would raise it
};
static RowWidgets s_rows[kStatRows];
static lv_obj_t* s_mood;
static lv_obj_t* s_reason;
static lv_obj_t* s_pantry; // "Pantry: 6 meals", opens the Shop's pantry

// ============================================================ Words
// What one stat row says.
struct RowText {
  std::string cause, fix;
  bool good = false;
};

static const char* plural(int n) {
  return n == 1 ? "" : "s";
}

static RowText health_text(const pet::CatReport& report) {
  if (report.missed_doses == 0) return {"No vitamins missed this week", "Keep taking them on time", true};
  RowText text;
  int past_days = report.missed_days - (report.late_today > 0 ? 1 : 0); // days already gone with a dose missed
  if (past_days == 0)
    text.cause = format("Today's vitamin%s late", report.late_today == 1 ? " is" : "s are");
  else if (report.missed_doses == report.missed_days)
    text.cause = format("Missed vitamins on %d day%s this week", report.missed_days, plural(report.missed_days));
  else
    text.cause = format("Missed %d doses on %d day%s this week", report.missed_doses, report.missed_days,
                        plural(report.missed_days));
  // The day counts start today, so a late dose today is part of them.
  const char* start = report.late_today > 0 ? "Take today's now -" : "Every dose for";
  if (report.days_to_well > 0)
    text.fix = format("%s %d day%s to get well", start, report.days_to_well, plural(report.days_to_well));
  else if (report.days_to_full > 0)
    text.fix = format("%s %d day%s to full health", start, report.days_to_full, plural(report.days_to_full));
  else
    text.fix = "Take today's dose now for full health";
  return text;
}

static RowText hydration_text(const pet::CatReport& report) {
  if (report.glasses >= report.water_goal)
    return {format("Goal met: %d of %d glasses", report.glasses, report.water_goal), "Well done", true};
  if (report.glasses_behind == 0)
    return {format("%d of %d glasses - on schedule", report.glasses, report.water_goal), "Keep sipping through the day",
            true};
  return {format("%d of %d glasses - %d behind", report.glasses, report.water_goal, report.glasses_behind),
          format("Drink %d glass%s now to catch up", report.glasses_behind, report.glasses_behind == 1 ? "" : "es")};
}

static RowText energy_text(const pet::CatReport& report) {
  std::string moved = format("%d of %d min today", report.active_minutes, report.activity_goal);
  if (report.yesterday_minutes > 0) moved += format(" + %d yesterday", report.yesterday_minutes);
  if (report.minutes_to_full == 0) return {moved, "Full of energy", true};
  return {moved, format("Move %d more min for full energy", report.minutes_to_full)};
}

static RowText mood_text(const pet::CatReport& report) {
  int tasks_left = report.tasks - report.tasks_done;
  int pets_left = std::max(0, report.pets_wanted - report.pets);
  std::string tasks = report.tasks == 0 ? std::string("No tasks today")
                                        : format("%d of %d tasks done", report.tasks_done, report.tasks);
  RowText text = {format("%s - petted %d time%s", tasks.c_str(), report.pets, plural(report.pets)), "", false};
  if (report.hungry) {
    text.cause = format("Hungry: -%d - %s", balance::kHungryMoodPenalty, tasks.c_str());
    text.fix = "Buy kibble in the Shop's pantry";
  } else if (tasks_left > 0 && pets_left > 0)
    text.fix = format("Finish %d task%s and pet me %d more", tasks_left, plural(tasks_left), pets_left);
  else if (tasks_left > 0)
    text.fix = format("Finish %d more task%s", tasks_left, plural(tasks_left));
  else if (pets_left > 0)
    text.fix = format("Pet me %d more time%s", pets_left, plural(pets_left));
  else {
    text.fix = "Keep it up";
    text.good = true;
  }
  return text;
}

// The mood's name, and what caused it.
static std::string mood_headline(pet::Mood mood) {
  switch (mood) {
  case pet::Mood::Happy:
    return "Happy";
  case pet::Mood::Active:
    return "Out moving with you";
  case pet::Mood::Sleep:
    return "Asleep";
  case pet::Mood::Sad:
    return "Feeling sad";
  case pet::Mood::Sick:
    return "Feeling sick";
  case pet::Mood::Thirsty:
    return "Thirsty";
  case pet::Mood::Heavy:
    return "Feeling heavy";
  case pet::Mood::Unwell:
    return "Feeling unwell";
  case pet::Mood::Restless:
    return "Restless";
  case pet::Mood::Hungry:
    return "Hungry";
  default:
    return "Doing fine";
  }
}

static std::string mood_reason(const pet::CatReport& report) {
  switch (report.mood) {
  case pet::Mood::Happy:
    return report.tasks_cleared ? "Every task done today" : "Everything is going well";
  case pet::Mood::Active:
    return "An activity is running";
  case pet::Mood::Sleep:
    return "See you in the morning";
  case pet::Mood::Sad:
    return "Some stats are low - see below";
  case pet::Mood::Sick:
    return format("Health is under %d", balance::kSickHealth);
  case pet::Mood::Thirsty:
    return "The water reminder was missed";
  case pet::Mood::Heavy:
    return "The weigh-in reminder was missed";
  case pet::Mood::Unwell:
    return "The vitamin reminder was missed";
  case pet::Mood::Restless:
    return "The activity reminder was missed";
  case pet::Mood::Hungry:
    return "The pantry was empty at mealtime";
  default:
    return "A little more and it will be happy";
  }
}

// The colour of a stat's number: red when low, green when high.
static lv_color_t stat_color(int value) {
  if (value < balance::kSadAverage) return colors::alert;
  if (value >= balance::kHappyAverage) return colors::vitamins;
  return colors::text;
}

static void show_row(const RowWidgets& row, int value, const RowText& text) {
  set_text(row.value, "%d", value);
  set_text_color(row.value, stat_color(value));
  lv_bar_set_value(row.bar, value, LV_ANIM_OFF);
  set_text(row.cause, "%s %s", text.good ? LV_SYMBOL_OK : LV_SYMBOL_WARNING, text.cause.c_str());
  set_text_color(row.cause, text.good ? colors::vitamins : colors::text);
  set_text(row.fix, "%s", text.fix.c_str());
  set_text_color(row.fix, text.good ? colors::dim : colors::gold);
}

// A label for one line of a row, cut short with "..." if it doesn't fit.
static lv_obj_t* row_line(lv_obj_t* tile, int y) {
  lv_obj_t* line = label(tile, &lv_font_montserrat_14, colors::text);
  lv_label_set_long_mode(line, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(line, kTextWidth);
  lv_obj_set_style_text_align(line, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(line, LV_ALIGN_TOP_MID, 0, y);
  return line;
}

// ============================================================ Build (once)
static void create(lv_obj_t* tile) {
  page_title(tile, "Cat");
  s_mood = label(tile, &lv_font_montserrat_20, colors::text);
  lv_obj_align(s_mood, LV_ALIGN_TOP_MID, 0, kMoodY);
  s_reason = row_line(tile, kReasonY);

  static const char* const kNames[kStatRows] = {"Health", "Hydration", "Energy", "Mood"};
  const lv_color_t row_colors[kStatRows] = {colors::vitamins, colors::water, colors::activity, colors::tasks};
  for (int i = 0; i < kStatRows; i++) {
    int y = kRowTop + i * kRowStep;
    lv_obj_t* name = label(tile, &lv_font_montserrat_16, row_colors[i], kNames[i]);
    lv_obj_align(name, LV_ALIGN_TOP_RIGHT, -322, y); // right-aligned against the bar
    RowWidgets& row = s_rows[i];
    row.bar = bar(tile, 180, i == kHealthRow ? 14 : 10, row_colors[i]);
    lv_obj_align(row.bar, LV_ALIGN_TOP_MID, 10, y + (i == kHealthRow ? 2 : 4));
    row.value = label(tile, &lv_font_montserrat_16, colors::text);
    lv_obj_align(row.value, LV_ALIGN_TOP_LEFT, 336, y);
    row.cause = row_line(tile, y + 22);
    row.fix = row_line(tile, y + 40);
  }
  s_pantry = button(tile, "", colors::activity, 220, 32);
  lv_obj_align(s_pantry, LV_ALIGN_TOP_MID, 0, kPantryY);
  on_click(s_pantry, [] { shop_show_pantry(); });
  lv_obj_t* back = label(tile, &lv_font_montserrat_14, colors::dim, LV_SYMBOL_UP);
  lv_obj_align(back, LV_ALIGN_TOP_MID, 0, kBackArrowY);
}

// ============================================================ Refresh (often)
static void refresh() {
  pet::CatReport report = game().cat_report(now());
  set_text(s_mood, "%s", mood_headline(report.mood).c_str());
  set_text_color(s_mood, stat_color(report.stats.average()));
  if (report.weigh_in_overdue) {
    int cut = (int)std::lround(100.f * (1.f - balance::kOverduePenalty));
    set_text(s_reason, "Weigh in - every stat is down %d%%", cut);
    set_text_color(s_reason, colors::alert);
  } else {
    set_text(s_reason, "%s", mood_reason(report).c_str());
    set_text_color(s_reason, colors::dim);
  }

  show_row(s_rows[kHealthRow], report.stats.health, health_text(report));
  show_row(s_rows[kHydrationRow], report.stats.hydration, hydration_text(report));
  show_row(s_rows[kEnergyRow], report.stats.energy, energy_text(report));
  show_row(s_rows[kMoodRow], report.stats.mood, mood_text(report));

  if (report.hungry)
    set_text(button_label(s_pantry), "Pantry empty - feed me");
  else
    set_text(button_label(s_pantry), "Pantry: %d meal%s", report.meals_left, plural(report.meals_left));
  set_border_color(s_pantry,
                   report.hungry || report.meals_left <= balance::kPantryLowMeals ? colors::alert : colors::activity);
}

// ============================================================ The page
const Page cat_status_page = {
    .name = "Cat",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
