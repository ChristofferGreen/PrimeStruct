#pragma once

// CPU time a child process has used, for code that decides whether a child is still making progress
// (docs/guides/TestWatchdog.md: a slow child keeps advancing, a hung one stops).

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#if !defined(_WIN32)
#include <sys/types.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <libproc.h>
#include <mach/mach_time.h>
#include <sys/resource.h>
#endif

namespace primec {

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

#endif

} // namespace primec
