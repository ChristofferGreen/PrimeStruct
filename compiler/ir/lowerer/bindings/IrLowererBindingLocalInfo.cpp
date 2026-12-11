#include "bindings/IrLowererBindingLocalInfo.h"

#include <functional>
#include <string>
#include <vector>

#include "primec/support/StdlibCollectionPaths.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "bindings/IrLowererBindingTypeHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

// `Result<T, E>` -> `T`.
bool extractDeclaredResultValueType(const std::string &typeText, std::string &valueTypeOut) {
  valueTypeOut.clear();
  std::string base;
  std::string argList;
  std::vector<std::string> args;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argList) ||
      normalizeCollectionBindingTypeName(base) != "Result" || !splitTemplateArgs(argList, args) ||
      args.size() != 2) {
    return false;
  }
  valueTypeOut = trimTemplateTypeText(args.front());
  return true;
}

// The struct a declared `Result<T, E>` holds as its value, when `T` is a struct or one of the known error types.
void assignDeclaredResultStructType(LocalInfo &info,
                                    const std::string &namespacePrefix,
                                    const ResolveStructTypeNameFn &resolveStructTypeName,
                                    const std::string &typeText) {
  if (!info.resultHasValue || info.resultValueCollectionKind != LocalInfo::Kind::Value) {
    return;
  }
  std::string structPath;
  const std::string normalizedTypeText = trimTemplateTypeText(typeText);
  if (resolveStructTypeName(normalizedTypeText, namespacePrefix, structPath)) {
    info.resultValueStructType = std::move(structPath);
    info.resultValueKind = LocalInfo::ValueKind::Unknown;
  } else if (normalizedTypeText == "ContainerError" ||
             normalizedTypeText == primec::collection_helpers::kCanonicalContainerErrorType) {
    info.resultValueStructType = primec::collection_helpers::kCanonicalContainerErrorType;
    info.resultValueKind = LocalInfo::ValueKind::Unknown;
  } else if (normalizedTypeText == "ImageError" || normalizedTypeText == "/std/image/ImageError") {
    info.resultValueStructType = "/std/image/ImageError";
    info.resultValueKind = LocalInfo::ValueKind::Unknown;
  } else if (normalizedTypeText == "GfxError" || normalizedTypeText == "/std/gfx/GfxError" ||
             normalizedTypeText == "/std/gfx/experimental/GfxError") {
    info.resultValueStructType = normalizedTypeText == "/std/gfx/experimental/GfxError"
                                     ? "/std/gfx/experimental/GfxError"
                                     : "/std/gfx/GfxError";
    info.resultValueKind = LocalInfo::ValueKind::Unknown;
  }
}

void assignDeclaredResultFileHandle(LocalInfo &info, const std::string &typeText) {
  std::string base;
  std::string arg;
  info.resultValueIsFileHandle = info.resultHasValue &&
                                 splitTemplateTypeName(trimTemplateTypeText(typeText), base, arg) &&
                                 normalizeCollectionBindingTypeName(base) == "File";
}

void assignDeclaredResultCollection(LocalInfo &info, const std::string &typeText) {
  info.resultValueCollectionKind = LocalInfo::Kind::Value;
  info.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
  if (!info.resultHasValue) {
    return;
  }
  resolveSupportedResultCollectionType(
      typeText, info.resultValueCollectionKind, info.resultValueKind, &info.resultValueMapKeyKind);
}

// A local with no declared type whose initializer is a call that returns a `Result` is a result.
bool inferResultFromInitializer(const BindingLocalInfoInput &in,
                                const BindingLocalInfoServices &services,
                                LocalInfo &info) {
  std::string &error = services.error;
  const auto &callResolutionAdapters = services.callResolutionAdapters;
  const auto &hasExplicitBindingTypeTransform = services.hasExplicitBindingTypeTransform;
  const auto &resolveMethodCallDefinition = services.resolveMethodCallDefinition;
  const auto &resolveDefinitionCall = services.resolveDefinitionCall;
  const auto &getReturnInfo = services.getReturnInfo;
  const auto &inferExprKind = services.inferExprKind;
  const bool semanticLocalAutoBinding = in.semanticLocalAutoBinding;
  const Expr &stmt = in.stmt;
  const Expr &init = in.init;
  const LocalMap &localsIn = in.localsIn;
  if (!semanticLocalAutoBinding && !hasExplicitBindingTypeTransform(stmt) &&
      info.kind == LocalInfo::Kind::Value) {
    ResultExprInfo inferredResultInfo;
    if (resolveResultExprInfoFromLocals(
            init,
            localsIn,
            [&](const Expr &callExpr, const LocalMap &callLocals) {
              return resolveMethodCallDefinition(callExpr, callLocals);
            },
            [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
            [&](const std::string &path, ReturnInfo &infoOut) {
              return getReturnInfo(path, infoOut);
            },
            [&](const Expr &valueExpr, const LocalMap &valueLocals) {
              return inferExprKind(valueExpr, valueLocals);
            },
            inferredResultInfo,
            callResolutionAdapters.semanticProgram,
            &callResolutionAdapters.semanticProductTargets.semanticIndex,
            &error) &&
        inferredResultInfo.isResult) {
      info.isResult = true;
      info.resultHasValue = inferredResultInfo.hasValue;
      info.resultValueKind = inferredResultInfo.valueKind;
      info.resultValueCollectionKind = inferredResultInfo.valueCollectionKind;
      info.resultValueMapKeyKind = inferredResultInfo.valueMapKeyKind;
      info.resultValueIsFileHandle = inferredResultInfo.valueIsFileHandle;
      info.resultValueStructType = inferredResultInfo.valueStructType;
      info.resultErrorType = inferredResultInfo.errorType;
      info.valueKind =
          info.resultHasValue ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
    } else if (!error.empty()) {
      return false;
    }
  }
  return true;
}

// A local with no declared type whose initializer is a file handle: a name that is one, `File<T>(...)`, or a
// `try` of a result that holds one.
bool inferFileHandleFromInitializer(const BindingLocalInfoInput &in,
                                    const BindingLocalInfoServices &services,
                                    LocalInfo &info) {
  std::string &error = services.error;
  const auto &callResolutionAdapters = services.callResolutionAdapters;
  const auto &hasExplicitBindingTypeTransform = services.hasExplicitBindingTypeTransform;
  const auto &resolveMethodCallDefinition = services.resolveMethodCallDefinition;
  const auto &resolveDefinitionCall = services.resolveDefinitionCall;
  const auto &getReturnInfo = services.getReturnInfo;
  const auto &inferExprKind = services.inferExprKind;
  const bool semanticLocalAutoBinding = in.semanticLocalAutoBinding;
  const Expr &stmt = in.stmt;
  const Expr &init = in.init;
  const LocalMap &localsIn = in.localsIn;
  if (semanticLocalAutoBinding || hasExplicitBindingTypeTransform(stmt) ||
      info.kind != LocalInfo::Kind::Value || info.isResult || info.isFileHandle) {
    return true;
  }
  if (init.kind() == Expr::Kind::Name) {
    auto existing = localsIn.find(init.name());
    if (existing != localsIn.end() && existing->second.isFileHandle) {
      info.isFileHandle = true;
      info.valueKind = LocalInfo::ValueKind::Int64;
    }
    return true;
  }
  if (isFileHandleCall(init) && init.templateArgs().size() == 1) {
    info.isFileHandle = true;
    info.valueKind = LocalInfo::ValueKind::Int64;
    return true;
  }
  if (!(init.kind() == Expr::Kind::Call && !init.isMethodCall && isSimpleCallName(init, "try") &&
        init.args().size() == 1)) {
    return true;
  }
  ResultExprInfo inferredTryResultInfo;
  if (!resolveResultExprInfoFromLocals(
          init.args().front(),
          localsIn,
          [&](const Expr &callExpr, const LocalMap &callLocals) {
            return resolveMethodCallDefinition(callExpr, callLocals);
          },
          [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
          [&](const std::string &path, ReturnInfo &infoOut) {
            return getReturnInfo(path, infoOut);
          },
          [&](const Expr &valueExpr, const LocalMap &valueLocals) {
            return inferExprKind(valueExpr, valueLocals);
          },
          inferredTryResultInfo,
          callResolutionAdapters.semanticProgram,
          &callResolutionAdapters.semanticProductTargets.semanticIndex,
          &error) ||
      !inferredTryResultInfo.isResult || !inferredTryResultInfo.hasValue ||
      !inferredTryResultInfo.valueIsFileHandle) {
    if (!error.empty()) {
      return false;
    }
    return true;
  }
  info.isFileHandle = true;
  info.valueKind = LocalInfo::ValueKind::Int64;
  return true;
}

// A `soa<T>` local: declared, bound from a soa name, or initialized by a soa constructor.
void inferSoaVector(const BindingLocalInfoInput &in,
                    const BindingLocalInfoServices &,
                    LocalInfo &info) {
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  const Expr &init = in.init;
  const LocalMap &localsIn = in.localsIn;
  for (const auto &transform : bindingTypeExprRef.transforms()) {
    if (normalizeCollectionBindingTypeName(transform.name) == "soa") {
      info.isSoaVector = true;
      break;
    }
  }
  if (!info.isSoaVector && init.kind() == Expr::Kind::Name) {
    auto existing = localsIn.find(init.name());
    if (existing != localsIn.end() && existing->second.isSoaVector) {
      info.isSoaVector = true;
    }
  }
  if (!info.isSoaVector && init.kind() == Expr::Kind::Call) {
    std::string collection;
    if (getBuiltinCollectionName(init, collection) && collection == "soa") {
      info.isSoaVector = true;
    }
  }
}

// A `Reference` or `Pointer` to a specialized map type takes that map's key and value kinds.
void applySpecializedWrappedMapBindingInfo(const BindingLocalInfoInput &in,
                                           const BindingLocalInfoServices &services,
                                           LocalInfo &info) {
  const auto &resolveDefinitionCall = services.resolveDefinitionCall;
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  if ((info.kind != LocalInfo::Kind::Reference && info.kind != LocalInfo::Kind::Pointer) ||
      hasKeyValueKinds(info)) {
    return;
  }
  for (const auto &transform : bindingTypeExprRef.transforms()) {
    if ((info.kind == LocalInfo::Kind::Reference && transform.name != "Reference") ||
        (info.kind == LocalInfo::Kind::Pointer && transform.name != "Pointer") ||
        transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string targetType =
        ir_lowerer::unwrapTopLevelUninitializedTypeText(transform.templateArgs.front());
    LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
    LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
    if (!ir_lowerer::resolveSpecializedExperimentalMapTypeKindsForBindingType(
            targetType,
            [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
            keyKind,
            valueKind)) {
      continue;
    }
    info.keyValueKeyKind = keyKind;
    info.keyValueValueKind = valueKind;
    info.valueKind = valueKind;
    if (info.structTypeName.empty()) {
      ir_lowerer::resolveSpecializedKeyValueStorageStructPathForBindingType(targetType,
                                                                            info.structTypeName);
    }
    return;
  }
}

// A local declared with one of the known error types is that struct.
void assignErrorStructFromTransforms(const BindingLocalInfoInput &in,
                                     const BindingLocalInfoServices &,
                                     LocalInfo &info) {
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  if (info.kind == LocalInfo::Kind::Value && info.structTypeName.empty()) {
    for (const auto &transform : bindingTypeExprRef.transforms()) {
      if (transform.name == "effects" || transform.name == "capabilities" ||
          isBindingQualifierName(transform.name) || !transform.arguments.empty()) {
        continue;
      }
      if (transform.name == "ImageError" || transform.name == "/std/image/ImageError") {
        info.errorTypeName = "ImageError";
        info.errorHelperNamespacePath = "/std/image/ImageError";
        info.structTypeName = "/std/image/ImageError";
      } else if (transform.name == "ContainerError" ||
                 transform.name == primec::collection_helpers::kCanonicalContainerErrorType) {
        info.errorTypeName = "ContainerError";
        info.errorHelperNamespacePath = primec::collection_helpers::kCanonicalContainerErrorType;
        info.structTypeName = primec::collection_helpers::kCanonicalContainerErrorType;
      } else if (transform.name == "GfxError" || transform.name == "/std/gfx/GfxError" ||
                 transform.name == "/std/gfx/experimental/GfxError") {
        info.errorTypeName = "GfxError";
        info.errorHelperNamespacePath = transform.name == "/std/gfx/experimental/GfxError"
                                            ? "/std/gfx/experimental/GfxError"
                                            : "/std/gfx/GfxError";
        info.structTypeName = info.errorHelperNamespacePath;
      }
      break;
    }
  }
}

// A value local without a struct type takes the one the semantic product recorded for it.
void assignStructFromSemanticBindingFact(const BindingLocalInfoInput &in,
                                         const BindingLocalInfoServices &services,
                                         LocalInfo &info) {
  const auto &callResolutionAdapters = services.callResolutionAdapters;
  const auto &resolveStructTypeName = services.resolveStructTypeName;
  const auto &valueKindFromTypeName = services.valueKindFromTypeName;
  const Expr &stmt = in.stmt;
  if (info.kind == LocalInfo::Kind::Value && info.structTypeName.empty() &&
      callResolutionAdapters.semanticProgram != nullptr && stmt.semanticNodeId != 0) {
    if (const SemanticProgramBindingFact *bindingFact = findSemanticProductBindingFact(
            callResolutionAdapters.semanticProductTargets.semanticIndex, stmt);
        bindingFact != nullptr) {
      std::string semanticTypeText;
      if (bindingFact->bindingTypeTextId != InvalidSymbolId) {
        semanticTypeText = std::string(semanticProgramResolveCallTargetString(
            *callResolutionAdapters.semanticProgram, bindingFact->bindingTypeTextId));
      }
      if (semanticTypeText.empty()) {
        semanticTypeText = bindingFact->bindingTypeText;
      }
      semanticTypeText = trimTemplateTypeText(semanticTypeText);
      if (!semanticTypeText.empty() &&
          valueKindFromTypeName(semanticTypeText) == LocalInfo::ValueKind::Unknown) {
        std::string base;
        std::string argText;
        if (splitSemanticTypeRef(callResolutionAdapters.semanticProgram,
                                 bindingFact->bindingTypeId,
                                 semanticTypeText,
                                 base,
                                 argText)) {
          const std::string normalizedBase =
              normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
          if (normalizedBase == "Pointer" || normalizedBase == "Reference") {
            semanticTypeText = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(argText));
          } else if (normalizedBase == "array" || normalizedBase == "vector" ||
                     normalizedBase == "map" || normalizedBase == "soa" ||
                     normalizedBase == "Buffer" || normalizedBase == "Result" ||
                     normalizedBase == "File") {
            semanticTypeText.clear();
          }
        }
        if (!semanticTypeText.empty()) {
          std::string resolvedStructPath;
          if (resolveStructTypeName(semanticTypeText, stmt.namespacePrefix(), resolvedStructPath)) {
            info.structTypeName = std::move(resolvedStructPath);
          } else if (semanticTypeText.front() == '/') {
            info.structTypeName = semanticTypeText;
          }
        }
      }
    }
  }
}

// Whether a reference or pointer local targets uninitialized storage: declared so, bound from such a
// local, or initialized by a pointer memory intrinsic.
void inferUninitializedStorageTarget(const BindingLocalInfoInput &in,
                                     const BindingLocalInfoServices &,
                                     LocalInfo &info) {
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  const Expr &init = in.init;
  const LocalMap &localsIn = in.localsIn;
  for (const auto &transform : bindingTypeExprRef.transforms()) {
    if ((transform.name == "Reference" || transform.name == "Pointer") &&
        transform.templateArgs.size() == 1) {
      std::string targetType;
      if (ir_lowerer::extractTopLevelUninitializedTypeText(transform.templateArgs.front(),
                                                           targetType)) {
        info.targetsUninitializedStorage = true;
        break;
      }
    }
  }
  if (!info.targetsUninitializedStorage && init.kind() == Expr::Kind::Name) {
    auto existing = localsIn.find(init.name());
    if (existing != localsIn.end() && (existing->second.kind == LocalInfo::Kind::Pointer ||
                                       existing->second.kind == LocalInfo::Kind::Reference)) {
      info.targetsUninitializedStorage = existing->second.targetsUninitializedStorage;
    }
  }
  if (!info.targetsUninitializedStorage && isPointerMemoryIntrinsicCall(init)) {
    info.targetsUninitializedStorage =
        inferPointerMemoryIntrinsicTargetsUninitializedStorage(init, localsIn);
  }
}

// A pointer or reference local without a struct type takes the pointee struct of its initializer.
void inferPointerInfoStructType(const BindingLocalInfoInput &in,
                                const BindingLocalInfoServices &services,
                                LocalInfo &info) {
  const auto &resolveStructTypeName = services.resolveStructTypeName;
  const Expr &init = in.init;
  const LocalMap &localsIn = in.localsIn;
  if ((info.kind == LocalInfo::Kind::Pointer || info.kind == LocalInfo::Kind::Reference) &&
      info.structTypeName.empty()) {
    std::function<std::string(const Expr &)> inferPointerStructType =
        [&](const Expr &exprIn) -> std::string {
      if (exprIn.kind() == Expr::Kind::Name) {
        auto localIt = localsIn.find(exprIn.name());
        if (localIt == localsIn.end()) {
          return "";
        }
        if (localIt->second.kind == LocalInfo::Kind::Pointer ||
            localIt->second.kind == LocalInfo::Kind::Reference) {
          return localIt->second.structTypeName;
        }
        return "";
      }
      if (exprIn.kind() != Expr::Kind::Call) {
        return "";
      }
      std::string memoryBuiltin;
      if (getBuiltinMemoryName(exprIn, memoryBuiltin)) {
        if (memoryBuiltin == "alloc" && exprIn.templateArgs().size() == 1) {
          const std::string targetType =
              ir_lowerer::unwrapTopLevelUninitializedTypeText(exprIn.templateArgs().front());
          std::string resolvedStruct;
          if (resolveStructTypeName(targetType, exprIn.namespacePrefix(), resolvedStruct)) {
            return resolvedStruct;
          }
          return "";
        }
        if (memoryBuiltin == "realloc" && exprIn.args().size() == 2) {
          return inferPointerStructType(exprIn.args().front());
        }
      }
      std::string builtinName;
      if (getBuiltinOperatorName(exprIn, builtinName) &&
          (builtinName == "plus" || builtinName == "minus") && exprIn.args().size() == 2) {
        return inferPointerStructType(exprIn.args().front());
      }
      if (isSimpleCallName(exprIn, "location") && exprIn.args().size() == 1) {
        if (exprIn.args().front().kind() != Expr::Kind::Name) {
          return "";
        }
        auto localIt = localsIn.find(exprIn.args().front().name());
        return localIt == localsIn.end() ? "" : localIt->second.structTypeName;
      }
      return "";
    };
    info.structTypeName = inferPointerStructType(init);
  }
}

// A value local without a struct type takes the struct its initializer builds; else a comparison is bool.
void inferValueStructPath(const BindingLocalInfoInput &in,
                          const BindingLocalInfoServices &services,
                          LocalInfo &info) {
  const auto &inferStructExprPath = services.inferStructExprPath;
  const Expr &init = in.init;
  const LocalMap &localsIn = in.localsIn;
  if (info.kind == LocalInfo::Kind::Value && info.structTypeName.empty()) {
    std::string inferredStruct = inferStructExprPath(init, localsIn);
    if (!inferredStruct.empty()) {
      info.structTypeName = inferredStruct;
    } else if (info.valueKind == LocalInfo::ValueKind::Unknown) {
      std::string builtinComparison;
      if (getBuiltinComparisonName(init, builtinComparison)) {
        info.valueKind = LocalInfo::ValueKind::Bool;
      } else {
        info.valueKind = LocalInfo::ValueKind::Int32;
      }
    }
  }
  if (info.kind == LocalInfo::Kind::Value && !info.structTypeName.empty()) {
    info.valueKind = LocalInfo::ValueKind::Int64;
  }
}

// The declared type of the binding sets file handles, error structs, results and wrapped results.
void applyDeclaredTypeTransforms(const BindingLocalInfoInput &in,
                                 const BindingLocalInfoServices &services,
                                 LocalInfo &info) {
  const auto &resolveStructTypeName = services.resolveStructTypeName;
  const auto &valueKindFromTypeName = services.valueKindFromTypeName;
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  const Expr &stmt = in.stmt;
  for (const auto &transform : bindingTypeExprRef.transforms()) {
    if (normalizeCollectionBindingTypeName(transform.name) == "File") {
      info.isFileHandle = true;
      info.valueKind = LocalInfo::ValueKind::Int64;
    } else if (transform.name == "ContainerError" ||
               transform.name == primec::collection_helpers::kCanonicalContainerErrorType) {
      info.structTypeName = primec::collection_helpers::kCanonicalContainerErrorType;
      info.valueKind = LocalInfo::ValueKind::Int64;
    } else if (transform.name == "ImageError" || transform.name == "/std/image/ImageError") {
      info.structTypeName = "/std/image/ImageError";
      info.valueKind = LocalInfo::ValueKind::Int64;
    } else if (transform.name == "GfxError" || transform.name == "/std/gfx/GfxError" ||
               transform.name == "/std/gfx/experimental/GfxError") {
      info.structTypeName = transform.name == "/std/gfx/experimental/GfxError"
                                ? "/std/gfx/experimental/GfxError"
                                : "/std/gfx/GfxError";
      info.valueKind = LocalInfo::ValueKind::Int64;
    } else if (isResultTemplateTypeBaseName(transform.name) ||
               normalizeCollectionBindingTypeName(transform.name) == "Result") {
      info.isResult = true;
      info.resultHasValue = (transform.templateArgs.size() == 2);
      info.resultValueKind = LocalInfo::ValueKind::Unknown;
      info.resultValueCollectionKind = LocalInfo::Kind::Value;
      info.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
      if (info.resultHasValue && !transform.templateArgs.empty()) {
        assignDeclaredResultCollection(info, transform.templateArgs.front());
        if (info.resultValueCollectionKind == LocalInfo::Kind::Value) {
          info.resultValueKind = valueKindFromTypeName(transform.templateArgs.front());
        }
        assignDeclaredResultFileHandle(info, transform.templateArgs.front());
        if (info.resultValueIsFileHandle) {
          info.resultValueKind = LocalInfo::ValueKind::Int64;
        }
        assignDeclaredResultStructType(
            info, stmt.namespacePrefix(), resolveStructTypeName, transform.templateArgs.front());
      }
      info.valueKind =
          info.resultHasValue ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
      if (!transform.templateArgs.empty()) {
        info.resultErrorType = transform.templateArgs.back();
      }
    } else if ((transform.name == "Reference" || transform.name == "Pointer") &&
               transform.templateArgs.size() == 1) {
      const std::string originalTargetType = trimTemplateTypeText(transform.templateArgs.front());
      std::string targetType = originalTargetType;
      if (ir_lowerer::extractTopLevelUninitializedTypeText(originalTargetType, targetType)) {
        info.targetsUninitializedStorage = true;
      }
      std::string wrappedBase;
      std::string wrappedArg;
      if (splitTemplateTypeName(targetType, wrappedBase, wrappedArg) &&
          normalizeCollectionBindingTypeName(wrappedBase) == "File") {
        info.isFileHandle = true;
        info.valueKind = LocalInfo::ValueKind::Int64;
      }
      bool resultHasValue = false;
      LocalInfo::ValueKind resultValueKind = LocalInfo::ValueKind::Unknown;
      std::string resultErrorType;
      if (parseResultTypeName(targetType, resultHasValue, resultValueKind, resultErrorType)) {
        info.isResult = true;
        info.resultHasValue = resultHasValue;
        info.resultValueKind = resultValueKind;
        info.resultValueCollectionKind = LocalInfo::Kind::Value;
        info.resultValueMapKeyKind = LocalInfo::ValueKind::Unknown;
        if (info.resultHasValue) {
          std::string resultValueType;
          if (extractDeclaredResultValueType(targetType, resultValueType)) {
            assignDeclaredResultCollection(info, resultValueType);
            if (info.resultValueCollectionKind == LocalInfo::Kind::Value) {
              info.resultValueKind = valueKindFromTypeName(resultValueType);
            }
            assignDeclaredResultFileHandle(info, resultValueType);
            if (info.resultValueIsFileHandle) {
              info.resultValueKind = LocalInfo::ValueKind::Int64;
            }
            assignDeclaredResultStructType(
                info, stmt.namespacePrefix(), resolveStructTypeName, resultValueType);
          }
        }
        info.valueKind =
            info.resultHasValue ? LocalInfo::ValueKind::Int64 : LocalInfo::ValueKind::Int32;
        info.resultErrorType = resultErrorType;
      }
    }
  }
}

// A file handle holds no struct.
void finishFileHandleInfo(const BindingLocalInfoInput &in,
                          const BindingLocalInfoServices &services,
                          LocalInfo &info) {
  const auto &isFileErrorBinding = services.isFileErrorBinding;
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  if (info.isFileHandle) {
    info.structTypeName.clear();
    info.valueKind = LocalInfo::ValueKind::Int64;
  }
  info.isFileError = isFileErrorBinding(bindingTypeExprRef);
}

// The inline element layout of a vector or array of structs, and of a reference to a vector.
void assignVectorStructElementSlots(const BindingLocalInfoInput &in,
                                    const BindingLocalInfoServices &services,
                                    LocalInfo &info) {
  const auto &resolveStructTypeName = services.resolveStructTypeName;
  const auto &resolveStructSlotLayout = services.resolveStructSlotLayout;
  const auto &defMap = services.defMap;
  const Expr &bindingTypeExprRef = in.bindingTypeExpr;
  // A vector of structs stores each element inline; element access steps by its slot count. A
  // `Reference<vector<T>>` / `Pointer<vector<T>>` local (a `[ref]` capture read in a closure body)
  // records the same count, so element access and inlined parameters through it use the inline layout.
  const bool referencesVector =
      (info.kind == LocalInfo::Kind::Reference && info.referenceToVector) ||
      (info.kind == LocalInfo::Kind::Pointer && info.pointerToVector);
  if ((info.kind == LocalInfo::Kind::Vector || info.kind == LocalInfo::Kind::Array ||
       referencesVector) &&
      info.valueKind == LocalInfo::ValueKind::Unknown && info.vectorStructElementSlotCount == 0) {
    for (const auto &transform : bindingTypeExprRef.transforms()) {
      if (transform.templateArgs.size() != 1) {
        continue;
      }
      std::string elementTypeText;
      const std::string collectionName = normalizeCollectionBindingTypeName(transform.name);
      if ((info.kind == LocalInfo::Kind::Vector && collectionName == "vector") ||
          (info.kind == LocalInfo::Kind::Array && collectionName == "array")) {
        elementTypeText = transform.templateArgs.front();
      } else if (referencesVector &&
                 (transform.name == "Reference" || transform.name == "Pointer")) {
        std::string wrappedBase;
        std::string wrappedArg;
        if (!splitTemplateTypeName(
                trimTemplateTypeText(transform.templateArgs.front()), wrappedBase, wrappedArg) ||
            normalizeCollectionBindingTypeName(wrappedBase) != "vector") {
          break;
        }
        elementTypeText = wrappedArg;
      } else {
        continue;
      }
      // A struct element, or a builtin vector element stored as an inline record.
      std::string elementStructPath;
      StructSlotLayoutInfo elementLayout;
      // An array of structs stores each element's slots inline after the count.
      if (info.kind == LocalInfo::Kind::Array) {
        if (resolveStructTypeName(
                elementTypeText, bindingTypeExprRef.namespacePrefix(), elementStructPath) &&
            resolveStructSlotLayout(elementStructPath, elementLayout)) {
          info.vectorStructElementSlotCount = elementLayout.totalSlots;
          info.arrayStructElementsArePlain = !ir_lowerer::arrayElementNeedsLifecycleCode(
              elementStructPath, resolveStructSlotLayout, [&](const std::string &path) {
                return defMap.count(path) > 0;
              });
          if (!info.arrayStructElementsArePlain) {
            info.arrayElementLifecyclePath = elementStructPath;
          }
          // A vector record type inferred from the initializer (a call that returns the array) does not name
          // the array: the element struct sizes its elements.
          if (isCollectionVectorTypeText(info.structTypeName)) {
            info.structTypeName.clear();
          }
        }
        break;
      }
      if (ir_lowerer::resolveBuiltinVectorElementStructPath(
              elementTypeText,
              bindingTypeExprRef.namespacePrefix(),
              [&](const std::string &typeName,
                  const std::string &namespacePrefix,
                  std::string &pathOut) {
                return resolveStructTypeName(typeName, namespacePrefix, pathOut);
              },
              elementStructPath) &&
          !elementStructPath.empty() && resolveStructSlotLayout(elementStructPath, elementLayout)) {
        info.vectorStructElementSlotCount = elementLayout.totalSlots;
      }
      break;
    }
  }
}

} // namespace

bool buildBindingLocalInfo(const BindingLocalInfoInput &in,
                           const StatementBindingTypeInfo &bindingTypeInfo,
                           const BindingLocalInfoServices &services,
                           LocalInfo &info) {
  info.isMutable = services.isBindingMutable(in.stmt);
  info.kind = bindingTypeInfo.kind;
  info.valueKind = bindingTypeInfo.valueKind;
  info.keyValueKeyKind = bindingTypeInfo.keyValueKeyKind;
  info.keyValueValueKind = bindingTypeInfo.keyValueValueKind;
  info.structTypeName = bindingTypeInfo.structTypeName;
  info.referenceToArray = bindingTypeInfo.referenceToArray;
  info.pointerToArray = bindingTypeInfo.pointerToArray;
  info.referenceToVector = bindingTypeInfo.referenceToVector;
  info.pointerToVector = bindingTypeInfo.pointerToVector;
  info.referenceToBuffer = bindingTypeInfo.referenceToBuffer;
  info.pointerToBuffer = bindingTypeInfo.pointerToBuffer;
  info.isSoaVector = bindingTypeInfo.isSoaVector;
  info.usesBuiltinCollectionLayout = bindingTypeInfo.usesBuiltinCollectionLayout;
  if (!inferResultFromInitializer(in, services, info) ||
      !inferFileHandleFromInitializer(in, services, info)) {
    return false;
  }
  inferSoaVector(in, services, info);
  services.setReferenceArrayInfo(in.bindingTypeExpr, info);
  applySpecializedWrappedMapBindingInfo(in, services, info);
  services.applyStructArrayInfo(in.bindingTypeExpr, info);
  services.applyStructValueInfo(in.bindingTypeExpr, info);
  assignErrorStructFromTransforms(in, services, info);
  assignStructFromSemanticBindingFact(in, services, info);
  inferUninitializedStorageTarget(in, services, info);
  inferPointerInfoStructType(in, services, info);
  inferValueStructPath(in, services, info);
  applyDeclaredTypeTransforms(in, services, info);
  finishFileHandleInfo(in, services, info);
  assignVectorStructElementSlots(in, services, info);
  return true;
}

} // namespace primec::ir_lowerer
