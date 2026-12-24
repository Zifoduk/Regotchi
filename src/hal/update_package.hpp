// An update package on the memory card, made by tools/make_update.py, and the checks before it is applied.
// Shared by the simulator and the board; tested in tests/test_core.cpp. Applying it is src/ui/updates.cpp.
//
// The card's UPDATE/ folder holds:
//   MANIFEST.TXT   what the update is (below)
//   FIRMWARE.BIN   the firmware, written to the app slot that isn't running
//   ASSETS.PAK     the asset pack that goes with it (optional)
// MANIFEST.TXT, one value a line:
//   version 88687bf             the firmware's version (as the firmware reports it)
//   firmware <sha256> <bytes>
//   assets <sha256> <bytes>     (no line: the update keeps the pack on the card)
//   save 1                      the newest save version that firmware reads (it must read today's save)
//   serial 1766500000           when it was made (seconds since 1970)
//   signature <128 hex digits>  the Ed25519 signature of every line above it, as they are in the file
// An update is offered only if it is signed with a key in hal/update_keys.hpp, so only you can make one: its
// SHA-256 lines then vouch for the files too. Its serial must be higher than that of the last update installed
// (PET/SERIAL.TXT), so an old update, even a signed one, can't be offered again to undo a newer one.
// A manifest that was tried and rolled back is renamed MANIFEST.BAD, so it isn't offered again.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "hal/card_folder.hpp"
#include "hal/ed25519.hpp"
#include "hal/sha256.hpp"
#include "hal/update_keys.hpp"

namespace hal {

constexpr const char* kUpdateManifest = "UPDATE/MANIFEST.TXT";
constexpr const char* kUpdateManifestFailed = "UPDATE/MANIFEST.BAD";
constexpr const char* kUpdateFirmware = "UPDATE/FIRMWARE.BIN";
constexpr const char* kUpdateAssets = "UPDATE/ASSETS.PAK";
constexpr const char* kInstalledSerial = "PET/SERIAL.TXT"; // the serial of the last update installed

struct UpdateManifest {
  std::string version;
  std::string firmware_sha;
  uint64_t firmware_bytes = 0;
  std::string assets_sha; // "" when the update has no asset pack
  uint64_t assets_bytes = 0;
  int save_version = 0;
  uint64_t serial = 0;
  std::string signature;   // 128 hex digits, "" when not signed
  std::string signed_text; // the lines the signature is of, exactly as they were read

  // False if a line is missing or makes no sense. (Whether it is signed by us is signed_ok().)
  bool parse(const std::string& text) {
    *this = UpdateManifest();
    for (size_t start = 0; start < text.size();) {
      size_t end = std::min(text.find('\n', start), text.size());
      std::istringstream in(text.substr(start, end - start));
      std::string key;
      in >> key;
      if (key == "version")
        in >> version;
      else if (key == "firmware")
        in >> firmware_sha >> firmware_bytes;
      else if (key == "assets")
        in >> assets_sha >> assets_bytes;
      else if (key == "save")
        in >> save_version;
      else if (key == "serial")
        in >> serial;
      else if (key == "signature") {
        in >> signature;
        signed_text = text.substr(0, start);
        break; // nothing after the signature counts
      }
      start = end + 1;
    }
    return !version.empty() && firmware_sha.size() == 64 && firmware_bytes > 0 && save_version > 0 &&
           (assets_sha.empty() || (assets_sha.size() == 64 && assets_bytes > 0));
  }

  // The manifest's lines, without the signature: what make_update.py signs.
  std::string text() const {
    std::string out = "version " + version + "\nfirmware " + firmware_sha + " " + std::to_string(firmware_bytes) + "\n";
    if (!assets_sha.empty()) out += "assets " + assets_sha + " " + std::to_string(assets_bytes) + "\n";
    out += "save " + std::to_string(save_version) + "\n";
    if (serial > 0) out += "serial " + std::to_string(serial) + "\n";
    return out;
  }

  // Signed by a key this firmware trusts (hal/update_keys.hpp), with a serial.
  bool signed_ok() const {
    uint8_t bytes[64];
    if (serial == 0 || signature.size() != 128) return false;
    for (int i = 0; i < 64; i++) {
      int high = hex_digit(signature[2 * i]), low = hex_digit(signature[2 * i + 1]);
      if (high < 0 || low < 0) return false;
      bytes[i] = (uint8_t)(high * 16 + low);
    }
    for (const uint8_t* key : kTrustedUpdateKeys)
      if (ed25519::verify(bytes, signed_text.data(), signed_text.size(), key)) return true;
    return false;
  }

 private:
  static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  }
};

// The serial of the last update installed (0 if none has been, or the card was changed).
inline uint64_t installed_serial(const CardFolder& card) {
  std::string text;
  return card.read(kInstalledSerial, text) ? std::strtoull(text.c_str(), nullptr, 10) : 0;
}

// Whether manifest may be installed on a device running running_version that reads saves up to save_version, with
// installed the serial of the last update it installed. If not, why says what stops it.
inline bool update_allowed(const UpdateManifest& manifest, const std::string& running_version, int save_version,
                           uint64_t installed, std::string& why) {
  if (manifest.version == running_version)
    why = manifest.version + " is the version running";
  else if (manifest.save_version < save_version)
    why = manifest.version + " can't read today's save";
  else if (!manifest.signed_ok())
    why = manifest.version + " isn't signed with your key";
  else if (manifest.serial <= installed)
    why = manifest.version + " is older than the last update installed";
  else
    return true;
  return false;
}

// The update waiting on the card, if there is one worth offering: a whole manifest, signed by us, newer than the
// last update installed, for another version than the one running, whose firmware can read today's saves. why (if
// given) says what stopped one that is there.
inline bool find_update(const CardFolder& card, const std::string& running_version, int save_version,
                        UpdateManifest& out, std::string* why = nullptr) {
  std::string text, problem;
  if (!card.read(kUpdateManifest, text)) return false;
  bool ok = out.parse(text) ? update_allowed(out, running_version, save_version, installed_serial(card), problem)
                            : (problem = "UPDATE/MANIFEST.TXT doesn't make sense", false);
  if (why) *why = problem;
  return ok;
}

// The SHA-256 of a file on the card, read a piece at a time into buffer. progress(bytes read so far) after each.
template <typename Progress>
std::string card_file_sha(const CardFolder& card, const std::string& path, uint64_t bytes, std::vector<uint8_t>& buffer,
                          Progress progress) {
  Sha256 sha;
  for (uint64_t at = 0; at < bytes;) {
    size_t piece = (size_t)std::min<uint64_t>(buffer.size(), bytes - at);
    if (!card.read_at(path, at, buffer.data(), piece)) return "";
    sha.add(buffer.data(), piece);
    at += piece;
    progress(at);
  }
  return sha.hex();
}

// Whether the update's files are all there, the right size, and undamaged. why says what is wrong.
inline bool check_update_files(const CardFolder& card, const UpdateManifest& manifest, std::vector<uint8_t>& buffer,
                               std::string& why) {
  auto check = [&](const char* path, const std::string& sha, uint64_t bytes) {
    if (card.size(path) != (int64_t)bytes) {
      why = std::string(path) + " is missing or the wrong size";
      return false;
    }
    if (card_file_sha(card, path, bytes, buffer, [](uint64_t) {}) != sha) {
      why = std::string(path) + " is damaged";
      return false;
    }
    return true;
  };
  return check(kUpdateFirmware, manifest.firmware_sha, manifest.firmware_bytes) &&
         (manifest.assets_sha.empty() || check(kUpdateAssets, manifest.assets_sha, manifest.assets_bytes));
}

} // namespace hal
