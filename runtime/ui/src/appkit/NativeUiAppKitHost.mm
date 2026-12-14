// Host integration for the AppKit backend: folder watches, child processes,
// folder trees, development displays, and script output panes.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitDisplay.h"
#include "NativeUiAppKitMemoryReport.h"
#include "NativeUiAppKitTree.h"
#include "primec/ui/ProcessProgram.h"

#include <cstring>

namespace primec::ui::appkit::detail {

namespace {

// On the main thread: the event of a process that is still the program's goes to the queue; one of a stopped process is
// dropped (its output is given back to the host, which has dropped it already).
void deliverProcessEvent(const primec::ui::ProcessEvent &processEvent) {
  State &s = state();
  if (s.processes.count(processEvent.process) == 0) {
    return;
  }
  PendingEvent event;
  event.widget = processEvent.process;
  if (processEvent.kind == primec::ui::ProcessEvent::Kind::Output) {
    event.kind = PS_UI_EVENT_PROCESS_OUTPUT;
    event.text = processEvent.text;
    event.processStream = static_cast<int32_t>(processEvent.stream);
  } else {
    event.kind = PS_UI_EVENT_PROCESS_EXIT;
    event.processStatus = processEvent.status;
    event.processTimedOut = processEvent.timedOut;
  }
  s.pending.push_back(std::move(event));
  wakeEventLoop();
}

uint64_t addDisplayNodeImpl(uint64_t display,
                            uint64_t parent,
                            primec::ui::appkit::DisplayNodeKind kind,
                            int32_t x,
                            int32_t y,
                            int32_t width,
                            int32_t height,
                            const char *color,
                            const char *text) {
  if (!usable() || !primec::ui::appkit::displayExists(display)) {
    return 0;
  }
  const uint64_t node = state().nextHandle++;
  return primec::ui::appkit::addDisplayNode(display,
                                            node,
                                            parent,
                                            kind,
                                            x,
                                            y,
                                            width,
                                            height,
                                            color != nullptr ? color : "",
                                            text != nullptr ? text : "")
             ? node
             : 0;
}

NSTextView *outputView(uint64_t window) {
  State &s = state();
  const auto it = s.outputViews.find(window);
  return it != s.outputViews.end() ? it->second : nil;
}

// The pane: a read-only monospaced text view under the window's content, in a split view with a horizontal divider.
bool showOutputPane(uint64_t window) {
  State &s = state();
  NSWindow *w = liveWindow(window);
  if (w == nil) {
    return false;
  }
  if (s.outputSplits.count(window) != 0) {
    return true;
  }
  NSView *main = primec::ui::appkit::windowBody(window, w);
  if (main == nil) {
    return false;
  }
  NSRect frame = main.frame;
  NSTextView *view = outputView(window);
  if (view == nil) {
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, frame.size.width, 120)];
    scroll.hasVerticalScroller = YES;
    scroll.autohidesScrollers = YES;
    scroll.borderType = NSNoBorder;
    view = [[NSTextView alloc] initWithFrame:scroll.bounds];
    view.editable = NO;
    view.selectable = YES;
    view.richText = NO;
    view.font = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightRegular];
    view.textColor = NSColor.textColor;
    view.backgroundColor = NSColor.textBackgroundColor;
    view.textContainerInset = NSMakeSize(8, 6);
    view.autoresizingMask = NSViewWidthSizable;
    view.verticallyResizable = YES;
    view.horizontallyResizable = NO;
    view.textContainer.widthTracksTextView = YES;
    scroll.documentView = view;
    s.outputViews[window] = view;
  }
  NSScrollView *scroll = view.enclosingScrollView;
  NSSplitView *split = [[NSSplitView alloc] initWithFrame:frame];
  split.vertical = NO;
  split.dividerStyle = NSSplitViewDividerStyleThin;
  split.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  primec::ui::appkit::setWindowBody(window, w, split);
  [main removeFromSuperview];
  [split addSubview:main];
  [split addSubview:scroll];
  [split adjustSubviews];
  [split setPosition:frame.size.height * 0.68 ofDividerAtIndex:0];
  s.outputSplits[window] = split;
  s.outputMains[window] = main;
  return true;
}

void appendOutput(uint64_t window, NSString *text) {
  NSTextView *view = outputView(window);
  if (view == nil || text.length == 0) {
    return;
  }
  NSDictionary *attributes = @{
    NSFontAttributeName : view.font,
    NSForegroundColorAttributeName : NSColor.textColor,
  };
  [view.textStorage appendAttributedString:[[NSAttributedString alloc] initWithString:text attributes:attributes]];
  [view scrollRangeToVisible:NSMakeRange(view.string.length, 0)];
}

// What a worker thread tells the main thread about a run: output text, or its end.
struct ScriptCallbackContext {
  uint64_t window = 0;
  uint64_t token = 0;
};

void scriptOutput(int, const char *chunk, size_t size, void *user) {
  const auto *context = static_cast<ScriptCallbackContext *>(user);
  NSString *text = [[NSString alloc] initWithBytes:chunk length:size encoding:NSUTF8StringEncoding];
  if (text == nil) {
    text = [[NSString alloc] initWithBytes:chunk length:size encoding:NSISOLatin1StringEncoding];
  }
  const uint64_t window = context->window;
  const uint64_t token = context->token;
  dispatch_async(dispatch_get_main_queue(), ^{
    const auto it = state().scripts.find(window);
    if (it != state().scripts.end() && it->second.token == token) {
      appendOutput(window, text);
    }
  });
  wakeEventLoop();
}

void scriptFinished(int, int, void *user) {
  const auto *context = static_cast<ScriptCallbackContext *>(user);
  const uint64_t window = context->window;
  const uint64_t token = context->token;
  dispatch_async(dispatch_get_main_queue(), ^{
    State &s = state();
    const auto it = s.scripts.find(window);
    if (it == s.scripts.end() || it->second.token != token) {
      return;
    }
    const int32_t command = it->second.endCommand;
    releaseWindowScript(window); // the worker is done: this only joins it
    enqueue(PS_UI_EVENT_COMMAND, window, 0, command);
  });
  wakeEventLoop();
}

} // namespace

// The program took an event off the queue: output it has read lets the process write more, and an ended process is
// forgotten.
void noteProcessEventTaken(const PendingEvent &event) {
  State &s = state();
  if (event.kind == PS_UI_EVENT_PROCESS_OUTPUT && s.processHost != nullptr) {
    s.processHost->acknowledge(event.widget, event.text.size());
  } else if (event.kind == PS_UI_EVENT_PROCESS_EXIT) {
    s.processes.erase(event.widget);
  }
}

void releaseWindowScript(uint64_t window) {
  State &s = state();
  const auto it = s.scripts.find(window);
  if (it == s.scripts.end()) {
    return;
  }
  PsScriptRun *run = it->second.run;
  void *context = it->second.context;
  s.scripts.erase(it);
  if (run != nullptr) {
    ps_script_release(run); // ends the script's process and joins its worker
  }
  delete static_cast<ScriptCallbackContext *>(context);
}

void hideOutputPane(uint64_t window) {
  State &s = state();
  const auto split = s.outputSplits.find(window);
  NSWindow *w = liveWindow(window);
  if (split == s.outputSplits.end() || w == nil) {
    return;
  }
  NSView *main = s.outputMains[window];
  NSRect frame = split->second.frame;
  [main removeFromSuperview];
  main.frame = frame;
  main.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  primec::ui::appkit::setWindowBody(window, w, main);
  s.outputSplits.erase(window);
  s.outputMains.erase(window);
}

} // namespace primec::ui::appkit::detail

using namespace primec::ui::appkit::detail;

extern "C" {

// Folders (PS_UI_FEATURE_FOLDER_WATCH). A watch exists only after the program asks for it; each is one FSEvents stream
// (NativeUiAppKitFolderWatch.mm) whose changes are queued as events and wake the wait.
uint64_t ps_ui_folder_watch(const char *path) {
  requireOwnerThread("ps_ui_folder_watch");
  State &s = state();
  if (!usable() || path == nullptr || *path == '\0') {
    return 0;
  }
  const uint64_t watch = s.nextHandle++;
  auto watcher = std::make_unique<primec::ui::appkit::FolderWatcher>();
  const bool started = watcher->start(
      path, [watch](primec::ui::appkit::FolderChangeKind kind, const std::string &item) {
        PendingEvent event;
        event.kind = PS_UI_EVENT_FOLDER_CHANGED;
        event.widget = watch;
        event.folderChange = static_cast<int32_t>(kind);
        event.text = item;
        state().pending.push_back(std::move(event));
        wakeEventLoop();
      });
  if (!started) {
    return 0;
  }
  s.folderWatches[watch] = std::move(watcher);
  return watch;
}

bool ps_ui_folder_unwatch(uint64_t watch) {
  requireOwnerThread("ps_ui_folder_unwatch");
  State &s = state();
  const auto found = s.folderWatches.find(watch);
  if (!usable() || found == s.folderWatches.end()) {
    return false;
  }
  found->second->stop();
  s.folderWatches.erase(found);
  std::erase_if(s.pending, [watch](const PendingEvent &event) {
    return event.kind == PS_UI_EVENT_FOLDER_CHANGED && event.widget == watch;
  });
  return true;
}

int32_t ps_ui_event_folder_change(void) {
  requireOwnerThread("ps_ui_event_folder_change");
  return usable() && state().current.kind == PS_UI_EVENT_FOLDER_CHANGED
             ? state().current.folderChange
             : 0;
}

// Processes (PS_UI_FEATURE_PROCESS). Nothing exists until the program starts one: then a ProcessHost runs each child with a
// thread of its own that reads its output and writes its input (ProcessHost.cpp), and hands every event over to the main
// thread, where it is queued like any other and wakes the wait.
uint64_t ps_ui_process_start(const char *program, const char *arguments, const char *workingFolder, int32_t timeoutMs) {
  requireOwnerThread("ps_ui_process_start");
  State &s = state();
  if (!usable() || program == nullptr || *program == '\0' || timeoutMs < 0) {
    return 0;
  }
  primec::ui::ProcessOptions options;
  options.program = primec::ui::locateProgram(program);
  if (options.program.empty()) {
    s.lastError = std::string("the program was not found: ") + program;
    return 0;
  }
  for (size_t from = 0; arguments != nullptr && arguments[from] != '\0';) {
    const char *end = std::strchr(arguments + from, '\n');
    const size_t length = end != nullptr ? static_cast<size_t>(end - (arguments + from)) : std::strlen(arguments + from);
    options.arguments.emplace_back(arguments + from, length);
    from += length + (end != nullptr ? 1 : 0);
  }
  options.workingFolder = workingFolder != nullptr ? workingFolder : "";
  options.timeout = std::chrono::milliseconds(timeoutMs);
  if (std::getenv("PRIMESTRUCT_STDLIB") == nullptr) {
    const std::string stdlib = primec::ui::bundledStdlibFolder();
    if (!stdlib.empty()) {
      options.environment.emplace_back("PRIMESTRUCT_STDLIB", stdlib);
    }
  }
  if (s.processHost == nullptr) {
    s.processHost = std::make_unique<primec::ui::ProcessHost>([](primec::ui::ProcessEvent &&event) {
      // On the process's thread: hand the event to the main thread.
      auto shared = std::make_shared<primec::ui::ProcessEvent>(std::move(event));
      dispatch_async(dispatch_get_main_queue(), ^{
        deliverProcessEvent(*shared);
      });
      wakeEventLoop();
    });
  }
  const uint64_t process = s.nextHandle++;
  std::string error;
  if (!s.processHost->start(process, options, error)) {
    s.lastError = error;
    return 0;
  }
  s.processes.insert(process);
  return process;
}

uint64_t ps_ui_process_start_ex(const char *program,
                                const char *arguments,
                                const char *environment,
                                const char *workingFolder,
                                int32_t timeoutMs) {
  requireOwnerThread("ps_ui_process_start_ex");
  State &s = state();
  if (!usable() || program == nullptr || *program == '\0' || timeoutMs < 0) {
    return 0;
  }
  primec::ui::ProcessOptions options;
  options.program = primec::ui::locateProgram(program);
  if (options.program.empty()) {
    // Allow bare names to resolve via $PATH (posix_spawnp) in ProcessHost.
    if (std::strchr(program, '/') == nullptr) {
      options.program = program;
    } else {
      s.lastError = std::string("the program was not found: ") + program;
      return 0;
    }
  }
  if (arguments != nullptr && *arguments != '\0') {
    for (size_t from = 0;;) {
      const char *end = std::strchr(arguments + from, '\x1f');
      const size_t length =
          end != nullptr ? static_cast<size_t>(end - (arguments + from)) : std::strlen(arguments + from);
      options.arguments.emplace_back(arguments + from, length);
      if (end == nullptr) {
        break;
      }
      from += length + 1;
    }
  }
  if (environment != nullptr && *environment != '\0') {
    for (size_t from = 0;;) {
      const char *end = std::strchr(environment + from, '\x1f');
      const size_t length =
          end != nullptr ? static_cast<size_t>(end - (environment + from)) : std::strlen(environment + from);
      const std::string_view entry(environment + from, length);
      const size_t eq = entry.find('=');
      if (eq != std::string_view::npos && eq > 0) {
        options.environment.emplace_back(std::string(entry.substr(0, eq)), std::string(entry.substr(eq + 1)));
      }
      if (end == nullptr) {
        break;
      }
      from += length + 1;
    }
  }
  options.workingFolder = workingFolder != nullptr ? workingFolder : "";
  options.timeout = std::chrono::milliseconds(timeoutMs);
  if (std::getenv("PRIMESTRUCT_STDLIB") == nullptr) {
    const std::string stdlib = primec::ui::bundledStdlibFolder();
    if (!stdlib.empty()) {
      bool hasStdlibOverride = false;
      for (const auto &item : options.environment) {
        if (item.first == "PRIMESTRUCT_STDLIB") {
          hasStdlibOverride = true;
          break;
        }
      }
      if (!hasStdlibOverride) {
        options.environment.emplace_back("PRIMESTRUCT_STDLIB", stdlib);
      }
    }
  }
  if (s.processHost == nullptr) {
    s.processHost = std::make_unique<primec::ui::ProcessHost>([](primec::ui::ProcessEvent &&event) {
      // On the process's thread: hand the event to the main thread.
      auto shared = std::make_shared<primec::ui::ProcessEvent>(std::move(event));
      dispatch_async(dispatch_get_main_queue(), ^{
        deliverProcessEvent(*shared);
      });
      wakeEventLoop();
    });
  }
  const uint64_t process = s.nextHandle++;
  std::string error;
  if (!s.processHost->start(process, options, error)) {
    s.lastError = error;
    return 0;
  }
  s.processes.insert(process);
  return process;
}

int32_t ps_ui_process_pid(uint64_t process) {
  requireOwnerThread("ps_ui_process_pid");
  State &s = state();
  if (!usable() || s.processHost == nullptr || s.processes.count(process) == 0) {
    return 0;
  }
  return s.processHost->pid(process);
}

bool ps_ui_process_write(uint64_t process, const char *text) {
  requireOwnerThread("ps_ui_process_write");
  State &s = state();
  return usable() && text != nullptr && s.processes.count(process) != 0 && s.processHost->write(process, text);
}

bool ps_ui_process_close_input(uint64_t process) {
  requireOwnerThread("ps_ui_process_close_input");
  State &s = state();
  return usable() && s.processes.count(process) != 0 && s.processHost->closeInput(process);
}

bool ps_ui_process_stop(uint64_t process) {
  requireOwnerThread("ps_ui_process_stop");
  State &s = state();
  if (!usable() || s.processes.erase(process) == 0) {
    return false;
  }
  s.processHost->stop(process);
  std::erase_if(s.pending, [process](const PendingEvent &event) {
    return (event.kind == PS_UI_EVENT_PROCESS_OUTPUT || event.kind == PS_UI_EVENT_PROCESS_EXIT) &&
           event.widget == process;
  });
  return true;
}

int32_t ps_ui_event_process_stream(void) {
  requireOwnerThread("ps_ui_event_process_stream");
  return usable() && state().current.kind == PS_UI_EVENT_PROCESS_OUTPUT ? state().current.processStream : 0;
}

int32_t ps_ui_event_process_status(void) {
  requireOwnerThread("ps_ui_event_process_status");
  return usable() && state().current.kind == PS_UI_EVENT_PROCESS_EXIT ? state().current.processStatus : 0;
}

bool ps_ui_event_process_timed_out(void) {
  requireOwnerThread("ps_ui_event_process_timed_out");
  return usable() && state().current.kind == PS_UI_EVENT_PROCESS_EXIT && state().current.processTimedOut;
}

// Folder trees (PS_UI_FEATURE_FOLDER_TREE). Nothing of them (the outline views, the file icons, the folder listings) exists
// until the program makes its first tree (NativeUiAppKitTree.mm); the user's choice of a file becomes an event.
uint64_t ps_ui_tree_create(void) {
  requireOwnerThread("ps_ui_tree_create");
  primec::ui::appkit::MemoryPhase memoryPhase("tree");
  if (!usable()) {
    return 0;
  }
  const uint64_t tree = state().nextHandle++;
  primec::ui::appkit::setTreeFileSink([](uint64_t chosenIn, const std::string &path) {
    enqueue(PS_UI_EVENT_TREE_FILE, 0, chosenIn, 0, path);
    wakeEventLoop();
  });
  primec::ui::appkit::createTree(tree);
  return tree;
}

bool ps_ui_tree_set_root(uint64_t tree, const char *path) {
  requireOwnerThread("ps_ui_tree_set_root");
  primec::ui::appkit::MemoryPhase memoryPhase("tree");
  return usable() && path != nullptr && primec::ui::appkit::setTreeRoot(tree, path);
}

bool ps_ui_tree_item_changed(uint64_t tree, const char *path) {
  requireOwnerThread("ps_ui_tree_item_changed");
  return usable() && path != nullptr && primec::ui::appkit::treeItemChanged(tree, path);
}

bool ps_ui_tree_set_expanded(uint64_t tree, const char *path, bool expanded) {
  requireOwnerThread("ps_ui_tree_set_expanded");
  return usable() && path != nullptr && primec::ui::appkit::setTreeExpanded(tree, path, expanded);
}

bool ps_ui_window_set_sidebar(uint64_t window, uint64_t tree) {
  requireOwnerThread("ps_ui_window_set_sidebar");
  primec::ui::appkit::MemoryPhase memoryPhase("tree");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || (tree != 0 && !primec::ui::appkit::treeExists(tree))) {
    return false;
  }
  return primec::ui::appkit::setWindowSidebar(window, w, tree);
}

bool ps_ui_window_set_development_area(uint64_t window, bool shown) {
  requireOwnerThread("ps_ui_window_set_development_area");
  primec::ui::appkit::MemoryPhase memoryPhase("development_area");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  return w != nil && primec::ui::appkit::setWindowDevelopmentArea(window, w, shown);
}

// Displays (PS_UI_FEATURE_DISPLAY). Nothing of them (the scroll area, the views) exists until the program makes its first
// display (NativeUiAppKitDisplay.mm); the user's click on a box becomes an event.
uint64_t ps_ui_display_create(uint64_t window) {
  requireOwnerThread("ps_ui_display_create");
  primec::ui::appkit::MemoryPhase memoryPhase("display");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return 0;
  }
  const uint64_t existing = primec::ui::appkit::windowDisplay(window);
  if (existing != 0) {
    return existing;
  }
  primec::ui::appkit::setDisplayClickSink([](uint64_t window, uint64_t display, const std::string &id) {
    enqueue(PS_UI_EVENT_DISPLAY_CLICK, window, display, 0, id);
    wakeEventLoop();
  });
  primec::ui::appkit::setDisplayResizeSink([](uint64_t resized, uint64_t display) {
    enqueue(PS_UI_EVENT_DISPLAY_RESIZE, resized, display, 0, "");
    wakeEventLoop();
  });
  const uint64_t display = state().nextHandle++;
  return primec::ui::appkit::createDisplay(window, display) ? display : 0;
}

int32_t ps_ui_display_area_width(uint64_t display) {
  requireOwnerThread("ps_ui_display_area_width");
  return usable() ? primec::ui::appkit::displayAreaWidth(display) : 0;
}

bool ps_ui_display_clear(uint64_t display) {
  requireOwnerThread("ps_ui_display_clear");
  return usable() && primec::ui::appkit::clearDisplay(display);
}

bool ps_ui_display_set_size(uint64_t display, int32_t width, int32_t height) {
  requireOwnerThread("ps_ui_display_set_size");
  return usable() && primec::ui::appkit::setDisplaySize(display, width, height);
}

uint64_t ps_ui_display_add_box(uint64_t display,
                               uint64_t parent,
                               int32_t x,
                               int32_t y,
                               int32_t width,
                               int32_t height,
                               const char *color,
                               const char *id) {
  requireOwnerThread("ps_ui_display_add_box");
  primec::ui::appkit::MemoryPhase memoryPhase("display");
  return addDisplayNodeImpl(
      display, parent, primec::ui::appkit::DisplayNodeKind::Box, x, y, width, height, color, id);
}

uint64_t ps_ui_display_add_label(uint64_t display,
                                 uint64_t parent,
                                 int32_t x,
                                 int32_t y,
                                 int32_t width,
                                 int32_t height,
                                 const char *color,
                                 const char *text) {
  requireOwnerThread("ps_ui_display_add_label");
  primec::ui::appkit::MemoryPhase memoryPhase("display");
  return addDisplayNodeImpl(
      display, parent, primec::ui::appkit::DisplayNodeKind::Label, x, y, width, height, color, text);
}

bool ps_ui_display_set_tooltip(uint64_t display, uint64_t node, const char *text) {
  requireOwnerThread("ps_ui_display_set_tooltip");
  return usable() && text != nullptr && primec::ui::appkit::setDisplayTooltip(display, node, text);
}

uint64_t ps_ui_display_add_badge(uint64_t display,
                                 uint64_t parent,
                                 int32_t x,
                                 int32_t y,
                                 int32_t width,
                                 int32_t height,
                                 const char *color,
                                 const char *text) {
  requireOwnerThread("ps_ui_display_add_badge");
  primec::ui::appkit::MemoryPhase memoryPhase("display");
  return addDisplayNodeImpl(
      display, parent, primec::ui::appkit::DisplayNodeKind::Badge, x, y, width, height, color, text);
}

// ---- running scripts (docs/architecture/NativeUiPlan.md section 18) ----------------------------------------------------------

bool ps_ui_script_run(uint64_t window, const char *name, const char *text, int32_t endCommand) {
  requireOwnerThread("ps_ui_script_run");
  State &s = state();
  if (!usable() || liveWindow(window) == nil || s.scripts.count(window) != 0 || !showOutputPane(window)) {
    return false;
  }
  NSTextView *view = outputView(window);
  view.string = @"";
  // The stdlib the script imports from: the bundle's copy when there is one.
  std::string stdlib;
  NSString *bundled = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"stdlib"];
  BOOL isDirectory = NO;
  if ([NSFileManager.defaultManager fileExistsAtPath:bundled isDirectory:&isDirectory] && isDirectory) {
    stdlib = bundled.UTF8String;
  }
  auto *context = new ScriptCallbackContext;
  context->window = window;
  context->token = s.nextScriptToken++;
  State::ScriptSession session;
  session.endCommand = endCommand;
  session.token = context->token;
  session.context = context;
  s.scripts[window] = session;
  PsScriptRun *run = ps_script_start(name != nullptr ? name : "script.prime", text != nullptr ? text : "",
                                     stdlib.c_str(), scriptOutput, scriptFinished, context);
  if (run == nullptr) {
    s.scripts.erase(window);
    delete context;
    appendOutput(window, [NSString stringWithFormat:@"The script could not be started: %s\n", ps_script_last_error()]);
    return false;
  }
  s.scripts[window].run = run;
  return true;
}

bool ps_ui_script_stop(uint64_t window) {
  requireOwnerThread("ps_ui_script_stop");
  State &s = state();
  const auto it = usable() ? s.scripts.find(window) : s.scripts.end();
  if (it == s.scripts.end() || it->second.run == nullptr) {
    return false;
  }
  ps_script_stop(it->second.run);
  return true;
}

bool ps_ui_script_running(uint64_t window) {
  requireOwnerThread("ps_ui_script_running");
  return usable() && state().scripts.count(window) != 0;
}

bool ps_ui_window_set_output_visible(uint64_t window, bool visible) {
  requireOwnerThread("ps_ui_window_set_output_visible");
  if (!usable() || liveWindow(window) == nil) {
    return false;
  }
  if (visible) {
    return showOutputPane(window);
  }
  hideOutputPane(window);
  return true;
}

bool ps_ui_window_output_visible(uint64_t window) {
  requireOwnerThread("ps_ui_window_output_visible");
  return usable() && liveWindow(window) != nil && state().outputSplits.count(window) != 0;
}

} // extern "C"
