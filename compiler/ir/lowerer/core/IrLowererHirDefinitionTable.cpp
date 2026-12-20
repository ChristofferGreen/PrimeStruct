#include "core/IrLowererHirDefinitionTable.h"

#include <functional>
#include <string>

namespace primec::ir_lowerer {
namespace {

thread_local const Definition *BuiltBegin = nullptr;
thread_local const Definition *BuiltEnd = nullptr;

std::vector<std::string> textsOf(const HirModule &module, const std::vector<SymbolId> &ids) {
  std::vector<std::string> out;
  out.reserve(ids.size());
  for (const SymbolId id : ids) {
    out.push_back(module.symbolText(id));
  }
  return out;
}

std::string textOf(const HirModule &module, SymbolId id) {
  return id == InvalidSymbolId ? std::string() : module.symbolText(id);
}

// A definition that carries contracts: its parameters are read as written by the contract collector.
bool carriesContracts(const HirAstCallable &callable, const HirModule &module) {
  if (!callable.contractClauses.empty()) {
    return true;
  }
  for (const HirAstTransform &transform : callable.transforms) {
    const std::string &name = module.symbolText(transform.nameId);
    if (name == "require" || name == "ensure") {
      return true;
    }
  }
  return false;
}

Expr placeholderFor(uint64_t id) {
  Expr placeholder;
  placeholder.semanticNodeId = id;
  return placeholder;
}

void buildDefinition(const HirAstCallable &callable, const HirModule &module, Definition &out) {
  out.name = textOf(module, callable.nameId);
  out.fullPath = textOf(module, callable.fullPathId);
  out.namespacePrefix = textOf(module, callable.namespacePrefixId);
  for (const HirAstTransform &fact : callable.transforms) {
    Transform transform;
    transform.name = textOf(module, fact.nameId);
    transform.templateArgs = textsOf(module, fact.templateArgIds);
    transform.arguments = textsOf(module, fact.argumentIds);
    out.transforms.push_back(std::move(transform));
  }
  out.templateArgs = textsOf(module, callable.templateArgIds);
  out.templateArgIsPack = callable.templateArgIsPack;
  for (const HirAstPackBinding &fact : callable.templatePackBindings) {
    out.templatePackBindings.push_back({textOf(module, fact.parameterNameId), textsOf(module, fact.argumentIds)});
  }
  const bool readsParameters = carriesContracts(callable, module);
  for (const uint64_t id : callable.parameterNodeIds) {
    // Contracts name the parameters, so a definition with them carries its parameters as expressions.
    out.parameters.push_back(readsParameters ? HirExprView::of(placeholderFor(id)).toExpr()
                                             : placeholderFor(id));
  }
  for (const HirAstContractClause &fact : callable.contractClauses) {
    ContractClause clause;
    clause.postcondition = fact.postcondition;
    clause.text = textOf(module, fact.textId);
    clause.checkPath = textOf(module, fact.checkPathId);
    clause.argumentNames = textsOf(module, fact.argumentNameIds);
    clause.sourceLine = fact.sourceLine;
    clause.sourceColumn = fact.sourceColumn;
    out.contractClauses.push_back(std::move(clause));
  }
  for (const uint64_t id : callable.statementNodeIds) {
    out.statements.push_back(placeholderFor(id));
  }
  if (callable.returnNodeId != 0) {
    out.returnExpr = placeholderFor(callable.returnNodeId);
  }
  for (const HirAstSumVariant &fact : callable.sumVariants) {
    SumVariant variant;
    variant.name = textOf(module, fact.nameId);
    variant.hasPayload = fact.hasPayload;
    variant.payloadType = textOf(module, fact.payloadTypeId);
    variant.payloadTemplateArgs = textsOf(module, fact.payloadTemplateArgIds);
    variant.payloadTypeText = textOf(module, fact.payloadTypeTextId);
    variant.variantIndex = static_cast<std::size_t>(fact.variantIndex);
    variant.sourceLine = fact.sourceLine;
    variant.sourceColumn = fact.sourceColumn;
    variant.semanticNodeId = fact.semanticNodeId;
    out.sumVariants.push_back(std::move(variant));
  }
  out.hasReturnStatement = callable.hasReturnStatement;
  out.isNested = callable.isNested;
  out.isGeneratedLambdaClosure = callable.isGeneratedLambdaClosure;
  out.lambdaDeclaresEffects = callable.lambdaDeclaresEffects;
  out.isGeneratedFunctionCall = callable.isGeneratedFunctionCall;
  out.functionStatedEffects = textsOf(module, callable.functionStatedEffectIds);
  out.isGeneratedFunctionForwarder = callable.isGeneratedFunctionForwarder;
  out.isGeneratedFunctionBox = callable.isGeneratedFunctionBox;
  out.sourceLine = callable.sourceLine;
  out.sourceColumn = callable.sourceColumn;
  out.sourceEndLine = callable.sourceEndLine;
  out.sourceEndColumn = callable.sourceEndColumn;
  out.semanticNodeId = callable.semanticNodeId;
  out.instanceOfTemplate = textOf(module, callable.instanceOfTemplateId);
  out.instanceTemplateArgs = textsOf(module, callable.instanceTemplateArgIds);
  out.instanceRequestedBy = textOf(module, callable.instanceRequestedById);
}

} // namespace

HirDefinitionTable::HirDefinitionTable(const HirModule &module) {
  size_t count = 0;
  while (count < module.astCallables.size() && !module.astCallables[count].isExecution) {
    ++count;
  }
  built_.resize(count);
  slots_.reserve(count);
  for (size_t index = 0; index < count; ++index) {
    buildDefinition(module.astCallables[index], module, built_[index]);
    slots_.push_back(&built_[index]);
  }
  outerBegin_ = BuiltBegin;
  outerEnd_ = BuiltEnd;
  BuiltBegin = built_.data();
  BuiltEnd = built_.data() + built_.size();
}

HirDefinitionTable::~HirDefinitionTable() {
  BuiltBegin = outerBegin_;
  BuiltEnd = outerEnd_;
}

bool HirDefinitionTable::builtFromHir(const Definition *definition) noexcept {
  return !std::less<const Definition *>{}(definition, BuiltBegin) && std::less<const Definition *>{}(definition, BuiltEnd);
}

} // namespace primec::ir_lowerer
