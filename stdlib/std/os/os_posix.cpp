// POSIX host side of /std/os (stdlib/std/os/os.prime), linked into an --emit=optexe program with --link-arg.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

extern char **environ;

namespace {

volatile sig_atomic_t stopFlag = 0;

// The write end of the stop pipe (ps_os_stop_signal_fd), or -1 while nobody has asked for it.
std::atomic<int> stopPipeWriter{-1};

// Makes the stop pipe readable. Only async-signal-safe calls: the signal handler runs it.
void writeStopByte(int writer) {
  const int saved = errno;
  const uint8_t byte = 1;
  // A full pipe is already readable, so a failed write needs no retry.
  (void)!write(writer, &byte, 1);
  errno = saved;
}

void onStopSignal(int) {
  stopFlag = 1;
  const int writer = stopPipeWriter.load(std::memory_order_relaxed);
  if (writer >= 0) {
    writeStopByte(writer);
  }
}

// Opens the stop pipe and returns its read end, or -100 - errno. A signal that arrived before the pipe existed has
// set the flag, so the pipe is made readable here.
int openStopPipe() {
  int ends[2] = {-1, -1};
  if (pipe(ends) != 0) {
    return -100 - errno;
  }
  for (const int fd : ends) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  }
  stopPipeWriter.store(ends[1]);
  if (stopFlag != 0) {
    writeStopByte(ends[1]);
  }
  return ends[0];
}

// SIGTERM and SIGINT set the flag. Without SA_RESTART a blocking call (accept, recv, poll) returns EINTR, so a
// server loop wakes up and sees stopRequested().
struct StopHandlers {
  StopHandlers() {
    struct sigaction action = {};
    action.sa_handler = onStopSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
  }
};

const StopHandlers installStopHandlers;

thread_local std::string lastProcessStdout;
thread_local std::string lastProcessStderr;
thread_local bool lastProcessTimedOut = false;

void closeFdIfOpen(int &fd) {
  if (fd >= 0) {
    close(fd);
    fd = -1;
  }
}

std::vector<std::string> splitUnitSeparated(const char *text) {
  std::vector<std::string> items;
  if (text == nullptr || *text == '\0') {
    return items;
  }
  for (size_t from = 0;;) {
    const char *end = std::strchr(text + from, '\x1f');
    const size_t len = end != nullptr ? static_cast<size_t>(end - (text + from)) : std::strlen(text + from);
    items.emplace_back(text + from, len);
    if (end == nullptr) {
      break;
    }
    from += len + 1;
  }
  return items;
}

std::vector<std::string> buildChildEnvironment(const char *envUs) {
  std::vector<std::pair<std::string, std::string>> overrides;
  for (const std::string &entry : splitUnitSeparated(envUs)) {
    const size_t eq = entry.find('=');
    if (eq != std::string::npos && eq > 0) {
      overrides.emplace_back(entry.substr(0, eq), entry.substr(eq + 1));
    }
  }
  std::vector<std::string> result;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
    const std::string line(*entry);
    const std::string name = line.substr(0, line.find('='));
    const bool replaced = std::any_of(
        overrides.begin(), overrides.end(), [&](const auto &item) { return item.first == name; });
    if (!replaced) {
      result.push_back(line);
    }
  }
  for (const auto &item : overrides) {
    result.push_back(item.first + "=" + item.second);
  }
  return result;
}

bool drainNonBlockingPipe(int fd, std::string &out) {
  char buf[16384];
  for (;;) {
    const ssize_t got = read(fd, buf, sizeof(buf));
    if (got > 0) {
      out.append(buf, static_cast<size_t>(got));
      continue;
    }
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return true;
    }
    return false;
  }
}

} // namespace

extern "C" {

const char *ps_os_env_or(const char *name, const char *fallback) {
  const char *value = std::getenv(name);
  return value != nullptr ? value : fallback;
}

int64_t ps_os_monotonic_ms(void) {
  timespec now = {};
  clock_gettime(CLOCK_MONOTONIC, &now);
  return static_cast<int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
}

bool ps_os_stop_requested(void) { return stopFlag != 0; }

// A descriptor that is readable from the moment the process has received SIGTERM or SIGINT, whichever thread took
// the signal: the handler writes to a pipe that is opened on the first call and never closed. Or -100 - errno.
int32_t ps_os_stop_signal_fd(void) {
  static const int reader = openStopPipe();
  return reader;
}

// How many processors are online, at least 1.
int32_t ps_os_cpu_count(void) {
  const long count = sysconf(_SC_NPROCESSORS_ONLN);
  return count < 1 ? 1 : static_cast<int32_t>(count);
}

// Blocks SIGTERM and SIGINT on the calling thread, so the process delivers them to a thread that has not blocked
// them. Returns 0 or -100 - error.
int32_t ps_os_block_stop_signals(void) {
  sigset_t signals;
  sigemptyset(&signals);
  sigaddset(&signals, SIGTERM);
  sigaddset(&signals, SIGINT);
  const int error = pthread_sigmask(SIG_BLOCK, &signals, nullptr);
  return error == 0 ? 0 : -100 - error;
}

int32_t ps_os_log_line(const char *line) {
  std::string text(line);
  text.push_back('\n');
  size_t written = 0;
  while (written < text.size()) {
    const ssize_t count = write(STDERR_FILENO, text.data() + written, text.size() - written);
    if (count < 0) {
      if (errno == EINTR) {
        continue;
      }
      return -1;
    }
    written += static_cast<size_t>(count);
  }
  return static_cast<int32_t>(written);
}

// Fills `count` bytes at `buffer` from the OS's entropy, `getentropy` in pieces of at most 256 bytes (its limit); 0,
// or -100 - errno.
int32_t ps_os_random_bytes(uint8_t *buffer, uint64_t count) {
  uint64_t done = 0;
  while (done < count) {
    const uint64_t piece = count - done < 256 ? count - done : 256;
    if (getentropy(buffer + done, static_cast<size_t>(piece)) != 0) {
      return -100 - errno;
    }
    done += piece;
  }
  return 0;
}

// The size of a regular file, or -1 (not a regular file) / -100 - errno.
int64_t ps_os_file_size(const char *path) {
  struct stat info = {};
  if (stat(path, &info) != 0) {
    return -100 - errno;
  }
  return S_ISREG(info.st_mode) ? static_cast<int64_t>(info.st_size) : -1;
}

// Reads up to `capacity` bytes of the file into `buffer`; the count read, or -100 - errno.
int64_t ps_os_read_file(const char *path, uint8_t *buffer, uint64_t capacity) {
  const int fd = open(path, O_RDONLY | O_CLOEXEC);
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

// Seconds since the Unix epoch on the wall clock.
int64_t ps_os_wall_seconds(void) {
  return static_cast<int64_t>(time(nullptr));
}

// Replaces the file at `path` with `count` bytes so that a reader sees the old file or the whole new one, never part of
// it: the bytes go to a file next to it that is flushed to disk, then renamed over `path`. The file is readable by its
// owner only when `secret` is not 0. 0, or -100 - errno.
int32_t
ps_os_write_file_atomic(const char *path, const uint8_t *data, uint64_t count, int32_t secret) {
  std::string temporary(path);
  temporary += ".tmp";
  temporary += std::to_string(static_cast<long>(getpid()));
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
  if (fsync(fd) != 0 || close(fd) != 0) {
    const int code = errno;
    unlink(temporary.c_str());
    return -100 - code;
  }
  if (rename(temporary.c_str(), path) != 0) {
    const int code = errno;
    unlink(temporary.c_str());
    return -100 - code;
  }
  return 0;
}

// Creates the folder `path` and the folders above it that are missing (readable by the owner only, as it may hold keys).
// 0 when it exists afterwards, or -100 - errno.
int32_t ps_os_make_directories(const char *path) {
  std::string text(path);
  for (size_t at = 1; at <= text.size(); ++at) {
    if (at != text.size() && text[at] != '/') {
      continue;
    }
    const std::string part = text.substr(0, at);
    if (mkdir(part.c_str(), 0700) != 0 && errno != EEXIST) {
      return -100 - errno;
    }
  }
  struct stat info = {};
  if (stat(path, &info) != 0) {
    return -100 - errno;
  }
  return S_ISDIR(info.st_mode) ? 0 : -100 - ENOTDIR;
}

// Deletes the file at `path`; 0 also when there is none, or -100 - errno.
int32_t ps_os_remove_file(const char *path) {
  if (unlink(path) != 0 && errno != ENOENT) {
    return -100 - errno;
  }
  return 0;
}

// Synchronously runs `program` (bare name resolved via $PATH with posix_spawnp, or path with '/'),
// with 0x1F-delimited `argsUs` and `envUs` ("KEY=VALUE" overrides merged over environ), optional `cwd`,
// and optional `timeoutMs` (0 = no limit). Captures stdout and stderr into thread-local buffers.
// Returns exit code (>= 0), -signal (< 0), or -1000 - errno on spawn/setup failure.
int32_t ps_os_run_process(const char *program,
                          const char *argsUs,
                          const char *envUs,
                          const char *cwd,
                          int32_t timeoutMs) {
  lastProcessStdout.clear();
  lastProcessStderr.clear();
  lastProcessTimedOut = false;

  if (program == nullptr || *program == '\0' || timeoutMs < 0) {
    return -1000 - EINVAL;
  }
  if (cwd != nullptr && *cwd != '\0') {
    std::error_code ec;
    if (!std::filesystem::is_directory(cwd, ec)) {
      return -1000 - ENOENT;
    }
  }

  int outPipe[2] = {-1, -1};
  int errPipe[2] = {-1, -1};
  if (pipe(outPipe) != 0) {
    return -1000 - errno;
  }
  if (pipe(errPipe) != 0) {
    const int err = errno;
    closeFdIfOpen(outPipe[0]);
    closeFdIfOpen(outPipe[1]);
    return -1000 - err;
  }
  for (int fd : {outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
  fcntl(outPipe[0], F_SETFL, fcntl(outPipe[0], F_GETFL, 0) | O_NONBLOCK);
  fcntl(errPipe[0], F_SETFL, fcntl(errPipe[0], F_GETFL, 0) | O_NONBLOCK);

  int devNull = open("/dev/null", O_RDONLY | O_CLOEXEC);

  std::vector<std::string> argStrings;
  argStrings.emplace_back(program);
  for (std::string &arg : splitUnitSeparated(argsUs)) {
    argStrings.push_back(std::move(arg));
  }
  std::vector<char *> argv;
  argv.reserve(argStrings.size() + 1);
  for (std::string &arg : argStrings) {
    argv.push_back(arg.data());
  }
  argv.push_back(nullptr);

  std::vector<std::string> envStrings = buildChildEnvironment(envUs);
  std::vector<char *> envp;
  envp.reserve(envStrings.size() + 1);
  for (std::string &entry : envStrings) {
    envp.push_back(entry.data());
  }
  envp.push_back(nullptr);

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  if (devNull >= 0) {
    posix_spawn_file_actions_adddup2(&actions, devNull, STDIN_FILENO);
  }
  posix_spawn_file_actions_adddup2(&actions, outPipe[1], STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&actions, errPipe[1], STDERR_FILENO);

  int spawnErr = 0;
  if (cwd != nullptr && *cwd != '\0') {
#if defined(__APPLE__) || defined(__GLIBC__)
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
    spawnErr = posix_spawn_file_actions_addchdir_np(&actions, cwd);
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#else
    spawnErr = ENOTSUP;
#endif
  }

  posix_spawnattr_t attr;
  posix_spawnattr_init(&attr);
  sigset_t emptyMask;
  sigemptyset(&emptyMask);
  sigset_t defaultSigs;
  sigemptyset(&defaultSigs);
  sigaddset(&defaultSigs, SIGPIPE);
  posix_spawnattr_setsigmask(&attr, &emptyMask);
  posix_spawnattr_setsigdefault(&attr, &defaultSigs);
  posix_spawnattr_setpgroup(&attr, 0);
  posix_spawnattr_setflags(&attr,
                           POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);

  pid_t pid = 0;
  if (spawnErr == 0) {
    if (std::strchr(program, '/') == nullptr) {
      spawnErr = posix_spawnp(&pid, program, &actions, &attr, argv.data(), envp.data());
    } else {
      spawnErr = posix_spawn(&pid, program, &actions, &attr, argv.data(), envp.data());
    }
  }

  posix_spawnattr_destroy(&attr);
  posix_spawn_file_actions_destroy(&actions);
  closeFdIfOpen(devNull);
  closeFdIfOpen(outPipe[1]);
  closeFdIfOpen(errPipe[1]);

  if (spawnErr != 0) {
    closeFdIfOpen(outPipe[0]);
    closeFdIfOpen(errPipe[0]);
    return -1000 - spawnErr;
  }

  using Clock = std::chrono::steady_clock;
  const auto deadline = timeoutMs > 0 ? Clock::now() + std::chrono::milliseconds(timeoutMs)
                                      : Clock::time_point::max();
  auto killAt = Clock::time_point::max();
  bool terminated = false;
  bool killed = false;
  bool outOpen = true;
  bool errOpen = true;
  bool reaped = false;
  int waitStatus = 0;

  while (!reaped) {
    const auto now = Clock::now();
    if (!terminated && now >= deadline) {
      lastProcessTimedOut = true;
      terminated = true;
      if (killpg(pid, SIGTERM) != 0) {
        kill(pid, SIGTERM);
      }
      killAt = now + std::chrono::milliseconds(1000);
    }
    if (terminated && !killed && now >= killAt) {
      killed = true;
      if (killpg(pid, SIGKILL) != 0) {
        kill(pid, SIGKILL);
      }
    }

    pid_t wr = 0;
    do {
      wr = waitpid(pid, &waitStatus, WNOHANG);
    } while (wr < 0 && errno == EINTR);
    if (wr == pid || wr < 0) {
      reaped = true;
      break;
    }

    pollfd fds[2];
    int nfds = 0;
    int outSlot = -1;
    int errSlot = -1;
    if (outOpen) {
      outSlot = nfds;
      fds[nfds++] = {outPipe[0], POLLIN, 0};
    }
    if (errOpen) {
      errSlot = nfds;
      fds[nfds++] = {errPipe[0], POLLIN, 0};
    }

    int pollMs = (outOpen || errOpen) ? 50 : 10;
    for (const auto limit : {deadline, killed ? Clock::time_point::max() : killAt}) {
      if (limit != Clock::time_point::max()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(limit - Clock::now()).count() + 1;
        pollMs = std::min(pollMs, static_cast<int>(std::max<int64_t>(left, 0)));
      }
    }

    if (nfds > 0) {
      const int ready = poll(fds, static_cast<nfds_t>(nfds), pollMs);
      if (ready > 0) {
        if (outSlot >= 0 && fds[outSlot].revents != 0) {
          if (!drainNonBlockingPipe(outPipe[0], lastProcessStdout)) {
            outOpen = false;
          }
        }
        if (errSlot >= 0 && fds[errSlot].revents != 0) {
          if (!drainNonBlockingPipe(errPipe[0], lastProcessStderr)) {
            errOpen = false;
          }
        }
      }
    } else {
      poll(nullptr, 0, pollMs);
    }
  }

  if (outOpen) {
    drainNonBlockingPipe(outPipe[0], lastProcessStdout);
  }
  if (errOpen) {
    drainNonBlockingPipe(errPipe[0], lastProcessStderr);
  }
  closeFdIfOpen(outPipe[0]);
  closeFdIfOpen(errPipe[0]);

  if (WIFSIGNALED(waitStatus)) {
    return -static_cast<int32_t>(WTERMSIG(waitStatus));
  }
  if (WIFEXITED(waitStatus)) {
    return static_cast<int32_t>(WEXITSTATUS(waitStatus));
  }
  return -1;
}

const char *ps_os_last_process_stdout(void) {
  return lastProcessStdout.c_str();
}

const char *ps_os_last_process_stderr(void) {
  return lastProcessStderr.c_str();
}

bool ps_os_last_process_timed_out(void) {
  return lastProcessTimedOut;
}
}
