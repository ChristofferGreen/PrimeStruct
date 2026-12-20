#include "structs/IrLowererStructInitializerCallee.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <array>
#include <string>

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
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

bool isCollectionVectorConstructorCallee(HirDefinitionPtr callee) {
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

bool resolveStructInitializerSurface(const HirExprView &stmt,
                                     const HirExprView &init,
                                     std::string initStruct,
                                     const StructInitializerServices &services,
                                     HirDefinitionPtr &initCallee,
                                     LocalInfo &info,
                                     std::string &error) {
  const auto adoptCallee = [&](const HirDefinitionView &callee) {
    initStruct = callee.fullPath;
    info.structTypeName = structTypeNameAfterInitializer(info.structTypeName, callee.fullPath);
  };
  if (initCallee != nullptr) {
    if (init.isBraceConstructor && isStructDefinition(*initCallee)) {
      adoptCallee(*initCallee);
    } else if (initStruct.empty()) {
      initStruct = inferStructReturnPathFromDefinition(
          initCallee->fullPath,
          services.structNames,
          [&](const std::string &typeName, const std::string &namespacePrefix) {
            std::string structPathOut;
            return services.resolveStructTypeName(typeName, namespacePrefix, structPathOut)
                       ? structPathOut
                       : std::string{};
          },
          services.resolveExprPath,
          services.defMap);
    }
  }
  if (initCallee == nullptr && init.kind() == HirExprKind::Call && !init.isFieldAccess &&
      init.isBraceConstructor && !initStruct.empty()) {
    const auto initDefIt = services.defMap.find(initStruct);
    if (initDefIt != services.defMap.end() && initDefIt->second != nullptr &&
        isStructDefinition(*initDefIt->second)) {
      initCallee = initDefIt->second;
      adoptCallee(*initCallee);
    }
  }
  if (!info.structTypeName.empty() &&
      (info.structTypeName == vectorBackingTypePath() ||
       matchesGeneratedSpecializedCollectionType(info.structTypeName, "vector", "Vector")) &&
      (isCollectionVectorConstructorCallee(initCallee) || [&]() {
        std::string collectionName;
        return getBuiltinCollectionName(init, collectionName) && collectionName == "vector";
      }())) {
    initStruct = info.structTypeName;
  }
  if (!initStruct.empty() && initStruct != info.structTypeName) {
    error = "struct binding initializer type mismatch on " + stmt.name();
    return false;
  }
  return true;
}

void registerOwnedStructLocal(
    LowerSetupStageState &setupStage,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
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
