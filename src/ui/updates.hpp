// Updates from the memory card (Documentation/Storage_and_speed_plan.md, section 6). The package and its checks are
// hal/update_package.hpp; this applies one, on the storage task, and tidies up after the restart. The Update overlay
// (overlays/update.cpp) asks first and shows the progress. An update gets onto the card with a card reader, or is
// downloaded over Wi-Fi (download(), hal/update_download.hpp), and is applied the same way.
#pragma once
#include <string>
#include <vector>

#include "hal/release_notes.hpp"
#include "hal/update_package.hpp"

namespace ui::updates {

// At start-up, before the UI is built: finishes the last update (after a firmware that passed its trial: UPDATE/
// emptied, the old asset pack removed) or undoes it (after a roll-back: the old asset pack back, the manifest
// renamed MANIFEST.BAD), then looks for an update to offer.
void init();

// The update waiting on the card, or nullptr.
const hal::UpdateManifest* offered();

// Whether now is a good time to ask: no alarm ringing, no focus session or activity running, and the battery at
// kUpdateMinBattery or more (or on USB power).
bool good_time();

enum class Stage { Offered, Checking, Saving, Firmware, Assets, Done, Failed };
struct Progress {
  Stage stage = Stage::Offered;
  int percent = 0;     // of this stage
  std::string problem; // when Failed
};
Progress progress();

// Applies the offered update on the storage task (not while a download is under way: it may be replacing the files).
// When it is Done the app saves the game and restarts.
void apply();
// The app asks this each loop: the update is written, so save and restart (app.cpp does both, in that order).
bool restart_wanted();

// Fetches the update from a server (url: the folder holding its MANIFEST.TXT, FIRMWARE.BIN and ASSETS.PAK, as
// tools/serve_update.py serves them) into the card's UPDATE/ folder, on the network task. Once it is there it is
// offered like one found at start-up (take_downloaded()). Does nothing while a download or an update is under way.
void download(const std::string& url);
// What the download is doing, or how the last one ended, for the console ("downloading 40%").
std::string download_status();
// The UI asks this each update: true once when a download has put an update on the card. offered() returns it from
// then on.
bool take_downloaded();

// The update server: the address the device checks by itself, kept on the card (PET/SERVER.TXT), "" for none. It
// checks kUpdateFirstCheckMinutes after start-up, then every kUpdateCheckEveryHours, while on Wi-Fi at a good_time(),
// and downloads what it finds; the update is then offered.
void set_server(const std::string& url);
const std::string& server();
// Checks the server now (Settings' "Check now").
void check_now();
// Each second, from the UI's update: starts a check when one is due.
void tick();
// One line for Settings: checking, downloading, ready, up to date, or what went wrong.
std::string status_text();

// What the update to this firmware changed: every release since the version whose changes were last seen, newest
// first. Empty when nothing is new, without a card, or when this firmware isn't a release. The What's new overlay
// shows it.
const std::vector<hal::Release>& new_releases();
void new_releases_seen(); // not shown again (kept on the card, PET/SEEN.TXT)

} // namespace ui::updates
