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

bool statesNode(const HirModule &module, uint64_t id) {
  return id != 0 && module.astNode(id) != nullptr;
}

bool statesNodes(const HirModule &module, const std::vector<uint64_t> &ids) {
  for (const uint64_t id : ids) {
    if (!statesNode(module, id)) {
      return false;
    }
  }
  return true;
}

// The HIR can state this definition: its callable matches and every node of its body has an entry.
bool canStateDefinition(const Definition &definition, const HirAstCallable &callable, const HirModule &module) {
  if (callable.isExecution || callable.semanticNodeId != definition.semanticNodeId ||
      definition.semanticNodeId == 0 || textOf(module, callable.fullPathId) != definition.fullPath ||
      callable.parameterNodeIds.size() != definition.parameters.size() ||
      callable.statementNodeIds.size() != definition.statements.size() ||
      (callable.returnNodeId != 0) != definition.returnExpr.has_value()) {
    return false;
  }
  if (!callable.contractClauses.empty()) {
    return false;
  }
  for (const HirAstTransform &transform : callable.transforms) {
    const std::string &name = module.symbolText(transform.nameId);
    if (name == "require" || name == "ensure") {
      return false;
    }
  }
  return statesNodes(module, callable.parameterNodeIds) && statesNodes(module, callable.statementNodeIds) &&
         (callable.returnNodeId == 0 || statesNode(module, callable.returnNodeId));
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
  for (const uint64_t id : callable.parameterNodeIds) {
    out.parameters.push_back(placeholderFor(id));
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

HirDefinitionTable::HirDefinitionTable(const std::vector<Definition> &program, const HirModule &module) {
  built_.resize(program.size());
  slots_.reserve(program.size());
  const bool matches = module.astCallables.size() >= program.size();
  for (size_t index = 0; index < program.size(); ++index) {
    if (matches && canStateDefinition(program[index], module.astCallables[index], module)) {
      buildDefinition(module.astCallables[index], module, built_[index]);
      slots_.push_back(&built_[index]);
      ++stated_;
    } else {
      slots_.push_back(&program[index]);
    }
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
