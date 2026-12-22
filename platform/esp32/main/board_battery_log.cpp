#include "board_battery_log.hpp"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "board_clock.hpp"
#include "board_power.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "game/time_util.hpp"
#include "nvs.h"

namespace board {
namespace {

// The samples are kept in flash in blocks of kBlockSamples, one NVS key per block ("b00".."b47"), and the blocks are
// reused in turn. Each new sample rewrites only its own small block, so a sample every 5 minutes barely wears the
// flash, and at most the sample being taken is lost when the battery runs flat.
const char* const TAG = "batlog";
const char* const kNvsNamespace = "batlog";
constexpr int kBlockSamples = 12;                    // one hour at a sample every 5 minutes
constexpr int kBlocks = 48;                          // two days of samples
constexpr int64_t kSampleEveryUs = 5 * 60 * 1000000; // the charge falls about 1% in that time

constexpr uint8_t kPresent = 1 << 0;   // a battery is fitted
constexpr uint8_t kPlugged = 1 << 1;   // on USB power
constexpr uint8_t kBoot = 1 << 2;      // the first sample after a start-up (or a reset, or the battery running flat)
constexpr uint8_t kPlugEvent = 1 << 3; // taken because USB power came or went

// The battery voltage is kept in one byte, in 6 mV steps above 2800 mV (2806..4330 mV), which covers a LiPo cell from
// flat to charging. 0 means "not measured": samples from before the voltage was logged have 0 there.
constexpr int kVoltageBaseMv = 2800;
constexpr int kVoltageStepMv = 6;

uint8_t voltage_code(int millivolts) {
  if (millivolts <= 0) return 0;
  return (uint8_t)std::clamp((millivolts - kVoltageBaseMv + kVoltageStepMv / 2) / kVoltageStepMv, 1, 255);
}

int voltage_of(uint8_t code) {
  return code == 0 ? 0 : kVoltageBaseMv + code * kVoltageStepMv;
}

struct Sample {
  uint32_t time;      // local seconds (pet::Time), from the board's clock
  uint8_t percent;    // 0..100
  uint8_t flags;      // kPresent, kPlugged, kBoot, kPlugEvent
  uint8_t brightness; // screen brightness in percent, 0 = off
  uint8_t voltage;    // see voltage_code(); 0 = not measured
};
static_assert(sizeof(Sample) == 8, "the samples are stored as they are in memory");

// A block as stored: the number of its first sample (counted since the log was cleared), then its samples.
struct Block {
  uint32_t first = 0;
  std::vector<Sample> samples;
};

bool s_ready = false;
uint32_t s_next = 0;    // the number the next sample gets
Block s_block;          // the block the next sample goes into
int64_t s_due_us = 0;   // when the next timed sample is due
bool s_boot = true;     // the next sample is the first since start-up
bool s_plugged = false; // USB power at the last sample
int s_brightness = 0;   // percent

void key_of(int block, char (&key)[8]) {
  std::snprintf(key, sizeof key, "b%02d", block);
}

bool read_block(nvs_handle_t handle, int block, Block& out) {
  char key[8];
  key_of(block, key);
  uint8_t data[sizeof(uint32_t) + kBlockSamples * sizeof(Sample)];
  size_t length = sizeof data;
  if (nvs_get_blob(handle, key, data, &length) != ESP_OK) return false;
  if (length < sizeof(uint32_t) || (length - sizeof(uint32_t)) % sizeof(Sample) != 0) return false;
  std::copy_n(data, sizeof(uint32_t), (uint8_t*)&out.first);
  out.samples.resize((length - sizeof(uint32_t)) / sizeof(Sample));
  std::copy_n(data + sizeof(uint32_t), length - sizeof(uint32_t), (uint8_t*)out.samples.data());
  return true;
}

void write_block(int block, const Block& in) {
  uint8_t data[sizeof(uint32_t) + kBlockSamples * sizeof(Sample)];
  std::copy_n((const uint8_t*)&in.first, sizeof(uint32_t), data);
  size_t length = sizeof(uint32_t) + in.samples.size() * sizeof(Sample);
  std::copy_n((const uint8_t*)in.samples.data(), in.samples.size() * sizeof(Sample), data + sizeof(uint32_t));

  char key[8];
  key_of(block, key);
  nvs_handle_t handle;
  bool ok = nvs_open(kNvsNamespace, NVS_READWRITE, &handle) == ESP_OK;
  if (ok) {
    ok = nvs_set_blob(handle, key, data, length) == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
  }
  if (!ok) ESP_LOGW(TAG, "could not save a battery sample");
}

int block_of(uint32_t number) {
  return (int)((number / kBlockSamples) % kBlocks);
}

void add_sample(const Sample& sample) {
  if (s_next % kBlockSamples == 0) s_block = Block{.first = s_next, .samples = {}}; // start the next block
  s_block.samples.push_back(sample);
  write_block(block_of(s_next), s_block);
  s_next++;
}

void print_time(uint32_t time) {
  int year, month, day;
  pet::date_of(time, year, month, day);
  int minute = pet::minute_of_day(time);
  std::printf("%04d-%02d-%02d %02d:%02d:%02d", year, month, day, minute / 60, minute % 60, (int)(time % 60));
}

} // namespace

void battery_log_init() {
  // Carry on after the newest sample in flash: the block with the highest numbers.
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) == ESP_OK) {
    int newest = -1;
    Block block;
    for (int i = 0; i < kBlocks; i++) {
      if (!read_block(handle, i, block)) continue;
      uint32_t end = block.first + (uint32_t)block.samples.size();
      if (newest < 0 || end > s_next) {
        newest = i;
        s_next = end;
        s_block = block;
      }
    }
    nvs_close(handle);
  }
  s_ready = true;
  ESP_LOGI(TAG, "%u battery samples logged so far", (unsigned)s_next);
}

void battery_log_set_brightness(int percent) {
  s_brightness = std::clamp(percent, 0, 100);
}

void battery_log_update() {
  if (!s_ready) return;
  hal::Battery battery = power_battery();
  if (!battery.present && !battery.plugged_in) return; // no power chip: nothing to log
  int64_t now_us = esp_timer_get_time();
  bool plug_changed = !s_boot && battery.plugged_in != s_plugged;
  if (!s_boot && !plug_changed && now_us < s_due_us) return;

  uint8_t flags = 0;
  if (battery.present) flags |= kPresent;
  if (battery.plugged_in) flags |= kPlugged;
  if (s_boot) flags |= kBoot;
  if (plug_changed) flags |= kPlugEvent;
  add_sample({.time = (uint32_t)clock_now(),
              .percent = (uint8_t)std::clamp(battery.percent, 0, 100),
              .flags = flags,
              .brightness = (uint8_t)s_brightness,
              .voltage = battery.present ? voltage_code(battery.millivolts) : (uint8_t)0});
  s_boot = false;
  s_plugged = battery.plugged_in;
  s_due_us = now_us + kSampleEveryUs;
}

// Every block in flash, oldest first.
static std::vector<Block> read_all() {
  std::vector<Block> blocks;
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) == ESP_OK) {
    Block block;
    for (int i = 0; i < kBlocks; i++)
      if (read_block(handle, i, block)) blocks.push_back(block);
    nvs_close(handle);
  }
  std::sort(blocks.begin(), blocks.end(), [](const Block& a, const Block& b) { return a.first < b.first; });
  return blocks;
}

std::vector<hal::BatterySample> battery_log_samples() {
  std::vector<hal::BatterySample> samples;
  for (const Block& block : read_all())
    for (const Sample& sample : block.samples)
      samples.push_back({.time = sample.time,
                         .percent = sample.percent,
                         .present = (sample.flags & kPresent) != 0,
                         .plugged_in = (sample.flags & kPlugged) != 0,
                         .start = (sample.flags & kBoot) != 0,
                         .brightness = sample.brightness,
                         .millivolts = voltage_of(sample.voltage)});
  return samples;
}

void battery_log_print() {
  std::vector<Block> blocks = read_all();
  int count = 0;
  std::printf("[batlog] begin\ntime,percent,plugged_in,brightness,event,millivolts\n");
  for (const Block& block : blocks) {
    for (const Sample& sample : block.samples) {
      print_time(sample.time);
      if (sample.flags & kPresent)
        std::printf(",%d", sample.percent);
      else
        std::printf(","); // no battery: no charge to show
      const char* event = (sample.flags & kBoot)         ? "start"
                          : !(sample.flags & kPlugEvent) ? ""
                          : (sample.flags & kPlugged)    ? "plugged in"
                                                         : "unplugged";
      std::printf(",%d,%d,%s,", (sample.flags & kPlugged) ? 1 : 0, sample.brightness, event);
      if (sample.voltage != 0) std::printf("%d", voltage_of(sample.voltage));
      std::printf("\n");
      count++;
    }
  }
  std::printf("[batlog] end, %d samples\n", count);
}

void battery_log_clear() {
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) == ESP_OK) {
    nvs_erase_all(handle);
    nvs_commit(handle);
    nvs_close(handle);
  }
  s_next = 0;
  s_block = Block{};
  std::printf("[batlog] cleared\n");
}

} // namespace board
