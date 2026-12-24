#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "primec/support/Ascii.h"

#include <cctype>
#include <string_view>

namespace primec {

namespace {

bool isIdentifierChar(char ch) {
  const unsigned char uc = static_cast<unsigned char>(ch);
  return std::isalnum(uc) || ch == '_';
}

bool isCtForIdentifier(std::string_view name) {
  if (name.empty()) {
    return false;
  }
  const unsigned char first = static_cast<unsigned char>(name.front());
  if (!(std::isalpha(first) || name.front() == '_')) {
    return false;
  }
  for (size_t i = 1; i < name.size(); ++i) {
    if (!isIdentifierChar(name[i])) {
      return false;
    }
  }
  return true;
}

bool substituteCtForIndexInExpr(Expr &expr,
                                const std::string &indexParamName,
                                size_t indexValue) {
  const std::string indexText = std::to_string(indexValue);
  if (expr.kind() == Expr::Kind::Name && expr.name() == indexParamName) {
    expr.setName("");
    expr.setSourceName("");
    expr.setKind(Expr::Kind::Literal);
    expr.setLiteralValue(static_cast<uint64_t>(indexValue));
    expr.intWidth = 32;
    expr.isUnsigned = false;
    return true;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return true;
  }
  for (Transform &transform : expr.mutableTransforms()) {
    bool changed = false;
    for (std::string &arg : transform.templateArgs) {
      std::string replaced = substituteIdentifierToken(arg, indexParamName, indexText);
      if (replaced != arg) {
        arg = std::move(replaced);
        changed = true;
      }
    }
    if (changed) {
      transform.templateArgDetails.clear();
    }
  }
  bool templateArgsChanged = false;
  for (std::string &arg : expr.mutableTemplateArgs()) {
    std::string replaced = substituteIdentifierToken(arg, indexParamName, indexText);
    if (replaced != arg) {
      arg = std::move(replaced);
      templateArgsChanged = true;
    }
  }
  if (templateArgsChanged) {
    expr.mutableTemplateArgDetails().clear();
  }
  for (Expr &arg : expr.mutableArgs()) {
    substituteCtForIndexInExpr(arg, indexParamName, indexValue);
  }
  for (Expr &bodyStmt : expr.mutableBodyArguments()) {
    substituteCtForIndexInExpr(bodyStmt, indexParamName, indexValue);
  }
  return true;
}

bool resolveCtForTripCount(const Expr &expr,
                           const Definition &def,
                           const SubstMap &mapping,
                           std::string &indexParamOut,
                           size_t &tripCountOut,
                           std::string &error) {
  indexParamOut.clear();
  tripCountOut = 0;
  if (!expr.hasBodyArguments) {
    error = "ct_for requires a body block";
    return false;
  }
  for (const auto &argName : expr.argNames()) {
    if (argName.has_value()) {
      error = "ct_for does not accept named arguments";
      return false;
    }
  }
  if (expr.templateArgs().empty() || expr.templateArgs().size() > 2) {
    error = "ct_for requires <Index, Ts...> or <Index>(count)";
    return false;
  }
  indexParamOut = trimAscii(expr.templateArgs()[0]);
  if (!isCtForIdentifier(indexParamOut)) {
    error = "ct_for index parameter must be an identifier: " + indexParamOut;
    return false;
  }
  if (expr.templateArgs().size() == 2) {
    if (!expr.args().empty()) {
      error = "ct_for<Index, Ts...> does not accept call arguments";
      return false;
    }
    std::string packName;
    if (!splitTypePackExpansionText(expr.templateArgs()[1], packName)) {
      packName = trimAscii(expr.templateArgs()[1]);
    }
    const TemplatePackBinding *packBinding = findTemplatePackBinding(def, packName);
    if (packBinding == nullptr) {
      error = "unknown type-pack parameter for ct_for: " + packName;
      return false;
    }
    tripCountOut = packBinding->arguments.size();
    return true;
  }
  if (expr.args().size() != 1) {
    error = "ct_for<Index>(count) requires exactly one count argument";
    return false;
  }
  const Expr &countArg = expr.args().front();
  if (countArg.kind() == Expr::Kind::Literal && countArg.intWidth > 0) {
    tripCountOut = static_cast<size_t>(countArg.literalValue());
    return true;
  }
  if (countArg.kind() == Expr::Kind::Call && !countArg.isMethodCall && !countArg.isBinding &&
      countArg.name() == "pack_count") {
    if (countArg.templateArgs().size() != 1 || !countArg.args().empty()) {
      error = "pack_count requires one type-pack template argument and no call arguments";
      return false;
    }
    std::string packName;
    if (!splitTypePackExpansionText(countArg.templateArgs()[0], packName)) {
      packName = trimAscii(countArg.templateArgs()[0]);
    }
    const TemplatePackBinding *packBinding = findTemplatePackBinding(def, packName);
    if (packBinding == nullptr) {
      error = "unknown type-pack parameter for pack_count: " + packName;
      return false;
    }
    tripCountOut = packBinding->arguments.size();
    return true;
  }
  uint64_t resolved = 0;
  if (countArg.kind() == Expr::Kind::Name &&
      resolveTemplateIndexText(countArg.name(), mapping, resolved)) {
    tripCountOut = static_cast<size_t>(resolved);
    return true;
  }
  error = "ct_for count must be an integer literal or pack_count<Ts...>()";
  return false;
}

} // namespace

std::string substituteIdentifierToken(const std::string &input,
                                      const std::string &target,
                                      const std::string &replacement) {
  if (target.empty() || input.empty()) {
    return input;
  }
  std::string out;
  out.reserve(input.size());
  size_t i = 0;
  while (i < input.size()) {
    if (isIdentifierChar(input[i])) {
      size_t j = i;
      while (j < input.size() && isIdentifierChar(input[j])) {
        ++j;
      }
      const std::string_view token(input.data() + i, j - i);
      if (token == target) {
        out += replacement;
      } else {
        out.append(token.data(), token.size());
      }
      i = j;
      continue;
    }
    out.push_back(input[i]);
    ++i;
  }
  return out;
}

void substituteTypeTokenInExpr(Expr &expr,
                               const std::string &target,
                               const std::string &replacement) {
  if (expr.kind() != Expr::Kind::Call) {
    return;
  }
  for (Transform &transform : expr.mutableTransforms()) {
    bool changed = false;
    for (std::string &arg : transform.templateArgs) {
      std::string replaced = substituteIdentifierToken(arg, target, replacement);
      if (replaced != arg) {
        arg = std::move(replaced);
        changed = true;
      }
    }
    if (changed) {
      transform.templateArgDetails.clear();
    }
  }
  bool templateArgsChanged = false;
  for (std::string &arg : expr.mutableTemplateArgs()) {
    std::string replaced = substituteIdentifierToken(arg, target, replacement);
    if (replaced != arg) {
      arg = std::move(replaced);
      templateArgsChanged = true;
    }
  }
  if (templateArgsChanged) {
    expr.mutableTemplateArgDetails().clear();
  }
  for (Expr &arg : expr.mutableArgs()) {
    substituteTypeTokenInExpr(arg, target, replacement);
  }
  for (Expr &bodyStmt : expr.mutableBodyArguments()) {
    substituteTypeTokenInExpr(bodyStmt, target, replacement);
  }
}

const TemplatePackBinding *findMappedPackBindingInTemplateArgs(
    const Definition &def,
    const std::vector<std::string> &templateArgs,
    std::string &error,
    const std::string &contextLabel) {
  const TemplatePackBinding *found = nullptr;
  for (const std::string &arg : templateArgs) {
    size_t i = 0;
    while (i < arg.size()) {
      if (!isIdentifierChar(arg[i])) {
        ++i;
        continue;
      }
      size_t j = i;
      while (j < arg.size() && isIdentifierChar(arg[j])) {
        ++j;
      }
      const std::string token = arg.substr(i, j - i);
      if (const TemplatePackBinding *candidate = findTemplatePackBinding(def, token)) {
        if (found != nullptr && found->parameterName != candidate->parameterName) {
          error = "multiple distinct type-pack parameters in " + contextLabel + ": " +
                  found->parameterName + ", " + candidate->parameterName;
          return nullptr;
        }
        found = candidate;
      }
      i = j;
    }
  }
  return found;
}

bool expandCtForInStatements(std::vector<Expr> &statements,
                             const Definition &def,
                             const SubstMap &mapping,
                             std::string &error) {
  for (size_t i = 0; i < statements.size(); ++i) {
    Expr &stmt = statements[i];
    if (stmt.kind() == Expr::Kind::Call && !stmt.isMethodCall && !stmt.isBinding &&
        stmt.name() == "ct_for") {
      std::string indexParam;
      size_t tripCount = 0;
      if (!resolveCtForTripCount(stmt, def, mapping, indexParam, tripCount, error)) {
        return false;
      }
      const Expr sourceStmt = stmt;
      std::vector<Expr> expanded;
      expanded.reserve(tripCount);
      for (size_t idx = 0; idx < tripCount; ++idx) {
        Expr cond;
        cond.setKind(Expr::Kind::BoolLiteral);
        cond.boolValue = true;
        cond.sourceLine = sourceStmt.sourceLine;
        cond.sourceColumn = sourceStmt.sourceColumn;

        Expr thenBranch;
        thenBranch.setKind(Expr::Kind::Call);
        thenBranch.setName("then");
        thenBranch.setSourceName("then");
        thenBranch.setNamespacePrefix(sourceStmt.namespacePrefix());
        thenBranch.sourceLine = sourceStmt.sourceLine;
        thenBranch.sourceColumn = sourceStmt.sourceColumn;
        thenBranch.hasBodyArguments = true;
        thenBranch.mutableBodyArguments() = sourceStmt.bodyArguments();
        for (Expr &bodyStmt : thenBranch.mutableBodyArguments()) {
          substituteCtForIndexInExpr(bodyStmt, indexParam, idx);
        }
        if (!expandCtForInStatements(thenBranch.mutableBodyArguments(), def, mapping, error)) {
          return false;
        }

        Expr elseBranch;
        elseBranch.setKind(Expr::Kind::Call);
        elseBranch.setName("else");
        elseBranch.setSourceName("else");
        elseBranch.setNamespacePrefix(sourceStmt.namespacePrefix());
        elseBranch.sourceLine = sourceStmt.sourceLine;
        elseBranch.sourceColumn = sourceStmt.sourceColumn;
        elseBranch.hasBodyArguments = true;

        Expr scope;
        scope.setKind(Expr::Kind::Call);
        scope.setName("if");
        scope.setSourceName("if");
        scope.setNamespacePrefix(sourceStmt.namespacePrefix());
        scope.sourceLine = sourceStmt.sourceLine;
        scope.sourceColumn = sourceStmt.sourceColumn;
        scope.mutableArgs().push_back(std::move(cond));
        scope.mutableArgNames().push_back(std::nullopt);
        scope.mutableArgs().push_back(std::move(thenBranch));
        scope.mutableArgNames().push_back(std::nullopt);
        scope.mutableArgs().push_back(std::move(elseBranch));
        scope.mutableArgNames().push_back(std::nullopt);
        expanded.push_back(std::move(scope));
      }
      statements.erase(statements.begin() + static_cast<std::ptrdiff_t>(i));
      statements.insert(statements.begin() + static_cast<std::ptrdiff_t>(i),
                        std::make_move_iterator(expanded.begin()),
                        std::make_move_iterator(expanded.end()));
      if (tripCount == 0) {
        --i;
      } else {
        i += tripCount - 1;
      }
      continue;
    }
    if (stmt.kind() != Expr::Kind::Call) {
      continue;
    }
    if (!expandCtForInStatements(stmt.mutableArgs(), def, mapping, error) ||
        !expandCtForInStatements(stmt.mutableBodyArguments(), def, mapping, error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
