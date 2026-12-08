#include "primec/runtime/VmOsHost.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace primec {
namespace {

// A text argument arrives as a pointer to a string_view over its bytes (VmHost.h).
std::string textArg(uint64_t slot) {
  const auto *view = reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(slot));
  return view == nullptr ? std::string() : std::string(*view);
}

uint8_t *bytesArg(uint64_t slot) {
  return reinterpret_cast<uint8_t *>(static_cast<uintptr_t>(slot));
}

uint64_t fromI64(int64_t value) {
  return static_cast<uint64_t>(value);
}

// The size of a regular file, or -1 (not a regular file) / -100 - errno.
int64_t fileSize(const std::string &path) {
  struct stat info = {};
  if (stat(path.c_str(), &info) != 0) {
    return -100 - errno;
  }
  return S_ISREG(info.st_mode) ? static_cast<int64_t>(info.st_size) : -1;
}

// Reads up to `capacity` bytes of the file into `buffer`; the count read, or -100 - errno.
int64_t readFile(const std::string &path, uint8_t *buffer, uint64_t capacity) {
  const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    return -100 - errno;
  }
  uint64_t total = 0;
  while (total < capacity) {
    const ssize_t count = read(fd, buffer + total, capacity - total);
    if (count < 0) {
      if (errno == EINTR) {
        continue;
      }
      const int code = errno;
      close(fd);
      return -100 - code;
    }
    if (count == 0) {
      break;
    }
    total += static_cast<uint64_t>(count);
  }
  close(fd);
  return static_cast<int64_t>(total);
}

// Replaces the file at `path` with `count` bytes through a flushed file next to it renamed over `path`, so a reader
// sees the old file or the whole new one; owner-only when `secret` is not 0. 0, or -100 - errno.
int32_t
writeFileAtomic(const std::string &path, const uint8_t *data, uint64_t count, int32_t secret) {
  const std::string temporary = path + ".tmp" + std::to_string(static_cast<long>(getpid()));
  const int fd =
      open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, secret != 0 ? 0600 : 0644);
  if (fd < 0) {
    return -100 - errno;
  }
  uint64_t done = 0;
  while (done < count) {
    const ssize_t written = write(fd, data + done, count - done);
    if (written < 0) {
      if (errno == EINTR) {
        continue;
      }
      const int code = errno;
      close(fd);
      unlink(temporary.c_str());
      return -100 - code;
    }
    done += static_cast<uint64_t>(written);
  }
  if (fsync(fd) != 0 || close(fd) != 0 || rename(temporary.c_str(), path.c_str()) != 0) {
    const int code = errno;
    unlink(temporary.c_str());
    return -100 - code;
  }
  return 0;
}

// Creates the folder `path` and the missing folders above it, owner-only. 0 when it exists afterwards, or
// -100 - errno.
int32_t makeDirectories(const std::string &path) {
  for (size_t at = 1; at <= path.size(); ++at) {
    if (at != path.size() && path[at] != '/') {
      continue;
    }
    if (mkdir(path.substr(0, at).c_str(), 0700) != 0 && errno != EEXIST) {
      return -100 - errno;
    }
  }
  struct stat info = {};
  if (stat(path.c_str(), &info) != 0) {
    return -100 - errno;
  }
  return S_ISDIR(info.st_mode) ? 0 : -100 - ENOTDIR;
}

// Deletes the file at `path`; 0 also when there is none, or -100 - errno.
int32_t removeFile(const std::string &path) {
  if (unlink(path.c_str()) != 0 && errno != ENOENT) {
    return -100 - errno;
  }
  return 0;
}

} // namespace

VmHostFunctions vmOsHostFunctions() {
  using Kind = IrHostValueKind;
  VmHostFunctions functions;
  VmHostBinding envOr{{Kind::Text, Kind::Text}, Kind::Text, nullptr};
  envOr.invokeString = [](const uint64_t *args, std::string &result, std::string &) {
    const char *value = std::getenv(textArg(args[0]).c_str());
    result = value != nullptr ? std::string(value) : textArg(args[1]);
    return true;
  };
  functions.bind("ps_os_env_or", std::move(envOr));
  functions.bind("ps_os_file_size",
                 VmHostBinding{{Kind::Text},
                               Kind::I64,
                               [](const uint64_t *args, uint64_t &result, std::string &) {
                                 result = fromI64(fileSize(textArg(args[0])));
                                 return true;
                               }});
  functions.bind("ps_os_read_file",
                 VmHostBinding{{Kind::Text, Kind::BytePointer, Kind::U64},
                               Kind::I64,
                               [](const uint64_t *args, uint64_t &result, std::string &) {
                                 result = fromI64(
                                     readFile(textArg(args[0]), bytesArg(args[1]), args[2]));
                                 return true;
                               }});
  functions.bind("ps_os_write_file_atomic",
                 VmHostBinding{{Kind::Text, Kind::BytePointer, Kind::U64, Kind::I32},
                               Kind::I32,
                               [](const uint64_t *args, uint64_t &result, std::string &) {
                                 result = fromI64(writeFileAtomic(textArg(args[0]),
                                                                  bytesArg(args[1]),
                                                                  args[2],
                                                                  static_cast<int32_t>(args[3])));
                                 return true;
                               }});
  functions.bind("ps_os_make_directories",
                 VmHostBinding{{Kind::Text},
                               Kind::I32,
                               [](const uint64_t *args, uint64_t &result, std::string &) {
                                 result = fromI64(makeDirectories(textArg(args[0])));
                                 return true;
                               }});
  functions.bind("ps_os_remove_file",
                 VmHostBinding{{Kind::Text},
                               Kind::I32,
                               [](const uint64_t *args, uint64_t &result, std::string &) {
                                 result = fromI64(removeFile(textArg(args[0])));
                                 return true;
                               }});
  return functions;
}

} // namespace primec
