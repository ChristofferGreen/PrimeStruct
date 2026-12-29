#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineHostCall.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "operators/IrLowererNarrowIntegerCut.h"

#include "calls/IrLowererFunctionAddress.h"
#include "strings/IrLowererStringPushMarks.h"
#include "collections/IrLowererCollectionRecordShapes.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "inline/IrLowererLowerInlineCallActiveContextStep.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererLowerInlineCallContextSetupStep.h"
#include "inline/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "inline/IrLowererLowerInlineCallReturnValueStep.h"
#include "inline/IrLowererLowerInlineCallStatementStep.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "core/IrLowererLocalDebugNames.h"
#include "primec/support/SourceLocationMapper.h"

#include <limits>
#include <optional>

namespace primec::ir_lowerer {

namespace {

// The import a host definition needs, and which of its parameters and result are Strings.
struct HostCallSignature {
  IrHostImport hostImport;
  std::vector<bool> textStructParam;
  bool textStructResult = false;
  // The narrow integer type a host function returns: the host gives an i32 or i64 and the result is cut to the width.
  NarrowInteger narrowResult = NarrowInteger::None;
};

std::optional<IrHostValueKind> hostValueKind(std::string_view typeName) {
  const auto canonical = canonicalHostTypeName(typeName);
  if (!canonical.has_value()) {
    return std::nullopt;
  }
  if (*canonical == "i32")
    return IrHostValueKind::I32;
  if (*canonical == "i64")
    return IrHostValueKind::I64;
  if (*canonical == "u64")
    return IrHostValueKind::U64;
  if (*canonical == "u8")
    return IrHostValueKind::U8;
  if (*canonical == "f32")
    return IrHostValueKind::F32;
  if (*canonical == "f64")
    return IrHostValueKind::F64;
  if (*canonical == "string")
    return IrHostValueKind::String;
  if (*canonical == "text")
    return IrHostValueKind::Text;
  return IrHostValueKind::Bool;
}

bool describeHostCall(const InlineCallContext &context, HostCallSignature &signature) {
  const HirDefinitionView &callee = context.callee;
  auto &error = context.error;
  auto &getReturnInfo = context.getReturnInfo;
  signature.hostImport.name = callee.fullPath.size() > 1 && callee.fullPath.front() == '/'
                                  ? callee.fullPath.substr(1)
                                  : callee.fullPath;
  for (const HirExprView param : callee.parameters) {
    signature.textStructParam.push_back(
        isHostStringTypeText(extractParameterTypeNameStatic(param)));
    bool bytePointerParam = false;
    for (const HirExprTransformView transform : param.transforms()) {
      bytePointerParam =
          bytePointerParam || (transform.name == "Pointer" && transform.templateArgs.size() == 1 &&
                               transform.templateArgs.front() == "u8");
    }
    const auto kind = bytePointerParam
                          ? std::optional<IrHostValueKind>(IrHostValueKind::BytePointer)
                          : hostValueKind(extractParameterTypeNameStatic(param));
    if (!kind.has_value()) {
      error = "host definition parameter is not a primitive: " + callee.fullPath;
      return false;
    }
    signature.hostImport.parameters.push_back(*kind);
  }
  ReturnInfo hostReturnInfo;
  if (!getReturnInfo(callee.fullPath, hostReturnInfo)) {
    error = "internal error: missing return info for host definition " + callee.fullPath;
    return false;
  }
  signature.hostImport.returnKind = IrHostValueKind::Void;
  if (!hostReturnInfo.returnsVoid) {
    std::optional<IrHostValueKind> returnKind;
    for (const auto &transform : callee.transforms) {
      if (transform.name == "return" && transform.templateArgs.size() == 1) {
        returnKind = hostValueKind(transform.templateArgs.front());
        signature.textStructResult = isHostStringTypeText(transform.templateArgs.front());
        signature.narrowResult = narrowIntegerForTypeName(transform.templateArgs.front());
      }
    }
    if (!returnKind.has_value()) {
      error = "host definition return type is not a primitive: " + callee.fullPath;
      return false;
    }
    signature.hostImport.returnKind = *returnKind;
  }
  return true;
}

bool emitHostCallArguments(const InlineCallContext &context, const HostCallSignature &signature) {
  const HirDefinitionView &callee = context.callee;
  const auto &callExpr = context.callExpr;
  const auto &callerLocals = context.callerLocals;
  auto &error = context.error;
  auto &function = context.function;
  auto &structNames = context.structNames;
  auto &resolveStructSlotLayout = context.resolveStructSlotLayout;
  auto &emitExpr = context.emitExpr;
  HirParameterList hostParams;
  std::vector<HirExprPtr> hostOrderedArgs;
  std::vector<HirExprPtr> hostPackedArgs;
  size_t hostPackedParamIndex = 0;
  if (!ir_lowerer::buildInlineCallOrderedArguments(callExpr,
                                                   callee,
                                                   structNames,
                                                   callerLocals,
                                                   hostParams,
                                                   hostOrderedArgs,
                                                   hostPackedArgs,
                                                   hostPackedParamIndex,
                                                   error)) {
    return false;
  }
  if (!hostPackedArgs.empty() || hostOrderedArgs.size() != signature.hostImport.parameters.size()) {
    error = "host call argument mismatch for " + callee.fullPath;
    return false;
  }
  size_t hostArgIndex = 0;
  for (HirExprPtr argExpr : hostOrderedArgs) {
    if (argExpr == nullptr) {
      error = "internal error: missing argument for host call " + callee.fullPath;
      return false;
    }
    if (!emitExpr(*argExpr, callerLocals)) {
      return false;
    }
    if (signature.textStructParam[hostArgIndex]) {
      // A String argument is the address of the struct; the host takes its data block.
      StructSlotLayoutInfo stringLayout;
      if (!resolveStructSlotLayout("/std/text/String", stringLayout)) {
        error = "host call passes a String but /std/text/String is not loaded: " + callee.fullPath;
        return false;
      }
      int32_t dataSlot = -1;
      for (const StructSlotFieldInfo &field : stringLayout.fields) {
        if (field.name == "data") {
          dataSlot = field.slotOffset;
        }
      }
      if (dataSlot < 0) {
        error = "/std/text/String has no data field";
        return false;
      }
      IrLowererFunctionEmitter(function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(dataSlot) * IrSlotBytes);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::LoadIndirect, 0);
    }
    ++hostArgIndex;
  }
  return true;
}

bool emitHostTextResult(const InlineCallContext &context, std::vector<IrHostImport> &imports) {
  const HirDefinitionView &callee = context.callee;
  const bool requireValue = context.requireValue;
  auto &error = context.error;
  auto &function = context.function;
  auto &nextLocal = context.nextLocal;
  auto &resolveStructSlotLayout = context.resolveStructSlotLayout;
  auto &allocTempLocal = context.allocTempLocal;
  // The host returned text: the VM made a string-heap block of it and pushed the block address.
  // Build the String (length, capacity, data, owning) around it.
  StructSlotLayoutInfo stringLayout;
  if (!resolveStructSlotLayout("/std/text/String", stringLayout)) {
    error = "host call returns a String but /std/text/String is not loaded: " + callee.fullPath;
    return false;
  }
  auto fieldSlot = [&](const char *name) {
    for (const StructSlotFieldInfo &field : stringLayout.fields) {
      if (field.name == name) {
        return field.slotOffset;
      }
    }
    return -1;
  };
  const int32_t lengthSlot = fieldSlot("fieldLength");
  const int32_t capacitySlot = fieldSlot("fieldCapacity");
  const int32_t dataSlot = fieldSlot("data");
  const int32_t ownsSlot = fieldSlot("ownsData");
  if (lengthSlot < 0 || capacitySlot < 0 || dataSlot < 0 || ownsSlot < 0) {
    error = "/std/text/String does not have the expected fields";
    return false;
  }
  auto textImport = [&](const char *name, IrHostValueKind parameter, IrHostValueKind result) {
    for (size_t i = 0; i < imports.size(); ++i) {
      if (imports[i].name == name) {
        return static_cast<uint64_t>(i);
      }
    }
    IrHostImport helper;
    helper.name = name;
    helper.parameters.push_back(parameter);
    helper.returnKind = result;
    imports.push_back(std::move(helper));
    return static_cast<uint64_t>(imports.size() - 1);
  };
  const uint64_t lengthImport =
      textImport("std/text/__pstext_length", IrHostValueKind::U64, IrHostValueKind::I32);
  const uint64_t usableImport =
      textImport("std/text/__pstext_usable", IrHostValueKind::U64, IrHostValueKind::I32);
  const uint64_t freeImport =
      textImport("std/text/__pstext_free", IrHostValueKind::U64, IrHostValueKind::Void);
  const int32_t blockLocal = allocTempLocal();
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(blockLocal));
  if (!requireValue) {
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal));
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CallHost, freeImport);
    return true;
  }
  const int32_t baseLocal = nextLocal;
  nextLocal += stringLayout.totalSlots;
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::PushI32,
            static_cast<uint64_t>(static_cast<int32_t>(stringLayout.totalSlots - 1)));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + dataSlot));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal));
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CallHost, lengthImport);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + lengthSlot));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal));
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CallHost, usableImport);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + capacitySlot));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(blockLocal));
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CmpNeI64, 0);
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + ownsSlot));
  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  return true;
}

} // namespace

bool emitInlineHostCall(const InlineCallContext &context) {
  const HirDefinitionView &callee = context.callee;
  auto &function = context.function;
  if (context.setupStage.outModule == nullptr) {
    context.error = "internal error: host call lowering has no module for " + callee.fullPath;
    return false;
  }
  HostCallSignature signature;
  if (!describeHostCall(context, signature) || !emitHostCallArguments(context, signature)) {
    return false;
  }
  auto &imports = context.setupStage.outModule->hostImports;
  uint64_t importIndex = imports.size();
  for (size_t i = 0; i < imports.size(); ++i) {
    if (imports[i].name == signature.hostImport.name) {
      importIndex = i;
      break;
    }
  }
  if (importIndex == imports.size()) {
    imports.push_back(std::move(signature.hostImport));
  }
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CallHost, importIndex);
  emitNarrowIntegerCut(signature.narrowResult, [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(function.instructions).emit(op, imm);
  });
  if (signature.textStructResult) {
    return emitHostTextResult(context, imports);
  }
  if (imports[importIndex].returnKind != IrHostValueKind::Void && !context.requireValue) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
  }
  return true;
}

} // namespace primec::ir_lowerer
