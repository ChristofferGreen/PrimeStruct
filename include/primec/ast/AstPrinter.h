#pragma once

#include <string>

#include "primec/ast/Ast.h"

namespace primec {

class AstPrinter {
public:
  std::string print(const Program &program) const;
  // The canonical text of what a definition is (transforms except `summary`, template parameters, parameters; not its name)
  // and of what it does (its statements, one per line): the input of the outline's definition hashes.
  std::string printDefinitionSignature(const Definition &definition) const;
  std::string printDefinitionBody(const Definition &definition) const;
};

} // namespace primec
