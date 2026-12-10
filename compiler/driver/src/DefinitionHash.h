#pragma once

// The canonical-form hashes of a definition (`hash` in the program outline, docs/spec/integration-and-tooling.md,
// Program Outline). A hash covers the definition's own signature and body, written as the canonical AST text of
// `compiler/syntax/src/ast/AstPrinter.cpp`: a respelling (`0i32` and `0`, `a + b` and `plus(a, b)`) gives the same text. It does not
// cover callees, callers or template instances.

#include "primec/ast/Ast.h"

#include <string>

namespace primec {

// Names the text the hashes are computed from. A change to the canonical text, or to the way a hash is taken from it,
// gets a new name, so a stored hash of the old scheme is recognized as such instead of silently differing.
inline constexpr const char *DefinitionHashScheme = "canonical-ast-1";

struct DefinitionHashes {
  // The transforms (effects and contracts among them, `summary` excluded), template parameters, parameters and the
  // return type of the definition; not its name, so two definitions that differ only in name agree.
  std::string signature;
  // The statements of the definition.
  std::string body;
  // Both together.
  std::string whole;
};

// `resolvedReturn` is the return type of a function or method as the compiler knows it (also when the source leaves it
// out); pass an empty string for a definition that has none. Each hash is 16 lowercase hex digits (the first 64 bits of
// a SHA-256).
DefinitionHashes hashDefinition(const Definition &definition, const std::string &resolvedReturn);

} // namespace primec
