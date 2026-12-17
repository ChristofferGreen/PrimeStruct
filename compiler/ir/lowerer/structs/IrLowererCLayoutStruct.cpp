#include "structs/IrLowererCLayoutStruct.h"

#include <string_view>

#include "calls/IrLowererCallHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

namespace {

thread_local bool cLayoutStructsOn = false;

// The C type alias names of /std/ffi are the same types as their targets.
std::string_view aliasTarget(std::string_view name) {
  if (name == "c_char")
    return "i8";
  if (name == "c_short")
    return "i16";
  if (name == "c_int" || name == "int")
    return "i32";
  if (name == "c_uint")
    return "u32";
  if (name == "c_long" || name == "c_ssize")
    return "i64";
  if (name == "c_ulong" || name == "c_size")
    return "u64";
  return name;
}

bool hasLayoutTransform(const Definition &definition) {
  for (const auto &transform : definition.transforms) {
    if (transform.name == "layout") {
      return true;
    }
  }
  return false;
}

const IrStructLayout *findStructLayout(const IrModule &module, const std::string &path) {
  for (const IrStructLayout &candidate : module.structLayouts) {
    if (candidate.name == path) {
      return &candidate;
    }
  }
  return nullptr;
}

} // namespace

CLayoutStructsScope::CLayoutStructsScope(bool enabled) : saved_(cLayoutStructsOn) {
  cLayoutStructsOn = enabled;
}

CLayoutStructsScope::~CLayoutStructsScope() {
  cLayoutStructsOn = saved_;
}

bool cLayoutStructsEnabled() {
  return cLayoutStructsOn;
}

std::optional<IrForeignValueKind> cLayoutScalarKind(const std::string &envelope) {
  const std::string_view type = aliasTarget(envelope);
  if (type == "i8")
    return IrForeignValueKind::I8;
  if (type == "i16")
    return IrForeignValueKind::I16;
  if (type == "i32")
    return IrForeignValueKind::I32;
  if (type == "i64")
    return IrForeignValueKind::I64;
  if (type == "u8")
    return IrForeignValueKind::U8;
  if (type == "u16")
    return IrForeignValueKind::U16;
  if (type == "u32")
    return IrForeignValueKind::U32;
  if (type == "u64")
    return IrForeignValueKind::U64;
  if (type == "f32")
    return IrForeignValueKind::F32;
  if (type == "f64")
    return IrForeignValueKind::F64;
  if (type == "bool")
    return IrForeignValueKind::Bool;
  return std::nullopt;
}

std::shared_ptr<const CLayoutStructInfo> flatCLayoutStruct(const LowerSetupStageState &setupStage,
                                                           const std::string &structPath) {
  if (!cLayoutStructsOn || setupStage.outModule == nullptr) {
    return nullptr;
  }
  const auto definition = setupStage.defMap.find(structPath);
  if (definition == setupStage.defMap.end() || definition->second == nullptr ||
      !hasLayoutTransform(*definition->second)) {
    return nullptr;
  }
  const IrStructLayout *layout = findStructLayout(*setupStage.outModule, structPath);
  if (layout == nullptr) {
    return nullptr;
  }
  auto info = std::make_shared<CLayoutStructInfo>();
  info->sizeBytes = layout->totalSizeBytes;
  for (const IrStructField &field : layout->fields) {
    if (field.isStatic) {
      continue;
    }
    const std::optional<IrForeignValueKind> kind = cLayoutScalarKind(field.envelope);
    if (!kind.has_value()) {
      return nullptr;
    }
    info->fields.push_back({field.name, *kind, field.offsetBytes});
  }
  if (info->fields.empty()) {
    return nullptr;
  }
  return info;
}

const CLayoutField *findCLayoutField(const CLayoutStructInfo &layout, const std::string &name) {
  for (const CLayoutField &field : layout.fields) {
    if (field.name == name) {
      return &field;
    }
  }
  return nullptr;
}

const LocalInfo *cLayoutLocalOf(const Expr &expr, const LocalMap &locals) {
  if (expr.kind() != Expr::Kind::Name) {
    return nullptr;
  }
  const auto found = locals.find(expr.name());
  return found != locals.end() && found->second.cLayout != nullptr ? &found->second : nullptr;
}

void emitCLayoutFieldAddress(std::vector<IrInstruction> &instructions,
                             const LocalInfo &local,
                             const CLayoutField &field) {
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(local.index)});
  if (field.offsetBytes != 0) {
    instructions.push_back({IrOpcode::PushI64, field.offsetBytes});
    instructions.push_back({IrOpcode::AddI64, 0});
  }
}

std::optional<bool> emitCLayoutPlace(const Expr &target,
                                     const LocalMap &locals,
                                     std::vector<IrInstruction> &instructions,
                                     std::string &error) {
  if (target.kind() != Expr::Kind::Call || !target.isFieldAccess || target.args().size() != 1) {
    return std::nullopt;
  }
  const LocalInfo *receiver = cLayoutLocalOf(target.args().front(), locals);
  if (receiver == nullptr) {
    return std::nullopt;
  }
  const CLayoutField *field = findCLayoutField(*receiver->cLayout, target.name());
  if (field == nullptr) {
    error = "unknown struct field: " + target.name();
    return false;
  }
  emitCLayoutFieldAddress(instructions, *receiver, *field);
  return true;
}

std::optional<bool> tryLowerCLayoutStructBinding(const StatementServices &s,
                                                 const Expr &stmt,
                                                 const Expr &init,
                                                 LocalInfo &info,
                                                 LocalMap &localsIn) {
  const bool isValue = info.kind == LocalInfo::Kind::Value ||
                       (info.kind == LocalInfo::Kind::Array && info.structFieldCount > 0);
  if (!cLayoutStructsEnabled() || !isValue || info.structTypeName.empty()) {
    return std::nullopt;
  }
  const std::shared_ptr<const CLayoutStructInfo> layout =
      flatCLayoutStruct(s.setupStage, info.structTypeName);
  if (layout == nullptr) {
    return std::nullopt;
  }
  const Definition *callee =
      init.kind() == Expr::Kind::Call ? s.resolveDefinitionCall(init) : nullptr;
  if (!init.isBraceConstructor || init.isFieldAccess || callee == nullptr ||
      callee->fullPath != info.structTypeName) {
    s.error = "a layout(c) struct in C layout is built with " + info.structTypeName +
              "{...} only for now (copies and calls are TODO-7912): " + stmt.name();
    return false;
  }
  std::vector<Expr> params;
  std::vector<const Expr *> orderedArgs;
  std::vector<const Expr *> packedArgs;
  size_t packedParamIndex = 0;
  if (!buildInlineCallOrderedArguments(init,
                                       *callee,
                                       s.structNames,
                                       localsIn,
                                       params,
                                       orderedArgs,
                                       packedArgs,
                                       packedParamIndex,
                                       s.error)) {
    return false;
  }
  if (!packedArgs.empty() || params.size() != orderedArgs.size()) {
    s.error = "struct constructors do not support variadic field packs";
    return false;
  }
  std::vector<IrInstruction> &instructions = s.function.instructions;
  // The bytes are consecutive 8-byte locals, zeroed so the frame covers them; the machine address of the first one is
  // the local's value.
  const uint32_t cells = (layout->sizeBytes + 7u) / 8u;
  const int32_t baseLocal = s.nextLocal;
  s.nextLocal += static_cast<int32_t>(cells == 0 ? 1 : cells);
  for (uint32_t cell = 0; cell < (cells == 0 ? 1 : cells); ++cell) {
    instructions.push_back({IrOpcode::PushI64, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal) + cell});
  }
  info.index = s.nextLocal++;
  info.cLayout = layout;
  instructions.push_back({IrOpcode::AddressOfLocalBytes, static_cast<uint64_t>(baseLocal)});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
  for (size_t i = 0; i < params.size(); ++i) {
    const CLayoutField *field = findCLayoutField(*layout, params[i].name());
    if (field == nullptr) {
      s.error = "unknown struct field: " + params[i].name();
      return false;
    }
    emitCLayoutFieldAddress(instructions, info, *field);
    if (!s.emitExpr(*orderedArgs[i], localsIn)) {
      return false;
    }
    instructions.push_back({IrOpcode::StoreWidth, static_cast<uint64_t>(field->kind)});
    instructions.push_back({IrOpcode::Pop, 0});
  }
  localsIn.emplace(stmt.name(), info);
  return true;
}

} // namespace primec::ir_lowerer
