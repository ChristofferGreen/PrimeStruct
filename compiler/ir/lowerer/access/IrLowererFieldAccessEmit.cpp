#include "access/IrLowererFieldAccessEmit.h"
#include "core/IrLowererMadeStructNames.h"
#include "structs/IrLowererCLayoutStruct.h"

#include <optional>
#include <utility>

#include "collections/IrLowererCollectionTypeNames.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "core/IrLowererSemanticTypeText.h"
#include "statements/IrLowererStatementTemporaryReads.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

// The reader of one field read: the expression, its locals and the services, shared by the rules below.
class FieldAccessEmitter {
public:
  FieldAccessEmitter(const FieldAccessServices &services,
                     const Expr &expr,
                     const LocalMap &localsIn)
      : s_(services), expr_(expr), localsIn_(localsIn), receiver_(expr.args().front()) {
  }

  bool emit();

private:
  RuleResult tryEmitStaticField();
  RuleResult tryEmitScalarFieldOfTemporary(const std::string &temporaryReceiverStruct);
  RuleResult tryEmitFieldOfStatementTemporary(const std::string &temporaryReceiverStruct);
  std::string describeFieldReceiver() const;
  std::optional<bool> resolveReceiverStructPathBySemanticProduct(std::string &structPathOut);
  const SemanticProgramQueryFact *findFieldAccessQueryFact() const;
  bool emitRawSoaStorageField(const StructSlotFieldInfo &fieldInfo);
  bool emitFieldOfPlace(const StructSlotFieldInfo &fieldInfo);

  const FieldAccessServices &s_;
  const Expr &expr_;
  const LocalMap &localsIn_;
  const Expr &receiver_;
};

bool isStaticField(const Expr &stmt) {
  for (const auto &transform : stmt.transforms()) {
    if (transform.name == "static") {
      return true;
    }
  }
  return false;
}

// `Struct.field` where `Struct` names a struct: the field must be a static one, and the read is its initializer.
RuleResult FieldAccessEmitter::tryEmitStaticField() {
  if (receiver_.kind() != Expr::Kind::Name || localsIn_.find(receiver_.name()) != localsIn_.end()) {
    return std::nullopt;
  }
  std::string receiverStructPath;
  if (!s_.resolveStructTypeName(
          receiver_.name(), receiver_.namespacePrefix(), receiverStructPath)) {
    return std::nullopt;
  }
  auto defIt = s_.setupStage.defMap.find(receiverStructPath);
  if (defIt == s_.setupStage.defMap.end() || defIt->second == nullptr) {
    s_.error = "field access requires struct receiver";
    return false;
  }
  for (const auto &stmt : defIt->second->statements) {
    if (!stmt.isBinding || !isStaticField(stmt) || stmt.name() != expr_.name()) {
      continue;
    }
    if (stmt.args().empty()) {
      s_.error = "static field missing initializer: " + receiverStructPath + "/" + expr_.name();
      return false;
    }
    return s_.emitExpr(stmt.args().front(), localsIn_);
  }
  s_.error = "unknown struct field: " + expr_.name();
  return false;
}

// A scalar field of a temporary receiver (a call result or a constructor nobody binds) that needs destroying: the
// receiver is evaluated once, the field value is loaded, and the receiver is destroyed after that
// (docs/spec/value-lifecycle.md).
RuleResult
FieldAccessEmitter::tryEmitScalarFieldOfTemporary(const std::string &temporaryReceiverStruct) {
  IrFunction &function = s_.setupStage.function;
  StructSlotFieldInfo temporaryField;
  const bool readsOwnedArrayField =
      !temporaryReceiverStruct.empty() &&
      s_.resolveStructFieldSlot(temporaryReceiverStruct, expr_.name(), temporaryField) &&
      isOwnedArrayField(temporaryField);
  if (temporaryReceiverStruct.empty() || readsOwnedArrayField ||
      !s_.inferStructExprPath(expr_, localsIn_).empty()) {
    return std::nullopt;
  }
  if (!s_.emitExpr(receiver_, localsIn_)) {
    return false;
  }
  const int32_t receiverPtrLocal = s_.allocTempLocal();
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(receiverPtrLocal)});
  LocalInfo receiverInfo;
  receiverInfo.kind = LocalInfo::Kind::Value;
  receiverInfo.valueKind = LocalInfo::ValueKind::Int64;
  receiverInfo.structTypeName = temporaryReceiverStruct;
  receiverInfo.index = receiverPtrLocal;
  LocalMap fieldLocals = localsIn_;
  Expr fieldExpr = expr_;
  Expr &receiverName = fieldExpr.mutableArgs().front();
  receiverName = Expr{};
  receiverName.setKind(Expr::Kind::Name);
  receiverName.setName("__temporary_receiver_" + std::to_string(receiverPtrLocal));
  receiverName.setNamespacePrefix(receiver_.namespacePrefix());
  markLowererMadeStructName(receiverName, temporaryReceiverStruct);
  fieldLocals.emplace(receiverName.mutableName(), receiverInfo);
  if (!s_.emitExpr(fieldExpr, fieldLocals)) {
    return false;
  }
  const int32_t fieldValueLocal = s_.allocTempLocal();
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(fieldValueLocal)});
  if (!emitStructDestroyHelpersFromPtr(
          receiverPtrLocal,
          temporaryReceiverStruct,
          [&](const std::string &path) {
            return findStackDestroyHelper(s_.setupStage.defMap, path);
          },
          [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            return s_.resolveStructSlotLayout(path, layoutOut);
          },
          [&]() { return s_.allocTempLocal(); },
          function.instructions,
          localsIn_,
          s_.emitInlineDefinitionCall,
          s_.error)) {
    return false;
  }
  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(fieldValueLocal)});
  return true;
}

// A struct, `String` or `array<T>` field of such a temporary stays a place inside it that the reader copies or
// indexes, so the receiver becomes a hidden local that lives to the end of the statement and is destroyed there.
RuleResult
FieldAccessEmitter::tryEmitFieldOfStatementTemporary(const std::string &temporaryReceiverStruct) {
  if (s_.setupStage.fileScopeStack.empty() || s_.setupStage.statementNesting <= 0 ||
      temporaryReceiverStruct.empty()) {
    return std::nullopt;
  }
  Expr hiddenBinding = makeTemporaryReceiverBinding(receiver_, s_.allocTempLocal());
  Expr fieldExpr = expr_;
  replaceWithHiddenLocalName(
      fieldExpr.mutableArgs().front(), hiddenBinding.name(), receiver_.namespacePrefix());
  LocalMap readLocals = localsIn_;
  if (!emitStatementLifetimeBinding(s_.setupStage, s_.emitStatement, hiddenBinding, readLocals)) {
    return false;
  }
  markLowererMadeLocalName(fieldExpr.mutableArgs().front(), readLocals);
  return s_.emitExpr(fieldExpr, readLocals);
}

std::string FieldAccessEmitter::describeFieldReceiver() const {
  const std::string &functionName = s_.setupStage.function.name;
  if (!receiver_.name().empty()) {
    return functionName + " -> " + receiver_.name() + "." + expr_.name();
  }
  return functionName + " -> <expr>." + expr_.name();
}

// The field-access fact the semantic product recorded for `expr_`: found by node id, else by the call's name and
// source position, preferring the one of the function being lowered.
const SemanticProgramQueryFact *FieldAccessEmitter::findFieldAccessQueryFact() const {
  const auto &semanticTargets = s_.callResolutionAdapters.semanticProductTargets;
  if (expr_.semanticNodeId != 0) {
    if (const SemanticProgramQueryFact *fieldQueryFact =
            findSemanticProductQueryFact(semanticTargets, expr_);
        fieldQueryFact != nullptr) {
      return fieldQueryFact;
    }
  }
  if (semanticTargets.semanticProgram == nullptr || expr_.sourceLine <= 0 ||
      expr_.sourceColumn <= 0) {
    return nullptr;
  }
  const SemanticProgramQueryFact *fallbackQueryFact = nullptr;
  for (const SemanticProgramQueryFact &candidate : semanticTargets.semanticProgram->queryFacts) {
    if (candidate.callName != expr_.name() || candidate.sourceLine != expr_.sourceLine ||
        candidate.sourceColumn != expr_.sourceColumn ||
        (candidate.receiverBindingTypeText.empty() &&
         candidate.receiverBindingTypeTextId == InvalidSymbolId)) {
      continue;
    }
    if (candidate.scopePath == s_.setupStage.function.name) {
      return &candidate;
    }
    if (fallbackQueryFact == nullptr) {
      fallbackQueryFact = &candidate;
    }
  }
  return fallbackQueryFact;
}

// The struct of the receiver as the semantic product typed it: nothing when the product has no usable type text
// (the caller infers the struct itself), true with `structPathOut` set (empty for a scalar receiver type), or false
// with the error set when the type text names neither a struct nor a scalar.
std::optional<bool>
FieldAccessEmitter::resolveReceiverStructPathBySemanticProduct(std::string &structPathOut) {
  structPathOut.clear();
  const auto &semanticTargets = s_.callResolutionAdapters.semanticProductTargets;
  if (!semanticTargets.hasSemanticProduct) {
    return std::nullopt;
  }
  std::vector<SemanticTypeCandidate> candidateTypeTexts;
  if (receiver_.semanticNodeId != 0) {
    if (const SemanticProgramBindingFact *bindingFact =
            findSemanticProductBindingFact(semanticTargets, receiver_);
        bindingFact != nullptr) {
      appendSemanticProductTypeTextCandidate(semanticTargets,
                                             candidateTypeTexts,
                                             bindingFact->bindingTypeText,
                                             bindingFact->bindingTypeTextId,
                                             bindingFact->bindingTypeId);
    }
    if (const SemanticProgramQueryFact *queryFact =
            findSemanticProductQueryFact(semanticTargets, receiver_);
        queryFact != nullptr) {
      appendSemanticProductTypeTextCandidate(semanticTargets,
                                             candidateTypeTexts,
                                             queryFact->bindingTypeText,
                                             queryFact->bindingTypeTextId,
                                             queryFact->bindingTypeId);
      appendSemanticProductTypeTextCandidate(semanticTargets,
                                             candidateTypeTexts,
                                             queryFact->queryTypeText,
                                             queryFact->queryTypeTextId,
                                             queryFact->queryTypeId);
    }
  }
  if (const SemanticProgramQueryFact *fieldQueryFact = findFieldAccessQueryFact();
      fieldQueryFact != nullptr) {
    appendSemanticProductTypeTextCandidate(semanticTargets,
                                           candidateTypeTexts,
                                           fieldQueryFact->receiverBindingTypeText,
                                           fieldQueryFact->receiverBindingTypeTextId,
                                           fieldQueryFact->receiverBindingTypeId);
  }
  if (candidateTypeTexts.empty()) {
    return std::nullopt;
  }
  const std::string &functionName = s_.setupStage.function.name;
  for (const SemanticTypeCandidate &candidate : candidateTypeTexts) {
    std::string normalizedTypeText = trimTemplateTypeText(candidate.text);
    if (normalizedTypeText.empty()) {
      continue;
    }
    std::string wrapperBase;
    std::string wrapperArgs;
    if (splitSemanticTypeRef(semanticTargets.semanticProgram,
                             candidate.typeId,
                             normalizedTypeText,
                             wrapperBase,
                             wrapperArgs) &&
        (normalizeCollectionBindingTypeName(trimTemplateTypeText(wrapperBase)) == "Reference" ||
         normalizeCollectionBindingTypeName(trimTemplateTypeText(wrapperBase)) == "Pointer")) {
      std::vector<std::string> wrappedArgs;
      if (splitTemplateArgs(wrapperArgs, wrappedArgs) && wrappedArgs.size() == 1) {
        normalizedTypeText = trimTemplateTypeText(wrappedArgs.front());
      }
    }
    std::string candidateStructPath;
    // A rewritten receiver (`this.items[i]` as a call of the vector's specialized `at` helper) may have lost
    // its namespace; the collection it indexes still has it, so a bare element type in a namespaced struct
    // (`vector<Item>` inside /lib/Holder) resolves there.
    const std::string collectionNamespace =
        receiver_.kind() == Expr::Kind::Call && !receiver_.args().empty()
            ? receiver_.args().front().namespacePrefix()
            : std::string();
    if (s_.resolveStructTypeName(
            normalizedTypeText, receiver_.namespacePrefix(), candidateStructPath) ||
        s_.resolveStructTypeName(normalizedTypeText, functionName, candidateStructPath) ||
        (!collectionNamespace.empty() &&
         s_.resolveStructTypeName(normalizedTypeText, collectionNamespace, candidateStructPath))) {
      structPathOut = std::move(candidateStructPath);
      return true;
    }
    if (s_.valueKindFromTypeName(normalizedTypeText) != LocalInfo::ValueKind::Unknown) {
      return true;
    }
  }
  s_.error = "stale semantic-product field receiver metadata: " + describeFieldReceiver();
  return false;
}

// The storage field of a builtin soa vector local: the raw storage record is rebuilt from the vector's first
// three slots as a `SoaColumn` value and its address is the result.
bool FieldAccessEmitter::emitRawSoaStorageField(const StructSlotFieldInfo &fieldInfo) {
  IrFunction &function = s_.setupStage.function;
  StructSlotLayoutInfo storageLayout;
  if (!s_.resolveStructSlotLayout(fieldInfo.structPath, storageLayout)) {
    return false;
  }
  if (storageLayout.totalSlots < 5) {
    s_.error = "internal error: builtin soa"
               "_vector storage bridge requires SoaColumn layout";
    return false;
  }

  const int32_t baseLocal = s_.nextLocal;
  s_.nextLocal += storageLayout.totalSlots;
  const int32_t receiverPtrLocal = s_.allocTempLocal();
  if (!s_.emitExpr(receiver_, localsIn_)) {
    return false;
  }
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(receiverPtrLocal)});

  function.instructions.push_back(
      {IrOpcode::PushI32,
       static_cast<uint64_t>(static_cast<int32_t>(storageLayout.totalSlots - 1))});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});

  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(receiverPtrLocal)});
  function.instructions.push_back({IrOpcode::LoadIndirect, 0});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1)});

  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(receiverPtrLocal)});
  function.instructions.push_back({IrOpcode::PushI64, static_cast<uint64_t>(IrSlotBytes)});
  function.instructions.push_back({IrOpcode::AddI64, 0});
  function.instructions.push_back({IrOpcode::LoadIndirect, 0});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 2)});

  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(receiverPtrLocal)});
  function.instructions.push_back({IrOpcode::PushI64, static_cast<uint64_t>(2 * IrSlotBytes)});
  function.instructions.push_back({IrOpcode::AddI64, 0});
  function.instructions.push_back({IrOpcode::LoadIndirect, 0});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 3)});

  function.instructions.push_back({IrOpcode::PushI32, 0});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 4)});
  function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
  return true;
}

// The address of the field inside the receiver's record, loaded when the field is a scalar.
bool FieldAccessEmitter::emitFieldOfPlace(const StructSlotFieldInfo &fieldInfo) {
  IrFunction &function = s_.setupStage.function;
  if (!s_.emitExpr(receiver_, localsIn_)) {
    return false;
  }
  const int32_t ptrLocal = s_.allocTempLocal();
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal)});
  const uint64_t offsetBytes = static_cast<uint64_t>(fieldInfo.slotOffset) * IrSlotBytes;
  function.instructions.push_back({IrOpcode::PushI64, offsetBytes});
  function.instructions.push_back({IrOpcode::AddI64, 0});
  if (fieldInfo.structPath.empty()) {
    function.instructions.push_back({IrOpcode::LoadIndirect, 0});
  }
  return true;
}

bool FieldAccessEmitter::emit() {
  if (const RuleResult result = tryEmitStaticField(); result.has_value()) {
    return *result;
  }
  const std::string temporaryReceiverStruct =
      receiver_.kind() == Expr::Kind::Call && !receiver_.isFieldAccess && !receiver_.isBinding
          ? s_.discardedTemporaryStructPath(receiver_, localsIn_)
          : std::string{};
  if (const RuleResult result = tryEmitScalarFieldOfTemporary(temporaryReceiverStruct);
      result.has_value()) {
    return *result;
  }
  if (const RuleResult result = tryEmitFieldOfStatementTemporary(temporaryReceiverStruct);
      result.has_value()) {
    return *result;
  }
  std::string cLayoutError;
  if (CLayoutPlace place; resolveCLayoutPlace(expr_, localsIn_, place, cLayoutError)) {
    if (place.field->isStruct) {
      s_.error =
          "a nested layout(c) struct in C layout is read through its fields and location only for "
          "now (returns and calls that are not inlined are TODO-7925 and TODO-7926): " +
          place.field->name;
      return false;
    }
    emitCLayoutFieldAddress(s_.setupStage.function.instructions, *place.local, *place.field);
    s_.setupStage.function.instructions.push_back(
        {IrOpcode::LoadWidth, static_cast<uint64_t>(place.field->kind)});
    return true;
  } else if (!cLayoutError.empty()) {
    s_.error = cLayoutError;
    return false;
  }
  std::string structPath;
  const std::optional<bool> resolvedBySemanticProduct =
      resolveReceiverStructPathBySemanticProduct(structPath);
  if (resolvedBySemanticProduct.has_value() && !*resolvedBySemanticProduct) {
    return false;
  }
  if (!resolvedBySemanticProduct.has_value()) {
    structPath = s_.inferStructExprPath(receiver_, localsIn_);
  }
  if (structPath.empty()) {
    s_.error = "field access requires struct receiver";
    return false;
  }
  StructSlotFieldInfo fieldInfo;
  if (!s_.resolveStructFieldSlot(structPath, expr_.name(), fieldInfo)) {
    s_.error = "unknown struct field: " + expr_.name();
    return false;
  }
  const auto receiverLocalIt =
      receiver_.kind() == Expr::Kind::Name ? localsIn_.find(receiver_.name()) : localsIn_.end();
  const bool isRawBuiltinSoaStorageFieldAccess =
      receiver_.kind() == Expr::Kind::Name && receiverLocalIt != localsIn_.end() &&
      receiverLocalIt->second.usesBuiltinCollectionLayout && receiverLocalIt->second.isSoaVector &&
      expr_.name() == "storage" &&
      receiverLocalIt->second.structTypeName.rfind(
          collection_paths::memberPath(collection_paths::kSoaFolder,
                                       collection_paths::kSoaVectorTypeName),
          0) != 0 &&
      fieldInfo.structPath.rfind(
          collection_paths::specializedTypePrefix(collection_paths::kInternalSoaStorageFolder,
                                                  collection_paths::kSoaColumnTypeName),
          0) == 0;
  if (isRawBuiltinSoaStorageFieldAccess) {
    return emitRawSoaStorageField(fieldInfo);
  }
  return emitFieldOfPlace(fieldInfo);
}

} // namespace

bool emitFieldAccess(const FieldAccessServices &services,
                     const Expr &expr,
                     const LocalMap &localsIn) {
  if (expr.args().size() != 1) {
    services.error = "field access requires a receiver";
    return false;
  }
  return FieldAccessEmitter(services, expr, localsIn).emit();
}

} // namespace primec::ir_lowerer
