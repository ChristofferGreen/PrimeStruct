#include "primec/support/OptionsProveFlags.h"

#include "primec/support/Options.h"

#include <cerrno>
#include <cstdlib>
#include <limits>
#include <string_view>

namespace primec {
namespace {

bool isAsciiDigits(std::string_view text) {
  if (text.empty()) {
    return false;
  }
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
  }
  return true;
}

bool parseUnsignedValue(std::string_view text, unsigned long long &out) {
  if (!isAsciiDigits(text)) {
    return false;
  }
  const std::string copy(text);
  errno = 0;
  char *end = nullptr;
  const unsigned long long number = std::strtoull(copy.c_str(), &end, 10);
  if (errno == ERANGE || end == copy.c_str() || *end != '\0') {
    return false;
  }
  out = number;
  return true;
}

bool readFlagValue(const std::string &arg,
                   std::string_view flag,
                   int argc,
                   char **argv,
                   int &index,
                   std::string &value,
                   std::string &error) {
  if (arg == flag) {
    if (index + 1 >= argc) {
      error = std::string(flag) + " requires a value";
      return false;
    }
    value = argv[++index];
    return true;
  }
  if (arg.size() > flag.size() && arg.compare(0, flag.size(), flag) == 0 &&
      arg[flag.size()] == '=') {
    value = arg.substr(flag.size() + 1);
    return true;
  }
  return false;
}

bool matchesFlag(const std::string &arg, std::string_view flag) {
  return arg == flag || (arg.size() > flag.size() && arg.compare(0, flag.size(), flag) == 0 &&
                         arg[flag.size()] == '=');
}

} // namespace

ProveFlagResult parseProveFlag(
    const std::string &arg, int argc, char **argv, int &index, Options &out, std::string &error) {
  if (matchesFlag(arg, "--prove-solver")) {
    std::string value;
    if (!readFlagValue(arg, "--prove-solver", argc, argv, index, value, error)) {
      return ProveFlagResult::Error;
    }
    out.proveSolver = std::move(value);
    return ProveFlagResult::Consumed;
  }
  if (matchesFlag(arg, "--prove-rlimit")) {
    std::string value;
    if (!readFlagValue(arg, "--prove-rlimit", argc, argv, index, value, error)) {
      return ProveFlagResult::Error;
    }
    unsigned long long number = 0;
    if (!parseUnsignedValue(value, number) || number == 0) {
      error = "invalid value for --prove-rlimit: " + value;
      return ProveFlagResult::Error;
    }
    out.proveRlimit = number;
    return ProveFlagResult::Consumed;
  }
  if (matchesFlag(arg, "--prove-jobs")) {
    std::string value;
    if (!readFlagValue(arg, "--prove-jobs", argc, argv, index, value, error)) {
      return ProveFlagResult::Error;
    }
    unsigned long long number = 0;
    if (!parseUnsignedValue(value, number) ||
        number > static_cast<unsigned long long>(std::numeric_limits<uint32_t>::max())) {
      error = "invalid value for --prove-jobs: " + value + " (expected non-negative integer)";
      return ProveFlagResult::Error;
    }
    out.proveJobs = static_cast<uint32_t>(number);
    return ProveFlagResult::Consumed;
  }
  return ProveFlagResult::NotProveFlag;
}

} // namespace primec
