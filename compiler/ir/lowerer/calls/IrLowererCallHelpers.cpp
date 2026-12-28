#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "calls/IrLowererCallHelpers.h"
#include "primec/support/CallNames.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererHirReturnFacts.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include <cstdio>
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

void dropInlinedStatementResult(std::vector<IrInstruction> &instructions, bool calleeReturnsVoid) {
  IrLowererFunctionEmitter emitter(instructions);
  if (!calleeReturnsVoid && emitter.lastOpcode() == IrOpcode::LoadLocal) {
    emitter.emit(IrOpcode::Pop);
  }
}

namespace {
bool isSinglePathSegmentWithPrefix(std::string_view path, std::string_view prefix) {
  return path.rfind(prefix, 0) == 0 && path.size() > prefix.size() &&
         path.find('/', prefix.size()) == std::string_view::npos;
}

bool isGeneratedSinglePathSegmentWithPrefix(std::string_view path, std::string_view prefix) {
  return isSinglePathSegmentWithPrefix(path, prefix) &&
         path.find("__", prefix.size()) != std::string_view::npos;
}

bool isGeneratedStdlibCollectionStructPath(std::string_view path) {
  const std::string experimentalVectorTypePrefix =
      vectorBackingTypePath() + "__";
  const std::string keyValueStorageRoot = keyValueStorageStructRootPath();
  const std::string keyValueStorageTypePrefix = keyValueStorageRoot + "__";
  return isSinglePathSegmentWithPrefix(path, experimentalVectorTypePrefix) ||
         (!keyValueStorageRoot.empty() &&
          isSinglePathSegmentWithPrefix(path, keyValueStorageTypePrefix)) ||
         isSinglePathSegmentWithPrefix(path, collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName)) ||
         isSinglePathSegmentWithPrefix(path, collection_paths::specializedTypePrefix(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName)) ||
         isSinglePathSegmentWithPrefix(path, collection_paths::specializedTypePrefix(collection_paths::kInternalSoaStorageFolder, "SoaFieldView")) ||
         isGeneratedSinglePathSegmentWithPrefix(path, collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, "SoaColumns"));
}

bool resolveCanonicalVectorHelperDefinitionMember(const std::string &path,
                                                  std::string &memberNameOut) {
  memberNameOut.clear();
  const auto *metadata =
      vectorHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return false;
  }
  const std::string_view normalizedPath = trimLeadingSlash(path);
  const std::string_view canonicalRoot = trimLeadingSlash(metadata->canonicalPath);
  if (normalizedPath.size() <= canonicalRoot.size() ||
      normalizedPath.compare(0, canonicalRoot.size(), canonicalRoot) != 0 ||
      normalizedPath[canonicalRoot.size()] != '/') {
    return false;
  }
  std::string memberPath(normalizedPath.substr(canonicalRoot.size() + 1));
  const size_t slash = memberPath.find('/');
  if (slash != std::string::npos) {
    return false;
  }
  const size_t generated = memberPath.find("__");
  if (generated != std::string::npos) {
    memberPath.erase(generated);
  }
  if (memberPath.empty() || memberPath.find('/') != std::string::npos) {
    return false;
  }
  const std::string_view memberName =
      resolveStdlibSurfaceMemberName(*metadata, memberPath);
  if (memberName.empty()) {
    return false;
  }
  memberNameOut.assign(memberName);
  return true;
}

bool isRemovedVectorHelperDefinitionPath(const std::string &path) {
  std::string memberName;
  return resolveCanonicalVectorHelperDefinitionMember(path, memberName) &&
         memberName != "vector";
}

bool resolveKeyValueHelperDefinitionMember(const std::string &path,
                                           std::string &memberNameOut) {
  memberNameOut.clear();
  if (path.find('/') == std::string::npos) {
    return false;
  }
  const auto *metadata =
      keyValueHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return false;
  }
  auto resolve = [&](std::string_view candidate) {
    return resolveStdlibSurfaceMemberName(*metadata, candidate);
  };
  std::string_view memberName = resolve(path);
  if (memberName.empty() && !path.empty() && path.front() == '/') {
    const std::string_view unrootedPath = trimLeadingSlash(path);
    if (unrootedPath.find('/') != std::string_view::npos) {
      memberName = resolve(unrootedPath);
    }
  }
  if (memberName.empty()) {
    return false;
  }
  memberNameOut.assign(memberName);
  return true;
}

bool isRemovedCountFallbackKeyValueHelper(std::string_view helperName) {
  return helperName == "count" || helperName == "contains" ||
         helperName == "tryAt" || helperName == "at" ||
         helperName == "at_unsafe" || helperName == collection_helpers::kCountRef ||
         helperName == collection_helpers::kContainsRef || helperName == collection_helpers::kTryAtRef ||
         helperName == collection_helpers::kAtRef || helperName == collection_helpers::kAtUnsafeRef;
}

bool isArgsPackParam(const HirExprView &param) {
  for (const auto &transform : param.transforms()) {
    if (transform.name == "effects" || transform.name == "capabilities") {
      continue;
    }
    if (isBindingQualifierName(transform.name)) {
      continue;
    }
    if (!transform.arguments.empty()) {
      continue;
    }
    return transform.name == "args";
  }
  return false;
}

bool isEmptyBraceBlockArgument(const HirExprView &arg) {
  return arg.kind() == HirExprKind::Call && arg.name() == "block" && arg.args().empty() &&
         arg.bodyArguments().empty() && arg.hasBodyArguments;
}

} // namespace

BufferBuiltinDispatchResult tryEmitBufferBuiltinDispatchWithLocals(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const std::string &)> &valueKindFromTypeName,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<int32_t(int32_t)> &allocLocalRange,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    std::string &error) {
  const auto result = tryEmitBufferBuiltinCall(expr,
                                               localsIn,
                                               valueKindFromTypeName,
                                               inferExprKind,
                                               allocLocalRange,
                                               allocTempLocal,
                                               emitExpr,
                                               emitInstruction,
                                               error);
  if (result == BufferBuiltinCallEmitResult::Emitted) {
    return BufferBuiltinDispatchResult::Emitted;
  }
  if (result == BufferBuiltinCallEmitResult::Error) {
    return BufferBuiltinDispatchResult::Error;
  }
  return BufferBuiltinDispatchResult::NotHandled;
}

CountMethodFallbackResult tryEmitNonMethodCountFallback(
    const HirExprView &expr,
    const std::function<bool(const HirExprView &)> &isArrayCountCall,
    const std::function<bool(const HirExprView &)> &isStringCountCall,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveMethodCallDefinition,
    const std::function<bool(const HirExprView &, const HirDefinitionView &)>
        &emitInlineDefinitionCall,
    std::string &error,
    std::function<bool(const HirExprView &)> isCollectionAccessReceiverExpr) {
  auto resolveDirectHelperPath = [&]() {
    if (!expr.name().empty() && expr.name().front() == '/') {
      return expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      std::string scoped = expr.namespacePrefix();
      if (!scoped.empty() && scoped.front() != '/') {
        scoped.insert(scoped.begin(), '/');
      }
      return scoped + "/" + expr.name();
    }
    return expr.name();
  };
  auto isExplicitRemovedCountLikeAliasCall = [&](std::string_view helperName) {
    if (expr.kind() != HirExprKind::Call || expr.isMethodCall) {
      return false;
    }
    const std::string directHelperPath = resolveDirectHelperPath();
    auto matchesCollectionRoot = [&](std::string_view collectionName) {
      const std::string unrooted =
          std::string(collectionName) + "/" + std::string(helperName);
      return directHelperPath == unrooted || directHelperPath == "/" + unrooted;
    };
    return matchesCollectionRoot("vector") ||
           matchesCollectionRoot("array") ||
           matchesCollectionRoot("soa");
  };
  auto isExplicitRemovedKeyValueHelperAliasCall = [&]() {
    if (expr.kind() != HirExprKind::Call || expr.isMethodCall) {
      return false;
    }
    const std::string directHelperPath = resolveDirectHelperPath();
    std::string helperName;
    return resolveKeyValueHelperDefinitionMember(directHelperPath, helperName) &&
           isRemovedCountFallbackKeyValueHelper(helperName);
  };
  if (!expr.isMethodCall) {
    const std::string directHelperPath = resolveDirectHelperPath();
    if (directHelperPath.rfind(vectorBackingMemberRoot(), 0) == 0) {
      return CountMethodFallbackResult::NotHandled;
    }
    if (isExplicitRemovedCountLikeAliasCall("count") ||
        isExplicitRemovedCountLikeAliasCall("capacity") ||
        isExplicitRemovedKeyValueHelperAliasCall()) {
      return CountMethodFallbackResult::NotHandled;
    }
  }
  std::string normalizedVectorHelperName;
  std::string normalizedKeyValueHelperName;
  const bool hasVectorHelperAlias = resolveVectorHelperAliasName(expr, normalizedVectorHelperName);
  const bool hasKeyValueHelperAlias = resolveKeyValueHelperAliasName(expr, normalizedKeyValueHelperName);
  if (hasVectorHelperAlias) {
    return CountMethodFallbackResult::NotHandled;
  }
  const bool isCountCall = isUnqualifiedCollectionBuiltinName(expr, "count") ||
                           (hasKeyValueHelperAlias && normalizedKeyValueHelperName == "count");
  const bool isCapacityCall = isUnqualifiedCollectionBuiltinName(expr, "capacity");
  std::string accessName;
  const bool isCollectionAccessCall = getBuiltinArrayAccessName(expr, accessName);
  const bool isAccessCall = isCollectionAccessCall || isSimpleCallName(expr, "get") || isSimpleCallName(expr, "ref");
  const bool isVectorMutatorCall =
      isUnqualifiedCollectionBuiltinName(expr, "push") ||
      isUnqualifiedCollectionBuiltinName(expr, "pop") ||
      isUnqualifiedCollectionBuiltinName(expr, "reserve") ||
      isUnqualifiedCollectionBuiltinName(expr, "clear") ||
      isUnqualifiedCollectionBuiltinName(expr, "remove_at") ||
      isUnqualifiedCollectionBuiltinName(expr, "remove_swap");
  auto expectedVectorMutatorArgCount = [&]() -> size_t {
    if (isUnqualifiedCollectionBuiltinName(expr, "pop") ||
        isUnqualifiedCollectionBuiltinName(expr, "clear")) {
      return 1u;
    }
    return 2u;
  };
  size_t expectedArgCount = 1u;
  if (isAccessCall) {
    expectedArgCount = 2u;
  } else if (isVectorMutatorCall) {
    expectedArgCount = expectedVectorMutatorArgCount();
  }
  if (expr.isMethodCall ||
      (!isCountCall && !isCapacityCall && !isAccessCall && !isVectorMutatorCall) ||
      expr.args().size() != expectedArgCount) {
    return CountMethodFallbackResult::NotHandled;
  }
  // A call of a function of the program that shares a builtin's name is that function, not a collection access.
  if (callsProgramFunctionInHir(expr)) {
    return CountMethodFallbackResult::NotHandled;
  }

  auto hasNamedArgs = [&]() {
    for (const auto &argName : expr.argNames()) {
      if (argName.has_value()) {
        return true;
      }
    }
    return false;
  };
  auto buildMethodExprForReceiverIndex = [&](size_t receiverIndex) {
    HirBuiltExpr methodExpr = expr.toExpr();
    methodExpr.isMethodCall = true;
    methodExpr.markRewritten();
    if (hasVectorHelperAlias) {
      methodExpr.setName(normalizedVectorHelperName);
    } else if (std::string borrowedKeyValueHelperName; resolveBorrowedKeyValueHelperAliasName(methodExpr, borrowedKeyValueHelperName)) {
      methodExpr.setName(borrowedKeyValueHelperName);
    } else if (hasKeyValueHelperAlias) {
      methodExpr.setName(normalizedKeyValueHelperName);
    }
    if (receiverIndex != 0 && receiverIndex < methodExpr.args().size()) {
      std::swap(methodExpr.mutableArgs()[0], methodExpr.mutableArgs()[receiverIndex]);
      if (methodExpr.argNames().size() < methodExpr.args().size()) {
        methodExpr.mutableArgNames().resize(methodExpr.args().size());
      }
      std::swap(methodExpr.mutableArgNames()[0], methodExpr.mutableArgNames()[receiverIndex]);
    }
    return methodExpr;
  };

  std::vector<size_t> receiverIndices;
  auto appendReceiverIndex = [&](size_t index) {
    if (index >= expr.args().size()) {
      return;
    }
    for (size_t existing : receiverIndices) {
      if (existing == index) {
        return;
      }
    }
    receiverIndices.push_back(index);
  };
  const bool hasNamedArgsValue = hasNamedArgs();
  const bool primaryReceiverIsFallbackCandidate =
      expr.args().empty() || !isCollectionAccessReceiverExpr ||
      isCollectionAccessReceiverExpr(expr.args().front());
  if (hasNamedArgsValue) {
    bool hasValuesNamedReceiver = false;
    if (isVectorMutatorCall || isAccessCall) {
      for (size_t i = 0; i < expr.args().size(); ++i) {
        if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
            *expr.argNames()[i] == "values") {
          appendReceiverIndex(i);
          hasValuesNamedReceiver = true;
        }
      }
    }
    if (!hasValuesNamedReceiver) {
      if (primaryReceiverIsFallbackCandidate) {
        appendReceiverIndex(0);
      }
      for (size_t i = 1; i < expr.args().size(); ++i) {
        appendReceiverIndex(i);
      }
    }
  } else {
    if (primaryReceiverIsFallbackCandidate) {
      appendReceiverIndex(0);
    }
  }
  const bool probePositionalReorderedVectorMutatorReceiver =
      isVectorMutatorCall && !hasNamedArgsValue && expr.args().size() > 1 &&
      (expr.args().front().kind() == HirExprKind::Literal ||
       expr.args().front().kind() == HirExprKind::BoolLiteral ||
       expr.args().front().kind() == HirExprKind::FloatLiteral ||
       expr.args().front().kind() == HirExprKind::StringLiteral ||
       expr.args().front().kind() == HirExprKind::Name);
  if (probePositionalReorderedVectorMutatorReceiver) {
    for (size_t i = 1; i < expr.args().size(); ++i) {
      appendReceiverIndex(i);
    }
  }
  const bool probePositionalReorderedAccessReceiver =
      isAccessCall && !hasNamedArgsValue && expr.args().size() > 1 &&
      (expr.args().front().kind() == HirExprKind::Literal ||
       expr.args().front().kind() == HirExprKind::BoolLiteral ||
       expr.args().front().kind() == HirExprKind::FloatLiteral ||
       expr.args().front().kind() == HirExprKind::StringLiteral ||
       (expr.args().front().kind() == HirExprKind::Name &&
        (!isCollectionAccessReceiverExpr || !isCollectionAccessReceiverExpr(expr.args().front()))));
  if (probePositionalReorderedAccessReceiver) {
    for (size_t i = 1; i < expr.args().size(); ++i) {
      appendReceiverIndex(i);
    }
  }
  const bool hasAlternativeCollectionReceiver =
      probePositionalReorderedAccessReceiver && isCollectionAccessReceiverExpr &&
      std::any_of(receiverIndices.begin(), receiverIndices.end(), [&](size_t index) {
        return index > 0 && index < expr.args().size() &&
               isCollectionAccessReceiverExpr(expr.args()[index]);
      });

  const std::string priorError = error;
  auto prefersBuiltinCountFallbackOverShadow = [&](const HirDefinitionView &callee) {
    if (expr.name() != "count" || !expr.namespacePrefix().empty() || expr.args().size() != 1) {
      return false;
    }
    if (callee.fullPath == collection_helpers::kRootedArrayCount) {
      return isArrayCountCall(expr);
    }
    if (callee.fullPath == collection_helpers::kRootedStringCount) {
      return isStringCountCall(expr);
    }
    return false;
  };
  for (size_t receiverIndex : receiverIndices) {
    HirBuiltExpr methodExpr = buildMethodExprForReceiverIndex(receiverIndex);
    HirDefinitionPtr callee = resolveMethodCallDefinition(methodExpr);
    if (hasAlternativeCollectionReceiver && receiverIndex == 0 && callee != nullptr) {
      continue;
    }
    if (callee != nullptr && isRemovedVectorHelperDefinitionPath(callee->fullPath)) {
      error = priorError;
      continue;
    }
    if (callee != nullptr && prefersBuiltinCountFallbackOverShadow(*callee)) {
      error = priorError;
      continue;
    }
    if (callee != nullptr && isAccessCall && isCollectionAccessReceiverExpr &&
        receiverIndex < expr.args().size() &&
        isCollectionAccessReceiverExpr(expr.args()[receiverIndex])) {
      error = priorError;
      continue;
    }
    const auto emitResult = emitResolvedInlineDefinitionCall(
        methodExpr, callee, emitInlineDefinitionCall, error);
    if (emitResult == ResolvedInlineCallResult::Emitted) {
      return CountMethodFallbackResult::Emitted;
    }
    if (emitResult == ResolvedInlineCallResult::Error) {
      return CountMethodFallbackResult::Error;
    }
    error = priorError;
  }
  return CountMethodFallbackResult::NoCallee;
}

bool buildOrderedCallArguments(const HirExprView &callExpr,
                               const HirExprViewRange &params,
                               std::vector<HirExprPtr> &ordered,
                               std::string &error) {
  const std::string callName = callExpr.name().empty() ? "<anonymous>" : callExpr.name();
  ordered.assign(params.size(), nullptr);
  size_t positionalIndex = 0;
  for (size_t i = 0; i < callExpr.args().size(); ++i) {
    if (isEmptyBraceBlockArgument(callExpr.args()[i])) {
      continue;
    }
    if (i < callExpr.argNames().size() && callExpr.argNames()[i].has_value()) {
      const std::string name = *callExpr.argNames()[i];
      size_t index = params.size();
      for (size_t p = 0; p < params.size(); ++p) {
        if (params[p].name() == name) {
          index = p;
          break;
        }
      }
      if (index >= params.size()) {
        error = "unknown named argument: " + name;
        return false;
      }
      if (ordered[index] != nullptr) {
        error = "named argument duplicates parameter: " + name;
        return false;
      }
      ordered[index] = HirExprPtr(callExpr.args()[i]);
      continue;
    }
    while (positionalIndex < ordered.size() && ordered[positionalIndex] != nullptr) {
      ++positionalIndex;
    }
    if (positionalIndex >= ordered.size()) {
      error = "argument count mismatch for " + callName;
      return false;
    }
    ordered[positionalIndex] = HirExprPtr(callExpr.args()[i]);
    ++positionalIndex;
  }

  for (size_t i = 0; i < ordered.size(); ++i) {
    if (ordered[i] != nullptr) {
      continue;
    }
    if (!params[i].args().empty()) {
      ordered[i] = HirExprPtr(params[i].args().front());
      continue;
    }
    error = "argument count mismatch for " + callName;
    return false;
  }
  return true;
}

bool buildOrderedCallArgumentsWithPackedArgs(const HirExprView &callExpr,
                                             const HirExprViewRange &params,
                                             std::vector<HirExprPtr> &ordered,
                                             std::vector<HirExprPtr> &packedArgs,
                                             size_t &packedParamIndex,
                                             std::string &error) {
  const std::string callName = callExpr.name().empty() ? "<anonymous>" : callExpr.name();
  ordered.assign(params.size(), nullptr);
  packedArgs.clear();
  packedParamIndex = params.size();
  if (!params.empty() && isArgsPackParam(params.back())) {
    packedParamIndex = params.size() - 1;
  }

  size_t positionalIndex = 0;
  for (size_t i = 0; i < callExpr.args().size(); ++i) {
    const HirExprView argument = callExpr.args()[i];
    if (isEmptyBraceBlockArgument(argument)) {
      continue;
    }
    if (i < callExpr.argNames().size() && callExpr.argNames()[i].has_value()) {
      const std::string name = *callExpr.argNames()[i];
      size_t index = params.size();
      for (size_t p = 0; p < params.size(); ++p) {
        if (params[p].name() == name) {
          index = p;
          break;
        }
      }
      if (index >= params.size()) {
        error = "unknown named argument: " + name;
        return false;
      }
      if (index == packedParamIndex) {
        error = "named arguments cannot bind variadic parameter: " + name;
        return false;
      }
      if (ordered[index] != nullptr) {
        error = "named argument duplicates parameter: " + name;
        return false;
      }
      ordered[index] = HirExprPtr(argument);
      continue;
    }

    if (argument.isSpread) {
      if (packedParamIndex >= params.size()) {
        error = "spread argument requires variadic parameter";
        return false;
      }
      packedArgs.push_back(HirExprPtr(argument));
      continue;
    }

    while (positionalIndex < params.size() && positionalIndex != packedParamIndex && ordered[positionalIndex] != nullptr) {
      ++positionalIndex;
    }
    if (packedParamIndex < params.size() && positionalIndex >= packedParamIndex) {
      packedArgs.push_back(HirExprPtr(argument));
      continue;
    }
    if (positionalIndex >= params.size()) {
      error = "argument count mismatch for " + callName;
      return false;
    }
    ordered[positionalIndex] = HirExprPtr(argument);
    ++positionalIndex;
  }

  for (size_t i = 0; i < params.size(); ++i) {
    if (i == packedParamIndex) {
      continue;
    }
    if (ordered[i] != nullptr) {
      continue;
    }
    if (!params[i].args().empty()) {
      ordered[i] = HirExprPtr(params[i].args().front());
      continue;
    }
    error = "argument count mismatch for " + callName;
    return false;
  }

  return true;
}

bool definitionHasTransform(const HirDefinitionView &def, const std::string &transformName) {
  for (const auto &transform : def.transforms) {
    if (transform.name == transformName) {
      return true;
    }
  }
  return false;
}

bool isStructConstructorCallShape(const HirExprView &expr) {
  return expr.kind() == HirExprKind::Call && !expr.isMethodCall && !expr.isFieldAccess;
}

bool isStructTransformName(const std::string &name) {
  return name == "struct" || name == "pod" || name == "handle" || name == "gpu_lane" || name == "no_padding" ||
         name == "platform_independent_padding";
}

bool isStructDefinitionWithProduct(const HirDefinitionView &def) {
  if (hasHirPublishedFacts()) {
    if (const auto *typeMetadata = findHirTypeMetadata(def.fullPath); typeMetadata != nullptr) {
      return typeMetadata->category == "struct" || typeMetadata->category == "pod" ||
             typeMetadata->category == "handle" || typeMetadata->category == "gpu_lane";
    }
  }
  return isStructDefinition(def);
}

bool isStructDefinition(const HirDefinitionView &def) {
  if (isGeneratedStdlibCollectionStructPath(def.fullPath)) {
    return true;
  }
  auto hasTypeLikeName = [&]() -> bool {
    if (def.fullPath.empty()) {
      return false;
    }
    const size_t slash = def.fullPath.find_last_of('/');
    const std::string_view name = (slash == std::string::npos) ? std::string_view(def.fullPath)
                                                                : std::string_view(def.fullPath).substr(slash + 1);
    if (name.empty()) {
      return false;
    }
    return std::isupper(static_cast<unsigned char>(name.front())) != 0;
  };
  bool hasStruct = false;
  bool hasReturn = false;
  for (const auto &transform : def.transforms) {
    if (transform.name == "sum") {
      return false;
    }
    if (transform.name == "return" || transform.name == "namespace") {
      hasReturn = true;
    }
    if (isStructTransformName(transform.name)) {
      hasStruct = true;
    }
  }
  if (hasStruct) {
    return true;
  }
  if (hasReturn || !def.parameters.empty() || def.hasReturnStatement || def.returnExpr.has_value()) {
    return false;
  }
  if (def.statements.empty()) {
    return hasTypeLikeName();
  }
  for (const auto &stmt : def.statements) {
    if (!stmt.isBinding) {
      return false;
    }
  }
  return true;
}

bool isStructHelperDefinition(const HirDefinitionView &def,
                              const std::unordered_set<std::string> &structNames,
                              std::string &parentStructPathOut) {
  parentStructPathOut.clear();
  if (structNames.count(def.fullPath) > 0) {
    return false;
  }
  const size_t slash = def.fullPath.find_last_of('/');
  if (slash == std::string::npos || slash == 0) {
    return false;
  }
  const std::string helperName = def.fullPath.substr(slash + 1);
  const bool isLifecycleHelper = helperName == "Create" || helperName == "Destroy" ||
                                 helperName == "Copy" || helperName == "Move" ||
                                 helperName == "CreateStack" ||
                                 helperName == "DestroyStack" ||
                                 helperName == "CreateHeap" ||
                                 helperName == "DestroyHeap" ||
                                 helperName == "CreateBuffer" ||
                                 helperName == "DestroyBuffer";
  if (!def.isNested && !isLifecycleHelper) {
    return false;
  }
  const std::string parent = def.fullPath.substr(0, slash);
  if (structNames.count(parent) == 0) {
    return false;
  }
  parentStructPathOut = parent;
  return true;
}

HirBuiltExpr makeStructHelperThisParam(const std::string &structPath, bool isMutable) {
  HirBuiltExpr param;
  param.setKind(HirExprKind::Name);
  param.isBinding = true;
  param.setName("this");
  HirBuiltTransform typeTransform;
  typeTransform.name = "Reference";
  typeTransform.templateArgs.push_back(structPath);
  param.mutableTransforms().push_back(std::move(typeTransform));
  if (isMutable) {
    HirBuiltTransform mutTransform;
    mutTransform.name = "mut";
    param.mutableTransforms().push_back(std::move(mutTransform));
  }
  return param;
}

bool isStaticFieldBinding(const HirExprView &expr) {
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "static") {
      return true;
    }
  }
  return false;
}

bool collectInstanceStructFieldParams(const HirDefinitionView &structDef,
                                      HirParameterList &paramsOut,
                                      std::string &error) {
  paramsOut.clear();
  paramsOut.reserve(structDef.statements.size());
  for (const auto &param : structDef.statements) {
    if (!param.isBinding) {
      error = "struct definitions may only contain field bindings: " + structDef.fullPath;
      return false;
    }
    if (isStaticFieldBinding(param)) {
      continue;
    }
    paramsOut.push_back(param);
  }
  return true;
}

bool buildInlineCallParameterList(const HirDefinitionView &callee,
                                  const std::unordered_set<std::string> &structNames,
                                  HirParameterList &paramsOut,
                                  std::string &error) {
  paramsOut.clear();
  if (isStructDefinition(callee)) {
    return collectInstanceStructFieldParams(callee, paramsOut, error);
  }

  std::string helperParent;
  if (!isStructHelperDefinition(callee, structNames, helperParent) ||
      definitionHasTransform(callee, "static")) {
    paramsOut.assign(callee.parameters);
    return true;
  }

  paramsOut.reserve(callee.parameters.size() + 1);
  const bool isMutable = definitionHasTransform(callee, "mut");
  const HirExprView *thisParam =
      scopedBuiltView("helper-this|" + helperParent + (isMutable ? "|mut" : "|const"),
                      [&] { return makeStructHelperThisParam(helperParent, isMutable); });
  if (thisParam != nullptr) {
    paramsOut.push_back(*thisParam);
  } else {
    paramsOut.pushBuilt(makeStructHelperThisParam(helperParent, isMutable));
  }
  for (const auto &param : callee.parameters) {
    paramsOut.push_back(param);
  }
  return true;
}

bool buildInlineCallOrderedArguments(const HirExprView &callExpr,
                                     const HirDefinitionView &callee,
                                     const std::unordered_set<std::string> &structNames,
                                     const LocalMap &callerLocals,
                                     HirParameterList &paramsOut,
                                     std::vector<HirExprPtr> &orderedArgsOut,
                                     std::vector<HirExprPtr> &packedArgsOut,
                                     size_t &packedParamIndexOut,
                                     std::string &error) {
  if (!buildInlineCallParameterList(callee, structNames, paramsOut, error)) {
    return false;
  }
  if (callExpr.isMethodCall && !callExpr.args().empty()) {
    const HirExprView receiver = callExpr.args().front();
    if (receiver.kind() == HirExprKind::Name &&
        callerLocals.find(receiver.name()) == callerLocals.end()) {
      const size_t methodSlash = callee.fullPath.find_last_of('/');
      if (methodSlash != std::string::npos && methodSlash > 0) {
        const std::string receiverPath = callee.fullPath.substr(0, methodSlash);
        const size_t receiverSlash = receiverPath.find_last_of('/');
        const std::string receiverTypeName =
            receiverSlash == std::string::npos ? receiverPath : receiverPath.substr(receiverSlash + 1);
        if (receiverTypeName == receiver.name()) {
          HirBuiltExpr trimmedCallExpr = callExpr.toExpr();
          trimmedCallExpr.mutableArgs().erase(trimmedCallExpr.args().begin());
          if (!trimmedCallExpr.argNames().empty()) {
            trimmedCallExpr.mutableArgNames().erase(trimmedCallExpr.argNames().begin());
          }
          return buildOrderedCallArgumentsWithPackedArgs(
              trimmedCallExpr, paramsOut, orderedArgsOut, packedArgsOut, packedParamIndexOut, error);
        }
      }
    }
  }
  return buildOrderedCallArgumentsWithPackedArgs(
      callExpr, paramsOut, orderedArgsOut, packedArgsOut, packedParamIndexOut, error);
}

std::string
resolveDefinitionNamespacePrefix(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                 const std::string &definitionPath) {
  HirDefinitionPtr definition = resolveDefinitionByPath(defMap, definitionPath);
  if (definition == nullptr) {
    return "";
  }
  return definition->namespacePrefix;
}

HirDefinitionPtr
resolveDefinitionByPath(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                        const std::string &definitionPath) {
  auto defIt = defMap.find(definitionPath);
  if (defIt == defMap.end()) {
    return nullptr;
  }
  return defIt->second;
}

} // namespace primec::ir_lowerer
