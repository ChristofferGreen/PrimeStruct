#include "third_party/doctest.h"

#include "primec/ui/LspClient.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

using namespace primec::ui;
namespace fs = std::filesystem;

TEST_SUITE_BEGIN("primestruct.ui.lsp");

TEST_CASE("lsp URI percent-encoding and decoding round-trip") {
  const std::string path = "/tmp/my project/src/foo+bar (1).cpp";
  const std::string uri = lspPathToUri(path);
  CHECK(uri == "file:///tmp/my%20project/src/foo%2Bbar%20%281%29.cpp");
  CHECK(lspUriToPath(uri) == path);
  CHECK(lspUriToPath("file://localhost/tmp/test%20a.h") == "/tmp/test a.h");
}

TEST_CASE("lsp JSON escaping, parsing, and surrogate pairs") {
  CHECK(lspJsonEscape("a\"b\\c\nd\te\r\x01") == "\"a\\\"b\\\\c\\nd\\te\\r\\u0001\"");

  LspJson val;
  std::string err;
  REQUIRE_MESSAGE(parseLspJson(R"({"n":42,"s":"hi\n\u0041\uD83D\uDE00","arr":[true,false,null]})", val, &err),
                  err);
  REQUIRE(val.isObject());
  CHECK(val.find("n")->asInt() == 42);
  CHECK(val.find("s")->asString() == "hi\nA\xF0\x9F\x98\x80");
  REQUIRE(val.find("arr")->isArray());
  CHECK(val.find("arr")->arrayValue.size() == 3);
  CHECK(val.find("arr")->arrayValue[0].boolValue);
  CHECK_FALSE(val.find("arr")->arrayValue[1].boolValue);
  CHECK(val.find("arr")->arrayValue[2].isNull());

  CHECK_FALSE(parseLspJson("{bad", val, &err));
  CHECK_FALSE(parseLspJson("\"\\uD800\"", val, &err));
}

TEST_CASE("lsp Content-Length incremental framing") {
  const std::string m1 = R"({"jsonrpc":"2.0","id":1,"result":{}})";
  const std::string m2 = R"({"jsonrpc":"2.0","method":"initialized","params":{}})";
  const std::string stream = lspFrameMessage(m1) + lspFrameMessage(m2);

  LspMessageFramer framer;
  std::string out;
  // Feed byte-by-byte / tiny slices to verify partial headers and bodies.
  for (size_t i = 0; i < 15; ++i) {
    framer.feed(std::string_view(stream.data() + i, 1));
    CHECK_FALSE(framer.popMessage(out));
  }
  framer.feed(std::string_view(stream.data() + 15, stream.size() - 15));
  REQUIRE(framer.popMessage(out));
  CHECK(out == m1);
  REQUIRE(framer.popMessage(out));
  CHECK(out == m2);
  CHECK_FALSE(framer.popMessage(out));
}

TEST_CASE("lsp UTF-8 byte column <-> UTF-16 code unit conversion") {
  // 'é' is 2 UTF-8 bytes, 1 UTF-16 unit. '😀' is 4 UTF-8 bytes, 2 UTF-16 units.
  const std::string line = "é😀x";
  CHECK(lspUtf8ByteColToUtf16(line, 1) == 0);
  CHECK(lspUtf8ByteColToUtf16(line, 3) == 1);
  CHECK(lspUtf8ByteColToUtf16(line, 7) == 3);
  CHECK(lspUtf16ColToUtf8Byte(line, 0) == 1);
  CHECK(lspUtf16ColToUtf8Byte(line, 1) == 3);
  CHECK(lspUtf16ColToUtf8Byte(line, 3) == 7);
}

TEST_CASE("lsp diagnostic serialization, publishDiagnostics, definition, and hover parsing") {
  const std::vector<LspDiagnostic> diags{
      {2, 5, 11, 1, "use of undeclared identifier 'foo'"},
      {4, 1, 4, 2, "unused\tvariable\nwarn\x1Fx"},
  };
  const std::string wire = formatDiagnosticsUs(diags);
  const auto roundTrip = parseDiagnosticsUs(wire.c_str());
  REQUIRE(roundTrip.size() == 2);
  CHECK(roundTrip[0] == diags[0]);
  CHECK(roundTrip[1].line == 4);
  CHECK(roundTrip[1].severity == 2);
  CHECK(roundTrip[1].message == "unused variable warn x");
  CHECK(parseDiagnosticsUs("").empty());
  CHECK(parseDiagnosticsUs(nullptr).empty());

  LspJson pub;
  REQUIRE(parseLspJson(
      R"({"uri":"file:///tmp/demo.cpp","diagnostics":[{"range":{"start":{"line":2,"character":4},"end":{"line":2,"character":10}},"severity":1,"message":"boom"}]})",
      pub));
  std::string outPath;
  const auto parsedDiags = parseLspPublishDiagnostics(pub, outPath);
  CHECK(outPath == "/tmp/demo.cpp");
  REQUIRE(parsedDiags.size() == 1);
  CHECK(parsedDiags[0].line == 3);
  CHECK(parsedDiags[0].startCol == 5);
  CHECK(parsedDiags[0].endCol == 11);
  CHECK(parsedDiags[0].severity == 1);
  CHECK(parsedDiags[0].message == "boom");

  LspJson defLink;
  REQUIRE(parseLspJson(
      R"([{"targetUri":"file:///tmp/a.h","targetRange":{"start":{"line":0,"character":0},"end":{"line":5,"character":1}},"targetSelectionRange":{"start":{"line":1,"character":4},"end":{"line":1,"character":9}}}])",
      defLink));
  const auto locs = parseLspDefinitionResult(defLink);
  REQUIRE(locs.size() == 1);
  CHECK(locs[0].path == "/tmp/a.h");
  CHECK(locs[0].line == 2);
  CHECK(locs[0].column == 5);

  LspJson hoverObj;
  REQUIRE(parseLspJson(R"json({"contents":{"kind":"plaintext","value":"int helperFn(int x)"}})json", hoverObj));
  CHECK(parseLspHoverResult(hoverObj) == "int helperFn(int x)");
  LspJson hoverNull;
  REQUIRE(parseLspJson("null", hoverNull));
  CHECK(parseLspHoverResult(hoverNull).empty());
}

TEST_CASE("lsp live /usr/bin/clangd round-trip: publishDiagnostics and definition") {
  if (!fs::exists("/usr/bin/clangd")) {
    MESSAGE("skipping live clangd test: /usr/bin/clangd not present");
    return;
  }

  std::error_code ec;
  const fs::path base = fs::temp_directory_path() / "primestruct_lsp_clangd_test";
  fs::remove_all(base, ec);
  fs::create_directories(base, ec);
  const fs::path root = fs::weakly_canonical(base, ec);
  const fs::path cppPath = root / "sample.cpp";
  const fs::path ccPath = root / "compile_commands.json";

  const std::string source =
      "int targetFn(int x) {\n"
      "  return x + 1;\n"
      "}\n"
      "int caller() {\n"
      "  int ok = targetFn(41);\n"
      "  return ok + missingSymbol;\n"
      "}\n";
  {
    std::ofstream f(cppPath);
    f << source;
  }
  {
    std::ofstream f(ccPath);
    f << "[{\"directory\":" << lspJsonEscape(root.string())
      << ",\"command\":\"clang++ -std=c++20 -c " << cppPath.string()
      << "\",\"file\":" << lspJsonEscape(cppPath.string()) << "}]";
  }

  std::mutex mtx;
  std::condition_variable cv;
  bool gotErrorDiag = false;
  std::vector<LspDiagnostic> seenDiags;
  bool gotDef = false;
  int32_t seenDefReq = 0;
  std::vector<LspLocation> seenLocs;
  bool gotHover = false;
  std::string seenHover;

  LspCallbacks cbs;
  cbs.onDiagnostics = [&](const std::string &path, const std::vector<LspDiagnostic> &diags) {
    std::lock_guard<std::mutex> lock(mtx);
    if (!diags.empty() && fs::path(path).filename() == "sample.cpp") {
      seenDiags = diags;
      for (const auto &d : diags) {
        if (d.severity == 1 && d.line == 6) {
          gotErrorDiag = true;
        }
      }
      cv.notify_all();
    }
  };
  cbs.onDefinition = [&](int32_t reqId, const std::vector<LspLocation> &locs) {
    std::lock_guard<std::mutex> lock(mtx);
    seenDefReq = reqId;
    seenLocs = locs;
    gotDef = true;
    cv.notify_all();
  };
  cbs.onHover = [&](int32_t, const std::string &text) {
    std::lock_guard<std::mutex> lock(mtx);
    seenHover = text;
    gotHover = true;
    cv.notify_all();
  };

  LspClient client;
  REQUIRE(client.start("/usr/bin/clangd", {"--log=error", "--background-index=false"}, root.string(), {}, std::move(cbs)));
  CHECK(client.isRunning());
  REQUIRE(client.didOpen(cppPath.string(), "cpp", source));

  // Queue definition & hover immediately (tests pre-initialize queueing + flushing too!).
  // Line 5: "  int ok = targetFn(41);" -> 'targetFn' starts at 1-based column 12.
  const int32_t defReq = client.requestDefinition(cppPath.string(), 5, 12);
  const int32_t hoverReq = client.requestHover(cppPath.string(), 5, 12);
  CHECK(defReq == 1);
  CHECK(hoverReq == 2);

  {
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait_for(lock, std::chrono::seconds(15), [&] { return gotErrorDiag && gotDef && gotHover; });
  }

  client.stop();
  CHECK_FALSE(client.isRunning());
  fs::remove_all(root, ec);

  CHECK_MESSAGE(gotErrorDiag, "expected clangd publishDiagnostics error on line 6");
  REQUIRE_MESSAGE(gotDef, "expected clangd textDocument/definition response");
  CHECK(seenDefReq == defReq);
  REQUIRE_FALSE(seenLocs.empty());
  CHECK(seenLocs[0].line == 1);
  CHECK(seenLocs[0].column == 5);
  CHECK_MESSAGE(gotHover, "expected clangd textDocument/hover response");
  CHECK_FALSE(seenHover.empty());
}

TEST_SUITE_END();
