// Child processes for a UI backend (runtime/ui/include/primec/ui/ProcessHost.h).

#include "primec/ui/ProcessHost.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char **environ;

namespace primec::ui {

namespace {

using Clock = std::chrono::steady_clock;

// What one read from a pipe takes, and the most one pass over a pipe takes after the child has ended.
constexpr size_t ReadChunkBytes = 64u * 1024u;
constexpr size_t DrainLimitBytes = 1u << 20;
// How often the thread looks at the child when nothing else wakes it (a child that closed its pipes but runs on, or one
// whose pipes a grandchild holds open after it ended), and how often while it waits for a child that closed its pipes.
constexpr std::chrono::milliseconds LookInterval{250};
constexpr std::chrono::milliseconds ReapInterval{10};

void closeFd(int &fd) {
  if (fd >= 0) {
    ::close(fd);
    fd = -1;
  }
}

bool prepareFd(int fd, bool nonBlocking) {
  if (::fcntl(fd, F_SETFD, FD_CLOEXEC) != 0) {
    return false;
  }
  if (nonBlocking) {
    const int flags = ::fcntl(fd, F_GETFL);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
  }
  return true;
}

// The pipes of one process: the child's input, its output and error, and the pipe that wakes the thread.
struct Pipes {
  int input[2] = {-1, -1};
  int output[2] = {-1, -1};
  int error[2] = {-1, -1};
  int wake[2] = {-1, -1};

  ~Pipes() {
    for (int *pair : {input, output, error, wake}) {
      closeFd(pair[0]);
      closeFd(pair[1]);
    }
  }

  bool open() {
    if (::pipe(input) != 0 || ::pipe(output) != 0 || ::pipe(error) != 0 || ::pipe(wake) != 0) {
      return false;
    }
    // The ends this process keeps never block; the child's ends are ordinary blocking descriptors.
    return prepareFd(input[0], false) && prepareFd(input[1], true) && prepareFd(output[0], true) &&
           prepareFd(output[1], false) && prepareFd(error[0], true) && prepareFd(error[1], false) &&
           prepareFd(wake[0], true) && prepareFd(wake[1], true);
  }
};

std::vector<std::string>
childEnvironment(const std::vector<std::pair<std::string, std::string>> &added) {
  std::vector<std::string> result;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
    const std::string line(*entry);
    const std::string name = line.substr(0, line.find('='));
    const bool replaced = std::any_of(
        added.begin(), added.end(), [&](const auto &item) { return item.first == name; });
    if (!replaced) {
      result.push_back(line);
    }
  }
  for (const auto &item : added) {
    result.push_back(item.first + "=" + item.second);
  }
  return result;
}

// Starts the child with its standard streams on `pipes`; the pid, or a negative errno.
int spawnChild(const ProcessOptions &options, Pipes &pipes, pid_t &pid) {
  std::vector<std::string> arguments;
  arguments.push_back(options.program);
  arguments.insert(arguments.end(), options.arguments.begin(), options.arguments.end());
  std::vector<char *> argv;
  for (std::string &argument : arguments) {
    argv.push_back(argument.data());
  }
  argv.push_back(nullptr);
  std::vector<std::string> environment = childEnvironment(options.environment);
  std::vector<char *> envp;
  for (std::string &line : environment) {
    envp.push_back(line.data());
  }
  envp.push_back(nullptr);

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, pipes.input[0], 0);
  posix_spawn_file_actions_adddup2(&actions, pipes.output[1], 1);
  posix_spawn_file_actions_adddup2(&actions, pipes.error[1], 2);
  int result = 0;
  if (!options.workingFolder.empty()) {
#if defined(__APPLE__) || defined(__GLIBC__)
    // The `_np` spelling works on every system this runs on; macOS 26 deprecates it for a spelling older systems lack.
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
    result = posix_spawn_file_actions_addchdir_np(&actions, options.workingFolder.c_str());
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#else
    result = ENOTSUP;
#endif
  }
  // The child starts in its own process group (pgid == pid) with the default SIGPIPE and no blocked signals,
  // whatever the caller does with them, so cancellation and timeout can terminate the entire process tree.
  posix_spawnattr_t attributes;
  posix_spawnattr_init(&attributes);
  sigset_t none;
  sigemptyset(&none);
  sigset_t defaults;
  sigemptyset(&defaults);
  sigaddset(&defaults, SIGPIPE);
  posix_spawnattr_setsigmask(&attributes, &none);
  posix_spawnattr_setsigdefault(&attributes, &defaults);
  posix_spawnattr_setpgroup(&attributes, 0);
  posix_spawnattr_setflags(&attributes,
                           POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
  if (result == 0) {
    if (options.program.find('/') == std::string::npos) {
      result = posix_spawnp(
          &pid, options.program.c_str(), &actions, &attributes, argv.data(), envp.data());
    } else {
      result =
          posix_spawn(&pid, options.program.c_str(), &actions, &attributes, argv.data(), envp.data());
    }
  }
  posix_spawnattr_destroy(&attributes);
  posix_spawn_file_actions_destroy(&actions);
  return result;
}

} // namespace

struct ProcessHost::Process {
  uint64_t id = 0;
  pid_t pid = 0;
  // The ends the thread uses; it owns and closes them.
  int input = -1;
  int output = -1;
  int error = -1;
  int wakeRead = -1;
  int wakeWrite = -1;
  std::chrono::milliseconds timeout{0};
  std::thread thread;

  std::mutex mutex;
  // Guarded by `mutex`: what callers asked for, and what the thread reports back.
  std::string queuedInput;
  bool inputClosed = false;
  bool stopRequested = false; // stop(), or the host going away: end the child and say nothing
  bool killNow = false;       // the host going away: no grace
  bool dropped = false;       // no event reaches the sink
  bool ended = false;         // the thread is finished
  size_t undelivered = 0;     // output given to the sink that the caller has not taken

  void wake() {
    const char byte = 1;
    // A full wake pipe already says "look"; the result does not matter.
    const ssize_t ignored = ::write(wakeWrite, &byte, 1);
    (void)ignored;
  }
};

namespace {

// The thread of one process: it reads the child's output, writes its input, ends it when asked or out of time, reaps it
// and reports. Only this thread signals and reaps the child, so a pid is never used after it was reaped.
class ProcessRunner {
public:
  ProcessRunner(const ProcessSink &sink, ProcessHost::Process &process)
      : sink_(sink), process_(process) {
  }
  void run();

private:
  void deliver(ProcessEvent &&event);
  void drainWake();
  // Reads what the stream has; false at its end.
  bool readStream(int fd, ProcessStream stream, size_t limit);
  void writeInput();
  void applyRequests();
  void endChild(bool force);
  void pollOnce();
  bool reapChild();
  void finish();

  const ProcessSink &sink_;
  ProcessHost::Process &process_;
  bool outputOpen_ = true;
  bool errorOpen_ = true;
  bool closeInputWhenFlushed_ = false;
  bool terminated_ = false;
  bool killed_ = false;
  bool timedOut_ = false;
  bool reaped_ = false;
  int waitStatus_ = 0;
  std::string pending_; // input taken from the callers, not yet written
  Clock::time_point deadline_ = Clock::time_point::max();
  Clock::time_point killAt_ = Clock::time_point::max();
};

void ProcessRunner::deliver(ProcessEvent &&event) {
  std::lock_guard<std::mutex> lock(process_.mutex);
  if (process_.dropped) {
    return;
  }
  if (event.kind == ProcessEvent::Kind::Output) {
    process_.undelivered += event.text.size();
  }
  sink_(std::move(event));
}

void ProcessRunner::drainWake() {
  char scratch[64];
  while (::read(process_.wakeRead, scratch, sizeof(scratch)) > 0) {
  }
}

bool ProcessRunner::readStream(int fd, ProcessStream stream, size_t limit) {
  std::string chunk(ReadChunkBytes, '\0');
  size_t total = 0;
  while (total < limit) {
    const ssize_t got = ::read(fd, chunk.data(), chunk.size());
    if (got > 0) {
      ProcessEvent event;
      event.kind = ProcessEvent::Kind::Output;
      event.process = process_.id;
      event.stream = stream;
      event.text.assign(chunk.data(), static_cast<size_t>(got));
      deliver(std::move(event));
      total += static_cast<size_t>(got);
      if (limit == ReadChunkBytes) {
        return true; // one read per wake: the poll says whether there is more
      }
      continue;
    }
    if (got < 0 && (errno == EINTR)) {
      continue;
    }
    if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return true;
    }
    return false;
  }
  return true;
}

void ProcessRunner::writeInput() {
  while (!pending_.empty() && process_.input >= 0) {
    const ssize_t wrote = ::write(process_.input, pending_.data(), pending_.size());
    if (wrote > 0) {
      pending_.erase(0, static_cast<size_t>(wrote));
      continue;
    }
    if (wrote < 0 && errno == EINTR) {
      continue;
    }
    if (wrote < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return; // the child has not read what it was given: wait for POLLOUT
    }
    // The child closed its input (or is gone): what is left cannot be delivered.
    pending_.clear();
    closeFd(process_.input);
    return;
  }
  if (pending_.empty() && closeInputWhenFlushed_) {
    closeFd(process_.input);
  }
}

void ProcessRunner::endChild(bool force) {
  if (!terminated_) {
    terminated_ = true;
    if (::killpg(process_.pid, SIGTERM) != 0) {
      ::kill(process_.pid, SIGTERM);
    }
    killAt_ = Clock::now() + ProcessHost::TerminationGrace;
  }
  if (force && !killed_) {
    killed_ = true;
    if (::killpg(process_.pid, SIGKILL) != 0) {
      ::kill(process_.pid, SIGKILL);
    }
  }
}

void ProcessRunner::applyRequests() {
  bool stop = false;
  bool force = false;
  {
    std::lock_guard<std::mutex> lock(process_.mutex);
    pending_ += process_.queuedInput;
    process_.queuedInput.clear();
    closeInputWhenFlushed_ = closeInputWhenFlushed_ || process_.inputClosed;
    stop = process_.stopRequested;
    force = process_.killNow;
  }
  if (stop) {
    pending_.clear();
    closeFd(process_.input); // a child that waits for its input ends when it closes
    endChild(force);
  }
  if (!terminated_ && Clock::now() >= deadline_) {
    timedOut_ = true;
    endChild(false);
  }
  if (terminated_ && !killed_ && Clock::now() >= killAt_) {
    endChild(true);
  }
  writeInput();
}

bool ProcessRunner::reapChild() {
  if (reaped_) {
    return true;
  }
  int status = 0;
  pid_t result = 0;
  do {
    result = ::waitpid(process_.pid, &status, WNOHANG);
  } while (result < 0 && errno == EINTR);
  if (result == process_.pid || result < 0) {
    reaped_ = true;
    waitStatus_ = result == process_.pid ? status : 0;
  }
  return reaped_;
}

void ProcessRunner::pollOnce() {
  size_t undelivered = 0;
  {
    std::lock_guard<std::mutex> lock(process_.mutex);
    undelivered = process_.undelivered;
  }
  const bool reading = undelivered < ProcessHost::MaxUndeliveredBytes;
  pollfd fds[4];
  int count = 0;
  fds[count++] = {process_.wakeRead, POLLIN, 0};
  const int outputSlot = outputOpen_ && reading ? count : -1;
  if (outputSlot >= 0) {
    fds[count++] = {process_.output, POLLIN, 0};
  }
  const int errorSlot = errorOpen_ && reading ? count : -1;
  if (errorSlot >= 0) {
    fds[count++] = {process_.error, POLLIN, 0};
  }
  const int inputSlot = process_.input >= 0 && !pending_.empty() ? count : -1;
  if (inputSlot >= 0) {
    fds[count++] = {process_.input, POLLOUT, 0};
  }
  auto wait = outputOpen_ || errorOpen_ ? LookInterval : ReapInterval;
  const auto now = Clock::now();
  for (const Clock::time_point limit : {deadline_, killed_ ? Clock::time_point::max() : killAt_}) {
    if (limit != Clock::time_point::max()) {
      const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(limit - now) +
                        std::chrono::milliseconds(1);
      wait = std::min(wait, std::max(left, std::chrono::milliseconds(0)));
    }
  }
  const int ready = ::poll(fds, static_cast<nfds_t>(count), static_cast<int>(wait.count()));
  if (ready <= 0) {
    return;
  }
  if ((fds[0].revents & POLLIN) != 0) {
    drainWake();
  }
  if (outputSlot >= 0 && fds[outputSlot].revents != 0 &&
      !readStream(process_.output, ProcessStream::Stdout, ReadChunkBytes)) {
    outputOpen_ = false;
  }
  if (errorSlot >= 0 && fds[errorSlot].revents != 0 &&
      !readStream(process_.error, ProcessStream::Stderr, ReadChunkBytes)) {
    errorOpen_ = false;
  }
}

void ProcessRunner::finish() {
  // What the child wrote before it ended is still in the pipes (a grandchild that holds one open does not make this wait).
  if (outputOpen_) {
    readStream(process_.output, ProcessStream::Stdout, DrainLimitBytes);
  }
  if (errorOpen_) {
    readStream(process_.error, ProcessStream::Stderr, DrainLimitBytes);
  }
  closeFd(process_.input);
  closeFd(process_.output);
  closeFd(process_.error);
  ProcessEvent event;
  event.kind = ProcessEvent::Kind::Exit;
  event.process = process_.id;
  event.timedOut = timedOut_;
  if (WIFSIGNALED(waitStatus_)) {
    event.status = -static_cast<int32_t>(WTERMSIG(waitStatus_));
  } else if (WIFEXITED(waitStatus_)) {
    event.status = static_cast<int32_t>(WEXITSTATUS(waitStatus_));
  }
  deliver(std::move(event));
}

void ProcessRunner::run() {
  // A child that ended before it read its input closes the pipe this thread writes: the write must fail with EPIPE and
  // not end the program with SIGPIPE (where the signal of a write goes to the writing thread, blocking it here covers it;
  // macOS sends it to the process and switches it off per descriptor, in start()).
  sigset_t pipeSignal;
  sigemptyset(&pipeSignal);
  sigaddset(&pipeSignal, SIGPIPE);
  pthread_sigmask(SIG_BLOCK, &pipeSignal, nullptr);
  if (process_.timeout.count() > 0) {
    deadline_ = Clock::now() + process_.timeout;
  }
  for (;;) {
    applyRequests();
    if (reapChild()) {
      break;
    }
    pollOnce();
    if (reapChild()) {
      break;
    }
  }
  finish();
  closeFd(process_.wakeRead);
  closeFd(process_.wakeWrite);
  std::lock_guard<std::mutex> lock(process_.mutex);
  process_.ended = true;
}

} // namespace

ProcessHost::ProcessHost(ProcessSink sink) : sink_(std::move(sink)) {
}

ProcessHost::~ProcessHost() {
  std::map<uint64_t, std::shared_ptr<Process>> all;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    all.swap(processes_);
  }
  for (auto &entry : all) {
    {
      std::lock_guard<std::mutex> lock(entry.second->mutex);
      entry.second->dropped = true;
      entry.second->stopRequested = true;
      entry.second->killNow = true;
    }
    entry.second->wake();
  }
  for (auto &entry : all) {
    entry.second->thread.join();
  }
}

void ProcessHost::reap() {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = processes_.begin(); it != processes_.end();) {
    bool ended = false;
    {
      std::lock_guard<std::mutex> processLock(it->second->mutex);
      ended = it->second->ended;
    }
    if (ended) {
      it->second->thread.join();
      it = processes_.erase(it);
    } else {
      ++it;
    }
  }
}

bool ProcessHost::start(uint64_t id, const ProcessOptions &options, std::string &error) {
  reap();
  if (options.program.empty()) {
    error = "no program";
    return false;
  }
  std::error_code ignored;
  if (!options.workingFolder.empty() &&
      !std::filesystem::is_directory(options.workingFolder, ignored)) {
    error = "the working folder does not exist: " + options.workingFolder;
    return false;
  }
  auto process = std::make_shared<Process>();
  process->id = id;
  process->timeout = options.timeout;
  Pipes pipes;
  pid_t pid = 0;
  {
    // A descriptor made in another thread between its pipe() and its close-on-exec setting would reach this child.
    static std::mutex spawnMutex;
    std::lock_guard<std::mutex> lock(spawnMutex);
    if (!pipes.open()) {
      error = "no pipes";
      return false;
    }
#ifdef F_SETNOSIGPIPE
    ::fcntl(pipes.input[1], F_SETNOSIGPIPE, 1);
    ::fcntl(pipes.wake[1], F_SETNOSIGPIPE, 1);
#endif
    const int spawned = spawnChild(options, pipes, pid);
    if (spawned != 0) {
      error = std::string("the program could not be started: ") + std::strerror(spawned);
      return false;
    }
  }
  process->pid = pid;
  closeFd(pipes.input[0]);
  closeFd(pipes.output[1]);
  closeFd(pipes.error[1]);
  process->input = pipes.input[1];
  process->output = pipes.output[0];
  process->error = pipes.error[0];
  process->wakeRead = pipes.wake[0];
  process->wakeWrite = pipes.wake[1];
  pipes.input[1] = pipes.output[0] = pipes.error[0] = pipes.wake[0] = pipes.wake[1] =
      -1; // the process owns them now
  {
    std::lock_guard<std::mutex> lock(mutex_);
    processes_[id] = process;
  }
  process->thread = std::thread([this, process] {
    ProcessRunner runner(sink_, *process);
    runner.run();
  });
  return true;
}

bool ProcessHost::write(uint64_t id, std::string_view text) {
  std::shared_ptr<Process> process;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = processes_.find(id);
    if (found == processes_.end()) {
      return false;
    }
    process = found->second;
  }
  {
    std::lock_guard<std::mutex> lock(process->mutex);
    if (process->ended || process->stopRequested || process->inputClosed ||
        process->queuedInput.size() + text.size() > MaxQueuedInputBytes) {
      return false;
    }
    process->queuedInput.append(text);
  }
  process->wake();
  return true;
}

bool ProcessHost::closeInput(uint64_t id) {
  std::shared_ptr<Process> process;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = processes_.find(id);
    if (found == processes_.end()) {
      return false;
    }
    process = found->second;
  }
  {
    std::lock_guard<std::mutex> lock(process->mutex);
    if (process->ended || process->stopRequested || process->inputClosed) {
      return false;
    }
    process->inputClosed = true;
  }
  process->wake();
  return true;
}

bool ProcessHost::stop(uint64_t id) {
  std::shared_ptr<Process> process;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = processes_.find(id);
    if (found == processes_.end()) {
      return false;
    }
    process = found->second;
  }
  {
    std::lock_guard<std::mutex> lock(process->mutex);
    process->dropped = true;
    process->stopRequested = true;
  }
  process->wake();
  return true;
}

int32_t ProcessHost::pid(uint64_t id) {
  std::shared_ptr<Process> process;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = processes_.find(id);
    if (found == processes_.end()) {
      return 0;
    }
    process = found->second;
  }
  std::lock_guard<std::mutex> lock(process->mutex);
  if (process->ended) {
    return 0;
  }
  return static_cast<int32_t>(process->pid);
}

void ProcessHost::acknowledge(uint64_t id, size_t bytes) {
  std::shared_ptr<Process> process;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = processes_.find(id);
    if (found == processes_.end()) {
      return;
    }
    process = found->second;
  }
  bool wasFull = false;
  {
    std::lock_guard<std::mutex> lock(process->mutex);
    wasFull = process->undelivered >= MaxUndeliveredBytes;
    process->undelivered = bytes >= process->undelivered ? 0 : process->undelivered - bytes;
  }
  if (wasFull) {
    process->wake();
  }
}

} // namespace primec::ui
