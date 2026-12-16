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

bool isRawPointerType(std::string_view typeName) {
  return typeName.rfind("RawPointer<", 0) == 0;
}

// The C type alias names of /std/ffi, which are the same types as their targets.
std::string_view foreignAliasTarget(std::string_view name) {
  if (name == "c_char")
    return "i8";
  if (name == "c_short")
    return "i16";
  if (name == "c_int")
    return "i32";
  if (name == "c_uint")
    return "u32";
  if (name == "c_long" || name == "c_ssize")
    return "i64";
  if (name == "c_ulong" || name == "c_size")
    return "u64";
  return name;
}

// `RawPointer<T>` for the name of an instance of /std/ffi/RawPointer, which monomorphization renamed; any other name
// stays.
std::string spelledType(const InlineCallContext &context, const std::string &name) {
  const auto found = context.setupStage.defMap.find(name);
  if (found != context.setupStage.defMap.end() &&
      found->second->instanceOfTemplate == "/std/ffi/RawPointer" &&
      found->second->instanceTemplateArgs.size() == 1) {
    return "RawPointer<" + found->second->instanceTemplateArgs.front() + ">";
  }
  return name;
}

// What a `RawPointer<T>` parameter points to, as IrForeignImport::parameterPointees spells it. A `layout(c)` struct
// must be declared with a header (the emitters name its C type); any other struct cannot cross.
bool foreignPointee(const InlineCallContext &context,
                    const std::string &typeName,
                    std::string &pointee) {
  const std::string inner = spelledType(context, typeName.substr(11, typeName.size() - 12));
  const std::string_view target = foreignAliasTarget(inner);
  if (inner == "c_void" || inner == "void") {
    pointee.clear();
    return true;
  }
  if (isRawPointerType(inner)) {
    pointee = "RawPointer";
    return true;
  }
  if (foreignScalarKind(target).has_value()) {
    pointee = std::string(target);
    return true;
  }
  std::string resolved;
  if (context.resolveStructTypeName(inner, context.callee.namespacePrefix, resolved)) {
    const auto found = context.setupStage.defMap.find(resolved);
    if (found != context.setupStage.defMap.end()) {
      for (const auto &transform : found->second->transforms) {
        if (transform.name == "layout") {
          pointee = resolved;
          return true;
        }
      }
    }
  }
  context.error = "foreign parameter of type " + typeName + " points to " + inner +
                  ", which is not a layout(c) struct: " + context.callee.fullPath;
  return false;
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
    std::string typeName = extractParameterTypeNameStatic(param);
    for (const auto &transform : param.transforms()) {
      if (transform.name == "RawPointer" && transform.templateArgs.size() == 1) {
        typeName = "RawPointer<" + transform.templateArgs.front() + ">";
      }
    }
    typeName = spelledType(context, typeName);
    std::string pointee;
    std::optional<IrForeignValueKind> kind = foreignScalarKind(typeName);
    if (!kind.has_value() && isRawPointerType(typeName)) {
      if (!foreignPointee(context, typeName, pointee)) {
        return false;
      }
      kind = IrForeignValueKind::Pointer;
    }
    std::string structPath;
    if (!kind.has_value() &&
        context.resolveStructTypeName(typeName, callee.namespacePrefix, structPath) &&
        context.setupStage.structNames.count(structPath) != 0) {
      error = "foreign parameter of type " + typeName +
              " is a struct passed by value, which is not supported yet (pass RawPointer<" +
              typeName + ">): " + callee.fullPath;
      return false;
    }
    if (!kind.has_value()) {
      error = "foreign parameter of type " + typeName + " is not a C-ABI value: " + callee.fullPath;
      return false;
    }
    import.parameterPointees.push_back(pointee);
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
    resultType = spelledType(context, resultType);
    std::optional<IrForeignValueKind> kind = foreignScalarKind(resultType);
    if (!kind.has_value() && isRawPointerType(resultType)) {
      // Memory a C function returns has the C layout, which a typed RawPointer<T> never means.
      std::string pointee;
      if (!foreignPointee(context, resultType, pointee)) {
        return false;
      }
      if (!pointee.empty() && callee.fullPath.rfind("/std/ffi/", 0) != 0) {
        error = "foreign result of type " + resultType +
                " would be read as a VM value: declare it RawPointer<c_void> and read it with "
                "readC<T>: " +
                callee.fullPath;
        return false;
      }
      kind = IrForeignValueKind::Pointer;
    }
    if (!kind.has_value()) {
      error = "foreign result of type " + resultType + " is not a C-ABI value: " + callee.fullPath;
      return false;
    }
    import.returnKind = *kind;
  }
  return true;
}

// The slot layout every `RawPointer<T>` instance has: a struct of one `u64` `address`.
bool rawPointerLayout(const InlineCallContext &context,
                      StructSlotLayoutInfo &layout,
                      int32_t &addressSlot) {
  for (const std::string &path : context.setupStage.structNames) {
    if (path.rfind("/std/ffi/RawPointer__t", 0) != 0 ||
        !context.resolveStructSlotLayout(path, layout)) {
      continue;
    }
    for (const StructSlotFieldInfo &field : layout.fields) {
      if (field.name == "address") {
        addressSlot = field.slotOffset;
        return true;
      }
    }
  }
  context.error = "foreign call needs RawPointer from /std/ffi, which the program does not use: " +
                  context.callee.fullPath;
  return false;
}

bool emitForeignArguments(const InlineCallContext &context, const IrForeignImport &import) {
  const size_t parameterCount = import.parameters.size();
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
  size_t argIndex = 0;
  for (const Expr *argExpr : orderedArgs) {
    if (argExpr == nullptr) {
      error = "internal error: missing argument for foreign call " + callee.fullPath;
      return false;
    }
    if (!context.emitExpr(*argExpr, context.callerLocals)) {
      return false;
    }
    if (import.parameters[argIndex] == IrForeignValueKind::Pointer) {
      // The argument is the address of a RawPointer struct: its `address` field is the pointer.
      StructSlotLayoutInfo layout;
      int32_t addressSlot = 0;
      if (!rawPointerLayout(context, layout, addressSlot)) {
        return false;
      }
      context.function.instructions.push_back(
          {IrOpcode::PushI64, static_cast<uint64_t>(addressSlot) * IrSlotBytes});
      context.function.instructions.push_back({IrOpcode::AddI64, 0});
      context.function.instructions.push_back({IrOpcode::LoadIndirect, 0});
    }
    ++argIndex;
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
    if (imports[i].parameters != import.parameters ||
        imports[i].parameterPointees != import.parameterPointees ||
        imports[i].returnKind != import.returnKind) {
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
  if (!describeForeignCall(context, import, resultType) || !emitForeignArguments(context, import)) {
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
    return true;
  }
  if (import.returnKind == IrForeignValueKind::Pointer) {
    // Wrap the returned address in a RawPointer struct in fresh slots.
    StructSlotLayoutInfo layout;
    int32_t addressSlot = 0;
    if (!rawPointerLayout(context, layout, addressSlot)) {
      return false;
    }
    const int32_t baseLocal = context.nextLocal;
    context.nextLocal += layout.totalSlots;
    function.instructions.push_back(
        {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + addressSlot)});
    function.instructions.push_back(
        {IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1))});
    function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
    function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
  }
  return true;
}

} // namespace primec::ir_lowerer
