#include "IrForeignLink.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace primec {
namespace {

std::set<std::string> splitList(const std::string &text) {
  std::set<std::string> parts;
  size_t start = 0;
  while (start <= text.size()) {
    const size_t end = text.find(',', start);
    const size_t stop = end == std::string::npos ? text.size() : end;
    if (stop > start) {
      parts.insert(text.substr(start, stop - start));
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return parts;
}

std::string mergedList(const std::string &a, const std::string &b) {
  std::set<std::string> parts = splitList(a);
  const std::set<std::string> more = splitList(b);
  parts.insert(more.begin(), more.end());
  std::string out;
  for (const std::string &part : parts) {
    out += out.empty() ? "" : ",";
    out += part;
  }
  return out;
}

} // namespace

std::string foreignSignatureText(const IrForeignImport &import) {
  std::string text = "(";
  for (size_t i = 0; i < import.parameters.size(); ++i) {
    text += (i == 0 ? "" : ", ");
    text += irForeignValueKindName(import.parameters[i]);
    if (i < import.parameterPointees.size() && !import.parameterPointees[i].empty()) {
      text += "<" + import.parameterPointees[i] + ">";
    }
  }
  return text + ") -> " + irForeignValueKindName(import.returnKind);
}

bool sameForeignFunction(const IrForeignImport &a, const IrForeignImport &b) {
  auto pointees = [](const IrForeignImport &import) {
    std::vector<std::string> list = import.parameterPointees;
    list.resize(import.parameters.size());
    return list;
  };
  return a.abi == b.abi && a.symbol == b.symbol && a.threading == b.threading &&
         a.parameters == b.parameters && pointees(a) == pointees(b) && a.returnKind == b.returnKind;
}

bool mergeForeignImports(IrModule &module,
                         const IrModule &library,
                         const std::vector<bool> *used,
                         std::vector<size_t> &map,
                         std::string &error) {
  std::map<std::pair<std::string, std::string>, size_t> byName;
  for (size_t index = 0; index < module.foreignImports.size(); ++index) {
    byName.emplace(
        std::make_pair(module.foreignImports[index].abi, module.foreignImports[index].symbol),
        index);
  }
  for (size_t at = 0; at < library.foreignImports.size(); ++at) {
    const IrForeignImport &import = library.foreignImports[at];
    if (used != nullptr && !(*used)[at]) {
      map.push_back(ForeignNotMerged);
      continue;
    }
    const auto key = std::make_pair(import.abi, import.symbol);
    const auto found = byName.find(key);
    if (found == byName.end()) {
      byName.emplace(key, module.foreignImports.size());
      map.push_back(module.foreignImports.size());
      module.foreignImports.push_back(import);
      continue;
    }
    IrForeignImport &existing = module.foreignImports[found->second];
    if (!sameForeignFunction(existing, import)) {
      std::string first = foreignSignatureText(existing);
      std::string second = foreignSignatureText(import);
      if (second < first) {
        std::swap(first, second);
      }
      error = "foreign import " + import.symbol + " (abi " + import.abi +
              ") has two signatures: " + first + " and " + second;
      return false;
    }
    existing.lib = mergedList(existing.lib, import.lib);
    existing.header = mergedList(existing.header, import.header);
    map.push_back(found->second);
  }
  return true;
}

} // namespace primec
