// Interactive PTY session lifecycle, GCD async streaming, ps_ui_terminal_*, and ps_ui_widget_focus.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitTerminalView.h"
#include "NativeUiAppKitTree.h"
#include "primec/ui/FolderTree.h"
#include "primec/ui/TerminalScreen.h"

#import <dispatch/dispatch.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <crt_externs.h>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <unordered_map>
#include <util.h>
#include <utility>
#include <vector>

extern char **environ;

using namespace primec::ui;
using namespace primec::ui::appkit::detail;

namespace {

constexpr size_t kMaxTerminalQueuedInput = 4u << 20;
constexpr size_t kPtyReadChunkBytes = 64u * 1024u;

struct PtyMasterFd {
  int fd = -1;
  explicit PtyMasterFd(int rawFd) : fd(rawFd) {}
  ~PtyMasterFd() {
    if (fd >= 0) {
      ::close(fd);
      fd = -1;
    }
  }
};

struct TerminalSession {
  uint64_t handle = 0;
  uint64_t generation = 0;
  TerminalScreen screen{TerminalScreen::kDefaultRows,
                        TerminalScreen::kDefaultCols,
                        TerminalScreen::kDefaultMaxScrollback};
  __weak PSTerminalView *view = nil;
  std::shared_ptr<PtyMasterFd> pty;
  pid_t pid = -1;
  bool running = false;
  dispatch_source_t readSource = nil;
  dispatch_source_t writeSource = nil;
  dispatch_source_t procSource = nil;
  std::string pendingInput;
  std::chrono::steady_clock::time_point lastOutputAt{};
};

std::unordered_map<uint64_t, std::shared_ptr<TerminalSession>> &terminalSessions() {
  static std::unordered_map<uint64_t, std::shared_ptr<TerminalSession>> map;
  return map;
}

std::shared_ptr<TerminalSession> findSession(uint64_t handle) {
  if (!usable() || controlOfKind(handle, ControlInfo::Kind::Terminal) == nullptr) {
    return nullptr;
  }
  const auto it = terminalSessions().find(handle);
  return it != terminalSessions().end() ? it->second : nullptr;
}

bool isKnownShellBasename(std::string_view program) {
  const size_t slash = program.rfind('/');
  const std::string_view base = (slash == std::string_view::npos) ? program : program.substr(slash + 1);
  return base == "zsh" || base == "bash" || base == "sh" || base == "fish" ||
         base == "dash" || base == "ksh" || base == "tcsh" || base == "csh";
}

std::vector<std::string> buildPtyEnvironment(const char *environmentUs) {
  std::vector<std::pair<std::string, std::string>> overrides;
  for (const std::string &entry : splitUs(environmentUs)) {
    const size_t eq = entry.find('=');
    if (eq != std::string::npos && eq > 0) {
      overrides.emplace_back(entry.substr(0, eq), entry.substr(eq + 1));
    }
  }
  auto hasOverride = [&](std::string_view key) {
    return std::any_of(overrides.begin(), overrides.end(),
                       [&](const auto &kv) { return kv.first == key; });
  };
  if (!hasOverride("TERM")) {
    overrides.emplace_back("TERM", "xterm-256color");
  }
  if (!hasOverride("COLORTERM")) {
    overrides.emplace_back("COLORTERM", "truecolor");
  }

  bool hasLang = hasOverride("LANG") || hasOverride("LC_ALL");
  std::vector<std::string> envLines;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
    const std::string line(*entry);
    const std::string key = line.substr(0, line.find('='));
    if (key == "LANG" || key == "LC_ALL") {
      hasLang = true;
    }
    if (!hasOverride(key)) {
      envLines.push_back(line);
    }
  }
  for (const auto &kv : overrides) {
    envLines.push_back(kv.first + "=" + kv.second);
  }
  if (!hasLang) {
    envLines.emplace_back("LANG=en_US.UTF-8");
  }
  return envLines;
}

bool writeSessionBytes(const std::shared_ptr<TerminalSession> &session, std::string_view bytes);

void flushScreenResponses(const std::shared_ptr<TerminalSession> &session) {
  const std::string responses = session->screen.takePendingResponses();
  if (!responses.empty()) {
    writeSessionBytes(session, responses);
  }
}

void drainSessionOutput(const std::shared_ptr<TerminalSession> &session, bool *outSawEof) {
  if (!session || !session->pty || session->pty->fd < 0) {
    if (outSawEof != nullptr) {
      *outSawEof = true;
    }
    return;
  }
  const int fd = session->pty->fd;
  const int prevSb = static_cast<int>(session->screen.scrollbackSize());
  char buf[16384];
  size_t totalRead = 0;
  bool sawEof = false;
  while (totalRead < kPtyReadChunkBytes) {
    const ssize_t n = ::read(fd, buf, sizeof(buf));
    if (n > 0) {
      session->screen.feed(std::string_view(buf, static_cast<size_t>(n)));
      flushScreenResponses(session);
      totalRead += static_cast<size_t>(n);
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
  if (totalRead > 0) {
    session->lastOutputAt = std::chrono::steady_clock::now();
    if (PSTerminalView *view = session->view; view != nil) {
      [view notifyOutputArrived:prevSb];
    }
  }
  if (outSawEof != nullptr) {
    *outSawEof = sawEof;
  }
}

void cancelSessionSources(const std::shared_ptr<TerminalSession> &session) {
  if (session->readSource != nil) {
    dispatch_source_cancel(session->readSource);
    session->readSource = nil;
  }
  if (session->writeSource != nil) {
    dispatch_source_cancel(session->writeSource);
    session->writeSource = nil;
  }
  if (session->procSource != nil) {
    dispatch_source_cancel(session->procSource);
    session->procSource = nil;
  }
  session->pendingInput.clear();
  session->pty.reset();
}

void completeChildExit(const std::shared_ptr<TerminalSession> &session, uint64_t expectedGen) {
  if (!session || !session->running || session->generation != expectedGen) {
    return;
  }
  for (int pass = 0; pass < 8 && session->pty && session->pty->fd >= 0; ++pass) {
    bool sawEof = false;
    drainSessionOutput(session, &sawEof);
    if (sawEof) {
      break;
    }
    char probe;
    const ssize_t peek = ::read(session->pty->fd, &probe, 1);
    if (peek > 0) {
      const int prevSb = static_cast<int>(session->screen.scrollbackSize());
      session->screen.feed(std::string_view(&probe, 1));
      flushScreenResponses(session);
      session->lastOutputAt = std::chrono::steady_clock::now();
      if (PSTerminalView *view = session->view; view != nil) {
        [view notifyOutputArrived:prevSb];
      }
    } else {
      break;
    }
  }

  int rawStatus = 0;
  pid_t waited = -1;
  if (session->pid > 0) {
    do {
      waited = ::waitpid(session->pid, &rawStatus, WNOHANG);
    } while (waited < 0 && errno == EINTR);
  }
  if (waited == 0 && session->pid > 0) {
    const pid_t pendingPid = session->pid;
    std::weak_ptr<TerminalSession> weakSess = session;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
      auto later = weakSess.lock();
      if (later && later->running && later->generation == expectedGen && later->pid == pendingPid) {
        completeChildExit(later, expectedGen);
      }
    });
    return;
  }

  int32_t exitCode = 0;
  if (waited > 0) {
    if (WIFEXITED(rawStatus)) {
      exitCode = static_cast<int32_t>(WEXITSTATUS(rawStatus));
    } else if (WIFSIGNALED(rawStatus)) {
      exitCode = -static_cast<int32_t>(WTERMSIG(rawStatus));
    }
  }

  ++session->generation;
  session->running = false;
  session->pid = -1;
  cancelSessionSources(session);
  if (PSTerminalView *view = session->view; view != nil) {
    view.needsDisplay = YES;
  }
  if (usable() && !state().quitting.load(std::memory_order_relaxed)) {
    enqueue(PS_UI_EVENT_TERMINAL_EXIT, windowOfControl(session->handle), session->handle, exitCode);
    wakeEventLoop();
  }
}

void stopSession(const std::shared_ptr<TerminalSession> &session, bool forceImmediateKill) {
  if (!session) {
    return;
  }
  ++session->generation;
  const bool wasRunning = session->running;
  const pid_t childPid = session->pid;
  session->running = false;
  session->pid = -1;
  cancelSessionSources(session);

  if (!wasRunning || childPid <= 0) {
    return;
  }

  (void)::kill(-childPid, SIGHUP);
  (void)::kill(-childPid, SIGTERM);
  (void)::kill(childPid, SIGHUP);
  (void)::kill(childPid, SIGTERM);

  int st = 0;
  pid_t reaped = 0;
  do {
    reaped = ::waitpid(childPid, &st, WNOHANG);
  } while (reaped < 0 && errno == EINTR);
  if (reaped != 0) {
    return;
  }

  if (forceImmediateKill) {
    (void)::kill(-childPid, SIGKILL);
    (void)::kill(childPid, SIGKILL);
    do {
      reaped = ::waitpid(childPid, &st, 0);
    } while (reaped < 0 && errno == EINTR);
    return;
  }

  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 150 * NSEC_PER_MSEC),
                 dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
                   int status = 0;
                   if (::waitpid(childPid, &status, WNOHANG) == 0) {
                     (void)::kill(-childPid, SIGKILL);
                     (void)::kill(childPid, SIGKILL);
                     (void)::waitpid(childPid, &status, 0);
                   }
                 });
}

void armWriteSource(const std::shared_ptr<TerminalSession> &session) {
  if (!session || session->writeSource != nil || !session->pty || session->pty->fd < 0) {
    return;
  }
  std::shared_ptr<PtyMasterFd> heldPty = session->pty;
  const uint64_t gen = session->generation;
  std::weak_ptr<TerminalSession> weakSess = session;
  dispatch_source_t ws =
      dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE, static_cast<uintptr_t>(heldPty->fd), 0,
                             dispatch_get_main_queue());
  if (ws == nil) {
    return;
  }
  dispatch_source_set_event_handler(ws, ^{
    auto s = weakSess.lock();
    if (!s || !s->running || s->generation != gen || !s->pty || s->pty->fd < 0) {
      return;
    }
    while (!s->pendingInput.empty()) {
      const ssize_t n = ::write(s->pty->fd, s->pendingInput.data(), s->pendingInput.size());
      if (n > 0) {
        s->pendingInput.erase(0, static_cast<size_t>(n));
        continue;
      }
      if (n < 0 && errno == EINTR) {
        continue;
      }
      break;
    }
    if (s->pendingInput.empty() && s->writeSource != nil) {
      dispatch_source_cancel(s->writeSource);
      s->writeSource = nil;
    }
  });
  dispatch_source_set_cancel_handler(ws, ^{
    (void)heldPty;
  });
  session->writeSource = ws;
  dispatch_resume(ws);
}

bool writeSessionBytes(const std::shared_ptr<TerminalSession> &session, std::string_view bytes) {
  if (!session || !session->running || !session->pty || session->pty->fd < 0) {
    return false;
  }
  if (bytes.empty()) {
    return true;
  }
  if (session->pendingInput.size() + bytes.size() > kMaxTerminalQueuedInput) {
    return false;
  }
  size_t offset = 0;
  if (session->pendingInput.empty()) {
    while (offset < bytes.size()) {
      const ssize_t n = ::write(session->pty->fd, bytes.data() + offset, bytes.size() - offset);
      if (n > 0) {
        offset += static_cast<size_t>(n);
        continue;
      }
      if (n < 0 && errno == EINTR) {
        continue;
      }
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        break;
      }
      return false;
    }
  }
  if (offset < bytes.size()) {
    session->pendingInput.append(bytes.data() + offset, bytes.size() - offset);
    armWriteSource(session);
  }
  return true;
}

} // namespace

namespace primec::ui::appkit::detail {

void shutdownAllTerminals() {
  for (auto &entry : terminalSessions()) {
    if (PSTerminalView *view = entry.second->view; view != nil) {
      view.screen = nullptr;
      view.inputSink = nullptr;
      view.resizeSink = nullptr;
      view.isRunningQuery = nullptr;
    }
    stopSession(entry.second, true);
  }
  terminalSessions().clear();
}

} // namespace primec::ui::appkit::detail

extern "C" {

bool ps_ui_widget_focus(uint64_t widget) {
  requireOwnerThread("ps_ui_widget_focus");
  if (!usable() || widget == 0) {
    return false;
  }
  State &s = state();
  uint64_t targetHandle = widget;
  for (int depth = 0; depth < 16; ++depth) {
    const ControlInfo *slot = controlOfKind(targetHandle, ControlInfo::Kind::Slot);
    if (slot == nullptr || slot->slotChild == 0) {
      break;
    }
    targetHandle = slot->slotChild;
  }

  NSView *targetView = nil;
  if (NSTextView *tv = textView(targetHandle); tv != nil) {
    targetView = tv;
  } else if (primec::ui::appkit::treeExists(targetHandle)) {
    auto scrollIt = s.embeddedTreeScrolls.find(targetHandle);
    if (scrollIt != s.embeddedTreeScrolls.end() && scrollIt->second != nil) {
      targetView = scrollIt->second.documentView;
    } else {
      targetView = primec::ui::appkit::treeSidebarOutlineView(targetHandle);
    }
    if (targetView != nil && targetView.window != nil && !targetView.hiddenOrHasHiddenAncestor) {
      [targetView.window makeFirstResponder:targetView];
    }
    return true;
  } else if (ControlInfo *info = controlInfo(targetHandle); info != nullptr) {
    if ((info->kind == ControlInfo::Kind::TextArea || info->kind == ControlInfo::Kind::Table ||
         info->kind == ControlInfo::Kind::RichList || info->kind == ControlInfo::Kind::List ||
         info->kind == ControlInfo::Kind::TabBar) &&
        [info->view isKindOfClass:[NSScrollView class]]) {
      targetView = ((NSScrollView *)info->view).documentView ?: info->view;
    } else {
      targetView = info->view;
    }
  } else {
    return false;
  }

  if (targetView != nil && targetView.window != nil && !targetView.hiddenOrHasHiddenAncestor) {
    [targetView.window makeFirstResponder:targetView];
  }
  return true;
}

uint64_t ps_ui_terminal_create(uint64_t parent) {
  requireOwnerThread("ps_ui_terminal_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  PSTerminalView *view = [[PSTerminalView alloc] initWithFrame:NSMakeRect(0, 0, 640, 240)];
  view.translatesAutoresizingMaskIntoConstraints = NO;
  [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                   forOrientation:NSLayoutConstraintOrientationHorizontal];
  [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                   forOrientation:NSLayoutConstraintOrientationVertical];
  [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
  [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                 forOrientation:NSLayoutConstraintOrientationVertical];

  const uint64_t handle = createControl(ControlInfo::Kind::Terminal, view);
  auto session = std::make_shared<TerminalSession>();
  session->handle = handle;
  session->view = view;
  std::weak_ptr<TerminalSession> weakSess = session;

  view.handle = handle;
  view.screen = &session->screen;
  view.isRunningQuery = [weakSess]() {
    auto s = weakSess.lock();
    return s && s->running;
  };
  view.inputSink = [weakSess](std::string_view bytes) {
    if (auto s = weakSess.lock()) {
      writeSessionBytes(s, bytes);
    }
  };
  view.resizeSink = [weakSess](int rows, int cols, NSSize pxSize) {
    auto s = weakSess.lock();
    if (s && s->running && s->pty && s->pty->fd >= 0) {
      struct winsize ws{};
      ws.ws_row = static_cast<unsigned short>(rows);
      ws.ws_col = static_cast<unsigned short>(cols);
      ws.ws_xpixel = static_cast<unsigned short>(std::max<CGFloat>(0.0, pxSize.width));
      ws.ws_ypixel = static_cast<unsigned short>(std::max<CGFloat>(0.0, pxSize.height));
      (void)::ioctl(s->pty->fd, TIOCSWINSZ, &ws);
      if (s->pid > 0) {
        (void)::kill(-s->pid, SIGWINCH);
      }
    }
  };

  terminalSessions()[handle] = std::move(session);
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_terminal_destroy(uint64_t terminal) {
  requireOwnerThread("ps_ui_terminal_destroy");
  ControlInfo *info = controlOfKind(terminal, ControlInfo::Kind::Terminal);
  if (info == nullptr) {
    return false;
  }
  State &s = state();
  if (auto sessIt = terminalSessions().find(terminal); sessIt != terminalSessions().end()) {
    if (PSTerminalView *tv = sessIt->second->view; tv != nil) {
      tv.screen = nullptr;
      tv.inputSink = nullptr;
      tv.resizeSink = nullptr;
      tv.isRunningQuery = nullptr;
    }
    stopSession(sessIt->second, false);
    terminalSessions().erase(sessIt);
  }

  NSView *view = info->view;
  if (auto watchIt = s.watches.find(terminal); watchIt != s.watches.end()) {
    if (view != nil && watchIt->second.area != nil) {
      [view removeTrackingArea:watchIt->second.area];
    }
    s.watches.erase(watchIt);
  }
  if (s.pressWidget == terminal) {
    s.pressWidget = 0;
  }
  if (s.keyProbe == terminal) {
    s.keyProbe = 0;
  }
  for (auto it = s.keysPassed.begin(); it != s.keysPassed.end();) {
    if (it->second == terminal) {
      it = s.keysPassed.erase(it);
    } else {
      ++it;
    }
  }
  if (info->parent != 0) {
    if (ControlInfo *parentCtrl = controlInfo(info->parent); parentCtrl != nullptr) {
      if (parentCtrl->slotChild == terminal) {
        parentCtrl->slotChild = 0;
      }
      if ([parentCtrl->view isKindOfClass:[NSStackView class]]) {
        [(NSStackView *)parentCtrl->view removeArrangedSubview:view];
      } else if ([parentCtrl->model isKindOfClass:[NSStackView class]]) {
        [(NSStackView *)parentCtrl->model removeArrangedSubview:view];
      }
    }
  }
  for (auto it = s.windowContent.begin(); it != s.windowContent.end();) {
    if (it->second == terminal) {
      it = s.windowContent.erase(it);
    } else {
      ++it;
    }
  }
  if (view != nil) {
    if (view.window != nil && view.window.firstResponder == view) {
      [view.window makeFirstResponder:nil];
    }
    [view removeFromSuperview];
    tag(view, 0);
  }
  s.controls.erase(terminal);
  return true;
}

bool startTerminalSession(uint64_t terminal,
                          const char *program,
                          const char *argumentsUs,
                          bool loginShellDefault,
                          const char *workingFolder,
                          const char *environmentUs) {
  auto session = findSession(terminal);
  if (!session) {
    return false;
  }

  std::string exe = (program != nullptr && *program != '\0') ? program : "";
  if (exe.empty()) {
    const char *envShell = std::getenv("SHELL");
    exe = (envShell != nullptr && *envShell != '\0' && ::access(envShell, X_OK) == 0) ? envShell
                                                                                      : "/bin/zsh";
  }
  if (exe.find('/') != std::string::npos && ::access(exe.c_str(), X_OK) != 0) {
    return false;
  }

  const std::string cwd = (workingFolder != nullptr) ? workingFolder : "";
  if (!cwd.empty() && (!primec::ui::isFolderPath(cwd) || ::access(cwd.c_str(), R_OK | X_OK) != 0)) {
    return false;
  }

  if (session->running) {
    stopSession(session, false);
  }

  int rows = TerminalScreen::kDefaultRows;
  int cols = TerminalScreen::kDefaultCols;
  NSSize pxSize = NSMakeSize(640, 240);
  if (PSTerminalView *view = session->view; view != nil) {
    pxSize = view.bounds.size;
    [view computeGridRows:&rows cols:&cols forSize:pxSize];
    view.scrollOffset = 0;
    [view clearSelection];
  }
  session->screen.resize(rows, cols);
  (void)session->screen.takePendingResponses();

  struct winsize ws{};
  ws.ws_row = static_cast<unsigned short>(rows);
  ws.ws_col = static_cast<unsigned short>(cols);
  ws.ws_xpixel = static_cast<unsigned short>(std::max<CGFloat>(0.0, pxSize.width));
  ws.ws_ypixel = static_cast<unsigned short>(std::max<CGFloat>(0.0, pxSize.height));

  int masterFd = -1;
  int slaveFd = -1;
  if (::openpty(&masterFd, &slaveFd, nullptr, nullptr, &ws) != 0) {
    return false;
  }

  struct termios tio{};
  if (::tcgetattr(slaveFd, &tio) == 0) {
#ifdef IUTF8
    tio.c_iflag |= IUTF8;
#endif
    (void)::tcsetattr(slaveFd, TCSANOW, &tio);
  }

  const int fl = ::fcntl(masterFd, F_GETFL);
  if (::fcntl(masterFd, F_SETFD, FD_CLOEXEC) != 0 || fl < 0 ||
      ::fcntl(masterFd, F_SETFL, fl | O_NONBLOCK) != 0) {
    ::close(masterFd);
    ::close(slaveFd);
    return false;
  }

  int errPipe[2] = {-1, -1};
  if (::pipe(errPipe) != 0) {
    ::close(masterFd);
    ::close(slaveFd);
    return false;
  }
  (void)::fcntl(errPipe[0], F_SETFD, FD_CLOEXEC);
  (void)::fcntl(errPipe[1], F_SETFD, FD_CLOEXEC);

  std::vector<std::string> argsStorage;
  argsStorage.push_back(exe);
  if (argumentsUs != nullptr && *argumentsUs != '\0') {
    for (std::string &extra : splitUs(argumentsUs)) {
      argsStorage.push_back(std::move(extra));
    }
  } else if (loginShellDefault && isKnownShellBasename(exe)) {
    argsStorage.emplace_back("-l");
  }
  std::vector<char *> argv;
  for (std::string &arg : argsStorage) {
    argv.push_back(arg.data());
  }
  argv.push_back(nullptr);

  std::vector<std::string> envStorage = buildPtyEnvironment(environmentUs);
  std::vector<char *> envp;
  for (std::string &line : envStorage) {
    envp.push_back(line.data());
  }
  envp.push_back(nullptr);

  const int maxFd = std::min<int>(4096, std::max<int>(64, static_cast<int>(::sysconf(_SC_OPEN_MAX))));
  const pid_t pid = ::fork();
  if (pid < 0) {
    ::close(errPipe[0]);
    ::close(errPipe[1]);
    ::close(masterFd);
    ::close(slaveFd);
    return false;
  }

  if (pid == 0) {
    ::close(masterFd);
    ::close(errPipe[0]);
    static constexpr int kResetSignals[] = {SIGINT,  SIGQUIT, SIGTERM, SIGHUP,  SIGPIPE,
                                            SIGCHLD, SIGWINCH, SIGTSTP, SIGTTIN, SIGTTOU};
    for (int sig : kResetSignals) {
      std::signal(sig, SIG_DFL);
    }
    sigset_t emptySet;
    sigemptyset(&emptySet);
    (void)::sigprocmask(SIG_SETMASK, &emptySet, nullptr);

    if (::setsid() < 0) {
      const int err = errno;
      (void)::write(errPipe[1], &err, sizeof(err));
      _exit(126);
    }
    (void)::ioctl(slaveFd, TIOCSCTTY, 0);
    if (::dup2(slaveFd, STDIN_FILENO) < 0 || ::dup2(slaveFd, STDOUT_FILENO) < 0 ||
        ::dup2(slaveFd, STDERR_FILENO) < 0) {
      const int err = errno;
      (void)::write(errPipe[1], &err, sizeof(err));
      _exit(126);
    }
    if (slaveFd > STDERR_FILENO) {
      ::close(slaveFd);
    }
    for (int fd = 3; fd < maxFd; ++fd) {
      if (fd != errPipe[1]) {
        ::close(fd);
      }
    }
    if (!cwd.empty() && ::chdir(cwd.c_str()) != 0) {
      const int err = errno;
      (void)::write(errPipe[1], &err, sizeof(err));
      _exit(126);
    }
    environ = envp.data();
    *_NSGetEnviron() = envp.data();
    ::execvp(argv[0], argv.data());
    const int err = errno;
    (void)::write(errPipe[1], &err, sizeof(err));
    _exit(127);
  }

  ::close(slaveFd);
  ::close(errPipe[1]);

  int childErr = 0;
  ssize_t errBytes = 0;
  do {
    errBytes = ::read(errPipe[0], &childErr, sizeof(childErr));
  } while (errBytes < 0 && errno == EINTR);
  ::close(errPipe[0]);

  if (errBytes > 0) {
    int st = 0;
    while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    ::close(masterFd);
    return false;
  }

  auto heldPty = std::make_shared<PtyMasterFd>(masterFd);
  ++session->generation;
  const uint64_t gen = session->generation;
  session->pty = heldPty;
  session->pid = pid;
  session->running = true;
  session->pendingInput.clear();
  session->lastOutputAt = std::chrono::steady_clock::now();

  std::weak_ptr<TerminalSession> weakSess = session;
  dispatch_source_t rs =
      dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, static_cast<uintptr_t>(masterFd), 0,
                             dispatch_get_main_queue());
  dispatch_source_set_event_handler(rs, ^{
    auto s = weakSess.lock();
    if (!s || !s->running || s->generation != gen) {
      return;
    }
    bool sawEof = false;
    drainSessionOutput(s, &sawEof);
    if (sawEof) {
      completeChildExit(s, gen);
    }
  });
  dispatch_source_set_cancel_handler(rs, ^{
    (void)heldPty;
  });

  dispatch_source_t ps = dispatch_source_create(
      DISPATCH_SOURCE_TYPE_PROC, static_cast<uintptr_t>(pid), DISPATCH_PROC_EXIT,
      dispatch_get_main_queue());
  if (ps != nil) {
    dispatch_source_set_event_handler(ps, ^{
      auto s = weakSess.lock();
      if (s && s->running && s->generation == gen) {
        completeChildExit(s, gen);
      }
    });
    session->procSource = ps;
    dispatch_resume(ps);
  }

  session->readSource = rs;
  dispatch_resume(rs);
  if (PSTerminalView *view = session->view; view != nil) {
    view.needsDisplay = YES;
  }
  return true;
}

bool ps_ui_terminal_start(uint64_t terminal,
                          const char *shellProgram,
                          const char *workingFolder,
                          const char *environmentUs) {
  requireOwnerThread("ps_ui_terminal_start");
  return startTerminalSession(terminal, shellProgram, nullptr, true, workingFolder, environmentUs);
}

bool ps_ui_terminal_start_ex(uint64_t terminal,
                             const char *program,
                             const char *argumentsUs,
                             const char *workingFolder,
                             const char *environmentUs) {
  requireOwnerThread("ps_ui_terminal_start_ex");
  const bool progEmpty = (program == nullptr || *program == '\0');
  return startTerminalSession(terminal, program, argumentsUs, progEmpty, workingFolder, environmentUs);
}

bool ps_ui_terminal_write(uint64_t terminal, const char *data) {
  requireOwnerThread("ps_ui_terminal_write");
  if (data == nullptr) {
    return false;
  }
  return writeSessionBytes(findSession(terminal), data);
}

bool ps_ui_terminal_clear(uint64_t terminal) {
  requireOwnerThread("ps_ui_terminal_clear");
  auto session = findSession(terminal);
  if (!session) {
    return false;
  }
  session->screen.clear(session->running);
  if (PSTerminalView *view = session->view; view != nil) {
    view.scrollOffset = 0;
    [view clearSelection];
    view.needsDisplay = YES;
  }
  return true;
}

bool ps_ui_terminal_stop(uint64_t terminal) {
  requireOwnerThread("ps_ui_terminal_stop");
  auto session = findSession(terminal);
  if (!session || !session->running) {
    return false;
  }
  stopSession(session, false);
  if (PSTerminalView *view = session->view; view != nil) {
    view.needsDisplay = YES;
  }
  return true;
}

bool ps_ui_terminal_is_running(uint64_t terminal) {
  requireOwnerThread("ps_ui_terminal_is_running");
  auto session = findSession(terminal);
  return session && session->running;
}

const char *ps_ui_terminal_get_text(uint64_t terminal) {
  requireOwnerThread("ps_ui_terminal_get_text");
  State &s = state();
  auto session = findSession(terminal);
  s.returnedText = session ? session->screen.getText() : std::string();
  return s.returnedText.c_str();
}

int32_t ps_ui_terminal_idle_ms(uint64_t terminal) {
  requireOwnerThread("ps_ui_terminal_idle_ms");
  auto session = findSession(terminal);
  if (!session || !session->running) {
    return -1;
  }
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - session->lastOutputAt)
                           .count();
  const auto clamped =
      std::clamp<long long>(elapsed, 0, std::numeric_limits<int32_t>::max());
  return static_cast<int32_t>(clamped);
}

} // extern "C"
