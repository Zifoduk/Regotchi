// The microSD card. The slot is wired 1 bit wide: CMD GPIO 1, CLK GPIO 2, D0 GPIO 3. (The chip's SD host can use
// 4 or 8 data lines, but the board doesn't wire D1 to D3: GPIO 4 to 9 drive the display and the speaker.)
//
// The board package has bsp_sdcard_mount(), but whether it formats a card it can't mount depends on a menuconfig
// setting; a format would wipe the save. So the card is mounted here, with format_if_mount_failed always false.
#include "board_card.hpp"

#include <cstdio>
#include <cstring>
#include <memory>

#include "bsp/esp-bsp.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

namespace board {
namespace {

const char* const TAG = "card";
const char* const kMountPoint = "/sdcard";

sdmmc_card_t* s_card = nullptr;
hal::CardFolder s_folder;
QueueHandle_t s_jobs = nullptr; // std::function<void()>* to run, then delete

// The storage task: runs the jobs one at a time. Its stack is in internal RAM, so a job may write to flash (NVS).
void storage_task(void*) {
  for (;;) {
    std::function<void()>* job = nullptr;
    if (xQueueReceive(s_jobs, &job, portMAX_DELAY) != pdTRUE || !job) continue;
    (*job)();
    delete job;
  }
}

sdmmc_host_t card_host() {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = SDMMC_FREQ_HIGHSPEED; // 40 MHz, measured stable with `sd`: writes 1.8 -> 2.8 MB/s
  return host;
}

sdmmc_slot_config_t card_slot() {
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 1;
  slot.clk = BSP_SD_CLK;
  slot.cmd = BSP_SD_CMD;
  slot.d0 = BSP_SD_D0;
  slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  return slot;
}

// When the card won't mount: reads (only reads) its first sectors and says what file system is on it.
void report_unmountable() {
  sdmmc_host_t host = card_host();
  sdmmc_slot_config_t slot = card_slot();
  if (sdmmc_host_init() != ESP_OK) return;
  if (sdmmc_host_init_slot(host.slot, &slot) != ESP_OK) {
    sdmmc_host_deinit();
    return;
  }
  sdmmc_card_t raw = {};
  uint8_t* sector = (uint8_t*)heap_caps_malloc(512, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  if (sector && sdmmc_card_init(&host, &raw) == ESP_OK && sdmmc_read_sectors(&raw, sector, 0, 1) == ESP_OK) {
    uint32_t start = 0;
    uint8_t type = sector[0x1C2]; // the first partition's type, if sector 0 is a partition table
    if (sector[510] == 0x55 && sector[511] == 0xAA && type != 0) std::memcpy(&start, &sector[0x1C6], 4);
    if (start == 0 || sdmmc_read_sectors(&raw, sector, start, 1) == ESP_OK) {
      char name[9] = {};
      std::memcpy(name, &sector[3], 8); // "EXFAT   ", or "MSDOS5.0" etc. for FAT
      char fat32[9] = {};
      std::memcpy(fat32, &sector[0x52], 8); // "FAT32   " on a FAT32 volume
      std::printf("[sd] a %.1f GB card that won't mount: partition type 0x%02X, volume \"%s\" \"%s\". It needs "
                  "formatting as FAT32 on a computer (Documentation/Storage_and_speed_plan.md, section 9)\n",
                  (double)raw.csd.capacity * raw.csd.sector_size / 1e9, type, name, fat32);
    }
  } else {
    std::printf("[sd] no card answers\n");
  }
  heap_caps_free(sector);
  sdmmc_host_deinit();
}

} // namespace

void card_mount() {
  s_jobs = xQueueCreate(32, sizeof(std::function<void()>*));
  // 5 KB, in internal RAM (a task that writes the flash can't have its stack in PSRAM): writing a firmware
  // (`update copy`) left 1.3 KB of 4 KB unused, too close.
  xTaskCreate(storage_task, "storage", 5120, nullptr, 2, nullptr);
  esp_vfs_fat_sdmmc_mount_config_t mount_config = {};
  mount_config.format_if_mount_failed = false; // never: it would wipe the save
  mount_config.max_files = 4;
  mount_config.allocation_unit_size = 32 * 1024;

  sdmmc_host_t host = card_host();
  sdmmc_slot_config_t slot = card_slot();

  esp_err_t err = esp_vfs_fat_sdmmc_mount(kMountPoint, &host, &slot, &mount_config, &s_card);
  if (err != ESP_OK) {
    // ESP_FAIL: a card answered but has no FAT32 on it (64 GB cards come as exFAT).
    ESP_LOGW(TAG, "no card (%s): running without one", err == ESP_FAIL ? "not FAT32?" : esp_err_to_name(err));
    s_card = nullptr;
    return;
  }
  s_folder.set_root(kMountPoint);
  ESP_LOGI(TAG, "card %s, %llu MB", s_card->cid.name,
           (unsigned long long)s_card->csd.capacity * s_card->csd.sector_size / (1024 * 1024));
}

void card_run_job(std::function<void()> job) {
  auto* copy = new std::function<void()>(std::move(job));
  if (!s_jobs || xQueueSend(s_jobs, &copy, portMAX_DELAY) != pdTRUE) {
    (*copy)(); // no task: run it here rather than lose it
    delete copy;
  }
}

const hal::CardFolder* card() {
  return s_folder.ready() ? &s_folder : nullptr;
}

hal::CardSpace card_space() {
  uint64_t total = 0, free = 0;
  if (!s_folder.ready() || esp_vfs_fat_info(kMountPoint, &total, &free) != ESP_OK) return {};
  return {total, free};
}

void card_report() {
  if (!s_card) {
    report_unmountable();
    return;
  }
  int64_t start = esp_timer_get_time();
  hal::CardSpace space = card_space();
  int64_t space_ms = (esp_timer_get_time() - start) / 1000;
  std::printf("[sd] card %s, %u MHz, 1 bit (the slot has only D0) | %.1f GB, %.1f GB free (counting took %lld ms)\n",
              s_card->cid.name, (unsigned)(s_card->real_freq_khz / 1000), space.total_bytes / 1e9,
              space.free_bytes / 1e9, space_ms);

  // Speed: a 1 MB scratch file in 32 KB pieces from PSRAM (where the asset pack's pieces will go).
  const size_t kPiece = 32 * 1024, kPieces = 32;
  std::unique_ptr<uint8_t, void (*)(void*)> buffer((uint8_t*)heap_caps_malloc(kPiece, MALLOC_CAP_SPIRAM),
                                                   heap_caps_free);
  if (!buffer) return;
  for (size_t i = 0; i < kPiece; i++) buffer.get()[i] = (uint8_t)(i * 7);
  const char* path = "/sdcard/SPEEDTST.TMP";
  FILE* file = std::fopen(path, "wb");
  if (!file) {
    std::printf("[sd] can't write to the card\n");
    return;
  }
  start = esp_timer_get_time();
  bool ok = true;
  for (size_t i = 0; i < kPieces && ok; i++) ok = std::fwrite(buffer.get(), 1, kPiece, file) == kPiece;
  std::fclose(file);
  int64_t write_us = esp_timer_get_time() - start;
  // Read back the way the asset pack is read (hal::CardFolder::read_at: open(), lseek(), read()).
  hal::CardFolder folder;
  folder.set_root(kMountPoint);
  start = esp_timer_get_time();
  for (size_t i = 0; i < kPieces && ok; i++) ok = folder.read_at("SPEEDTST.TMP", i * kPiece, buffer.get(), kPiece);
  int64_t read_us = esp_timer_get_time() - start;
  // One small read, like an icon: open, read 2 KB at an offset, close.
  start = esp_timer_get_time();
  ok = ok && folder.read_at("SPEEDTST.TMP", 400 * 1024, buffer.get(), 2048);
  int64_t small_us = esp_timer_get_time() - start;
  std::remove(path);
  double mb = kPiece * kPieces / (1024.0 * 1024.0);
  std::printf("[sd] %s | write %.2f MB/s | read %.2f MB/s | a 2 KB read %.1f ms\n", ok ? "ok" : "FAILED",
              mb / (write_us / 1e6), mb / (read_us / 1e6), small_us / 1000.0);
}

} // namespace board
