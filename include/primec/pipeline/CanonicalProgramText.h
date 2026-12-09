#pragma once

// The canonical form of a compiled program: the validated AST and the generic definitions as parsed, printed by
// `src/ast/AstPrinter.cpp` (the text the definition hashes of the outline come from). The raise lint and the formatter
// compare two compiles of one program through it: equal text means the rewrite did not change what the program means.

#include "primec/pipeline/CompilePipeline.h"

#include <string>

namespace primec {

std::string canonicalProgramText(const CompilePipelineOutput &output);

} // namespace primec
