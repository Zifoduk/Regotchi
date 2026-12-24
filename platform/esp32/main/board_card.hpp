// The microSD card: mounted at start-up as FAT32 at /sdcard, read and written through hal::CardFolder.
#pragma once
#include <functional>

#include "hal/card_folder.hpp"
#include "hal/hal.hpp"

namespace board {

// Mounts the card (SDMMC, 1 bit wide). Never formats it: a card that can't be mounted (missing, exFAT, damaged)
// leaves the device running without one. Call once at start-up.
void card_mount();

// The card's files, or nullptr when there is no card.
const hal::CardFolder* card();
hal::CardSpace card_space();

// Runs job on the storage task (see hal::Platform::run_storage_job). Started by card_mount().
void card_run_job(std::function<void()> job);

// For the `sd` console command: what the card is, its space, and a write and read speed test (a 1 MB scratch file,
// removed afterwards).
void card_report();

} // namespace board
