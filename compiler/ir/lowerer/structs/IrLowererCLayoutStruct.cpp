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

// The full path of the struct a field of `parentPath` names as `envelope`: as written, else beside the parent, else at
// the root.
static std::string resolveFieldStructPath(const LowerSetupStageState &setupStage,
                                          const std::string &parentPath,
                                          const std::string &envelope) {
  if (setupStage.defMap.count(envelope) > 0) {
    return envelope;
  }
  const size_t slash = parentPath.find_last_of('/');
  if (slash != std::string::npos && !envelope.empty() && envelope.front() != '/') {
    const std::string beside = parentPath.substr(0, slash + 1) + envelope;
    if (setupStage.defMap.count(beside) > 0) {
      return beside;
    }
  }
  return envelope.empty() || envelope.front() == '/' ? envelope : "/" + envelope;
}

// Adds the fields of the struct `path` to `out`, each name prefixed with `prefix` and each offset moved by `base`; false
// when a field is neither a scalar nor a `layout(c)` struct of such fields.
static bool appendCLayoutFields(const LowerSetupStageState &setupStage,
                                const std::string &path,
                                const std::string &prefix,
                                uint32_t base,
                                CLayoutStructInfo &out,
                                int depth) {
  const auto definition = setupStage.defMap.find(path);
  if (depth > 16 || definition == setupStage.defMap.end() || definition->second == nullptr ||
      !hasLayoutTransform(*definition->second)) {
    return false;
  }
  const IrStructLayout *layout = findStructLayout(*setupStage.outModule, path);
  if (layout == nullptr) {
    return false;
  }
  for (const IrStructField &field : layout->fields) {
    if (field.isStatic) {
      continue;
    }
    const std::string name = prefix + field.name;
    if (const std::optional<IrForeignValueKind> kind = cLayoutScalarKind(field.envelope)) {
      out.fields.push_back({name, *kind, base + field.offsetBytes, false, 0});
      continue;
    }
    const std::string nestedPath = resolveFieldStructPath(setupStage, path, field.envelope);
    const IrStructLayout *nested = findStructLayout(*setupStage.outModule, nestedPath);
    if (nested == nullptr) {
      return false;
    }
    out.fields.push_back(
        {name, IrForeignValueKind::U64, base + field.offsetBytes, true, nested->totalSizeBytes});
    if (!appendCLayoutFields(
            setupStage, nestedPath, name + ".", base + field.offsetBytes, out, depth + 1)) {
      return false;
    }
  }
  return true;
}

std::shared_ptr<const CLayoutStructInfo> flatCLayoutStruct(const LowerSetupStageState &setupStage,
                                                           const std::string &structPath) {
  if (!cLayoutStructsOn || setupStage.outModule == nullptr) {
    return nullptr;
  }
  const IrStructLayout *layout = findStructLayout(*setupStage.outModule, structPath);
  if (layout == nullptr) {
    return nullptr;
  }
  auto info = std::make_shared<CLayoutStructInfo>();
  info->sizeBytes = layout->totalSizeBytes;
  if (!appendCLayoutFields(setupStage, structPath, "", 0, *info, 0) || info->fields.empty()) {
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

// The dotted path of the field access `expr` below its root name (`inner.x` for `a.inner.x`) and the root, or false.
static bool fieldPathOf(const Expr &expr, std::string &path, const Expr *&root) {
  const Expr *current = &expr;
  path.clear();
  while (current->kind() == Expr::Kind::Call && current->isFieldAccess &&
         current->args().size() == 1) {
    path = path.empty() ? current->name() : current->name() + "." + path;
    current = &current->args().front();
  }
  root = current;
  return !path.empty() && current->kind() == Expr::Kind::Name;
}

bool resolveCLayoutPlace(const Expr &expr,
                         const LocalMap &locals,
                         CLayoutPlace &place,
                         std::string &error) {
  std::string path;
  const Expr *root = nullptr;
  if (!fieldPathOf(expr, path, root)) {
    return false;
  }
  const LocalInfo *local = cLayoutLocalOf(*root, locals);
  if (local == nullptr) {
    return false;
  }
  const CLayoutField *field = findCLayoutField(*local->cLayout, path);
  if (field == nullptr) {
    error = "unknown struct field: " + path;
    return false;
  }
  place = {local, field};
  return true;
}

static void emitCLayoutAddress(std::vector<IrInstruction> &instructions,
                               const LocalInfo &local,
                               uint32_t offsetBytes) {
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(local.index)});
  if (offsetBytes != 0) {
    instructions.push_back({IrOpcode::PushI64, offsetBytes});
    instructions.push_back({IrOpcode::AddI64, 0});
  }
}

void emitCLayoutFieldAddress(std::vector<IrInstruction> &instructions,
                             const LocalInfo &local,
                             const CLayoutField &field) {
  emitCLayoutAddress(instructions, local, field.offsetBytes);
}

bool resolveCLayoutStructValue(const Expr &expr, const LocalMap &locals, CLayoutValue &value) {
  const Expr *source = &expr;
  if (source->kind() == Expr::Kind::Call && !source->isFieldAccess && !source->isBraceConstructor &&
      source->name() == "move" && source->args().size() == 1) {
    source = &source->args().front();
  }
  if (const LocalInfo *local = cLayoutLocalOf(*source, locals)) {
    value = {local, 0, local->cLayout->sizeBytes};
    return true;
  }
  CLayoutPlace place;
  std::string ignored;
  if (resolveCLayoutPlace(*source, locals, place, ignored) && place.field->isStruct) {
    value = {place.local, place.field->offsetBytes, place.field->sizeBytes};
    return true;
  }
  return false;
}

void emitCLayoutCopy(std::vector<IrInstruction> &instructions,
                     const LocalInfo &destination,
                     uint32_t destinationOffset,
                     const CLayoutValue &source) {
  uint32_t done = 0;
  while (done < source.sizeBytes) {
    const uint32_t left = source.sizeBytes - done;
    const IrForeignValueKind kind = left >= 8   ? IrForeignValueKind::U64
                                    : left >= 4 ? IrForeignValueKind::U32
                                    : left >= 2 ? IrForeignValueKind::U16
                                                : IrForeignValueKind::U8;
    const uint32_t width = left >= 8 ? 8u : left >= 4 ? 4u : left >= 2 ? 2u : 1u;
    emitCLayoutAddress(instructions, destination, destinationOffset + done);
    emitCLayoutAddress(instructions, *source.local, source.offsetBytes + done);
    instructions.push_back({IrOpcode::LoadWidth, static_cast<uint64_t>(kind)});
    instructions.push_back({IrOpcode::StoreWidth, static_cast<uint64_t>(kind)});
    instructions.push_back({IrOpcode::Pop, 0});
    done += width;
  }
}

std::optional<bool> emitCLayoutPlace(const Expr &target,
                                     const LocalMap &locals,
                                     std::vector<IrInstruction> &instructions,
                                     std::string &error) {
  CLayoutPlace place;
  std::string placeError;
  if (!resolveCLayoutPlace(target, locals, place, placeError)) {
    if (placeError.empty()) {
      return std::nullopt;
    }
    error = placeError;
    return false;
  }
  emitCLayoutFieldAddress(instructions, *place.local, *place.field);
  return true;
}

bool emitCLayoutStructAssign(const LocalInfo &destination,
                             uint32_t offsetBytes,
                             uint32_t sizeBytes,
                             const std::string &targetName,
                             const Expr &value,
                             const LocalMap &locals,
                             std::vector<IrInstruction> &instructions,
                             std::string &error) {
  CLayoutValue source;
  if (!resolveCLayoutStructValue(value, locals, source) || source.sizeBytes != sizeBytes) {
    error = "a layout(c) struct in C layout is assigned from another one only for now (calls are "
            "TODO-7925): " +
            targetName;
    return false;
  }
  emitCLayoutCopy(instructions, destination, offsetBytes, source);
  instructions.push_back({IrOpcode::PushI64, 0});
  return true;
}

// Reserves the zeroed 8-byte cells (consecutive frame locals, zeroed so the frame covers them) of a C-layout local of `layout` and stores their machine address in `info.index`.
static void allocCLayoutCells(std::vector<IrInstruction> &instructions,
                              int32_t &nextLocal,
                              const std::shared_ptr<const CLayoutStructInfo> &layout,
                              LocalInfo &info) {
  const uint32_t cells = layout->sizeBytes == 0 ? 1 : (layout->sizeBytes + 7u) / 8u;
  const int32_t baseLocal = nextLocal;
  nextLocal += static_cast<int32_t>(cells);
  for (uint32_t cell = 0; cell < cells; ++cell) {
    instructions.push_back({IrOpcode::PushI64, 0});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal) + cell});
  }
  info.cLayout = layout;
  instructions.push_back({IrOpcode::AddressOfLocalBytes, static_cast<uint64_t>(baseLocal)});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(info.index)});
}

bool bindCLayoutInlineParameter(const Expr &param,
                                LocalInfo &paramInfo,
                                const Expr &arg,
                                const LocalMap &callerLocals,
                                int32_t &nextLocal,
                                LocalMap &calleeLocals,
                                std::vector<IrInstruction> &instructions,
                                bool &bound,
                                std::string &error) {
  bound = false;
  CLayoutValue value;
  if (!resolveCLayoutStructValue(arg, callerLocals, value)) {
    return true;
  }
  if (paramInfo.kind != LocalInfo::Kind::Value ||
      value.local->structTypeName != paramInfo.structTypeName ||
      value.sizeBytes != value.local->cLayout->sizeBytes) {
    error = "a layout(c) struct in C layout is passed to a parameter of the same struct type only "
            "for now: " +
            param.name();
    return false;
  }
  allocCLayoutCells(instructions, nextLocal, value.local->cLayout, paramInfo);
  emitCLayoutCopy(instructions, paramInfo, 0, value);
  calleeLocals.emplace(param.name(), paramInfo);
  bound = true;
  return true;
}

// Stores the arguments of the brace constructor `init` of the struct `callee` into the bytes of `local`, each field at
// its offset and width; a field that is a nested struct is built by its own brace constructor, at its offset.
static bool storeCLayoutConstructor(const StatementServices &s,
                                    const Expr &init,
                                    const Definition &callee,
                                    const std::string &prefix,
                                    const LocalInfo &local,
                                    LocalMap &localsIn) {
  std::vector<Expr> params;
  std::vector<const Expr *> orderedArgs;
  std::vector<const Expr *> packedArgs;
  size_t packedParamIndex = 0;
  if (!buildInlineCallOrderedArguments(init,
                                       callee,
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
  for (size_t i = 0; i < params.size(); ++i) {
    const CLayoutField *field = findCLayoutField(*local.cLayout, prefix + params[i].name());
    if (field == nullptr) {
      s.error = "unknown struct field: " + params[i].name();
      return false;
    }
    if (field->isStruct) {
      const Expr &inner = *orderedArgs[i];
      const Definition *innerCallee =
          inner.kind() == Expr::Kind::Call && inner.isBraceConstructor && !inner.isFieldAccess
              ? s.resolveDefinitionCall(inner)
              : nullptr;
      if (innerCallee == nullptr) {
        CLayoutValue value;
        if (resolveCLayoutStructValue(inner, localsIn, value) &&
            value.sizeBytes == field->sizeBytes) {
          emitCLayoutCopy(instructions, local, field->offsetBytes, value);
          continue;
        }
        s.error =
            "a nested layout(c) struct in C layout is built with Type{...} or copied from another "
            "one only for now (calls are TODO-7925): " +
            field->name;
        return false;
      }
      if (!storeCLayoutConstructor(s, inner, *innerCallee, field->name + ".", local, localsIn)) {
        return false;
      }
      continue;
    }
    emitCLayoutFieldAddress(instructions, local, *field);
    if (!s.emitExpr(*orderedArgs[i], localsIn)) {
      return false;
    }
    instructions.push_back({IrOpcode::StoreWidth, static_cast<uint64_t>(field->kind)});
    instructions.push_back({IrOpcode::Pop, 0});
  }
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
  const bool isBuild = init.isBraceConstructor && !init.isFieldAccess && callee != nullptr &&
                       callee->fullPath == info.structTypeName;
  CLayoutValue copied;
  if (!isBuild && !(resolveCLayoutStructValue(init, localsIn, copied) &&
                    copied.sizeBytes == layout->sizeBytes)) {
    s.error = "a layout(c) struct in C layout is built with " + info.structTypeName +
              "{...} or copied from another one only for now (calls are TODO-7925): " + stmt.name();
    return false;
  }
  std::vector<IrInstruction> &instructions = s.function.instructions;
  info.index = s.nextLocal++;
  allocCLayoutCells(instructions, s.nextLocal, layout, info);
  if (isBuild) {
    if (!storeCLayoutConstructor(s, init, *callee, "", info, localsIn)) {
      return false;
    }
  } else {
    emitCLayoutCopy(instructions, info, 0, copied);
  }
  localsIn.emplace(stmt.name(), info);
  return true;
}

} // namespace primec::ir_lowerer
