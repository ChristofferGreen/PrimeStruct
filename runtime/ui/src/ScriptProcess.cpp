// Runs a script in its own process (runtime/ui/include/primec/ui/ScriptRunner.h).

#include "primec/ui/ScriptRunner.h"

#include "primec/support/ChildCpuTime.h"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <mutex>
#include <poll.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char **environ;

struct PsScriptRun {
  std::string name;
  std::string text;
  std::string stdlibDir;
  std::string runner;
  PsScriptOutput output = nullptr;
  PsScriptFinished finished = nullptr;
  void *user = nullptr;
  std::atomic<bool> stopRequested{false};
  // Grows with every sign of life (ps_script_progress); `started` is set once the runner says the script itself runs.
  std::atomic<uint64_t> progress{0};
  std::atomic<bool> started{false};
  // The runner's pid, or 0 once it can no longer be signalled. Every kill holds pidMutex, and the worker clears the pid
  // under it before it reaps the child, so a signal never reaches a pid the system may already have reused.
  std::mutex pidMutex;
  pid_t pid = 0;
  std::thread worker;
};

namespace {

std::mutex errorMutex;
std::string lastError;

void setError(std::string text) {
  std::lock_guard<std::mutex> lock(errorMutex);
  lastError = std::move(text);
}

// Where the runner executable is: PRIMESTRUCT_SCRIPT_RUNNER, then PrimeScriptRunner beside the library or program this code
// is in (the bundle's Contents/MacOS), then the build tree's copy (development and tests).
std::string findRunner() {
  if (const char *fromEnv = std::getenv("PRIMESTRUCT_SCRIPT_RUNNER"); fromEnv != nullptr && *fromEnv != '\0') {
    return fromEnv;
  }
  Dl_info info{};
  if (dladdr(reinterpret_cast<void *>(&ps_script_start), &info) != 0 && info.dli_fname != nullptr) {
    const std::filesystem::path beside = std::filesystem::path(info.dli_fname).parent_path() / "PrimeScriptRunner";
    std::error_code ignored;
    if (std::filesystem::exists(beside, ignored)) {
      return beside.string();
    }
  }
#ifdef PRIMESTRUCT_SCRIPT_RUNNER_BUILD_PATH
  {
    std::error_code ignored;
    if (std::filesystem::exists(PRIMESTRUCT_SCRIPT_RUNNER_BUILD_PATH, ignored)) {
      return PRIMESTRUCT_SCRIPT_RUNNER_BUILD_PATH;
    }
  }
#endif
  return {};
}

void emit(PsScriptRun &run, const std::string &text) {
  if (!text.empty() && run.output != nullptr) {
    run.output(1, text.data(), text.size(), run.user);
  }
}

void finish(PsScriptRun &run, int status, int exitCode) {
  if (run.finished != nullptr) {
    run.finished(status, exitCode, run.user);
  }
}

bool writeAll(int fd, const std::string &text) {
  size_t done = 0;
  while (done < text.size()) {
    const ssize_t wrote = ::write(fd, text.data() + done, text.size() - done);
    if (wrote < 0) {
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    done += static_cast<size_t>(wrote);
  }
  return true;
}

// The descriptor number the runner finds its beat pipe under.
constexpr int BeatDescriptor = 3;

// Counts one beat line of the runner; "script: running" says its compile is over.
void noteBeat(PsScriptRun &run, const std::string &line) {
  if (line == "script: running") {
    run.started.store(true);
  }
  run.progress.fetch_add(1);
}

// Reads the runner's output and beats until its output ends. Every output chunk and beat is progress; while the script
// is being compiled, a stretch in which the runner's CPU time advanced is progress too (a compile of seconds of CPU is
// slow on a busy machine, not stuck), and once the script runs only output and beats are, so a script that never prints
// is told from one that is slow to start.
void watchRunner(PsScriptRun &run, pid_t pid, int outputFd, int beatFd) {
  char buffer[4096];
  std::string beatLine;
  uint64_t cpuSeen = 0;
  bool beatsOpen = true;
  for (;;) {
    pollfd fds[2] = {{outputFd, POLLIN, 0}, {beatsOpen ? beatFd : -1, POLLIN, 0}};
    const int ready = ::poll(fds, 2, 250);
    if (ready < 0 && errno != EINTR) {
      break;
    }
    if (ready > 0 && (fds[1].revents & (POLLIN | POLLHUP)) != 0) {
      const ssize_t got = ::read(beatFd, buffer, sizeof(buffer));
      if (got > 0) {
        for (ssize_t i = 0; i < got; ++i) {
          if (buffer[i] == '\n') {
            noteBeat(run, beatLine);
            beatLine.clear();
          } else {
            beatLine.push_back(buffer[i]);
          }
        }
      } else if (got == 0) {
        beatsOpen = false;
      }
    }
    if (ready <= 0 && !run.started.load()) {
      const uint64_t cpu = primec::childCpuNanoseconds(pid);
      if (cpu > cpuSeen) {
        cpuSeen = cpu;
        run.progress.fetch_add(1);
      }
    }
    if (ready > 0 && (fds[0].revents & (POLLIN | POLLHUP)) != 0) {
      const ssize_t got = ::read(outputFd, buffer, sizeof(buffer));
      if (got > 0) {
        run.progress.fetch_add(1);
        if (run.output != nullptr) {
          run.output(1, buffer, static_cast<size_t>(got), run.user);
        }
      } else if (got == 0 || errno != EINTR) {
        break;
      }
    }
  }
}

void execute(PsScriptRun &run) {
  // A runner that ended before it read its input (stopped at once, or one that failed to start up) closes the pipe
  // this thread writes; the write must then fail with EPIPE and not end the whole program with SIGPIPE. Where the
  // signal of a write goes to the writing thread, blocking it here covers it and leaves the program's other threads
  // alone; macOS sends it to the process, and switches it off per descriptor instead (F_SETNOSIGPIPE below).
  sigset_t pipeSignal;
  sigemptyset(&pipeSignal);
  sigaddset(&pipeSignal, SIGPIPE);
  pthread_sigmask(SIG_BLOCK, &pipeSignal, nullptr);
  int toChild[2] = {-1, -1};
  int fromChild[2] = {-1, -1};
  int beats[2] = {-1, -1};
  if (::pipe(toChild) != 0 || ::pipe(fromChild) != 0 || ::pipe(beats) != 0) {
    emit(run, "The script could not be started: no pipe.\n");
    finish(run, 1, 0);
    return;
  }
  // The runner's progress beats (compiler/support/include/primec/support/ProgressBeat.h) arrive on a pipe of their own, as the descriptor
  // BeatDescriptor in the runner. Its write end does not block the runner: a beat that finds the pipe full is dropped.
  ::fcntl(beats[1], F_SETFL, ::fcntl(beats[1], F_GETFL) | O_NONBLOCK);
  for (const int fd : {toChild[0], toChild[1], fromChild[0], fromChild[1], beats[0], beats[1]}) {
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
#ifdef F_SETNOSIGPIPE
  ::fcntl(toChild[1], F_SETNOSIGPIPE, 1);
#endif
  // The runner's stdin is the text, and its stdout and stderr are one pipe, so the output stays in program order. The
  // standard stdlib location is passed through the environment.
  std::vector<std::string> environment;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
    if (std::strncmp(*entry, "PRIMESTRUCT_BEAT_FD=", 20) !=
        0) { // the run's own beat pipe replaces a watchdog's
      environment.emplace_back(*entry);
    }
  }
  environment.push_back("PRIMESTRUCT_BEAT_FD=" + std::to_string(BeatDescriptor));
  if (!run.stdlibDir.empty()) {
    environment.push_back("PRIMESTRUCT_STDLIB=" + run.stdlibDir);
  }
  std::vector<char *> envp;
  for (std::string &entry : environment) {
    envp.push_back(entry.data());
  }
  envp.push_back(nullptr);
  std::vector<std::string> arguments = {run.runner, "--script-host", run.name};
  std::vector<char *> argv;
  for (std::string &argument : arguments) {
    argv.push_back(argument.data());
  }
  argv.push_back(nullptr);

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, toChild[0], 0);
  posix_spawn_file_actions_adddup2(&actions, fromChild[1], 1);
  posix_spawn_file_actions_adddup2(&actions, fromChild[1], 2);
  posix_spawn_file_actions_adddup2(&actions, beats[1], BeatDescriptor);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, run.runner.c_str(), &actions, nullptr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&actions);
  ::close(toChild[0]);
  ::close(fromChild[1]);
  ::close(beats[1]);
  if (spawned != 0) {
    ::close(toChild[1]);
    ::close(fromChild[0]);
    ::close(beats[0]);
    emit(run, std::string("The script could not be started: ") + std::strerror(spawned) + ".\n");
    finish(run, 1, 0);
    return;
  }
  {
    std::lock_guard<std::mutex> lock(run.pidMutex);
    run.pid = pid;
    if (run.stopRequested.load()) {
      ::kill(pid, SIGTERM); // stopped before it was running
    }
  }
  // The runner reads all of its input before it runs anything, so writing it first cannot block on its output. A
  // failed write means the runner is gone; how it ended is reported below.
  writeAll(toChild[1], run.text);
  ::close(toChild[1]);

  watchRunner(run, pid, fromChild[0], beats[0]);
  ::close(beats[0]);
  ::close(fromChild[0]);
  // Wait for the child to end without reaping it: it stays a zombie, so its pid is still its own. The pid is cleared
  // under the lock that stop signals under, and only then reaped.
  siginfo_t ended;
  while (::waitid(P_PID, static_cast<id_t>(pid), &ended, WEXITED | WNOWAIT) < 0 && errno == EINTR) {
  }
  {
    std::lock_guard<std::mutex> lock(run.pidMutex);
    run.pid = 0;
  }
  int waitStatus = 0;
  while (::waitpid(pid, &waitStatus, 0) < 0 && errno == EINTR) {
  }
  if (WIFSIGNALED(waitStatus)) {
    if (run.stopRequested.load()) {
      emit(run, "[stopped]\n");
      finish(run, 2, 0);
    } else {
      emit(run, "[the script's process ended with signal " + std::to_string(WTERMSIG(waitStatus)) + "]\n");
      finish(run, 1, 0);
    }
    return;
  }
  const int code = WIFEXITED(waitStatus) ? WEXITSTATUS(waitStatus) : -1;
  if (code != 0 && run.stopRequested.load()) {
    emit(run, "[stopped]\n"); // a runner that answers the stop by exiting is stopped, whatever its code
    finish(run, 2, 0);
    return;
  }
  if (code != 0) {
    emit(run, "[the script runner exited with code " + std::to_string(code) + "]\n");
    finish(run, 1, code);
    return;
  }
  finish(run, run.stopRequested.load() ? 2 : 0, 0);
}

} // namespace

extern "C" {

PsScriptRun *ps_script_start(const char *name, const char *text, const char *stdlibDir, PsScriptOutput output,
                             PsScriptFinished finished, void *user) {
  const std::string runner = findRunner();
  if (runner.empty()) {
    setError("PrimeScriptRunner was not found (it belongs beside the program, or set PRIMESTRUCT_SCRIPT_RUNNER)");
    return nullptr;
  }
  auto *run = new PsScriptRun;
  run->name = name != nullptr ? name : "script.prime";
  run->text = text != nullptr ? text : "";
  run->stdlibDir = stdlibDir != nullptr ? stdlibDir : "";
  run->runner = runner;
  run->output = output;
  run->finished = finished;
  run->user = user;
  run->worker = std::thread([run] { execute(*run); });
  return run;
}

uint64_t ps_script_progress(const PsScriptRun *run) {
  return run != nullptr ? run->progress.load() : 0;
}

void ps_script_stop(PsScriptRun *run) {
  if (run == nullptr) {
    return;
  }
  run->stopRequested.store(true);
  std::lock_guard<std::mutex> lock(run->pidMutex);
  if (run->pid > 0) {
    ::kill(run->pid, SIGTERM);
  }
}

void ps_script_release(PsScriptRun *run) {
  if (run == nullptr) {
    return;
  }
  ps_script_stop(run);
  // A process that ignores SIGTERM is ended for good after a moment, so the join cannot hang.
  std::thread escalator([run] {
    const auto running = [run] {
      std::lock_guard<std::mutex> lock(run->pidMutex);
      return run->pid > 0;
    };
    for (int i = 0; i < 30 && running(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::lock_guard<std::mutex> lock(run->pidMutex);
    if (run->pid > 0) {
      ::kill(run->pid, SIGKILL);
    }
  });
  run->worker.join();
  escalator.join();
  delete run;
}

const char *ps_script_last_error(void) {
  static thread_local std::string copy;
  std::lock_guard<std::mutex> lock(errorMutex);
  copy = lastError;
  return copy.c_str();
}

} // extern "C"
