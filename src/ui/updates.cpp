#include "updates.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <mutex>
#include <vector>

#include "game/balance.hpp"
#include "game/game.hpp"
#include "hal/asset_pack.hpp"
#include "hal/update_download.hpp"
#include "page.hpp"
#include "save_store.hpp"

namespace ui::updates {

namespace {

constexpr const char* kOldPack = "ASSETS.OLD";
constexpr const char* kLog = "PET/UPDATES.TXT";
constexpr const char* kBeforeUpdate = "PET/SNAP/UPDATE.TXT";
constexpr const char* kServerPath = "PET/SERVER.TXT"; // the update server's address (set_server())
constexpr const char* kSeenPath = "PET/SEEN.TXT";     // the release whose changes were last seen (new_releases())
constexpr size_t kPieceBytes = 16 * 1024;

hal::UpdateManifest s_manifest;
bool s_offered = false;
std::atomic<Stage> s_stage{Stage::Offered};
std::atomic<int> s_percent{0};
std::atomic<bool> s_restart{false};
std::mutex s_problem_lock;
std::string s_problem;

std::vector<hal::Release> s_new_releases;

// The download, on the network task. It hands the main loop its result under s_download_lock.
std::atomic<bool> s_downloading{false};
std::atomic<int> s_download_percent{0};
std::mutex s_download_lock;
std::string s_download_result; // how the last download ended
hal::DownloadResult s_download_outcome = hal::DownloadResult::Failed;
bool s_download_ended = false;           // a download has ended since start-up (s_download_outcome says how)
bool s_download_found = false;           // it put an update on the card that can be offered...
hal::UpdateManifest s_download_manifest; // ...this one

// Checking the update server by itself (main loop only).
std::string s_server;           // "" when none is set
bool s_check_scheduled = false; // s_next_check is set
uint32_t s_next_check = 0;      // when the next check is due (lv_tick_get() milliseconds)
int s_checked_minute = -1;      // the minute of the day the last check started, -1 before the first

void log_line(const hal::CardFolder& card, const std::string& line) {
  std::string log;
  card.read(kLog, log);
  card.write(kLog, log + line + "\n");
  std::printf("[update] %s\n", line.c_str());
}

void fail(const std::string& why) {
  {
    std::lock_guard<std::mutex> lock(s_problem_lock);
    s_problem = why;
  }
  s_stage = Stage::Failed;
  std::printf("[update] stopped: %s\n", why.c_str());
}

// The work itself, on the storage task. Nothing it does can't be undone until firmware_finish(), and after that the
// trial and roll-back protect the device.
void apply_on_storage_task(hal::Platform& platform, hal::UpdateManifest manifest) {
  const hal::CardFolder* card = platform.card();
  if (!card) return fail("the memory card is gone");
  std::vector<uint8_t> buffer(kPieceBytes);

  s_stage = Stage::Checking;
  uint64_t total = manifest.firmware_bytes + manifest.assets_bytes, done = 0;
  auto checked = [&](uint64_t at) { s_percent = (int)(100 * (done + at) / std::max<uint64_t>(1, total)); };
  if (card->size(hal::kUpdateFirmware) != (int64_t)manifest.firmware_bytes ||
      hal::card_file_sha(*card, hal::kUpdateFirmware, manifest.firmware_bytes, buffer, checked) !=
          manifest.firmware_sha)
    return fail("the firmware file is damaged or incomplete");
  done = manifest.firmware_bytes;
  if (!manifest.assets_sha.empty() &&
      (card->size(hal::kUpdateAssets) != (int64_t)manifest.assets_bytes ||
       hal::card_file_sha(*card, hal::kUpdateAssets, manifest.assets_bytes, buffer, checked) != manifest.assets_sha))
    return fail("the asset pack is damaged or incomplete");

  s_stage = Stage::Saving; // a copy of the save as it was before the update
  s_percent = 0;
  std::string save;
  if (card->read(app::kSavePath, save)) card->write(kBeforeUpdate, save);
  s_percent = 100;

  s_stage = Stage::Firmware;
  s_percent = 0;
  if (!platform.firmware_begin(manifest.firmware_bytes)) return fail("the device can't take a new firmware");
  for (uint64_t at = 0; at < manifest.firmware_bytes;) {
    size_t piece = (size_t)std::min<uint64_t>(kPieceBytes, manifest.firmware_bytes - at);
    if (!card->read_at(hal::kUpdateFirmware, at, buffer.data(), piece) ||
        !platform.firmware_write(buffer.data(), piece)) {
      platform.firmware_abort();
      return fail("writing the firmware failed");
    }
    at += piece;
    s_percent = (int)(100 * at / manifest.firmware_bytes);
  }

  // The asset pack goes in before the firmware is made the one to start, so a failure here changes nothing. The pack
  // in use becomes ASSETS.OLD until the new firmware passes its trial.
  s_stage = Stage::Assets;
  s_percent = 0;
  bool new_pack = !manifest.assets_sha.empty(), had_pack = card->size(hal::kPackPath) >= 0;
  auto put_pack_back = [&] {
    if (!new_pack) return;
    card->rename(hal::kPackPath, hal::kUpdateAssets);
    if (had_pack) card->rename(kOldPack, hal::kPackPath);
  };
  if (new_pack) {
    card->remove(kOldPack);
    if ((had_pack && !card->rename(hal::kPackPath, kOldPack)) || !card->rename(hal::kUpdateAssets, hal::kPackPath)) {
      if (had_pack && card->size(hal::kPackPath) < 0) card->rename(kOldPack, hal::kPackPath);
      platform.firmware_abort();
      return fail("the new asset pack couldn't be put in place");
    }
  }
  if (!platform.firmware_finish()) {
    put_pack_back();
    return fail("the new firmware didn't check out");
  }
  s_percent = 100;
  log_line(*card, "installed " + manifest.version + " over " + platform.firmware_version());
  s_stage = Stage::Done;
  s_restart = true;
}

// Runs job on the storage task and waits for it to finish. From the network task: the card is only used there.
void on_storage_task(hal::Platform& platform, const std::function<void()>& job) {
  std::mutex lock;
  std::condition_variable finished;
  bool done = false;
  platform.run_storage_job([&] {
    job();
    std::lock_guard<std::mutex> hold(lock);
    done = true;
    finished.notify_one();
  });
  std::unique_lock<std::mutex> hold(lock);
  finished.wait(hold, [&] { return done; });
}

// The download itself, on the network task.
void download_on_network_task(hal::Platform& platform, const std::string& folder, const std::string& running,
                              int save_version) {
  const hal::CardFolder* card = platform.card();
  hal::DownloadSteps steps;
  steps.fetch = [&](const std::string& name, uint64_t from, const hal::DownloadPiece& piece, std::string& why) {
    return platform.http_get(folder + name, from, piece, why);
  };
  steps.on_card = [&](const std::function<void()>& job) { on_storage_task(platform, job); };
  steps.progress = [](int percent) {
    if (percent / 10 != s_download_percent / 10) std::printf("[update] downloading: %d%%\n", percent);
    s_download_percent = percent;
  };
  std::string why;
  hal::DownloadResult result = hal::download_update(*card, running, save_version, steps, why);
  bool offer = false;
  hal::UpdateManifest found;
  on_storage_task(platform, [&] {
    if (result == hal::DownloadResult::Downloaded || result == hal::DownloadResult::AlreadyHere)
      offer = hal::find_update(*card, running, save_version, found);
    if (result == hal::DownloadResult::Downloaded) log_line(*card, why + " from " + folder);
  });
  if (result != hal::DownloadResult::Downloaded) std::printf("[update] download: %s\n", why.c_str());
  {
    std::lock_guard<std::mutex> hold(s_download_lock);
    s_download_result = why;
    s_download_outcome = result;
    s_download_ended = true;
    s_download_found = offer;
    s_download_manifest = found;
  }
  s_downloading = false;
}

// Works out s_new_releases. The first time, the version before comes from the update log, which older firmware wrote.
void find_new_releases(const hal::CardFolder& card) {
  s_new_releases.clear();
  std::string running = hw().firmware_version(), seen, log;
  if (!hal::is_release(running)) return; // a build in between: the next release still tells what is new since
  if (card.read(kSeenPath, seen))
    seen.erase(seen.find_last_not_of(" \r\n") + 1);
  else if (card.read(kLog, log))
    seen = hal::version_before(log, running);
  s_new_releases = hal::releases_since(hal::kReleases, seen, running);
  // Nothing to show: count from here (also after a roll-back, so the next update tells of the failed one's changes).
  if (s_new_releases.empty() && seen != running) new_releases_seen();
}

} // namespace

void init() {
  s_offered = false;
  const hal::CardFolder* card = hw().card();
  if (!card) return;
  if (card->read(kServerPath, s_server)) s_server.erase(s_server.find_last_not_of(" \r\n") + 1);
  find_new_releases(*card);
  if (hw().firmware_on_trial()) return; // the new firmware is still proving itself: nothing to tidy or offer yet
  hal::UpdateManifest last;
  std::string text;
  bool have_manifest = card->read(hal::kUpdateManifest, text) && last.parse(text);
  std::string failed = hw().firmware_failed_version();
  if (!failed.empty() && (card->size(kOldPack) >= 0 || (have_manifest && last.version == failed))) {
    // The new firmware failed its trial: this is the old one again. Its asset pack goes back too, and the update
    // isn't offered again. (The device remembers the failed firmware until another one is written over it, so this
    // only acts while that update's files are still here.)
    if (card->size(kOldPack) >= 0) {
      card->remove(hal::kPackPath);
      card->rename(kOldPack, hal::kPackPath);
    }
    if (have_manifest && last.version == failed) {
      card->remove(hal::kUpdateManifestFailed);
      card->rename(hal::kUpdateManifest, hal::kUpdateManifestFailed);
      have_manifest = false;
    }
    log_line(*card, "rolled back to " + hw().firmware_version() + ": " + failed + " failed its trial");
  }
  if (have_manifest && last.version == hw().firmware_version()) {
    // The update worked and passed its trial: tidy up, and from now on take only updates newer than this one.
    for (const char* path : {hal::kUpdateManifest, hal::kUpdateFirmware, hal::kUpdateAssets, kOldPack})
      card->remove(path);
    if (last.serial > 0) card->write(hal::kInstalledSerial, std::to_string(last.serial) + "\n");
    log_line(*card, last.version + " passed its trial");
    return;
  }
  std::string why;
  s_offered = hal::find_update(*card, hw().firmware_version(), pet::Game::save_version(), s_manifest, &why);
  if (s_offered)
    std::printf("[update] %s is on the card\n", s_manifest.version.c_str());
  else if (!why.empty())
    std::printf("[update] not offered: %s\n", why.c_str());
}

const hal::UpdateManifest* offered() {
  return s_offered ? &s_manifest : nullptr;
}

bool good_time() {
  const pet::State& state = game().state;
  if (state.alarm.ringing || state.pomodoro.phase != pet::PomodoroPhase::Off || state.activity.active) return false;
  hal::Battery battery = hw().battery();
  return !battery.present || battery.plugged_in || battery.percent >= pet::balance::kUpdateMinBattery;
}

Progress progress() {
  Progress now;
  now.stage = s_stage;
  now.percent = s_percent;
  std::lock_guard<std::mutex> lock(s_problem_lock);
  now.problem = s_problem;
  return now;
}

void apply() {
  if (!s_offered || s_downloading || (s_stage != Stage::Offered && s_stage != Stage::Failed)) return;
  s_stage = Stage::Checking;
  s_percent = 0;
  hal::Platform* platform = &hw();
  hal::UpdateManifest manifest = s_manifest;
  platform->run_storage_job([platform, manifest] { apply_on_storage_task(*platform, manifest); });
}

bool restart_wanted() {
  return s_restart;
}

void download(const std::string& url) {
  bool busy = s_stage != Stage::Offered && s_stage != Stage::Failed; // an update is being applied
  if (s_downloading || busy || url.empty()) return;
  hal::Platform* platform = &hw();
  if (!platform->card()) {
    std::lock_guard<std::mutex> hold(s_download_lock);
    s_download_result = "no memory card to download onto";
    return;
  }
  s_downloading = true;
  s_download_percent = 0;
  s_checked_minute = pet::minute_of_day(now());
  std::string folder = url.back() == '/' ? url : url + "/";
  std::string running = platform->firmware_version();
  int save_version = pet::Game::save_version();
  std::printf("[update] downloading from %s\n", folder.c_str());
  bool started = platform->run_network_job([platform, folder, running, save_version] {
    download_on_network_task(*platform, folder, running, save_version);
  });
  if (!started) {
    std::lock_guard<std::mutex> hold(s_download_lock);
    s_download_result = "the download couldn't start (out of memory)";
    s_downloading = false;
  }
}

std::string download_status() {
  if (s_downloading) return "downloading, " + std::to_string(s_download_percent.load()) + "%";
  std::lock_guard<std::mutex> hold(s_download_lock);
  return s_download_result.empty() ? "no download yet" : s_download_result;
}

void set_server(const std::string& url) {
  s_server = url;
  if (const hal::CardFolder* card = hw().card())
    hw().run_storage_job(
        [card, url] { url.empty() ? card->remove(kServerPath) : card->write(kServerPath, url + "\n"); });
}

const std::string& server() {
  return s_server;
}

void check_now() {
  if (!s_server.empty() && !s_offered) download(s_server);
}

void tick() {
  uint32_t ms = lv_tick_get();
  if (!s_check_scheduled) {
    s_next_check = ms + pet::balance::kUpdateFirstCheckMinutes * 60000u;
    s_check_scheduled = true;
  }
  bool busy = s_downloading || s_offered || (s_stage != Stage::Offered && s_stage != Stage::Failed);
  if ((int32_t)(ms - s_next_check) < 0 || s_server.empty() || busy || !hw().card()) return;
  if (!hw().wifi_status().connected || !good_time()) return; // asked again each second until it is
  s_next_check = ms + pet::balance::kUpdateCheckEveryHours * 3600000u;
  download(s_server);
}

std::string status_text() {
  if (!hw().card()) return "Updates need the memory card";
  if (s_downloading) {
    int percent = s_download_percent;
    return percent == 0 ? "Checking for an update..." : "Downloading the update: " + std::to_string(percent) + "%";
  }
  if (s_offered) return "Version " + s_manifest.version + " is ready to install";
  if (s_server.empty()) return "No update server set";
  std::lock_guard<std::mutex> hold(s_download_lock);
  if (!s_download_ended) return "Checks for updates once a day";
  std::string at = "checked at " + clock_text(s_checked_minute);
  if (s_download_outcome == hal::DownloadResult::NotNeeded) return "Up to date, " + at;
  return "Couldn't update (" + at + "): " + s_download_result;
}

bool take_downloaded() {
  std::lock_guard<std::mutex> hold(s_download_lock);
  if (!s_download_found || (s_stage != Stage::Offered && s_stage != Stage::Failed)) return false;
  s_download_found = false;
  s_manifest = s_download_manifest;
  s_offered = true;
  s_stage = Stage::Offered;
  return true;
}

const std::vector<hal::Release>& new_releases() {
  return s_new_releases;
}

void new_releases_seen() {
  s_new_releases.clear();
  std::string running = hw().firmware_version();
  const hal::CardFolder* card = hw().card();
  if (card && hal::is_release(running))
    hw().run_storage_job([card, running] { card->write(kSeenPath, running + "\n"); });
}

} // namespace ui::updates
