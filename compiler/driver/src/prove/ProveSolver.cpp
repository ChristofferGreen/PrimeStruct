#include "ProveSolver.h"

#include <cstdlib>
#include <filesystem>
#include <sstream>

#if defined(__unix__) || defined(__APPLE__)
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
extern char **environ;
#endif

namespace primec::prove {

namespace {

bool isExecutable(const std::filesystem::path &path) {
#if defined(__unix__) || defined(__APPLE__)
  std::error_code ec;
  return std::filesystem::is_regular_file(path, ec) && ::access(path.c_str(), X_OK) == 0;
#else
  (void)path;
  return false;
#endif
}

std::optional<std::string> searchPath(const std::string &name, const std::string &pathVariable) {
  std::stringstream directories(pathVariable);
  std::string directory;
  while (std::getline(directories, directory, ':')) {
    if (directory.empty()) {
      continue;
    }
    const std::filesystem::path candidate = std::filesystem::path(directory) / name;
    if (isExecutable(candidate)) {
      return candidate.string();
    }
  }
  return std::nullopt;
}

SolverInfo describeSolver(const std::string &path) {
  SolverInfo info;
  info.path = path;
  info.name = std::filesystem::path(path).filename().string();
  if (info.name.find("cvc5") != std::string::npos) {
    info.name = "cvc5";
    info.args = {path, "--lang=smt2", "--incremental"};
  } else {
    info.args = {path, "-in", "-smt2"};
  }
  return info;
}

#if defined(__unix__) || defined(__APPLE__)
std::mutex &sigpipeMutex() {
  static std::mutex mutex;
  return mutex;
}
std::mutex &spawnMutex() {
  static std::mutex mutex;
  return mutex;
}
bool setCloseOnExec(int fd) {
  const int flags = ::fcntl(fd, F_GETFD);
  return flags >= 0 && ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
}
size_t sigpipeUsers = 0;
void (*previousSigpipeHandler)(int) = nullptr;

class ScopedIgnoreSigpipe {
public:
  ScopedIgnoreSigpipe() {
    std::lock_guard<std::mutex> lock(sigpipeMutex());
    if (sigpipeUsers == 0) {
      previousSigpipeHandler = std::signal(SIGPIPE, SIG_IGN);
    }
    ++sigpipeUsers;
  }
  ~ScopedIgnoreSigpipe() {
    std::lock_guard<std::mutex> lock(sigpipeMutex());
    --sigpipeUsers;
    if (sigpipeUsers == 0) {
      std::signal(SIGPIPE, previousSigpipeHandler);
      previousSigpipeHandler = nullptr;
    }
  }
  ScopedIgnoreSigpipe(const ScopedIgnoreSigpipe &) = delete;
  ScopedIgnoreSigpipe &operator=(const ScopedIgnoreSigpipe &) = delete;
};
#endif

bool isCanceledSolverError(const std::string &line) {
  if (line.rfind("(error", 0) != 0) {
    return false;
  }
  // Z3 reports resource-limit exhaustion during incremental commands (e.g. `(push 1)`) as an `(error "... canceled")`
  // line rather than returning `unknown`.
  for (const char *suffix : {"push canceled\")",
                             "assert canceled\")",
                             "check-sat canceled\")",
                             "pop canceled\")",
                             ": canceled\")"}) {
    const std::string needle(suffix);
    if (line.size() >= needle.size() &&
        line.compare(line.size() - needle.size(), needle.size(), needle) == 0) {
      return true;
    }
  }
  return false;
}

bool isStackCanceledSolverError(const std::string &line) {
  for (const char *suffix : {"push canceled\")", "pop canceled\")"}) {
    const std::string needle(suffix);
    if (line.size() >= needle.size() &&
        line.compare(line.size() - needle.size(), needle.size(), needle) == 0) {
      return true;
    }
  }
  return false;
}

} // namespace

std::optional<SolverInfo> findSolver(const std::string &requested,
                                     const std::string &pathVariable) {
  if (!requested.empty()) {
    if (requested.find('/') != std::string::npos) {
      return isExecutable(requested) ? std::optional<SolverInfo>(describeSolver(requested))
                                     : std::nullopt;
    }
    const std::optional<std::string> found = searchPath(requested, pathVariable);
    return found.has_value() ? std::optional<SolverInfo>(describeSolver(*found)) : std::nullopt;
  }
  for (const char *name : {"z3", "cvc5"}) {
    if (const std::optional<std::string> found = searchPath(name, pathVariable)) {
      return describeSolver(*found);
    }
  }
  return std::nullopt;
}

bool runSolver(const SolverInfo &solver,
               const std::string &script,
               std::string &output,
               std::string &error) {
#if defined(__unix__) || defined(__APPLE__)
  int toChild[2];
  int fromChild[2];
  pid_t pid = 0;
  int spawned = 0;
  {
    // Serialize pipe creation, FD_CLOEXEC marking, and posix_spawn so concurrent solver invocations
    // never inherit another thread's pipe ends (which would deadlock waiting for EOF).
    std::lock_guard<std::mutex> lock(spawnMutex());
    if (::pipe(toChild) != 0) {
      error = "cannot create a pipe";
      return false;
    }
    if (::pipe(fromChild) != 0) {
      ::close(toChild[0]);
      ::close(toChild[1]);
      error = "cannot create a pipe";
      return false;
    }
    if (!setCloseOnExec(toChild[0]) || !setCloseOnExec(toChild[1]) ||
        !setCloseOnExec(fromChild[0]) || !setCloseOnExec(fromChild[1])) {
      ::close(toChild[0]);
      ::close(toChild[1]);
      ::close(fromChild[0]);
      ::close(fromChild[1]);
      error = "cannot configure pipe descriptors";
      return false;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, toChild[0], 0);
    posix_spawn_file_actions_adddup2(&actions, fromChild[1], 1);
    posix_spawn_file_actions_addclose(&actions, toChild[1]);
    posix_spawn_file_actions_addclose(&actions, fromChild[0]);
    std::vector<char *> argv;
    for (const std::string &arg : solver.args) {
      argv.push_back(const_cast<char *>(arg.c_str()));
    }
    argv.push_back(nullptr);
    spawned = ::posix_spawn(&pid, solver.path.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
  }
  ::close(toChild[0]);
  ::close(fromChild[1]);
  if (spawned != 0) {
    ::close(toChild[1]);
    ::close(fromChild[0]);
    error = "cannot start " + solver.path + ": " + std::strerror(spawned);
    return false;
  }
  // A solver that exits early must not kill this process with SIGPIPE.
  ScopedIgnoreSigpipe ignoreSigpipe;
  // The script goes in from a thread, so a solver that answers while it still reads cannot fill the pipe both ways.
  std::thread writer([&script, fd = toChild[1]]() {
    size_t done = 0;
    while (done < script.size()) {
      const ssize_t n = ::write(fd, script.data() + done, script.size() - done);
      if (n < 0 && errno == EINTR) {
        continue;
      }
      if (n <= 0) {
        break;
      }
      done += static_cast<size_t>(n);
    }
    ::close(fd);
  });
  char buffer[4096];
  for (;;) {
    const ssize_t n = ::read(fromChild[0], buffer, sizeof(buffer));
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      break;
    }
    output.append(buffer, static_cast<size_t>(n));
  }
  ::close(fromChild[0]);
  writer.join();
  int status = 0;
  while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  if (!WIFEXITED(status)) {
    error = solver.path + " did not exit normally";
    return false;
  }
  return true;
#else
  (void)solver;
  (void)script;
  (void)output;
  error = "this build cannot start a solver";
  return false;
#endif
}

std::string solverVersion(const SolverInfo &solver) {
  SolverInfo probe = solver;
  probe.args = {solver.path, "--version"};
  std::string output;
  std::string error;
  if (!runSolver(probe, std::string(), output, error)) {
    return std::string();
  }
  while (!output.empty() &&
         (output.back() == '\n' || output.back() == '\r' || output.back() == ' ')) {
    output.pop_back();
  }
  return output;
}

std::vector<std::string> parseSolverAnswers(const std::string &output, std::string &problem) {
  std::vector<std::string> answers;
  std::stringstream lines(output);
  std::string line;
  bool nextAnswerUnknown = false;
  bool stackCanceled = false;
  while (std::getline(lines, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
      line.pop_back();
    }
    if (line == "sat" || line == "unsat" || line == "unknown") {
      if (stackCanceled || nextAnswerUnknown) {
        answers.push_back("unknown");
        nextAnswerUnknown = false;
      } else {
        answers.push_back(line);
      }
    } else if (isCanceledSolverError(line)) {
      nextAnswerUnknown = true;
      if (isStackCanceledSolverError(line)) {
        stackCanceled = true;
      }
    } else if (!line.empty() && problem.empty() &&
               (line.rfind("(error", 0) == 0 || line == "unsupported")) {
      problem = line;
    }
  }
  return answers;
}

} // namespace primec::prove
