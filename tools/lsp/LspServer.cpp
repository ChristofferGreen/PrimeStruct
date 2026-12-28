#include "LspServer.h"

#include "LspTransport.h"
#include "primec/pipeline/SourceFormatter.h"

#include <sstream>

namespace primec::lsp {
namespace {

constexpr int JsonRpcParseError = -32700;
constexpr int JsonRpcInvalidRequest = -32600;
constexpr int JsonRpcMethodNotFound = -32601;
constexpr int JsonRpcInternalError = -32603;

JsonValue makePositionJson(const LspPosition &pos) {
  JsonValue::Object obj;
  obj["line"] = pos.line;
  obj["character"] = pos.character;
  return JsonValue(std::move(obj));
}

JsonValue makeRangeJson(const LspRange &range) {
  JsonValue::Object obj;
  obj["start"] = makePositionJson(range.start);
  obj["end"] = makePositionJson(range.end);
  return JsonValue(std::move(obj));
}

std::string makeResponse(const JsonValue &id, JsonValue result) {
  JsonValue::Object obj;
  obj["jsonrpc"] = "2.0";
  obj["id"] = id;
  obj["result"] = std::move(result);
  return serializeJson(JsonValue(std::move(obj)));
}

std::string makeErrorResponse(const JsonValue &id, int code, std::string message) {
  JsonValue::Object err;
  err["code"] = code;
  err["message"] = std::move(message);
  JsonValue::Object obj;
  obj["jsonrpc"] = "2.0";
  obj["id"] = id;
  obj["error"] = JsonValue(std::move(err));
  return serializeJson(JsonValue(std::move(obj)));
}

std::string makeNotification(std::string method, JsonValue params) {
  JsonValue::Object obj;
  obj["jsonrpc"] = "2.0";
  obj["method"] = std::move(method);
  obj["params"] = std::move(params);
  return serializeJson(JsonValue(std::move(obj)));
}

// LSP SymbolKind values (subset used by PrimeStruct outlines).
int symbolKindOf(const std::string &outlineKind) {
  if (outlineKind == "namespace") {
    return 3; // Namespace
  }
  if (outlineKind == "method") {
    return 6; // Method
  }
  if (outlineKind == "enum") {
    return 10; // Enum
  }
  if (outlineKind == "type" || outlineKind == "struct" || outlineKind == "pod" ||
      outlineKind == "handle" || outlineKind == "sum") {
    return 23; // Struct
  }
  return 12; // Function
}

std::string joinStrings(const std::vector<std::string> &items, std::string_view sep) {
  std::string out;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) {
      out += sep;
    }
    out += items[i];
  }
  return out;
}

std::string formatSignature(const OutlineSymbol &sym) {
  std::ostringstream oss;
  if (sym.kind == "function" || sym.kind == "method") {
    oss << sym.path << "(" << joinStrings(sym.parameters, ", ") << ")";
    if (!sym.returns.empty()) {
      oss << " -> " << sym.returns;
    }
  } else {
    oss << sym.kind << " " << sym.path;
  }
  return oss.str();
}

std::string formatHoverMarkdown(const OutlineSymbol &sym) {
  std::ostringstream oss;
  oss << "```prime\n" << formatSignature(sym) << "\n```";
  if (sym.hasDeclaredEffects && !sym.declaredEffects.empty()) {
    oss << "\n\n**Effects (declared):** " << joinStrings(sym.declaredEffects, ", ");
  }
  if (!sym.inferredEffects.empty()) {
    oss << "\n\n**Effects (inferred):** " << joinStrings(sym.inferredEffects, ", ");
  }
  if (sym.declaredPure || sym.purity == "pure") {
    oss << "\n\n**Purity:** pure";
  } else if (!sym.purity.empty() && sym.purity != "none") {
    oss << "\n\n**Purity:** " << sym.purity;
  }
  if (!sym.proofStatus.empty() && sym.proofStatus != "none") {
    oss << "\n\n**Proof status:** " << sym.proofStatus;
  } else {
    oss << "\n\n**Proof status:** none";
  }
  if (!sym.vacuityStatus.empty() && sym.vacuityStatus != "none") {
    oss << "\n\n**Vacuity status:** " << sym.vacuityStatus;
  }
  oss << "\n\n**Trust debt:** " << sym.trustDebt;
  if (!sym.summary.empty()) {
    oss << "\n\n" << sym.summary;
  }
  return oss.str();
}

bool extractTextDocumentUri(const JsonValue &params, std::string &uri) {
  const JsonValue *td = params.find("textDocument");
  if (td == nullptr || !td->isObject()) {
    return false;
  }
  uri = td->stringOr("uri");
  return !uri.empty();
}

bool extractPosition(const JsonValue &params, LspPosition &pos) {
  const JsonValue *p = params.find("position");
  if (p == nullptr || !p->isObject()) {
    return false;
  }
  pos.line = static_cast<int>(p->intOr("line", 0));
  pos.character = static_cast<int>(p->intOr("character", 0));
  return true;
}

bool extractRange(const JsonValue &params, LspRange &range) {
  const JsonValue *r = params.find("range");
  if (r == nullptr || !r->isObject()) {
    return false;
  }
  const JsonValue *start = r->find("start");
  const JsonValue *end = r->find("end");
  if (start == nullptr || !start->isObject() || end == nullptr || !end->isObject()) {
    return false;
  }
  range.start.line = static_cast<int>(start->intOr("line", 0));
  range.start.character = static_cast<int>(start->intOr("character", 0));
  range.end.line = static_cast<int>(end->intOr("line", 0));
  range.end.character = static_cast<int>(end->intOr("character", 0));
  return true;
}

} // namespace

int LspServer::run(std::istream &in, std::ostream &out) {
  while (!exitRequestedFlag) {
    std::string payload;
    std::string error;
    bool eof = false;
    if (!readLspMessage(in, payload, error, eof)) {
      if (eof) {
        break;
      }
      writeLspMessage(out, makeErrorResponse(JsonValue(nullptr), JsonRpcParseError, error));
      continue;
    }
    std::vector<std::string> outgoing;
    handleMessage(payload, outgoing);
    for (const std::string &msg : outgoing) {
      writeLspMessage(out, msg);
    }
  }
  return shutdownRequestedFlag ? 0 : 1;
}

void LspServer::handleMessage(std::string_view rawJson, std::vector<std::string> &outgoing) {
  JsonValue msg;
  std::string error;
  if (!parseJson(rawJson, msg, error)) {
    outgoing.push_back(
        makeErrorResponse(JsonValue(nullptr), JsonRpcParseError, "Parse error: " + error));
    return;
  }
  if (!msg.isObject()) {
    outgoing.push_back(
        makeErrorResponse(JsonValue(nullptr), JsonRpcInvalidRequest, "Invalid JSON-RPC message"));
    return;
  }
  dispatchRequest(msg, outgoing);
}

void LspServer::dispatchRequest(const JsonValue &msg, std::vector<std::string> &outgoing) {
  const JsonValue *methodVal = msg.find("method");
  if (methodVal == nullptr || !methodVal->isString()) {
    const JsonValue *idVal = msg.find("id");
    outgoing.push_back(makeErrorResponse(idVal != nullptr ? *idVal : JsonValue(nullptr),
                                         JsonRpcInvalidRequest,
                                         "Missing or invalid method"));
    return;
  }
  const std::string &method = methodVal->asString();
  const JsonValue *idVal = msg.find("id");
  const bool hasId = idVal != nullptr;
  const JsonValue *paramsVal = msg.find("params");
  const JsonValue emptyParams = JsonValue::object();
  const JsonValue &params = paramsVal != nullptr ? *paramsVal : emptyParams;

  if (method == "exit") {
    exitRequestedFlag = true;
    return;
  }
  if (shutdownRequestedFlag) {
    if (hasId) {
      outgoing.push_back(
          makeErrorResponse(*idVal, JsonRpcInvalidRequest, "Server is shutting down"));
    }
    return;
  }

  if (method == "initialize") {
    if (hasId) {
      handleInitialize(*idVal, outgoing);
    }
  } else if (method == "initialized") {
    // No-op notification.
  } else if (method == "shutdown") {
    if (hasId) {
      handleShutdown(*idVal, outgoing);
    } else {
      shutdownRequestedFlag = true;
    }
  } else if (method == "textDocument/didOpen") {
    handleDidOpen(params, outgoing);
  } else if (method == "textDocument/didChange") {
    handleDidChange(params, outgoing);
  } else if (method == "textDocument/didClose") {
    handleDidClose(params, outgoing);
  } else if (method == "textDocument/documentSymbol") {
    if (hasId) {
      handleDocumentSymbol(*idVal, params, outgoing);
    }
  } else if (method == "textDocument/definition") {
    if (hasId) {
      handleDefinition(*idVal, params, outgoing);
    }
  } else if (method == "textDocument/references") {
    if (hasId) {
      handleReferences(*idVal, params, outgoing);
    }
  } else if (method == "textDocument/hover") {
    if (hasId) {
      handleHover(*idVal, params, outgoing);
    }
  } else if (method == "textDocument/codeAction") {
    if (hasId) {
      handleCodeAction(*idVal, params, outgoing);
    }
  } else if (method == "textDocument/formatting") {
    if (hasId) {
      handleFormatting(*idVal, params, outgoing);
    }
  } else if (hasId) {
    outgoing.push_back(
        makeErrorResponse(*idVal, JsonRpcMethodNotFound, "Method not found: " + method));
  }
}

void LspServer::handleInitialize(const JsonValue &id, std::vector<std::string> &outgoing) {
  JsonValue::Object caps;
  caps["textDocumentSync"] = 1; // Full document sync.
  caps["documentSymbolProvider"] = true;
  caps["definitionProvider"] = true;
  caps["referencesProvider"] = true;
  caps["hoverProvider"] = true;
  caps["codeActionProvider"] = true;
  caps["documentFormattingProvider"] = true;

  JsonValue::Object info;
  info["name"] = "primec-lsp";
  info["version"] = "0.1.0";

  JsonValue::Object result;
  result["capabilities"] = JsonValue(std::move(caps));
  result["serverInfo"] = JsonValue(std::move(info));

  outgoing.push_back(makeResponse(id, JsonValue(std::move(result))));
}

void LspServer::handleShutdown(const JsonValue &id, std::vector<std::string> &outgoing) {
  shutdownRequestedFlag = true;
  outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
}

void LspServer::handleDidOpen(const JsonValue &params, std::vector<std::string> &outgoing) {
  const JsonValue *td = params.find("textDocument");
  if (td == nullptr || !td->isObject()) {
    return;
  }
  const std::string uri = td->stringOr("uri");
  if (uri.empty()) {
    return;
  }
  const std::string text = td->stringOr("text");
  const int64_t version = td->intOr("version", 0);
  const DocumentState *doc = workspace.openDocument(uri, text, version);
  if (doc != nullptr) {
    publishDiagnostics(uri, doc->analysis.diagnostics, outgoing);
  }
}

void LspServer::handleDidChange(const JsonValue &params, std::vector<std::string> &outgoing) {
  const JsonValue *td = params.find("textDocument");
  const JsonValue *changes = params.find("contentChanges");
  if (td == nullptr || !td->isObject() || changes == nullptr || !changes->isArray() ||
      changes->asArray().empty()) {
    return;
  }
  const std::string uri = td->stringOr("uri");
  if (uri.empty()) {
    return;
  }
  const int64_t version = td->intOr("version", 0);
  const JsonValue &lastChange = changes->asArray().back();
  if (!lastChange.isObject()) {
    return;
  }
  const std::string text = lastChange.stringOr("text");
  const DocumentState *doc = workspace.updateDocument(uri, text, version);
  if (doc != nullptr) {
    publishDiagnostics(uri, doc->analysis.diagnostics, outgoing);
  }
}

void LspServer::handleDidClose(const JsonValue &params, std::vector<std::string> &outgoing) {
  std::string uri;
  if (!extractTextDocumentUri(params, uri)) {
    return;
  }
  workspace.closeDocument(uri);
  publishDiagnostics(uri, {}, outgoing);
}

void LspServer::handleDocumentSymbol(const JsonValue &id,
                                     const JsonValue &params,
                                     std::vector<std::string> &outgoing) {
  std::string uri;
  if (!extractTextDocumentUri(params, uri)) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  const DocumentState *doc = workspace.findDocument(uri);
  if (doc == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  JsonValue::Array symbols;
  for (const OutlineSymbol &sym : doc->analysis.symbols) {
    if (!sym.hasSource || sym.kind == "namespace" || sym.file != doc->path) {
      continue;
    }
    JsonValue::Object item;
    item["name"] = sym.name;
    item["detail"] = formatSignature(sym);
    item["kind"] = symbolKindOf(sym.kind);
    item["range"] = makeRangeJson(sym.range);
    item["selectionRange"] = makeRangeJson(sym.range);
    symbols.push_back(JsonValue(std::move(item)));
  }
  outgoing.push_back(makeResponse(id, JsonValue(std::move(symbols))));
}

void LspServer::handleDefinition(const JsonValue &id,
                                 const JsonValue &params,
                                 std::vector<std::string> &outgoing) {
  std::string uri;
  LspPosition pos;
  if (!extractTextDocumentUri(params, uri) || !extractPosition(params, pos)) {
    outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
    return;
  }
  const DocumentState *doc = workspace.findDocument(uri);
  if (doc == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
    return;
  }
  const OutlineSymbol *sym = workspace.findDefinitionForPosition(*doc, pos);
  if (sym == nullptr || !sym->hasSource) {
    outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
    return;
  }
  JsonValue::Object loc;
  loc["uri"] = pathToFileUri(sym->file);
  loc["range"] = makeRangeJson(sym->range);
  outgoing.push_back(makeResponse(id, JsonValue(std::move(loc))));
}

void LspServer::handleReferences(const JsonValue &id,
                                 const JsonValue &params,
                                 std::vector<std::string> &outgoing) {
  std::string uri;
  LspPosition pos;
  if (!extractTextDocumentUri(params, uri) || !extractPosition(params, pos)) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  const DocumentState *doc = workspace.findDocument(uri);
  if (doc == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  bool includeDeclaration = true;
  if (const JsonValue *ctx = params.find("context"); ctx != nullptr && ctx->isObject()) {
    if (const JsonValue *incl = ctx->find("includeDeclaration");
        incl != nullptr && incl->isBool()) {
      includeDeclaration = incl->asBool();
    }
  }
  const std::vector<LspLocation> refs =
      workspace.findReferencesForPosition(*doc, pos, includeDeclaration);
  JsonValue::Array arr;
  arr.reserve(refs.size());
  for (const LspLocation &ref : refs) {
    JsonValue::Object loc;
    loc["uri"] = ref.uri;
    loc["range"] = makeRangeJson(ref.range);
    arr.push_back(JsonValue(std::move(loc)));
  }
  outgoing.push_back(makeResponse(id, JsonValue(std::move(arr))));
}

void LspServer::handleHover(const JsonValue &id,
                            const JsonValue &params,
                            std::vector<std::string> &outgoing) {
  std::string uri;
  LspPosition pos;
  if (!extractTextDocumentUri(params, uri) || !extractPosition(params, pos)) {
    outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
    return;
  }
  const DocumentState *doc = workspace.findDocument(uri);
  if (doc == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
    return;
  }
  const OutlineSymbol *sym = workspace.findDefinitionForPosition(*doc, pos);
  if (sym == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue(nullptr)));
    return;
  }
  JsonValue::Object contents;
  contents["kind"] = "markdown";
  contents["value"] = formatHoverMarkdown(*sym);
  JsonValue::Object hover;
  hover["contents"] = JsonValue(std::move(contents));
  if (sym->hasSource && sym->file == doc->path) {
    hover["range"] = makeRangeJson(sym->range);
  }
  outgoing.push_back(makeResponse(id, JsonValue(std::move(hover))));
}

void LspServer::handleCodeAction(const JsonValue &id,
                                 const JsonValue &params,
                                 std::vector<std::string> &outgoing) {
  std::string uri;
  if (!extractTextDocumentUri(params, uri)) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  const DocumentState *doc = workspace.findDocument(uri);
  if (doc == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  LspRange range = LspWorkspace::fullDocumentRange(doc->text);
  (void)extractRange(params, range);
  const std::vector<LspCodeAction> actions = workspace.collectCodeActions(*doc, range);
  JsonValue::Array arr;
  arr.reserve(actions.size());
  for (const LspCodeAction &action : actions) {
    JsonValue::Array edits;
    edits.reserve(action.edits.size());
    for (const LspTextEdit &edit : action.edits) {
      JsonValue::Object editObj;
      editObj["range"] = makeRangeJson(edit.range);
      editObj["newText"] = edit.newText;
      edits.push_back(JsonValue(std::move(editObj)));
    }
    JsonValue::Object changes;
    changes[action.uri] = JsonValue(std::move(edits));
    JsonValue::Object workspaceEdit;
    workspaceEdit["changes"] = JsonValue(std::move(changes));
    JsonValue::Object item;
    item["title"] = action.title;
    item["kind"] = action.kind;
    item["edit"] = JsonValue(std::move(workspaceEdit));
    arr.push_back(JsonValue(std::move(item)));
  }
  outgoing.push_back(makeResponse(id, JsonValue(std::move(arr))));
}

void LspServer::handleFormatting(const JsonValue &id,
                                 const JsonValue &params,
                                 std::vector<std::string> &outgoing) {
  std::string uri;
  if (!extractTextDocumentUri(params, uri)) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  const DocumentState *doc = workspace.findDocument(uri);
  if (doc == nullptr) {
    outgoing.push_back(makeResponse(id, JsonValue::array()));
    return;
  }
  const SourceFormatResult formatted = formatSourceText(doc->text);
  if (!formatted.error.empty()) {
    outgoing.push_back(
        makeErrorResponse(id, JsonRpcInternalError, "Format error: " + formatted.error));
    return;
  }
  JsonValue::Array edits;
  if (formatted.text != doc->text) {
    JsonValue::Object edit;
    edit["range"] = makeRangeJson(LspWorkspace::fullDocumentRange(doc->text));
    edit["newText"] = formatted.text;
    edits.push_back(JsonValue(std::move(edit)));
  }
  outgoing.push_back(makeResponse(id, JsonValue(std::move(edits))));
}

void LspServer::publishDiagnostics(const std::string &uri,
                                   const std::vector<LspDiagnostic> &diagnostics,
                                   std::vector<std::string> &outgoing) {
  JsonValue::Array diagArray;
  diagArray.reserve(diagnostics.size());
  for (const LspDiagnostic &d : diagnostics) {
    JsonValue::Object item;
    item["range"] = makeRangeJson(d.range);
    item["severity"] = d.severity;
    item["source"] = "primec";
    if (!d.code.empty()) {
      item["code"] = d.code;
    }
    item["message"] = d.message;
    diagArray.push_back(JsonValue(std::move(item)));
  }
  JsonValue::Object params;
  params["uri"] = uri;
  params["diagnostics"] = JsonValue(std::move(diagArray));
  outgoing.push_back(
      makeNotification("textDocument/publishDiagnostics", JsonValue(std::move(params))));
}

} // namespace primec::lsp
