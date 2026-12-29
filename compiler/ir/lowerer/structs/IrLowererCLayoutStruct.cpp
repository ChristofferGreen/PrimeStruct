#include "core/IrLowererFunctionEmitter.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "structs/IrLowererCLayoutSlotConvert.h"

#include <string_view>

#include "primec/support/CollectionHelperNames.h"

#include "calls/IrLowererCallHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

namespace {

thread_local bool cLayoutStructsOn = false;
thread_local const LowerSetupStageState *cLayoutSetup = nullptr;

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

bool hasLayoutTransform(const HirDefinitionView &definition) {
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

CLayoutSetupScope::CLayoutSetupScope(const LowerSetupStageState *setupStage)
    : saved_(cLayoutSetup) {
  cLayoutSetup = setupStage;
}

CLayoutSetupScope::~CLayoutSetupScope() {
  cLayoutSetup = saved_;
}

std::shared_ptr<const CLayoutStructInfo> cLayoutOfPath(const std::string &structPath) {
  return cLayoutSetup == nullptr ? nullptr : flatCLayoutStruct(*cLayoutSetup, structPath);
}

const std::unordered_set<std::string> &cLayoutStructNames() {
  static const std::unordered_set<std::string> none;
  return cLayoutSetup == nullptr ? none : cLayoutSetup->structNames;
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
      out.fields.push_back({name, *kind, base + field.offsetBytes, false, 0, {}});
      continue;
    }
    const std::string nestedPath = resolveFieldStructPath(setupStage, path, field.envelope);
    const IrStructLayout *nested = findStructLayout(*setupStage.outModule, nestedPath);
    if (nested == nullptr) {
      return false;
    }
    out.fields.push_back({name,
                          IrForeignValueKind::U64,
                          base + field.offsetBytes,
                          true,
                          nested->totalSizeBytes,
                          nestedPath});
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

const LocalInfo *cLayoutLocalOf(const HirExprView &expr, const LocalMap &locals) {
  if (expr.kind() != HirExprKind::Name) {
    return nullptr;
  }
  const auto found = locals.find(expr.name());
  return found != locals.end() && found->second.cLayout != nullptr ? &found->second : nullptr;
}

// The dotted path of the field access `expr` below its root name (`inner.x` for `a.inner.x`) and the root, or false.
static bool fieldPathOf(const HirExprView &expr, std::string &path, HirExprPtr &root) {
  HirExprPtr current = HirExprPtr(expr);
  path.clear();
  while (current->kind() == HirExprKind::Call && current->isFieldAccess &&
         current->args().size() == 1) {
    path = path.empty() ? current->name() : current->name() + "." + path;
    current = HirExprPtr(current->args().front());
  }
  root = current;
  return !path.empty();
}

bool resolveCLayoutPlace(const HirExprView &expr,
                         const LocalMap &locals,
                         CLayoutPlace &place,
                         std::string &error) {
  std::string path;
  HirExprPtr root = nullptr;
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
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(local.index));
  if (offsetBytes != 0) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  }
}

void emitCLayoutFieldAddress(std::vector<IrInstruction> &instructions,
                             const LocalInfo &local,
                             const CLayoutField &field) {
  emitCLayoutAddress(instructions, local, field.offsetBytes);
}

bool isStructValueKind(const LocalInfo &info) {
  return !info.structTypeName.empty() &&
         (info.kind == LocalInfo::Kind::Value || info.kind == LocalInfo::Kind::Reference ||
          (info.kind == LocalInfo::Kind::Array && info.structFieldCount > 0));
}

bool resolveCLayoutStructValue(const HirExprView &expr,
                               const LocalMap &locals,
                               CLayoutValue &value) {
  HirExprPtr source = HirExprPtr(expr);
  if (source->kind() == HirExprKind::Call && !source->isFieldAccess &&
      !source->isBraceConstructor && source->name() == "move" && source->args().size() == 1) {
    source = HirExprPtr(source->args().front());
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
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadWidth, static_cast<uint64_t>(kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreWidth, static_cast<uint64_t>(kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    done += width;
  }
}

std::optional<bool>
tryEmitCLayoutAssignThroughPointer(const HirExprView &value,
                                   const LocalMap &locals,
                                   const std::function<int32_t()> &allocTempLocal,
                                   std::vector<IrInstruction> &instructions) {
  CLayoutValue source;
  if (!cLayoutStructsEnabled() || !resolveCLayoutStructValue(value, locals, source)) {
    return std::nullopt;
  }
  const int32_t destination = allocTempLocal();
  const int32_t from = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destination));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(source.local->index));
  if (source.offsetBytes != 0) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, source.offsetBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, static_cast<uint64_t>(from));
  uint32_t done = 0;
  while (done < source.sizeBytes) {
    const uint32_t left = source.sizeBytes - done;
    const IrForeignValueKind kind = left >= 8   ? IrForeignValueKind::U64
                                    : left >= 4 ? IrForeignValueKind::U32
                                    : left >= 2 ? IrForeignValueKind::U16
                                                : IrForeignValueKind::U8;
    const uint32_t width = left >= 8 ? 8u : left >= 4 ? 4u : left >= 2 ? 2u : 1u;
    for (const int32_t base : {destination, from}) {
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(base));
      if (done != 0) {
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, done);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      }
      if (base == destination) {
        continue;
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadWidth, static_cast<uint64_t>(kind));
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreWidth, static_cast<uint64_t>(kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    done += width;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destination));
  return true;
}

std::optional<bool> emitCLayoutPlace(const HirExprView &target,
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

void emitCLayoutCopyFromAddress(std::vector<IrInstruction> &instructions,
                                const LocalInfo &destination,
                                uint32_t destinationOffset,
                                int32_t sourceAddressLocal,
                                uint32_t sizeBytes) {
  uint32_t done = 0;
  while (done < sizeBytes) {
    const uint32_t left = sizeBytes - done;
    const IrForeignValueKind kind = left >= 8   ? IrForeignValueKind::U64
                                    : left >= 4 ? IrForeignValueKind::U32
                                    : left >= 2 ? IrForeignValueKind::U16
                                                : IrForeignValueKind::U8;
    const uint32_t width = left >= 8 ? 8u : left >= 4 ? 4u : left >= 2 ? 2u : 1u;
    emitCLayoutAddress(instructions, destination, destinationOffset + done);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sourceAddressLocal));
    if (done != 0) {
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, done);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadWidth, static_cast<uint64_t>(kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreWidth, static_cast<uint64_t>(kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    done += width;
  }
}

// `at(items, i)`, `location(x)`, `move(x)` and the like yield a struct address that is not the address of C bytes (an
// element of a collection keeps its slots; `move` of a local is handled as the local).
static bool isSlotStructAccessor(const HirExprView &expr) {
  const std::string &name = expr.name();
  return name == "move" || name == "at" || name == "at_unsafe" || name == "get" ||
         name == "location" || name == "take" || name == "borrow" ||
         name == collection_helpers::kAtRef;
}

// `at(items, i)` / `at_unsafe(items, i)` of an `array<S>`: the element keeps its slots, so the address it yields is a
// virtual slot address.
bool isCLayoutSlotElementExpr(const HirExprView &expr) {
  return expr.kind() == HirExprKind::Call && !expr.isFieldAccess && !expr.isBinding &&
         expr.args().size() == 2 && (expr.name() == "at" || expr.name() == "at_unsafe");
}

bool rejectSlotStructLocation(
    const HirExprView &target,
    const LocalMap &locals,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    std::string &error) {
  if (!cLayoutStructsEnabled() || target.kind() != HirExprKind::Call || target.isBinding) {
    return false;
  }
  CLayoutPlace place;
  std::string ignored;
  if (target.isFieldAccess && resolveCLayoutPlace(target, locals, place, ignored)) {
    return false;
  }
  if (!target.isFieldAccess && !isCLayoutSlotElementExpr(target)) {
    return false;
  }
  const std::string path = inferStructExprPath(target, locals);
  if (path.empty() || cLayoutOfPath(path) == nullptr) {
    return false;
  }
  error = "a pointer to a layout(c) struct in C layout points at its C bytes, so location of a "
          "struct that "
          "lives in slots (an element of an array or a field of a slot struct) is not built: " +
          path;
  return true;
}

bool isCLayoutCallExpr(
    const HirExprView &expr,
    const std::string &structPath,
    const LocalMap &locals,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath) {
  return cLayoutStructsEnabled() && expr.kind() == HirExprKind::Call && !expr.isBraceConstructor &&
         !expr.isFieldAccess && !expr.isBinding && !isSlotStructAccessor(expr) &&
         !structPath.empty() && inferStructExprPath(expr, locals) == structPath;
}

bool emitCLayoutStructAssign(const LocalInfo &destination,
                             const CLayoutField *field,
                             const std::string &targetName,
                             const HirExprView &value,
                             const LocalMap &locals,
                             const CLayoutAssignServices &services,
                             std::vector<IrInstruction> &instructions,
                             std::string &error) {
  const uint32_t offsetBytes = field != nullptr ? field->offsetBytes : 0;
  const uint32_t sizeBytes = field != nullptr ? field->sizeBytes : destination.cLayout->sizeBytes;
  const std::string &structPath = field != nullptr ? field->structPath : destination.structTypeName;
  const auto &emitExpr = services.emitExpr;
  const auto &allocTempLocal = services.allocTempLocal;
  const auto &inferStructExprPath = services.inferStructExprPath;
  CLayoutValue source;
  if (resolveCLayoutStructValue(value, locals, source) && source.sizeBytes == sizeBytes) {
    emitCLayoutCopy(instructions, destination, offsetBytes, source);
  } else if (isCLayoutCallExpr(value, structPath, locals, inferStructExprPath)) {
    if (!emitExpr(value, locals)) {
      return false;
    }
    const int32_t addressLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addressLocal));
    emitCLayoutCopyFromAddress(instructions, destination, offsetBytes, addressLocal, sizeBytes);
  } else if (field == nullptr && services.slots != nullptr && isCLayoutSlotElementExpr(value) &&
             inferStructExprPath(value, locals) == structPath) {
    if (!emitExpr(value, locals)) {
      return false;
    }
    const int32_t addressLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addressLocal));
    if (!emitCLayoutFromSlots(instructions,
                              *services.slots,
                              structPath,
                              *destination.cLayout,
                              destination,
                              addressLocal,
                              error)) {
      return false;
    }
  } else {
    error = "a layout(c) struct in C layout is assigned from another one, a call result or an "
            "array element "
            "only: " +
            targetName;
    return false;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  return true;
}

std::optional<bool> tryEmitCLayoutCallFieldRead(
    const HirExprView &expr,
    const LocalMap &locals,
    LowerSetupStageState &setupStage,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    std::string &error) {
  std::string path;
  HirExprPtr root = nullptr;
  if (!cLayoutStructsEnabled() || !fieldPathOf(expr, path, root) ||
      root->kind() != HirExprKind::Call) {
    return std::nullopt;
  }
  const std::string structPath = inferStructExprPath(*root, locals);
  if (!isCLayoutCallExpr(*root, structPath, locals, inferStructExprPath)) {
    return std::nullopt;
  }
  const std::shared_ptr<const CLayoutStructInfo> layout = flatCLayoutStruct(setupStage, structPath);
  const CLayoutField *field = layout != nullptr ? findCLayoutField(*layout, path) : nullptr;
  if (field == nullptr) {
    return std::nullopt;
  }
  if (field->isStruct) {
    error = "a nested layout(c) struct of a call result is read through its fields only: " +
            field->name;
    return false;
  }
  std::vector<IrInstruction> &instructions = setupStage.function.instructions;
  if (!emitExpr(*root, locals)) {
    return false;
  }
  if (field->offsetBytes != 0) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, field->offsetBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadWidth, static_cast<uint64_t>(field->kind));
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
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal) + cell);
  }
  info.cLayout = layout;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocalBytes, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
}

bool bindCLayoutInlineParameter(const HirExprView &param,
                                LocalInfo &paramInfo,
                                const HirExprView &arg,
                                const LocalMap &callerLocals,
                                int32_t &nextLocal,
                                LocalMap &calleeLocals,
                                std::vector<IrInstruction> &instructions,
                                int32_t callAddressLocal,
                                const std::shared_ptr<const CLayoutStructInfo> &paramLayout,
                                bool &bound,
                                std::string &error,
                                const CLayoutSlotLayout *slotLayout) {
  bound = false;
  if (paramInfo.kind == LocalInfo::Kind::Reference) {
    return true;
  }
  if (callAddressLocal >= 0 && paramLayout != nullptr) {
    allocCLayoutCells(instructions, nextLocal, paramLayout, paramInfo);
    if (slotLayout != nullptr) {
      if (!emitCLayoutFromSlots(instructions,
                                *slotLayout,
                                paramInfo.structTypeName,
                                *paramLayout,
                                paramInfo,
                                callAddressLocal,
                                error)) {
        return false;
      }
    } else {
      emitCLayoutCopyFromAddress(
          instructions, paramInfo, 0, callAddressLocal, paramLayout->sizeBytes);
    }
    calleeLocals.emplace(param.name(), paramInfo);
    bound = true;
    return true;
  }
  CLayoutValue value;
  if (!resolveCLayoutStructValue(arg, callerLocals, value)) {
    return true;
  }
  if (!isStructValueKind(paramInfo) || value.local->structTypeName != paramInfo.structTypeName ||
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

static CLayoutBuildServices buildServicesOf(const StatementServices &s) {
  return {
      s.structNames,
      [&s](const HirExprView &call) { return s.resolveDefinitionCall(call); },
      [&s](const HirExprView &expr, const LocalMap &locals) { return s.emitExpr(expr, locals); },
      [&s]() { return s.allocTempLocal(); },
      [&s](const HirExprView &expr, const LocalMap &locals) {
        return s.inferStructExprPath(expr, locals);
      },
      s.function.instructions,
      s.error};
}

// Stores the arguments of the brace constructor `init` of the struct `callee` into the bytes of `local`, each field at
// its offset and width; a field that is a nested struct is built by its own brace constructor, at its offset.
static bool storeCLayoutConstructor(const CLayoutBuildServices &s,
                                    const HirExprView &init,
                                    const HirDefinitionView &callee,
                                    const std::string &prefix,
                                    const LocalInfo &local,
                                    LocalMap &localsIn) {
  HirParameterList params;
  std::vector<HirExprPtr> orderedArgs;
  std::vector<HirExprPtr> packedArgs;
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
  std::vector<IrInstruction> &instructions = s.instructions;
  for (size_t i = 0; i < params.size(); ++i) {
    const CLayoutField *field = findCLayoutField(*local.cLayout, prefix + params[i].name());
    if (field == nullptr) {
      s.error = "unknown struct field: " + params[i].name();
      return false;
    }
    if (field->isStruct) {
      const HirExprView inner = *orderedArgs[i];
      HirDefinitionPtr innerCallee =
          inner.kind() == HirExprKind::Call && inner.isBraceConstructor && !inner.isFieldAccess
              ? s.resolveDefinitionCall(inner)
              : nullptr;
      if (innerCallee == nullptr) {
        CLayoutValue value;
        if (resolveCLayoutStructValue(inner, localsIn, value) &&
            value.sizeBytes == field->sizeBytes) {
          emitCLayoutCopy(instructions, local, field->offsetBytes, value);
          continue;
        }
        if (isCLayoutCallExpr(inner, field->structPath, localsIn, s.inferStructExprPath)) {
          if (!s.emitExpr(inner, localsIn)) {
            return false;
          }
          const int32_t addressLocal = s.allocTempLocal();
          IrLowererFunctionEmitter(instructions)
              .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addressLocal));
          emitCLayoutCopyFromAddress(
              instructions, local, field->offsetBytes, addressLocal, field->sizeBytes);
          continue;
        }
        s.error =
            "a nested layout(c) struct in C layout is built with Type{...} or copied from another "
            "one only for now: " +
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
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreWidth, static_cast<uint64_t>(field->kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  }
  return true;
}

int32_t emitCLayoutResultBlock(std::vector<IrInstruction> &instructions,
                               int32_t &nextLocal,
                               const std::shared_ptr<const CLayoutStructInfo> &layout) {
  LocalInfo block;
  block.index = nextLocal++;
  allocCLayoutCells(instructions, nextLocal, layout, block);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(block.index));
  return block.index;
}

bool emitCLayoutValueAddress(const CLayoutBuildServices &s,
                             const HirExprView &arg,
                             const std::string &structPath,
                             const std::shared_ptr<const CLayoutStructInfo> &layout,
                             const LocalMap &locals,
                             int32_t &nextLocal) {
  CLayoutValue value;
  if (resolveCLayoutStructValue(arg, locals, value) && value.local->structTypeName == structPath &&
      value.sizeBytes == layout->sizeBytes) {
    IrLowererFunctionEmitter(s.instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(value.local->index));
    if (value.offsetBytes != 0) {
      IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::PushI64, value.offsetBytes);
      IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::AddI64, 0);
    }
    return true;
  }
  if (isCLayoutCallExpr(arg, structPath, locals, s.inferStructExprPath)) {
    return s.emitExpr(arg, locals);
  }
  HirDefinitionPtr callee =
      arg.kind() == HirExprKind::Call && arg.isBraceConstructor && !arg.isFieldAccess
          ? s.resolveDefinitionCall(arg)
          : nullptr;
  if (callee == nullptr || callee->fullPath != structPath) {
    s.error =
        "a layout(c) struct passed to C in C layout must be a struct value, a call result or a "
        "constructor of the same struct: " +
        structPath;
    return false;
  }
  LocalInfo block;
  block.index = nextLocal++;
  block.structTypeName = structPath;
  allocCLayoutCells(s.instructions, nextLocal, layout, block);
  LocalMap scratch = locals;
  if (!storeCLayoutConstructor(s, arg, *callee, "", block, scratch)) {
    return false;
  }
  IrLowererFunctionEmitter(s.instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(block.index));
  return true;
}

bool bindCLayoutParameterFromConstructor(const CLayoutBuildServices &s,
                                         const HirExprView &param,
                                         LocalInfo &paramInfo,
                                         const HirExprView &init,
                                         const LocalMap &callerLocals,
                                         int32_t &nextLocal,
                                         LocalMap &calleeLocals,
                                         const std::shared_ptr<const CLayoutStructInfo> &layout,
                                         bool &bound) {
  bound = false;
  if (paramInfo.kind == LocalInfo::Kind::Reference) {
    return true;
  }
  HirDefinitionPtr callee =
      init.kind() == HirExprKind::Call && init.isBraceConstructor && !init.isFieldAccess
          ? s.resolveDefinitionCall(init)
          : nullptr;
  if (callee == nullptr || callee->fullPath != paramInfo.structTypeName) {
    return true;
  }
  allocCLayoutCells(s.instructions, nextLocal, layout, paramInfo);
  LocalMap locals = callerLocals;
  if (!storeCLayoutConstructor(s, init, *callee, "", paramInfo, locals)) {
    return false;
  }
  calleeLocals.emplace(param.name(), paramInfo);
  bound = true;
  return true;
}

std::optional<bool> tryEmitCLayoutReturn(const StatementServices &s,
                                         const HirExprView &returnStmt,
                                         const std::string &structPath,
                                         LocalMap &locals) {
  if (!cLayoutStructsEnabled() || structPath.empty() || returnStmt.args().size() != 1) {
    return std::nullopt;
  }
  const std::shared_ptr<const CLayoutStructInfo> layout =
      flatCLayoutStruct(s.setupStage, structPath);
  if (layout == nullptr) {
    return std::nullopt;
  }
  if (s.activeInlineContext == nullptr && s.realCallStructReturnLocal < 0) {
    s.error = "a layout(c) struct in C layout is returned from inlined calls and real calls only";
    return false;
  }
  const HirExprView value = returnStmt.args().front();
  std::vector<IrInstruction> &instructions = s.function.instructions;
  CLayoutValue source;
  if (resolveCLayoutStructValue(value, locals, source) && source.sizeBytes == layout->sizeBytes) {
    // The callee body's locals are frame cells of the caller and stay put, but a loop re-enters them: copy.
    LocalInfo copy;
    copy.index = s.nextLocal++;
    allocCLayoutCells(instructions, s.nextLocal, layout, copy);
    emitCLayoutCopy(instructions, copy, 0, source);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(copy.index));
  } else if (value.kind() == HirExprKind::Call && value.isBraceConstructor &&
             !value.isFieldAccess) {
    HirDefinitionPtr callee = s.resolveDefinitionCall(value);
    if (callee == nullptr || callee->fullPath != structPath) {
      s.error = "a layout(c) struct in C layout is returned as a " + structPath +
                "{...}, a copy or a call result";
      return false;
    }
    LocalInfo fresh;
    fresh.index = s.nextLocal++;
    allocCLayoutCells(instructions, s.nextLocal, layout, fresh);
    if (!storeCLayoutConstructor(buildServicesOf(s), value, *callee, "", fresh, locals)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(fresh.index));
  } else if (isCLayoutCallExpr(value, structPath, locals, s.inferStructExprPath)) {
    if (!s.emitExpr(value, locals)) {
      return false;
    }
  } else {
    s.error = "a layout(c) struct in C layout is returned as a " + structPath +
              "{...}, a copy or a call result";
    return false;
  }
  if (s.activeInlineContext == nullptr) {
    // A real call: the bytes go into the caller's result block (a machine address), which the call returns.
    const int32_t sourceLocal = s.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(sourceLocal));
    for (uint32_t done = 0; done < layout->sizeBytes;) {
      const uint32_t left = layout->sizeBytes - done;
      const IrForeignValueKind kind = left >= 8   ? IrForeignValueKind::U64
                                      : left >= 4 ? IrForeignValueKind::U32
                                      : left >= 2 ? IrForeignValueKind::U16
                                                  : IrForeignValueKind::U8;
      for (const int32_t base : {s.realCallStructReturnLocal, sourceLocal}) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(base));
        if (done != 0) {
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, done);
          IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
        }
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadWidth, static_cast<uint64_t>(kind));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreWidth, static_cast<uint64_t>(kind));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
      done += left >= 8 ? 8u : left >= 4 ? 4u : left >= 2 ? 2u : 1u;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(s.realCallStructReturnLocal));
    if (!s.stateOut.emitSharedReturn || !s.stateOut.emitSharedReturn(IrOpcode::ReturnI64, -1)) {
      s.emitFileScopeCleanupAll();
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnI64, 0);
    }
    s.sawReturn = true;
    return true;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(s.activeInlineContext->returnLocal));
  s.activeInlineContext->returnJumps.push_back(
      IrLowererFunctionEmitter(instructions).currentPosition());
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  return true;
}

std::optional<bool> tryLowerCLayoutStructBinding(const StatementServices &s,
                                                 const HirExprView &stmt,
                                                 const HirExprView &init,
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
  HirDefinitionPtr callee =
      init.kind() == HirExprKind::Call ? s.resolveDefinitionCall(init) : nullptr;
  const bool isBuild = init.isBraceConstructor && !init.isFieldAccess && callee != nullptr &&
                       callee->fullPath == info.structTypeName;
  CLayoutValue copied;
  const bool isCallResult =
      !isBuild && isCLayoutCallExpr(init, info.structTypeName, localsIn, s.inferStructExprPath);
  const bool isSlotElement = !isBuild && !isCallResult && isCLayoutSlotElementExpr(init) &&
                             s.inferStructExprPath(init, localsIn) == info.structTypeName;
  if (!isBuild && !isCallResult && !isSlotElement &&
      !(resolveCLayoutStructValue(init, localsIn, copied) &&
        copied.sizeBytes == layout->sizeBytes)) {
    s.error = "a layout(c) struct in C layout is built with " + info.structTypeName +
              "{...} or copied from another one only for now: " + stmt.name();
    return false;
  }
  std::vector<IrInstruction> &instructions = s.function.instructions;
  info.index = s.nextLocal++;
  allocCLayoutCells(instructions, s.nextLocal, layout, info);
  if (isBuild) {
    if (!storeCLayoutConstructor(buildServicesOf(s), init, *callee, "", info, localsIn)) {
      return false;
    }
  } else if (isCallResult) {
    if (!s.emitExpr(init, localsIn)) {
      return false;
    }
    const int32_t addressLocal = s.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addressLocal));
    emitCLayoutCopyFromAddress(instructions, info, 0, addressLocal, layout->sizeBytes);
  } else if (isSlotElement) {
    if (!s.emitExpr(init, localsIn)) {
      return false;
    }
    const int32_t addressLocal = s.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addressLocal));
    if (!emitCLayoutFromSlots(instructions,
                              cLayoutSlotLayoutOf(s.resolveStructSlotLayout),
                              info.structTypeName,
                              *layout,
                              info,
                              addressLocal,
                              s.error)) {
      return false;
    }
  } else {
    emitCLayoutCopy(instructions, info, 0, copied);
  }
  localsIn.emplace(stmt.name(), info);
  return true;
}

} // namespace primec::ir_lowerer
