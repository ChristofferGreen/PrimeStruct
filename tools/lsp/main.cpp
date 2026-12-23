#include "LspServer.h"

#include <iostream>

int main() {
  primec::lsp::LspServer server;
  return server.run(std::cin, std::cout);
}
