#include "core/IrLowererFunctionEmitter.h"
#include "calls/IrLowererMethodDefinitionCall.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <string_view>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "pipeline/IrLowererLowerStatementsExprHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

bool isInternalSoaStoragePath(const std::string &path) {
  return path == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                              collection_paths::kSoaColumnTypeName) ||
         path == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                              "SoaFieldView");
}

// `Reference<T>` and `Pointer<T>` name the struct they wrap.
std::string unwrapInternalSoaMetadataPath(std::string structPath) {
  structPath = trimTemplateTypeText(structPath);
  for (std::string_view wrapper : {"Reference<", "Pointer<"}) {
    if (structPath.rfind(wrapper, 0) == 0 && structPath.size() > wrapper.size() &&
        structPath.back() == '>') {
      structPath = trimTemplateTypeText(
          structPath.substr(wrapper.size(), structPath.size() - wrapper.size() - 1));
      break;
    }
  }
  return structPath;
}

// `path` without its template arguments and without the suffix of a generated specialization.
std::string stripGeneratedSpecialization(std::string path) {
  const size_t templateStart = path.find('<');
  if (templateStart != std::string::npos) {
    path.erase(templateStart);
  }
  const size_t leafStart = path.find_last_of('/');
  const size_t suffixStart = path.find("__", leafStart == std::string::npos ? 0 : leafStart + 1);
  if (suffixStart != std::string::npos) {
    path.erase(suffixStart);
  }
  return path;
}

bool isInternalSoaMetadataReceiver(const DirectDefinitionCallServices &s,
                                   const HirExprView &receiver,
                                   const LocalMap &localsIn) {
  if (receiver.kind() == HirExprKind::Name) {
    auto localIt = localsIn.find(receiver.name());
    if (localIt != localsIn.end()) {
      const std::string localStructPath = stripGeneratedSpecialization(
          unwrapInternalSoaMetadataPath(localIt->second.structTypeName));
      if (isInternalSoaStoragePath(localStructPath)) {
        return true;
      }
    }
  }
  return isInternalSoaStoragePath(stripGeneratedSpecialization(
      unwrapInternalSoaMetadataPath(s.inferStructExprPath(receiver, localsIn))));
}

bool emitInternalSoaMetadataBase(const DirectDefinitionCallServices &s,
                                 const HirExprView &receiver,
                                 const LocalMap &localsIn) {
  if (receiver.kind() == HirExprKind::Name) {
    auto localIt = localsIn.find(receiver.name());
    if (localIt != localsIn.end() && isInternalSoaMetadataReceiver(s, receiver, localsIn)) {
      IrLowererFunctionEmitter(s.instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index));
      return true;
    }
  }
  return s.keyValue.emitExpr(receiver, localsIn);
}

// Reads the field count or capacity slot of the record the receiver evaluates to.
bool emitInternalSoaMetadataRead(const DirectDefinitionCallServices &s,
                                 const HirExprView &expr,
                                 const LocalMap &localsIn) {
  if (!emitInternalSoaMetadataBase(s, expr.args().front(), localsIn)) {
    return false;
  }
  const uint64_t slotOffset =
      isSimpleCallName(expr, "field_capacity") ? IrSlotBytes * 2 : IrSlotBytes;
  IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::PushI64, slotOffset);
  IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::LoadIndirect, 0);
  return true;
}

bool isMetadataMethodName(const HirExprView &expr) {
  return expr.args().size() == 1 &&
         (isSimpleCallName(expr, "field_count") || isSimpleCallName(expr, "field_capacity"));
}

// A resolved method: a struct parameter given the access of a wrapper's key-value result is a type mismatch,
// everything else is inlined.
bool emitResolvedMethod(const MethodDefinitionCallServices &services,
                        const HirExprView &expr,
                        const LocalMap &localsIn,
                        const HirDefinitionView &methodCallee,
                        const std::string &priorError) {
  const DirectDefinitionCallServices &s = services.direct;
  if (expr.args().size() == 1 &&
      definitionFirstParameterIsStruct(s.resolveStructTypeName, methodCallee) &&
      isWrapperReturnedKeyValueAccessCall(expr.args().front(), s.keyValue) &&
      !services.readsStatementVectorTemporary(expr.args().front(), localsIn)) {
    s.error = "struct parameter type mismatch";
    return false;
  }
  if (!s.keyValue.emitInlineDefinitionCall(expr, methodCallee, localsIn, true)) {
    return false;
  }
  s.error = priorError;
  return true;
}

} // namespace

std::optional<bool> tryLowerMethodDefinitionCall(const MethodDefinitionCallServices &services,
                                                 const HirExprView &expr,
                                                 const LocalMap &localsIn) {
  if (!expr.isMethodCall) {
    return std::nullopt;
  }
  const DirectDefinitionCallServices &s = services.direct;
  if (isMetadataMethodName(expr) &&
      isInternalSoaMetadataReceiver(s, expr.args().front(), localsIn)) {
    return emitInternalSoaMetadataRead(s, expr, localsIn);
  }
  const std::string priorError = s.error;
  HirDefinitionPtr methodCallee = services.resolveMethodCallDefinition(expr, localsIn);
  if (methodCallee == nullptr) {
    methodCallee = s.keyValue.helpers.findDirectHelperDefinition(s.keyValue.resolveExprPath(expr));
  }
  if (methodCallee != nullptr && isMetadataMethodName(expr) &&
      (methodCallee->fullPath.rfind(
           collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                        collection_paths::kSoaColumnTypeName),
           0) == 0 ||
       methodCallee->fullPath.rfind(
           collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                        "SoaFieldView"),
           0) == 0)) {
    if (!emitInternalSoaMetadataRead(s, expr, localsIn)) {
      return false;
    }
    s.error = priorError;
    return true;
  }
  if (methodCallee != nullptr) {
    return emitResolvedMethod(services, expr, localsIn, *methodCallee, priorError);
  }
  s.error = priorError;
  return std::nullopt;
}

} // namespace primec::ir_lowerer
