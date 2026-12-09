#include "primec/ir_lowerer/IrLowererStructInitializerCallee.h"

#include <array>
#include <string>

#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/TypeText.h"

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

std::string structTypeNameAfterInitializer(const std::string &declaredTypeName,
                                           const std::string &calleeFullPath) {
  if (declaredTypeName.empty() || declaredTypeName.front() == '/') {
    return declaredTypeName;
  }
  const size_t leafOffset = calleeFullPath.find_last_of('/');
  const std::string calleeSurface =
      leafOffset == std::string::npos ? calleeFullPath : calleeFullPath.substr(leafOffset + 1);
  return trimTemplateTypeText(declaredTypeName) == calleeSurface ? calleeFullPath
                                                                 : declaredTypeName;
}

void registerOwnedStructLocal(
    LowerSetupStageState &setupStage,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<int32_t()> &allocTempLocal,
    LocalInfo &ownedInfo) {
  if (setupStage.fileScopeStack.empty() ||
      !structNeedsDestroyHelpers(
          ownedInfo.structTypeName,
          [&](const std::string &path) { return findStackDestroyHelper(defMap, path); },
          resolveStructSlotLayout)) {
    return;
  }
  ownedInfo.dropFlagLocal = allocTempLocal();
  emitSetI32Local(setupStage.function.instructions, ownedInfo.dropFlagLocal, 1);
  setupStage.addScopeDrop({ownedInfo.index, ownedInfo.dropFlagLocal, ownedInfo.structTypeName});
}

} // namespace primec::ir_lowerer
