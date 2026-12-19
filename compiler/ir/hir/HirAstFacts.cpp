#include "HirAstFacts.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::hir_detail {
namespace {

class AstFactsPublisher {
public:
  explicit AstFactsPublisher(HirModule &module) : module_(module) {
  }

  void publishDefinition(const Definition &definition) {
    if (definition.semanticNodeId == 0) {
      return;
    }
    HirAstCallable callable;
    callable.nameId = module_.symbols.intern(definition.name);
    callable.fullPathId = module_.symbols.intern(definition.fullPath);
    callable.namespacePrefixId = module_.symbols.intern(definition.namespacePrefix);
    callable.transforms = transformsOf(definition.transforms);
    callable.templateArgIds = symbolsOf(definition.templateArgs);
    for (const Expr &parameter : definition.parameters) {
      callable.parameterNodeIds.push_back(publishExpr(parameter));
    }
    for (const Expr &statement : definition.statements) {
      callable.statementNodeIds.push_back(publishExpr(statement));
    }
    if (definition.returnExpr.has_value()) {
      callable.returnNodeId = publishExpr(*definition.returnExpr);
    }
    callable.sourceLine = definition.sourceLine;
    callable.sourceColumn = definition.sourceColumn;
    place(module_.astCallables, definition.semanticNodeId, std::move(callable));
  }

  void publishExecution(const Execution &execution) {
    if (execution.semanticNodeId == 0) {
      return;
    }
    HirAstCallable callable;
    callable.isExecution = true;
    callable.nameId = module_.symbols.intern(execution.name);
    callable.fullPathId = module_.symbols.intern(execution.fullPath);
    callable.namespacePrefixId = module_.symbols.intern(execution.namespacePrefix);
    callable.transforms = transformsOf(execution.transforms);
    callable.templateArgIds = symbolsOf(execution.templateArgs);
    for (const Expr &argument : execution.arguments) {
      callable.parameterNodeIds.push_back(publishExpr(argument));
    }
    for (const Expr &bodyArgument : execution.bodyArguments) {
      callable.statementNodeIds.push_back(publishExpr(bodyArgument));
    }
    callable.argNameIds = labelsOf(execution.argumentNames);
    callable.hasBodyArguments = execution.hasBodyArguments;
    callable.sourceLine = execution.sourceLine;
    callable.sourceColumn = execution.sourceColumn;
    place(module_.astCallables, execution.semanticNodeId, std::move(callable));
  }

private:
  SymbolId intern(const std::string &text) {
    return module_.symbols.intern(text);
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

  // Publishes `expr` and everything below it; returns its node id (0 when the node has none).
  uint64_t publishExpr(const Expr &expr) {
    std::vector<uint64_t> argIds;
    argIds.reserve(expr.args().size());
    for (const Expr &arg : expr.args()) {
      argIds.push_back(publishExpr(arg));
    }
    std::vector<uint64_t> bodyIds;
    bodyIds.reserve(expr.bodyArguments().size());
    for (const Expr &bodyArgument : expr.bodyArguments()) {
      bodyIds.push_back(publishExpr(bodyArgument));
    }
    for (const Expr &capture : expr.lambdaInitCaptures()) {
      publishExpr(capture);
    }
    if (expr.semanticNodeId == 0) {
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
    node.namespacePrefixId = intern(expr.namespacePrefix());
    node.intWidth = expr.intWidth;
    node.floatWidth = expr.floatWidth;
    node.isUnsigned = expr.isUnsigned;
    node.isBinding = expr.isBinding;
    node.isBraceConstructor = expr.isBraceConstructor;
    node.isMethodCall = expr.isMethodCall;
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
    place(module_.astNodes, expr.semanticNodeId, std::move(node));
    return expr.semanticNodeId;
  }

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
}

} // namespace primec::hir_detail
