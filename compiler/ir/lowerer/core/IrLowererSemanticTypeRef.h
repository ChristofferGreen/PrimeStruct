#pragma once

#include <cstddef>
#include <string>

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

// Reads the type a semantic-product fact published as a parsed reference (`TypeId`) instead of splitting its text.
// `trimmedText` is the text the fact published for the same type. When the reference is present and spells exactly that
// text, `base` and `args` come from the interned type; otherwise (no product, no reference, another spelling) the text
// is split. The result is the one `splitTemplateTypeName(trimmedText, base, args)` gives.
bool splitSemanticTypeRef(const SemanticProgram *semanticProgram,
                          TypeId typeId,
                          const std::string &trimmedText,
                          std::string &base,
                          std::string &args);

// The reference of argument `index` of the published type, when `typeId` is present and spells exactly `trimmedText`;
// otherwise `InvalidTypeId`. Callers pass it with the text of that argument, which `splitSemanticTypeRef` checks again.
TypeId semanticTypeRefArgId(const SemanticProgram *semanticProgram,
                            TypeId typeId,
                            const std::string &trimmedText,
                            std::size_t index);

// The type transform (`Base` with its template arguments) a binding declared with the published type would carry.
Transform makeSemanticTypeTransform(const SemanticProgram *semanticProgram,
                                    TypeId typeId,
                                    const std::string &trimmedText);

} // namespace primec::ir_lowerer
