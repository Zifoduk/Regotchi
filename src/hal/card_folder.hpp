// The memory card's files, shared by the simulator and the board, like screen_turn.hpp.
//
// On the board the card is FAT32, mounted at /sdcard by the platform; in the simulator a folder stands in for it.
// Both are reached through the C library's file functions, so the code is the same. Reads use open() and read()
// rather than fread(): on the board fread() splits a big read into small ones, and a 32 KB read() is about three
// times faster (4.0 against 1.25 MB/s at 40 MHz, measured with the `sd` console command). Paths are relative to the
// card's root, use '/', and every part is an 8.3 name in capitals (the board's FAT is built without long names),
// such as "PET/SAVE.TXT".
//
// Writing is safe against a power cut: a file is written whole to a temporary file beside it (its name with a '~',
// see new_name), flushed to the card, and only then put in place of the old one. FAT can't rename over a file, so the
// old one is removed first; if the power goes between the two, the next read finds the complete temporary file and
// puts it in place. Each file has its own temporary name: when SAVE.TXT and SAVE.BAK shared SAVE.NEW, a reset in the
// middle of a save let reading SAVE.BAK take the new save (found with the `save cut` reset test on the board).
//
// SD cards are slow and sometimes pause for 100 ms or more: never call these while LVGL is drawing.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace hal {

class CardFolder {
 public:
  // root: the folder the card's files are in ("/sdcard" on the board); "" for no card.
  void set_root(const std::string& root) { root_ = root; }
  bool ready() const { return !root_.empty(); }

  // A path the card can hold: relative, parts separated by '/', each an 8.3 name of capitals, digits and _ or -.
  static bool valid_path(const std::string& path) {
    if (path.empty()) return false;
    size_t start = 0;
    while (start <= path.size()) {
      size_t end = path.find('/', start);
      if (end == std::string::npos) end = path.size();
      if (!valid_name(path.substr(start, end - start))) return false;
      start = end + 1;
    }
    return true;
  }

  // The file a write goes to first: the name with a '~' after its stem ("PET/SAVE.TXT" -> "PET/SAVE~.TXT"). FAT
  // allows '~' and valid_path() doesn't, so it is never a file of ours. A stem of 8 letters has no room, so the '~'
  // goes after the extension ("MANIFEST.TX" -> "MANIFEST.TX~"), or with an extension of 3 too, in place of the stem's
  // last letter ("MANIFEST.TXT" -> "MANIFES~.TXT": two such names that differ only in that letter would share it).
  static std::string new_name(const std::string& path) {
    size_t start = path.rfind('/');
    start = start == std::string::npos ? 0 : start + 1;
    size_t dot = path.find('.', start);
    std::string folder = path.substr(0, start);
    std::string stem = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
    std::string extension = dot == std::string::npos ? "" : path.substr(dot); // with its dot
    if (stem.size() < 8) return folder + stem + "~" + extension;
    if (extension.size() < 4) return folder + stem + (extension.empty() ? "." : extension) + "~";
    return folder + stem.substr(0, 7) + "~" + extension;
  }

  // The whole file. False if there is no card, no such file, or it can't be read.
  bool read(const std::string& path, std::string& out) const {
    if (!usable(path)) return false;
    finish_write(path);
    int fd = ::open(full(path).c_str(), O_RDONLY);
    if (fd < 0) return false;
    struct stat info;
    bool ok = fstat(fd, &info) == 0;
    if (ok) {
      out.resize((size_t)info.st_size);
      ok = read_all(fd, out.data(), out.size());
    }
    ::close(fd);
    if (!ok) out.clear();
    return ok;
  }

  // size bytes from offset into dest: all of them, or false.
  bool read_at(const std::string& path, uint64_t offset, void* dest, size_t size) const {
    if (!usable(path)) return false;
    int fd = ::open(full(path).c_str(), O_RDONLY);
    if (fd < 0) return false;
    bool ok = lseek(fd, (off_t)offset, SEEK_SET) == (off_t)offset && read_all(fd, dest, size);
    ::close(fd);
    return ok;
  }

  // Writes the whole file safely (see the top of this file). Folders on the way must exist (make_folder). With
  // keep_old_as ("PET/SAVE.BAK"), the file it replaces becomes that file instead of being removed.
  bool write(const std::string& path, const std::string& data, const std::string& keep_old_as = "") const {
    if (!usable(path) || (!keep_old_as.empty() && !valid_path(keep_old_as))) return false;
    std::string temporary = full(new_name(path));
    FILE* file = std::fopen(temporary.c_str(), "wb");
    if (!file) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), file) == data.size() && std::fflush(file) == 0 &&
              fsync(fileno(file)) == 0;
    ok = std::fclose(file) == 0 && ok;
    if (!ok) {
      std::remove(temporary.c_str());
      return false;
    }
    if (keep_old_as.empty()) {
      std::remove(full(path).c_str()); // FAT can't rename over a file
    } else {
      std::remove(full(keep_old_as).c_str());
      std::rename(full(path).c_str(), full(keep_old_as).c_str());
    }
    return std::rename(temporary.c_str(), full(path).c_str()) == 0;
  }

  // Adds size bytes to the end of the file, making it if it isn't there. Not safe against a power cut like write():
  // for a file fetched a piece at a time and checked once it is whole (hal/update_download.hpp). Closing the file
  // after each piece records its new size on the card, so a download cut short goes on from there.
  bool append(const std::string& path, const void* data, size_t size) const {
    if (!usable(path)) return false;
    int fd = ::open(full(path).c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) return false;
    bool ok = write_all(fd, data, size);
    return ::close(fd) == 0 && ok;
  }

  // Also removes a write of it that was cut short, so a later read can't put that in its place.
  bool remove(const std::string& path) const {
    if (!usable(path)) return false;
    std::remove(full(new_name(path)).c_str());
    return std::remove(full(path).c_str()) == 0;
  }
  // Gives a file another name (or folder). False if there is already a file called to.
  bool rename(const std::string& from, const std::string& to) const {
    struct stat info;
    if (!usable(from) || !usable(to) || stat(full(to).c_str(), &info) == 0) return false;
    return std::rename(full(from).c_str(), full(to).c_str()) == 0;
  }

  // Makes a folder; true if it is there afterwards (also when it already was).
  bool make_folder(const std::string& path) const {
    if (!usable(path)) return false;
    mkdir(full(path).c_str(), 0755);
    struct stat info;
    return stat(full(path).c_str(), &info) == 0 && S_ISDIR(info.st_mode);
  }

  // The file's size in bytes, or -1 if it isn't there.
  int64_t size(const std::string& path) const {
    if (!usable(path)) return -1;
    struct stat info;
    if (stat(full(path).c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return -1;
    return (int64_t)info.st_size;
  }

  // The names in a folder ("" for the card's root), in the order the card keeps them.
  std::vector<std::string> list(const std::string& folder) const {
    std::vector<std::string> names;
    if (!ready() || (!folder.empty() && !valid_path(folder))) return names;
    DIR* dir = opendir((folder.empty() ? root_ : full(folder)).c_str());
    if (!dir) return names;
    while (dirent* entry = readdir(dir)) {
      std::string name = entry->d_name;
      if (name != "." && name != "..") names.push_back(name);
    }
    closedir(dir);
    return names;
  }

 private:
  std::string root_;

  static bool valid_name(const std::string& name) {
    size_t dot = name.find('.');
    std::string stem = name.substr(0, dot), extension = dot == std::string::npos ? "" : name.substr(dot + 1);
    if (stem.empty() || stem.size() > 8 || extension.size() > 3) return false;
    if (dot != std::string::npos && extension.empty()) return false;
    for (char c : stem + extension)
      if (!(std::isupper((unsigned char)c) || std::isdigit((unsigned char)c) || c == '_' || c == '-')) return false;
    return true;
  }

  bool usable(const std::string& path) const { return ready() && valid_path(path); }

  // Exactly size bytes from the open file into dest (read() may return fewer than asked).
  static bool read_all(int fd, void* dest, size_t size) {
    char* at = (char*)dest;
    while (size > 0) {
      ssize_t got = ::read(fd, at, size);
      if (got <= 0) return false;
      at += got;
      size -= (size_t)got;
    }
    return true;
  }
  static bool write_all(int fd, const void* data, size_t size) {
    const char* at = (const char*)data;
    while (size > 0) {
      ssize_t put = ::write(fd, at, size);
      if (put <= 0) return false;
      at += put;
      size -= (size_t)put;
    }
    return true;
  }
  std::string full(const std::string& path) const { return root_ + "/" + path; }

  // A write cut short between removing the old file and renaming the new one leaves only the complete temporary one.
  void finish_write(const std::string& path) const {
    struct stat info;
    if (stat(full(path).c_str(), &info) == 0) return;
    if (stat(full(new_name(path)).c_str(), &info) == 0) std::rename(full(new_name(path)).c_str(), full(path).c_str());
  }
};

} // namespace hal
