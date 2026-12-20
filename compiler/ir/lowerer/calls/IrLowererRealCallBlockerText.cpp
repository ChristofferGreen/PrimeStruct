#include "calls/IrLowererRealCallBlockerText.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <unordered_set>

namespace primec::ir_lowerer {

namespace {

// The text of the `return<T>` transform, or empty when the definition has none.
std::string returnTypeText(const HirDefinitionView &def) {
  for (const HirExprTransformView transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      return trimTemplateTypeText(transform.templateArgs.front());
    }
  }
  return {};
}

void collectVectorReturnForms(const HirExprView &expr,
                              std::unordered_set<std::string> &ownedVectors,
                              bool &allReturnsOwned) {
  if (expr.isLambda) {
    return;
  }
  if (expr.isBinding && expr.args().size() == 1) {
    bool isMutVector = false;
    bool isVector = false;
    for (const HirExprTransformView transform : expr.transforms()) {
      isMutVector = isMutVector || transform.name == "mut";
      isVector = isVector || (transform.name == "vector" && transform.templateArgs.size() == 1);
    }
    if (isVector && isMutVector) {
      ownedVectors.insert(expr.name());
    }
  }
  if (expr.kind() == HirExprKind::Call && expr.name() == "return") {
    if (expr.args().size() != 1 || expr.args().front().kind() != HirExprKind::Name ||
        ownedVectors.count(expr.args().front().name()) == 0) {
      allReturnsOwned = false;
    }
  }
  for (const HirExprView arg : expr.args()) {
    collectVectorReturnForms(arg, ownedVectors, allReturnsOwned);
  }
  for (const HirExprView bodyArg : expr.bodyArguments()) {
    collectVectorReturnForms(bodyArg, ownedVectors, allReturnsOwned);
  }
}

} // namespace

bool vectorResultReturnsOwnedLocals(const HirDefinitionView &def) {
  std::unordered_set<std::string> ownedVectors;
  bool allReturnsOwned = true;
  for (const HirExprView stmt : def.statements) {
    collectVectorReturnForms(stmt, ownedVectors, allReturnsOwned);
  }
  return allReturnsOwned;
}

const char *addressAbiBlockerCode(AddressAbiBlocker blocker) {
  switch (blocker) {
  case AddressAbiBlocker::None:
    return "";
  case AddressAbiBlocker::HostDefinition:
    return "host-definition";
  case AddressAbiBlocker::ForeignDeclaration:
    return "foreign-declaration";
  case AddressAbiBlocker::StructDefinition:
    return "struct-definition";
  case AddressAbiBlocker::SumDefinition:
    return "sum-definition";
  case AddressAbiBlocker::ComputeDefinition:
    return "compute-definition";
  case AddressAbiBlocker::RequireContract:
    return "require-contract";
  case AddressAbiBlocker::CollectionsHelper:
    return "collections-helper";
  case AddressAbiBlocker::LifecycleHelper:
    return "lifecycle-helper";
  case AddressAbiBlocker::ReceiverStruct:
    return "receiver-struct";
  case AddressAbiBlocker::ClosureReferenceCapture:
    return "closure-reference-capture";
  case AddressAbiBlocker::Parameter:
    return "parameter-type";
  case AddressAbiBlocker::SumParameter:
    return "sum-parameter";
  case AddressAbiBlocker::CollectionResult:
    return "collection-result";
  case AddressAbiBlocker::VectorResultNotOwned:
    return "vector-result-not-owned";
  case AddressAbiBlocker::UnsupportedResult:
    return "unsupported-result";
  case AddressAbiBlocker::InferredResult:
    return "inferred-result";
  case AddressAbiBlocker::UsesTry:
    return "uses-try";
  case AddressAbiBlocker::GeneratedTailValue:
    return "generated-tail-value";
  }
  return "";
}

std::string describeAddressAbiBlocker(AddressAbiBlocker blocker, const HirDefinitionView &def) {
  switch (blocker) {
  case AddressAbiBlocker::None:
    return {};
  case AddressAbiBlocker::HostDefinition:
    return "it is a `host` function, which is lowered at each call site";
  case AddressAbiBlocker::ForeignDeclaration:
    return "it is an `extern` declaration, which is lowered at each call site";
  case AddressAbiBlocker::StructDefinition:
    return "it is a `struct` definition";
  case AddressAbiBlocker::SumDefinition:
    return "it is a `sum` definition";
  case AddressAbiBlocker::ComputeDefinition:
    return "it is a `compute` function, which runs on a GPU";
  case AddressAbiBlocker::RequireContract:
    return "it has a `require` contract";
  case AddressAbiBlocker::CollectionsHelper:
    return "it is a helper of the canonical collections, which are expanded inline";
  case AddressAbiBlocker::LifecycleHelper:
    return "it is a `Create`, `Destroy`, `Copy` or `Move` helper, which callers expand where a "
           "value is made, "
           "copied or destroyed";
  case AddressAbiBlocker::ReceiverStruct:
    return "its receiver is a struct that holds a collection, which the address ABI does not pass";
  case AddressAbiBlocker::ClosureReferenceCapture:
    return "it is the `call` of a closure that captures a place by `Reference` or `Pointer`, so it "
           "runs in the "
           "frame that made the closure";
  case AddressAbiBlocker::Parameter:
    return "a parameter has a type the address ABI does not pass";
  case AddressAbiBlocker::SumParameter:
    return "a parameter is a sum, which a real call does not take: a function with a sum parameter "
           "stays inline";
  case AddressAbiBlocker::CollectionResult:
    return "its result is a struct of the canonical collections, which a real call does not return";
  case AddressAbiBlocker::VectorResultNotOwned:
    return "its result `" + returnTypeText(def) +
           "` is not always a `mut` vector local the function built, which a real call returns by "
           "copying its record: a function that returns a parameter, a field or another "
           "expression stays inline";
  case AddressAbiBlocker::UnsupportedResult: {
    const std::string result = returnTypeText(def);
    if (result.rfind("Result<", 0) == 0) {
      return "its result `" + result +
             "` is a packed `Result` whose value is not a scalar, a `File` or a struct: a "
             "real call returns one slot (the value or the error code) or the block of a struct, "
             "so a `Buffer`, a collection or a string value stays inline";
    }
    return "its result " + (result.empty() ? std::string("type") : "`" + result + "`") +
           " is not one a real call returns: a scalar, `void`, `never` and a struct are and, for a "
           "function of a library, a `string`, a `Pointer`, a sum, a packed `Result` and a "
           "`vector<T>`; a `Reference` is not. A `string` result is a real call only when every "
           "call site "
           "uses it as a runtime index: an argument of `print_line` or `count()`, a file open or "
           "another real call";
  }
  case AddressAbiBlocker::InferredResult:
    return "its result type is left out and inferred as a struct or a collection, which a real "
           "call "
           "returns only when the signature declares it";
  case AddressAbiBlocker::UsesTry:
    return "its body uses `try`";
  case AddressAbiBlocker::GeneratedTailValue:
    return "its body ends in a generated tail value instead of a `return` statement";
  }
  return {};
}

} // namespace primec::ir_lowerer
