#pragma once

#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"

#include <string>
#include <vector>

namespace primec {

// A field read whose receiver is a name or another such field read (`box.name`, `a.b.name`, `this.name`): its type
// is reported reliably, so a text operator takes it as an operand.
bool isNamedFieldChain(const Expr &operand);

// `a + "lit" + b`, `"lit" + a` and `view + a` where every operand is a `/std/text/String`, a `/std/text/view/StringView`
// or a string literal, and at least one is not a literal: the whole chain becomes one `opPlusMany` call, which allocates
// once (docs/spec/strings-and-views.md, Operators). A chain of only Strings and a chain of only literals are left to
// their own rules. When the members live in the view module and it is not imported, the module is requested and the
// call returns false so the pipeline compiles again. Returns true when `expr` was rewritten.
bool rewriteTextConcatChain(Expr &expr,
                            const std::string &namespacePrefix,
                            Context &ctx,
                            const LocalTypeMap &locals,
                            const std::vector<semantics::ParameterInfo> &params,
                            bool allowMathBare);

} // namespace primec
