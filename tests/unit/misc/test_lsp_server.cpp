#include "LspJson.h"
#include "LspServer.h"
#include "LspTransport.h"

#include "third_party/doctest.h"

#include <sstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.lsp.server");

namespace {

using primec::lsp::frameLspMessage;
using primec::lsp::JsonValue;
using primec::lsp::LspServer;
using primec::lsp::parseJson;
using primec::lsp::readLspMessage;
using primec::lsp::serializeJson;

std::vector<JsonValue> runFramedSession(const std::vector<std::string> &requests, int &exitCode) {
  std::string input;
  for (const std::string &req : requests) {
    input += frameLspMessage(req);
  }
  std::istringstream in(input);
  std::ostringstream out;
  LspServer server;
  exitCode = server.run(in, out);

  const std::string rawOut = out.str();
  std::istringstream outStream(rawOut);
  std::vector<JsonValue> messages;
  while (true) {
    std::string payload;
    std::string error;
    bool eof = false;
    if (!readLspMessage(outStream, payload, error, eof)) {
      REQUIRE(eof);
      break;
    }
    JsonValue parsed;
    std::string parseError;
    REQUIRE_MESSAGE(parseJson(payload, parsed, parseError), parseError);
    messages.push_back(std::move(parsed));
  }
  return messages;
}

std::string makeDidOpen(const std::string &uri, const std::string &text, int version = 1) {
  JsonValue::Object doc;
  doc["uri"] = uri;
  doc["languageId"] = "primestruct";
  doc["version"] = version;
  doc["text"] = text;
  JsonValue::Object params;
  params["textDocument"] = JsonValue(std::move(doc));
  JsonValue::Object msg;
  msg["jsonrpc"] = "2.0";
  msg["method"] = "textDocument/didOpen";
  msg["params"] = JsonValue(std::move(params));
  return serializeJson(JsonValue(std::move(msg)));
}

std::string makeDidChange(const std::string &uri, const std::string &text, int version) {
  JsonValue::Object doc;
  doc["uri"] = uri;
  doc["version"] = version;
  JsonValue::Object change;
  change["text"] = text;
  JsonValue::Array changes;
  changes.push_back(JsonValue(std::move(change)));
  JsonValue::Object params;
  params["textDocument"] = JsonValue(std::move(doc));
  params["contentChanges"] = JsonValue(std::move(changes));
  JsonValue::Object msg;
  msg["jsonrpc"] = "2.0";
  msg["method"] = "textDocument/didChange";
  msg["params"] = JsonValue(std::move(params));
  return serializeJson(JsonValue(std::move(msg)));
}

std::string makeDocRequest(int id, const std::string &method, const std::string &uri) {
  JsonValue::Object doc;
  doc["uri"] = uri;
  JsonValue::Object params;
  params["textDocument"] = JsonValue(std::move(doc));
  JsonValue::Object msg;
  msg["jsonrpc"] = "2.0";
  msg["id"] = id;
  msg["method"] = method;
  msg["params"] = JsonValue(std::move(params));
  return serializeJson(JsonValue(std::move(msg)));
}

std::string
makePosRequest(int id, const std::string &method, const std::string &uri, int line, int character) {
  JsonValue::Object doc;
  doc["uri"] = uri;
  JsonValue::Object pos;
  pos["line"] = line;
  pos["character"] = character;
  JsonValue::Object params;
  params["textDocument"] = JsonValue(std::move(doc));
  params["position"] = JsonValue(std::move(pos));
  JsonValue::Object msg;
  msg["jsonrpc"] = "2.0";
  msg["id"] = id;
  msg["method"] = method;
  msg["params"] = JsonValue(std::move(params));
  return serializeJson(JsonValue(std::move(msg)));
}

const JsonValue *findResponseById(const std::vector<JsonValue> &messages, int id) {
  for (const JsonValue &msg : messages) {
    const JsonValue *idVal = msg.find("id");
    if (idVal != nullptr && idVal->isNumber() && idVal->asInt() == id) {
      return &msg;
    }
  }
  return nullptr;
}

std::vector<const JsonValue *> findNotifications(const std::vector<JsonValue> &messages,
                                                 const std::string &method) {
  std::vector<const JsonValue *> out;
  for (const JsonValue &msg : messages) {
    if (msg.stringOr("method") == method) {
      out.push_back(&msg);
    }
  }
  return out;
}

} // namespace

TEST_CASE("LSP initialize, shutdown, and exit handshake") {
  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"capabilities":{}}})",
          R"({"jsonrpc":"2.0","method":"initialized","params":{}})",
          R"({"jsonrpc":"2.0","id":2,"method":"shutdown","params":null})",
          R"({"jsonrpc":"2.0","method":"exit","params":null})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const JsonValue *init = findResponseById(messages, 1);
  REQUIRE(init != nullptr);
  const JsonValue *result = init->find("result");
  REQUIRE(result != nullptr);
  const JsonValue *caps = result->find("capabilities");
  REQUIRE(caps != nullptr);
  CHECK(caps->intOr("textDocumentSync") == 1);
  CHECK(caps->find("documentSymbolProvider")->asBool());
  CHECK(caps->find("definitionProvider")->asBool());
  CHECK(caps->find("hoverProvider")->asBool());
  CHECK(caps->find("documentFormattingProvider")->asBool());

  const JsonValue *shutdown = findResponseById(messages, 2);
  REQUIRE(shutdown != nullptr);
  REQUIRE(shutdown->find("result") != nullptr);
  CHECK(shutdown->find("result")->isNull());
}

TEST_CASE("LSP exit without shutdown returns nonzero") {
  int exitCode = 0;
  (void)runFramedSession({R"({"jsonrpc":"2.0","method":"exit"})"}, exitCode);
  CHECK(exitCode == 1);
}

TEST_CASE("LSP diagnostics published on errors and cleared after fix") {
  const std::string uri = "file:///tmp/primec_lsp_diag_test.prime";
  const std::string brokenSource = "[return<i32>]\n"
                                   "main() {\n"
                                   "  return(missing_symbol())\n"
                                   "}\n";
  const std::string fixedSource = "[return<i32>]\n"
                                  "main() {\n"
                                  "  return(0i32)\n"
                                  "}\n";

  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          makeDidOpen(uri, brokenSource, 1),
          makeDidChange(uri, fixedSource, 2),
          makeDocRequest(2, "textDocument/didClose", uri),
          R"({"jsonrpc":"2.0","id":3,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const auto diags = findNotifications(messages, "textDocument/publishDiagnostics");
  REQUIRE(diags.size() >= 2);

  const JsonValue *firstParams = diags[0]->find("params");
  REQUIRE(firstParams != nullptr);
  CHECK(firstParams->stringOr("uri") == uri);
  const JsonValue *firstList = firstParams->find("diagnostics");
  REQUIRE(firstList != nullptr);
  CHECK(!firstList->asArray().empty());
  const JsonValue &firstDiag = firstList->asArray()[0];
  CHECK(firstDiag.intOr("severity") == 1);
  CHECK(firstDiag.stringOr("source") == "primec");
  const JsonValue *firstRange = firstDiag.find("range");
  REQUIRE(firstRange != nullptr);
  const JsonValue *firstStart = firstRange->find("start");
  REQUIRE(firstStart != nullptr);
  CHECK(firstStart->intOr("line") >= 0);
  CHECK(firstStart->intOr("character") >= 0);

  const JsonValue *secondParams = diags[1]->find("params");
  REQUIRE(secondParams != nullptr);
  const JsonValue *secondList = secondParams->find("diagnostics");
  REQUIRE(secondList != nullptr);
  CHECK(secondList->asArray().empty());
}

TEST_CASE("LSP documentSymbol, definition, and hover from ProgramOutline") {
  const std::string uri = "file:///tmp/primec_lsp_symbols_test.prime";
  const std::string source = "[struct]\n"
                             "Point() {\n"
                             "  [i32] x{1i32}\n"
                             "  [return<i32>]\n"
                             "  getX() {\n"
                             "    return(this.x)\n"
                             "  }\n"
                             "}\n"
                             "\n"
                             "[return<i32>]\n"
                             "helper([i32] v) {\n"
                             "  return(v)\n"
                             "}\n"
                             "\n"
                             "[return<i32>]\n"
                             "main() {\n"
                             "  return(helper(42i32))\n"
                             "}\n";

  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          makeDidOpen(uri, source, 1),
          makeDocRequest(2, "textDocument/documentSymbol", uri),
          makePosRequest(3, "textDocument/definition", uri, 16, 11),
          makePosRequest(4, "textDocument/hover", uri, 16, 11),
          R"({"jsonrpc":"2.0","id":5,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const auto diags = findNotifications(messages, "textDocument/publishDiagnostics");
  REQUIRE(!diags.empty());
  CHECK(diags[0]->find("params")->find("diagnostics")->asArray().empty());

  // documentSymbol includes Point, getX, helper, main
  const JsonValue *symResp = findResponseById(messages, 2);
  REQUIRE(symResp != nullptr);
  const JsonValue *symArr = symResp->find("result");
  REQUIRE(symArr != nullptr);
  REQUIRE(symArr->isArray());
  bool foundPoint = false;
  bool foundHelper = false;
  bool foundMain = false;
  bool foundGetX = false;
  for (const JsonValue &sym : symArr->asArray()) {
    const std::string name = sym.stringOr("name");
    if (name == "Point") {
      foundPoint = true;
      CHECK(sym.intOr("kind") == 23);
    } else if (name == "helper") {
      foundHelper = true;
      CHECK(sym.intOr("kind") == 12);
    } else if (name == "main") {
      foundMain = true;
    } else if (name == "getX") {
      foundGetX = true;
    }
  }
  CHECK(foundPoint);
  CHECK(foundHelper);
  CHECK(foundMain);
  CHECK(foundGetX);

  // definition of `helper` call on line 16 jumps to line 10 (0-based)
  const JsonValue *defResp = findResponseById(messages, 3);
  REQUIRE(defResp != nullptr);
  const JsonValue *defLoc = defResp->find("result");
  REQUIRE(defLoc != nullptr);
  REQUIRE(defLoc->isObject());
  CHECK(defLoc->stringOr("uri") == uri);
  const JsonValue *defStart = defLoc->find("range")->find("start");
  CHECK(defStart->intOr("line") == 10);

  // hover on `helper` reports signature and proof/trust-debt status
  const JsonValue *hoverResp = findResponseById(messages, 4);
  REQUIRE(hoverResp != nullptr);
  const JsonValue *hoverResult = hoverResp->find("result");
  REQUIRE(hoverResult != nullptr);
  REQUIRE(hoverResult->isObject());
  const std::string markdown = hoverResult->find("contents")->stringOr("value");
  CHECK(markdown.find("/helper") != std::string::npos);
  CHECK(markdown.find("i32") != std::string::npos);
  CHECK(markdown.find("Proof status:") != std::string::npos);
  CHECK(markdown.find("Trust debt:") != std::string::npos);
}

TEST_CASE("LSP formatting preserves comments") {
  const std::string uri = "file:///tmp/primec_lsp_format_test.prime";
  const std::string unformatted = "// leading comment\n"
                                  "[return<i32>]\n"
                                  "main(){\n"
                                  "  return( 1i32+2i32 ) // trailing comment\n"
                                  "}\n";

  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          makeDidOpen(uri, unformatted, 1),
          makeDocRequest(2, "textDocument/formatting", uri),
          R"({"jsonrpc":"2.0","id":3,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const JsonValue *fmtResp = findResponseById(messages, 2);
  REQUIRE(fmtResp != nullptr);
  const JsonValue *edits = fmtResp->find("result");
  REQUIRE(edits != nullptr);
  REQUIRE(edits->isArray());
  REQUIRE(edits->asArray().size() == 1);
  const std::string newText = edits->asArray()[0].stringOr("newText");
  CHECK(newText.find("// leading comment") != std::string::npos);
  CHECK(newText.find("// trailing comment") != std::string::npos);
  CHECK(newText.find("1i32 + 2i32") != std::string::npos);
}

TEST_CASE("LSP recovers cleanly from malformed JSON and unknown methods") {
  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          "{not valid json",
          R"({"jsonrpc":"2.0","id":42,"method":"textDocument/unknownFeature","params":{}})",
          R"({"jsonrpc":"2.0","method":"$/unknownNotification","params":{}})",
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          R"({"jsonrpc":"2.0","id":2,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  REQUIRE(messages.size() >= 4);

  // First message is parse error (-32700)
  const JsonValue *parseErr = messages[0].find("error");
  REQUIRE(parseErr != nullptr);
  CHECK(parseErr->intOr("code") == -32700);

  // Unknown method returns -32601 with matching id
  const JsonValue *methodErrResp = findResponseById(messages, 42);
  REQUIRE(methodErrResp != nullptr);
  REQUIRE(methodErrResp->find("error") != nullptr);
  CHECK(methodErrResp->find("error")->intOr("code") == -32601);

  // Subsequent initialize still succeeds
  CHECK(findResponseById(messages, 1)->find("result") != nullptr);
}

TEST_SUITE_END();
