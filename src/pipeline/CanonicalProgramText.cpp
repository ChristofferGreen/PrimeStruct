#include "primec/pipeline/CanonicalProgramText.h"

#include "primec/ast/AstPrinter.h"

namespace primec {

std::string canonicalProgramText(const CompilePipelineOutput &output) {
  const AstPrinter printer;
  Program generics;
  generics.definitions = output.parsedDefinitions;
  return printer.print(output.program) + std::string(1, '\0') + printer.print(generics);
}

} // namespace primec
