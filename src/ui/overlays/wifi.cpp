// Wi-Fi (opened from Settings): choose a network for the device to join. Once connected, it sets
// its clock from the internet, and it reconnects to remembered networks by itself after a restart.
//   1. List: the networks nearby (and remembered ones out of range). Tap one to join it.
//   2. Password: type it on the keyboard and press OK. A remembered network can be forgotten here.
// The device does the connecting and remembering (hal::Platform's wifi_... functions).
#include <algorithm>
#include <vector>

#include "ui/page.hpp"

namespace ui {

constexpr int kMaxRows = 12;

// One line of the list.
struct WifiRow {
  std::string ssid;
  int bars = 0; // 0: not in range
  bool secured = true;
  bool remembered = false;
};

// ============================================================ Widgets
static lv_obj_t* s_list_view;
static lv_obj_t* s_status;
static lv_obj_t* s_empty; // "Looking for networks..." / "No networks found"
static lv_obj_t* s_rows[kMaxRows];
static lv_obj_t* s_row_names[kMaxRows];
static lv_obj_t* s_row_notes[kMaxRows];   // "Connected" / "Saved" / "Open"
static lv_obj_t* s_row_signals[kMaxRows]; // the Wi-Fi symbol, coloured by strength
static lv_obj_t* s_password_view;
static lv_obj_t* s_network_name;
static lv_obj_t* s_password;
static lv_obj_t* s_forget_button;

// ============================================================ Overlay state
static std::vector<WifiRow> s_shown; // what the rows show, so a tap knows which network it was
static WifiRow s_chosen;             // the network on the password view

static void show_list(bool list) {
  show(s_list_view, list);
  show(s_password_view, !list);
}

// The networks nearby, strongest first, then the remembered ones that are out of range.
static std::vector<WifiRow> rows() {
  std::vector<std::string> remembered = hw().wifi_remembered();
  auto is_remembered = [&](const std::string& ssid) {
    return std::find(remembered.begin(), remembered.end(), ssid) != remembered.end();
  };
  std::vector<WifiRow> result;
  for (const hal::WifiNetwork& network : hw().wifi_networks())
    result.push_back({network.ssid, network.bars, network.secured, is_remembered(network.ssid)});
  for (const std::string& ssid : remembered) {
    bool listed = std::any_of(result.begin(), result.end(), [&](const WifiRow& row) { return row.ssid == ssid; });
    if (!listed) result.push_back({ssid, 0, true, true});
  }
  if ((int)result.size() > kMaxRows) result.resize(kMaxRows);
  return result;
}

static void choose(int index) {
  if (index >= (int)s_shown.size()) return;
  s_chosen = s_shown[index];
  if (!s_chosen.secured && !s_chosen.remembered) { // an open network: nothing to type
    hw().wifi_join(s_chosen.ssid, "");
    toast("Connecting to " + s_chosen.ssid);
    return;
  }
  set_text(s_network_name, "%s", s_chosen.ssid.c_str());
  lv_textarea_set_text(s_password, "");
  lv_textarea_set_placeholder_text(s_password, s_chosen.remembered ? "Saved password" : "Password");
  show(s_forget_button, s_chosen.remembered);
  show_list(false);
}

// The keyboard's OK key. Left empty, a remembered network keeps its saved password.
static void join() {
  std::string password = lv_textarea_get_text(s_password);
  if (password.empty() && s_chosen.remembered) {
    hal::WifiStatus status = hw().wifi_status();
    if (!(status.connected && status.ssid == s_chosen.ssid)) hw().wifi_connect(s_chosen.ssid);
  } else if (!hal::wifi_password_ok(password)) {
    toast("Wi-Fi passwords are 8 to 63 characters");
    return;
  } else {
    hw().wifi_join(s_chosen.ssid, password);
  }
  toast("Connecting to " + s_chosen.ssid);
  show_list(true);
}

static void forget() {
  hw().wifi_forget(s_chosen.ssid);
  toast("Forgot " + s_chosen.ssid);
  show_list(true);
}

static void create_row(lv_obj_t* list, int index) {
  lv_obj_t* row = lv_obj_create(list);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, 320, 46);
  lv_obj_set_style_bg_color(row, colors::panel, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(row, 14, 0);
  lv_obj_set_style_pad_hor(row, 14, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
  on_click(row, [index] { choose(index); });

  s_row_names[index] = label(row, &lv_font_montserrat_16, colors::text);
  lv_label_set_long_mode(s_row_names[index], LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(s_row_names[index], 170);
  lv_obj_set_style_text_align(s_row_names[index], LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(s_row_names[index], LV_ALIGN_LEFT_MID, 0, 0);
  s_row_notes[index] = label(row, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_row_notes[index], LV_ALIGN_RIGHT_MID, -30, 0);
  s_row_signals[index] = label(row, &lv_font_montserrat_16, colors::text, LV_SYMBOL_WIFI);
  lv_obj_align(s_row_signals[index], LV_ALIGN_RIGHT_MID, 0, 0);
  s_rows[index] = row;
}

static void create_list_view(lv_obj_t* layer) {
  s_list_view = container(layer);
  page_title(s_list_view, "Wi-Fi");
  s_status = label(s_list_view, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 74);

  lv_obj_t* list = lv_obj_create(s_list_view);
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, 330, 250);
  lv_obj_align(list, LV_ALIGN_CENTER, 0, 8);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  for (int i = 0; i < kMaxRows; i++) create_row(list, i);
  s_empty = label(s_list_view, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t* scan = button(s_list_view, LV_SYMBOL_REFRESH, colors::accent, 52, 52);
  lv_obj_align(scan, LV_ALIGN_BOTTOM_MID, -34, -46);
  on_click(scan, [] { hw().wifi_scan(); });
  lv_obj_t* close = button(s_list_view, LV_SYMBOL_CLOSE, colors::dim, 52, 52);
  lv_obj_align(close, LV_ALIGN_BOTTOM_MID, 34, -46);
  on_click(close, [] { close_overlay(wifi_overlay); });
}

static void create_password_view(lv_obj_t* layer) {
  s_password_view = container(layer);
  s_network_name = label(s_password_view, &lv_font_montserrat_16, colors::pink);
  lv_label_set_long_mode(s_network_name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(s_network_name, 200);
  lv_obj_set_style_text_align(s_network_name, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s_network_name, LV_ALIGN_TOP_MID, 0, 40);

  s_password = lv_textarea_create(s_password_view);
  lv_obj_set_size(s_password, 250, 44);
  lv_obj_align(s_password, LV_ALIGN_TOP_MID, -24, 70);
  lv_textarea_set_one_line(s_password, true);
  lv_textarea_set_password_mode(s_password, true);
  lv_textarea_set_max_length(s_password, 63);
  lv_obj_set_style_bg_color(s_password, colors::panel, 0);
  lv_obj_set_style_border_color(s_password, colors::accent, 0);
  lv_obj_set_style_text_color(s_password, colors::text, 0);

  // Show or hide the password while typing.
  lv_obj_t* eye = button(s_password_view, LV_SYMBOL_EYE_OPEN, colors::accent, 44, 40);
  lv_obj_align(eye, LV_ALIGN_TOP_MID, 128, 72);
  on_click(eye, [] { lv_textarea_set_password_mode(s_password, !lv_textarea_get_password_mode(s_password)); });

  // As wide as the round screen allows at this height, so the keys are as big as they can be.
  lv_obj_t* keyboard = lv_keyboard_create(s_password_view);
  lv_obj_set_size(keyboard, 410, 196);
  lv_obj_align(keyboard, LV_ALIGN_CENTER, 0, 8);
  lv_obj_set_style_bg_color(keyboard, colors::background, 0);
  lv_keyboard_set_textarea(keyboard, s_password);
  on_lv_event(s_password, LV_EVENT_READY, join);                   // the OK and Enter keys
  on_lv_event(keyboard, LV_EVENT_CANCEL, [] { show_list(true); }); // the keyboard key

  lv_obj_t* back = button(s_password_view, LV_SYMBOL_LEFT, colors::dim, 52, 52);
  lv_obj_align(back, LV_ALIGN_BOTTOM_MID, -80, -40);
  on_click(back, [] { show_list(true); });
  s_forget_button = button(s_password_view, "Hold to forget", colors::alert, 150, 44);
  lv_obj_align(s_forget_button, LV_ALIGN_BOTTOM_MID, 40, -44);
  on_hold(s_forget_button, "Hold to forget this network", forget);
}

static void create(lv_obj_t* layer) {
  create_list_view(layer);
  create_password_view(layer);
}

static void refresh_status() {
  hal::WifiStatus status = hw().wifi_status();
  if (status.connected) {
    set_text(s_status, "Connected to %s", status.ssid.c_str());
    set_text_color(s_status, colors::vitamins);
  } else if (status.connecting) {
    set_text(s_status, "Connecting to %s...", status.ssid.c_str());
    set_text_color(s_status, colors::gold);
  } else {
    set_text(s_status, "Not connected");
    set_text_color(s_status, colors::dim);
  }
}

static void refresh() {
  refresh_status();
  hal::WifiStatus status = hw().wifi_status();
  s_shown = rows();
  for (int i = 0; i < kMaxRows; i++) {
    bool used = i < (int)s_shown.size();
    show(s_rows[i], used);
    if (!used) continue;
    const WifiRow& row = s_shown[i];
    bool connected = status.connected && status.ssid == row.ssid;
    set_text(s_row_names[i], "%s", row.ssid.c_str());
    set_text_color(s_row_names[i], row.bars > 0 ? colors::text : colors::dim);
    if (connected) {
      set_text(s_row_notes[i], "Connected");
      set_text_color(s_row_notes[i], colors::vitamins);
    } else {
      set_text(s_row_notes[i], "%s", row.remembered ? "Saved" : (row.secured ? "" : "Open"));
      set_text_color(s_row_notes[i], colors::dim);
    }
    show(s_row_signals[i], row.bars > 0);
    set_text_color(s_row_signals[i], row.bars >= 3 ? colors::text : (row.bars == 2 ? colors::gold : colors::alert));
  }
  show(s_empty, s_shown.empty());
  set_text(s_empty, hw().wifi_scanning() ? "Looking for networks..." : "No networks found");
}

// Look for networks every time it opens.
static void on_open() {
  hw().wifi_scan();
  show_list(true);
}

static void on_close() {
  lv_textarea_set_text(s_password, "");
} // don't leave a password lying about

const Overlay wifi_overlay = {
    .name = "Wi-Fi",
    .create = create,
    .refresh = refresh,
    .on_open = on_open,
    .on_close = on_close,
};

} // namespace ui
