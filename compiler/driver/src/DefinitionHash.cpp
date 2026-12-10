#include "DefinitionHash.h"

#include "primec/ast/AstPrinter.h"
#include "primec/support/Sha256.h"

namespace primec {
namespace {

std::string shortHash(const std::string &text) {
  return sha256Hex(text).substr(0, 16);
}

} // namespace

DefinitionHashes hashDefinition(const Definition &definition, const std::string &resolvedReturn) {
  const AstPrinter printer;
  const std::string signature =
      printer.printDefinitionSignature(definition) + " -> " + resolvedReturn;
  const std::string body = printer.printDefinitionBody(definition);
  DefinitionHashes hashes;
  hashes.signature = shortHash(signature);
  hashes.body = shortHash(body);
  // A separator no canonical text contains keeps a signature that ends where a body starts from matching another split.
  hashes.whole = shortHash(signature + '\0' + body);
  return hashes;
}

} // namespace primec
