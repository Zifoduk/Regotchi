// The asset pack (ASSETS.PAK on the memory card): every sprite and sound clip in one file, made by
// tools/make_pack.py. Shared by the simulator and the board, and tested in tests/test_core.cpp.
//
// Layout, little-endian:
//   header  32 bytes   "PETPAK01", format (1), entry count, CRC-32 of the index, build number, 8 spare bytes
//   index   64 bytes an entry, sorted by name (byte order): name (40 bytes, zero-padded), offset, size, CRC-32,
//                      kind (1 sprite, 2 clip), pixels (sprites: 1 I4, 2 I8, 3 ARGB8888, 4 RGB565), width,
//                      height, stride (bytes a row), 4 spare bytes
//   data     each asset starts on a 64-byte boundary (a PSRAM cache line)
//
// Opening a pack reads only the header and the index (about 25 KB); each asset is read when it is needed and
// checked against its CRC-32 then.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "hal/card_folder.hpp"

namespace hal {

constexpr const char* kPackPath = "ASSETS.PAK";
constexpr uint32_t kPackFormat = 1;

enum class PackKind : uint8_t { Sprite = 1, Clip = 2 };
enum class PackPixels : uint8_t { None = 0, I4 = 1, I8 = 2, Argb8888 = 3, Rgb565 = 4 };

struct PackEntry {
  std::string name;
  uint32_t offset = 0, size = 0, crc = 0;
  PackKind kind = PackKind::Sprite;
  PackPixels pixels = PackPixels::None;
  uint16_t width = 0, height = 0, stride = 0; // sprites only
};

// CRC-32 (the same as zlib's), continuing from crc.
inline uint32_t crc32(const void* data, size_t size, uint32_t crc = 0) {
  static uint32_t table[256];
  static bool made = false;
  if (!made) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int bit = 0; bit < 8; bit++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    made = true;
  }
  const uint8_t* bytes = (const uint8_t*)data;
  crc = ~crc;
  for (size_t i = 0; i < size; i++) crc = table[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

struct AssetPack {
  std::vector<PackEntry> entries; // sorted by name
  uint32_t build = 0;             // changes whenever any asset does

  // Reads the pack's header and index from the card. False (the pack is then not used) if it is missing, of
  // another format, or damaged.
  bool open(const CardFolder& card, const std::string& path = kPackPath) {
    entries.clear();
    uint8_t header[32];
    if (!card.read_at(path, 0, header, sizeof header) || std::memcmp(header, "PETPAK01", 8) != 0) return false;
    if (u32(header + 8) != kPackFormat) return false;
    uint32_t count = u32(header + 12), index_crc = u32(header + 16);
    if (count > 100000) return false;
    std::vector<uint8_t> index((size_t)count * 64);
    if (!card.read_at(path, sizeof header, index.data(), index.size())) return false;
    if (crc32(index.data(), index.size()) != index_crc) return false;
    int64_t file_size = card.size(path);
    for (uint32_t i = 0; i < count; i++) {
      const uint8_t* row = index.data() + (size_t)i * 64;
      PackEntry entry;
      entry.name.assign((const char*)row, strnlen((const char*)row, 40));
      entry.offset = u32(row + 40);
      entry.size = u32(row + 44);
      entry.crc = u32(row + 48);
      entry.kind = (PackKind)row[52];
      entry.pixels = (PackPixels)row[53];
      entry.width = u16(row + 54);
      entry.height = u16(row + 56);
      entry.stride = u16(row + 58);
      if ((int64_t)entry.offset + entry.size > file_size) return fail();
      entries.push_back(entry);
    }
    if (!std::is_sorted(entries.begin(), entries.end(), by_name)) return fail();
    build = u32(header + 20);
    return true;
  }

  const PackEntry* find(const std::string& name) const {
    PackEntry key;
    key.name = name;
    auto it = std::lower_bound(entries.begin(), entries.end(), key, by_name);
    return it != entries.end() && it->name == name ? &*it : nullptr;
  }

  // Reads an asset into dest (entry.size bytes) and checks it is undamaged.
  static bool read(const CardFolder& card, const PackEntry& entry, void* dest, const std::string& path = kPackPath) {
    return card.read_at(path, entry.offset, dest, entry.size) && crc32(dest, entry.size) == entry.crc;
  }

 private:
  static bool by_name(const PackEntry& a, const PackEntry& b) { return a.name < b.name; }
  static uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
  static uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
  bool fail() {
    entries.clear();
    return false;
  }
};

} // namespace hal
