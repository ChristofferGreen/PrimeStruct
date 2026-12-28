#include "LspJson.h"
#include "LspServer.h"
#include "LspTransport.h"
#include "LspWorkspace.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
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

std::string makeReferencesRequest(
    int id, const std::string &uri, int line, int character, bool includeDeclaration) {
  JsonValue::Object doc;
  doc["uri"] = uri;
  JsonValue::Object pos;
  pos["line"] = line;
  pos["character"] = character;
  JsonValue::Object context;
  context["includeDeclaration"] = includeDeclaration;
  JsonValue::Object params;
  params["textDocument"] = JsonValue(std::move(doc));
  params["position"] = JsonValue(std::move(pos));
  params["context"] = JsonValue(std::move(context));
  JsonValue::Object msg;
  msg["jsonrpc"] = "2.0";
  msg["id"] = id;
  msg["method"] = "textDocument/references";
  msg["params"] = JsonValue(std::move(params));
  return serializeJson(JsonValue(std::move(msg)));
}

std::string makeCodeActionRequest(
    int id, const std::string &uri, int startLine, int startChar, int endLine, int endChar) {
  JsonValue::Object doc;
  doc["uri"] = uri;
  JsonValue::Object start;
  start["line"] = startLine;
  start["character"] = startChar;
  JsonValue::Object end;
  end["line"] = endLine;
  end["character"] = endChar;
  JsonValue::Object range;
  range["start"] = JsonValue(std::move(start));
  range["end"] = JsonValue(std::move(end));
  JsonValue::Object params;
  params["textDocument"] = JsonValue(std::move(doc));
  params["range"] = JsonValue(std::move(range));
  params["context"] = JsonValue::object();
  JsonValue::Object msg;
  msg["jsonrpc"] = "2.0";
  msg["id"] = id;
  msg["method"] = "textDocument/codeAction";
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
  CHECK(caps->find("referencesProvider")->asBool());
  CHECK(caps->find("hoverProvider")->asBool());
  CHECK(caps->find("codeActionProvider")->asBool());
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

  SUBCASE("in-memory workspace exposes outline symbols and AST without JSON round-trip") {
    primec::lsp::LspWorkspace ws;
    const primec::lsp::DocumentState *doc = ws.openDocument(uri, source, 1);
    REQUIRE(doc != nullptr);
    CHECK(doc->analysis.succeeded);
    CHECK(doc->analysis.hasProgram);
    CHECK(!doc->analysis.symbols.empty());
    const primec::lsp::OutlineSymbol *def = ws.findDefinitionForPosition(*doc, {16, 11});
    REQUIRE(def != nullptr);
    CHECK(def->path == "/helper");
    CHECK(def->range.start.line == 10);
  }

  SUBCASE("textDocument/references honors includeDeclaration") {
    const std::string refUri = "file:///tmp/primec_lsp_refs_test.prime";
    const std::string refSource = "[return<i32>]\n"
                                  "helper([i32] v) {\n"
                                  "  return(v)\n"
                                  "}\n"
                                  "\n"
                                  "[return<i32>]\n"
                                  "main() {\n"
                                  "  [i32] a{helper(1i32)}\n"
                                  "  return(helper(a))\n"
                                  "}\n";
    int refExit = -1;
    const std::vector<JsonValue> refMsgs = runFramedSession(
        {
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
            makeDidOpen(refUri, refSource, 1),
            makeReferencesRequest(2, refUri, 7, 12, false),
            makeReferencesRequest(3, refUri, 7, 12, true),
            R"({"jsonrpc":"2.0","id":4,"method":"shutdown"})",
            R"({"jsonrpc":"2.0","method":"exit"})",
        },
        refExit);
    CHECK(refExit == 0);

    const JsonValue *refsOnly = findResponseById(refMsgs, 2)->find("result");
    REQUIRE(refsOnly != nullptr);
    REQUIRE(refsOnly->isArray());
    REQUIRE(refsOnly->asArray().size() == 2);
    for (const JsonValue &loc : refsOnly->asArray()) {
      CHECK(loc.stringOr("uri") == refUri);
      const int line = static_cast<int>(loc.find("range")->find("start")->intOr("line"));
      CHECK((line == 7 || line == 8));
    }

    const JsonValue *refsWithDecl = findResponseById(refMsgs, 3)->find("result");
    REQUIRE(refsWithDecl != nullptr);
    REQUIRE(refsWithDecl->isArray());
    CHECK(refsWithDecl->asArray().size() == 3);
    bool foundDeclLine = false;
    for (const JsonValue &loc : refsWithDecl->asArray()) {
      const int line = static_cast<int>(loc.find("range")->find("start")->intOr("line"));
      if (line == 1) {
        foundDeclLine = true;
      }
    }
    CHECK(foundDeclLine);
  }

  SUBCASE("textDocument/codeAction returns raise-lint quick-fixes overlapping range") {
    const std::string actionUri = "file:///tmp/primec_lsp_code_action_test.prime";
    const std::string actionSource = "[return<i32>]\n"
                                     "main() {\n"
                                     "  return(0i32)\n"
                                     "}\n";
    int actionExit = -1;
    const std::vector<JsonValue> actionMsgs = runFramedSession(
        {
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
            makeDidOpen(actionUri, actionSource, 1),
            makeCodeActionRequest(2, actionUri, 2, 0, 2, 16),
            makeCodeActionRequest(3, actionUri, 0, 0, 0, 1),
            R"({"jsonrpc":"2.0","id":4,"method":"shutdown"})",
            R"({"jsonrpc":"2.0","method":"exit"})",
        },
        actionExit);
    CHECK(actionExit == 0);

    const JsonValue *actions = findResponseById(actionMsgs, 2)->find("result");
    REQUIRE(actions != nullptr);
    REQUIRE(actions->isArray());
    REQUIRE(!actions->asArray().empty());
    bool foundQuickFix = false;
    for (const JsonValue &action : actions->asArray()) {
      CHECK(action.stringOr("kind") == "quickfix");
      const JsonValue *edit = action.find("edit");
      REQUIRE(edit != nullptr);
      const JsonValue *changes = edit->find("changes");
      REQUIRE(changes != nullptr);
      const JsonValue *docEdits = changes->find(actionUri);
      REQUIRE(docEdits != nullptr);
      REQUIRE(docEdits->isArray());
      REQUIRE(!docEdits->asArray().empty());
      const std::string newText = docEdits->asArray()[0].stringOr("newText");
      if (newText == "0") {
        foundQuickFix = true;
      }
    }
    CHECK(foundQuickFix);

    const JsonValue *emptyActions = findResponseById(actionMsgs, 3)->find("result");
    REQUIRE(emptyActions != nullptr);
    REQUIRE(emptyActions->isArray());
    CHECK(emptyActions->asArray().empty());
  }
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

TEST_CASE("LSP retains last-known-good symbols during broken mid-edit changes") {
  const std::string uri = "file:///tmp/primec_lsp_retain_test.prime";
  const std::string validSource = "[return<i32>]\n"
                                  "helper([i32] v) {\n"
                                  "  return(v)\n"
                                  "}\n"
                                  "\n"
                                  "[return<i32>]\n"
                                  "main() {\n"
                                  "  return(helper(42i32))\n"
                                  "}\n";
  const std::string brokenSource = "[return<i32>]\n"
                                   "helper([i32] v) {\n"
                                   "  return(v)\n"
                                   "}\n"
                                   "\n"
                                   "[return<i32>]\n"
                                   "main() {\n"
                                   "  return(helper(42i32\n";
  const std::string updatedSource = "[return<i32>]\n"
                                    "helper([i32] v) {\n"
                                    "  return(v)\n"
                                    "}\n"
                                    "\n"
                                    "[return<i32>]\n"
                                    "fresh_helper() {\n"
                                    "  return(7i32)\n"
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
          makeDidOpen(uri, validSource, 1),
          makeDidChange(uri, brokenSource, 2),
          makeDocRequest(2, "textDocument/documentSymbol", uri),
          makePosRequest(3, "textDocument/definition", uri, 7, 11),
          makePosRequest(4, "textDocument/hover", uri, 7, 11),
          makeDidChange(uri, updatedSource, 3),
          makeDocRequest(5, "textDocument/documentSymbol", uri),
          R"({"jsonrpc":"2.0","id":6,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const auto diags = findNotifications(messages, "textDocument/publishDiagnostics");
  REQUIRE(diags.size() >= 3);
  CHECK(diags[0]->find("params")->find("diagnostics")->asArray().empty());
  CHECK(!diags[1]->find("params")->find("diagnostics")->asArray().empty());
  CHECK(diags[2]->find("params")->find("diagnostics")->asArray().empty());

  const JsonValue *retainedSyms = findResponseById(messages, 2)->find("result");
  REQUIRE(retainedSyms != nullptr);
  REQUIRE(retainedSyms->isArray());
  CHECK(!retainedSyms->asArray().empty());

  const JsonValue *defLoc = findResponseById(messages, 3)->find("result");
  REQUIRE(defLoc != nullptr);
  REQUIRE(defLoc->isObject());
  CHECK(defLoc->find("range")->find("start")->intOr("line") == 1);

  const JsonValue *hoverRes = findResponseById(messages, 4)->find("result");
  REQUIRE(hoverRes != nullptr);
  REQUIRE(hoverRes->isObject());
  CHECK(hoverRes->find("contents")->stringOr("value").find("/helper") != std::string::npos);

  const JsonValue *updatedSyms = findResponseById(messages, 5)->find("result");
  REQUIRE(updatedSyms != nullptr);
  REQUIRE(updatedSyms->isArray());
  bool foundFresh = false;
  for (const JsonValue &sym : updatedSyms->asArray()) {
    if (sym.stringOr("name") == "fresh_helper") {
      foundFresh = true;
    }
  }
  CHECK(foundFresh);
}

TEST_CASE("LSP isolates imported-file errors to the active buffer import range") {
  const std::filesystem::path dir = primec::testing::testScratchDir("lsp_import_diag");
  const std::filesystem::path brokenDep = dir / "broken_dep.prime";
  const std::filesystem::path mainFile = dir / "main.prime";

  {
    std::ofstream out(brokenDep);
    REQUIRE(out.good());
    for (int i = 0; i < 40; ++i) {
      out << "// filler line\n";
    }
    out << "[return<i32>]\n"
        << "broken_fn() {\n"
        << "  return(no_such_ident())\n"
        << "}\n";
  }

  const std::string mainUri = primec::lsp::pathToFileUri(mainFile.string());
  const std::string mainSource = "import /broken_dep\n"
                                 "\n"
                                 "[return<i32>]\n"
                                 "main() {\n"
                                 "  return(broken_fn())\n"
                                 "}\n";

  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          makeDidOpen(mainUri, mainSource, 1),
          R"({"jsonrpc":"2.0","id":2,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const auto diags = findNotifications(messages, "textDocument/publishDiagnostics");
  REQUIRE(!diags.empty());
  const JsonValue *params = diags[0]->find("params");
  REQUIRE(params != nullptr);
  CHECK(params->stringOr("uri") == mainUri);
  const JsonValue *list = params->find("diagnostics");
  REQUIRE(list != nullptr);
  REQUIRE(!list->asArray().empty());

  const JsonValue &diag = list->asArray()[0];
  const int diagLine = static_cast<int>(diag.find("range")->find("start")->intOr("line"));
  CHECK(diagLine < 6);
  const std::string msg = diag.stringOr("message");
  CHECK(msg.find("broken_dep") != std::string::npos);
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

TEST_CASE("LSP does not fall back to enclosing function on non-symbol positions") {
  const std::string uri = "file:///tmp/primec_lsp_no_fallback_test.prime";
  const std::string source = "[return<i32>]\n"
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
          makePosRequest(2, "textDocument/hover", uri, 7, 0),       // leading whitespace
          makePosRequest(3, "textDocument/hover", uri, 7, 4),       // keyword `return`
          makePosRequest(4, "textDocument/definition", uri, 7, 17), // integer literal `42i32`
          makePosRequest(5, "textDocument/hover", uri, 7, 11),      // callee `helper`
          makePosRequest(6, "textDocument/definition", uri, 6, 1),  // own name `main`
          R"({"jsonrpc":"2.0","id":7,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  CHECK(findResponseById(messages, 2)->find("result")->isNull());
  CHECK(findResponseById(messages, 3)->find("result")->isNull());
  CHECK(findResponseById(messages, 4)->find("result")->isNull());

  const JsonValue *calleeHover = findResponseById(messages, 5)->find("result");
  REQUIRE(calleeHover != nullptr);
  REQUIRE(calleeHover->isObject());
  CHECK(calleeHover->find("contents")->stringOr("value").find("/helper") != std::string::npos);

  const JsonValue *mainDef = findResponseById(messages, 6)->find("result");
  REQUIRE(mainDef != nullptr);
  REQUIRE(mainDef->isObject());
  CHECK(mainDef->find("range")->find("start")->intOr("line") == 6);
}

TEST_CASE("LSP handles UTF-16 column positions and CRLF fullDocumentRange") {
  using primec::lsp::LspRange;
  using primec::lsp::LspWorkspace;

  // "你好" = 2 BMP chars (6 UTF-8 bytes, 2 UTF-16 units)
  // "🚀" = 1 astral char (4 UTF-8 bytes, 2 UTF-16 units)
  const std::string line = "// 你好 🚀 helper()";
  // UTF-16 offset of 'h': "// "(3) + "你好"(2) + " "(1) + "🚀"(2) + " "(1) = 9
  CHECK(LspWorkspace::tokenAtPosition(line, {0, 9}) == "helper");
  CHECK(LspWorkspace::tokenAtPosition(line, {0, 14}) == "helper");
  CHECK(LspWorkspace::tokenAtPosition(line, {0, 15}) == "helper");
  CHECK(LspWorkspace::tokenAtPosition(line, {0, 40}).empty());

  const LspRange crlfRange = LspWorkspace::fullDocumentRange("abc\r\n🚀\r");
  CHECK(crlfRange.start.line == 0);
  CHECK(crlfRange.start.character == 0);
  CHECK(crlfRange.end.line == 1);
  CHECK(crlfRange.end.character == 2);

  const LspRange crlfTrailingNl = LspWorkspace::fullDocumentRange("abc\r\ndef\r\n");
  CHECK(crlfTrailingNl.end.line == 2);
  CHECK(crlfTrailingNl.end.character == 0);

  // End-to-end diagnostic column conversion with UTF-8 multi-byte characters before error.
  const std::string uri = "file:///tmp/primec_lsp_utf16_diag_test.prime";
  const std::string source = "[return<i32>]\n"
                             "main() {\n"
                             "  // 你好 🚀\n"
                             "  return(missing_sym())\n"
                             "}\n";
  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          makeDidOpen(uri, source, 1),
          R"({"jsonrpc":"2.0","id":2,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);
  CHECK(exitCode == 0);
  const auto diags = findNotifications(messages, "textDocument/publishDiagnostics");
  REQUIRE(!diags.empty());
  CHECK(!diags[0]->find("params")->find("diagnostics")->asArray().empty());
}

TEST_CASE("LSP rejects oversized Content-Length and post-shutdown requests") {
  std::istringstream hugeIn("Content-Length: 999999999999\r\n\r\n{}");
  std::string payload;
  std::string error;
  bool eof = false;
  CHECK_FALSE(readLspMessage(hugeIn, payload, error, eof));
  CHECK_FALSE(eof);
  CHECK(error.find("maximum") != std::string::npos);

  int exitCode = -1;
  const std::vector<JsonValue> messages = runFramedSession(
      {
          R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})",
          R"({"jsonrpc":"2.0","id":2,"method":"shutdown"})",
          R"({"jsonrpc":"2.0","id":3,"method":"textDocument/documentSymbol","params":{"textDocument":{"uri":"file:///tmp/a.prime"}}})",
          R"({"jsonrpc":"2.0","id":4,"method":"unknownAfterShutdown"})",
          R"({"jsonrpc":"2.0","method":"exit"})",
      },
      exitCode);

  CHECK(exitCode == 0);
  const JsonValue *postShutdownSym = findResponseById(messages, 3);
  REQUIRE(postShutdownSym != nullptr);
  REQUIRE(postShutdownSym->find("error") != nullptr);
  CHECK(postShutdownSym->find("error")->intOr("code") == -32600);

  const JsonValue *postShutdownUnknown = findResponseById(messages, 4);
  REQUIRE(postShutdownUnknown != nullptr);
  REQUIRE(postShutdownUnknown->find("error") != nullptr);
  CHECK(postShutdownUnknown->find("error")->intOr("code") == -32600);
}

TEST_SUITE_END();
