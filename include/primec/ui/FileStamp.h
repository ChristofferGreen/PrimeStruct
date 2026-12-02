#pragma once

// What a file looked like on disk when a text view last read or wrote it: its size and modification time. A backend
// keeps one per text view (ps_ui_text_view_changed_on_disk compares it with the file as it is now), which costs a
// stat call at load and save and keeps no copy of the text.

#include <cstdint>
#include <string>
#include <sys/stat.h>

namespace primec::ui {

struct FileStamp {
  int64_t size = -1; // -1: no file was read or written
  int64_t seconds = 0;
  int64_t nanoseconds = 0;

  bool operator==(const FileStamp &other) const {
    return size == other.size && seconds == other.seconds && nanoseconds == other.nanoseconds;
  }
};

// The stamp of the file at `path`; false when there is none (or it is not a file).
inline bool fileStamp(const std::string &path, FileStamp &stamp) {
  struct stat info;
  if (::stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) {
    return false;
  }
  stamp.size = static_cast<int64_t>(info.st_size);
#ifdef __APPLE__
  stamp.seconds = static_cast<int64_t>(info.st_mtimespec.tv_sec);
  stamp.nanoseconds = static_cast<int64_t>(info.st_mtimespec.tv_nsec);
#else
  stamp.seconds = static_cast<int64_t>(info.st_mtim.tv_sec);
  stamp.nanoseconds = static_cast<int64_t>(info.st_mtim.tv_nsec);
#endif
  return true;
}

} // namespace primec::ui
