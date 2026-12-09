#include "primec/ir_lowerer/IrLowererInlineStructArgHelpers.h"

#include "primec/ast/AstFieldModifiers.h"
#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayField.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"

#include <limits>
#include <string_view>
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

bool isVectorStructPath(const std::string &structPath) {
  const std::string vectorTypePath = experimentalCollectionTypePath("vector", "Vector");
  return collection_helpers::isCollectionFamilyRoot(structPath, collection_helpers::CollectionFamily::Vector) || structPath == vectorTypePath ||
         structPath.rfind(vectorTypePath + "__", 0) == 0;
}

bool isSoaVectorStructPath(const std::string &structPath) {
  return collection_helpers::isCollectionFamilyRoot(structPath, collection_helpers::CollectionFamily::Soa) ||
         structPath == "std/collections/soa" ||
         structPath == collection_helpers::kCanonicalSoa ||
         structPath == "SoaVector" ||
         structPath == "/SoaVector" ||
         structPath == collection_paths::memberPath(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName) ||
         structPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0;
}

std::string stripGeneratedStructSuffix(std::string structPath) {
  const size_t leafStart = structPath.find_last_of('/');
  const size_t suffixStart =
      structPath.find("__", leafStart == std::string::npos ? 0 : leafStart + 1);
  if (suffixStart != std::string::npos) {
    structPath.erase(suffixStart);
  }
  return structPath;
}

std::string stripTemplateArguments(std::string structPath) {
  const size_t templateStart = structPath.find('<');
  if (templateStart != std::string::npos) {
    structPath.erase(templateStart);
  }
  return structPath;
}

std::string normalizedInternalSoaStorageLeaf(std::string structPath) {
  structPath = stripTemplateArguments(std::move(structPath));
  structPath = stripGeneratedStructSuffix(std::move(structPath));
  if (!structPath.empty() && structPath.front() == '/') {
    structPath.erase(structPath.begin());
  }
  const std::string Prefix = collection_paths::modulePrefixBare(collection_paths::kInternalSoaStorageFolder);
  if (structPath.rfind(Prefix, 0) == 0) {
    structPath.erase(0, Prefix.size());
  }
  if (structPath == "SoaColumn" || structPath == "SoaFieldView" ||
      structPath.rfind("SoaColumns", 0) == 0) {
    return structPath;
  }
  return {};
}

bool isCompatibleInternalSoaStorageFieldPath(const std::string &expectedStructPath,
                                             const std::string &actualStructPath) {
  const std::string expectedLeaf = normalizedInternalSoaStorageLeaf(expectedStructPath);
  if (expectedLeaf.empty()) {
    return false;
  }
  return expectedLeaf == normalizedInternalSoaStorageLeaf(actualStructPath);
}

bool isCompatibleInlineStructFieldPath(const std::string &expectedStructPath,
                                       const std::string &actualStructPath) {
  if (expectedStructPath == actualStructPath) {
    return true;
  }
  if (isVectorStructPath(expectedStructPath) && isVectorStructPath(actualStructPath)) {
    return true;
  }
  if (isSoaVectorStructPath(expectedStructPath) && isSoaVectorStructPath(actualStructPath)) {
    return true;
  }
  if (isCompatibleInternalSoaStorageFieldPath(expectedStructPath, actualStructPath)) {
    return true;
  }
  return stripGeneratedStructSuffix(expectedStructPath) ==
         stripGeneratedStructSuffix(actualStructPath);
}

std::string pathLeaf(std::string_view path) {
  const size_t slash = path.find_last_of('/');
  if (slash == std::string_view::npos) {
    return std::string(path);
  }
  return std::string(path.substr(slash + 1));
}

bool isCanonicalBraceBlock(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && expr.name() == "block" && expr.args().empty() &&
         expr.bodyArguments().size() == 1;
}

bool isExpectedStructBraceConstructor(const Expr &arg,
                                      const std::string &expectedStructPath) {
  if (isCanonicalBraceBlock(arg)) {
    return isExpectedStructBraceConstructor(arg.bodyArguments().front(), expectedStructPath);
  }
  if (arg.kind() != Expr::Kind::Call || arg.isMethodCall || arg.isFieldAccess ||
      arg.name().empty()) {
    return false;
  }
  const bool canonicalBraceBlock =
      arg.args().size() == 1 && isCanonicalBraceBlock(arg.args().front());
  if (!arg.isBraceConstructor && !canonicalBraceBlock) {
    return false;
  }

  std::string candidatePath = arg.name();
  if (candidatePath.find('/') == std::string::npos && !arg.namespacePrefix().empty()) {
    candidatePath = arg.namespacePrefix() == "/" ? "/" + candidatePath
                                                 : arg.namespacePrefix() + "/" + candidatePath;
  }
  if (isCompatibleInlineStructFieldPath(expectedStructPath, candidatePath)) {
    return true;
  }

  return arg.namespacePrefix().empty() && arg.name().find('/') == std::string::npos &&
         pathLeaf(expectedStructPath) == arg.name();
}

bool isExpectedUninitializedStructStorageField(const Expr &param,
                                               const std::string &expectedStructPath) {
  for (const Transform &transform : param.transforms()) {
    if (transform.name != "uninitialized" || transform.templateArgs.size() != 1) {
      continue;
    }
    if (isCompatibleInlineStructFieldPath(expectedStructPath, transform.templateArgs.front())) {
      return true;
    }
  }
  return false;
}

void materializeInlineStructFieldLocal(const StructSlotFieldInfo &field,
                                       int32_t baseLocal,
                                       int32_t &nextLocal,
                                       LocalInfo &fieldInfo,
                                       const EmitInstructionFn &emitInstruction) {
  if (!field.structPath.empty()) {
    if (fieldInfo.structTypeName.empty()) {
      fieldInfo.structTypeName = field.structPath;
    }
    const int32_t fieldPtrLocal = nextLocal++;
    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal + field.slotOffset));
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(fieldPtrLocal));
    fieldInfo.index = fieldPtrLocal;
    return;
  }
  fieldInfo.index = baseLocal + field.slotOffset;
}

// A `ctor_only` field is read by the defaults that follow it, but the struct does not store it: its value lives
// in locals of the constructing frame, outside the struct's block, and is copied from the argument the way a
// stored field is (a temporary argument is moved in, a place is copied).
struct UnstoredFieldEmitter {
  const ResolveInlineStructSlotLayoutFn &resolveStructSlotLayout;
  const InferInlineStructExprPathFn &inferStructExprPath;
  const ExprLocalsPredicateFn &emitExpr;
  const InferInlineStructFieldLocalInfoFn &inferFieldLocalInfo;
  const EmitInlineStructCopySlotsFn &emitStructCopySlots;
  const Int32ProviderFn &allocTempLocal;
  const EmitInstructionFn &emitInstruction;
  const std::function<bool(int32_t, int32_t, const StructSlotFieldInfo &)> &emitPlaceCopyHelpers;
  const std::function<bool(const Expr &, const LocalMap &)> &isTemporaryCopySource;
  int32_t &nextLocal;

  // The element struct path of the builtin `vector<T>` a place argument names (empty for scalars), when the
  // argument is a local (`Type{v}` parses it as `block() { v }`) whose element type is known.
  static std::optional<std::string> vectorPlaceElementPath(const Expr &arg,
                                                           const LocalMap &argLocals) {
    const Expr *place = &arg;
    if (place->kind() == Expr::Kind::Call && place->name() == "block" && place->args().empty() &&
        place->bodyArguments().size() == 1) {
      place = &place->bodyArguments().front();
    }
    if (place->kind() != Expr::Kind::Name) {
      return std::nullopt;
    }
    const auto argIt = argLocals.find(place->name());
    if (argIt == argLocals.end() || argIt->second.kind != LocalInfo::Kind::Vector ||
        argIt->second.isSoaVector) {
      return std::nullopt;
    }
    if (argIt->second.vectorElementLifecyclePath.has_value()) {
      return *argIt->second.vectorElementLifecyclePath;
    }
    if (argIt->second.valueKind != LocalInfo::ValueKind::Unknown) {
      return std::string{};
    }
    return std::nullopt;
  }

  bool emit(const std::string &calleePath,
            const Expr &param,
            const Expr &arg,
            const LocalMap &argLocals,
            LocalMap &structLocals,
            std::string &error) const {
    LocalInfo fieldInfo;
    if (!inferFieldLocalInfo(param, structLocals, fieldInfo, error)) {
      return false;
    }
    std::string structPath = fieldInfo.structTypeName;
    if (structPath.empty()) {
      structPath = inferStructExprPath(arg, argLocals);
    }
    if (structPath.empty()) {
      if (!emitExpr(arg, argLocals)) {
        return false;
      }
      fieldInfo.index = allocTempLocal();
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(fieldInfo.index));
      structLocals[param.name()] = std::move(fieldInfo);
      return true;
    }
    StructSlotLayoutInfo layout;
    if (!resolveStructSlotLayout(structPath, layout) || layout.totalSlots <= 0) {
      // The field's type is written as the instantiating module spells it (`Tally`, brought in by an import);
      // from the template's namespace that name resolves to nothing, but the argument knows its struct.
      const std::string argumentPath = inferStructExprPath(arg, argLocals);
      layout = StructSlotLayoutInfo{};
      if (argumentPath.empty() || argumentPath == structPath ||
          !resolveStructSlotLayout(argumentPath, layout) || layout.totalSlots <= 0) {
        layout = StructSlotLayoutInfo{};
      } else {
        // The first lookup failed and left its message; the lookup that worked is the answer.
        error.clear();
        structPath = argumentPath;
        fieldInfo.structTypeName = argumentPath;
      }
    }
    if (layout.totalSlots <= 0) {
      error = "internal error: no struct layout for the construction-only field " + calleePath +
              "::" + param.name();
      return false;
    }
    StructSlotFieldInfo field;
    field.name = param.name();
    field.slotOffset = 0;
    field.slotCount = layout.totalSlots;
    field.structPath = structPath;
    const int32_t baseLocal = nextLocal;
    nextLocal += layout.totalSlots;
    if (!emitExpr(arg, argLocals)) {
      return false;
    }
    const int32_t srcPtrLocal = allocTempLocal();
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
    if (!emitStructCopySlots(baseLocal, srcPtrLocal, layout.totalSlots)) {
      return false;
    }
    const bool temporaryArg = isTemporaryCopySource ? isTemporaryCopySource(arg, argLocals)
                                                    : shouldDisarmStructCopySourceExpr(arg);
    if (temporaryArg) {
      emitDisarmTemporaryStructAfterCopy(emitInstruction, srcPtrLocal, structPath);
    } else if (emitPlaceCopyHelpers) {
      const int32_t destPtrLocal = allocTempLocal();
      emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
      // A builtin `vector<T>` place gets a buffer of its own, with a copy of each element.
      if (fieldInfo.kind == LocalInfo::Kind::Vector && !fieldInfo.isSoaVector &&
          layout.totalSlots == 5) {
        if (const auto elementPath = vectorPlaceElementPath(arg, argLocals);
            elementPath.has_value()) {
          StructSlotFieldInfo vectorField = field;
          vectorField.structPath = vectorBuiltinStructNormalizedPath();
          vectorField.builtinVectorElementKnown = true;
          vectorField.builtinVectorElementStructPath = *elementPath;
          if (!emitPlaceCopyHelpers(destPtrLocal, srcPtrLocal, vectorField)) {
            return false;
          }
          materializeInlineStructFieldLocal(
              field, baseLocal, nextLocal, fieldInfo, emitInstruction);
          structLocals[param.name()] = std::move(fieldInfo);
          return true;
        }
      }
      if (!emitPlaceCopyHelpers(destPtrLocal, srcPtrLocal, field)) {
        return false;
      }
    }
    materializeInlineStructFieldLocal(field, baseLocal, nextLocal, fieldInfo, emitInstruction);
    structLocals[param.name()] = std::move(fieldInfo);
    return true;
  }
};

} // namespace

bool emitInlineStructDefinitionArguments(
    const std::string &calleePath,
    const std::vector<Expr> &params,
    const std::vector<const Expr *> &orderedArgs,
    const LocalMap &callerLocals,
    bool requireValue,
    int32_t &nextLocal,
    const ResolveInlineStructSlotLayoutFn &resolveStructSlotLayout,
    const ExprLocalsValueKindFn &inferExprKind,
    const InferInlineStructExprPathFn &inferStructExprPath,
    const ExprLocalsPredicateFn &emitExpr,
    const InferInlineStructFieldLocalInfoFn &inferFieldLocalInfo,
    const EmitInlineStructCopySlotsFn &emitStructCopySlots,
    const Int32ProviderFn &allocTempLocal,
    const EmitInstructionFn &emitInstruction,
    std::string &error,
    std::optional<int32_t> destBaseLocal,
    const std::function<bool(int32_t, int32_t, const StructSlotFieldInfo &)> &emitPlaceCopyHelpers,
    const std::function<bool(const Expr &, const LocalMap &)> &isTemporaryCopySource,
    const ReturnedArrayFieldInitFn &emitReturnedArrayFieldInit) {
  StructSlotLayoutInfo layout;
  if (!resolveStructSlotLayout(calleePath, layout)) {
    return false;
  }
  size_t unstoredCount = 0;
  for (const Expr &param : params) {
    if (isUnstoredConstructionField(param)) {
      ++unstoredCount;
    }
  }
  if (orderedArgs.size() != layout.fields.size() + unstoredCount) {
    error = "argument count mismatch";
    return false;
  }
  if (params.size() != layout.fields.size() + unstoredCount) {
    error = "internal error: struct field parameter mismatch";
    return false;
  }
  const UnstoredFieldEmitter unstoredEmitter{resolveStructSlotLayout,
                                             inferStructExprPath,
                                             emitExpr,
                                             inferFieldLocalInfo,
                                             emitStructCopySlots,
                                             allocTempLocal,
                                             emitInstruction,
                                             emitPlaceCopyHelpers,
                                             isTemporaryCopySource,
                                             nextLocal};
  const int32_t baseLocal = destBaseLocal.value_or(nextLocal);
  if (!destBaseLocal.has_value()) {
    nextLocal += layout.totalSlots;
  }
  if (requireValue) {
    emitInstruction(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(layout.totalSlots - 1)));
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
  }

  LocalMap structLocals = callerLocals;
  size_t storedIndex = 0;
  for (size_t paramIndex = 0; paramIndex < params.size(); ++paramIndex) {
    const Expr *arg = orderedArgs[paramIndex];
    const Expr &param = params[paramIndex];
    if (!arg) {
      error = "argument count mismatch";
      return false;
    }
    const bool usesDefaultInitializer = !param.args().empty() && arg == &param.args().front();
    const LocalMap &argLocals = usesDefaultInitializer ? structLocals : callerLocals;
    if (isUnstoredConstructionField(param)) {
      if (!unstoredEmitter.emit(calleePath, param, *arg, argLocals, structLocals, error)) {
        return false;
      }
      continue;
    }
    const StructSlotFieldInfo &field = layout.fields[storedIndex++];

    if (isOwnedArrayField(field)) {
      // The field owns a buffer of its own: clone the array value the argument yields into it. The clone reads
      // the array pointer from a slot, like a copy of a struct field does.
      if (!emitPlaceCopyHelpers) {
        error = "native backend cannot construct array field " + field.name + " of " + calleePath;
        return false;
      }
      if (!emitExpr(*arg, argLocals)) {
        return false;
      }
      const int32_t arrayLocal = allocTempLocal();
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(arrayLocal));
      const int32_t srcSlotPtrLocal = allocTempLocal();
      emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(arrayLocal));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(srcSlotPtrLocal));
      const int32_t destPtrLocal = allocTempLocal();
      emitInstruction(IrOpcode::AddressOfLocal,
                      static_cast<uint64_t>(baseLocal + field.slotOffset));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
      // A returned array that owns its buffer hands it to the field instead of being cloned and leaked; one that
      // views a place is copied with its elements' copy code.
      std::function<bool()> emitViewCopy;
      if (field.arrayElementNeedsLifecycle && emitPlaceCopyHelpers) {
        emitViewCopy = [&]() { return emitPlaceCopyHelpers(destPtrLocal, srcSlotPtrLocal, field); };
      }
      const bool tookOverReturned =
          emitReturnedArrayFieldInit &&
          emitReturnedArrayFieldInit(*arg, arrayLocal, destPtrLocal, field, emitViewCopy);
      // An array literal's elements are temporaries nothing else destroys: the field takes them over as slots.
      StructSlotFieldInfo cloneField = field;
      cloneField.arrayElementNeedsLifecycle =
          field.arrayElementNeedsLifecycle && !isArrayLiteralExpr(*arg);
      if (!tookOverReturned && !emitPlaceCopyHelpers(destPtrLocal, srcSlotPtrLocal, cloneField)) {
        return false;
      }
      LocalInfo fieldInfo;
      if (!inferFieldLocalInfo(param, structLocals, fieldInfo, error)) {
        return false;
      }
      materializeInlineStructFieldLocal(field, baseLocal, nextLocal, fieldInfo, emitInstruction);
      structLocals[param.name()] = std::move(fieldInfo);
      continue;
    }

    if (field.structPath.empty()) {
      LocalInfo::ValueKind argKind = inferExprKind(*arg, argLocals);
      if (argKind == LocalInfo::ValueKind::Unknown && field.valueKind != LocalInfo::ValueKind::Unknown) {
        argKind = field.valueKind;
      }
      if (argKind == LocalInfo::ValueKind::Unknown) {
        error = "native backend requires known scalar struct field values on " + calleePath;
        return false;
      }
      bool emittedFieldValue = false;
      if (argKind != field.valueKind) {
        if (isVectorStructPath(calleePath) &&
            field.valueKind == LocalInfo::ValueKind::Int32 &&
            (field.name == "fieldCount" || field.name == "fieldCapacity") &&
            argKind == LocalInfo::ValueKind::Bool) {
          emitInstruction(IrOpcode::PushI32, 0);
          emittedFieldValue = true;
        } else if (field.valueKind == LocalInfo::ValueKind::Int32 &&
                   arg->kind() == Expr::Kind::Literal && !arg->isUnsigned &&
                   arg->literalValue() <=
                       static_cast<uint64_t>(std::numeric_limits<int32_t>::max())) {
          emitInstruction(IrOpcode::PushI32, arg->literalValue());
          emittedFieldValue = true;
        } else if (field.valueKind == LocalInfo::ValueKind::Int32 &&
                   argKind == LocalInfo::ValueKind::Int64) {
          // Unsuffixed integer literals can flow through explicit i32
          // parameters as i64 facts; the slot representation is still
          // compatible for field materialization.
        } else if (field.valueKind == LocalInfo::ValueKind::Int64 &&
                   arg->kind() == Expr::Kind::Name && argLocals.count(arg->name()) != 0 &&
                   argLocals.at(arg->name()).kind == LocalInfo::Kind::Pointer) {
          // A pointer local passed for a pointer field: its kind is the pointee's, the slot is the address.
        } else {
          error = "struct field type mismatch: expected " +
                  std::to_string(static_cast<int>(field.valueKind)) +
                  ", got " + std::to_string(static_cast<int>(argKind)) +
                  " in " + calleePath + "::" + field.name;
          return false;
        }
      }
      if (!emittedFieldValue && !emitExpr(*arg, argLocals)) {
        return false;
      }
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + field.slotOffset));
      LocalInfo fieldInfo;
      if (!inferFieldLocalInfo(param, structLocals, fieldInfo, error)) {
        return false;
      }
      materializeInlineStructFieldLocal(field, baseLocal, nextLocal, fieldInfo, emitInstruction);
      structLocals[param.name()] = std::move(fieldInfo);
      continue;
    }

    std::string argStruct = inferStructExprPath(*arg, argLocals);
    if (argStruct.empty() && isExpectedStructBraceConstructor(*arg, field.structPath)) {
      argStruct = field.structPath;
    }
    const bool isParameterlessConstructor = argStruct.empty() && arg->kind() == Expr::Kind::Call &&
                                            !arg->isMethodCall && !arg->isFieldAccess &&
                                            arg->args().empty() && arg->bodyArguments().empty() &&
                                            !arg->name().empty();
    if (isParameterlessConstructor) {
      argStruct = field.structPath;
    }
    const bool isUninitializedStructStorage =
        arg->kind() == Expr::Kind::Call && !arg->isMethodCall && !arg->isFieldAccess &&
        arg->name() == "uninitialized" && arg->args().empty() && arg->templateArgs().size() == 1;
    const bool isDefaultUninitializedStructStorage =
        usesDefaultInitializer &&
        isExpectedUninitializedStructStorageField(param, field.structPath);
    if (argStruct.empty() && (isUninitializedStructStorage || isDefaultUninitializedStructStorage)) {
      argStruct = field.structPath;
    }
    bool isImplicitSingleScalarFieldWrap = false;
    if (argStruct.empty() && !field.structPath.empty()) {
      StructSlotLayoutInfo targetLayout;
      if (resolveStructSlotLayout(field.structPath, targetLayout) &&
          targetLayout.fields.size() == 1 &&
          targetLayout.fields.front().structPath.empty()) {
        const LocalInfo::ValueKind wrappedFieldKind = targetLayout.fields.front().valueKind;
        LocalInfo::ValueKind argKind = inferExprKind(*arg, argLocals);
        if (argKind == wrappedFieldKind && argKind != LocalInfo::ValueKind::Unknown) {
          argStruct = field.structPath;
          isImplicitSingleScalarFieldWrap = true;
        }
      }
    }
    if (argStruct.empty() ||
        !isCompatibleInlineStructFieldPath(field.structPath, argStruct)) {
      error = "struct field type mismatch: expected " + field.structPath + ", got " +
              (argStruct.empty() ? std::string("<unknown>") : argStruct) +
              " in " + calleePath + "::" + field.name;
      return false;
    }
    if (isUninitializedStructStorage || isDefaultUninitializedStructStorage) {
      emitInstruction(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(field.slotCount - 1)));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + field.slotOffset));
      LocalInfo fieldInfo;
      if (!inferFieldLocalInfo(param, structLocals, fieldInfo, error)) {
        return false;
      }
      materializeInlineStructFieldLocal(field, baseLocal, nextLocal, fieldInfo, emitInstruction);
      structLocals[param.name()] = std::move(fieldInfo);
      continue;
    }
    if (isImplicitSingleScalarFieldWrap) {
      if (!emitExpr(*arg, argLocals)) {
        return false;
      }
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + field.slotOffset));
      LocalInfo fieldInfo;
      if (!inferFieldLocalInfo(param, structLocals, fieldInfo, error)) {
        return false;
      }
      materializeInlineStructFieldLocal(field, baseLocal, nextLocal, fieldInfo, emitInstruction);
      structLocals[param.name()] = std::move(fieldInfo);
      continue;
    }
    if (!emitExpr(*arg, argLocals)) {
      return false;
    }
    const int32_t srcPtrLocal = allocTempLocal();
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
    if (!emitStructCopySlots(baseLocal + field.slotOffset, srcPtrLocal, field.slotCount)) {
      return false;
    }
    const bool temporaryArg = isTemporaryCopySource ? isTemporaryCopySource(*arg, argLocals)
                                                    : shouldDisarmStructCopySourceExpr(*arg);
    if (temporaryArg) {
      emitDisarmTemporaryStructAfterCopy(emitInstruction, srcPtrLocal, field.structPath);
    } else if (emitPlaceCopyHelpers) {
      // A field initialized from an existing place owns a copy of it.
      const int32_t destPtrLocal = allocTempLocal();
      emitInstruction(IrOpcode::AddressOfLocal,
                      static_cast<uint64_t>(baseLocal + field.slotOffset));
      emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
      if (!emitPlaceCopyHelpers(destPtrLocal, srcPtrLocal, field)) {
        return false;
      }
    }
    LocalInfo fieldInfo;
    if (!inferFieldLocalInfo(param, structLocals, fieldInfo, error)) {
      return false;
    }
    materializeInlineStructFieldLocal(field, baseLocal, nextLocal, fieldInfo, emitInstruction);
    structLocals[param.name()] = std::move(fieldInfo);
  }

  if (requireValue) {
    emitInstruction(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  }
  return true;
}

bool emitInlineStructDefinitionArguments(const std::string &calleePath,
                                         const std::vector<const Expr *> &orderedArgs,
                                         const LocalMap &callerLocals,
                                         bool requireValue,
                                         int32_t &nextLocal,
                                         const ResolveInlineStructSlotLayoutFn &resolveStructSlotLayout,
                                         const ExprLocalsValueKindFn &inferExprKind,
                                         const InferInlineStructExprPathFn &inferStructExprPath,
                                         const ExprLocalsPredicateFn &emitExpr,
                                         const EmitInlineStructCopySlotsFn &emitStructCopySlots,
                                         const Int32ProviderFn &allocTempLocal,
                                         const EmitInstructionFn &emitInstruction,
                                         std::string &error) {
  std::vector<Expr> synthesizedParams(orderedArgs.size());
  return emitInlineStructDefinitionArguments(calleePath,
                                             synthesizedParams,
                                             orderedArgs,
                                             callerLocals,
                                             requireValue,
                                             nextLocal,
                                             resolveStructSlotLayout,
                                             inferExprKind,
                                             inferStructExprPath,
                                             emitExpr,
                                             [](const Expr &, const LocalMap &, LocalInfo &fieldInfoOut, std::string &) {
                                               fieldInfoOut = LocalInfo{};
                                               return true;
                                             },
                                             emitStructCopySlots,
                                             allocTempLocal,
                                             emitInstruction,
                                             error);
}

} // namespace primec::ir_lowerer
