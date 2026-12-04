#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/Hash.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <sstream>

#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"

namespace primec::ir_lowerer {

std::string buildTemplatedTypeName(const std::string &typeName,
                                   const std::string &typeTemplateArg) {
  if (typeTemplateArg.empty()) {
    return trimTemplateTypeText(typeName);
  }
  return trimTemplateTypeText(typeName) + "<" + typeTemplateArg + ">";
}

bool splitTemplateArgs(const std::string &text, std::vector<std::string> &out) {
  out.clear();
  int depth = 0;
  size_t start = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '<') {
      depth++;
      continue;
    }
    if (c == '>') {
      if (depth == 0) {
        return false;
      }
      depth--;
      continue;
    }
    if (c == ',' && depth == 0) {
      out.push_back(trimTemplateTypeText(text.substr(start, i - start)));
      start = i + 1;
    }
  }
  if (depth != 0) {
    return false;
  }
  out.push_back(trimTemplateTypeText(text.substr(start)));
  return true;
}

std::string mangleTemplateTypeArgsSuffix(const std::vector<std::string> &args) {
  std::ostringstream canonical;
  for (size_t index = 0; index < args.size(); ++index) {
    if (index != 0) {
      canonical << ",";
    }
    std::string arg = trimTemplateTypeText(args[index]);
    arg.erase(
        std::remove_if(arg.begin(),
                       arg.end(),
                       [](unsigned char ch) { return std::isspace(ch) != 0; }),
        arg.end());
    canonical << "type:" << arg;
  }

  const std::string canonicalText = canonical.str();
  const uint64_t hash = nameHash(canonicalText);

  std::ostringstream suffix;
  suffix << "__t" << std::hex << hash;
  return suffix.str();
}

bool isResultTemplateTypeBaseName(const std::string &base) {
  const std::string trimmed = trimTemplateTypeText(base);
  return trimmed == "Result" || trimmed == "/std/result/Result" ||
         trimmed == "std/result/Result";
}

bool parseResultTypeName(const std::string &typeName,
                         bool &hasValue,
                         LocalInfo::ValueKind &valueKind,
                         std::string &errorType) {
  std::string base;
  std::string arg;
  if (!splitTemplateTypeName(typeName, base, arg) || !isResultTemplateTypeBaseName(base)) {
    return false;
  }
  std::vector<std::string> args;
  if (!splitTemplateArgs(arg, args)) {
    return false;
  }
  if (args.size() == 1) {
    hasValue = false;
    valueKind = LocalInfo::ValueKind::Unknown;
    errorType = args.front();
    return true;
  }
  if (args.size() == 2) {
    hasValue = true;
    // A Buffer payload is an address: its element kind is not the payload kind, so callers
    // resolve the collection kind from the type text instead.
    std::string payloadBase;
    std::string payloadArgs;
    const bool isBufferPayload =
        splitTemplateTypeName(trimTemplateTypeText(args.front()), payloadBase, payloadArgs) &&
        normalizeCollectionBindingTypeName(payloadBase) == "Buffer";
    valueKind =
        isBufferPayload ? LocalInfo::ValueKind::Unknown : valueKindFromTypeName(args.front());
    errorType = args.back();
    return true;
  }
  return false;
}

} // namespace primec::ir_lowerer
