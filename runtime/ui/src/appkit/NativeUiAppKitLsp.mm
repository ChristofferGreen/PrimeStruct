// AppKit C ABI bridge for the pure C++ stdio JSON-RPC LSP client (primec/ui/LspClient.h).

#include "NativeUiAppKitState.h"

#include "primec/ui/LspClient.h"

#import <dispatch/dispatch.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace primec::ui;
using namespace primec::ui::appkit::detail;

namespace {

std::unordered_map<uint64_t, std::unique_ptr<LspClient>> &lspClients() {
  static std::unordered_map<uint64_t, std::unique_ptr<LspClient>> clients;
  return clients;
}

LspClient *findLsp(uint64_t handle) {
  if (!usable() || handle == 0) {
    return nullptr;
  }
  const auto it = lspClients().find(handle);
  return it != lspClients().end() ? it->second.get() : nullptr;
}

std::vector<std::pair<std::string, std::string>> parseEnvOverrides(const char *environmentUs) {
  std::vector<std::pair<std::string, std::string>> overrides;
  for (const std::string &entry : splitUs(environmentUs)) {
    const size_t eq = entry.find('=');
    if (eq != std::string::npos && eq > 0) {
      overrides.emplace_back(entry.substr(0, eq), entry.substr(eq + 1));
    }
  }
  return overrides;
}

void postLspEvent(uint64_t lspHandle, int32_t kind, int32_t command, std::string payload) {
  dispatch_async(dispatch_get_main_queue(), ^{
    State &s = state();
    if (!usable() || s.quitting.load(std::memory_order_relaxed)) {
      return;
    }
    if (lspClients().count(lspHandle) == 0) {
      return;
    }
    enqueue(kind, 0, lspHandle, command, std::move(payload));
    wakeEventLoop();
  });
}

} // namespace

namespace primec::ui::appkit::detail {

void shutdownAllLspClients() {
  auto &clients = lspClients();
  for (auto &entry : clients) {
    if (entry.second) {
      entry.second->stop();
    }
  }
  clients.clear();
}

} // namespace primec::ui::appkit::detail

extern "C" {

uint64_t ps_ui_lsp_start(const char *serverProgram,
                         const char *argumentsUs,
                         const char *rootPath,
                         const char *environmentUs) {
  requireOwnerThread("ps_ui_lsp_start");
  if (!usable() || state().quitting.load(std::memory_order_acquire)) {
    return 0;
  }
  const std::string program = (serverProgram != nullptr && *serverProgram != '\0')
                                  ? std::string(serverProgram)
                                  : std::string("/usr/bin/clangd");
  const std::vector<std::string> args = splitUs(argumentsUs);
  const std::string root = rootPath != nullptr ? std::string(rootPath) : std::string();
  const auto env = parseEnvOverrides(environmentUs);

  const uint64_t handle = state().nextHandle++;
  auto client = std::make_unique<LspClient>();
  LspCallbacks callbacks;
  callbacks.onDiagnostics = [handle](const std::string &filePath,
                                     const std::vector<LspDiagnostic> &diags) {
    postLspEvent(handle,
                 PS_UI_EVENT_LSP_DIAGNOSTICS,
                 0,
                 formatDiagnosticsEventPayload(filePath, diags));
  };
  callbacks.onDefinition = [handle](int32_t requestId, const std::vector<LspLocation> &locs) {
    postLspEvent(handle, PS_UI_EVENT_LSP_DEFINITION, requestId, formatLocationsEventPayload(locs));
  };
  callbacks.onHover = [handle](int32_t requestId, const std::string &hoverText) {
    postLspEvent(handle, PS_UI_EVENT_LSP_HOVER, requestId, hoverText);
  };

  if (!client->start(program, args, root, env, std::move(callbacks))) {
    return 0;
  }
  lspClients()[handle] = std::move(client);
  return handle;
}

bool ps_ui_lsp_stop(uint64_t lsp) {
  requireOwnerThread("ps_ui_lsp_stop");
  if (!usable() || lsp == 0) {
    return false;
  }
  auto &clients = lspClients();
  const auto it = clients.find(lsp);
  if (it == clients.end()) {
    return false;
  }
  if (it->second) {
    it->second->stop();
  }
  clients.erase(it);
  return true;
}

bool ps_ui_lsp_is_running(uint64_t lsp) {
  requireOwnerThread("ps_ui_lsp_is_running");
  LspClient *client = findLsp(lsp);
  return client != nullptr && client->isRunning();
}

bool ps_ui_lsp_did_open(uint64_t lsp, const char *filePath, const char *languageId, const char *text) {
  requireOwnerThread("ps_ui_lsp_did_open");
  LspClient *client = findLsp(lsp);
  if (client == nullptr || filePath == nullptr || *filePath == '\0') {
    return false;
  }
  return client->didOpen(filePath,
                         languageId != nullptr ? languageId : "cpp",
                         text != nullptr ? text : "");
}

bool ps_ui_lsp_did_change(uint64_t lsp, const char *filePath, const char *text) {
  requireOwnerThread("ps_ui_lsp_did_change");
  LspClient *client = findLsp(lsp);
  if (client == nullptr || filePath == nullptr || *filePath == '\0') {
    return false;
  }
  return client->didChange(filePath, text != nullptr ? text : "");
}

bool ps_ui_lsp_did_save(uint64_t lsp, const char *filePath) {
  requireOwnerThread("ps_ui_lsp_did_save");
  LspClient *client = findLsp(lsp);
  if (client == nullptr || filePath == nullptr || *filePath == '\0') {
    return false;
  }
  return client->didSave(filePath);
}

bool ps_ui_lsp_did_close(uint64_t lsp, const char *filePath) {
  requireOwnerThread("ps_ui_lsp_did_close");
  LspClient *client = findLsp(lsp);
  if (client == nullptr || filePath == nullptr || *filePath == '\0') {
    return false;
  }
  return client->didClose(filePath);
}

int32_t ps_ui_lsp_request_definition(uint64_t lsp, const char *filePath, int32_t line, int32_t column) {
  requireOwnerThread("ps_ui_lsp_request_definition");
  LspClient *client = findLsp(lsp);
  if (client == nullptr || filePath == nullptr || *filePath == '\0') {
    return 0;
  }
  return client->requestDefinition(filePath, line, column);
}

int32_t ps_ui_lsp_request_hover(uint64_t lsp, const char *filePath, int32_t line, int32_t column) {
  requireOwnerThread("ps_ui_lsp_request_hover");
  LspClient *client = findLsp(lsp);
  if (client == nullptr || filePath == nullptr || *filePath == '\0') {
    return 0;
  }
  return client->requestHover(filePath, line, column);
}

} // extern "C"
