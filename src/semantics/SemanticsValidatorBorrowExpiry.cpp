#include "SemanticsValidator.h"
#include "SemanticsValidatorStatementBindingsHelpers.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec::semantics {
namespace {

bool lambdaCaptureUsesName(const std::vector<std::string> &captures, const std::string &name) {
  for (const auto &capture : captures) {
    std::string token;
    std::vector<std::string> tokens;
    for (char c : capture) {
      if (std::isspace(static_cast<unsigned char>(c)) != 0) {
        if (!token.empty()) {
          tokens.push_back(token);
          token.clear();
        }
        continue;
      }
      token.push_back(c);
    }
    if (!token.empty()) {
      tokens.push_back(token);
    }
    if ((tokens.size() == 1 && tokens.front() == name) ||
        (tokens.size() == 2 && tokens.back() == name)) {
      return true;
    }
  }
  return false;
}

bool exprUsesNameImpl(const Expr &expr,
                      const std::string &name,
                      bool respectWriteTargets,
                      bool inWriteTarget,
                      const Expr *excludedExpr) {
  if (name.empty() || &expr == excludedExpr) {
    return false;
  }
  if (expr.kind == Expr::Kind::Name && expr.name == name) {
    return !respectWriteTargets || !inWriteTarget;
  }
  if (expr.isLambda) {
    if ((!respectWriteTargets || !inWriteTarget) &&
        lambdaCaptureUsesName(expr.lambdaCaptures, name)) {
      return true;
    }
    for (const auto &param : expr.args) {
      for (const auto &defaultArg : param.args) {
        if (exprUsesNameImpl(defaultArg, name, respectWriteTargets, false, excludedExpr)) {
          return true;
        }
      }
    }
    for (const auto &bodyExpr : expr.bodyArguments) {
      if (exprUsesNameImpl(bodyExpr, name, respectWriteTargets, false, excludedExpr)) {
        return true;
      }
    }
    return false;
  }
  if (respectWriteTargets && !expr.args.empty()) {
    std::string mutateName;
    if (isAssignCall(expr) || getBuiltinMutationName(expr, mutateName)) {
      if (exprUsesNameImpl(expr.args.front(), name, true, true, excludedExpr)) {
        return true;
      }
      for (size_t i = 1; i < expr.args.size(); ++i) {
        if (exprUsesNameImpl(expr.args[i], name, true, false, excludedExpr)) {
          return true;
        }
      }
      for (const auto &bodyExpr : expr.bodyArguments) {
        if (exprUsesNameImpl(bodyExpr, name, true, false, excludedExpr)) {
          return true;
        }
      }
      return false;
    }
  }
  for (const auto &arg : expr.args) {
    if (exprUsesNameImpl(arg, name, respectWriteTargets, false, excludedExpr)) {
      return true;
    }
  }
  for (const auto &bodyExpr : expr.bodyArguments) {
    if (exprUsesNameImpl(bodyExpr, name, respectWriteTargets, false, excludedExpr)) {
      return true;
    }
  }
  return false;
}

} // namespace

bool SemanticsValidator::exprUsesName(const Expr &expr, const std::string &name) const {
  return exprUsesNameImpl(expr, name, false, false, nullptr);
}

bool SemanticsValidator::statementsUseNameFrom(const std::vector<Expr> &statements,
                                               size_t startIndex,
                                               const std::string &name) const {
  for (size_t index = startIndex; index < statements.size(); ++index) {
    if (exprUsesName(statements[index], name)) {
      return true;
    }
  }
  return false;
}

void SemanticsValidator::expireReferenceBorrowsForRanges(const std::vector<ParameterInfo> &params,
                                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                                         const std::vector<BorrowLivenessRange> &ranges) {
  auto rangesUseNameImpl = [&](const std::string &name, bool respectWriteTargets) -> bool {
    for (const BorrowLivenessRange &range : ranges) {
      if (range.statements == nullptr) {
        continue;
      }
      const std::vector<Expr> &candidates = *range.statements;
      const size_t startIndex = std::min(range.startIndex, candidates.size());
      for (size_t index = startIndex; index < candidates.size(); ++index) {
        if (exprUsesNameImpl(candidates[index], name, respectWriteTargets, false, nullptr)) {
          return true;
        }
      }
    }
    return false;
  };
  auto isSoaFieldViewBindingType = [](const BindingInfo &binding) -> bool {
    return isSoaFieldViewTypePath(binding.typeName);
  };
  auto referenceRootForBinding = [&](const std::string &bindingName,
                                     const BindingInfo &binding) -> std::string {
    if (binding.typeName != "Reference" && !isSoaFieldViewBindingType(binding) &&
        !(binding.typeName == "auto" && !binding.referenceRoot.empty()) &&
        !binding.isContainerView) {
      return "";
    }
    if (!binding.referenceRoot.empty()) {
      return binding.referenceRoot;
    }
    return bindingName;
  };
  auto pointerAliasUsesReferenceRoot = [&](const std::string &referenceRoot) -> bool {
    if (referenceRoot.empty()) {
      return false;
    }
    auto pointerUsesRoot = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
      if (binding.typeName != "Pointer" || binding.referenceRoot != referenceRoot) {
        return false;
      }
      return rangesUseNameImpl(bindingName, true);
    };
    for (const auto &param : params) {
      if (pointerUsesRoot(param.name, param.binding)) {
        return true;
      }
    }
    for (const auto &entry : locals) {
      if (pointerUsesRoot(entry.first, entry.second)) {
        return true;
      }
    }
    return false;
  };
  auto updateName = [&](const std::string &bindingName, const BindingInfo &binding) {
    // A pointer rooted at a binding is a borrow of it until the pointer's last use (a move of the root checks it).
    if (binding.typeName == "Pointer" && !binding.referenceRoot.empty()) {
      if (rangesUseNameImpl(bindingName, false)) {
        currentValidationState_.endedReferenceBorrows.erase(bindingName);
      } else {
        currentValidationState_.endedReferenceBorrows.insert(bindingName);
      }
      return;
    }
    const std::string referenceRoot = referenceRootForBinding(bindingName, binding);
    if (referenceRoot.empty()) {
      return;
    }
    if (rangesUseNameImpl(bindingName, false) || pointerAliasUsesReferenceRoot(referenceRoot)) {
      currentValidationState_.endedReferenceBorrows.erase(bindingName);
      return;
    }
    currentValidationState_.endedReferenceBorrows.insert(bindingName);
  };
  for (const auto &param : params) {
    updateName(param.name, param.binding);
  }
  for (const auto &entry : locals) {
    updateName(entry.first, entry.second);
  }
}

void SemanticsValidator::expireReferenceBorrowsForRemainder(const std::vector<ParameterInfo> &params,
                                                            const std::unordered_map<std::string, BindingInfo> &locals,
                                                            const std::vector<Expr> &statements,
                                                            size_t nextIndex) {
  const std::vector<BorrowLivenessRange> ranges = {
      BorrowLivenessRange{&statements, nextIndex},
  };
  expireReferenceBorrowsForRanges(params, locals, ranges);
}

bool SemanticsValidator::hasActiveBorrowAfterCurrentPointerWrite(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &writeExpr,
    const std::string &rootName,
    const std::string &ignoreBorrowName) const {
  if (currentValidationState_.context.definitionIsUnsafe || rootName.empty() ||
      ignoreBorrowName.empty()) {
    return true;
  }
  const BindingInfo *ignoredBinding = findParamBinding(params, ignoreBorrowName);
  if (ignoredBinding == nullptr) {
    if (const auto it = locals.find(ignoreBorrowName); it != locals.end()) {
      ignoredBinding = &it->second;
    }
  }
  if (ignoredBinding == nullptr ||
      normalizeBindingTypeName(ignoredBinding->typeName) != "Pointer") {
    return true;
  }
  const Expr *currentStatement = currentValidationState_.currentBorrowStatement;
  const auto &tailRanges = currentValidationState_.tailLivenessRanges;
  auto rangesUseNameImpl = [&](const std::string &name, bool respectWriteTargets) -> bool {
    for (const BorrowLivenessRange &range : tailRanges) {
      if (range.statements == nullptr) {
        continue;
      }
      const std::vector<Expr> &candidates = *range.statements;
      const size_t startIndex = std::min(range.startIndex, candidates.size());
      for (size_t index = startIndex; index < candidates.size(); ++index) {
        if (exprUsesNameImpl(candidates[index], name, respectWriteTargets, false, nullptr)) {
          return true;
        }
      }
    }
    return false;
  };
  auto isBorrowToRoot = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
    if (bindingName == rootName || bindingName == ignoreBorrowName ||
        currentValidationState_.endedReferenceBorrows.count(bindingName) > 0) {
      return false;
    }
    std::string borrowRoot =
        statementBindingsHelpers::referenceRootForBorrowBinding(bindingName, binding);
    if (binding.isContainerView && !borrowRoot.empty() && borrowRoot != rootName) {
      if (const auto aliasIt = locals.find(borrowRoot);
          aliasIt != locals.end() && !aliasIt->second.isContainerView &&
          aliasIt->second.referenceRoot == rootName &&
          normalizeBindingTypeName(aliasIt->second.typeName) == "Reference") {
        borrowRoot = rootName;
      }
    }
    return borrowRoot == rootName;
  };
  auto checkBorrow = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
    if (binding.typeName == "Pointer" && binding.referenceRoot == rootName) {
      const Expr *excluded = (bindingName == ignoreBorrowName) ? &writeExpr : nullptr;
      if (rangesUseNameImpl(bindingName, true)) {
        return true;
      }
      return currentStatement != nullptr &&
             exprUsesNameImpl(*currentStatement, bindingName, true, false, excluded);
    }
    if (!isBorrowToRoot(bindingName, binding)) {
      return false;
    }
    if (rangesUseNameImpl(bindingName, false)) {
      return true;
    }
    return currentStatement != nullptr &&
           exprUsesNameImpl(*currentStatement, bindingName, false, false, nullptr);
  };
  for (const auto &param : params) {
    if (checkBorrow(param.name, param.binding)) {
      return true;
    }
  }
  for (const auto &entry : locals) {
    if (checkBorrow(entry.first, entry.second)) {
      return true;
    }
  }
  return false;
}

} // namespace primec::semantics
