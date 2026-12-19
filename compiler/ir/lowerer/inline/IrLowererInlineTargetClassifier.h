#pragma once

#include <string>
#include "core/IrLowererHirExprView.h"
#include <string_view>

#include "calls/IrLowererCallHelpers.h"

namespace primec::ir_lowerer {

// What the semantic product (or, failing that, the lowering locals) says a call's receiver is.
enum class InlineVectorTargetFact {
  Unknown,
  Vector,
  NonVector,
};
enum class InlineCollectionAccessTargetFact {
  Unknown,
  CollectionAccess,
  NonCollectionAccess,
};

// The receiver is a vector, a vector record, an soa vector or an internal soa metadata view, judged from the
// lowering locals alone.
bool isVectorTarget(const HirExprView &expr, const LocalMap &localsIn);
bool isCollectionVectorTarget(const HirExprView &expr, const LocalMap &localsIn);
bool isSoaVectorTarget(const HirExprView &expr, const LocalMap &localsIn);
bool isInternalSoaMetadataTarget(const HirExprView &expr, const LocalMap &localsIn);
bool isInternalSoaMetadataHelperPath(std::string_view path);

// Classifies the receiver of an inline call from the semantic-product facts of its expression (collection
// specialization, query, binding and local auto facts, in that order), with the lowering locals as the fallback.
class InlineTargetClassifier {
public:
  InlineTargetClassifier(const LocalMap &localsInIn) : localsIn(localsInIn) {
  }

  std::string resolveInlineSemanticTypeText(SymbolId typeTextId, const std::string &typeText);
  static bool isInlineExperimentalVectorTypeName(std::string typeName);
  bool isInlineVectorTypeText(const std::string &typeText, TypeId typeId = InvalidTypeId);
  InlineVectorTargetFact classifyInlineVectorTypeText(SymbolId typeTextId,
                                                      const std::string &typeText,
                                                      TypeId typeId = InvalidTypeId);
  static InlineVectorTargetFact combineInlineVectorTargetFacts(InlineVectorTargetFact lhs,
                                                               InlineVectorTargetFact rhs);
  InlineVectorTargetFact classifyInlineVectorTargetFromSemanticFacts(const HirExprView &targetExpr);
  bool isSemanticOrLegacyVectorTarget(const HirExprView &targetExpr);
  bool isSemanticOrLegacyExperimentalVectorTarget(const HirExprView &targetExpr);
  bool isInlineRawBuiltinSoaVectorTypeText(SymbolId typeTextId, const std::string &typeText);
  bool isRawBuiltinSoaVectorTarget(const HirExprView &targetExpr);
  bool isInlineCollectionAccessTypeText(const std::string &typeText, TypeId typeId = InvalidTypeId);
  InlineCollectionAccessTargetFact classifyInlineCollectionAccessTypeText(
      SymbolId typeTextId, const std::string &typeText, TypeId typeId = InvalidTypeId);
  static InlineCollectionAccessTargetFact
  combineInlineCollectionAccessTargetFacts(InlineCollectionAccessTargetFact lhs,
                                           InlineCollectionAccessTargetFact rhs);
  InlineCollectionAccessTargetFact
  classifyInlineCollectionAccessTargetFromSemanticFacts(const HirExprView &targetExpr);

private:
  const LocalMap &localsIn;
};

} // namespace primec::ir_lowerer
