#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererInlineForeignCall.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHelpers.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "operators/IrLowererNarrowIntegerCut.h"
#include "structs/IrLowererCLayoutStruct.h"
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

// `c_str` and `c_str_opt` of /std/ffi, or the structs they are aliases of: the address of NUL-terminated text.
bool isCStringType(std::string_view typeName) {
  const size_t slash = typeName.rfind('/');
  const std::string_view leaf =
      slash == std::string_view::npos ? typeName : typeName.substr(slash + 1);
  return leaf == "c_str" || leaf == "c_str_opt" || leaf == "CStr" || leaf == "CStrOpt";
}

// `c_ptr_len` and its variants of /std/ffi: a byte slice that crosses as a pointer and a length.
bool isPtrLenType(std::string_view typeName) {
  const size_t slash = typeName.rfind('/');
  const std::string_view leaf =
      slash == std::string_view::npos ? typeName : typeName.substr(slash + 1);
  return leaf == "c_ptr_len" || leaf == "c_len_ptr" || leaf == "c_ptr_len_int" ||
         leaf == "c_len_ptr_int" || leaf == "CPtrLen" || leaf == "CLenPtr" ||
         leaf == "CPtrLenInt" || leaf == "CLenPtrInt";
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

// Whether `typeName` names an instance of `/std/ffi/CFn0` .. `CFn3`.
bool isCFunctionInstance(const InlineCallContext &context, const std::string &typeName) {
  const auto found = context.setupStage.defMap.find(typeName);
  if (found == context.setupStage.defMap.end()) {
    return false;
  }
  const std::string &from = found->second->instanceOfTemplate;
  return from.size() == 13 && from.rfind("/std/ffi/CFn", 0) == 0;
}

// The C signature of a `CFn` instance as the import spells it: the kinds of the return type and the parameters (an
// `IrForeignValueKind` number each), separated by commas.
bool callbackSignature(const InlineCallContext &context,
                       const std::string &typeName,
                       std::string &signature) {
  const HirDefinitionView &instance = *context.setupStage.defMap.find(typeName)->second;
  signature.clear();
  for (size_t i = 0; i < instance.instanceTemplateArgs.size(); ++i) {
    const std::string argument = spelledType(context, instance.instanceTemplateArgs[i]);
    std::optional<IrForeignValueKind> kind;
    if (i == 0 && (argument == "void" || argument == "c_void")) {
      kind = IrForeignValueKind::Void;
    } else if (isRawPointerType(argument)) {
      kind = IrForeignValueKind::Pointer;
    } else {
      kind = foreignScalarKind(foreignAliasTarget(argument));
    }
    if (!kind.has_value()) {
      context.error =
          "a C callback cannot take or return " + argument + " yet: " + context.callee.fullPath;
      return false;
    }
    signature += (i == 0 ? "" : ",") + std::to_string(static_cast<int>(*kind));
  }
  return true;
}

// "@" marks a pointee that is a flat `layout(c)` struct held in C layout (--c-layout-structs): its address is the
// address of the C bytes, so no marshalling is needed.
std::string cLayoutPointeeMark(const InlineCallContext &context, const std::string &path) {
  return flatCLayoutStruct(context.setupStage, path) != nullptr ? "@" : "";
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
          pointee = cLayoutPointeeMark(context, resolved) + resolved;
          return true;
        }
      }
    }
  }
  context.error = "foreign parameter of type " + typeName + " points to " + inner +
                  ", which is not a layout(c) struct: " + context.callee.fullPath;
  return false;
}

// Whether every field of the struct `path` is a scalar or a nested `layout(c)` struct of such fields; `problem`
// names the first field that is neither.
bool scalarOrNestedFields(const InlineCallContext &context,
                          const std::string &path,
                          std::string &problem) {
  StructSlotLayoutInfo layout;
  if (!context.resolveStructSlotLayout(path, layout)) {
    problem = "(no slot layout for " + path + ")";
    return false;
  }
  for (const StructSlotFieldInfo &field : layout.fields) {
    if (field.structPath.empty()) {
      if (field.slotCount != 1) {
        problem = field.name + " that is not a scalar";
        return false;
      }
      continue;
    }
    const auto found = context.setupStage.defMap.find(field.structPath);
    bool layoutC = false;
    if (found != context.setupStage.defMap.end()) {
      for (const auto &transform : found->second->transforms) {
        layoutC = layoutC || transform.name == "layout";
      }
    }
    if (!layoutC) {
      problem = field.name + " of the struct " + field.structPath + " that is not layout(c)";
      return false;
    }
    if (!scalarOrNestedFields(context, field.structPath, problem)) {
      return false;
    }
  }
  return true;
}

// The path of the `layout(c)` struct `typeName` names, or false with `error` set when it names another struct. A
// by-value struct crosses as its fields, so every field must be a scalar.
bool foreignStructByValue(const InlineCallContext &context,
                          const std::string &typeName,
                          const char *role,
                          std::string &path,
                          bool &isStruct) {
  isStruct = false;
  if (!context.resolveStructTypeName(typeName, context.callee.namespacePrefix, path) ||
      context.setupStage.structNames.count(path) == 0) {
    return true;
  }
  isStruct = true;
  const auto found = context.setupStage.defMap.find(path);
  bool layoutC = false;
  if (found != context.setupStage.defMap.end()) {
    for (const auto &transform : found->second->transforms) {
      layoutC = layoutC || transform.name == "layout";
    }
  }
  if (!layoutC) {
    context.error = std::string("foreign ") + role + " of type " + typeName +
                    " is a struct that is not layout(c): " + context.callee.fullPath;
    return false;
  }
  std::string problem;
  if (!scalarOrNestedFields(context, path, problem)) {
    context.error = std::string("foreign ") + role + " of type " + typeName + " has field " +
                    problem + ", which is not supported yet: " + context.callee.fullPath;
    return false;
  }
  return true;
}

// Whether `typeName` names an opaque handle (a struct the opaque-handle rewrite made), and its path.
bool isOpaqueHandle(const InlineCallContext &context,
                    const std::string &typeName,
                    std::string *pathOut = nullptr) {
  std::string path;
  if (!context.resolveStructTypeName(typeName, context.callee.namespacePrefix, path) ||
      context.setupStage.structNames.count(path) == 0) {
    return false;
  }
  const auto found = context.setupStage.defMap.find(path);
  if (found == context.setupStage.defMap.end()) {
    return false;
  }
  // The rewrite leaves `handle` on the struct; its `Destroy` and its one `address` field tell it from other handles.
  StructSlotLayoutInfo layout;
  for (const auto &transform : found->second->transforms) {
    if (transform.name == "handle" && context.setupStage.defMap.count(path + "/Destroy") > 0 &&
        context.resolveStructSlotLayout(path, layout) && layout.fields.size() == 1 &&
        layout.fields.front().name == "address") {
      if (pathOut != nullptr) {
        *pathOut = path;
      }
      return true;
    }
  }
  return false;
}

// Inline aligned stack storage for a `layout(cpp)` placement-new constructor extern.
struct InlineCppStorage {
  uint32_t sizeBytes = 0;
  uint32_t alignBytes = 0;
};

InlineCppStorage inlineCppStorage(const HirDefinitionView &callee) {
  InlineCppStorage storage;
  for (const auto &transform : callee.transforms) {
    if (transform.name != "extern") {
      continue;
    }
    for (const auto &argument : transform.arguments) {
      std::string key;
      std::string value;
      if (!semantics::splitExternKeyValue(argument, key, value)) {
        continue;
      }
      if (key == "cpp_inline_size") {
        storage.sizeBytes = static_cast<uint32_t>(std::stoul(value));
      } else if (key == "cpp_inline_align") {
        storage.alignBytes = static_cast<uint32_t>(std::stoul(value));
      }
    }
  }
  return storage;
}

// The import of the declaration, or false with `error` set when the declaration cannot be called with a C ABI.
bool describeForeignCall(const InlineCallContext &context,
                         IrForeignImport &import,
                         std::string &resultType,
                         InlineCppStorage &inlineStorage) {
  const HirDefinitionView &callee = context.callee;
  auto &error = context.error;
  const semantics::ExternMetadata metadata = externMetadata(callee);
  if (metadata.abi != "c" && metadata.abi != "cpp") {
    error = "foreign call of abi " + metadata.abi + " is not supported yet: " + callee.fullPath;
    return false;
  }
  if (metadata.abi == "cpp" && metadata.header.empty()) {
    error = "a foreign C++ declaration needs a header (the C++ emitters include it): " +
            callee.fullPath;
    return false;
  }
  import.abi = metadata.abi;
  import.symbol = metadata.symbol;
  import.lib = metadata.lib;
  import.header = metadata.header;
  if (metadata.threadSafe) {
    import.threading = IrForeignThreading::ThreadSafe;
  } else if (metadata.mainThreadOnly) {
    import.threading = IrForeignThreading::MainThreadOnly;
  }
  inlineStorage = inlineCppStorage(callee);
  if (inlineStorage.sizeBytes > 0) {
    // Hidden parameter 0: aligned inline stack buffer pointer passed to placement new (`$0`).
    import.parameters.push_back(IrForeignValueKind::Pointer);
    import.parameterPointees.push_back("");
  }
  for (const HirExprView param : callee.parameters) {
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
    if (!kind.has_value() && isPtrLenType(typeName)) {
      // A byte slice crosses as a pointer and a length, in the order and with the length type the name says. "$" is
      // the pointer (see c_str), "#" the length.
      const bool lenFirst = typeName.find("c_len_ptr") != std::string::npos ||
                            typeName.find("CLenPtr") != std::string::npos;
      const bool intLength =
          (typeName.size() > 4 && typeName.compare(typeName.size() - 4, 4, "_int") == 0) ||
          (typeName.size() > 3 && typeName.compare(typeName.size() - 3, 3, "Int") == 0);
      const IrForeignValueKind lenKind =
          intLength ? IrForeignValueKind::I32 : IrForeignValueKind::U64;
      for (int part = 0; part < 2; ++part) {
        const bool isLength = (part == 0) == lenFirst;
        import.parameters.push_back(isLength ? lenKind : IrForeignValueKind::Pointer);
        import.parameterPointees.push_back(isLength ? "#" : "$");
      }
      continue;
    }
    if (!kind.has_value() && isCFunctionInstance(context, typeName)) {
      // A callback: the function address a getter returns. "^" tells the emitter to hand C a function pointer that
      // calls the function; what follows is the C signature, the return kind first.
      std::string signature;
      if (!callbackSignature(context, typeName, signature)) {
        return false;
      }
      kind = IrForeignValueKind::Pointer;
      pointee = "^" + signature;
    }
    if (!kind.has_value() && isCStringType(typeName)) {
      // The text of a `c_str` or `c_str_opt`: a pointer to NUL-terminated bytes the VM keeps in its byte heap. "$"
      // tells an emitter with a byte heap of its own to turn the address into the machine address of the bytes.
      kind = IrForeignValueKind::Pointer;
      pointee = "$";
    }
    if (!kind.has_value()) {
      std::string structPath;
      bool isStruct = false;
      if (!foreignStructByValue(context, typeName, "parameter", structPath, isStruct)) {
        return false;
      }
      if (isStruct) {
        // `=` marks a struct passed by value: the argument is the address of its slots.
        pointee = "=" + structPath;
        pointee.insert(0, cLayoutPointeeMark(context, structPath));
        kind = IrForeignValueKind::Pointer;
      }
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
    std::string handlePath;
    if (!kind.has_value() && isOpaqueHandle(context, resultType, &handlePath)) {
      // An opaque handle holds one address, like a RawPointer: C returns it and the handle adopts it.
      resultType = handlePath;
      import.returnKind = IrForeignValueKind::Pointer;
      return true;
    }
    if (!kind.has_value() && !isRawPointerType(resultType)) {
      std::string structPath;
      bool isStruct = false;
      if (!foreignStructByValue(context, resultType, "result", structPath, isStruct)) {
        return false;
      }
      if (isStruct) {
        // `>` marks the slots that receive a struct result: a last parameter holding their address.
        import.parameters.push_back(IrForeignValueKind::Pointer);
        import.parameterPointees.push_back(cLayoutPointeeMark(context, structPath) + ">" +
                                           structPath);
        resultType.clear();
        return true;
      }
    }
    if (!kind.has_value() && isRawPointerType(resultType)) {
      // Memory a C function returns has the C layout, which a typed RawPointer<T> never means.
      std::string pointee;
      if (!foreignPointee(context, resultType, pointee)) {
        return false;
      }
      if (!pointee.empty() && pointee.front() != '@' &&
          callee.fullPath.rfind("/std/ffi/", 0) != 0) {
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
                      int32_t &addressSlot,
                      bool cString = false,
                      const std::string &handleResultPath = "") {
  for (const std::string &path : context.setupStage.structNames) {
    // A `c_str` or `c_str_opt` is a struct of one `u64` `address`, like a RawPointer.
    const bool named = cString ? (path == "/std/ffi/CStr" || path == "/std/ffi/CStrOpt" ||
                                  path.rfind("/std/ffi/CFn", 0) == 0)
                               : path.rfind("/std/ffi/RawPointer__t", 0) == 0 ||
                                     (!handleResultPath.empty() && path == handleResultPath);
    if (!named || !context.resolveStructSlotLayout(path, layout)) {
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

bool resultByValue(const IrForeignImport &import) {
  return !import.parameterPointees.empty() && (import.parameterPointees.back().rfind('>', 0) == 0 ||
                                               import.parameterPointees.back().rfind("@>", 0) == 0);
}

// Emits the arguments; a struct result adds the address of fresh slots as the last one, which `resultBase` names.
bool emitForeignArguments(const InlineCallContext &context,
                          const IrForeignImport &import,
                          const InlineCppStorage &inlineStorage,
                          int32_t &resultBase) {
  resultBase = -1;
  const size_t parameterCount = context.callee.parameters.size();
  const HirDefinitionView &callee = context.callee;
  auto &error = context.error;
  HirParameterList params;
  std::vector<HirExprPtr> orderedArgs;
  std::vector<HirExprPtr> packedArgs;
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
  if (inlineStorage.sizeBytes > 0) {
    // Allocate inline stack buffer cells in the caller's frame and align the pointer up to `alignBytes`.
    // VM cells are 8 bytes apart and arm64 frame cells are 16 bytes apart, so reserving `(size + align - 1 + 7) / 8`
    // contiguous cells guarantees enough raw bytes on every backend with zero heap allocations.
    const uint32_t align = inlineStorage.alignBytes > 0 ? inlineStorage.alignBytes : 1u;
    const uint32_t padding = align > 1 ? align - 1u : 0u;
    const uint32_t bufferBytes = inlineStorage.sizeBytes + padding;
    const uint32_t cells = bufferBytes == 0 ? 1u : (bufferBytes + 7u) / 8u;
    const int32_t baseLocal = context.nextLocal;
    context.nextLocal += static_cast<int32_t>(cells);
    for (uint32_t cell = 0; cell < cells; ++cell) {
      IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::PushI64, 0);
      IrLowererFunctionEmitter(context.function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal) + cell);
    }
    IrLowererFunctionEmitter(context.function.instructions)
        .emit(IrOpcode::AddressOfLocalBytes, static_cast<uint64_t>(baseLocal));
    if (align > 1) {
      IrLowererFunctionEmitter(context.function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(align - 1u));
      IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(context.function.instructions)
          .emit(IrOpcode::PushI64, ~static_cast<uint64_t>(align - 1u));
      IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::AndI64, 0);
    }
    argIndex = 1;
  }
  for (HirExprPtr argExpr : orderedArgs) {
    if (argExpr == nullptr) {
      error = "internal error: missing argument for foreign call " + callee.fullPath;
      return false;
    }
    const std::string &pointeeText = import.parameterPointees[argIndex];
    if (pointeeText == "#" ||
        (pointeeText == "$" && argIndex + 1 < import.parameterPointees.size() &&
         import.parameterPointees[argIndex + 1] == "#")) {
      // The pointer and the length of a CPtrLen: the argument is the address of its record, read twice.
      StructSlotLayoutInfo layout;
      bool haveLayout = false;
      for (const char *path :
           {"/std/ffi/CPtrLen", "/std/ffi/CLenPtr", "/std/ffi/CPtrLenInt", "/std/ffi/CLenPtrInt"}) {
        haveLayout = haveLayout || (context.setupStage.structNames.count(path) > 0 &&
                                    context.resolveStructSlotLayout(path, layout));
      }
      if (!context.emitExpr(*argExpr, context.callerLocals) || !haveLayout) {
        context.error = context.error.empty()
                            ? "foreign call needs CPtrLen from /std/ffi: " + callee.fullPath
                            : context.error;
        return false;
      }
      int32_t addressSlot = -1;
      int32_t countSlot = -1;
      for (const StructSlotFieldInfo &field : layout.fields) {
        addressSlot = field.name == "address" ? field.slotOffset : addressSlot;
        countSlot = field.name == "count" ? field.slotOffset : countSlot;
      }
      const int32_t record = context.allocTempLocal();
      IrLowererFunctionEmitter(context.function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(record));
      for (size_t part = 0; part < 2; ++part) {
        const bool isLength = import.parameterPointees[argIndex + part] == "#";
        IrLowererFunctionEmitter(context.function.instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(record));
        IrLowererFunctionEmitter(context.function.instructions)
            .emit(IrOpcode::PushI64,
                  static_cast<uint64_t>(isLength ? countSlot : addressSlot) * IrSlotBytes);
        IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::AddI64, 0);
        IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::LoadIndirect, 0);
      }
      argIndex += 2;
      continue;
    }
    if (pointeeText.rfind("@=", 0) == 0) {
      // A C-layout struct passed by value: the argument is the address of its bytes, which C copies.
      const std::string path = pointeeText.substr(2);
      const CLayoutBuildServices build{
          context.structNames,
          [&](const HirExprView &e) { return context.resolveDefinitionCall(e); },
          [&](const HirExprView &e, const LocalMap &l) { return context.emitExpr(e, l); },
          [&]() { return context.allocTempLocal(); },
          [&](const HirExprView &e, const LocalMap &l) {
            return context.inferStructExprPath(e, l);
          },
          context.function.instructions,
          context.error};
      if (!emitCLayoutValueAddress(build,
                                   *argExpr,
                                   path,
                                   flatCLayoutStruct(context.setupStage, path),
                                   context.callerLocals,
                                   context.nextLocal)) {
        return false;
      }
      ++argIndex;
      continue;
    }
    if (!context.emitExpr(*argExpr, context.callerLocals)) {
      return false;
    }
    if (import.parameters[argIndex] == IrForeignValueKind::Pointer &&
        pointeeText.rfind('=', 0) != 0) {
      // The argument is the address of a RawPointer struct: its `address` field is the pointer.
      StructSlotLayoutInfo layout;
      int32_t addressSlot = 0;
      if (!rawPointerLayout(
              context, layout, addressSlot, pointeeText == "$" || pointeeText.rfind('^', 0) == 0)) {
        return false;
      }
      IrLowererFunctionEmitter(context.function.instructions)
          .emit(IrOpcode::PushI64, static_cast<uint64_t>(addressSlot) * IrSlotBytes);
      IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::LoadIndirect, 0);
    }
    ++argIndex;
  }
  if (resultByValue(import) && import.parameterPointees.back().front() == '@') {
    // C stores the struct result at the address of a fresh block of C bytes.
    resultBase = emitCLayoutResultBlock(
        context.function.instructions,
        context.nextLocal,
        flatCLayoutStruct(context.setupStage, import.parameterPointees.back().substr(2)));
    return true;
  }
  if (resultByValue(import)) {
    StructSlotLayoutInfo layout;
    if (!context.resolveStructSlotLayout(import.parameterPointees.back().substr(1), layout)) {
      error = "internal error: no slot layout for the result of " + callee.fullPath;
      return false;
    }
    resultBase = context.nextLocal;
    context.nextLocal += layout.totalSlots;
    // Every slot is written once so the frame covers the whole value; C overwrites the fields.
    for (int32_t slot = 1; slot < layout.totalSlots; ++slot) {
      IrLowererFunctionEmitter(context.function.instructions).emit(IrOpcode::PushI64, 0);
      IrLowererFunctionEmitter(context.function.instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultBase + slot));
    }
    IrLowererFunctionEmitter(context.function.instructions)
        .emit(IrOpcode::PushI32,
              static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
    IrLowererFunctionEmitter(context.function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultBase));
    IrLowererFunctionEmitter(context.function.instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(resultBase));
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
        imports[i].returnKind != import.returnKind || imports[i].threading != import.threading) {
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

// A wrapper that constructs a `layout(cpp)` value calls an extern carrying `cpp_inline_size`. It must stay inline in
// the caller's frame so the aligned stack buffer it passes to placement new outlives the wrapper call.
static bool
exprCallsInlineCppStorage(const HirExprView &expr,
                          const std::unordered_map<std::string, HirDefinitionPtr> &byPath) {
  if (expr.kind() == HirExprKind::Call) {
    const auto found = byPath.find(expr.name());
    if (found != byPath.end() && found->second != nullptr) {
      for (const auto &transform : found->second->transforms) {
        if (transform.name != "extern") {
          continue;
        }
        for (const auto &argument : transform.arguments) {
          if (argument.rfind("assign(cpp_inline_size, ", 0) == 0) {
            return true;
          }
        }
      }
    }
  }
  for (const HirExprView arg : expr.args()) {
    if (exprCallsInlineCppStorage(arg, byPath)) {
      return true;
    }
  }
  for (const HirExprView arg : expr.bodyArguments()) {
    if (exprCallsInlineCppStorage(arg, byPath)) {
      return true;
    }
  }
  return false;
}

bool definitionUsesInlineCppStorage(
    const HirDefinitionView &def, const std::unordered_map<std::string, HirDefinitionPtr> &byPath) {
  for (const HirExprView stmt : def.statements) {
    if (exprCallsInlineCppStorage(stmt, byPath)) {
      return true;
    }
  }
  if (def.returnExpr.has_value() && exprCallsInlineCppStorage(*def.returnExpr, byPath)) {
    return true;
  }
  return false;
}

bool emitInlineForeignCall(const InlineCallContext &context) {
  auto &function = context.function;
  if (context.setupStage.outModule == nullptr) {
    context.error =
        "internal error: foreign call lowering has no module for " + context.callee.fullPath;
    return false;
  }
  IrForeignImport import;
  std::string resultType;
  InlineCppStorage inlineStorage;
  int32_t resultBase = -1;
  if (!describeForeignCall(context, import, resultType, inlineStorage) ||
      !emitForeignArguments(context, import, inlineStorage, resultBase)) {
    return false;
  }
  const bool returnsValue = import.returnKind != IrForeignValueKind::Void;
  const bool resultInCLayout =
      resultByValue(import) && import.parameterPointees.back().front() == '@';
  uint64_t importIndex = 0;
  if (!foreignImportIndex(context.setupStage.outModule->foreignImports,
                          import,
                          context.callee.fullPath,
                          context.error,
                          importIndex)) {
    return false;
  }
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::CallForeign, importIndex);
  emitNarrowIntegerCut(narrowIntegerForTypeName(resultType), [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(function.instructions).emit(op, imm);
  });
  if (resultBase >= 0) {
    if (context.requireValue) {
      IrLowererFunctionEmitter(function.instructions)
          .emit(resultInCLayout
                    ? IrInstruction{IrOpcode::LoadLocal, static_cast<uint64_t>(resultBase)}
                    : IrInstruction{IrOpcode::AddressOfLocal, static_cast<uint64_t>(resultBase)});
    }
    return true;
  }
  if (returnsValue && !context.requireValue) {
    IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::Pop, 0);
    return true;
  }
  if (import.returnKind == IrForeignValueKind::Pointer) {
    // Wrap the returned address in a RawPointer struct in fresh slots.
    StructSlotLayoutInfo layout;
    int32_t addressSlot = 0;
    if (!rawPointerLayout(context,
                          layout,
                          addressSlot,
                          false,
                          resultType.rfind("/std/ffi/", 0) == 0 ? std::string() : resultType)) {
      return false;
    }
    const int32_t baseLocal = context.nextLocal;
    context.nextLocal += layout.totalSlots;
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + addressSlot));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::PushI32,
              static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(function.instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  }
  return true;
}

} // namespace primec::ir_lowerer
