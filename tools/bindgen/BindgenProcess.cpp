#include "BindgenProcess.h"

#include <cerrno>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>

#include <thread>
#else
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#endif

namespace primec_bindgen {

#if defined(_WIN32)

namespace {

std::string quoteWindowsArg(const std::string &arg) {
  if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
    return arg;
  }
  std::string out;
  out.push_back('"');
  size_t backslashes = 0;
  for (char c : arg) {
    if (c == '\\') {
      ++backslashes;
    } else if (c == '"') {
      out.append(backslashes * 2 + 1, '\\');
      out.push_back('"');
      backslashes = 0;
    } else {
      out.append(backslashes, '\\');
      backslashes = 0;
      out.push_back(c);
    }
  }
  out.append(backslashes * 2, '\\');
  out.push_back('"');
  return out;
}

void drainHandle(HANDLE handle, std::string &out) {
  char buffer[4096];
  DWORD bytesRead = 0;
  while (ReadFile(handle, buffer, static_cast<DWORD>(sizeof(buffer)), &bytesRead, nullptr) &&
         bytesRead > 0) {
    out.append(buffer, bytesRead);
  }
}

} // namespace

bool runProcess(const std::vector<std::string> &args, bool mergeStderr, ProcessResult &result) {
  result = {};
  if (args.empty()) {
    result.errorOutput = "no command specified";
    return false;
  }

  SECURITY_ATTRIBUTES sa = {};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;

  HANDLE nullIn = CreateFileA("NUL",
                              GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &sa,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL,
                              nullptr);
  if (nullIn == INVALID_HANDLE_VALUE) {
    result.errorOutput = "failed to open NUL for stdin";
    return false;
  }

  HANDLE outRead = nullptr;
  HANDLE outWrite = nullptr;
  if (!CreatePipe(&outRead, &outWrite, &sa, 0)) {
    CloseHandle(nullIn);
    result.errorOutput = "failed to create stdout pipe";
    return false;
  }
  SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

  HANDLE errRead = nullptr;
  HANDLE errWrite = nullptr;
  if (!mergeStderr) {
    if (!CreatePipe(&errRead, &errWrite, &sa, 0)) {
      CloseHandle(nullIn);
      CloseHandle(outRead);
      CloseHandle(outWrite);
      result.errorOutput = "failed to create stderr pipe";
      return false;
    }
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);
  }

  std::string cmdLine;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      cmdLine.push_back(' ');
    }
    cmdLine += quoteWindowsArg(args[i]);
  }

  STARTUPINFOA si = {};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nullIn;
  si.hStdOutput = outWrite;
  si.hStdError = mergeStderr ? outWrite : errWrite;

  PROCESS_INFORMATION pi = {};
  const BOOL ok = CreateProcessA(
      nullptr, cmdLine.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);
  CloseHandle(nullIn);
  CloseHandle(outWrite);
  if (errWrite != nullptr) {
    CloseHandle(errWrite);
  }
  if (!ok) {
    CloseHandle(outRead);
    if (errRead != nullptr) {
      CloseHandle(errRead);
    }
    result.errorOutput = "failed to spawn process: " + args[0];
    return false;
  }

  if (mergeStderr) {
    drainHandle(outRead, result.output);
  } else {
    std::thread errThread([&]() { drainHandle(errRead, result.errorOutput); });
    drainHandle(outRead, result.output);
    errThread.join();
    CloseHandle(errRead);
  }
  CloseHandle(outRead);

  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD exitCode = 0;
  if (GetExitCodeProcess(pi.hProcess, &exitCode)) {
    result.exitCode = static_cast<int>(exitCode);
  } else {
    result.exitCode = -1;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

#else

namespace {

bool readFdChunk(int fd, std::string &out) {
  char buffer[4096];
  for (;;) {
    const ssize_t n = ::read(fd, buffer, sizeof(buffer));
    if (n > 0) {
      out.append(buffer, static_cast<size_t>(n));
      return true;
    }
    if (n == 0) {
      return false;
    }
    if (errno != EINTR) {
      return false;
    }
  }
}

void drainSingleFd(int fd, std::string &out) {
  while (readFdChunk(fd, out)) {
  }
}

void drainTwoFds(int fd1, std::string &out1, int fd2, std::string &out2) {
  struct pollfd fds[2];
  fds[0].fd = fd1;
  fds[0].events = POLLIN;
  fds[1].fd = fd2;
  fds[1].events = POLLIN;
  while (fds[0].fd >= 0 || fds[1].fd >= 0) {
    const int ready = ::poll(fds, 2, -1);
    if (ready < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (fds[0].fd >= 0 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
      if (!readFdChunk(fds[0].fd, out1)) {
        fds[0].fd = -1;
      }
    }
    if (fds[1].fd >= 0 && (fds[1].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
      if (!readFdChunk(fds[1].fd, out2)) {
        fds[1].fd = -1;
      }
    }
  }
}

} // namespace

bool runProcess(const std::vector<std::string> &args, bool mergeStderr, ProcessResult &result) {
  result = {};
  if (args.empty()) {
    result.errorOutput = "no command specified";
    return false;
  }

  int outPipe[2] = {-1, -1};
  if (::pipe(outPipe) != 0) {
    result.errorOutput = std::strerror(errno);
    return false;
  }

  int errPipe[2] = {-1, -1};
  if (!mergeStderr && ::pipe(errPipe) != 0) {
    const int savedErr = errno;
    ::close(outPipe[0]);
    ::close(outPipe[1]);
    result.errorOutput = std::strerror(savedErr);
    return false;
  }

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, outPipe[1], STDOUT_FILENO);
  posix_spawn_file_actions_addclose(&actions, outPipe[0]);
  posix_spawn_file_actions_addclose(&actions, outPipe[1]);
  if (mergeStderr) {
    posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
  } else {
    posix_spawn_file_actions_adddup2(&actions, errPipe[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, errPipe[0]);
    posix_spawn_file_actions_addclose(&actions, errPipe[1]);
  }

  std::vector<char *> argv;
  argv.reserve(args.size() + 1);
  for (const std::string &arg : args) {
    argv.push_back(const_cast<char *>(arg.c_str()));
  }
  argv.push_back(nullptr);

  pid_t pid = -1;
  const int spawnStatus =
      ::posix_spawnp(&pid, args[0].c_str(), &actions, nullptr, argv.data(), environ);
  posix_spawn_file_actions_destroy(&actions);

  ::close(outPipe[1]);
  if (!mergeStderr) {
    ::close(errPipe[1]);
  }

  if (spawnStatus != 0) {
    ::close(outPipe[0]);
    if (!mergeStderr) {
      ::close(errPipe[0]);
    }
    result.errorOutput = std::strerror(spawnStatus);
    return false;
  }

  if (mergeStderr) {
    drainSingleFd(outPipe[0], result.output);
    ::close(outPipe[0]);
  } else {
    drainTwoFds(outPipe[0], result.output, errPipe[0], result.errorOutput);
    ::close(outPipe[0]);
    ::close(errPipe[0]);
  }

  int status = 0;
  pid_t waited = -1;
  do {
    waited = ::waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);

  if (waited == pid && WIFEXITED(status)) {
    result.exitCode = WEXITSTATUS(status);
  } else {
    result.exitCode = -1;
  }
  return true;
}

#endif

} // namespace primec_bindgen
