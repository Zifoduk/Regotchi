// Guide (opened from Settings): how everything works, one short topic at a time.
//   - the list of topics, and a last row that plays the tutorial again
//   - a topic: a few short lines, "Show me" to go to the page it is about, and Back to the list
// To add a topic, add an entry to topics(). Numbers come from balance.hpp or the game, so they stay true.
// format() stops at 255 characters: join two for a longer text.
#include <string>
#include <vector>

#include "ui/page.hpp"

namespace ui {

namespace balance = pet::balance;

static const int kRowHeight = 50;
static const int kRowGap = 8;
static const int kLineHeight = 24; // about a line of a topic's text, to count those hidden below

struct Topic {
  const char* name;
  const char* icon; // a sprite, or (in an LVGL font) a symbol
  bool symbol;
  lv_color_t color;
  std::string (*text)(); // one line per point
  void (*show_me)();
};

static const std::vector<Topic>& topics() {
  static const std::vector<Topic> kTopics = {
      {"Getting around", LV_SYMBOL_HOME, true, colors::pink,
       [] {
         return std::string("Swipe left or right to change page. The dots at the bottom show where you are\n"
                            "On Home, swipe up for the Shop and pull down for the Cat page\n"
                            "On Weigh-in, swipe up for your weight plan\n") +
                format("After %d seconds alone I go back to Home", balance::kScreenHomeAfterSec);
       },
       [] { go_home(); }},
      {"Your cat", "icon_heart", false, colors::accent,
       [] {
         return std::string("Its health, water, energy and mood follow your own habits\n"
                            "Pull down on Home to see how it feels and what would help\n"
                            "Stroke it or shake me to play. That builds your bond\n"
                            "It eats one meal a day by itself. Keep kibble in the pantry");
       },
       [] { go_to(cat_status_page); }},
      {"Water and vitamins", "icon_glass", false, colors::water,
       [] {
         return format("Tap the glass on Home for each glass you drink. Your goal is %d a day\n"
                       "Tap the pill when you take your vitamins\n"
                       "Tapped by mistake? Press Undo in the pop-up\n"
                       "Change your goal and vitamin time in Settings",
                       game().state.water_goal);
       },
       [] { go_home(); }},
      {"Activity", "icon_dumbbell", false, colors::activity,
       [] {
         return format("Pick what you are doing, press Start, and Finish when you are done\n"
                       "Your goal is %d minutes a day\n"
                       "The cat explores while you move, and brings back treasure if you keep going for %d minutes",
                       game().state.activity_goal, game().state.settings.focus_minutes);
       },
       [] { go_to(activity_page); }},
      {"Tasks", "icon_check", false, colors::tasks,
       [] {
         return std::string("Tap New task, then hold the button and say it: \"Call mum tomorrow at five\"\n"
                            "Or tap Type to write it\n"
                            "Tap a task to tick it off, and again to undo\n"
                            "I remind you when a task with a time is due");
       },
       [] { go_to(tasks_page); }},
      {"Focus", LV_SYMBOL_EYE_OPEN, true, colors::alert,
       [] {
         const pet::Pomodoro& session = game().state.pomodoro;
         return format("Work in rounds of %d minutes, with breaks between them\n"
                       "Red means busy and green means break, for the people around you too\n"
                       "Pick tasks to work on, and tick them off as you go\n"
                       "To skip or stop, hold the button",
                       session.focus_minutes);
       },
       [] { go_to(pomodoro_page); }},
      {"Weight", "icon_scale", false, colors::pink,
       [] {
         return format("Set your weight with - and +, then tap Log weight\n"
                       "Weigh in at least every %d days, or the cat's stats drop\n"
                       "Swipe up to see your plan and how you are doing\n"
                       "Set your goal and your pace in Settings",
                       balance::kWeighInIntervalDays);
       },
       [] { go_to(weigh_in_page); }},
      {"Goals and streaks", "icon_flame_2", false, colors::gold,
       [] {
         return format("The four rings on Home are your goals. For the tasks one, add at least one task\n"
                       "Meet %d of the 4 in a day and your streak grows. Meet all 4 for a Perfect Day\n",
                       balance::kGoalsForStreakDay) +
                format("Every %d days of streak earn a freeze, which saves it if you miss a day\n"
                       "Days end at %02d:00, so late nights count",
                       balance::kFreezeEveryDays, balance::kDayStartHour);
       },
       [] { open_overlay(progress_overlay); }},
      {"Quests and the boss", "boss_blob", false, colors::alert,
       [] {
         return std::string("Each day brings three quests. The gold one is the hardest and pays a star\n"
                            "Everything you log hits the boss of the week. Beat it by Sunday for a prize\n"
                            "Tap the line under the clock on Home to see your quests, level and trophies\n"
                            "A present by the cat? Tap it to open it");
       },
       [] { open_overlay(progress_overlay); }},
      {"Shop", "icon_coin", false, colors::gold,
       [] {
         return std::string("Spend coins and stars on food, clothes and things for the room\n"
                            "Tap a price to buy, then Place or Wear to use it\n"
                            "Locked things say what they need, such as Lv 12\n"
                            "Stars are rare. They come from big moments, like a Perfect Day");
       },
       [] { go_to(shop_page); }},
      {"Alarm and silence", "icon_alarm", false, colors::accent,
       [] {
         return format("Set the time and the days on the Alarm page\n"
                       "When it rings, stroke the cat to stop it, or tap Snooze for %d more minutes\n"
                       "From %s to %s I stay silent, except for the alarm. A small moon shows at the top",
                       balance::kSnoozeMinutes, clock_text(balance::kQuietStartMin).c_str(),
                       clock_text(balance::kQuietEndMin).c_str());
       },
       [] { go_to(alarm_page); }},
      {"Days off", LV_SYMBOL_PAUSE, true, colors::water,
       [] {
         return format("Going on holiday, or feeling ill? Turn on Away mode in Settings\n"
                       "Food, quests and streaks wait until you are back\n"
                       "You have %d away days a year",
                       balance::kAwayDaysPerYear);
       },
       [] { go_to(settings_page); }},
  };
  return kTopics;
}

// ============================================================ Widgets
static lv_obj_t* s_list_view; // the topics
static lv_obj_t* s_list;
static ScrollHints s_list_hints;
static lv_obj_t* s_topic_view; // one topic
static lv_obj_t* s_heading;
static lv_obj_t* s_text_box; // scrolls
static lv_obj_t* s_text;
static ScrollHints s_text_hints;

// ============================================================ Page state
static int s_topic = -1; // the topic showing, -1 = the list

static void open_topic(int index) {
  s_topic = index;
  const Topic& topic = topics()[index];
  set_text(s_heading, "%s", topic.name);
  set_text_color(s_heading, topic.color);
  std::string points = LV_SYMBOL_BULLET " " + topic.text();
  for (size_t at = points.find('\n'); at != std::string::npos; at = points.find('\n', at + 1))
    points.insert(at + 1, "\n" LV_SYMBOL_BULLET " "), at++; // an empty line between the points
  lv_label_set_text(s_text, points.c_str());                // set_text() stops at 255 characters
  lv_obj_scroll_to_y(s_text_box, 0, LV_ANIM_OFF);
}

static lv_obj_t* scroll_box(lv_obj_t* parent, int width, int y, int height) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, width, height);
  lv_obj_align(box, LV_ALIGN_TOP_MID, 0, y);
  lv_obj_set_scroll_dir(box, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(box, LV_SCROLLBAR_MODE_OFF);
  return box;
}

// A row of the list: an icon, then the name from the same place on every row.
static lv_obj_t* add_row(const char* name, const char* icon, bool symbol, lv_color_t color) {
  lv_obj_t* row = button(s_list, name, color, 310, kRowHeight);
  lv_obj_align(button_label(row), LV_ALIGN_LEFT_MID, 62, 0);
  lv_obj_t* picture = symbol ? label(row, &lv_font_montserrat_20, color, icon) : sprite(row, icon, 1);
  lv_obj_remove_flag(picture, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(picture, LV_ALIGN_CENTER, -119, 0);
  return row;
}

static void create(lv_obj_t* layer) {
  s_list_view = container(layer);
  lv_obj_t* title = label(s_list_view, &lv_font_montserrat_28, colors::gold, "Guide");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 42);
  s_list = scroll_box(s_list_view, 330, 92, 264);
  lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(s_list, kRowGap, 0);
  for (int i = 0; i < (int)topics().size(); i++) {
    const Topic& topic = topics()[i];
    on_click(add_row(topic.name, topic.icon, topic.symbol, topic.color), [i] { open_topic(i); });
  }
  on_click(add_row("Play the tutorial again", LV_SYMBOL_PLAY, true, colors::vitamins), [] {
    game().restart_tutorial(); // the hints come back too
    open_overlay(tutorial_overlay);
  });
  s_list_hints = scroll_hints(s_list, colors::gold, kRowHeight + kRowGap);
  lv_obj_t* close = button(s_list_view, "Close", colors::accent, 130, 44);
  lv_obj_align(close, LV_ALIGN_TOP_MID, 0, 386);
  on_click(close, [] { close_overlay(guide_overlay); });

  s_topic_view = container(layer);
  s_heading = label(s_topic_view, &lv_font_montserrat_28, colors::text);
  lv_obj_align(s_heading, LV_ALIGN_TOP_MID, 0, 58);
  s_text_box = scroll_box(s_topic_view, 350, 102, 240);
  s_text = label(s_text_box, &lv_font_montserrat_16, colors::text);
  lv_label_set_long_mode(s_text, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(s_text, lv_pct(100));
  lv_obj_set_style_text_align(s_text, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_set_style_text_line_space(s_text, 4, 0);
  s_text_hints = scroll_hints(s_text_box, colors::gold, kLineHeight);
  lv_obj_t* back = button(s_topic_view, "Back", colors::accent, 100, 44);
  lv_obj_align(back, LV_ALIGN_TOP_MID, -71, 376);
  on_click(back, [] { s_topic = -1; });
  lv_obj_t* show_me = button(s_topic_view, "Show me", colors::gold, 130, 44);
  button_fill(show_me, colors::gold, colors::ink);
  lv_obj_align(show_me, LV_ALIGN_TOP_MID, 56, 376);
  on_click(show_me, [] {
    if (s_topic < 0) return;
    void (*show_page)() = topics()[s_topic].show_me;
    close_overlay(guide_overlay);
    show_page();
  });
}

static void refresh() {
  show(s_list_view, s_topic < 0);
  show(s_topic_view, s_topic >= 0);
  const ScrollHints& hints = s_topic < 0 ? s_list_hints : s_text_hints;
  refresh_scroll_hints(hints);
  lv_obj_align_to(hints.more, hints.list, LV_ALIGN_OUT_BOTTOM_MID, 0, 2); // below the rows or the text
}

static void on_open() {
  s_topic = -1;
  lv_obj_scroll_to_y(s_list, 0, LV_ANIM_OFF);
}

const Overlay guide_overlay = {
    .name = "Guide",
    .create = create,
    .refresh = refresh,
    .on_open = on_open,
};

} // namespace ui
