// Fetching an update package from a server into the card's UPDATE/ folder: the download half of OTA
// (Documentation/Storage_and_speed_plan.md, section 6.4). Shared by the simulator and the board; tested in
// tests/test_core.cpp. ui/updates.cpp runs it away from the screen and offers the update once it is on the card, so
// applying it is the same whichever way the files came.
//
// The server holds the files of an UPDATE/ folder (tools/serve_update.py serves build/card/UPDATE). The manifest is
// fetched first, and nothing more unless it could be installed: signed with our key, newer than the last update
// installed (hal/update_package.hpp). It is kept exactly as it came, since the signature is of its bytes. Each file is
// then fetched into UPDATE/ and checked against the manifest's SHA-256. The manifest goes onto the card last, so the
// card never offers half an update. A connection that breaks is tried again from where it stopped, and so is a download
// that was cut off (by a restart, say): UPDATE/WANTED.TXT holds the manifest of the download under way, and the files
// already there are kept only if they belong to it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "hal/card_folder.hpp"
#include "hal/update_package.hpp"

namespace hal {

constexpr const char* kUpdateWanted = "UPDATE/WANTED.TXT";
constexpr int kDownloadTries = 5;                  // for each file: a break in between goes on where it stopped
constexpr size_t kDownloadPieceBytes = 64 * 1024;  // gathered in RAM, then added to the file in one card write
constexpr size_t kDownloadManifestMaxBytes = 1024; // a manifest is about 200 bytes

// Hands each piece of a file, as it arrives, to the function given; that returns false to stop the download.
using DownloadPiece = std::function<bool(const uint8_t* data, size_t size)>;

struct DownloadSteps {
  // Fetches the server's file name (MANIFEST.TXT, FIRMWARE.BIN, ASSETS.PAK) from byte from to its end, handing it
  // to piece. False if it failed or was stopped; why says what went wrong.
  std::function<bool(const std::string& name, uint64_t from, const DownloadPiece& piece, std::string& why)> fetch;
  // Runs job where the card may be used (the storage task) and waits until it is done.
  std::function<void(const std::function<void()>& job)> on_card;
  // How far the download is: percent of all the bytes to fetch.
  std::function<void(int percent)> progress = [](int) {};
};

enum class DownloadResult {
  Downloaded,  // the update is on the card now
  AlreadyHere, // the same update was on the card already
  NotNeeded,   // the server's update is the version running
  Refused,     // it isn't signed with our key, is older than the last update installed, or can't read today's save
  Failed,
};

// Fetches the server's update into the card's UPDATE/ folder. why says what happened (for the console and the log).
inline DownloadResult download_update(const CardFolder& card, const std::string& running_version, int save_version,
                                      const DownloadSteps& steps, std::string& why) {
  std::string text;
  bool too_big = false;
  bool fetched = steps.fetch(
      "MANIFEST.TXT", 0,
      [&](const uint8_t* data, size_t size) {
        too_big = text.size() + size > kDownloadManifestMaxBytes;
        if (!too_big) text.append((const char*)data, size);
        return !too_big;
      },
      why);
  UpdateManifest manifest;
  if (!fetched || too_big || !manifest.parse(text)) {
    if (fetched || too_big) why = "the server's MANIFEST.TXT doesn't make sense";
    return DownloadResult::Failed;
  }
  if (manifest.version == running_version) {
    why = "the server has " + manifest.version + ", the version running";
    return DownloadResult::NotNeeded;
  }
  // Nothing is fetched for an update that couldn't be installed: one not signed by us, say.
  uint64_t installed = 0;
  steps.on_card([&] { installed = installed_serial(card); });
  if (!update_allowed(manifest, running_version, save_version, installed, why)) return DownloadResult::Refused;

  // Start the folder for this update, keeping what is already there of it.
  bool here = false, ready = false;
  steps.on_card([&] {
    std::string on_card, wanted;
    here = card.read(kUpdateManifest, on_card) && on_card == text;
    if (here) return;
    card.remove(kUpdateManifest); // an update offered before gives way to this one
    if (!card.read(kUpdateWanted, wanted) || wanted != text) {
      card.remove(kUpdateFirmware);
      card.remove(kUpdateAssets);
    }
    ready = card.make_folder("UPDATE") && card.write(kUpdateWanted, text);
  });
  if (here) {
    why = manifest.version + " is on the card already";
    return DownloadResult::AlreadyHere;
  }
  if (!ready) {
    why = "the memory card can't be written";
    return DownloadResult::Failed;
  }

  struct File {
    const char* name; // on the server
    const char* path; // on the card
    std::string sha;
    uint64_t bytes;
  };
  std::vector<File> files = {{"FIRMWARE.BIN", kUpdateFirmware, manifest.firmware_sha, manifest.firmware_bytes}};
  if (!manifest.assets_sha.empty())
    files.push_back({"ASSETS.PAK", kUpdateAssets, manifest.assets_sha, manifest.assets_bytes});
  uint64_t total = 0, finished = 0; // finished: the bytes of the files before this one
  for (const File& file : files) total += file.bytes;

  std::vector<uint8_t> gathered;
  gathered.reserve(kDownloadPieceBytes);
  for (const File& file : files) {
    uint64_t have = 0; // on the card
    bool written = true;
    steps.on_card([&] {
      int64_t size = card.size(file.path);
      if (size > (int64_t)file.bytes) card.remove(file.path); // not this file: start it again
      have = size > 0 && size <= (int64_t)file.bytes ? (uint64_t)size : 0;
    });
    auto put_on_card = [&] {
      if (gathered.empty()) return;
      steps.on_card([&] { written = card.append(file.path, gathered.data(), gathered.size()); });
      if (written) have += gathered.size();
      gathered.clear();
      steps.progress((int)(100 * (finished + have) / std::max<uint64_t>(1, total)));
    };
    for (int attempt = 0; have < file.bytes && attempt < kDownloadTries && written; attempt++) {
      bool too_long = false;
      bool whole = steps.fetch(
          file.name, have,
          [&](const uint8_t* data, size_t size) {
            too_long = have + gathered.size() + size > file.bytes;
            if (too_long) return false;
            gathered.insert(gathered.end(), data, data + size);
            if (gathered.size() >= kDownloadPieceBytes) put_on_card();
            return written;
          },
          why);
      put_on_card();
      if (too_long || (whole && have < file.bytes)) {
        why = std::string(file.name) + " on the server isn't the size its manifest says";
        return DownloadResult::Failed;
      }
    }
    if (!written) {
      why = "writing " + std::string(file.path) + " on the memory card failed";
      return DownloadResult::Failed;
    }
    if (have < file.bytes) return DownloadResult::Failed; // why: the last try's problem

    std::string sha;
    steps.on_card([&] {
      std::vector<uint8_t> buffer(16 * 1024);
      sha = card_file_sha(card, file.path, file.bytes, buffer, [](uint64_t) {});
      if (sha != file.sha) card.remove(file.path); // fetch it whole next time
    });
    if (sha != file.sha) {
      why = std::string(file.name) + " arrived damaged";
      return DownloadResult::Failed;
    }
    finished += file.bytes;
  }

  steps.on_card([&] {
    ready = card.write(kUpdateManifest, text);
    if (ready) card.remove(kUpdateWanted);
  });
  if (!ready) {
    why = "the memory card can't be written";
    return DownloadResult::Failed;
  }
  why = manifest.version + " downloaded";
  return DownloadResult::Downloaded;
}

} // namespace hal
