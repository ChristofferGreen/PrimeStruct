#include "results/IrLowererPackedResultPayload.h"

#include <optional>
#include <utility>
#include <vector>

#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "core/IrLowererSemanticTypeText.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

bool isBufferPath(const std::string &scopedName) {
  return scopedName == "Buffer" || scopedName == "/std/gfx/Buffer" ||
         scopedName == "/std/gfx/experimental/Buffer" ||
         scopedName.rfind("/std/gfx/Buffer__t", 0) == 0 ||
         scopedName.rfind("/std/gfx/experimental/Buffer__t", 0) == 0;
}

// `name` (without its leading slash) is the call `leaf`, a generated specialization of it, or the same call of the
// gfx `Buffer` type.
bool isBufferMemberCall(const std::string &normalized, const std::string &leaf) {
  return normalized == leaf || normalized.rfind(leaf + "__t", 0) == 0 ||
         normalized == "std/gfx/Buffer/" + leaf ||
         normalized == "std/gfx/experimental/Buffer/" + leaf ||
         normalized.rfind("std/gfx/Buffer/" + leaf + "__t", 0) == 0 ||
         normalized.rfind("std/gfx/experimental/Buffer/" + leaf + "__t", 0) == 0;
}

// The classification of one payload value: the shared state of the rules below.
class PackedPayloadResolver {
public:
  PackedPayloadResolver(const PackedResultPayloadServices &services,
                        const Expr &valueExpr,
                        const LocalMap &valueLocals)
      : s_(services), valueExpr_(valueExpr), valueLocals_(valueLocals) {
  }

  bool resolve(LocalInfo::ValueKind &packedKindOut, std::string &structTypeOut);

private:
  bool isBufferHandleCall(const Expr &candidate) const;
  std::optional<bool> collectionOfBuiltinConstructor(LocalInfo::Kind &kindOut,
                                                     LocalInfo::ValueKind &valueKindOut) const;
  std::optional<bool> collectionOfBufferCall(const std::string &normalized,
                                             LocalInfo::Kind &kindOut,
                                             LocalInfo::ValueKind &valueKindOut) const;
  bool collectionOfDeclaredReturn(LocalInfo::Kind &kindOut,
                                  LocalInfo::ValueKind &valueKindOut) const;
  bool resolveCollectionPayload(LocalInfo::Kind &kindOut, LocalInfo::ValueKind &valueKindOut) const;
  std::optional<bool> resolveBySemanticProduct(LocalInfo::ValueKind &payloadKindOut,
                                               std::string &payloadStructTypeOut);
  std::string describePayload() const;

  const PackedResultPayloadServices &s_;
  const Expr &valueExpr_;
  const LocalMap &valueLocals_;
};

bool PackedPayloadResolver::isBufferHandleCall(const Expr &candidate) const {
  if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall || candidate.isBinding) {
    return false;
  }
  return isBufferPath(s_.resolveExprPath(candidate));
}

// `array<T>(...)`, `vector<T>(...)`, `Buffer<T>(...)` and `map<K, V>(...)` constructors: the element (or value) type.
std::optional<bool>
PackedPayloadResolver::collectionOfBuiltinConstructor(LocalInfo::Kind &kindOut,
                                                      LocalInfo::ValueKind &valueKindOut) const {
  std::string collectionName;
  if (valueExpr_.isMethodCall || !getBuiltinCollectionName(valueExpr_, collectionName) ||
      !((((collectionName == "array" || collectionName == "vector") &&
          valueExpr_.templateArgs().size() == 1) ||
         (collectionName == "Buffer" && valueExpr_.templateArgs().size() == 1) ||
         (collectionName == "map" && valueExpr_.templateArgs().size() == 2)))) {
    return std::nullopt;
  }
  if (collectionName == "array") {
    kindOut = LocalInfo::Kind::Array;
  } else if (collectionName == "vector") {
    kindOut = LocalInfo::Kind::Vector;
  } else if (collectionName == "Buffer") {
    kindOut = LocalInfo::Kind::Buffer;
  } else if (collectionName == "map") {
    if (s_.valueKindFromTypeName(trimTemplateTypeText(valueExpr_.templateArgs().front())) ==
        LocalInfo::ValueKind::Unknown) {
      return false;
    }
    kindOut = LocalInfo::Kind::Value;
  } else {
    return false;
  }
  valueKindOut = s_.valueKindFromTypeName(
      trimTemplateTypeText(collectionName == "map" ? valueExpr_.templateArgs().back()
                                                   : valueExpr_.templateArgs().front()));
  return valueKindOut != LocalInfo::ValueKind::Unknown;
}

// `Buffer.allocate<T>(...)` and `Buffer.upload(...)`: a buffer of the element type (of the uploaded collection).
std::optional<bool>
PackedPayloadResolver::collectionOfBufferCall(const std::string &normalized,
                                              LocalInfo::Kind &kindOut,
                                              LocalInfo::ValueKind &valueKindOut) const {
  if (isBufferMemberCall(normalized, "allocate") && valueExpr_.templateArgs().size() == 1) {
    kindOut = LocalInfo::Kind::Buffer;
    valueKindOut =
        s_.valueKindFromTypeName(trimTemplateTypeText(valueExpr_.templateArgs().front()));
    return valueKindOut != LocalInfo::ValueKind::Unknown;
  }
  if (!isBufferMemberCall(normalized, "upload")) {
    return std::nullopt;
  }
  if (valueExpr_.templateArgs().size() == 1) {
    kindOut = LocalInfo::Kind::Buffer;
    valueKindOut =
        s_.valueKindFromTypeName(trimTemplateTypeText(valueExpr_.templateArgs().front()));
    return valueKindOut != LocalInfo::ValueKind::Unknown;
  }
  if (valueExpr_.args().size() != 1) {
    return std::nullopt;
  }
  const Expr &sourceExpr = valueExpr_.args().front();
  if (sourceExpr.kind() == Expr::Kind::Name) {
    auto localIt = valueLocals_.find(sourceExpr.name());
    if (localIt != valueLocals_.end() &&
        isSupportedPackedResultCollectionKind(localIt->second.kind)) {
      kindOut = LocalInfo::Kind::Buffer;
      valueKindOut = localIt->second.valueKind;
      return valueKindOut != LocalInfo::ValueKind::Unknown;
    }
  }
  if (sourceExpr.kind() == Expr::Kind::Call) {
    std::string sourceCollectionName;
    if (!sourceExpr.isMethodCall && getBuiltinCollectionName(sourceExpr, sourceCollectionName) &&
        ((((sourceCollectionName == "array" || sourceCollectionName == "vector") &&
           sourceExpr.templateArgs().size() == 1) ||
          (sourceCollectionName == "Buffer" && sourceExpr.templateArgs().size() == 1) ||
          (sourceCollectionName == "map" && sourceExpr.templateArgs().size() == 2)))) {
      kindOut = LocalInfo::Kind::Buffer;
      valueKindOut = s_.valueKindFromTypeName(
          trimTemplateTypeText(sourceCollectionName == "map" ? sourceExpr.templateArgs().back()
                                                             : sourceExpr.templateArgs().front()));
      return valueKindOut != LocalInfo::ValueKind::Unknown;
    }
  }
  return std::nullopt;
}

// A call of a definition that declares a collection return type: the collection's element (or value) type.
bool PackedPayloadResolver::collectionOfDeclaredReturn(LocalInfo::Kind &kindOut,
                                                       LocalInfo::ValueKind &valueKindOut) const {
  const Definition *callee = s_.resolveDefinitionCall(valueExpr_);
  if (callee == nullptr) {
    return false;
  }
  std::string declaredCollection;
  std::vector<std::string> declaredCollectionArgs;
  if (!inferDeclaredReturnCollection(*callee, declaredCollection, declaredCollectionArgs)) {
    return false;
  }
  if (declaredCollection == "array") {
    if (declaredCollectionArgs.size() != 1) {
      return false;
    }
    kindOut = LocalInfo::Kind::Array;
  } else if (declaredCollection == "vector") {
    if (declaredCollectionArgs.size() != 1) {
      return false;
    }
    kindOut = LocalInfo::Kind::Vector;
  } else if (declaredCollection == "map") {
    if (declaredCollectionArgs.size() != 2) {
      return false;
    }
    if (s_.valueKindFromTypeName(trimTemplateTypeText(declaredCollectionArgs.front())) ==
        LocalInfo::ValueKind::Unknown) {
      return false;
    }
    kindOut = LocalInfo::Kind::Value;
  } else if (declaredCollection == "Buffer") {
    if (declaredCollectionArgs.size() != 1) {
      return false;
    }
    kindOut = LocalInfo::Kind::Buffer;
  } else {
    return false;
  }
  valueKindOut = s_.valueKindFromTypeName(
      trimTemplateTypeText(declaredCollection == "map" ? declaredCollectionArgs.back()
                                                       : declaredCollectionArgs.front()));
  return valueKindOut != LocalInfo::ValueKind::Unknown;
}

// Whether the payload is a collection a packed `Result` can carry: a local, a constructor, a buffer call or a call of
// a definition that returns one.
bool PackedPayloadResolver::resolveCollectionPayload(LocalInfo::Kind &kindOut,
                                                     LocalInfo::ValueKind &valueKindOut) const {
  kindOut = LocalInfo::Kind::Value;
  valueKindOut = LocalInfo::ValueKind::Unknown;
  if (valueExpr_.kind() == Expr::Kind::Name) {
    auto localIt = valueLocals_.find(valueExpr_.name());
    if (localIt == valueLocals_.end() ||
        (!isSupportedPackedResultCollectionKind(localIt->second.kind) &&
         !hasKeyValueKinds(localIt->second))) {
      return false;
    }
    kindOut = localIt->second.kind;
    valueKindOut = localIt->second.valueKind;
    return valueKindOut != LocalInfo::ValueKind::Unknown;
  }
  if (valueExpr_.kind() != Expr::Kind::Call) {
    return false;
  }
  if (const std::optional<bool> constructorResult =
          collectionOfBuiltinConstructor(kindOut, valueKindOut);
      constructorResult.has_value()) {
    return *constructorResult;
  }
  if (!valueExpr_.isMethodCall && isBufferHandleCall(valueExpr_) &&
      valueExpr_.templateArgs().size() == 1) {
    kindOut = LocalInfo::Kind::Buffer;
    valueKindOut =
        s_.valueKindFromTypeName(trimTemplateTypeText(valueExpr_.templateArgs().front()));
    return valueKindOut != LocalInfo::ValueKind::Unknown;
  }
  if (!valueExpr_.isMethodCall) {
    std::string normalized = s_.resolveExprPath(valueExpr_);
    if (!normalized.empty() && normalized.front() == '/') {
      normalized.erase(normalized.begin());
    }
    if (const std::optional<bool> bufferResult =
            collectionOfBufferCall(normalized, kindOut, valueKindOut);
        bufferResult.has_value()) {
      return *bufferResult;
    }
  }
  return collectionOfDeclaredReturn(kindOut, valueKindOut);
}

std::string PackedPayloadResolver::describePayload() const {
  if (!valueExpr_.name().empty()) {
    return s_.functionName + " -> " + valueExpr_.name();
  }
  return s_.functionName + " -> <expr>";
}

// The payload as the semantic product typed it: nothing without a usable type text, true with the kind or struct set,
// false with the error set when the type text names neither.
std::optional<bool>
PackedPayloadResolver::resolveBySemanticProduct(LocalInfo::ValueKind &payloadKindOut,
                                                std::string &payloadStructTypeOut) {
  payloadKindOut = LocalInfo::ValueKind::Unknown;
  payloadStructTypeOut.clear();
  const auto &semanticTargets = s_.semanticTargets;
  if (!semanticTargets.hasSemanticProduct || valueExpr_.semanticNodeId == 0) {
    return std::nullopt;
  }
  std::vector<SemanticTypeCandidate> candidateTypeTexts;
  if (const SemanticProgramBindingFact *bindingFact =
          findSemanticProductBindingFact(semanticTargets, valueExpr_);
      bindingFact != nullptr) {
    appendSemanticProductTypeTextCandidate(semanticTargets,
                                           candidateTypeTexts,
                                           bindingFact->bindingTypeText,
                                           bindingFact->bindingTypeTextId,
                                           bindingFact->bindingTypeId);
  }
  if (const SemanticProgramQueryFact *queryFact =
          findSemanticProductQueryFact(semanticTargets, valueExpr_);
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
  if (candidateTypeTexts.empty()) {
    return std::nullopt;
  }
  for (const SemanticTypeCandidate &candidate : candidateTypeTexts) {
    const std::string normalizedTypeText = trimTemplateTypeText(candidate.text);
    if (normalizedTypeText.empty()) {
      continue;
    }
    LocalInfo::Kind semanticCollectionKind = LocalInfo::Kind::Value;
    LocalInfo::ValueKind semanticMapKeyKind = LocalInfo::ValueKind::Unknown;
    if (resolveSupportedResultCollectionType(semanticTargets.semanticProgram,
                                             candidate.typeId,
                                             normalizedTypeText,
                                             semanticCollectionKind,
                                             payloadKindOut,
                                             &semanticMapKeyKind) &&
        (isSupportedPackedResultCollectionKind(semanticCollectionKind) ||
         semanticMapKeyKind != LocalInfo::ValueKind::Unknown)) {
      return true;
    }
    std::string semanticTypeBase;
    std::string semanticTypeArgs;
    if (splitSemanticTypeRef(semanticTargets.semanticProgram,
                             candidate.typeId,
                             normalizedTypeText,
                             semanticTypeBase,
                             semanticTypeArgs) &&
        normalizeCollectionBindingTypeName(trimTemplateTypeText(semanticTypeBase)) == "File") {
      payloadKindOut = LocalInfo::ValueKind::Int64;
      return true;
    }
    payloadKindOut = s_.valueKindFromTypeName(normalizedTypeText);
    if (payloadKindOut != LocalInfo::ValueKind::Unknown) {
      return true;
    }
    if (s_.resolveStructTypeName(
            normalizedTypeText, valueExpr_.namespacePrefix(), payloadStructTypeOut) ||
        s_.resolveStructTypeName(normalizedTypeText, s_.functionName, payloadStructTypeOut)) {
      return true;
    }
  }
  s_.error = "stale semantic-product packed Result payload metadata: " + describePayload();
  return false;
}

bool PackedPayloadResolver::resolve(LocalInfo::ValueKind &packedKindOut,
                                    std::string &structTypeOut) {
  packedKindOut = LocalInfo::ValueKind::Unknown;
  structTypeOut.clear();
  std::string inferredStructType;
  LocalInfo::ValueKind inferredValueKind = LocalInfo::ValueKind::Unknown;
  const std::optional<bool> resolvedBySemanticProduct =
      resolveBySemanticProduct(inferredValueKind, inferredStructType);
  if (resolvedBySemanticProduct.has_value() && !*resolvedBySemanticProduct) {
    return false;
  }
  if (!resolvedBySemanticProduct.has_value()) {
    LocalInfo::Kind collectionKind = LocalInfo::Kind::Value;
    LocalInfo::ValueKind collectionValueKind = LocalInfo::ValueKind::Unknown;
    if (resolveCollectionPayload(collectionKind, collectionValueKind) &&
        (isSupportedPackedResultCollectionKind(collectionKind) ||
         collectionKind == LocalInfo::Kind::Value)) {
      packedKindOut = collectionValueKind;
      return true;
    }
  }
  if (!resolvedBySemanticProduct.has_value()) {
    inferredValueKind = s_.inferExprKind(valueExpr_, valueLocals_);
  }
  if (inferredValueKind == LocalInfo::ValueKind::Unknown) {
    std::string builtinComparison;
    if (getBuiltinComparisonName(valueExpr_, builtinComparison)) {
      inferredValueKind = LocalInfo::ValueKind::Bool;
    }
  }
  if (isFileHandleExpr(valueExpr_, valueLocals_) &&
      inferredValueKind == LocalInfo::ValueKind::Int64) {
    packedKindOut = inferredValueKind;
    return true;
  }
  if (inferredStructType.empty()) {
    inferPackedResultStructType(
        valueExpr_,
        valueLocals_,
        [&](const Expr &candidateExpr) { return s_.resolveDefinitionCall(candidateExpr); },
        [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
          return s_.inferStructExprPath(candidateExpr, candidateLocals);
        },
        inferredStructType);
  }
  bool isPackedSingleSlot = false;
  LocalInfo::ValueKind packedStructKind = LocalInfo::ValueKind::Unknown;
  int32_t slotCount = 0;
  if (resolveSupportedResultStructPayloadInfo(
          inferredStructType,
          [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
            return s_.resolveStructSlotLayout(structPath, layoutOut);
          },
          isPackedSingleSlot,
          packedStructKind,
          slotCount)) {
    structTypeOut = inferredStructType;
    packedKindOut = isPackedSingleSlot ? packedStructKind : LocalInfo::ValueKind::Unknown;
    return true;
  }
  packedKindOut = inferredValueKind;
  structTypeOut.clear();
  return isSupportedPackedResultValueKind(packedKindOut);
}

} // namespace

bool isFileHandleExpr(const Expr &valueExpr, const LocalMap &valueLocals) {
  if (valueExpr.kind() != Expr::Kind::Name) {
    return false;
  }
  auto localIt = valueLocals.find(valueExpr.name());
  return localIt != valueLocals.end() && localIt->second.isFileHandle;
}

bool resolvePackedResultPayloadInfo(const PackedResultPayloadServices &services,
                                    const Expr &valueExpr,
                                    const LocalMap &valueLocals,
                                    LocalInfo::ValueKind &packedKindOut,
                                    std::string &structTypeOut) {
  return PackedPayloadResolver(services, valueExpr, valueLocals)
      .resolve(packedKindOut, structTypeOut);
}

} // namespace primec::ir_lowerer
