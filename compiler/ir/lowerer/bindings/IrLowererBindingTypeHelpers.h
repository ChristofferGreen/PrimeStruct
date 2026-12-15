#pragma once

#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using BindingKindFromTransformsFn = std::function<LocalInfo::Kind(const Expr &)>;
using BindingValueKindFromTransformsFn =
    std::function<LocalInfo::ValueKind(const Expr &, LocalInfo::Kind)>;

struct BindingTypeAdapters {
  BindingKindFromTransformsFn bindingKind{};
  ExprPredicateFn isBindingMutable{};
  ExprPredicateFn hasExplicitBindingTypeTransform{};
  ExprPredicateFn isStringBinding{};
  ExprPredicateFn isFileErrorBinding{};
  BindingValueKindFromTransformsFn bindingValueKind{};
  ExprLocalInfoVisitorFn setReferenceArrayInfo{};
};

bool validateSemanticProductBindingCoverage(const Program &program,
                                            const SemanticProgram *semanticProgram,
                                            std::string &error);
bool validateSemanticProductLocalAutoCoverage(const Program &program,
                                              const SemanticProgram *semanticProgram,
                                              std::string &error);
bool validateSemanticProductCollectionSpecializationCoverage(
    const Program &program,
    const SemanticProgram *semanticProgram,
    std::string &error);
bool validateSemanticProductArrayExtentCoverage(const Program &program,
                                                const SemanticProgram *semanticProgram,
                                                std::string &error);
// How many times a binding adapter answered from the semantic product or the transforms because the HIR had no type for the
// binding. A lowering that reads every binding from the HIR leaves it unchanged.
uint64_t bindingFallbackReadCount();
BindingTypeAdapters makeBindingTypeAdapters(const SemanticProgram *semanticProgram = nullptr);

std::string resolveSemanticProductTypeText(const SemanticProgram *semanticProgram,
                                           const std::string &text,
                                           SymbolId textId);
std::string normalizeCollectionBindingTypeName(const std::string &name);
bool typeTextUsesRawBuiltinSoaVectorLayout(const std::string &typeText);
bool exprUsesRawBuiltinSoaVectorLayout(const Expr &expr);
// The `this` parameter the lowerer builds for a struct helper (`makeStructHelperThisParam`): a reference to the struct.
bool isStructHelperThisParam(const Expr &expr);

// Whether the binding or parameter spells its type, read from the HIR in scope (`HirLocalDecl::hasExplicitType`).
// A binding the HIR knows nothing of answers false and is counted as a fallback read.
bool bindingSpellsTypeInHir(const Expr &expr);
bool isStringTypeName(const std::string &name);

} // namespace primec::ir_lowerer
