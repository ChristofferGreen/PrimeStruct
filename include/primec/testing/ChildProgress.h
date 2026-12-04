#pragma once

// Runs a child program that prints nothing until it ends and reports its progress to the test watchdog
// (docs/TestWatchdog.md). The wait loop beats each time the child's CPU time has advanced since the last beat: a run
// that is only slow in a loaded gate keeps advancing, a child that hangs or blocks stops advancing and is killed by the
// silence limit. A child that spins forever does advance; the CTest hard cap stays the guard for that.

#include "primec/support/ProgressBeat.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <libproc.h>
#include <mach/mach_time.h>
#include <sys/resource.h>
#endif

namespace primec::testing {

struct ChildRun {
  int exitCode = -1;
  std::string output;
};

#if !defined(_WIN32)

// CPU time in nanoseconds (user plus system) the process `pid` has used so far, or 0 when it cannot be read.
// macOS: proc_pid_rusage; Linux: /proc/<pid>/stat.
inline std::uint64_t childCpuNanoseconds(pid_t pid) {
#if defined(__APPLE__)
  rusage_info_v0 info{};
  if (proc_pid_rusage(pid, RUSAGE_INFO_V0, reinterpret_cast<rusage_info_t *>(&info)) != 0) {
    return 0;
  }
  // The times are in mach absolute time units.
  mach_timebase_info_data_t base{};
  mach_timebase_info(&base);
  const std::uint64_t ticks = info.ri_user_time + info.ri_system_time;
  return base.denom == 0 ? ticks : ticks / base.denom * base.numer;
#else
  std::ifstream stat("/proc/" + std::to_string(pid) + "/stat");
  const std::string text((std::istreambuf_iterator<char>(stat)), std::istreambuf_iterator<char>());
  const std::size_t close = text.rfind(')');
  if (close == std::string::npos) {
    return 0;
  }
  // After the command name: state is field 3, utime and stime are fields 14 and 15.
  std::size_t position = close + 2;
  std::uint64_t total = 0;
  for (int field = 3; field <= 15 && position < text.size(); ++field) {
    const std::size_t end = text.find(' ', position);
    if (field >= 14) {
      total += std::strtoull(text.substr(position, end - position).c_str(), nullptr, 10);
    }
    if (end == std::string::npos) {
      break;
    }
    position = end + 1;
  }
  return total * 1000000000ull / static_cast<std::uint64_t>(sysconf(_SC_CLK_TCK));
#endif
}

// Runs `program` with `args` in the folder `workingDir`, standard output and standard error both written to the file
// `outputPath`, and returns the exit code (-1 when a signal ended it) and what it wrote. Beats once before the start and
// whenever the child's CPU time advanced.
inline ChildRun runChildWithBeats(const std::string &program,
                                  const std::vector<std::string> &args,
                                  const std::string &workingDir,
                                  const std::string &outputPath,
                                  const std::string &label) {
  primec::emitProgressBeat("command: " + label);
  std::vector<char *> argv;
  argv.push_back(const_cast<char *>(program.c_str()));
  for (const std::string &arg : args) {
    argv.push_back(const_cast<char *>(arg.c_str()));
  }
  argv.push_back(nullptr);
  const pid_t pid = fork();
  if (pid == 0) {
    if (chdir(workingDir.c_str()) != 0) {
      _exit(126);
    }
    const int fd = open(outputPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || dup2(fd, 1) < 0 || dup2(fd, 2) < 0) {
      _exit(126);
    }
    execv(program.c_str(), argv.data());
    _exit(127);
  }
  ChildRun run;
  if (pid < 0) {
    return run;
  }
  int status = 0;
  std::uint64_t beatCpu = 0;
  while (true) {
    const pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid) {
      break;
    }
    if (done < 0) {
      status = -1;
      break;
    }
    const std::uint64_t cpu = childCpuNanoseconds(pid);
    if (cpu > beatCpu) {
      beatCpu = cpu;
      primec::emitProgressBeat(label + ": " + std::to_string(cpu / 1000000) + " ms of CPU");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  run.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  std::ifstream file(outputPath, std::ios::binary);
  run.output.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  return run;
}

#endif

} // namespace primec::testing
