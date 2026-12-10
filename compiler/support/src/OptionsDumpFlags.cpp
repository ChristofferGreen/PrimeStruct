#include "primec/support/OptionsDumpFlags.h"

#include "primec/support/Options.h"

namespace primec {

// A decimal number from 0 that fits an int.
bool parseDumpInstance(const std::string &text, int &out) {
  if (text.empty() || text.size() > 9 ||
      text.find_first_not_of("0123456789") != std::string::npos) {
    return false;
  }
  out = std::stoi(text);
  return true;
}

// `--dump-definition` and `--dump-instance` filter the listings of `ast-semantic` and `ir-lowered` only.
bool validateDumpDefinitionFlags(const Options &out, std::string &error) {
  const bool filtered = out.dumpStage == "ast-semantic" || out.dumpStage == "ast_semantic" ||
                        out.dumpStage == "ir-lowered" || out.dumpStage == "ir_lowered";
  if (out.dumpInstance >= 0 && out.dumpDefinition.empty()) {
    error = "--dump-instance requires --dump-definition";
    return false;
  }
  if (out.dumpDefinition.empty()) {
    return true;
  }
  if (out.dumpDefinition[0] != '/') {
    error = "--dump-definition expects a definition path that starts with /: " + out.dumpDefinition;
    return false;
  }
  if (out.dumpStage.empty()) {
    error = "--dump-definition requires --dump-stage ast-semantic or ir-lowered";
    return false;
  }
  if (!filtered) {
    error = "--dump-definition does not filter --dump-stage " + out.dumpStage +
            " (it filters ast-semantic and ir-lowered)";
    return false;
  }
  return true;
}

} // namespace primec
