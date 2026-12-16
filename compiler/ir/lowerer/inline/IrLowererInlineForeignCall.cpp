#include "inline/IrLowererInlineForeignCall.h"

#include "core/IrLowererHelpers.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "operators/IrLowererNarrowIntegerCut.h"
#include "primec/semantics/ExternDefinitions.h"

#include <optional>
#include <string_view>

namespace primec::ir_lowerer {

namespace {

std::optional<IrForeignValueKind> foreignScalarKind(std::string_view typeName) {
  if (typeName == "i8")
    return IrForeignValueKind::I8;
  if (typeName == "i16")
    return IrForeignValueKind::I16;
  if (typeName == "i32" || typeName == "int")
    return IrForeignValueKind::I32;
  if (typeName == "i64")
    return IrForeignValueKind::I64;
  if (typeName == "u8")
    return IrForeignValueKind::U8;
  if (typeName == "u16")
    return IrForeignValueKind::U16;
  if (typeName == "u32")
    return IrForeignValueKind::U32;
  if (typeName == "u64")
    return IrForeignValueKind::U64;
  if (typeName == "f32")
    return IrForeignValueKind::F32;
  if (typeName == "f64")
    return IrForeignValueKind::F64;
  if (typeName == "bool")
    return IrForeignValueKind::Bool;
  return std::nullopt;
}

// The import of the declaration, or false with `error` set when the declaration cannot be called with a C ABI.
bool describeForeignCall(const InlineCallContext &context,
                         IrForeignImport &import,
                         std::string &resultType) {
  const Definition &callee = context.callee;
  auto &error = context.error;
  const semantics::ExternMetadata metadata = semantics::externMetadata(callee);
  if (metadata.abi != "c") {
    error = "foreign call of abi " + metadata.abi + " is not supported yet: " + callee.fullPath;
    return false;
  }
  import.abi = metadata.abi;
  import.symbol = metadata.symbol;
  import.lib = metadata.lib;
  import.header = metadata.header;
  for (const Expr &param : callee.parameters) {
    const std::string typeName = extractParameterTypeNameStatic(param);
    const std::optional<IrForeignValueKind> kind = foreignScalarKind(typeName);
    if (!kind.has_value()) {
      error = "foreign parameter of type " + typeName + " is not a C-ABI value: " + callee.fullPath;
      return false;
    }
    import.parameters.push_back(*kind);
  }
  ReturnInfo returnInfo;
  if (!context.getReturnInfo(callee.fullPath, returnInfo)) {
    error = "internal error: missing return info for foreign declaration " + callee.fullPath;
    return false;
  }
  import.returnKind = IrForeignValueKind::Void;
  if (!returnInfo.returnsVoid) {
    for (const auto &transform : callee.transforms) {
      if (transform.name == "return" && transform.templateArgs.size() == 1) {
        resultType = transform.templateArgs.front();
      }
    }
    const std::optional<IrForeignValueKind> kind = foreignScalarKind(resultType);
    if (!kind.has_value()) {
      error = "foreign result of type " + resultType + " is not a C-ABI value: " + callee.fullPath;
      return false;
    }
    import.returnKind = *kind;
  }
  return true;
}

bool emitForeignArguments(const InlineCallContext &context, size_t parameterCount) {
  const Definition &callee = context.callee;
  auto &error = context.error;
  std::vector<Expr> params;
  std::vector<const Expr *> orderedArgs;
  std::vector<const Expr *> packedArgs;
  size_t packedParamIndex = 0;
  if (!buildInlineCallOrderedArguments(context.callExpr,
                                       callee,
                                       context.structNames,
                                       context.callerLocals,
                                       params,
                                       orderedArgs,
                                       packedArgs,
                                       packedParamIndex,
                                       error)) {
    return false;
  }
  if (!packedArgs.empty() || orderedArgs.size() != parameterCount) {
    error = "foreign call argument mismatch for " + callee.fullPath;
    return false;
  }
  for (const Expr *argExpr : orderedArgs) {
    if (argExpr == nullptr) {
      error = "internal error: missing argument for foreign call " + callee.fullPath;
      return false;
    }
    if (!context.emitExpr(*argExpr, context.callerLocals)) {
      return false;
    }
  }
  return true;
}

// The index of the module's import of the same function, adding `import` when there is none. A symbol declared twice
// with different signatures is an error.
bool foreignImportIndex(std::vector<IrForeignImport> &imports,
                        IrForeignImport &import,
                        const std::string &path,
                        std::string &error,
                        uint64_t &index) {
  for (size_t i = 0; i < imports.size(); ++i) {
    if (imports[i].abi != import.abi || imports[i].symbol != import.symbol) {
      continue;
    }
    if (imports[i].parameters != import.parameters || imports[i].returnKind != import.returnKind) {
      error = "foreign symbol " + import.symbol + " is declared with two signatures: " + path;
      return false;
    }
    index = i;
    return true;
  }
  index = imports.size();
  imports.push_back(std::move(import));
  return true;
}

} // namespace

bool emitInlineForeignCall(const InlineCallContext &context) {
  auto &function = context.function;
  if (context.setupStage.outModule == nullptr) {
    context.error =
        "internal error: foreign call lowering has no module for " + context.callee.fullPath;
    return false;
  }
  IrForeignImport import;
  std::string resultType;
  if (!describeForeignCall(context, import, resultType) ||
      !emitForeignArguments(context, import.parameters.size())) {
    return false;
  }
  const bool returnsValue = import.returnKind != IrForeignValueKind::Void;
  uint64_t importIndex = 0;
  if (!foreignImportIndex(context.setupStage.outModule->foreignImports,
                          import,
                          context.callee.fullPath,
                          context.error,
                          importIndex)) {
    return false;
  }
  function.instructions.push_back({IrOpcode::CallForeign, importIndex});
  emitNarrowIntegerCut(narrowIntegerForTypeName(resultType), [&](IrOpcode op, uint64_t imm) {
    function.instructions.push_back({op, imm});
  });
  if (returnsValue && !context.requireValue) {
    function.instructions.push_back({IrOpcode::Pop, 0});
  }
  return true;
}

} // namespace primec::ir_lowerer
