// What each release changed (CHANGELOG.md, built into the firmware by tools/changelog.py), and which of it is new to
// this device after an update. Shared by the simulator and the board; tested in tests/test_core.cpp.
// ui/updates.cpp keeps what has been seen; overlays/whats_new.cpp shows the rest.
#pragma once
#include <array>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace hal {

struct Release {
  std::string version; // "v1.0.2"
  std::vector<std::string> changes;
};
extern const std::vector<Release> kReleases; // newest first

using VersionNumber = std::array<int, 3>;

// "v1.0.2" -> {1, 0, 2}. A build made after a release ("v1.0.2-3-g1a2b3c4") has that release's number. Nothing for
// any other version (a commit, or "sim").
inline std::optional<VersionNumber> version_number(const std::string& version) {
  VersionNumber number{};
  int used = 0;
  if (std::sscanf(version.c_str(), "v%d.%d.%d%n", &number[0], &number[1], &number[2], &used) != 3) return {};
  if (used < (int)version.size() && version[used] != '-') return {};
  return number;
}

// Whether version is a release itself, not a build made after one.
inline bool is_release(const std::string& version) {
  return version_number(version) && version.find('-') == std::string::npos;
}

// The version that the update to running replaced, from the update log ("installed v1.0.2 over v1.0.1", which every
// firmware that can update writes). "" if the last update wasn't to running: it was rolled back, or flashed over USB.
inline std::string version_before(const std::string& log, const std::string& running) {
  std::string before, line;
  std::istringstream lines(log);
  while (std::getline(lines, line)) {
    std::istringstream words(line);
    std::string installed, version, over, old;
    if (words >> installed >> version >> over >> old && installed == "installed" && over == "over")
      before = version == running ? old : "";
  }
  return before;
}

// The releases after before, up to running, in the order of all. Only running's own when before isn't a numbered
// version, and none when before is "" (not known) or running isn't a release.
inline std::vector<Release> releases_since(const std::vector<Release>& all, const std::string& before,
                                           const std::string& running) {
  std::vector<Release> since;
  if (before.empty() || !is_release(running)) return since;
  std::optional<VersionNumber> from = version_number(before), to = version_number(running);
  for (const Release& release : all) {
    std::optional<VersionNumber> number = version_number(release.version);
    if (from ? number > from && number <= to : number == to) since.push_back(release);
  }
  return since;
}

} // namespace hal
