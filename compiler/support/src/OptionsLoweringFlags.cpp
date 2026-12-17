#include "primec/support/OptionsLoweringFlags.h"

#include "primec/support/Options.h"

namespace primec {

bool parseLoweringFlag(const std::string &arg, Options &out) {
  if (arg == "--ir-inline") {
    out.inlineIrCalls = true;
    return true;
  }
  if (arg == "--c-layout-structs") {
    out.cLayoutStructs = true;
    return true;
  }
  return false;
}

} // namespace primec
