#pragma once

#include "LspJson.h"
#include "LspWorkspace.h"

#include <istream>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace primec::lsp {

class LspServer {
public:
  int run(std::istream &in, std::ostream &out);
  void handleMessage(std::string_view rawJson, std::vector<std::string> &outgoing);

  bool shutdownRequested() const {
    return shutdownRequestedFlag;
  }
  bool exitRequested() const {
    return exitRequestedFlag;
  }

private:
  void dispatchRequest(const JsonValue &msg, std::vector<std::string> &outgoing);
  void handleInitialize(const JsonValue &id, std::vector<std::string> &outgoing);
  void handleShutdown(const JsonValue &id, std::vector<std::string> &outgoing);
  void handleDidOpen(const JsonValue &params, std::vector<std::string> &outgoing);
  void handleDidChange(const JsonValue &params, std::vector<std::string> &outgoing);
  void handleDidClose(const JsonValue &params, std::vector<std::string> &outgoing);
  void handleDocumentSymbol(const JsonValue &id,
                            const JsonValue &params,
                            std::vector<std::string> &outgoing);
  void handleDefinition(const JsonValue &id,
                        const JsonValue &params,
                        std::vector<std::string> &outgoing);
  void handleReferences(const JsonValue &id,
                        const JsonValue &params,
                        std::vector<std::string> &outgoing);
  void
  handleHover(const JsonValue &id, const JsonValue &params, std::vector<std::string> &outgoing);
  void handleCodeAction(const JsonValue &id,
                        const JsonValue &params,
                        std::vector<std::string> &outgoing);
  void handleFormatting(const JsonValue &id,
                        const JsonValue &params,
                        std::vector<std::string> &outgoing);

  void publishDiagnostics(const std::string &uri,
                          const std::vector<LspDiagnostic> &diagnostics,
                          std::vector<std::string> &outgoing);

  LspWorkspace workspace;
  bool shutdownRequestedFlag = false;
  bool exitRequestedFlag = false;
};

} // namespace primec::lsp
