#include "primec/ui/LspClient.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace primec::ui {

namespace {

constexpr int64_t kInitializeWireId = 1;
constexpr size_t kReadChunkBytes = 64u * 1024u;

void closeFd(int &fd) {
  if (fd >= 0) {
    ::close(fd);
    fd = -1;
  }
}

bool prepareFd(int fd, bool nonBlocking) {
  if (::fcntl(fd, F_SETFD, FD_CLOEXEC) != 0) {
    return false;
  }
  if (nonBlocking) {
    const int flags = ::fcntl(fd, F_GETFL);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
  }
  return true;
}

std::vector<std::string> buildChildEnv(const std::vector<std::pair<std::string, std::string>> &overrides) {
  std::vector<std::string> env;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
    const std::string line(*entry);
    const std::string key = line.substr(0, line.find('='));
    const bool replaced = std::any_of(overrides.begin(), overrides.end(),
                                      [&](const auto &kv) { return kv.first == key; });
    if (!replaced) {
      env.push_back(line);
    }
  }
  for (const auto &kv : overrides) {
    if (!kv.first.empty()) {
      env.push_back(kv.first + "=" + kv.second);
    }
  }
  return env;
}

bool extractLineFromText(std::string_view text, int32_t line1Based, std::string &outLine) {
  if (line1Based < 1) {
    return false;
  }
  size_t pos = 0;
  for (int32_t line = 1; line < line1Based; ++line) {
    const size_t nl = text.find('\n', pos);
    if (nl == std::string_view::npos) {
      return false;
    }
    pos = nl + 1;
  }
  size_t end = text.find('\n', pos);
  if (end == std::string_view::npos) {
    end = text.size();
  }
  if (end > pos && text[end - 1] == '\r') {
    --end;
  }
  outLine.assign(text.substr(pos, end - pos));
  return true;
}

bool writeAllBlocking(int fd, const std::string &data, const std::atomic<bool> &stopFlag) {
  size_t written = 0;
  while (written < data.size()) {
    if (stopFlag.load(std::memory_order_acquire)) {
      return false;
    }
    const ssize_t n = ::write(fd, data.data() + written, data.size() - written);
    if (n > 0) {
      written += static_cast<size_t>(n);
      continue;
    }
    if (n < 0 && errno == EINTR) {
      continue;
    }
    return false;
  }
  return true;
}

} // namespace

LspClient::LspClient() = default;

LspClient::~LspClient() {
  stop();
}

bool LspClient::start(const std::string &serverProgram,
                      const std::vector<std::string> &arguments,
                      const std::string &rootPath,
                      const std::vector<std::pair<std::string, std::string>> &environment,
                      LspCallbacks callbacks) {
  stop();

  const std::string program = serverProgram.empty() ? "/usr/bin/clangd" : serverProgram;
  int toChild[2] = {-1, -1};
  int fromChild[2] = {-1, -1};
  int wakePipe[2] = {-1, -1};
  if (::pipe(toChild) != 0 || ::pipe(fromChild) != 0 || ::pipe(wakePipe) != 0) {
    closeFd(toChild[0]);
    closeFd(toChild[1]);
    closeFd(fromChild[0]);
    closeFd(fromChild[1]);
    closeFd(wakePipe[0]);
    closeFd(wakePipe[1]);
    return false;
  }
  const bool fdsOk = prepareFd(toChild[0], false) && prepareFd(toChild[1], false) &&
                     prepareFd(fromChild[0], true) && prepareFd(fromChild[1], false) &&
                     prepareFd(wakePipe[0], true) && prepareFd(wakePipe[1], true);
  if (!fdsOk) {
    closeFd(toChild[0]);
    closeFd(toChild[1]);
    closeFd(fromChild[0]);
    closeFd(fromChild[1]);
    closeFd(wakePipe[0]);
    closeFd(wakePipe[1]);
    return false;
  }

  std::vector<std::string> argvStorage;
  argvStorage.push_back(program);
  argvStorage.insert(argvStorage.end(), arguments.begin(), arguments.end());
  std::vector<char *> argv;
  argv.reserve(argvStorage.size() + 1);
  for (std::string &arg : argvStorage) {
    argv.push_back(arg.data());
  }
  argv.push_back(nullptr);

  std::vector<std::string> envStorage = buildChildEnv(environment);
  std::vector<char *> envp;
  envp.reserve(envStorage.size() + 1);
  for (std::string &line : envStorage) {
    envp.push_back(line.data());
  }
  envp.push_back(nullptr);

  const int devNull = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, toChild[0], STDIN_FILENO);
  posix_spawn_file_actions_adddup2(&actions, fromChild[1], STDOUT_FILENO);
  if (devNull >= 0) {
    posix_spawn_file_actions_adddup2(&actions, devNull, STDERR_FILENO);
  }
  int spawnResult = 0;
  if (!rootPath.empty() && std::filesystem::is_directory(rootPath)) {
#if defined(__APPLE__) || defined(__GLIBC__)
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
    spawnResult = posix_spawn_file_actions_addchdir_np(&actions, rootPath.c_str());
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#endif
  }

  posix_spawnattr_t attr;
  posix_spawnattr_init(&attr);
  sigset_t none;
  sigemptyset(&none);
  sigset_t defaults;
  sigemptyset(&defaults);
  sigaddset(&defaults, SIGPIPE);
  posix_spawnattr_setsigmask(&attr, &none);
  posix_spawnattr_setsigdefault(&attr, &defaults);
  posix_spawnattr_setpgroup(&attr, 0);
  posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);

  pid_t childPid = -1;
  if (spawnResult == 0) {
    if (program.find('/') == std::string::npos) {
      spawnResult = posix_spawnp(&childPid, program.c_str(), &actions, &attr, argv.data(), envp.data());
    } else {
      spawnResult = posix_spawn(&childPid, program.c_str(), &actions, &attr, argv.data(), envp.data());
    }
  }
  posix_spawnattr_destroy(&attr);
  posix_spawn_file_actions_destroy(&actions);
  if (devNull >= 0) {
    ::close(devNull);
  }
  closeFd(toChild[0]);
  closeFd(fromChild[1]);

  if (spawnResult != 0 || childPid <= 0) {
    closeFd(toChild[1]);
    closeFd(fromChild[0]);
    closeFd(wakePipe[0]);
    closeFd(wakePipe[1]);
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_ = std::move(callbacks);
    documents_.clear();
    inFlight_.clear();
    writeQueue_.clear();
    pendingBeforeInit_.clear();
    nextWireId_ = 2;
    nextRequestId_ = 1;
    initialized_ = false;
    shuttingDown_.store(false, std::memory_order_release);
    writerStop_ = false;
    stdinFd_ = toChild[1];
    stdoutFd_ = fromChild[0];
    wakeReadFd_ = wakePipe[0];
    wakeWriteFd_ = wakePipe[1];
    pid_ = static_cast<int>(childPid);
    stopRequested_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);
  }

  writerThread_ = std::thread(&LspClient::writerLoop, this);
  readerThread_ = std::thread(&LspClient::readerLoop, this);
  sendInitialize(rootPath);
  return true;
}

void LspClient::stop() {
  int pidToStop = -1;
  int stdinToClose = -1;
  bool shouldSendShutdown = false;
  int64_t shutdownId = 0;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_.load(std::memory_order_relaxed) && pid_ < 0 && !writerThread_.joinable() &&
        !readerThread_.joinable()) {
      return;
    }
    callbacks_ = {};
    inFlight_.clear();
    running_.store(false, std::memory_order_release);
    stopRequested_.store(true, std::memory_order_release);
    if (initialized_ && !shuttingDown_.load(std::memory_order_relaxed) && stdinFd_ >= 0) {
      shuttingDown_.store(true, std::memory_order_release);
      shouldSendShutdown = true;
      shutdownId = nextWireId_++;
    }
    pidToStop = pid_;
    pid_ = -1;
    if (shouldSendShutdown) {
      const std::string shutdownMsg =
          "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(shutdownId) + ",\"method\":\"shutdown\",\"params\":null}";
      const std::string exitMsg = "{\"jsonrpc\":\"2.0\",\"method\":\"exit\",\"params\":null}";
      writeQueue_.push_back(lspFrameMessage(shutdownMsg));
      writeQueue_.push_back(lspFrameMessage(exitMsg));
    }
    writerStop_ = true;
    writeCv_.notify_all();
  }

  // Wake reader loop immediately.
  if (wakeWriteFd_ >= 0) {
    const char b = 1;
    const ssize_t ignored = ::write(wakeWriteFd_, &b, 1);
    (void)ignored;
  }

  // Terminate process group promptly so exit/join never hangs on a stalled server.
  if (pidToStop > 0) {
    (void)::kill(-pidToStop, SIGTERM);
    (void)::kill(pidToStop, SIGTERM);
  }

  if (writerThread_.joinable()) {
    writerThread_.join();
  }
  if (readerThread_.joinable()) {
    readerThread_.join();
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    stdinToClose = stdinFd_;
    stdinFd_ = -1;
    closeFd(stdoutFd_);
    closeFd(wakeReadFd_);
    closeFd(wakeWriteFd_);
    documents_.clear();
    writeQueue_.clear();
    pendingBeforeInit_.clear();
    initialized_ = false;
  }
  closeFd(stdinToClose);

  if (pidToStop > 0) {
    int status = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
    pid_t reaped = 0;
    while (std::chrono::steady_clock::now() < deadline) {
      reaped = ::waitpid(static_cast<pid_t>(pidToStop), &status, WNOHANG);
      if (reaped != 0) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (reaped == 0) {
      (void)::kill(-pidToStop, SIGKILL);
      (void)::kill(pidToStop, SIGKILL);
      do {
        reaped = ::waitpid(static_cast<pid_t>(pidToStop), &status, 0);
      } while (reaped < 0 && errno == EINTR);
    }
  }
}

bool LspClient::isRunning() const {
  return running_.load(std::memory_order_acquire);
}

void LspClient::wakeThreads() {
  std::lock_guard<std::mutex> lock(mutex_);
  writeCv_.notify_all();
  if (wakeWriteFd_ >= 0) {
    const char b = 1;
    const ssize_t ignored = ::write(wakeWriteFd_, &b, 1);
    (void)ignored;
  }
}

void LspClient::enqueueOutgoing(std::string jsonBody, bool allowBeforeInit) {
  std::string framed = lspFrameMessage(jsonBody);
  std::lock_guard<std::mutex> lock(mutex_);
  if (!running_.load(std::memory_order_relaxed)) {
    return;
  }
  if (!initialized_ && !allowBeforeInit) {
    pendingBeforeInit_.push_back(std::move(framed));
    return;
  }
  writeQueue_.push_back(std::move(framed));
  writeCv_.notify_one();
}

void LspClient::sendInitialize(const std::string &rootPath) {
  const std::string rootUriJson = rootPath.empty() ? "null" : lspJsonEscape(lspPathToUri(rootPath));
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(kInitializeWireId) +
      ",\"method\":\"initialize\",\"params\":{\"processId\":" + std::to_string(::getpid()) +
      ",\"rootUri\":" + rootUriJson +
      ",\"capabilities\":{\"textDocument\":{"
      "\"synchronization\":{\"didSave\":true,\"dynamicRegistration\":false},"
      "\"publishDiagnostics\":{\"relatedInformation\":false},"
      "\"definition\":{\"linkSupport\":true,\"dynamicRegistration\":false},"
      "\"hover\":{\"contentFormat\":[\"plaintext\",\"markdown\"],\"dynamicRegistration\":false}"
      "}}}}";
  enqueueOutgoing(body, true);
}

bool LspClient::didOpen(const std::string &filePath,
                        const std::string &languageId,
                        const std::string &text) {
  if (!isRunning() || filePath.empty()) {
    return false;
  }
  const std::string uri = lspPathToUri(filePath);
  const std::string lang = languageId.empty() ? "cpp" : languageId;
  int32_t version = 1;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    documents_[uri] = DocumentState{version, text};
  }
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{"
      "\"uri\":" + lspJsonEscape(uri) +
      ",\"languageId\":" + lspJsonEscape(lang) +
      ",\"version\":" + std::to_string(version) +
      ",\"text\":" + lspJsonEscape(text) + "}}}";
  enqueueOutgoing(body, false);
  return true;
}

bool LspClient::didChange(const std::string &filePath, const std::string &text) {
  if (!isRunning() || filePath.empty()) {
    return false;
  }
  const std::string uri = lspPathToUri(filePath);
  int32_t version = 1;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    DocumentState &doc = documents_[uri];
    version = ++doc.version;
    doc.text = text;
  }
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\",\"params\":{\"textDocument\":{"
      "\"uri\":" + lspJsonEscape(uri) +
      ",\"version\":" + std::to_string(version) +
      "},\"contentChanges\":[{\"text\":" + lspJsonEscape(text) + "}]}}";
  enqueueOutgoing(body, false);
  return true;
}

bool LspClient::didSave(const std::string &filePath) {
  if (!isRunning() || filePath.empty()) {
    return false;
  }
  const std::string uri = lspPathToUri(filePath);
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didSave\",\"params\":{\"textDocument\":{"
      "\"uri\":" + lspJsonEscape(uri) + "}}}";
  enqueueOutgoing(body, false);
  return true;
}

bool LspClient::didClose(const std::string &filePath) {
  if (!isRunning() || filePath.empty()) {
    return false;
  }
  const std::string uri = lspPathToUri(filePath);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    documents_.erase(uri);
  }
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\",\"params\":{\"textDocument\":{"
      "\"uri\":" + lspJsonEscape(uri) + "}}}";
  enqueueOutgoing(body, false);
  return true;
}

int32_t LspClient::requestDefinition(const std::string &filePath, int32_t line, int32_t column) {
  if (!isRunning() || filePath.empty() || line < 1 || column < 1) {
    return 0;
  }
  const std::string uri = lspPathToUri(filePath);
  int32_t utf16Col = column - 1;
  int32_t requestId = 0;
  int64_t wireId = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string lineText;
    if (lookupLineLocked(filePath, line, lineText)) {
      utf16Col = lspUtf8ByteColToUtf16(lineText, column);
    }
    requestId = nextRequestId_++;
    wireId = nextWireId_++;
    inFlight_[wireId] = PendingRequest{PendingKind::Definition, requestId};
  }
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(wireId) +
      ",\"method\":\"textDocument/definition\",\"params\":{\"textDocument\":{\"uri\":" +
      lspJsonEscape(uri) + "},\"position\":{\"line\":" + std::to_string(line - 1) +
      ",\"character\":" + std::to_string(utf16Col) + "}}}";
  enqueueOutgoing(body, false);
  return requestId;
}

int32_t LspClient::requestHover(const std::string &filePath, int32_t line, int32_t column) {
  if (!isRunning() || filePath.empty() || line < 1 || column < 1) {
    return 0;
  }
  const std::string uri = lspPathToUri(filePath);
  int32_t utf16Col = column - 1;
  int32_t requestId = 0;
  int64_t wireId = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string lineText;
    if (lookupLineLocked(filePath, line, lineText)) {
      utf16Col = lspUtf8ByteColToUtf16(lineText, column);
    }
    requestId = nextRequestId_++;
    wireId = nextWireId_++;
    inFlight_[wireId] = PendingRequest{PendingKind::Hover, requestId};
  }
  const std::string body =
      "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(wireId) +
      ",\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":{\"uri\":" +
      lspJsonEscape(uri) + "},\"position\":{\"line\":" + std::to_string(line - 1) +
      ",\"character\":" + std::to_string(utf16Col) + "}}}";
  enqueueOutgoing(body, false);
  return requestId;
}

bool LspClient::lookupLineLocked(const std::string &filePath,
                                 int32_t line1Based,
                                 std::string &outLine) const {
  const auto it = documents_.find(lspPathToUri(filePath));
  if (it == documents_.end()) {
    return false;
  }
  return extractLineFromText(it->second.text, line1Based, outLine);
}

bool LspClient::lookupLine(const std::string &filePath,
                           int32_t line1Based,
                           std::string &outLine) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return lookupLineLocked(filePath, line1Based, outLine);
}

void LspClient::writerLoop() {
  for (;;) {
    std::string msg;
    int fd = -1;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      writeCv_.wait(lock, [&] { return !writeQueue_.empty() || writerStop_; });
      if (writeQueue_.empty() && writerStop_) {
        return;
      }
      msg = std::move(writeQueue_.front());
      writeQueue_.pop_front();
      fd = stdinFd_;
    }
    if (fd < 0) {
      return;
    }
    std::atomic<bool> neverStop{false};
    const bool abortWrites = stopRequested_.load(std::memory_order_acquire) &&
                             !shuttingDown_.load(std::memory_order_acquire);
    if (!writeAllBlocking(fd, msg, abortWrites ? stopRequested_ : neverStop)) {
      return;
    }
  }
}

void LspClient::readerLoop() {
  LspMessageFramer framer;
  std::string chunk(kReadChunkBytes, '\0');

  for (;;) {
    int readFd = -1;
    int wakeFd = -1;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      readFd = stdoutFd_;
      wakeFd = wakeReadFd_;
    }
    if (stopRequested_.load(std::memory_order_acquire) || readFd < 0 || wakeFd < 0) {
      break;
    }
    struct pollfd fds[2]{};
    fds[0].fd = readFd;
    fds[0].events = POLLIN;
    fds[1].fd = wakeFd;
    fds[1].events = POLLIN;
    const int polled = ::poll(fds, 2, -1);
    if (polled < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if ((fds[1].revents & POLLIN) != 0) {
      char scratch[64];
      while (::read(wakeFd, scratch, sizeof(scratch)) > 0) {
      }
      if (stopRequested_.load(std::memory_order_acquire)) {
        break;
      }
    }
    if ((fds[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
      bool sawEof = false;
      for (;;) {
        const ssize_t n = ::read(readFd, chunk.data(), chunk.size());
        if (n > 0) {
          framer.feed(std::string_view(chunk.data(), static_cast<size_t>(n)));
          std::string body;
          while (framer.popMessage(body)) {
            if (!stopRequested_.load(std::memory_order_acquire)) {
              handleServerMessage(body);
            }
          }
          continue;
        }
        if (n == 0) {
          sawEof = true;
          break;
        }
        if (errno == EINTR) {
          continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          break;
        }
        sawEof = true;
        break;
      }
      if (sawEof) {
        running_.store(false, std::memory_order_release);
        break;
      }
    }
  }
}

void LspClient::handleServerMessage(std::string_view jsonBody) {
  LspJson root;
  if (!parseLspJson(jsonBody, root) || !root.isObject()) {
    return;
  }

  const LspJson *idVal = root.find("id");
  const LspJson *methodVal = root.find("method");

  // Server-initiated request: reply with null result so the server never stalls.
  if (idVal != nullptr && methodVal != nullptr && methodVal->isString()) {
    const std::string idJson = idVal->isNumber()
                                   ? std::to_string(idVal->asInt(0))
                                   : idVal->isString() ? lspJsonEscape(idVal->asString()) : "null";
    enqueueOutgoing("{\"jsonrpc\":\"2.0\",\"id\":" + idJson + ",\"result\":null}", true);
    return;
  }

  // Server notification.
  if (methodVal != nullptr && methodVal->isString()) {
    if (methodVal->asString() == "textDocument/publishDiagnostics") {
      const LspJson *params = root.find("params");
      if (params != nullptr) {
        std::string filePath;
        auto diags = parseLspPublishDiagnostics(
            *params, filePath, [this](const std::string &p, int32_t line, std::string &outLine) {
              return lookupLine(p, line, outLine);
            });
        std::function<void(const std::string &, const std::vector<LspDiagnostic> &)> cb;
        {
          std::lock_guard<std::mutex> lock(mutex_);
          cb = callbacks_.onDiagnostics;
        }
        if (cb && !filePath.empty()) {
          cb(filePath, diags);
        }
      }
    }
    return;
  }

  // Response to one of our requests.
  if (idVal == nullptr || !idVal->isNumber()) {
    return;
  }
  const int64_t wireId = idVal->asInt(0);
  if (wireId == kInitializeWireId) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) {
      initialized_ = true;
      const std::string initializedMsg =
          "{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}";
      writeQueue_.push_front(lspFrameMessage(initializedMsg));
      while (!pendingBeforeInit_.empty()) {
        writeQueue_.push_back(std::move(pendingBeforeInit_.front()));
        pendingBeforeInit_.pop_front();
      }
      writeCv_.notify_one();
    }
    return;
  }

  PendingRequest pending;
  std::function<void(int32_t, const std::vector<LspLocation> &)> defCb;
  std::function<void(int32_t, const std::string &)> hoverCb;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = inFlight_.find(wireId);
    if (it == inFlight_.end()) {
      return;
    }
    pending = it->second;
    inFlight_.erase(it);
    defCb = callbacks_.onDefinition;
    hoverCb = callbacks_.onHover;
  }

  const LspJson *resultVal = root.find("result");
  const LspJson emptyNull;
  const LspJson &payload = resultVal != nullptr ? *resultVal : emptyNull;

  if (pending.kind == PendingKind::Definition) {
    if (defCb) {
      auto locs = parseLspDefinitionResult(
          payload, [this](const std::string &p, int32_t line, std::string &outLine) {
            return lookupLine(p, line, outLine);
          });
      defCb(pending.requestId, locs);
    }
  } else if (pending.kind == PendingKind::Hover) {
    if (hoverCb) {
      hoverCb(pending.requestId, parseLspHoverResult(payload));
    }
  }
}

} // namespace primec::ui
