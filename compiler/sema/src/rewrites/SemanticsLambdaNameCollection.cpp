#include "rewrites/SemanticsLambdaNameCollection.h"

#include <cctype>

namespace primec::semantics {

// Variables a lambda body reads (names only, not calls).
void collectValueNames(const Expr &expr, LambdaNameSet &out) {
  if (expr.kind() == Expr::Kind::Name) {
    out.insert(expr.name());
    return;
  }
  for (const Expr &arg : expr.args()) {
    collectValueNames(arg, out);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectValueNames(arg, out);
  }
}

// Names a lambda body reads (variables and bare calls), for `[=]`/`[&]`.
void collectUsedNames(const Expr &expr, LambdaNameSet &out) {
  if (expr.kind() == Expr::Kind::Name) {
    out.insert(expr.name());
    return;
  }
  if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall && !expr.isBinding && !expr.isLambda &&
      expr.name().find('/') == std::string::npos) {
    out.insert(expr.name());
  }
  for (const Expr &arg : expr.args()) {
    collectUsedNames(arg, out);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectUsedNames(arg, out);
  }
}

// Identifiers inside a type or template-argument text (`Reference<Pair<T, i32>>` yields Reference, Pair, T, i32).
static void collectTextIdentifiers(const std::string &text, LambdaNameSet &out) {
  size_t start = std::string::npos;
  for (size_t i = 0; i <= text.size(); ++i) {
    const bool identChar =
        i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_');
    if (identChar) {
      if (start == std::string::npos) {
        start = i;
      }
    } else if (start != std::string::npos) {
      out.insert(text.substr(start, i - start));
      start = std::string::npos;
    }
  }
}

// Every identifier a lambda writes in a type position: transforms (parameter, local and capture types), template
// arguments of calls, and names. A lambda in a generic definition needs the definition's type parameters among its
// own template parameters exactly when it writes one of them.
void collectTypeIdentifiers(const Expr &expr, LambdaNameSet &out) {
  for (const Transform &transform : expr.transforms()) {
    collectTextIdentifiers(transform.name, out);
    for (const std::string &arg : transform.templateArgs) {
      collectTextIdentifiers(arg, out);
    }
  }
  for (const std::string &arg : expr.templateArgs()) {
    collectTextIdentifiers(arg, out);
  }
  if (expr.kind() == Expr::Kind::Call || expr.kind() == Expr::Kind::Name) {
    collectTextIdentifiers(expr.name(), out);
  }
  for (const Expr &arg : expr.args()) {
    collectTypeIdentifiers(arg, out);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectTypeIdentifiers(arg, out);
  }
  for (const Expr &init : expr.lambdaInitCaptures()) {
    collectTypeIdentifiers(init, out);
  }
}

void collectBoundNames(const Expr &expr, LambdaNameSet &out) {
  if (expr.isBinding) {
    out.insert(expr.name());
  }
  for (const Expr &arg : expr.args()) {
    collectBoundNames(arg, out);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectBoundNames(arg, out);
  }
}

} // namespace primec::semantics
