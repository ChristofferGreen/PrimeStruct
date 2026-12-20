#include "primec/hir/HirAstFacts.h"

#include "primec/semantics/SemanticReturnDependencyOrder.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec {
namespace {

class AstFactsPublisher {
public:
  explicit AstFactsPublisher(HirModule &module) : module_(module) {
  }

  void publishDefinition(const Definition &definition) {
    HirAstCallable callable;
    callable.semanticNodeId = definition.semanticNodeId;
    callable.isNested = definition.isNested;
    callable.nameId = module_.symbols.intern(definition.name);
    callable.fullPathId = module_.symbols.intern(definition.fullPath);
    callable.namespacePrefixId = module_.symbols.intern(definition.namespacePrefix);
    callable.instanceOfTemplateId = internOrInvalid(definition.instanceOfTemplate);
    callable.instanceTemplateArgIds = symbolsOf(definition.instanceTemplateArgs);
    callable.transforms = transformsOf(definition.transforms);
    callable.templateArgIds = symbolsOf(definition.templateArgs);
    for (const Expr &parameter : definition.parameters) {
      callable.parameterNodeIds.push_back(publishExpr(parameter));
      collectEffects(parameter, callable.effectsTransformArguments);
    }
    for (const Expr &statement : definition.statements) {
      callable.statementNodeIds.push_back(publishExpr(statement));
      collectEffects(statement, callable.effectsTransformArguments);
      collectCallPaths(statement, callable.statementCallPathIds);
      callable.usesTry = callable.usesTry || containsTry(statement);
    }
    if (definition.returnExpr.has_value()) {
      callable.returnNodeId = publishExpr(*definition.returnExpr);
      collectEffects(*definition.returnExpr, callable.effectsTransformArguments);
      collectCallPaths(*definition.returnExpr, callable.returnCallPathIds);
      callable.usesTry = callable.usesTry || containsTry(*definition.returnExpr);
    }
    callable.sourceLine = definition.sourceLine;
    callable.sourceColumn = definition.sourceColumn;
    publishDefinitionDetails(definition, callable);
    place(std::move(callable));
  }

  void publishExecution(const Execution &execution) {
    HirAstCallable callable;
    callable.isExecution = true;
    callable.semanticNodeId = execution.semanticNodeId;
    callable.nameId = module_.symbols.intern(execution.name);
    callable.fullPathId = module_.symbols.intern(execution.fullPath);
    callable.namespacePrefixId = module_.symbols.intern(execution.namespacePrefix);
    callable.transforms = transformsOf(execution.transforms);
    callable.templateArgIds = symbolsOf(execution.templateArgs);
    for (const Expr &argument : execution.arguments) {
      callable.parameterNodeIds.push_back(publishExpr(argument));
      collectEffects(argument, callable.effectsTransformArguments);
    }
    for (const Expr &bodyArgument : execution.bodyArguments) {
      callable.statementNodeIds.push_back(publishExpr(bodyArgument));
      collectEffects(bodyArgument, callable.effectsTransformArguments);
    }
    callable.argNameIds = labelsOf(execution.argumentNames);
    callable.hasBodyArguments = execution.hasBodyArguments;
    callable.sourceLine = execution.sourceLine;
    callable.sourceColumn = execution.sourceColumn;
    place(std::move(callable));
  }

private:
  // What a definition says about itself beyond its body: contracts, sum variants, flags and the end of its body.
  void publishDefinitionDetails(const Definition &definition, HirAstCallable &callable) {
    callable.instanceRequestedById = internOrInvalid(definition.instanceRequestedBy);
    for (const ContractClause &clause : definition.contractClauses) {
      HirAstContractClause fact;
      fact.postcondition = clause.postcondition;
      fact.textId = intern(clause.text);
      fact.checkPathId = internOrInvalid(clause.checkPath);
      fact.argumentNameIds = symbolsOf(clause.argumentNames);
      fact.sourceLine = clause.sourceLine;
      fact.sourceColumn = clause.sourceColumn;
      callable.contractClauses.push_back(std::move(fact));
    }
    callable.templateArgIsPack = definition.templateArgIsPack;
    for (const TemplatePackBinding &binding : definition.templatePackBindings) {
      HirAstPackBinding fact;
      fact.parameterNameId = intern(binding.parameterName);
      fact.argumentIds = symbolsOf(binding.arguments);
      callable.templatePackBindings.push_back(std::move(fact));
    }
    for (const SumVariant &variant : definition.sumVariants) {
      HirAstSumVariant fact;
      fact.nameId = intern(variant.name);
      fact.hasPayload = variant.hasPayload;
      fact.payloadTypeId = internOrInvalid(variant.payloadType);
      fact.payloadTemplateArgIds = symbolsOf(variant.payloadTemplateArgs);
      fact.payloadTypeTextId = internOrInvalid(variant.payloadTypeText);
      fact.variantIndex = variant.variantIndex;
      fact.sourceLine = variant.sourceLine;
      fact.sourceColumn = variant.sourceColumn;
      fact.semanticNodeId = variant.semanticNodeId;
      callable.sumVariants.push_back(std::move(fact));
    }
    callable.functionStatedEffectIds = symbolsOf(definition.functionStatedEffects);
    callable.hasReturnStatement = definition.hasReturnStatement;
    callable.isGeneratedLambdaClosure = definition.isGeneratedLambdaClosure;
    callable.lambdaDeclaresEffects = definition.lambdaDeclaresEffects;
    callable.isGeneratedFunctionCall = definition.isGeneratedFunctionCall;
    callable.isGeneratedFunctionForwarder = definition.isGeneratedFunctionForwarder;
    callable.isGeneratedFunctionBox = definition.isGeneratedFunctionBox;
    callable.sourceEndLine = definition.sourceEndLine;
    callable.sourceEndColumn = definition.sourceEndColumn;
  }

  SymbolId intern(const std::string &text) {
    return module_.symbols.intern(text);
  }

  // Appends a callable; one that carries a node id another callable already carries differently is a conflict.
  void place(HirAstCallable &&callable) {
    const uint64_t id = callable.semanticNodeId;
    if (id != 0) {
      const auto [it, inserted] =
          module_.astCallableIndexByNodeId.try_emplace(id, module_.astCallables.size());
      if (!inserted && !(module_.astCallables[it->second] == callable)) {
        module_.astNodeIdConflicts.push_back(id);
      }
    }
    module_.astCallables.push_back(std::move(callable));
  }

  SymbolId internOrInvalid(const std::string &text) {
    return text.empty() ? InvalidSymbolId : intern(text);
  }

  void collectCallPaths(const Expr &expr, std::vector<SymbolId> &out) {
    if (expr.kind() == Expr::Kind::Call && !expr.resolvedCallPath().empty()) {
      out.push_back(intern(expr.resolvedCallPath()));
    }
    for (const Expr &arg : expr.args()) {
      collectCallPaths(arg, out);
    }
    for (const Expr &bodyArgument : expr.bodyArguments()) {
      collectCallPaths(bodyArgument, out);
    }
  }

  static bool containsTry(const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call && expr.name() == "try") {
      return true;
    }
    for (const Expr &arg : expr.args()) {
      if (containsTry(arg)) {
        return true;
      }
    }
    for (const Expr &bodyArgument : expr.bodyArguments()) {
      if (containsTry(bodyArgument)) {
        return true;
      }
    }
    return false;
  }

  void collectEffects(const Expr &expr, std::vector<std::vector<SymbolId>> &out) {
    for (const Transform &transform : expr.transforms()) {
      if (transform.name == "effects") {
        out.push_back(symbolsOf(transform.arguments));
      }
    }
    for (const Expr &arg : expr.args()) {
      collectEffects(arg, out);
    }
    for (const Expr &bodyArgument : expr.bodyArguments()) {
      collectEffects(bodyArgument, out);
    }
  }

  // Keeps `fact` under `id`; a second, different fact for the same id is a conflict the verifier reports.
  template <typename Fact>
  void place(std::unordered_map<uint64_t, Fact> &table, uint64_t id, Fact &&fact) {
    const auto [it, inserted] = table.try_emplace(id, std::move(fact));
    if (!inserted && !(it->second == fact)) {
      module_.astNodeIdConflicts.push_back(id);
    }
  }

  std::vector<SymbolId> symbolsOf(const std::vector<std::string> &texts) {
    std::vector<SymbolId> ids;
    ids.reserve(texts.size());
    for (const std::string &text : texts) {
      ids.push_back(intern(text));
    }
    return ids;
  }

  std::vector<SymbolId> labelsOf(const std::vector<std::optional<std::string>> &labels) {
    std::vector<SymbolId> ids;
    ids.reserve(labels.size());
    for (const std::optional<std::string> &label : labels) {
      ids.push_back(label.has_value() ? intern(*label) : InvalidSymbolId);
    }
    return ids;
  }

  std::vector<HirAstTransform> transformsOf(const std::vector<Transform> &transforms) {
    std::vector<HirAstTransform> out;
    out.reserve(transforms.size());
    for (const Transform &transform : transforms) {
      HirAstTransform fact;
      fact.nameId = intern(transform.name);
      fact.templateArgIds = symbolsOf(transform.templateArgs);
      fact.argumentIds = symbolsOf(transform.arguments);
      out.push_back(std::move(fact));
    }
    return out;
  }

  // Publishes `expr` and everything below it; returns its node id (0 when the node has none). A node without an id
  // that sits below a node that has one (`needsId`) gets a synthetic id, so that every child a published node lists
  // has a node of its own; synthetic ids set the top bit and never collide with the program's ids.
  uint64_t publishExpr(const Expr &expr, bool needsId = false) {
    uint64_t id = expr.semanticNodeId;
    if (id == 0 && needsId) {
      id = SyntheticNodeIdBit | ++syntheticNodeCount_;
    }
    std::vector<uint64_t> argIds;
    argIds.reserve(expr.args().size());
    for (const Expr &arg : expr.args()) {
      argIds.push_back(publishExpr(arg, id != 0));
    }
    std::vector<uint64_t> bodyIds;
    bodyIds.reserve(expr.bodyArguments().size());
    for (const Expr &bodyArgument : expr.bodyArguments()) {
      bodyIds.push_back(publishExpr(bodyArgument, id != 0));
    }
    for (const Expr &capture : expr.lambdaInitCaptures()) {
      publishExpr(capture, id != 0);
    }
    if (id == 0) {
      return 0;
    }
    HirAstNode node;
    switch (expr.kind()) {
    case Expr::Kind::Literal:
      node.kind = HirAstNodeKind::Literal;
      node.literalValue = expr.literalValue();
      break;
    case Expr::Kind::BoolLiteral:
      node.kind = HirAstNodeKind::BoolLiteral;
      node.literalValue = expr.boolValue ? 1 : 0;
      break;
    case Expr::Kind::FloatLiteral:
      node.kind = HirAstNodeKind::FloatLiteral;
      node.literalTextId = intern(expr.floatValue());
      break;
    case Expr::Kind::StringLiteral:
      node.kind = HirAstNodeKind::StringLiteral;
      node.literalTextId = intern(expr.stringValue());
      break;
    case Expr::Kind::Name:
      node.kind = HirAstNodeKind::Name;
      break;
    case Expr::Kind::Call:
      node.kind = HirAstNodeKind::Call;
      break;
    }
    node.nameId = intern(expr.name());
    node.resolvedCallPathId = internOrInvalid(expr.resolvedCallPath());
    node.namespacePrefixId = intern(expr.namespacePrefix());
    node.sourceNameId = internOrInvalid(expr.sourceName());
    node.intWidth = expr.intWidth;
    node.floatWidth = expr.floatWidth;
    node.isUnsigned = expr.isUnsigned;
    node.isBinding = expr.isBinding;
    node.isBraceConstructor = expr.isBraceConstructor;
    node.isMethodCall = expr.isMethodCall;
    node.sourceIsMethodCall = expr.sourceIsMethodCall;
    node.isFieldAccess = expr.isFieldAccess;
    node.isLambda = expr.isLambda;
    node.isSpread = expr.isSpread;
    node.hasBodyArguments = expr.hasBodyArguments;
    node.sourceLine = expr.sourceLine;
    node.sourceColumn = expr.sourceColumn;
    node.transforms = transformsOf(expr.transforms());
    node.templateArgIds = symbolsOf(expr.templateArgs());
    node.argNameIds = labelsOf(expr.argNames());
    node.argNodeIds = std::move(argIds);
    node.bodyArgumentNodeIds = std::move(bodyIds);
    place(module_.astNodes, id, std::move(node));
    return id;
  }

  static constexpr uint64_t SyntheticNodeIdBit = uint64_t{1} << 63;
  uint64_t syntheticNodeCount_ = 0;
  HirModule &module_;
};

} // namespace

void publishAstNodeFacts(const Program &program, HirModule &module) {
  AstFactsPublisher publisher(module);
  for (const Definition &definition : program.definitions) {
    publisher.publishDefinition(definition);
  }
  for (const Execution &execution : program.executions) {
    publisher.publishExecution(execution);
  }
  for (const semantics::ReturnDependencyComponent &component :
       semantics::buildReturnDependencyOrder(program)) {
    HirReturnDependencyComponent fact;
    fact.hasCycle = component.hasCycle;
    for (const std::string &path : component.definitionPaths) {
      fact.definitionPathIds.push_back(module.symbols.intern(path));
    }
    module.returnDependencyOrder.push_back(std::move(fact));
  }
}

} // namespace primec
