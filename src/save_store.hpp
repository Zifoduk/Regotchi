// Where the save is kept: on the memory card, with the device's own flash as a mirror. Used by app.cpp; tested in
// tests/test_core.cpp. (The game only turns itself into text and back: game/save.cpp.)
//
// On the card, in PET/ (8.3 names):
//   SAVE.TXT     the save
//   SAVE.BAK     the save before it (a quick way back if the newest is damaged)
//   BACKUP.TXT   a save this firmware couldn't read (the backup slot, as on the device)
//   SNAP/MMDD.TXT  a copy of the save each day, kept kSnapshotDays days
//   DAYS.TXT     the day archive: each day the save no longer keeps (balance::kKeepDays), its "day" and "earned"
//                lines as the save had them, added at the end. Written just before the save that forgets them, so a
//                power cut between the two can add a day twice (the later copy is the one), but never lose one.
//                Without a card they aren't kept.
// The mirror is hal::Platform::save() (NVS on the board, sim_save.txt in the simulator). It is written with every
// save while the save is under kMirrorMaxBytes, and always when there is no card, so the device works without one.
//
// Each stored save ends with a line "stored N", N counting up with every save. Loading takes the save with the
// highest N, wherever it is: after the card was out for a while the mirror is newer, and is used. A save without the
// line (one from before the card, or one cut short) counts as 0. The game skips the line (it skips any key it
// doesn't know), so older firmware reads these saves too.
//
// Saving runs on the storage task (hal::Platform::run_storage_job): the screen never waits for the card. Loading
// and the backup slot are rare, and done straight away.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/time_util.hpp"
#include "hal/hal.hpp"

namespace app {

constexpr const char* kSaveFolder = "PET";
constexpr const char* kSavePath = "PET/SAVE.TXT";
constexpr const char* kSaveOldPath = "PET/SAVE.BAK";
constexpr const char* kBackupPath = "PET/BACKUP.TXT";
constexpr const char* kSnapshotFolder = "PET/SNAP";
constexpr const char* kDayArchivePath = "PET/DAYS.TXT";
constexpr size_t kMirrorMaxBytes = 24 * 1024; // NVS's 64 KB also holds Wi-Fi, the battery log and the settings
constexpr int kSnapshotDays = 30;

// The N of a save's last "stored N" line; 0 if it has none.
inline uint32_t stored_number(const std::string& text) {
  size_t at = text.rfind("\nstored ");
  if (at == std::string::npos) return 0;
  unsigned long number = std::strtoul(text.c_str() + at + 8, nullptr, 10);
  return (uint32_t)number;
}

// The game's text with its "stored" line: any old one replaced by "stored number".
inline std::string with_stored_number(std::string text, uint32_t number) {
  size_t at = text.rfind("\nstored ");
  if (at != std::string::npos) text.erase(at + 1);
  if (!text.empty() && text.back() != '\n') text += '\n';
  return text + "stored " + std::to_string(number) + "\n";
}

class SaveStore {
 public:
  void start(hal::Platform& platform) {
    platform_ = &platform;
    if (const hal::CardFolder* card = platform.card()) {
      card->make_folder(kSaveFolder);
      card->make_folder(kSnapshotFolder);
    }
  }

  // The newest save there is (see the top of this file). False if there is none at all.
  bool load(std::string& text) {
    text.clear();
    bool found = false;
    uint32_t best = 0;
    found_.clear();
    auto consider = [&](const std::string& candidate, const char* where) {
      uint32_t number = stored_number(candidate);
      found_ += found_.empty() ? "" : ", ";
      found_ += where;
      found_ +=
          number ? " " + std::to_string(number) : " without a number (" + std::to_string(candidate.size()) + " bytes)";
      if (candidate.empty()) return;
      if (found && number <= best) return;
      text = candidate;
      best = number;
      found = true;
      source_ = where;
    };
    std::string candidate;
    if (const hal::CardFolder* card = platform_->card()) {
      if (card->read(kSavePath, candidate)) consider(candidate, "the card");
      if (card->read(kSaveOldPath, candidate)) consider(candidate, "the card's older save");
    }
    if (platform_->load(candidate)) consider(candidate, "the device's mirror");
    if (found_.empty()) found_ = "no saves";
    number_ = best;
    return found;
  }
  const char* loaded_from() const { return source_; }
  uint32_t number() const { return number_; } // the N of the newest save stored or loaded
  // What load() found in each place: "the card 93, the card's older save 94, the device's mirror 92".
  const std::string& found() const { return found_; }

  // Stores the game's text, on the storage task: the days it no longer keeps into the day archive, then the card
  // (the save it replaces becomes SAVE.BAK), a snapshot if today has none yet, and the mirror.
  void save(const std::string& game_text, pet::Time now, const std::string& archived_days = "") {
    std::string text = with_stored_number(game_text, ++number_);
    std::string snapshot, old_snapshot;
    int today = pet::day_of(now);
    if (today != snapshot_day_) {
      snapshot_day_ = today;
      snapshot = snapshot_path(now);
      old_snapshot = snapshot_path(now - (pet::Time)kSnapshotDays * 24 * 3600);
    }
    hal::Platform* platform = platform_;
    platform->run_storage_job([platform, text, snapshot, old_snapshot, archived_days] {
      const hal::CardFolder* card = platform->card();
      if (card && !archived_days.empty() && !card->append(kDayArchivePath, archived_days.data(), archived_days.size()))
        std::printf("[save] the day archive could not be written\n");
      bool on_card = card && card->write(kSavePath, text, kSaveOldPath);
      if (on_card && !snapshot.empty()) {
        card->remove(old_snapshot);
        card->write(snapshot, text);
      }
      bool mirrored = (!on_card || text.size() <= kMirrorMaxBytes) && platform->save(text);
      if (!on_card && !mirrored) std::printf("[save] the save could not be stored anywhere\n");
    });
  }

  bool load_backup(std::string& text) {
    const hal::CardFolder* card = platform_->card();
    if (card && card->read(kBackupPath, text) && !text.empty()) return true;
    return platform_->load_backup(text);
  }

  // Into both slots, straight away (it is rare). True if at least one took it.
  bool save_backup(const std::string& text) {
    const hal::CardFolder* card = platform_->card();
    bool on_card = card && card->write(kBackupPath, text);
    bool on_device = platform_->save_backup(text);
    return on_card || on_device;
  }

  // "PET/SNAP/1223.TXT" for 23 December.
  static std::string snapshot_path(pet::Time t) {
    int year, month, day;
    pet::date_of(t, year, month, day);
    char path[32];
    std::snprintf(path, sizeof path, "%s/%02d%02d.TXT", kSnapshotFolder, month, day);
    return path;
  }

 private:
  hal::Platform* platform_ = nullptr;
  uint32_t number_ = 0;   // of the newest save stored or loaded
  int snapshot_day_ = -1; // the game day the last snapshot was taken (since start-up)
  const char* source_ = "";
  std::string found_;
};

} // namespace app
