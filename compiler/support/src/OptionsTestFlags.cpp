#include "primec/support/OptionsTestFlags.h"

#include "primec/support/Options.h"

#include <cstdlib>

namespace primec {

bool parseTestCountFlag(const std::string &flag, const char *text, Options &out, std::string &error) {
  if (flag == "--prove-solver") {
    out.proveSolver = text;
    return true;
  }
  char *end = nullptr;
  const unsigned long long number = std::strtoull(text, &end, 10);
  const bool isTrials = flag == "--test-trials";
  const bool isRlimit = flag == "--prove-rlimit";
  if (end == text || *end != '\0' || (isTrials && (number == 0 || number > 1000000)) || (isRlimit && number == 0)) {
    error = "invalid value for " + flag + ": " + text;
    return false;
  }
  if (isRlimit) {
    out.proveRlimit = number;
  } else if (isTrials) {
    out.testTrials = static_cast<int>(number);
  } else {
    out.testSeed = number;
  }
  return true;
}

} // namespace primec
