#include "primec/backend/IrToOptCppEmitter.h"

#include <algorithm>
#include <string>
#include <vector>

namespace primec {

std::string optCppForeignStructHeaders(const IrModule &module) {
  std::vector<std::string> headers;
  for (const auto &check : module.foreignStructChecks) {
    if (std::find(headers.begin(), headers.end(), check.header) == headers.end()) {
      headers.push_back(check.header);
    }
  }
  if (headers.empty()) {
    return "";
  }
  std::string out = "#include <cstddef>\n";
  for (const auto &header : headers) {
    out += "#include \"" + header + "\"\n";
  }
  return out;
}

std::string optCppForeignStructAsserts(const IrModule &module) {
  std::string out;
  for (const auto &check : module.foreignStructChecks) {
    const std::string name = check.cName;
    const std::string where = "layout(c) struct " + name + " differs from " + check.header + ": ";
    out += "static_assert(sizeof(" + name + ") == " + std::to_string(check.sizeBytes) + ", \"" + where +
           "sizeof must be " + std::to_string(check.sizeBytes) + "\");\n";
    out += "static_assert(alignof(" + name + ") == " + std::to_string(check.alignmentBytes) + ", \"" + where +
           "alignof must be " + std::to_string(check.alignmentBytes) + "\");\n";
    for (const auto &field : check.fields) {
      out += "static_assert(offsetof(" + name + ", " + field.first + ") == " + std::to_string(field.second) +
             ", \"" + where + "offset of " + field.first + " must be " + std::to_string(field.second) + "\");\n";
    }
  }
  return out;
}

} // namespace primec
