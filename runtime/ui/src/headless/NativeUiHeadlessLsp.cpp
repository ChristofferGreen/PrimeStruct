// Headless backend implementation of TextView cursor column / goto position / diagnostics and
// clangd LSP client state + simulation helpers.

#include "NativeUiHeadlessState.h"

#include "primec/ui/LspClient.h"
#include "primec/ui/TextPosition.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::ui::headless {
void recordScenario(const std::string &entry);
std::string encodeScenarioText(const std::string &text);
} // namespace primec::ui::headless

using namespace primec::ui;
using namespace primec::ui::headless;
using namespace primec::ui::headless::detail;

namespace {

struct HeadlessLspSession {
  bool running = false;
  std::string serverProgram;
  std::string argumentsUs;
  std::string rootPath;
  std::string environmentUs;
  int32_t nextRequestId = 1;
  std::unordered_map<std::string, int32_t> docVersions;
};

struct HeadlessLspStore {
  std::map<uint64_t, HeadlessLspSession> sessions;
  std::unordered_map<uint64_t, std::vector<LspDiagnostic>> diagnostics;
};

HeadlessLspStore &lspStore() {
  static HeadlessLspStore store;
  return store;
}

HeadlessLspSession *findRunningLsp(uint64_t handle) {
  if (!usable() || handle == 0) {
    return nullptr;
  }
  auto it = lspStore().sessions.find(handle);
  if (it == lspStore().sessions.end() || !it->second.running) {
    return nullptr;
  }
  return &it->second;
}

} // namespace

namespace primec::ui::headless::detail {

void resetLspState() {
  lspStore() = HeadlessLspStore{};
}

void shutdownAllLspClients() {
  for (auto &entry : lspStore().sessions) {
    entry.second.running = false;
  }
}

void eraseTextViewDiagnostics(uint64_t view) {
  lspStore().diagnostics.erase(view);
}

bool deliverLspAction(const Action &action) {
  auto it = lspStore().sessions.find(action.handle);
  if (it == lspStore().sessions.end()) {
    return false;
  }
  if (action.kind == Action::Kind::LspDiagnostics) {
    setEvent(PS_UI_EVENT_LSP_DIAGNOSTICS, 0, action.handle, 0, action.text);
    return true;
  }
  if (action.kind == Action::Kind::LspDefinition) {
    setEvent(PS_UI_EVENT_LSP_DEFINITION, 0, action.handle, action.command, action.text);
    return true;
  }
  if (action.kind == Action::Kind::LspHover) {
    setEvent(PS_UI_EVENT_LSP_HOVER, 0, action.handle, action.command, action.text);
    return true;
  }
  return false;
}

} // namespace primec::ui::headless::detail

namespace primec::ui::headless {

void pushLspDiagnostics(uint64_t lsp, const std::string &filePath, const std::string &diagnosticsUs) {
  std::string payload = sanitizeLspField(filePath);
  if (!diagnosticsUs.empty()) {
    payload.push_back('\x1F');
    payload += diagnosticsUs;
  }
  recordScenario("lspdiag:" + std::to_string(lsp) + ":" + encodeScenarioText(payload));
  Action a;
  a.kind = Action::Kind::LspDiagnostics;
  a.handle = lsp;
  a.text = std::move(payload);
  enqueueAction(std::move(a));
}

void pushLspDefinition(uint64_t lsp, int32_t requestId, const std::string &locationsUs) {
  recordScenario("lspdef:" + std::to_string(lsp) + ":" + std::to_string(requestId) + ":" +
                 encodeScenarioText(locationsUs));
  Action a;
  a.kind = Action::Kind::LspDefinition;
  a.handle = lsp;
  a.command = requestId;
  a.text = locationsUs;
  enqueueAction(std::move(a));
}

void pushLspHover(uint64_t lsp, int32_t requestId, const std::string &hoverText) {
  recordScenario("lsphover:" + std::to_string(lsp) + ":" + std::to_string(requestId) + ":" +
                 encodeScenarioText(hoverText));
  Action a;
  a.kind = Action::Kind::LspHover;
  a.handle = lsp;
  a.command = requestId;
  a.text = hoverText;
  enqueueAction(std::move(a));
}

int32_t textViewCursorColumn(uint64_t view) {
  const TextView *v = state().initialized ? textView(view) : nullptr;
  if (v == nullptr) {
    return 0;
  }
  const size_t selStart = std::min(std::min(v->selectionStart, v->selectionEnd), v->text.size());
  const size_t prevNl = v->text.rfind('\n', selStart > 0 ? selStart - 1 : 0);
  const size_t lineStart = (selStart > 0 && prevNl != std::string::npos) ? (prevNl + 1) : 0;
  return static_cast<int32_t>(selStart - lineStart) + 1;
}

int32_t textViewDiagnosticCount(uint64_t view) {
  const auto it = lspStore().diagnostics.find(view);
  return it != lspStore().diagnostics.end() ? static_cast<int32_t>(it->second.size()) : 0;
}

std::string textViewDiagnosticsUs(uint64_t view) {
  const auto it = lspStore().diagnostics.find(view);
  return it != lspStore().diagnostics.end() ? formatDiagnosticsUs(it->second) : std::string();
}

int32_t lspDocumentVersion(uint64_t lsp, const std::string &filePath) {
  const auto it = lspStore().sessions.find(lsp);
  if (it == lspStore().sessions.end()) {
    return 0;
  }
  const auto doc = it->second.docVersions.find(lspNormalizePath(filePath));
  return doc != it->second.docVersions.end() ? doc->second : 0;
}

} // namespace primec::ui::headless

extern "C" {

int32_t ps_ui_text_view_cursor_column(uint64_t view) {
  const std::string call = "ps_ui_text_view_cursor_column(" + std::to_string(view) + ")";
  const TextView *v = usable() ? textView(view) : nullptr;
  int32_t col = 0;
  if (v != nullptr) {
    const size_t selStart = std::min(std::min(v->selectionStart, v->selectionEnd), v->text.size());
    const size_t prevNl = selStart > 0 ? v->text.rfind('\n', selStart - 1) : std::string::npos;
    const size_t lineStart = prevNl != std::string::npos ? (prevNl + 1) : 0;
    col = static_cast<int32_t>(selStart - lineStart) + 1;
  }
  return logged(call, col, std::to_string(col));
}

bool ps_ui_text_view_goto_position(uint64_t view, int32_t line, int32_t column) {
  const std::string call = "ps_ui_text_view_goto_position(" + std::to_string(view) + ", " +
                           std::to_string(line) + ", " + std::to_string(column) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  size_t offset = 0;
  if (v == nullptr || !primec::ui::textPositionOffset(v->text, line, column, offset)) {
    return loggedFlag(call, false);
  }
  v->selectionStart = v->selectionEnd = offset;
  return loggedFlag(call, true);
}

bool ps_ui_text_view_set_diagnostics(uint64_t view, const char *diagnosticsUs) {
  const std::string call =
      "ps_ui_text_view_set_diagnostics(" + std::to_string(view) + ", " + quote(diagnosticsUs) + ")";
  if (!usable() || textView(view) == nullptr) {
    return loggedFlag(call, false);
  }
  auto parsed = parseDiagnosticsUs(diagnosticsUs);
  if (parsed.empty()) {
    lspStore().diagnostics.erase(view);
  } else {
    lspStore().diagnostics[view] = std::move(parsed);
  }
  return loggedFlag(call, true);
}

uint64_t ps_ui_lsp_start(const char *serverProgram,
                         const char *argumentsUs,
                         const char *rootPath,
                         const char *environmentUs) {
  const std::string call = "ps_ui_lsp_start(" + quote(serverProgram) + ", " + quote(argumentsUs) +
                           ", " + quote(rootPath) + ", " + quote(environmentUs) + ")";
  State &s = state();
  if (!usable() || s.quitting) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = s.nextHandle++;
  HeadlessLspSession session;
  session.running = true;
  session.serverProgram = (serverProgram != nullptr && *serverProgram != '\0')
                              ? std::string(serverProgram)
                              : std::string("/usr/bin/clangd");
  session.argumentsUs = argumentsUs != nullptr ? argumentsUs : "";
  session.rootPath = rootPath != nullptr ? rootPath : "";
  session.environmentUs = environmentUs != nullptr ? environmentUs : "";
  lspStore().sessions[handle] = std::move(session);
  return loggedHandle(call, handle);
}

bool ps_ui_lsp_stop(uint64_t lsp) {
  const std::string call = "ps_ui_lsp_stop(" + std::to_string(lsp) + ")";
  if (!usable() || lsp == 0) {
    return loggedFlag(call, false);
  }
  auto it = lspStore().sessions.find(lsp);
  if (it == lspStore().sessions.end()) {
    return loggedFlag(call, false);
  }
  it->second.running = false;
  it->second.docVersions.clear();
  return loggedFlag(call, true);
}

bool ps_ui_lsp_is_running(uint64_t lsp) {
  const std::string call = "ps_ui_lsp_is_running(" + std::to_string(lsp) + ")";
  return loggedFlag(call, findRunningLsp(lsp) != nullptr);
}

bool ps_ui_lsp_did_open(uint64_t lsp, const char *filePath, const char *languageId, const char *text) {
  const std::string call = "ps_ui_lsp_did_open(" + std::to_string(lsp) + ", " + quote(filePath) +
                           ", " + quote(languageId) + ", " + quote(text) + ")";
  HeadlessLspSession *session = findRunningLsp(lsp);
  if (session == nullptr || filePath == nullptr || *filePath == '\0') {
    return loggedFlag(call, false);
  }
  session->docVersions[lspNormalizePath(filePath)] = 1;
  return loggedFlag(call, true);
}

bool ps_ui_lsp_did_change(uint64_t lsp, const char *filePath, const char *text) {
  const std::string call = "ps_ui_lsp_did_change(" + std::to_string(lsp) + ", " + quote(filePath) +
                           ", " + quote(text) + ")";
  HeadlessLspSession *session = findRunningLsp(lsp);
  if (session == nullptr || filePath == nullptr || *filePath == '\0') {
    return loggedFlag(call, false);
  }
  session->docVersions[lspNormalizePath(filePath)] += 1;
  return loggedFlag(call, true);
}

bool ps_ui_lsp_did_save(uint64_t lsp, const char *filePath) {
  const std::string call = "ps_ui_lsp_did_save(" + std::to_string(lsp) + ", " + quote(filePath) + ")";
  HeadlessLspSession *session = findRunningLsp(lsp);
  if (session == nullptr || filePath == nullptr || *filePath == '\0') {
    return loggedFlag(call, false);
  }
  return loggedFlag(call, true);
}

bool ps_ui_lsp_did_close(uint64_t lsp, const char *filePath) {
  const std::string call = "ps_ui_lsp_did_close(" + std::to_string(lsp) + ", " + quote(filePath) + ")";
  HeadlessLspSession *session = findRunningLsp(lsp);
  if (session == nullptr || filePath == nullptr || *filePath == '\0') {
    return loggedFlag(call, false);
  }
  session->docVersions.erase(lspNormalizePath(filePath));
  return loggedFlag(call, true);
}

int32_t ps_ui_lsp_request_definition(uint64_t lsp, const char *filePath, int32_t line, int32_t column) {
  const std::string call = "ps_ui_lsp_request_definition(" + std::to_string(lsp) + ", " +
                           quote(filePath) + ", " + std::to_string(line) + ", " +
                           std::to_string(column) + ")";
  HeadlessLspSession *session = findRunningLsp(lsp);
  if (session == nullptr || filePath == nullptr || *filePath == '\0' || line < 1 || column < 1) {
    return logged(call, 0, "0");
  }
  const int32_t reqId = session->nextRequestId++;
  return logged(call, reqId, std::to_string(reqId));
}

int32_t ps_ui_lsp_request_hover(uint64_t lsp, const char *filePath, int32_t line, int32_t column) {
  const std::string call = "ps_ui_lsp_request_hover(" + std::to_string(lsp) + ", " +
                           quote(filePath) + ", " + std::to_string(line) + ", " +
                           std::to_string(column) + ")";
  HeadlessLspSession *session = findRunningLsp(lsp);
  if (session == nullptr || filePath == nullptr || *filePath == '\0' || line < 1 || column < 1) {
    return logged(call, 0, "0");
  }
  const int32_t reqId = session->nextRequestId++;
  return logged(call, reqId, std::to_string(reqId));
}

} // extern "C"
