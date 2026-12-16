#pragma once

#include <string>

#include "primec/ast/Ast.h"

namespace primec::semantics {

// True when the definition is a foreign declaration (carries `[extern]` and is not a namespace).
bool isExternDefinition(const Definition &def);

// The metadata of a foreign declaration: `symbol` (the function name when not given), `abi` ("c" when not given), the
// optional `lib` and `header`, and whether it is `[trusted]`. `isForeign` is false for any other definition.
struct ExternMetadata {
  bool isForeign = false;
  std::string symbol = {};
  std::string abi = {};
  std::string lib = {};
  std::string header = {};
  bool trusted = false;
};
ExternMetadata externMetadata(const Definition &def);

// The rules of a foreign declaration `[extern(symbol="name", abi="c")]`: an empty body, an explicit return type, no
// template parameters, no `[host]`, a known `abi` ("c" or "cpp"), a `symbol` that is a C identifier, plain `lib`/`header` strings, each key at
// most once, and `[pure]` only together with `[trusted]`. `isFreeFunction` is false for a struct member. Returns the problem
// as a sentence, empty when the declaration is well formed; the caller appends the definition's path.
std::string externDeclarationProblem(const Definition &def, bool isFreeFunction);

// The `header` named by a `[namespace extern(header="...")]`; empty when the definition has none.
std::string externNamespaceHeader(const Definition &ns);

// The rules of `[namespace extern(abi="c", lib="name", header="name.h")]`: only abi, lib and header, each at most once,
// as plain strings. Empty when the namespace is well formed or has no `extern`.
std::string externNamespaceProblem(const Definition &def);

} // namespace primec::semantics
