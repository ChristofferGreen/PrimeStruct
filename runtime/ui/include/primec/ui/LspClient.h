#pragma once

// Pure C++ stdio JSON-RPC LSP client (clangd) and shared diagnostic/URI/framing helpers.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::ui {

struct LspDiagnostic {
  int32_t line = 1;     // 1-based
  int32_t startCol = 1; // 1-based UTF-8 byte column
  int32_t endCol = 1;   // 1-based UTF-8 byte column (exclusive)
  int32_t severity = 1; // 1=Error, 2=Warning, 3=Info/Hint
  std::string message;
  bool operator==(const LspDiagnostic &other) const = default;
};

struct LspLocation {
  std::string path;
  int32_t line = 1;   // 1-based
  int32_t column = 1; // 1-based UTF-8 byte column
  bool operator==(const LspLocation &other) const = default;
};

struct LspCallbacks {
  std::function<void(const std::string &filePath, const std::vector<LspDiagnostic> &diagnostics)>
      onDiagnostics;
  std::function<void(int32_t requestId, const std::vector<LspLocation> &locations)> onDefinition;
  std::function<void(int32_t requestId, const std::string &hoverText)> onHover;
};

// Serialization helpers shared by AppKit, Headless, and tests.
std::string sanitizeLspField(std::string_view text);
std::string formatDiagnosticsUs(const std::vector<LspDiagnostic> &diagnostics);
std::vector<LspDiagnostic> parseDiagnosticsUs(const char *diagnosticsUs);
std::string formatDiagnosticsEventPayload(const std::string &filePath,
                                          const std::vector<LspDiagnostic> &diagnostics);
std::string formatLocationsEventPayload(const std::vector<LspLocation> &locations);

// URI, JSON escaping, and Content-Length framing helpers.
std::string lspNormalizePath(const std::string &path);
std::string lspPathToUri(const std::string &path);
std::string lspUriToPath(const std::string &uri);
std::string lspJsonEscape(std::string_view text);
std::string lspFrameMessage(std::string_view jsonBody);

// Convert 1-based UTF-8 byte column <-> 0-based UTF-16 code-unit column on a single line.
int32_t lspUtf8ByteColToUtf16(std::string_view lineText, int32_t byteCol1Based);
int32_t lspUtf16ColToUtf8Byte(std::string_view lineText, int32_t utf16Col0Based);

// Minimal pure-C++ JSON value type and parser.
struct LspJson {
  enum class Kind { Null, Bool, Number, String, Array, Object };

  Kind kind = Kind::Null;
  bool boolValue = false;
  double numberValue = 0.0;
  std::string stringValue;
  std::vector<LspJson> arrayValue;
  std::map<std::string, LspJson> objectValue;

  bool isNull() const { return kind == Kind::Null; }
  bool isBool() const { return kind == Kind::Bool; }
  bool isNumber() const { return kind == Kind::Number; }
  bool isString() const { return kind == Kind::String; }
  bool isArray() const { return kind == Kind::Array; }
  bool isObject() const { return kind == Kind::Object; }

  const LspJson *find(const std::string &key) const {
    if (!isObject()) {
      return nullptr;
    }
    const auto it = objectValue.find(key);
    return it != objectValue.end() ? &it->second : nullptr;
  }

  int64_t asInt(int64_t fallback = 0) const {
    return isNumber() ? static_cast<int64_t>(numberValue) : fallback;
  }

  const std::string &asString() const { return stringValue; }
};

bool parseLspJson(std::string_view input, LspJson &out, std::string *error = nullptr);

// Parse LSP server payloads into PrimeStruct types (with optional line lookup for UTF-16 conversion).
using LspLineLookup = std::function<bool(const std::string &filePath, int32_t line1Based, std::string &outLine)>;

std::vector<LspDiagnostic> parseLspPublishDiagnostics(const LspJson &params,
                                                      std::string &outPath,
                                                      const LspLineLookup &lineLookup = {});
std::vector<LspLocation> parseLspDefinitionResult(const LspJson &result,
                                                  const LspLineLookup &lineLookup = {});
std::string parseLspHoverResult(const LspJson &result);

// Incremental Content-Length: N\r\n\r\n<json> message framer.
class LspMessageFramer {
public:
  void feed(std::string_view chunk);
  bool popMessage(std::string &outJsonBody);

private:
  std::string buffer_;
};

// Pure C++ stdio LSP client (spawns clangd or any compatible stdio server).
class LspClient {
public:
  LspClient();
  ~LspClient();
  LspClient(const LspClient &) = delete;
  LspClient &operator=(const LspClient &) = delete;

  bool start(const std::string &serverProgram,
             const std::vector<std::string> &arguments,
             const std::string &rootPath,
             const std::vector<std::pair<std::string, std::string>> &environment,
             LspCallbacks callbacks);
  void stop();
  bool isRunning() const;

  bool didOpen(const std::string &filePath, const std::string &languageId, const std::string &text);
  bool didChange(const std::string &filePath, const std::string &text);
  bool didSave(const std::string &filePath);
  bool didClose(const std::string &filePath);
  int32_t requestDefinition(const std::string &filePath, int32_t line, int32_t column);
  int32_t requestHover(const std::string &filePath, int32_t line, int32_t column);

private:
  struct DocumentState {
    int32_t version = 1;
    std::string text;
  };
  enum class PendingKind { Definition, Hover };
  struct PendingRequest {
    PendingKind kind = PendingKind::Definition;
    int32_t requestId = 0;
  };

  void enqueueOutgoing(std::string jsonBody, bool allowBeforeInit);
  void writerLoop();
  void readerLoop();
  void handleServerMessage(std::string_view jsonBody);
  void sendInitialize(const std::string &rootPath);
  void wakeThreads();
  bool lookupLineLocked(const std::string &filePath, int32_t line1Based, std::string &outLine) const;
  bool lookupLine(const std::string &filePath, int32_t line1Based, std::string &outLine) const;

  mutable std::mutex mutex_;
  std::condition_variable writeCv_;
  std::deque<std::string> writeQueue_;
  std::deque<std::string> pendingBeforeInit_;
  std::unordered_map<std::string, DocumentState> documents_;
  std::unordered_map<int64_t, PendingRequest> inFlight_;
  LspCallbacks callbacks_;
  int64_t nextWireId_ = 2; // 1 is reserved for initialize
  int32_t nextRequestId_ = 1;
  bool initialized_ = false;
  std::atomic<bool> shuttingDown_{false};
  bool writerStop_ = false;
  std::atomic<bool> running_{false};
  std::atomic<bool> stopRequested_{false};
  int stdinFd_ = -1;
  int stdoutFd_ = -1;
  int wakeReadFd_ = -1;
  int wakeWriteFd_ = -1;
  int pid_ = -1;
  std::thread writerThread_;
  std::thread readerThread_;
};

} // namespace primec::ui
