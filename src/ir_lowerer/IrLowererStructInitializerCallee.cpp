#include "primec/ir_lowerer/IrLowererStructInitializerCallee.h"

#include <array>
#include <string>

#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"

namespace primec::ir_lowerer {

bool matchesGeneratedSpecializedCollectionType(std::string_view path,
                                               std::string_view collectionName,
                                               std::string_view typeName) {
  const std::string typePath = experimentalCollectionTypePath(collectionName, typeName);
  return path.rfind(typePath + "__", 0) == 0;
}

bool isCollectionVectorConstructorPath(std::string path) {
  if (!path.empty() && path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  const std::string prefix = vectorBackingMemberRoot();
  if (path.rfind(prefix, 0) != 0) {
    return false;
  }
  std::string leaf = path.substr(prefix.size());
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  static constexpr std::array<std::string_view, 9> WrapperSuffixes = {
      "New", "Single", "Pair", "Triple", "Quad", "Quint", "Sext", "Sept", "Oct"};
  if (leaf == "vector") {
    return true;
  }
  for (const std::string_view suffix : WrapperSuffixes) {
    if (leaf == collectionWrapperAlias("vector", suffix)) {
      return true;
    }
  }
  return false;
}

bool isCollectionVectorConstructorCallee(const Definition *callee) {
  return callee != nullptr && isCollectionVectorConstructorPath(callee->fullPath);
}

} // namespace primec::ir_lowerer
