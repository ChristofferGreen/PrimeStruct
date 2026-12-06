// macOS (AppKit) backend of the native UI C ABI (include/primec/ui/NativeUi.h,
// docs/NativeUiPlan.md). The program owns the loop: ps_ui_wait_event pumps the
// AppKit event queue until something the program should handle happens.
//
// Startup rules (docs/NativeUiPlan.md section 1): a plain NSWindow (no
// NSDocument, no state restoration), TextKit 2 through NSTextView's default
// stack, only AppKit and Foundation (the folder watch uses FSEvents from CoreServices,
// which AppKit has loaded already, and only after ps_ui_folder_watch).
//
// Snapshot mode: when PRIMESTRUCT_UI_SNAPSHOT is set to a path, the first shown
// window is rendered into a PNG at that path once its layout has settled (no
// Screen Recording permission needed: the view hierarchy draws itself), and
// ps_ui_wait_event then reports a quit request. PRIMESTRUCT_UI_TYPE=text
// additionally types the text (with "\n" as a newline) into the first text view
// before the picture is taken, and then exits right after it, since the program
// would otherwise ask what to do with the unsaved text. PRIMESTRUCT_UI_OPEN=file
// loads a file into the first text view and highlights it (the window title
// becomes the path), and PRIMESTRUCT_UI_MENU=File pops that menu-bar menu open
// and draws its window into the picture (no Screen Recording permission needed).
// PRIMESTRUCT_UI_COMMANDS=1000000,1000000 delivers those menu command ids to the program
// first (for the editor, two New commands: two more tabs). A snapshot run's windows
// are transparent from creation, cast no shadow, take no mouse events and are parked
// past the bottom right corner of the screens, so nothing appears to the user
// (presentWindow); PRIMESTRUCT_UI_SHOW_WINDOWS=1 shows them instead, for a person
// watching a run.
//
// A snapshot run never outlives the process that started it (TODO-5823): it watches
// its parent (or the process PRIMESTRUCT_UI_WATCH_PID names, for a run that Launch
// Services started, whose parent is launchd) with a kqueue NOTE_EXIT and ends as
// soon as that process is gone, so a test driver killed at its time limit leaves no
// app behind (guardSnapshotRun). Its steps wait for events (the event queue going
// quiet, a page loaded, a report written), never for a deadline.
// PRIMESTRUCT_UI_SNAPSHOT_HOLD=1 keeps the picture from being taken (the guard's test).

#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/message.h>
#import <objc/runtime.h>

#include "primec/ui/Markdown.h"
#include "primec/ui/MarkdownPatch.h"
#include "primec/ui/MarkdownEdit.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiRecentFiles.h"
#include "primec/ui/NativeUiShortcut.h"
#include "primec/ui/NativeUiStandardItems.h"
#include "primec/ui/PendingScriptCount.h"
#include "primec/ui/ProcessHost.h"
#include "primec/ui/ProcessProgram.h"
#include "primec/ui/ScriptRunner.h"
#include "primec/ui/SyntaxHighlight.h"

#include "NativeUiAppKitFolderWatch.h"
#include "NativeUiAppKitDisplay.h"
#include "NativeUiAppKitMemoryReport.h"
#include "NativeUiAppKitPreviewPage.h"
#include "NativeUiAppKitTree.h"
#include "primec/ui/FileStamp.h"
#include "primec/ui/FolderTree.h"
#include "primec/ui/ProjectEntry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <cerrno>
#include <deque>
#include <dlfcn.h>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <sys/event.h>
#include <unistd.h>

#import <os/log.h>

// Unified-log trace of the document and styling calls, off unless PRIMESTRUCT_UI_TRACE
// is set (it names the files being opened). Read it with
// `log show --predicate 'subsystem == "com.primestruct.ui"' --info`.
#define PS_TRACE(...)                                                                         \
  do {                                                                                        \
    static const bool traceOn = std::getenv("PRIMESTRUCT_UI_TRACE") != nullptr;               \
    if (traceOn) {                                                                            \
      static os_log_t traceLog = os_log_create("com.primestruct.ui", "trace");                \
      os_log(traceLog, "%{public}s", [[NSString stringWithFormat:__VA_ARGS__] UTF8String]);   \
    }                                                                                         \
  } while (0)

namespace {

struct PendingEvent {
  std::string text; // the path of an open-file request
  int32_t kind = PS_UI_EVENT_NONE;
  uint64_t window = 0;
  uint64_t widget = 0;
  int32_t command = 0;
  int32_t folderChange = 0; // the PS_UI_FOLDER_* kind of a PS_UI_EVENT_FOLDER_CHANGED
  // The fields of a PS_UI_EVENT_PROCESS_OUTPUT (the stream) and PS_UI_EVENT_PROCESS_EXIT (how it ended).
  int32_t processStream = 0;
  int32_t processStatus = 0;
  bool processTimedOut = false;
  // The fields of a pointer or key event (PS_UI_FEATURE_INPUT_EVENTS).
  int32_t button = PS_UI_BUTTON_NONE;
  int32_t x = 0;
  int32_t y = 0;
  int32_t modifiers = 0;
  int32_t clickCount = 0;
  int32_t key = 0;
  bool repeat = false;
};

// A widget the program watches (ps_ui_widget_watch): its PS_UI_WATCH_* bits, and the tracking area that reports the
// pointer entering and leaving it, with the area's owner (an area does not retain its owner).
struct WatchInfo {
  int32_t mask = 0;
  NSTrackingArea *area = nil;
  id owner = nil;
};

// A control of a settings window or layout container (ps_ui_label_create and the others).
struct ControlInfo {
  enum class Kind {
    Label,
    CheckBox,
    Popup,
    Form,
    Tabs,
    Button,
    List,
    TextField,
    SearchField,
    Table,
    Progress,
    PaneSplit,
    Pane,
    VStack,
    HStack,
    Spacer,
    Divider,
    ScrollView,
    RichList,
    SegmentedBar,
    TextArea
  } kind = Kind::Label;
  NSView *view = nil;
  id model = nil; // a list's/table's/rich-list's model, scroll view's document stack, or text delegate
  uint64_t parent = 0;
  uint64_t ownerWindow = 0;
  bool vertical = false;
  int32_t labelStyle = 0;
};

// A toolbar (ps_ui_toolbar_create): its items in order; each window it is set on gets an NSToolbar built from it.
struct ToolbarItemDesc {
  enum class Kind { Button, Segments, Menu, Separator } kind = Kind::Button;
  std::string title;
  std::string symbol;
  int32_t id = 0; // a button's command, a segmented control's first command
  std::vector<std::string> segments;
  uint64_t menu = 0;
};

struct ToolbarDesc {
  std::vector<ToolbarItemDesc> items;
};

struct State {
  bool initialized = false;
  bool quitting = false;
  std::thread::id owner;
  uint64_t nextHandle = 1;
  std::unordered_map<uint64_t, NSWindow *> windows;
  std::unordered_map<uint64_t, uint64_t> activeSheets; // parentWindow -> sheetWindow
  std::unordered_map<uint64_t, uint64_t> windowContent;
  std::unordered_map<uint64_t, std::string> windowPaths;
  std::unordered_map<uint64_t, std::string> windowTitles; // the full title each window was given
  // The markdown preview (ps_ui_window_set_preview): a split view of the text view and a web view per
  // window. WebKit is loaded when the first preview turns on and is never linked.
  std::unordered_map<uint64_t, bool> previews;
  std::unordered_map<uint64_t, NSSplitView *> previewSplits;
  std::unordered_map<uint64_t, NSView *> previewWebs;
  std::unordered_map<uint64_t, bool> previewLoading;
  std::unordered_map<uint64_t, bool> previewShellLoaded; // the page's document has loaded: edits replace its body
  std::unordered_map<uint64_t, bool> previewLoadInFlight; // a full load was started and has not ended
  std::unordered_map<uint64_t, bool> previewRerender; // an edit arrived during that load: it is applied when the load ends
  std::unordered_map<uint64_t, std::vector<std::string>> previewBlocks; // the top-level blocks of the body the page shows
  std::unordered_map<uint64_t, int> previewNavigations;  // navigations the delegate saw (a snapshot report)
  std::unordered_map<uint64_t, id> previewNavigation; // the navigation of the page loaded last (older ones are superseded)
  std::unordered_map<uint64_t, double> previewKeepY; // where an independent page was before it reloaded
  std::unordered_map<uint64_t, int> previewScriptsPending; // scripts sent to the page that have not answered
  std::unordered_map<uint64_t, double> previewFraction;    // the source line both views were last put at
  std::unordered_map<uint64_t, bool> previewSyncing;       // the page is moving the text view right now
  std::unordered_map<uint64_t, id> previewObservers;       // the observer of the text view's scrolling
  id previewEventMonitor = nil;                            // sees the events that scroll a page
  int32_t previewScrollMode = PS_UI_SCROLL_BLOCKS;         // how the source and the page scroll together
  std::unordered_map<uint64_t, bool> previewRefreshPending;
  std::unordered_map<uint64_t, int32_t> previewModes; // PS_UI_PREVIEW_* of the windows whose preview is on
  // A tab behind the selected one gets its preview's web view and its toolbar when it is first shown (TODO-5754):
  // until then its split view holds a placeholder where the page goes, and the toolbar waits here.
  std::unordered_map<uint64_t, NSView *> previewPlaceholders;
  std::unordered_map<uint64_t, uint64_t> pendingToolbars;
  // Running scripts (ps_ui_script_run) and the output pane under the window's content.
  struct ScriptSession {
    PsScriptRun *run = nullptr;
    int32_t endCommand = 0;
    uint64_t token = 0; // tells a late callback of an earlier run from this one's
    void *context = nullptr; // what the worker's callbacks were given; freed once the worker is joined
  };
  std::unordered_map<uint64_t, ScriptSession> scripts;
  uint64_t nextScriptToken = 1;
  std::unordered_map<uint64_t, NSSplitView *> outputSplits; // the split view that holds the content and the pane
  std::unordered_map<uint64_t, NSView *> outputMains;       // the content the pane sits under
  std::unordered_map<uint64_t, NSTextView *> outputViews;
  std::unordered_map<uint64_t, ToolbarDesc> toolbarDescs;
  std::unordered_map<uint64_t, NSToolbar *> windowToolbars; // the NSToolbar of a window
  std::unordered_map<uint64_t, int32_t> toolbarSelected;    // the selected segment's command per window (items are built lazily)
  std::unordered_set<uint64_t> markdownEditingViews;      // text views where Tab moves between table cells
  std::unordered_set<int32_t> disabledMenuItems; // command ids of items ps_ui_menu_set_enabled turned off
  std::unordered_set<int32_t> previewMenuItems; // command ids whose check mark follows the active preview
  std::unordered_map<uint64_t, ControlInfo> controls;
  std::unordered_map<uint64_t, double> fontPoints; // the size set with ps_ui_text_view_set_font_size
  std::unordered_map<uint64_t, NSTextView *> textViews;
  std::unordered_map<uint64_t, NSFont *> baseFonts;
  // A text view does not retain its scroll view, so the maps do.
  std::unordered_map<uint64_t, NSScrollView *> scrollViews;
  std::unordered_map<uint64_t, NSMenu *> menus;
  std::unordered_map<uint64_t, bool> modified;
  // PRIMESTRUCT_UI_PREFS=key=1,other=0 (and every snapshot run) answers preferences from this map
  // and never reads or writes the user's defaults.
  bool prefOverridesActive = false;
  std::unordered_map<std::string, int32_t> intOverrides;
  std::unordered_map<std::string, std::vector<std::string>> listOverrides;
  std::vector<std::string> recentOverride; // the recent files while the overrides are active
  std::unordered_map<std::string, bool> prefOverrides;
  std::deque<PendingEvent> pending;
  PendingEvent current;
  // The folders the program watches (ps_ui_folder_watch), by watch; empty until it asks for the first.
  std::unordered_map<uint64_t, std::unique_ptr<primec::ui::appkit::FolderWatcher>> folderWatches;
  // The processes the program started (ps_ui_process_start) and the host that runs them; none until the first start.
  std::unique_ptr<primec::ui::ProcessHost> processHost;
  std::unordered_set<uint64_t> processes;
  // The file each text view last read or wrote and how it looked then (ps_ui_text_view_changed_on_disk).
  struct DiskRecord {
    std::string path;
    primec::ui::FileStamp stamp;
  };
  std::unordered_map<uint64_t, DiskRecord> diskRecords;
  // Pointer and key events: nothing below is touched until the program watches a widget.
  std::unordered_map<uint64_t, WatchInfo> watches;
  uint64_t pressWidget = 0;  // the watched widget a pointer button went down on, until it comes up
  int32_t pressButton = PS_UI_BUTTON_NONE;
  uint64_t keyProbe = 0;     // the watched text view a key down is being handed to
  bool keyProbeUnconsumed = false; // the text view had no use for that key
  std::unordered_map<unsigned short, uint64_t> keysPassed; // key code -> the widget whose handler saw it go down
  std::string returnedText;
  std::string lastError;
  bool panelChosen = false;
  std::string snapshotPath;
  std::string snapshotTypeText;
  std::string snapshotOpenPath;
  std::string snapshotMenu;
  std::string snapshotScroll; // PRIMESTRUCT_UI_SCROLL=text:1 or preview:1: scroll one view, the other follows
  bool snapshotScrolled = false;
  std::string snapshotClicks; // PRIMESTRUCT_UI_CLICK=check:6;popup:8:3 clicks controls through their actions
  bool snapshotClicked = false;
  std::string snapshotOpenFileEvent; // PRIMESTRUCT_UI_OPEN_FILE_EVENT=path: the system "asks" the app to open it
  bool snapshotOpenFileSent = false;
  int snapshotOpenFileSlices = 6; // PRIMESTRUCT_UI_OPEN_FILE_EVENT_SLICES=n: idle slices before the harness's request
  // PRIMESTRUCT_UI_AWAIT_OPEN_FILE=path: the picture waits for the system's open-file request for that path (a run
  // `open -a` started with a document), which Launch Services delivers when it chooses, not after a fixed idle time.
  std::string snapshotAwaitOpenFile;
  bool openFileRequestSeen = false;
  std::string snapshotDrop; // PRIMESTRUCT_UI_DROP=path: the file is dropped on the text view
  bool snapshotDropped = false;
  std::string snapshotDropPreview; // PRIMESTRUCT_UI_DROP_PREVIEW=path: the file is dropped on the markdown preview
  bool snapshotDroppedPreview = false;
  int snapshotCaretLine = -1;      // PRIMESTRUCT_UI_CARET=N puts the text cursor at the start of line N
  bool snapshotCareted = false;
  bool snapshotTypeAfterScroll = false; // PRIMESTRUCT_UI_TYPE_AFTER_SCROLL: type once the scroll step is done
  std::string snapshotReportPath;  // PRIMESTRUCT_UI_REPORT=path: where both views are, written before the picture
  bool snapshotReportStarted = false;
  bool snapshotReportDone = false;
  std::string snapshotCommands;
  std::string snapshotSelect;  // PRIMESTRUCT_UI_SELECT=start:end selects that UTF-16 range of the first text view
  bool snapshotSelected = false;
  int snapshotUndoCount = 0;   // PRIMESTRUCT_UI_UNDO=N undoes N edits of the first text view after the commands
  bool snapshotUndone = false;
  bool snapshotCommandsSent = false;
  bool snapshotCommandsAfterOpen = false;
  bool snapshotOpened = false;
  bool snapshotOpenOnLoad = false; // PRIMESTRUCT_UI_OPEN_ON_LOAD=1: open the file as the preview's first load starts
  bool snapshotTyped = false;
  bool snapshotTaken = false;
  uint64_t snapshotWindow = 0;
  int snapshotIdleSlices = 0;
  bool snapshotHold = false; // PRIMESTRUCT_UI_SNAPSHOT_HOLD=1: the picture is never taken (the orphan guard's test)
  std::string snapshotTabsReportPath; // PRIMESTRUCT_UI_TABS_REPORT=path: the snapshot window's tabs, in order
  // The first frame (PS_UI_FEATURE_FIRST_FRAME): the first window shown, and the run loop observer that delivers
  // PS_UI_EVENT_FIRST_FRAME once that window has been drawn; nothing is installed until the program asks.
  uint64_t firstShown = 0;
  bool firstFrameWatched = false;
  bool firstFrameDelivered = false;
  CFRunLoopObserverRef firstFrameObserver = nullptr;
  CFRunLoopTimerRef firstFrameTimer = nullptr;
  bool firstFrameDone = false;                    // the first shown window has been drawn
  std::vector<std::string> recentAfterFirstFrame; // recent-document entries kept for after it
  size_t windowsAtFirstFrame = 0; // how many windows existed when it was delivered (the tabs report shows it)
};

State &state() {
  static State instance;
  return instance;
}

const void *HandleKey = &HandleKey;

uint64_t handleOf(id object) {
  NSNumber *number = objc_getAssociatedObject(object, HandleKey);
  return number != nil ? number.unsignedLongLongValue : 0;
}

void tag(id object, uint64_t handle) {
  objc_setAssociatedObject(object, HandleKey, @(handle), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

NSString *toNSString(const char *text) {
  NSString *string = text != nullptr ? [NSString stringWithUTF8String:text] : @"";
  return string != nil ? string : @"";
}

bool usable() {
  const State &s = state();
  return s.initialized && s.owner == std::this_thread::get_id();
}

// Every entry point of the C ABI starts with this: once the app is initialized, a call from another thread than the one
// that called ps_ui_init (AppKit objects belong to the main thread) faults as the program's fault path does, with the
// message on stderr and exit code 3.
void requireOwnerThread(const char *function) {
  const State &s = state();
  if (!s.initialized || s.owner == std::this_thread::get_id()) {
    return;
  }
  std::fprintf(stderr, "ui call off the main thread: %s\n", function);
  std::fflush(stderr);
  std::_Exit(3);
}

void enqueue(int32_t kind, uint64_t window = 0, uint64_t widget = 0, int32_t command = 0,
             std::string text = std::string()) {
  PendingEvent event;
  event.text = std::move(text);
  event.kind = kind;
  event.window = window;
  event.widget = widget;
  event.command = command;
  state().pending.push_back(event);
}

// A snapshot run that awaits an open-file request is done waiting once the request for its path has come; the program
// then gets the usual idle time to load the file.
void noteOpenFileRequest(const std::string &path) {
  State &s = state();
  if (!s.snapshotAwaitOpenFile.empty() && path == s.snapshotAwaitOpenFile) {
    s.openFileRequestSeen = true;
    s.snapshotIdleSlices = 0;
  }
}

// Files dropped on a text view (or handed over by the snapshot harness): each path is an open-file request.
void handleDroppedFiles(NSArray<NSURL *> *urls) {
  for (NSURL *url in urls) {
    if (url.isFileURL && url.path != nil && !url.hasDirectoryPath) {
      enqueue(PS_UI_EVENT_OPEN_FILE, 0, 0, 0, url.path.UTF8String);
    }
  }
}

NSWindow *liveWindow(uint64_t handle) {
  auto it = state().windows.find(handle);
  return it != state().windows.end() ? it->second : nil;
}

NSTextView *textView(uint64_t handle) {
  auto it = state().textViews.find(handle);
  return it != state().textViews.end() ? it->second : nil;
}

NSMenu *menuFor(uint64_t handle) {
  auto it = state().menus.find(handle);
  return it != state().menus.end() ? it->second : nil;
}

// ---- controls of a settings window -----------------------------------------------------------------
// Labels, check boxes and pop-ups are the platform's own controls; a form is an NSGridView (labels in one
// column, controls in the next), tabs an NSTabView whose pages are forms. A control is held by one form or
// tabs, or is the content of a window.

constexpr CGFloat PageMargin = 20;
constexpr CGFloat TabsMargin = 16;

ControlInfo *controlInfo(uint64_t handle) {
  auto it = state().controls.find(handle);
  return it != state().controls.end() ? &it->second : nullptr;
}

ControlInfo *controlOfKind(uint64_t handle, ControlInfo::Kind kind) {
  ControlInfo *info = usable() ? controlInfo(handle) : nullptr;
  return info != nullptr && info->kind == kind ? info : nullptr;
}

// The window whose content holds the control (directly or through forms and tabs); 0 when none.
uint64_t windowOfControl(uint64_t handle) {
  State &s = state();
  uint64_t root = handle;
  for (int depth = 0; depth < 64; ++depth) {
    const ControlInfo *info = controlInfo(root);
    if (info == nullptr) {
      break;
    }
    if (info->ownerWindow != 0 && s.windows.count(info->ownerWindow) != 0) {
      return info->ownerWindow;
    }
    if (info->parent == 0) {
      break;
    }
    root = info->parent;
  }
  for (const auto &entry : s.windowContent) {
    if (entry.second == root && s.windows.count(entry.first) != 0) {
      return entry.first;
    }
  }
  return 0;
}

// A control that may be put into a container: it exists and nothing holds it yet.
ControlInfo *freeControl(uint64_t handle) {
  ControlInfo *info = controlInfo(handle);
  return info != nullptr && info->parent == 0 && info->ownerWindow == 0 && windowOfControl(handle) == 0 ? info : nullptr;
}

uint64_t createControl(ControlInfo::Kind kind, NSView *view) {
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  tag(view, handle);
  ControlInfo info;
  info.kind = kind;
  info.view = view;
  s.controls[handle] = info;
  return handle;
}

// The content at the top left of a view, a margin away from its edges (the view takes its own size).
NSView *paddedView(NSView *content, CGFloat margin) {
  NSView *container = [[NSView alloc] initWithFrame:NSZeroRect];
  content.translatesAutoresizingMaskIntoConstraints = NO;
  [container addSubview:content];
  [NSLayoutConstraint activateConstraints:@[
    [content.topAnchor constraintEqualToAnchor:container.topAnchor constant:margin],
    [content.leadingAnchor constraintEqualToAnchor:container.leadingAnchor constant:margin],
  ]];
  return container;
}

// The content filling a view with a margin on all four sides.
NSView *insetView(NSView *content, CGFloat margin) {
  NSView *container = [[NSView alloc] initWithFrame:NSZeroRect];
  content.translatesAutoresizingMaskIntoConstraints = NO;
  [container addSubview:content];
  [NSLayoutConstraint activateConstraints:@[
    [content.topAnchor constraintEqualToAnchor:container.topAnchor constant:margin],
    [content.leadingAnchor constraintEqualToAnchor:container.leadingAnchor constant:margin],
    [container.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:margin],
    [container.bottomAnchor constraintEqualToAnchor:content.bottomAnchor constant:margin],
  ]];
  return container;
}

// The room a control needs: its fitting size; tabs need their largest page plus the tab view's own chrome.
NSSize controlFittingSize(uint64_t handle) {
  const ControlInfo *info = controlInfo(handle);
  if (info == nullptr) {
    return NSZeroSize;
  }
  if (info->kind != ControlInfo::Kind::Tabs) {
    return info->view.fittingSize;
  }
  NSTabView *tabs = (NSTabView *)info->view;
  NSSize best = NSZeroSize;
  for (NSTabViewItem *item in tabs.tabViewItems) {
    const NSSize page = controlFittingSize(static_cast<uint64_t>([item.identifier unsignedLongLongValue]));    best.width = std::max(best.width, page.width + 2 * PageMargin);
    best.height = std::max(best.height, page.height + 2 * PageMargin);
  }
  const NSRect probe = NSMakeRect(0, 0, 400, 300);
  tabs.frame = probe;
  const NSRect inner = tabs.contentRect;
  return NSMakeSize(best.width + (probe.size.width - inner.size.width), best.height + (probe.size.height - inner.size.height));
}

// The view a window shows for a control that is its content.
NSView *windowContentFor(uint64_t handle) {
  ControlInfo *info = controlInfo(handle);
  if (info->kind == ControlInfo::Kind::Tabs) {
    return insetView(info->view, TabsMargin);
  }
  if (info->kind == ControlInfo::Kind::Table || info->kind == ControlInfo::Kind::PaneSplit ||
      info->kind == ControlInfo::Kind::Pane || info->kind == ControlInfo::Kind::VStack ||
      info->kind == ControlInfo::Kind::HStack || info->kind == ControlInfo::Kind::ScrollView ||
      info->kind == ControlInfo::Kind::RichList) {
    return insetView(info->view, 0);
  }
  return paddedView(info->view, PageMargin);
}

bool isLayoutContainer(const ControlInfo *info) {
  return info != nullptr &&
         (info->kind == ControlInfo::Kind::Pane || info->kind == ControlInfo::Kind::VStack ||
          info->kind == ControlInfo::Kind::HStack || info->kind == ControlInfo::Kind::ScrollView);
}

bool validWidgetParent(uint64_t parent) {
  if (parent == 0) {
    return true;
  }
  if (liveWindow(parent) != nil) {
    return true;
  }
  const ControlInfo *info = controlInfo(parent);
  return info != nullptr && (info->kind == ControlInfo::Kind::Form || isLayoutContainer(info));
}

bool shouldStretchWidthInVStack(const ControlInfo *child) {
  switch (child->kind) {
  case ControlInfo::Kind::RichList:
  case ControlInfo::Kind::Table:
  case ControlInfo::Kind::ScrollView:
  case ControlInfo::Kind::SearchField:
  case ControlInfo::Kind::TextField:
  case ControlInfo::Kind::TextArea:
  case ControlInfo::Kind::SegmentedBar:
  case ControlInfo::Kind::Progress:
  case ControlInfo::Kind::HStack:
  case ControlInfo::Kind::VStack:
  case ControlInfo::Kind::PaneSplit:
    return true;
  case ControlInfo::Kind::Divider:
    return !child->vertical;
  default:
    return false;
  }
}

void addChildToStack(NSStackView *stack, ControlInfo *child, bool isVerticalStack) {
  NSView *view = child->view;
  view.translatesAutoresizingMaskIntoConstraints = NO;
  [stack addArrangedSubview:view];
  if (isVerticalStack) {
    if (shouldStretchWidthInVStack(child)) {
      const CGFloat hInset = stack.edgeInsets.left + stack.edgeInsets.right;
      NSLayoutConstraint *w = [view.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-hInset];
      w.priority = NSLayoutPriorityDefaultHigh + 50;
      w.active = YES;
    }
    if (child->kind == ControlInfo::Kind::RichList || child->kind == ControlInfo::Kind::Table ||
        child->kind == ControlInfo::Kind::ScrollView || child->kind == ControlInfo::Kind::PaneSplit ||
        child->kind == ControlInfo::Kind::Spacer) {
      [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationVertical];
    }
  } else {
    if (child->kind == ControlInfo::Kind::Divider && child->vertical) {
      [view.heightAnchor constraintGreaterThanOrEqualToConstant:16].active = YES;
    }
    if (child->kind == ControlInfo::Kind::TextField || child->kind == ControlInfo::Kind::SearchField ||
        child->kind == ControlInfo::Kind::SegmentedBar || child->kind == ControlInfo::Kind::Progress) {
      [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationHorizontal];
    }
  }
}

void attachWidgetToParent(uint64_t handle, uint64_t parent) {
  if (parent == 0) {
    return;
  }
  ControlInfo *child = controlInfo(handle);
  if (child == nullptr) {
    return;
  }
  if (ControlInfo *form = controlOfKind(parent, ControlInfo::Kind::Form); form != nullptr) {
    [(NSGridView *)form->view addRowWithViews:@[ [NSTextField labelWithString:@""], child->view ]];
    child->parent = parent;
    return;
  }
  if (ControlInfo *container = controlInfo(parent); isLayoutContainer(container)) {
    if (container->kind == ControlInfo::Kind::VStack) {
      addChildToStack((NSStackView *)container->view, child, true);
    } else if (container->kind == ControlInfo::Kind::HStack) {
      addChildToStack((NSStackView *)container->view, child, false);
    } else if (container->kind == ControlInfo::Kind::ScrollView) {
      addChildToStack((NSStackView *)container->model, child, true);
    } else if (container->kind == ControlInfo::Kind::Pane) {
      NSView *paneView = container->view;
      NSView *view = child->view;
      view.translatesAutoresizingMaskIntoConstraints = NO;
      [paneView addSubview:view];
      [NSLayoutConstraint activateConstraints:@[
        [view.topAnchor constraintEqualToAnchor:paneView.topAnchor],
        [view.bottomAnchor constraintEqualToAnchor:paneView.bottomAnchor],
        [view.leadingAnchor constraintEqualToAnchor:paneView.leadingAnchor],
        [view.trailingAnchor constraintEqualToAnchor:paneView.trailingAnchor],
      ]];
    }
    child->parent = parent;
    return;
  }
  if (NSWindow *w = liveWindow(parent); w != nil) {
    child->ownerWindow = parent;
    if (state().windowContent.count(parent) == 0) {
      w.contentView = windowContentFor(handle);
      state().windowContent[parent] = handle;
    } else if (w.contentView != nil) {
      [w.contentView addSubview:child->view];
    }
  }
}

bool parseHexColor(const char *colorHex, NSColor *__autoreleasing *outColor) {
  if (colorHex == nullptr) {
    return false;
  }
  const std::string s(colorHex);
  if (s.empty()) {
    if (outColor != nullptr) {
      *outColor = nil;
    }
    return true;
  }
  if (s.front() != '#' || (s.size() != 7 && s.size() != 9)) {
    return false;
  }
  for (size_t i = 1; i < s.size(); ++i) {
    if (!std::isxdigit(static_cast<unsigned char>(s[i]))) {
      return false;
    }
  }
  const unsigned long value = std::strtoul(s.c_str() + 1, nullptr, 16);
  CGFloat r = 0, g = 0, b = 0, a = 1.0;
  if (s.size() == 7) {
    r = ((value >> 16) & 0xFF) / 255.0;
    g = ((value >> 8) & 0xFF) / 255.0;
    b = (value & 0xFF) / 255.0;
  } else {
    r = ((value >> 24) & 0xFF) / 255.0;
    g = ((value >> 16) & 0xFF) / 255.0;
    b = ((value >> 8) & 0xFF) / 255.0;
    a = (value & 0xFF) / 255.0;
  }
  if (outColor != nullptr) {
    *outColor = [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
  }
  return true;
}

// A settings window is as large as its content needs, and stays centered.
// A snapshot run's window, once ordered in, is parked past the bottom right corner of the screens. AppKit keeps a
// corner of a titled window on a screen (about 40 by 32 points of it here), and that corner is transparent. Leaving
// every screen would change the picture (the window would take another screen's backing scale) and would mark the
// window occluded, which stops a web view from drawing; so the window stays on its screen, out of the way, and still
// lays out and draws as it would for the user. PRIMESTRUCT_UI_SHOW_WINDOWS=1 and the open-menu step leave it where it
// is.
// A snapshot run's window: transparent (unless PRIMESTRUCT_UI_SHOW_WINDOWS asks to see it), no shadow, no mouse
// events, and out of the window cycle.
bool snapshotWindowsHidden();
void prepareSnapshotWindow(NSWindow *w) {
  w.alphaValue = snapshotWindowsHidden() || !state().snapshotMenu.empty() ? 0 : 1;
  w.ignoresMouseEvents = YES;
  w.hasShadow = NO;
  w.collectionBehavior |= NSWindowCollectionBehaviorTransient | NSWindowCollectionBehaviorIgnoresCycle |
                          NSWindowCollectionBehaviorStationary;
}

bool snapshotWindowsHidden() {
  const State &s = state();
  static const bool shown = [] {
    const char *show = std::getenv("PRIMESTRUCT_UI_SHOW_WINDOWS");
    return show != nullptr && *show != '\0' && std::strcmp(show, "0") != 0;
  }();
  return !s.snapshotPath.empty() && s.snapshotMenu.empty() && !shown;
}

void placeSnapshotWindow(NSWindow *w) {
  if (!snapshotWindowsHidden()) {
    return;
  }
  NSRect screens = NSZeroRect;
  for (NSScreen *screen in [NSScreen screens]) {
    screens = NSUnionRect(screens, screen.frame);
  }
  [w setFrameOrigin:NSMakePoint(NSMaxX(screens) + 2000, NSMinY(screens))];
}

// A tab of a group other than its selected one: AppKit has not ordered it in and does not lay it out, and its toolbar
// and preview page wait until it is shown (TODO-5754).
bool isBackgroundTab(NSWindow *w) {
  NSWindowTabGroup *group = w.tabGroup;
  return group != nil && group.windows.count > 1 && group.selectedWindow != nil && group.selectedWindow != w;
}

void fitSettingsWindow(NSWindow *w, uint64_t window) {
  State &s = state();
  const auto content = s.windowContent.find(window);
  const ControlInfo *root = content != s.windowContent.end() ? controlInfo(content->second) : nullptr;
  if (root == nullptr) {
    return;
  }
  NSSize size = controlFittingSize(content->second);
  const CGFloat margin = root->kind == ControlInfo::Kind::Tabs ? TabsMargin : PageMargin;
  size.width += 2 * margin;
  size.height += 2 * margin;
  [w setContentSize:size];
  [w center];
  placeSnapshotWindow(w);
}

// Snapshot runs: "check:6" clicks check box 6, "popup:8:3" chooses item 3 of pop-up 8, through the controls'
// own actions (the program hears about each as a control event).
// The pointer and key entries (`enter`, `leave`, `press`, `key`), with the input events further down.
bool applySnapshotInput(const std::string &kind, uint64_t handle, const std::string &entry);

void applySnapshotClicks(const std::string &spec) {
  for (size_t start = 0; start < spec.size();) {
    size_t end = spec.find(';', start);
    end = end == std::string::npos ? spec.size() : end;
    const std::string entry = spec.substr(start, end - start);
    start = end + 1;
    const size_t first = entry.find(':');
    const std::string kind = entry.substr(0, first);
    const uint64_t handle = first == std::string::npos ? 0 : std::strtoull(entry.c_str() + first + 1, nullptr, 10);
    const size_t second = first == std::string::npos ? std::string::npos : entry.find(':', first + 1);
    if (applySnapshotInput(kind, handle, entry)) {
      continue;
    }
    const ControlInfo *info = controlInfo(handle);
    if (info == nullptr) {
      continue;
    }
    if ((kind == "check" && info->kind == ControlInfo::Kind::CheckBox) ||
        (kind == "button" && info->kind == ControlInfo::Kind::Button)) {
      [(NSButton *)info->view performClick:nil];
    } else if (kind == "rows" && info->kind == ControlInfo::Kind::List && second != std::string::npos) {
      // "rows:25:1,3" selects exactly those rows of the list 25, as the user's clicks would.
      NSMutableIndexSet *rows = [NSMutableIndexSet indexSet];
      const std::string joined = entry.substr(second + 1);
      for (size_t from = 0; from < joined.size();) {
        size_t comma = joined.find(',', from);
        comma = comma == std::string::npos ? joined.size() : comma;
        [rows addIndex:static_cast<NSUInteger>(std::atoi(joined.substr(from, comma - from).c_str()))];
        from = comma + 1;
      }
      NSTableView *table = ((NSScrollView *)info->view).documentView;
      [table selectRowIndexes:rows byExtendingSelection:NO];
    } else if (kind == "tab" && info->kind == ControlInfo::Kind::Tabs && second != std::string::npos) {
      // "tab:21:3" shows the fourth page of the tabs control 21, as a click on its title would.
      [(NSTabView *)info->view selectTabViewItemAtIndex:std::atoi(entry.c_str() + second + 1)];
    } else if (kind == "popup" && info->kind == ControlInfo::Kind::Popup && second != std::string::npos) {
      NSPopUpButton *popup = (NSPopUpButton *)info->view;
      [popup selectItemAtIndex:std::atoi(entry.c_str() + second + 1)];
      [NSApp sendAction:popup.action to:popup.target from:popup];
    }
  }
}

// ---- the markdown preview ------------------------------------------------------------------------
// WebKit is not linked: the first preview loads the framework and its classes are used by name, so a
// program that never previews neither loads WebKit nor pays for it at launch.

Class webKitClass(NSString *name) {
  static const bool loaded = dlopen("/System/Library/Frameworks/WebKit.framework/WebKit", RTLD_LAZY) != nullptr;
  return loaded ? NSClassFromString(name) : Nil;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"

// Loads a page and remembers its navigation: a load that supersedes one still in flight must not be mistaken for the
// end of the newer one (the older navigation's callbacks arrive after the new load began).
void loadPage(uint64_t window, NSView *web, NSString *page) {
  state().previewShellLoaded[window] = false;
  id navigation = [web performSelector:NSSelectorFromString(@"loadHTMLString:baseURL:") withObject:page withObject:nil];
  state().previewNavigation[window] = navigation;
}

// False for the callback of a navigation that a later load superseded.
bool isCurrentNavigation(uint64_t window, id navigation) {
  const auto found = state().previewNavigation.find(window);
  return found == state().previewNavigation.end() || found->second == nil || navigation == nil ||
         found->second == navigation;
}

void evaluateScript(NSView *web, NSString *script, void (^done)(id)) {
  [web performSelector:NSSelectorFromString(@"evaluateJavaScript:completionHandler:")
            withObject:script
            withObject:^(id result, NSError *error) {
              if (done != nil) {
                done(result);
              }
            }];
}

bool previewOn(uint64_t window) {
  const auto it = state().previews.find(window);
  return it != state().previews.end() && it->second;
}

// Scrolling is locked between the source and the page by source line (see textScrollLine). The text view's scrolling is observed; the page's is noticed through the events that scroll it
// (the wheel, keys, the scroll bar), after which its position is read back.

NSScrollView *previewTextScroll(uint64_t window) {
  State &s = state();
  const auto content = s.windowContent.find(window);
  if (content == s.windowContent.end()) {
    return nil;
  }
  const auto scroll = s.scrollViews.find(content->second);
  return scroll != s.scrollViews.end() ? scroll->second : nil;
}

CGFloat textScrollRange(NSScrollView *scroll) {
  return scroll.documentView.frame.size.height - scroll.contentView.bounds.size.height;
}

double textScrollFraction(NSScrollView *scroll) {
  const CGFloat range = textScrollRange(scroll);
  return range > 0 ? std::clamp<double>(scroll.contentView.bounds.origin.y / range, 0, 1) : 0;
}

void setTextScrollFraction(NSScrollView *scroll, double fraction) {
  const CGFloat range = textScrollRange(scroll);
  if (range <= 0) {
    return;
  }
  NSPoint origin = scroll.contentView.bounds.origin;
  origin.y = std::clamp<double>(fraction, 0, 1) * range;
  [scroll.contentView scrollToPoint:origin];
  [scroll reflectScrolledClipView:scroll.contentView];
}

// The scroll position is a place in the source: a 0-based line number with a fraction through that line (the
// total line count when scrolled to the end). The page's blocks carry the line they start on (data-line,
// primec::ui::markdownToHtml), and a place between two blocks is interpolated between their tops, so a long
// code block or a table in the page does not throw the two views out of step.

struct LineSpot {
  NSUInteger line = 0;
  NSUInteger start = 0;  // the offset of the line's first character
  NSUInteger length = 0; // characters before the line's end
  bool found = true;
};

LineSpot lineSpotAtIndex(NSString *text, NSUInteger index) {
  LineSpot spot;
  const NSUInteger size = text.length;
  index = std::min(index, size);
  NSUInteger from = 0;
  while (from < index) {
    const NSRange found = [text rangeOfString:@"\n" options:0 range:NSMakeRange(from, index - from)];
    if (found.location == NSNotFound) {
      break;
    }
    ++spot.line;
    from = NSMaxRange(found);
    spot.start = from;
  }
  const NSRange end = [text rangeOfString:@"\n" options:0 range:NSMakeRange(index, size - index)];
  spot.length = (end.location == NSNotFound ? size : end.location) - spot.start;
  return spot;
}

LineSpot lineSpotOfLine(NSString *text, NSUInteger line) {
  LineSpot spot;
  const NSUInteger size = text.length;
  while (spot.line < line) {
    const NSRange found = [text rangeOfString:@"\n" options:0 range:NSMakeRange(spot.start, size - spot.start)];
    if (found.location == NSNotFound) {
      spot.found = false;
      return spot;
    }
    ++spot.line;
    spot.start = NSMaxRange(found);
  }
  const NSRange end = [text rangeOfString:@"\n" options:0 range:NSMakeRange(spot.start, size - spot.start)];
  spot.length = (end.location == NSNotFound ? size : end.location) - spot.start;
  return spot;
}

double textLineCount(NSTextView *view) { return static_cast<double>(lineSpotAtIndex(view.string, view.string.length).line + 1); }

void ensureTextLayout(NSTextView *view);

// The line (with the fraction of it) at the top of the text view's visible area.
// `firstLine`: report the line at the top of the text, as setTextScrollLine puts it (one inset below the top of the
// view), also when scrolled to the end; otherwise the place the page follows, which is the line count at the end.
double textScrollLine(NSScrollView *scroll, bool firstLine = false) {
  NSTextView *view = scroll.documentView;
  ensureTextLayout(view); // after an edit the layout below it is stale, and a point there maps to the end
  const double total = textLineCount(view);
  const CGFloat range = textScrollRange(scroll);
  const CGFloat top = scroll.contentView.bounds.origin.y;
  if (range <= 0) {
    return 0;
  }
  if (top >= range - 1 && !firstLine) {
    return total;
  }
  if (NSTextLayoutManager *layout = view.textLayoutManager) {
    // The paragraph (layout fragment) at the top of the visible area, and how far down it the top is.
    const CGFloat y = std::max<CGFloat>(top + 1 - view.textContainerOrigin.y + (firstLine ? view.textContainerInset.height : 0), 0);
    NSTextLayoutFragment *fragment = [layout textLayoutFragmentForPosition:CGPointMake(0, y)];
    if (fragment != nil) {
      NSTextContentManager *content = layout.textContentManager;
      const NSInteger offset = [content offsetFromLocation:content.documentRange.location
                                                toLocation:fragment.rangeInElement.location];
      const NSRect frame = fragment.layoutFragmentFrame;
      const double through = frame.size.height > 0 ? std::clamp((y - frame.origin.y) / frame.size.height, 0.0, 1.0) : 0;
      return static_cast<double>(lineSpotAtIndex(view.string, static_cast<NSUInteger>(std::max<NSInteger>(offset, 0))).line) + through;
    }
  }
  const NSPoint point = NSMakePoint(view.textContainerInset.width + 2, std::max<CGFloat>(top, 0) + view.textContainerInset.height + 1);
  const NSUInteger index = [view characterIndexForInsertionAtPoint:point];
  const LineSpot spot = lineSpotAtIndex(view.string, index);
  const double through = spot.length > 0 ? static_cast<double>(std::min(index, spot.start + spot.length) - spot.start) / spot.length : 0;
  return static_cast<double>(spot.line) + through;
}

// Lays the whole text out (TextKit estimates the height of what it has not laid out yet, and a line far down
// would be put in the wrong place); notes are small, and a huge text is left to the estimate.
void ensureTextLayout(NSTextView *view) {
  NSTextLayoutManager *layout = view.textLayoutManager;
  if (layout != nil && view.string.length < 4000000) {
    [layout ensureLayoutForRange:layout.documentRange];
  }
}

// The y of a place in a line, in the text view's coordinates.
CGFloat textLineY(NSTextView *view, NSUInteger lineStart, double through) {
  NSTextLayoutManager *layout = view.textLayoutManager;
  if (layout != nil) {
    NSTextContentManager *content = layout.textContentManager;
    id<NSTextLocation> location = [content locationFromLocation:content.documentRange.location
                                                     withOffset:static_cast<NSInteger>(lineStart)];
    NSTextLayoutFragment *fragment = location != nil ? [layout textLayoutFragmentForLocation:location] : nil;
    if (fragment != nil) {
      const NSRect frame = fragment.layoutFragmentFrame;
      return frame.origin.y + frame.size.height * through + view.textContainerOrigin.y;
    }
  }
  const NSRect screen = [view firstRectForCharacterRange:NSMakeRange(lineStart, 0) actualRange:nil];
  return [view convertRect:[view.window convertRectFromScreen:screen] fromView:nil].origin.y;
}

// Scrolls the text view so that the place `line` is at the top.
void setTextScrollLine(NSScrollView *scroll, double line) {
  NSTextView *view = scroll.documentView;
  const CGFloat range = textScrollRange(scroll);
  if (range <= 0) {
    return;
  }
  ensureTextLayout(view);
  CGFloat y = range;
  if (line < textLineCount(view)) {
    const LineSpot spot = lineSpotOfLine(view.string, static_cast<NSUInteger>(std::max(line, 0.0)));
    if (spot.found) {
      y = textLineY(view, spot.start, std::clamp(line - std::floor(line), 0.0, 1.0)) - view.textContainerInset.height;
    }
  }
  NSPoint origin = scroll.contentView.bounds.origin;
  origin.y = std::clamp<CGFloat>(y, 0, range);
  [scroll.contentView scrollToPoint:origin];
  [scroll reflectScrolledClipView:scroll.contentView];
}

// The page's blocks: [source line, top] in document order, and the page's height.
NSString *const WebBlocksScript =
    @"var a=[],n=document.querySelectorAll('[data-line]'),y0=window.scrollY;"
    @"for(var i=0;i<n.length;i++){a.push([+n[i].getAttribute('data-line'),n[i].getBoundingClientRect().top+y0]);}"
    @"var H=document.documentElement.scrollHeight,max=H-window.innerHeight;";

NSString *webLineScript(double total) {
  return [NSString
      stringWithFormat:@"(function(N){%@var y=window.scrollY;if(max>0&&y>=max-1)return N;"
                       @"if(!a.length)return max>0?N*y/max:0;"
                       @"var i=-1;for(var k=0;k<a.length;k++){if(a[k][1]<=y+0.5)i=k;}"
                       @"if(i<0)return a[0][1]>0?y/a[0][1]*a[0][0]:0;"
                       @"var el=N,ey=H;for(var k=i+1;k<a.length;k++){if(a[k][0]>a[i][0]&&a[k][1]>a[i][1]){el=a[k][0];ey=a[k][1];break;}}"
                       @"return ey>a[i][1]?a[i][0]+(y-a[i][1])/(ey-a[i][1])*(el-a[i][0]):a[i][0];})(%f)",
                       WebBlocksScript, total];
}

// Scrolls the page so that the place `line` is `above` of the page's height below its top.
NSString *webScrollToLineScript(double line, double total, double above) {
  return [NSString
      stringWithFormat:@"(function(L,N,U){%@if(L>=N&&U==0){window.scrollTo(0,max>0?max:0);return;}"
                       @"if(!a.length){window.scrollTo(0,max>0?max*L/N:0);return;}"
                       @"var i=-1;for(var k=0;k<a.length;k++){if(a[k][0]<=L)i=k;else break;}var y;"
                       @"if(i<0){y=a[0][0]>0?a[0][1]*L/a[0][0]:0;}"
                       @"else{var el=N,ey=H;for(var k=i+1;k<a.length;k++){if(a[k][0]>a[i][0]){el=a[k][0];ey=a[k][1];break;}}"
                       @"y=el>a[i][0]?a[i][1]+(ey-a[i][1])*(L-a[i][0])/(el-a[i][0]):a[i][1];}"
                       @"window.scrollTo(0,Math.max(0,y-U*window.innerHeight));})(%f,%f,%f)",
                       WebBlocksScript, line, total, above];
}

// A fraction of what the page can scroll (linear scrolling, and snapshot runs scrolling the page).
NSString *webScrollScript(double fraction) {
  return [NSString stringWithFormat:@"(function(){var h=document.documentElement.scrollHeight-window.innerHeight;"
                                    @"window.scrollTo(0,h>0?%f*h:0);})()",
                                    fraction];
}

NSString *const WebFractionScript =
    @"(function(){var h=document.documentElement.scrollHeight-window.innerHeight;return h>0?window.scrollY/h:0;})()";

bool scrollsTogether(const State &s) {
  return s.previewScrollMode == PS_UI_SCROLL_LINEAR || s.previewScrollMode == PS_UI_SCROLL_BLOCKS;
}

// The page follows the text view.
void syncWebFromText(uint64_t window, bool force) {
  State &s = state();
  if (!scrollsTogether(s)) {
    return;
  }
  NSScrollView *scroll = previewTextScroll(window);
  const auto web = s.previewWebs.find(window);
  if (scroll == nil || web == s.previewWebs.end()) {
    return;
  }
  const bool linear = s.previewScrollMode == PS_UI_SCROLL_LINEAR;
  if (!linear) {
    ensureTextLayout(scroll.documentView);
  }
  const double place = linear ? textScrollFraction(scroll) : textScrollLine(scroll);
  const auto last = s.previewFraction.find(window);
  if (!force && last != s.previewFraction.end() && std::fabs(last->second - place) < (linear ? 0.0005 : 0.01)) {
    return;
  }
  s.previewFraction[window] = place;
  s.previewScriptsPending[window] += 1;
  NSString *script = linear ? webScrollScript(place) : webScrollToLineScript(place, textLineCount(scroll.documentView), 0);
  evaluateScript(web->second, script, ^(id) {
    primec::ui::finishPendingScript(state().previewScriptsPending, window);
  });
}

// The text view follows the page: read where the page is, then move the text view there.
void syncTextFromWeb(uint64_t window) {
  State &s = state();
  if (!scrollsTogether(s)) {
    return;
  }
  const auto web = s.previewWebs.find(window);
  NSScrollView *textScroll = previewTextScroll(window);
  if (web == s.previewWebs.end() || textScroll == nil) {
    return;
  }
  const bool linear = s.previewScrollMode == PS_UI_SCROLL_LINEAR;
  s.previewScriptsPending[window] += 1;
  NSString *script = linear ? WebFractionScript : webLineScript(textLineCount(textScroll.documentView));
  evaluateScript(web->second, script, ^(id result) {
    State &now = state();
    primec::ui::finishPendingScript(now.previewScriptsPending, window);
    NSScrollView *scroll = previewTextScroll(window);
    if (scroll == nil || ![result respondsToSelector:@selector(doubleValue)]) {
      return;
    }
    const double place = [result doubleValue];
    now.previewFraction[window] = place;
    now.previewSyncing[window] = true;
    if (linear) {
      setTextScrollFraction(scroll, std::clamp(place, 0.0, 1.0));
    } else {
      setTextScrollLine(scroll, place);
    }
    now.previewSyncing[window] = false;
  });
}

// The page follows the text cursor: the line it is on is put a third of the page's height below the top.
void syncWebToCursor(NSTextView *view) {
  State &s = state();
  const uint64_t window = handleOf(view.window);
  const auto web = s.previewWebs.find(window);
  if (s.previewScrollMode != PS_UI_SCROLL_CURSOR || web == s.previewWebs.end() || !previewOn(window)) {
    return;
  }
  const NSUInteger index = view.selectedRange.location;
  const LineSpot spot = lineSpotAtIndex(view.string, index);
  const double through = spot.length > 0 ? static_cast<double>(std::min(index, spot.start + spot.length) - spot.start) / spot.length : 0;
  s.previewScriptsPending[window] += 1;
  evaluateScript(web->second, webScrollToLineScript(static_cast<double>(spot.line) + through, textLineCount(view), 0.33),
                 ^(id) {
                   primec::ui::finishPendingScript(state().previewScriptsPending, window);
                 });
}

// A freshly loaded page starts at the top: put it where the scroll mode says. Scrolled together it goes to
// where the text view is, with the cursor to the cursor's line, and an independent page to where it was.
void restorePreviewPosition(uint64_t window) {
  State &s = state();
  const auto web = s.previewWebs.find(window);
  if (web == s.previewWebs.end()) {
    return;
  }
  if (s.previewScrollMode == PS_UI_SCROLL_LINEAR || s.previewScrollMode == PS_UI_SCROLL_BLOCKS) {
    syncWebFromText(window, true);
  } else if (s.previewScrollMode == PS_UI_SCROLL_CURSOR) {
    const auto content = s.windowContent.find(window);
    if (NSTextView *view = content != s.windowContent.end() ? textView(content->second) : nil) {
      syncWebToCursor(view);
    }
  } else if (const auto keep = s.previewKeepY.find(window); keep != s.previewKeepY.end()) {
    const double y = keep->second;
    s.previewKeepY.erase(keep);
    if (y > 0) {
      s.previewScriptsPending[window] += 1;
      evaluateScript(web->second, [NSString stringWithFormat:@"window.scrollTo(0,%f)", y], ^(id) {
        primec::ui::finishPendingScript(state().previewScriptsPending, window);
      });
    }
  }
}

// Every preview goes to the place its (new) scroll mode gives.
void applyScrollModeToPreviews() {
  State &s = state();
  std::vector<uint64_t> windows;
  for (const auto &entry : s.previews) {
    if (entry.second) {
      windows.push_back(entry.first);
    }
  }
  for (const uint64_t window : windows) {
    restorePreviewPosition(window);
  }
}

// Writes where both views are (snapshot runs, PRIMESTRUCT_UI_REPORT): the text view's top line and fraction,
// the cursor's line, the page's line (as the page's blocks map it) and scroll position.
void startSnapshotReport(uint64_t window) {
  State &s = state();
  NSScrollView *scroll = previewTextScroll(window);
  const auto web = s.previewWebs.find(window);
  NSTextView *view = scroll != nil ? scroll.documentView : nil;
  if (scroll == nil || view == nil) {
    s.snapshotReportDone = true;
    return;
  }
  const double total = textLineCount(view);
  NSString *head = [NSString stringWithFormat:@"mode=%d\nweb_navigations=%d\ntext_line=%.3f\ntext_fraction=%.4f\ncaret_line=%lu\ntext_lines=%.0f\n",
                                              s.previewScrollMode, s.previewNavigations[window], textScrollLine(scroll), textScrollFraction(scroll),
                                              static_cast<unsigned long>(lineSpotAtIndex(view.string, view.selectedRange.location).line),
                                              total];
  NSString *path = toNSString(s.snapshotReportPath.c_str());
  if (web == s.previewWebs.end()) {
    [[head stringByAppendingString:@"web=none\n"] writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil];
    s.snapshotReportDone = true;
    return;
  }
  NSView *page = web->second;
  s.previewScriptsPending[window] += 1;
  evaluateScript(page, webLineScript(total), ^(id lineResult) {
    NSString *line = [NSString stringWithFormat:@"web_line=%.3f\n", [lineResult respondsToSelector:@selector(doubleValue)] ? [lineResult doubleValue] : -1.0];
    evaluateScript(page, @"window.scrollY+','+(document.documentElement.scrollHeight-window.innerHeight)", ^(id positions) {
      NSArray<NSString *> *parts = [[positions description] componentsSeparatedByString:@","];
      NSString *body = [NSString stringWithFormat:@"%@%@web_y=%@\nweb_max=%@\n", head, line, parts.count > 0 ? parts[0] : @"-1",
                                                  parts.count > 1 ? parts[1] : @"-1"];
      [body writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil];
      State &now = state();
      primec::ui::finishPendingScript(now.previewScriptsPending, window);
      now.snapshotReportDone = true;
    });
  });
}

void renderPreview(uint64_t window);

// A full load ended (it finished, failed or its process ended): an edit that arrived while it ran is applied now, to
// the page that has loaded, instead of starting a second load that would supersede the first.
void finishFullLoad(uint64_t window) {
  State &s = state();
  s.previewLoadInFlight[window] = false;
  const auto queued = s.previewRerender.find(window);
  if (queued != s.previewRerender.end() && queued->second) {
    queued->second = false;
    renderPreview(window);
  }
}

// Navigation is the program's to refuse: the page the preview loads is allowed, a click on a link opens
// the address in the default browser, and nothing else may navigate the preview.
Class previewDelegateClass() {
  static Class created = [] {
    Class made = objc_allocateClassPair([NSObject class], "PSPreviewDelegate", 0);
    class_addMethod(made, NSSelectorFromString(@"webView:decidePolicyForNavigationAction:decisionHandler:"),
                    imp_implementationWithBlock(^(id, id web, id action, void (^decide)(NSInteger)) {
                      const NSInteger type = [[action valueForKey:@"navigationType"] integerValue];
                      NSURL *url = [[action valueForKey:@"request"] URL];
                      if (type == -1 || [url.absoluteString hasPrefix:@"about:blank"]) {
                        state().previewNavigations[handleOf(web)] += 1;
                        decide(1);
                        return;
                      }
                      decide(0);
                      NSString *scheme = url.scheme.lowercaseString;
                      if ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"] ||
                          [scheme isEqualToString:@"mailto"]) {
                        [[NSWorkspace sharedWorkspace] openURL:url];
                      }
                    }),
                    "v@:@@@?");
    // A page that has loaded goes to where the text view is.
    class_addMethod(made, NSSelectorFromString(@"webView:didFinishNavigation:"),
                    imp_implementationWithBlock(^(id, id web, id navigation) {
                      const uint64_t window = handleOf(web);
                      if (!isCurrentNavigation(window, navigation)) {
                        return;
                      }
                      state().previewLoading[window] = false;
                      state().previewShellLoaded[window] = true;
                      restorePreviewPosition(window);
                      finishFullLoad(window);
                    }),
                    "v@:@@");
    for (NSString *failed in @[ @"webView:didFailNavigation:withError:",
                                @"webView:didFailProvisionalNavigation:withError:" ]) {
      class_addMethod(made, NSSelectorFromString(failed),
                      imp_implementationWithBlock(^(id, id web, id navigation, id) {
                        const uint64_t window = handleOf(web);
                        if (isCurrentNavigation(window, navigation)) {
                          state().previewLoading[window] = false;
                          state().previewShellLoaded[window] = false;
                          finishFullLoad(window);
                        }
                      }),
                      "v@:@@@");
    }
    // A web content process that ends (a crash, or the system reclaiming it) finishes no navigation: the page is not
    // loading any more, so a snapshot does not wait for it.
    class_addMethod(made, NSSelectorFromString(@"webViewWebContentProcessDidTerminate:"),
                    imp_implementationWithBlock(^(id, id web) {
                      std::fprintf(stderr, "native ui: the markdown preview's web content process ended\n");
                      state().previewLoading[handleOf(web)] = false;
                      state().previewShellLoaded[handleOf(web)] = false;
                      finishFullLoad(handleOf(web));
                    }),
                    "v@:@");
    objc_registerClassPair(made);
    return made;
  }();
  return created;
}

// True while a page loads or a script runs: a snapshot waits for both (a run's output arrives as it goes).
bool anyPreviewLoading() {
  State &s = state();
  if (!s.scripts.empty()) {
    return true;
  }
  for (const auto &entry : s.previewLoading) {
    if (entry.second) {
      return true;
    }
  }
  for (const auto &entry : s.previewScriptsPending) {
    if (entry.second > 0) {
      return true;
    }
  }
  return false;
}

// Opens the snapshot's file into the first text view, as the program would on Open.
void snapshotOpenNow() {
  State &s = state();
  // Opens a file into the first text view, as the program would on Open.
  s.snapshotOpened = true;
  s.snapshotIdleSlices = 0;
  uint64_t chosen = UINT64_MAX;
  const bool lastTab = std::getenv("PRIMESTRUCT_UI_TARGET_LAST") != nullptr;
  for (const auto &entry : s.textViews) {
    if (chosen == UINT64_MAX || (lastTab ? entry.first > chosen : entry.first < chosen)) {
      chosen = entry.first;
    }
  }
  if (chosen != UINT64_MAX) {
    if (!ps_ui_text_view_load_file(chosen, s.snapshotOpenPath.c_str())) {
      std::fprintf(stderr, "native ui: %s\n", s.lastError.c_str());
    }
    ps_ui_text_view_highlight(chosen, s.snapshotOpenPath.c_str());
    const uint64_t window = handleOf(textView(chosen).window);
    ps_ui_window_set_title(window, s.snapshotOpenPath.c_str());
    ps_ui_window_refresh_preview(window);
    if (lastTab) {
      s.snapshotWindow = window; // picture of that tab's own window
    }
  }
}

// PRIMESTRUCT_UI_OPEN_ON_LOAD: the file opens the moment the first full load has started, when that load cannot have
// ended, so a test sees what an edit that arrives during a load does without depending on timing.
void openSnapshotFileOnLoad() {
  const State &s = state();
  if (s.snapshotOpenOnLoad && !s.snapshotOpened && !s.snapshotOpenPath.empty()) {
    snapshotOpenNow();
  }
}

// Builds the page of the window's text and loads it into its web view.
void renderPreview(uint64_t window) {
  State &s = state();
  const auto web = s.previewWebs.find(window);
  const auto content = s.windowContent.find(window);
  NSTextView *view = content != s.windowContent.end() ? textView(content->second) : nil;
  if (web == s.previewWebs.end() || view == nil) {
    // No page to load (a preview not attached yet renders when it is): nothing for a snapshot to wait for.
    s.previewLoading[window] = false;
    return;
  }
  s.previewLoading[window] = true;
  if (s.previewLoadInFlight[window]) {
    // A load is under way (its first callbacks have not come): this edit waits for it and patches the loaded page.
    s.previewRerender[window] = true;
    return;
  }
  const char *text = view.string.UTF8String;
  NSView *pageView = web->second;
  std::vector<std::string> blocks = primec::ui::markdownToHtmlBlocks(text != nullptr ? text : "");
  const auto shell = s.previewShellLoaded.find(window);
  if (shell != s.previewShellLoaded.end() && shell->second) {
    // The document is loaded: an edit replaces the blocks it changed (the scroll position stays), then the mode puts
    // the position. A page that does not look as planned gets its whole body replaced.
    const std::vector<std::string> &shown = s.previewBlocks[window];
    const primec::ui::BodyPatch patch = primec::ui::planBodyPatch(shown, blocks);
    if (patch.empty()) {
      s.previewBlocks[window] = std::move(blocks);
      s.previewLoading[window] = false;
      return;
    }
    NSString *script = primec::ui::appkit::previewPatchScript(patch, shown.size());
    std::string body;
    for (const std::string &block : blocks) {
      body += block;
    }
    s.previewBlocks[window] = std::move(blocks);
    s.previewScriptsPending[window] += 1;
    evaluateScript(pageView, script, ^(id applied) {
      const auto finish = ^{
        State &after = state();
        primec::ui::finishPendingScript(after.previewScriptsPending, window);
        after.previewLoading[window] = false;
        restorePreviewPosition(window);
      };
      if ([applied respondsToSelector:@selector(intValue)] && [applied intValue] == 1) {
        finish();
        return;
      }
      evaluateScript(pageView, primec::ui::appkit::previewBodyScript(body), ^(id) {
        finish();
      });
    });
    return;
  }
  s.previewBlocks[window] = std::move(blocks);
  s.previewLoadInFlight[window] = true;
  NSString *page = toNSString(primec::ui::markdownPreviewPage(text != nullptr ? text : "").c_str());
  if (s.previewScrollMode == PS_UI_SCROLL_OFF) {
    // A new page starts at the top; an independent page goes back to where it was once it has loaded.
    s.previewScriptsPending[window] += 1;
    evaluateScript(pageView, @"window.scrollY", ^(id y) {
      State &now = state();
      primec::ui::finishPendingScript(now.previewScriptsPending, window);
      now.previewKeepY[window] = [y respondsToSelector:@selector(doubleValue)] ? [y doubleValue] : 0;
      loadPage(window, pageView, page);
    });
    openSnapshotFileOnLoad();
    return;
  }
  loadPage(window, pageView, page);
  openSnapshotFileOnLoad();
}

// One monitor for every preview: a wheel turn, a key or a drag over a page may have scrolled it, so the text
// view is brought to where the page is (again after the page's own scrolling animation, for keys).
void ensurePreviewEventMonitor() {
  State &s = state();
  if (s.previewEventMonitor != nil) {
    return;
  }
  const NSEventMask mask =
      NSEventMaskScrollWheel | NSEventMaskKeyDown | NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp;
  s.previewEventMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:mask
                                                                handler:^NSEvent *(NSEvent *event) {
                                                                  State &now = state();
                                                                  const uint64_t window = handleOf(event.window);
                                                                  const auto web = now.previewWebs.find(window);
                                                                  if (web == now.previewWebs.end()) {
                                                                    return event;
                                                                  }
                                                                  NSView *view = web->second;
                                                                  bool relevant = false;
                                                                  if (event.type == NSEventTypeKeyDown) {
                                                                    NSResponder *responder = event.window.firstResponder;
                                                                    relevant = [responder isKindOfClass:[NSView class]] &&
                                                                               [(NSView *)responder isDescendantOf:view];
                                                                  } else {
                                                                    const NSPoint point =
                                                                        [view.superview convertPoint:event.locationInWindow
                                                                                            fromView:nil];
                                                                    relevant = [view hitTest:point] != nil;
                                                                  }
                                                                  if (relevant) {
                                                                    for (const int64_t delay : {30, 250}) {
                                                                      dispatch_after(
                                                                          dispatch_time(DISPATCH_TIME_NOW, delay * NSEC_PER_MSEC),
                                                                          dispatch_get_main_queue(), ^{
                                                                            if (previewOn(window)) {
                                                                              syncTextFromWeb(window);
                                                                            }
                                                                          });
                                                                    }
                                                                  }
                                                                  return event;
                                                                }];
}

void dropPreviewState(uint64_t window) {
  State &s = state();
  const auto web = s.previewWebs.find(window);
  if (web != s.previewWebs.end()) {
    [web->second setValue:nil forKey:@"navigationDelegate"];
  }
  const auto observer = s.previewObservers.find(window);
  if (observer != s.previewObservers.end()) {
    [NSNotificationCenter.defaultCenter removeObserver:observer->second];
  }
  s.previews.erase(window);
  s.previewModes.erase(window);
  s.previewPlaceholders.erase(window);
  s.previewSplits.erase(window);
  s.previewWebs.erase(window);
  s.previewLoading.erase(window);
  s.previewNavigation.erase(window);
  s.previewShellLoaded.erase(window);
  s.previewLoadInFlight.erase(window);
  s.previewRerender.erase(window);
  s.previewBlocks.erase(window);
  s.previewNavigations.erase(window);
  s.previewScriptsPending.erase(window);
  s.previewFraction.erase(window);
  s.previewKeepY.erase(window);
  s.previewSyncing.erase(window);
  s.previewObservers.erase(window);
  s.previewRefreshPending.erase(window);
  if (s.previews.empty() && s.previewEventMonitor != nil) {
    [NSEvent removeMonitor:s.previewEventMonitor];
    s.previewEventMonitor = nil;
  }
}

// Scrolls one of the two views to a fraction, "text:0.5" or "preview:1", the way the user would; the other
// view follows (snapshot runs use this to show the lock).
void applySnapshotScroll(uint64_t window, const std::string &spec) {
  State &s = state();
  const size_t colon = spec.find(':');
  const std::string side = spec.substr(0, colon);
  const double fraction = colon == std::string::npos ? 1.0 : std::atof(spec.c_str() + colon + 1);
  if (side == "text") {
    if (NSScrollView *scroll = previewTextScroll(window)) {
      setTextScrollFraction(scroll, fraction);
    }
  } else if (side == "preview") {
    const auto web = s.previewWebs.find(window);
    if (web != s.previewWebs.end()) {
      s.previewScriptsPending[window] += 1;
      evaluateScript(web->second, webScrollScript(fraction), ^(id) {
        primec::ui::finishPendingScript(state().previewScriptsPending, window);
        syncTextFromWeb(window);
      });
    }
  }
}

// A web view does not draw itself into an offscreen bitmap: ask it for a snapshot of its own and put that
// where the web view sits in the window's picture.
void drawPreviewWeb(uint64_t window, NSView *view, NSBitmapImageRep *rep) {
  State &s = state();
  const auto found = s.previewWebs.find(window);
  Class configurationClass = webKitClass(@"WKSnapshotConfiguration");
  if (found == s.previewWebs.end() || configurationClass == Nil) {
    return;
  }
  NSView *web = found->second;
  __block NSImage *image = nil;
  __block BOOL done = NO;
  id configuration = [[configurationClass alloc] init];
  [web performSelector:NSSelectorFromString(@"takeSnapshotWithConfiguration:completionHandler:")
            withObject:configuration
            withObject:^(NSImage *taken, NSError *error) {
              image = taken;
              done = YES;
            }];
  NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5];
  while (!done && deadline.timeIntervalSinceNow > 0) {
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
  }
  if (image == nil) {
    std::fprintf(stderr, "native ui: the preview could not be drawn into the snapshot\n");
    return;
  }
  const NSRect place = [web convertRect:web.bounds toView:view];
  NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext.currentContext = context;
  [image drawInRect:place];
  [NSGraphicsContext restoreGraphicsState];
}

#pragma clang diagnostic pop

} // namespace

// Shows the window's full title, or only the file name (the part after the last '/') when the full one would not fit
// beside the window buttons and the toolbar.
static void applyWindowTitle(NSWindow *w) {
  State &s = state();
  uint64_t handle = 0;
  for (const auto &entry : s.windowTitles) {
    if (liveWindow(entry.first) == w) {
      handle = entry.first;
      break;
    }
  }
  if (handle == 0) {
    return;
  }
  NSString *full = toNSString(s.windowTitles[handle].c_str());
  NSString *shown = full;
  const NSRange slash = [full rangeOfString:@"/" options:NSBackwardsSearch];
  if (slash.location != NSNotFound) {
    NSFont *font = [NSFont titleBarFontOfSize:0];
    const CGFloat textWidth = [full sizeWithAttributes:@{NSFontAttributeName : font}].width;
    CGFloat reserved = 150; // window buttons and margins
    if (w.toolbar != nil) {
      // The toolbar shares the bar with the title: its items' widths, or a typical full toolbar before they exist.
      CGFloat bar = 0;
      for (NSToolbarItem *item in w.toolbar.items) {
        bar += item.view != nil ? item.view.frame.size.width + 8 : 40;
      }
      reserved += bar > 0 ? bar : 560;
    }
    if (textWidth + reserved > w.frame.size.width) {
      shown = [full substringFromIndex:slash.location + 1];
    }
  }
  if (![w.title isEqualToString:shown]) {
    w.title = shown;
  }
}

// ---- pointer and key events (PS_UI_FEATURE_INPUT_EVENTS) -------------------------------------------------
// Nothing here runs until the program watches a widget (ps_ui_widget_watch); with no watch, dispatchEvent hands each
// event to NSApp at once. A watched widget's hover comes from a tracking area on its view, added by the watch; its
// presses, releases and keys are read off the events ps_ui_wait_event pumps, before AppKit handles them, so the
// widget keeps working as before. A text view keeps the keys it has a use for: the delegate hears of the others
// (`noop:`, Escape's `cancelOperation:`, commands it does not implement) while a key is handed to it.

@interface PSHoverOwner : NSObject
@property(nonatomic) uint64_t handle;
@end

namespace {

constexpr int32_t AllWatchBits =
    PS_UI_WATCH_HOVER | PS_UI_WATCH_MOUSE_DOWN | PS_UI_WATCH_MOUSE_UP | PS_UI_WATCH_KEY_DOWN | PS_UI_WATCH_KEY_UP;

int32_t watchBits(uint64_t handle) {
  const auto found = state().watches.find(handle);
  return found != state().watches.end() ? found->second.mask : 0;
}

// The view a widget's positions are measured in and its tracking area sits on: a text view's scroll view (the
// visible part of the text), a control's own view.
NSView *watchedFrameView(uint64_t handle) {
  State &s = state();
  const auto scroll = s.scrollViews.find(handle);
  if (scroll != s.scrollViews.end()) {
    return scroll->second;
  }
  const ControlInfo *info = controlInfo(handle);
  return info != nullptr ? info->view : nil;
}

int32_t modifierBits(NSEventModifierFlags flags) {
  return ((flags & NSEventModifierFlagShift) != 0 ? PS_UI_MOD_SHIFT : 0) |
         ((flags & NSEventModifierFlagControl) != 0 ? PS_UI_MOD_CONTROL : 0) |
         ((flags & NSEventModifierFlagOption) != 0 ? PS_UI_MOD_ALT : 0) |
         ((flags & NSEventModifierFlagCommand) != 0 ? PS_UI_MOD_META : 0);
}

NSEventModifierFlags modifierFlags(int32_t bits) {
  return ((bits & PS_UI_MOD_SHIFT) != 0 ? NSEventModifierFlagShift : 0) |
         ((bits & PS_UI_MOD_CONTROL) != 0 ? NSEventModifierFlagControl : 0) |
         ((bits & PS_UI_MOD_ALT) != 0 ? NSEventModifierFlagOption : 0) |
         ((bits & PS_UI_MOD_META) != 0 ? NSEventModifierFlagCommand : 0);
}

int32_t buttonOf(NSEvent *event) {
  switch (event.type) {
  case NSEventTypeLeftMouseDown:
  case NSEventTypeLeftMouseUp:
    return PS_UI_BUTTON_PRIMARY;
  case NSEventTypeRightMouseDown:
  case NSEventTypeRightMouseUp:
    return PS_UI_BUTTON_SECONDARY;
  default:
    return event.buttonNumber == 2 ? PS_UI_BUTTON_MIDDLE : PS_UI_BUTTON_NONE;
  }
}

// The named keys and the characters AppKit gives them (`charactersIgnoringModifiers`), with a virtual key code for
// the snapshot harness's own key events.
struct NamedKey {
  int32_t key;
  unichar character;
  unsigned short keyCode;
};
constexpr NamedKey NamedKeys[] = {
    {PS_UI_KEY_ENTER, '\r', 36},
    {PS_UI_KEY_ENTER, 3, 76},
    {PS_UI_KEY_TAB, '\t', 48},
    {PS_UI_KEY_TAB, 0x19, 48},
    {PS_UI_KEY_ESCAPE, 0x1b, 53},
    {PS_UI_KEY_BACKSPACE, 0x7f, 51},
    {PS_UI_KEY_BACKSPACE, 0x08, 51},
    {PS_UI_KEY_DELETE, NSDeleteFunctionKey, 117},
    {PS_UI_KEY_LEFT, NSLeftArrowFunctionKey, 123},
    {PS_UI_KEY_RIGHT, NSRightArrowFunctionKey, 124},
    {PS_UI_KEY_UP, NSUpArrowFunctionKey, 126},
    {PS_UI_KEY_DOWN, NSDownArrowFunctionKey, 125},
    {PS_UI_KEY_HOME, NSHomeFunctionKey, 115},
    {PS_UI_KEY_END, NSEndFunctionKey, 119},
    {PS_UI_KEY_PAGE_UP, NSPageUpFunctionKey, 116},
    {PS_UI_KEY_PAGE_DOWN, NSPageDownFunctionKey, 121},
};

// The /std/ui/events Key code of a key event; false for a key it has none for (a function key, a dead key).
bool keyCodeOf(NSEvent *event, int32_t &key) {
  NSString *chars = event.charactersIgnoringModifiers;
  if (chars.length == 0) {
    return false;
  }
  const unichar first = [chars characterAtIndex:0];
  for (const NamedKey &named : NamedKeys) {
    if (named.character == first) {
      key = named.key;
      return true;
    }
  }
  if (first >= 0xF700 && first <= 0xF8FF) {
    return false; // the other function keys
  }
  if (CFStringIsSurrogateHighCharacter(first) && chars.length > 1) {
    key = static_cast<int32_t>(CFStringGetLongCharacterForSurrogatePair(first, [chars characterAtIndex:1]));
  } else {
    key = first;
  }
  return true;
}

// A pointer event of `handle` at `windowPoint`, measured from the top left corner of its frame view.
PendingEvent pointerEvent(int32_t kind, uint64_t handle, NSPoint windowPoint, NSEventModifierFlags flags,
                          int32_t button, NSInteger clicks) {
  PendingEvent event;
  event.kind = kind;
  event.widget = handle;
  event.button = button;
  event.modifiers = modifierBits(flags);
  event.clickCount = static_cast<int32_t>(clicks);
  NSView *frame = watchedFrameView(handle);
  if (frame != nil) {
    event.window = handleOf(frame.window);
    const NSPoint local = [frame convertPoint:windowPoint fromView:nil];
    event.x = static_cast<int32_t>(std::floor(local.x));
    event.y = static_cast<int32_t>(std::floor(frame.isFlipped ? local.y : frame.bounds.size.height - local.y));
  }
  return event;
}

PendingEvent keyEvent(int32_t kind, uint64_t handle, NSEvent *source, int32_t key) {
  PendingEvent event;
  event.kind = kind;
  event.widget = handle;
  NSView *frame = watchedFrameView(handle);
  event.window = frame != nil ? handleOf(frame.window) : 0;
  event.key = key;
  event.modifiers = modifierBits(source.modifierFlags);
  event.repeat = kind == PS_UI_EVENT_KEY_DOWN && source.isARepeat;
  return event;
}

// The innermost watched widget at or above `view` with one of `bits`; 0 when none.
uint64_t watchedAt(NSView *view, int32_t bits) {
  for (NSView *at = view; at != nil; at = at.superview) {
    const uint64_t handle = handleOf(at);
    if (handle != 0 && (watchBits(handle) & bits) != 0) {
      return handle;
    }
  }
  return 0;
}

uint64_t pointerTarget(NSEvent *event, int32_t bits) {
  NSView *top = event.window.contentView;
  while (top.superview != nil) {
    top = top.superview;
  }
  return top != nil ? watchedAt([top hitTest:event.locationInWindow], bits) : 0;
}

uint64_t keyTarget(NSEvent *event) {
  NSResponder *responder = event.window.firstResponder;
  return [responder isKindOfClass:[NSView class]]
             ? watchedAt((NSView *)responder, PS_UI_WATCH_KEY_DOWN | PS_UI_WATCH_KEY_UP)
             : 0;
}

void hoverEvent(int32_t kind, uint64_t handle, NSEvent *event) {
  if ((watchBits(handle) & PS_UI_WATCH_HOVER) != 0) {
    state().pending.push_back(
        pointerEvent(kind, handle, event.locationInWindow, event.modifierFlags, PS_UI_BUTTON_NONE, 0));
  }
}

// Who handles an event once it was looked at: the app (a real event), the event's window (a key the snapshot harness
// types into a window that is not key) or nobody (the harness's pointer events, which must not start a control's
// tracking loop).
enum class SendTo { App, Window, Nobody };

void sendOn(NSEvent *event, SendTo to) {
  if (to == SendTo::App) {
    [NSApp sendEvent:event];
  } else if (to == SendTo::Window) {
    [event.window sendEvent:event];
  }
}

void dispatchEvent(NSEvent *event, SendTo to = SendTo::App) {
  State &s = state();
  if (s.watches.empty() || event.window == nil) {
    sendOn(event, to);
    return;
  }
  switch (event.type) {
  case NSEventTypeLeftMouseDown:
  case NSEventTypeRightMouseDown:
  case NSEventTypeOtherMouseDown: {
    const int32_t button = buttonOf(event);
    const uint64_t target =
        button == PS_UI_BUTTON_NONE ? 0 : pointerTarget(event, PS_UI_WATCH_MOUSE_DOWN | PS_UI_WATCH_MOUSE_UP);
    if (target == 0) {
      break;
    }
    s.pressWidget = target;
    s.pressButton = button;
    if ((watchBits(target) & PS_UI_WATCH_MOUSE_DOWN) != 0) {
      s.pending.push_back(pointerEvent(PS_UI_EVENT_MOUSE_DOWN, target, event.locationInWindow, event.modifierFlags,
                                       button, event.clickCount));
    }
    const size_t mark = s.pending.size();
    NSWindow *window = event.window;
    sendOn(event, to);
    // A control's own tracking loop (a button's, a pop-up's) takes the release from the queue: report it here, ahead
    // of what the control made of the click.
    if (to == SendTo::App && s.pressWidget == target &&
        (NSEvent.pressedMouseButtons & (1u << event.buttonNumber)) == 0) {
      s.pressWidget = 0;
      if ((watchBits(target) & PS_UI_WATCH_MOUSE_UP) != 0 && window != nil) {
        const NSPoint at = [window convertPointFromScreen:NSEvent.mouseLocation];
        s.pending.insert(s.pending.begin() + static_cast<std::ptrdiff_t>(std::min(mark, s.pending.size())),
                         pointerEvent(PS_UI_EVENT_MOUSE_UP, target, at, NSEvent.modifierFlags, button,
                                      event.clickCount));
      }
    }
    return;
  }
  case NSEventTypeLeftMouseUp:
  case NSEventTypeRightMouseUp:
  case NSEventTypeOtherMouseUp:
    if (s.pressWidget != 0 && buttonOf(event) == s.pressButton) {
      const uint64_t target = s.pressWidget;
      s.pressWidget = 0;
      if ((watchBits(target) & PS_UI_WATCH_MOUSE_UP) != 0) {
        s.pending.push_back(pointerEvent(PS_UI_EVENT_MOUSE_UP, target, event.locationInWindow, event.modifierFlags,
                                         s.pressButton, event.clickCount));
      }
    }
    break;
  case NSEventTypeKeyDown: {
    const uint64_t target = keyTarget(event);
    if (target == 0) {
      break;
    }
    int32_t key = 0;
    const bool known = keyCodeOf(event, key);
    if (s.textViews.count(target) != 0) {
      s.keyProbe = target;
      s.keyProbeUnconsumed = false;
      sendOn(event, to);
      s.keyProbe = 0;
      if (s.keyProbeUnconsumed) {
        s.keysPassed[event.keyCode] = target;
        if (known && (watchBits(target) & PS_UI_WATCH_KEY_DOWN) != 0) {
          s.pending.push_back(keyEvent(PS_UI_EVENT_KEY_DOWN, target, event, key));
        }
      }
      return;
    }
    s.keysPassed[event.keyCode] = target;
    if (known && (watchBits(target) & PS_UI_WATCH_KEY_DOWN) != 0) {
      s.pending.push_back(keyEvent(PS_UI_EVENT_KEY_DOWN, target, event, key));
    }
    break;
  }
  case NSEventTypeKeyUp: {
    const auto passed = s.keysPassed.find(event.keyCode);
    if (passed == s.keysPassed.end()) {
      break;
    }
    const uint64_t target = passed->second;
    s.keysPassed.erase(passed);
    int32_t key = 0;
    if (keyCodeOf(event, key) && (watchBits(target) & PS_UI_WATCH_KEY_UP) != 0) {
      s.pending.push_back(keyEvent(PS_UI_EVENT_KEY_UP, target, event, key));
    }
    break;
  }
  default:
    break;
  }
  sendOn(event, to);
}

// The window point of the point (x, y) of `handle`, measured from the top left corner of its frame view.
NSPoint windowPointOf(uint64_t handle, CGFloat x, CGFloat y) {
  NSView *frame = watchedFrameView(handle);
  const NSPoint local = NSMakePoint(x, frame.isFlipped ? y : frame.bounds.size.height - y);
  return [frame convertPoint:local toView:nil];
}

// PRIMESTRUCT_UI_CLICK entries for these events: `enter:H:X:Y` and `leave:H:X:Y` (the owner of the widget's tracking
// area hears of it), `press:H:X:Y` (a press and a release of the primary button there, found by hit testing like a
// real one but not handed to the control, so no tracking loop starts) and `key:H:K:M` (the key with Key code K and the
// modifier bits M typed into widget H, which becomes the first responder of its window; the window handles the key as
// a real one, without becoming key). False for another entry.
bool applySnapshotInput(const std::string &kind, uint64_t handle, const std::string &entry) {
  if (kind != "enter" && kind != "leave" && kind != "press" && kind != "key") {
    return false;
  }
  std::vector<double> numbers;
  for (size_t colon = entry.find(':', entry.find(':') + 1); colon != std::string::npos;
       colon = entry.find(':', colon + 1)) {
    numbers.push_back(std::atof(entry.c_str() + colon + 1));
  }
  numbers.resize(std::max<size_t>(numbers.size(), 2), 0);
  NSView *frame = watchedFrameView(handle);
  NSWindow *window = frame.window;
  if (frame == nil || window == nil) {
    return true;
  }
  if (kind == "enter" || kind == "leave") {
    const auto watch = state().watches.find(handle);
    if (watch == state().watches.end() || watch->second.owner == nil) {
      return true;
    }
    NSEvent *event = [NSEvent enterExitEventWithType:kind == "enter" ? NSEventTypeMouseEntered : NSEventTypeMouseExited
                                            location:windowPointOf(handle, numbers[0], numbers[1])
                                       modifierFlags:0
                                           timestamp:0
                                        windowNumber:window.windowNumber
                                             context:nil
                                         eventNumber:0
                                      trackingNumber:0
                                            userData:nil];
    if (kind == "enter") {
      [watch->second.owner mouseEntered:event];
    } else {
      [watch->second.owner mouseExited:event];
    }
  } else if (kind == "press") {
    for (const NSEventType type : {NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp}) {
      dispatchEvent([NSEvent mouseEventWithType:type
                                       location:windowPointOf(handle, numbers[0], numbers[1])
                                  modifierFlags:0
                                      timestamp:0
                                   windowNumber:window.windowNumber
                                        context:nil
                                    eventNumber:0
                                     clickCount:1
                                       pressure:type == NSEventTypeLeftMouseDown ? 1 : 0],
                    SendTo::Nobody);
    }
  } else {
    const int32_t key = static_cast<int32_t>(numbers[0]);
    NSString *chars = nil;
    unsigned short keyCode = 0;
    for (const NamedKey &named : NamedKeys) {
      if (named.key == key && chars == nil) {
        chars = [NSString stringWithCharacters:&named.character length:1];
        keyCode = named.keyCode;
      }
    }
    if (chars == nil && key >= 0) {
      const uint32_t codePoint = static_cast<uint32_t>(key);
      chars = [[NSString alloc] initWithBytes:&codePoint length:4 encoding:NSUTF32LittleEndianStringEncoding];
    }
    NSView *responder = textView(handle);
    if (responder == nil) {
      responder = frame;
    }
    if (chars == nil || ![window makeFirstResponder:responder]) {
      return true;
    }
    for (const NSEventType type : {NSEventTypeKeyDown, NSEventTypeKeyUp}) {
      dispatchEvent([NSEvent keyEventWithType:type
                                     location:NSZeroPoint
                                modifierFlags:modifierFlags(static_cast<int32_t>(numbers[1]))
                                    timestamp:0
                                 windowNumber:window.windowNumber
                                      context:nil
                                   characters:chars
                  charactersIgnoringModifiers:chars
                                    isARepeat:NO
                                      keyCode:keyCode],
                    SendTo::Window);
    }
  }
  return true;
}

} // namespace

@implementation PSHoverOwner
- (void)mouseEntered:(NSEvent *)event {
  hoverEvent(PS_UI_EVENT_POINTER_ENTER, self.handle, event);
}
- (void)mouseExited:(NSEvent *)event {
  hoverEvent(PS_UI_EVENT_POINTER_LEAVE, self.handle, event);
}
@end

@interface PSController : NSObject <NSApplicationDelegate, NSWindowDelegate, NSTextViewDelegate>
- (void)menuCommand:(id)sender;
- (void)controlChanged:(id)sender;
- (void)toolbarSegments:(id)sender;
- (void)quitRequested:(id)sender;
@end

@implementation PSController
- (void)menuCommand:(id)sender {
  enqueue(PS_UI_EVENT_COMMAND, 0, 0, static_cast<int32_t>([sender tag]));
}

// A segment of a toolbar's segmented control: its command is the group's first command plus the segment's index.
- (void)toolbarSegments:(id)sender {
  NSSegmentedControl *segments = sender;
  if (segments.selectedSegment >= 0) {
    enqueue(PS_UI_EVENT_COMMAND, 0, 0, static_cast<int32_t>(segments.tag) + static_cast<int32_t>(segments.selectedSegment));
  }
}

// Tab and Shift-Tab move between the cells of a markdown table where the view asked for it; anywhere else they
// are ordinary.
- (BOOL)textView:(NSTextView *)view doCommandBySelector:(SEL)selector {
  // While a watched key is handed to the view (dispatchEvent), the commands it has no use for go to the program.
  State &s = state();
  if (s.keyProbe != 0 && s.keyProbe == handleOf(view) &&
      (selector == @selector(noop:) || selector == @selector(cancelOperation:) || ![view respondsToSelector:selector])) {
    s.keyProbeUnconsumed = true;
    return YES;
  }
  if (s.markdownEditingViews.count(handleOf(view)) == 0) {
    return NO;
  }
  if (selector == @selector(insertTab:)) {
    return ps_ui_text_view_markdown_edit(handleOf(view), PS_UI_MARKDOWN_TABLE_NEXT_CELL, 0, 0) ? YES : NO;
  }
  if (selector == @selector(insertBacktab:)) {
    return ps_ui_text_view_markdown_edit(handleOf(view), PS_UI_MARKDOWN_TABLE_PREVIOUS_CELL, 0, 0) ? YES : NO;
  }
  return NO;
}

- (void)quitRequested:(id)sender {
  enqueue(PS_UI_EVENT_QUIT_REQUESTED);
}

// The user clicked a check box or chose an item of a pop-up.
- (void)controlChanged:(id)sender {
  const uint64_t control = handleOf(sender);
  enqueue(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(control), control);
}

// A menu item registered with ps_ui_menu_follow_preview shows whether the active window has a preview.
- (BOOL)validateMenuItem:(NSMenuItem *)item {
  if (state().previewMenuItems.count(static_cast<int32_t>(item.tag)) != 0) {
    item.state = ps_ui_window_has_preview(ps_ui_active_window()) ? NSControlStateValueOn : NSControlStateValueOff;
  }
  return state().disabledMenuItems.count(static_cast<int32_t>(item.tag)) == 0 ? YES : NO;
}

// The system asks the app to open files (a double click in the Finder, Open With, a drop on the icon).
- (void)application:(NSApplication *)sender openFiles:(NSArray<NSString *> *)filenames {
  for (NSString *path in filenames) {
    noteOpenFileRequest(path.UTF8String != nullptr ? path.UTF8String : "");
  }
  for (NSString *path in filenames) {
    enqueue(PS_UI_EVENT_OPEN_FILE, 0, 0, 0, path.UTF8String != nullptr ? path.UTF8String : "");
  }
  [sender replyToOpenOrPrint:NSApplicationDelegateReplySuccess];
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
  enqueue(PS_UI_EVENT_QUIT_REQUESTED);
  return NSTerminateCancel;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
  return NO;
}

- (void)windowDidResize:(NSNotification *)notification {
  applyWindowTitle(notification.object);
}

- (BOOL)windowShouldClose:(NSWindow *)sender {
  enqueue(PS_UI_EVENT_WINDOW_CLOSE_REQUESTED, handleOf(sender));
  return NO;
}

- (void)textDidChange:(NSNotification *)notification {
  NSTextView *view = notification.object;
  const uint64_t widget = handleOf(view);
  PS_TRACE(@"textDidChange view=%llu window=%llu", widget, handleOf(view.window));
  state().modified[widget] = true;
  enqueue(PS_UI_EVENT_TEXT_CHANGED, handleOf(view.window), widget);
}

// With the cursor scroll mode the preview follows the caret (and the selection's start).
- (void)textViewDidChangeSelection:(NSNotification *)notification {
  NSTextView *view = notification.object;
  if ([view isKindOfClass:[NSTextView class]]) {
    syncWebToCursor(view);
  }
}
@end

namespace {
PSController *controller();
}

// The items of a toolbar for NSToolbar: one identifier per item ("ps.N"), built when the toolbar asks for it.
@interface PSToolbarDelegate : NSObject <NSToolbarDelegate>
@property(nonatomic) uint64_t toolbarHandle;
@property(nonatomic) uint64_t windowHandle;
@end

@implementation PSToolbarDelegate
- (NSArray<NSToolbarItemIdentifier> *)identifiers {
  NSMutableArray *ids = [NSMutableArray array];
  const auto desc = state().toolbarDescs.find(self.toolbarHandle);
  if (desc != state().toolbarDescs.end()) {
    for (size_t i = 0; i < desc->second.items.size(); ++i) {
      [ids addObject:desc->second.items[i].kind == ToolbarItemDesc::Kind::Separator
                         ? NSToolbarSpaceItemIdentifier
                         : [NSString stringWithFormat:@"ps.%zu", i]];
    }
  }
  return ids;
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
  return [self identifiers];
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
  return [self identifiers];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)identifier
    willBeInsertedIntoToolbar:(BOOL)flag {
  const auto desc = state().toolbarDescs.find(self.toolbarHandle);
  if (desc == state().toolbarDescs.end() || ![identifier hasPrefix:@"ps."]) {
    return nil;
  }
  const size_t index = static_cast<size_t>([[identifier substringFromIndex:3] integerValue]);
  if (index >= desc->second.items.size()) {
    return nil;
  }
  const ToolbarItemDesc &item = desc->second.items[index];
  NSString *title = toNSString(item.title.c_str());
  NSImage *image = nil;
  if (!item.symbol.empty()) {
    image = [NSImage imageWithSystemSymbolName:toNSString(item.symbol.c_str()) accessibilityDescription:title];
  }
  if (item.kind == ToolbarItemDesc::Kind::Segments) {
    NSMutableArray *titles = [NSMutableArray array];
    for (const std::string &segment : item.segments) {
      [titles addObject:toNSString(segment.c_str())];
    }
    // A segmented control of its own (an NSToolbarItemGroup did not keep its selection).
    NSSegmentedControl *segments = [NSSegmentedControl segmentedControlWithLabels:titles
                                                                     trackingMode:NSSegmentSwitchTrackingSelectOne
                                                                           target:controller()
                                                                           action:@selector(toolbarSegments:)];
    segments.tag = item.id;
    const auto picked = state().toolbarSelected.find(self.windowHandle);
    const int32_t at = picked != state().toolbarSelected.end() ? picked->second - item.id : 0;
    segments.selectedSegment = at >= 0 && at < static_cast<int32_t>(item.segments.size()) ? at : 0;
    NSToolbarItem *group = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
    group.view = segments;
    group.label = title;
    group.visibilityPriority = NSToolbarItemVisibilityPriorityHigh; // the last to move into the overflow menu
    return group;
  }
  if (item.kind == ToolbarItemDesc::Kind::Menu) {
    NSMenuToolbarItem *menuItem = [[NSMenuToolbarItem alloc] initWithItemIdentifier:identifier];
    menuItem.label = title;
    menuItem.toolTip = title;
    menuItem.image = image;
    menuItem.menu = menuFor(item.menu);
    menuItem.showsIndicator = YES;
    menuItem.visibilityPriority = NSToolbarItemVisibilityPriorityHigh;
    return menuItem;
  }
  NSToolbarItem *button = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
  button.label = title;
  button.toolTip = title;
  button.image = image;
  button.bordered = YES;
  button.tag = item.id;
  button.target = controller();
  button.action = @selector(menuCommand:);
  return button;
}
@end

// A list's rows, and the selection the user makes in it.
@interface PSListModel : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(nonatomic, strong) NSMutableArray<NSString *> *items;
@property(nonatomic, weak) NSTableView *table;
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet; // the program changes the list: no event
@end

@implementation PSListModel
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
  return static_cast<NSInteger>(self.items.count);
}

- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)column row:(NSInteger)row {
  return row >= 0 && static_cast<NSUInteger>(row) < self.items.count ? self.items[static_cast<NSUInteger>(row)] : @"";
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
  if (!self.quiet) {
    enqueue(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(self.handle), self.handle);
  }
}
@end

// Delegate and target for editable NSTextField and NSSearchField widgets.
@interface PSTextFieldDelegate : NSObject <NSTextFieldDelegate, NSSearchFieldDelegate>
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet;
- (void)textFieldSubmitted:(id)sender;
@end

@implementation PSTextFieldDelegate
- (void)controlTextDidChange:(NSNotification *)notification {
  if (self.quiet) {
    return;
  }
  NSTextField *field = notification.object;
  const char *utf8 = field.stringValue.UTF8String;
  enqueue(PS_UI_EVENT_TEXT_FIELD_CHANGED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}

- (void)textFieldSubmitted:(id)sender {
  if (self.quiet) {
    return;
  }
  NSTextField *field = sender;
  const char *utf8 = field.stringValue.UTF8String;
  enqueue(PS_UI_EVENT_TEXT_FIELD_SUBMITTED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}
@end

// Multi-column table model with double-click activation and row context menu support.
@interface PSTableModel : NSObject <NSTableViewDataSource, NSTableViewDelegate, NSMenuDelegate>
@property(nonatomic, strong) NSMutableArray<NSString *> *rowIds;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *rows;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *contextMenuItems;
@property(nonatomic, weak) NSTableView *table;
@property(nonatomic) uint64_t handle;
@property(nonatomic) NSUInteger columnCount;
@property(nonatomic) NSInteger clickedRow;
@property(nonatomic) BOOL quiet;
- (void)rowDoubleClicked:(id)sender;
- (void)contextMenuAction:(NSMenuItem *)sender;
@end

@implementation PSTableModel
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
  return static_cast<NSInteger>(self.rowIds.count);
}

- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)column row:(NSInteger)row {
  if (row < 0 || static_cast<NSUInteger>(row) >= self.rows.count) {
    return @"";
  }
  NSArray<NSString *> *cells = self.rows[static_cast<NSUInteger>(row)];
  const NSInteger colIndex = [column.identifier integerValue];
  if (colIndex < 0 || static_cast<NSUInteger>(colIndex) >= cells.count) {
    return @"";
  }
  return cells[static_cast<NSUInteger>(colIndex)];
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
  if (self.quiet) {
    return;
  }
  const NSInteger row = self.table.selectedRow;
  std::string rowId;
  if (row >= 0 && static_cast<NSUInteger>(row) < self.rowIds.count) {
    const char *utf8 = self.rowIds[static_cast<NSUInteger>(row)].UTF8String;
    if (utf8 != nullptr) {
      rowId = utf8;
    }
  }
  enqueue(PS_UI_EVENT_TABLE_SELECTION_CHANGED, windowOfControl(self.handle), self.handle, 0, std::move(rowId));
}

- (void)rowDoubleClicked:(id)sender {
  NSInteger row = self.table.clickedRow;
  if (row < 0) {
    row = self.table.selectedRow;
  }
  if (row < 0 || static_cast<NSUInteger>(row) >= self.rowIds.count) {
    return;
  }
  const char *utf8 = self.rowIds[static_cast<NSUInteger>(row)].UTF8String;
  enqueue(PS_UI_EVENT_TABLE_ROW_ACTIVATED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}

- (void)menuNeedsUpdate:(NSMenu *)menu {
  [menu removeAllItems];
  const NSInteger row = self.table.clickedRow;
  self.clickedRow = row;
  if (row < 0 || static_cast<NSUInteger>(row) >= self.rowIds.count || self.contextMenuItems.count == 0) {
    return;
  }
  for (NSArray<NSString *> *pair in self.contextMenuItems) {
    if (pair.count < 2) {
      continue;
    }
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:pair[1]
                                                  action:@selector(contextMenuAction:)
                                           keyEquivalent:@""];
    item.target = self;
    item.representedObject = pair[0];
    [menu addItem:item];
  }
}

- (void)contextMenuAction:(NSMenuItem *)sender {
  if (self.clickedRow < 0 || static_cast<NSUInteger>(self.clickedRow) >= self.rowIds.count) {
    return;
  }
  NSString *rowId = self.rowIds[static_cast<NSUInteger>(self.clickedRow)];
  NSString *itemId = sender.representedObject;
  std::string payload = (rowId.UTF8String != nullptr ? rowId.UTF8String : "");
  payload.push_back('\x1F');
  payload += (itemId.UTF8String != nullptr ? itemId.UTF8String : "");
  enqueue(PS_UI_EVENT_TABLE_CONTEXT_MENU, windowOfControl(self.handle), self.handle, 0, std::move(payload));
}
@end

// Top-anchored flipped NSStackView used as the documentView of ps_ui_scroll_view_create.
@interface PSFlippedStackView : NSStackView
@end

@implementation PSFlippedStackView
- (BOOL)isFlipped {
  return YES;
}
@end

// Item entry for PSRichListModel.
@interface PSRichListItemObj : NSObject
@property(nonatomic, copy) NSString *itemId;
@property(nonatomic, copy) NSString *title;
@property(nonatomic, copy) NSString *subtitle;
@property(nonatomic, copy) NSString *meta;
@property(nonatomic, copy) NSString *badge;
@property(nonatomic, copy) NSString *colorHex;
@end

@implementation PSRichListItemObj
@end

// View-based rich list cell and row views (styles: 0 = workspace_2line, 1 = sidebar_compact, 2 = repo_compact).
@interface PSRichListCellView : NSTableCellView
@property(nonatomic, weak) NSTextField *titleLabel;
@property(nonatomic, weak) NSTextField *subtitleLabel;
@property(nonatomic, weak) NSTextField *metaLabel;
@property(nonatomic, weak) NSTextField *badgeLabel;
@property(nonatomic) BOOL hasBadgePill;
@end

@implementation PSRichListCellView
- (void)setBackgroundStyle:(NSBackgroundStyle)backgroundStyle {
  [super setBackgroundStyle:backgroundStyle];
  const BOOL emphasized = (backgroundStyle == NSBackgroundStyleEmphasized);
  if (self.titleLabel != nil) {
    self.titleLabel.textColor = emphasized ? NSColor.alternateSelectedControlTextColor : NSColor.labelColor;
  }
  if (self.subtitleLabel != nil) {
    self.subtitleLabel.textColor =
        emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.85]
                   : NSColor.secondaryLabelColor;
  }
  if (self.metaLabel != nil) {
    self.metaLabel.textColor =
        emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.80]
                   : NSColor.secondaryLabelColor;
  }
  if (self.badgeLabel != nil) {
    self.badgeLabel.textColor =
        emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.90]
                   : NSColor.secondaryLabelColor;
    if (self.hasBadgePill && self.badgeLabel.wantsLayer) {
      self.badgeLabel.layer.backgroundColor =
          (emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.22]
                      : [NSColor.labelColor colorWithAlphaComponent:0.08])
              .CGColor;
    }
  }
}
@end

@interface PSSidebarTableRowView : NSTableRowView
@end

@implementation PSSidebarTableRowView
- (NSBackgroundStyle)interiorBackgroundStyle {
  return (self.selected && self.emphasized) ? NSBackgroundStyleEmphasized : NSBackgroundStyleNormal;
}

- (void)drawSelectionInRect:(NSRect)dirtyRect {
  if (self.selectionHighlightStyle == NSTableViewSelectionHighlightStyleNone) {
    return;
  }
  const NSRect pillRect = NSInsetRect(self.bounds, 0.0, 1.0);
  NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pillRect xRadius:6.0 yRadius:6.0];
  NSColor *fill = self.emphasized ? NSColor.selectedContentBackgroundColor
                                  : NSColor.unemphasizedSelectedContentBackgroundColor;
  [fill setFill];
  [path fill];
}
@end

// View-based rich list model (styles: 0 = workspace_2line, 1 = sidebar_compact, 2 = repo_compact).
@interface PSRichListModel : NSObject <NSTableViewDataSource, NSTableViewDelegate, NSMenuDelegate>
@property(nonatomic, strong) NSMutableArray<PSRichListItemObj *> *items;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *contextMenuItems;
@property(nonatomic, weak) NSTableView *table;
@property(nonatomic, strong) NSLayoutConstraint *heightConstraint;
@property(nonatomic) uint64_t handle;
@property(nonatomic) int32_t style;
@property(nonatomic) NSInteger clickedRow;
@property(nonatomic) BOOL quiet;
- (void)updateCompactHeight;
- (void)rowDoubleClicked:(id)sender;
- (void)contextMenuAction:(NSMenuItem *)sender;
@end

@implementation PSRichListModel
- (void)updateCompactHeight {
  if (self.style != PS_UI_RICH_LIST_REPO_COMPACT || self.heightConstraint == nil) {
    return;
  }
  const CGFloat count = static_cast<CGFloat>(self.items.count);
  const CGFloat desired = std::max<CGFloat>(36.0, std::min<CGFloat>(220.0, count * 32.0 + 8.0));
  self.heightConstraint.constant = desired;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
  return static_cast<NSInteger>(self.items.count);
}

- (CGFloat)tableView:(NSTableView *)tableView heightOfRow:(NSInteger)row {
  if (self.style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    return 28.0;
  }
  if (self.style == PS_UI_RICH_LIST_REPO_COMPACT) {
    return 32.0;
  }
  return 56.0;
}

- (NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row {
  if (self.style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    return [[PSSidebarTableRowView alloc] initWithFrame:NSZeroRect];
  }
  return nil;
}

- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count) {
    return nil;
  }
  PSRichListItemObj *item = self.items[static_cast<NSUInteger>(row)];
  PSRichListCellView *cell = [[PSRichListCellView alloc] initWithFrame:NSZeroRect];
  cell.translatesAutoresizingMaskIntoConstraints = NO;

  NSColor *dotColor = nil;
  if (item.colorHex.length > 0 && parseHexColor(item.colorHex.UTF8String, &dotColor) && dotColor != nil) {
    // parsed successfully
  } else {
    dotColor = NSColor.tertiaryLabelColor;
  }

  const CGFloat dotSize = (self.style == PS_UI_RICH_LIST_WORKSPACE_2LINE) ? 10.0 : 8.0;
  NSView *dot = [[NSView alloc] initWithFrame:NSZeroRect];
  dot.translatesAutoresizingMaskIntoConstraints = NO;
  dot.wantsLayer = YES;
  dot.layer.cornerRadius = dotSize / 2.0;
  dot.layer.backgroundColor = dotColor.CGColor;
  [cell addSubview:dot];

  if (self.style == PS_UI_RICH_LIST_WORKSPACE_2LINE) {
    NSTextField *titleLabel = [NSTextField labelWithString:item.title ?: @""];
    titleLabel.font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
    titleLabel.textColor = NSColor.labelColor;
    titleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    titleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [titleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *subtitleLabel = [NSTextField labelWithString:item.subtitle ?: @""];
    subtitleLabel.font = [NSFont systemFontOfSize:12 weight:NSFontWeightRegular];
    subtitleLabel.textColor = NSColor.secondaryLabelColor;
    subtitleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    subtitleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [subtitleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 5
                                            forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *badgeLabel = [NSTextField labelWithString:item.badge ?: @""];
    badgeLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightMedium];
    badgeLabel.textColor = NSColor.secondaryLabelColor;
    badgeLabel.alignment = NSTextAlignmentRight;
    badgeLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [badgeLabel setContentHuggingPriority:NSLayoutPriorityRequired
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    [badgeLabel setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *metaLabel = [NSTextField labelWithString:item.meta ?: @""];
    metaLabel.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    metaLabel.textColor = NSColor.secondaryLabelColor;
    metaLabel.lineBreakMode = NSLineBreakByTruncatingMiddle;
    metaLabel.translatesAutoresizingMaskIntoConstraints = NO;

    [cell addSubview:titleLabel];
    [cell addSubview:subtitleLabel];
    [cell addSubview:badgeLabel];
    [cell addSubview:metaLabel];
    cell.textField = titleLabel;
    cell.titleLabel = titleLabel;
    cell.subtitleLabel = subtitleLabel;
    cell.badgeLabel = badgeLabel;
    cell.metaLabel = metaLabel;

    [NSLayoutConstraint activateConstraints:@[
      [dot.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:12],
      [dot.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [dot.widthAnchor constraintEqualToConstant:dotSize],
      [dot.heightAnchor constraintEqualToConstant:dotSize],

      [titleLabel.leadingAnchor constraintEqualToAnchor:dot.trailingAnchor constant:10],
      [titleLabel.topAnchor constraintEqualToAnchor:cell.topAnchor constant:9],

      [subtitleLabel.leadingAnchor constraintEqualToAnchor:titleLabel.trailingAnchor constant:8],
      [subtitleLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],
      [subtitleLabel.trailingAnchor constraintLessThanOrEqualToAnchor:badgeLabel.leadingAnchor constant:-8],

      [badgeLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-12],
      [badgeLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],

      [metaLabel.leadingAnchor constraintEqualToAnchor:titleLabel.leadingAnchor],
      [metaLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-12],
      [metaLabel.topAnchor constraintEqualToAnchor:titleLabel.bottomAnchor constant:4],
    ]];
  } else if (self.style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    NSTextField *titleLabel = [NSTextField labelWithString:item.title ?: @""];
    titleLabel.font = [NSFont systemFontOfSize:13 weight:NSFontWeightRegular];
    titleLabel.textColor = NSColor.labelColor;
    titleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    titleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [titleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *badgeLabel = [NSTextField labelWithString:item.badge ?: @""];
    badgeLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightSemibold];
    badgeLabel.textColor = NSColor.secondaryLabelColor;
    badgeLabel.alignment = NSTextAlignmentCenter;
    badgeLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [badgeLabel setContentHuggingPriority:NSLayoutPriorityRequired
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    [badgeLabel setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];
    if (item.badge.length > 0) {
      badgeLabel.wantsLayer = YES;
      badgeLabel.layer.cornerRadius = 7.0;
      badgeLabel.layer.backgroundColor = [NSColor.labelColor colorWithAlphaComponent:0.08].CGColor;
    }

    [cell addSubview:titleLabel];
    [cell addSubview:badgeLabel];
    cell.textField = titleLabel;
    cell.titleLabel = titleLabel;
    cell.badgeLabel = badgeLabel;
    cell.hasBadgePill = (item.badge.length > 0);

    [NSLayoutConstraint activateConstraints:@[
      [dot.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:10],
      [dot.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [dot.widthAnchor constraintEqualToConstant:dotSize],
      [dot.heightAnchor constraintEqualToConstant:dotSize],

      [titleLabel.leadingAnchor constraintEqualToAnchor:dot.trailingAnchor constant:8],
      [titleLabel.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [titleLabel.trailingAnchor constraintLessThanOrEqualToAnchor:badgeLabel.leadingAnchor constant:-8],

      [badgeLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-10],
      [badgeLabel.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [badgeLabel.widthAnchor constraintGreaterThanOrEqualToConstant:item.badge.length > 0 ? 22.0 : 0.0],
    ]];
  } else {
    // PS_UI_RICH_LIST_REPO_COMPACT (32pt)
    NSTextField *titleLabel = [NSTextField labelWithString:item.title ?: @""];
    titleLabel.font = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightMedium];
    titleLabel.textColor = NSColor.labelColor;
    titleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    titleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [titleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *subtitleLabel = [NSTextField labelWithString:item.subtitle ?: @""];
    subtitleLabel.font = [NSFont systemFontOfSize:11 weight:NSFontWeightRegular];
    subtitleLabel.textColor = NSColor.secondaryLabelColor;
    subtitleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    subtitleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [subtitleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 5
                                            forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *badgeLabel = [NSTextField labelWithString:item.badge ?: @""];
    badgeLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
    badgeLabel.textColor = NSColor.secondaryLabelColor;
    badgeLabel.alignment = NSTextAlignmentRight;
    badgeLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [badgeLabel setContentHuggingPriority:NSLayoutPriorityRequired
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    [badgeLabel setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    [cell addSubview:titleLabel];
    [cell addSubview:subtitleLabel];
    [cell addSubview:badgeLabel];
    cell.textField = titleLabel;
    cell.titleLabel = titleLabel;
    cell.subtitleLabel = subtitleLabel;
    cell.badgeLabel = badgeLabel;

    [NSLayoutConstraint activateConstraints:@[
      [dot.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:10],
      [dot.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [dot.widthAnchor constraintEqualToConstant:dotSize],
      [dot.heightAnchor constraintEqualToConstant:dotSize],

      [titleLabel.leadingAnchor constraintEqualToAnchor:dot.trailingAnchor constant:8],
      [titleLabel.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],

      [subtitleLabel.leadingAnchor constraintEqualToAnchor:titleLabel.trailingAnchor constant:8],
      [subtitleLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],
      [subtitleLabel.trailingAnchor constraintLessThanOrEqualToAnchor:badgeLabel.leadingAnchor constant:-8],

      [badgeLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-10],
      [badgeLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],
    ]];
  }
  return cell;
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
  if (self.quiet) {
    return;
  }
  const NSInteger row = self.table.selectedRow;
  std::string itemId;
  if (row >= 0 && static_cast<NSUInteger>(row) < self.items.count) {
    const char *utf8 = self.items[static_cast<NSUInteger>(row)].itemId.UTF8String;
    if (utf8 != nullptr) {
      itemId = utf8;
    }
  }
  enqueue(PS_UI_EVENT_TABLE_SELECTION_CHANGED, windowOfControl(self.handle), self.handle, 0, std::move(itemId));
}

- (void)rowDoubleClicked:(id)sender {
  NSInteger row = self.table.clickedRow;
  if (row < 0) {
    row = self.table.selectedRow;
  }
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count) {
    return;
  }
  const char *utf8 = self.items[static_cast<NSUInteger>(row)].itemId.UTF8String;
  enqueue(PS_UI_EVENT_TABLE_ROW_ACTIVATED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}

- (void)menuNeedsUpdate:(NSMenu *)menu {
  [menu removeAllItems];
  const NSInteger row = self.table.clickedRow;
  self.clickedRow = row;
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count || self.contextMenuItems.count == 0) {
    return;
  }
  for (NSArray<NSString *> *pair in self.contextMenuItems) {
    if (pair.count < 2) {
      continue;
    }
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:pair[1]
                                                  action:@selector(contextMenuAction:)
                                           keyEquivalent:@""];
    item.target = self;
    item.representedObject = pair[0];
    [menu addItem:item];
  }
}

- (void)contextMenuAction:(NSMenuItem *)sender {
  if (self.clickedRow < 0 || static_cast<NSUInteger>(self.clickedRow) >= self.items.count) {
    return;
  }
  NSString *rowId = self.items[static_cast<NSUInteger>(self.clickedRow)].itemId;
  NSString *itemId = sender.representedObject;
  std::string payload = (rowId.UTF8String != nullptr ? rowId.UTF8String : "");
  payload.push_back('\x1F');
  payload += (itemId.UTF8String != nullptr ? itemId.UTF8String : "");
  enqueue(PS_UI_EVENT_TABLE_CONTEXT_MENU, windowOfControl(self.handle), self.handle, 0, std::move(payload));
}
@end

// Segment entry and custom view for ps_ui_segmented_bar_create.
@interface PSSegmentEntry : NSObject
@property(nonatomic) double weight;
@property(nonatomic, strong) NSColor *color;
@property(nonatomic, copy) NSString *tooltip;
@end

@implementation PSSegmentEntry
@end

@interface PSSegmentedBarView : NSView
@property(nonatomic, strong) NSMutableArray<PSSegmentEntry *> *segments;
@end

@implementation PSSegmentedBarView
- (void)drawRect:(NSRect)dirtyRect {
  [super drawRect:dirtyRect];
  const NSRect bounds = self.bounds;
  if (bounds.size.width <= 0 || bounds.size.height <= 0) {
    return;
  }
  const CGFloat radius = bounds.size.height / 2.0;
  NSBezierPath *track = [NSBezierPath bezierPathWithRoundedRect:bounds xRadius:radius yRadius:radius];
  [NSGraphicsContext saveGraphicsState];
  [track addClip];
  [[NSColor.labelColor colorWithAlphaComponent:0.12] setFill];
  [track fill];

  double total = 0.0;
  for (PSSegmentEntry *seg in self.segments) {
    if (seg.weight > 0.0) {
      total += seg.weight;
    }
  }
  if (total > 0.0) {
    const CGFloat gap = 1.5;
    const NSUInteger count = self.segments.count;
    const CGFloat usableWidth = MAX(0.0, bounds.size.width - gap * (count > 1 ? (count - 1) : 0));
    CGFloat x = 0.0;
    const CGFloat segRadius = MIN(3.0, radius);
    for (NSUInteger i = 0; i < count; ++i) {
      PSSegmentEntry *seg = self.segments[i];
      const CGFloat w = (i + 1 == count) ? MAX(0.0, bounds.size.width - x)
                                         : (usableWidth * (seg.weight / total));
      if (w > 0.5) {
        NSRect segRect = NSMakeRect(x, 0, w, bounds.size.height);
        NSBezierPath *segPath = [NSBezierPath bezierPathWithRoundedRect:segRect xRadius:segRadius yRadius:segRadius];
        [(seg.color ?: NSColor.controlAccentColor) setFill];
        [segPath fill];
      }
      x += w + gap;
    }
  }
  [NSGraphicsContext restoreGraphicsState];
}
@end

// Delegate for scrollable multi-line NSTextView text areas.
@interface PSTextAreaDelegate : NSObject <NSTextViewDelegate>
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet;
@property(nonatomic, weak) NSTextView *textView;
@end

@implementation PSTextAreaDelegate
- (void)textDidChange:(NSNotification *)notification {
  if (self.quiet || self.textView == nil) {
    return;
  }
  const char *utf8 = self.textView.string.UTF8String;
  enqueue(PS_UI_EVENT_TEXT_FIELD_CHANGED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}
@end

// The text views take files dropped on them as open requests instead of pasting their paths; other drags (text) are
// the text view's own. The class is applied to a text view after it is made (it adds no instance variables).
static NSArray<NSURL *> *droppedFileURLs(id<NSDraggingInfo> info) {
  return [info.draggingPasteboard readObjectsForClasses:@[ NSURL.class ]
                                                options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
}

@interface PSDropTextView : NSTextView
@end

@implementation PSDropTextView
- (NSArray<NSPasteboardType> *)acceptableDragTypes {
  return [[super acceptableDragTypes] arrayByAddingObject:NSPasteboardTypeFileURL];
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
  return droppedFileURLs(sender).count > 0 ? NSDragOperationCopy : [super draggingEntered:sender];
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
  return droppedFileURLs(sender).count > 0 ? NSDragOperationCopy : [super draggingUpdated:sender];
}

- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
  return droppedFileURLs(sender).count > 0 ? YES : [super prepareForDragOperation:sender];
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
  NSArray<NSURL *> *urls = droppedFileURLs(sender);
  if (urls.count == 0) {
    return [super performDragOperation:sender];
  }
  handleDroppedFiles(urls);
  return YES;
}
@end

// The markdown preview takes dropped files too (a web view would otherwise try to navigate to them, which the
// preview refuses, so nothing happened). The web view's class is made at run time, a subclass of WKWebView (WebKit
// is loaded only when a preview is first shown): a drag that carries files is an open request, any other drag is
// WebKit's own.
static Class dropWebViewClass() {
  static Class made = []() -> Class {
    Class base = webKitClass(@"WKWebView");
    if (base == Nil) {
      return Nil;
    }
    Class sub = objc_allocateClassPair(base, "PSDropWebView", 0);
    if (sub == Nil) {
      return Nil;
    }
    for (NSString *name in @[ @"draggingEntered:", @"draggingUpdated:" ]) {
      const SEL selector = NSSelectorFromString(name);
      const IMP original = class_getMethodImplementation(base, selector);
      class_addMethod(sub, selector,
                      imp_implementationWithBlock(^NSDragOperation(id receiver, id sender) {
                        if (droppedFileURLs(sender).count > 0) {
                          return NSDragOperationCopy;
                        }
                        return original != nullptr ? ((NSDragOperation(*)(id, SEL, id))original)(receiver, selector, sender)
                                                   : NSDragOperationNone;
                      }),
                      "Q@:@");
    }
    const std::string boolMethod = std::string(@encode(BOOL)) + "@:@";
    const SEL prepare = NSSelectorFromString(@"prepareForDragOperation:");
    const IMP originalPrepare = class_getMethodImplementation(base, prepare);
    class_addMethod(sub, prepare,
                    imp_implementationWithBlock(^BOOL(id receiver, id sender) {
                      if (droppedFileURLs(sender).count > 0) {
                        return YES;
                      }
                      return originalPrepare != nullptr ? ((BOOL(*)(id, SEL, id))originalPrepare)(receiver, prepare, sender) : NO;
                    }),
                    boolMethod.c_str());
    const SEL perform = NSSelectorFromString(@"performDragOperation:");
    const IMP originalPerform = class_getMethodImplementation(base, perform);
    class_addMethod(sub, perform,
                    imp_implementationWithBlock(^BOOL(id receiver, id sender) {
                      NSArray<NSURL *> *urls = droppedFileURLs(sender);
                      if (urls.count > 0) {
                        handleDroppedFiles(urls);
                        return YES;
                      }
                      return originalPerform != nullptr ? ((BOOL(*)(id, SEL, id))originalPerform)(receiver, perform, sender) : NO;
                    }),
                    boolMethod.c_str());
    objc_registerClassPair(sub);
    return sub;
  }();
  return made;
}

// A stand-in for the dragging information of a drop (the snapshot harness drops a file on the preview with it): the
// drop code only reads the pasteboard.
@interface PSFakeDrop : NSObject
@property(nonatomic, strong) NSPasteboard *draggingPasteboard;
@end

@implementation PSFakeDrop
@end

static void dropOnPreviewWeb(NSView *web, NSString *path) {
  NSPasteboard *board = [NSPasteboard pasteboardWithUniqueName];
  [board clearContents];
  [board writeObjects:@[ [NSURL fileURLWithPath:path] ]];
  PSFakeDrop *drop = [[PSFakeDrop alloc] init];
  drop.draggingPasteboard = board;
  ((NSDragOperation(*)(id, SEL, id))objc_msgSend)(web, NSSelectorFromString(@"draggingEntered:"), drop);
  ((BOOL(*)(id, SEL, id))objc_msgSend)(web, NSSelectorFromString(@"performDragOperation:"), drop);
}

namespace {

PSController *controller() {
  static PSController *instance = [[PSController alloc] init];
  return instance;
}

// The key equivalent AppKit takes for a named key of primec::ui::ParsedShortcut::key: one character, never the name.
// A key of one printable character is its own equivalent and is not looked up here. Returns nil for a name that is not
// a named key.
NSString *namedKeyEquivalent(const std::string &name) {
  struct NamedKey {
    const char *name;
    unichar character;
  };
  static const NamedKey table[] = {
      {"return", '\r'},
      {"tab", '\t'},
      {"escape", 0x1B},
      {"space", ' '},
      {"backspace", NSBackspaceCharacter}, // the Delete key of a Mac keyboard, which deletes backwards
      {"delete", NSDeleteFunctionKey},     // the forward delete key
      {"left", NSLeftArrowFunctionKey},
      {"right", NSRightArrowFunctionKey},
      {"up", NSUpArrowFunctionKey},
      {"down", NSDownArrowFunctionKey},
      {"home", NSHomeFunctionKey},
      {"end", NSEndFunctionKey},
      {"pageup", NSPageUpFunctionKey},
      {"pagedown", NSPageDownFunctionKey},
      {"f1", NSF1FunctionKey},
      {"f2", NSF2FunctionKey},
      {"f3", NSF3FunctionKey},
      {"f4", NSF4FunctionKey},
      {"f5", NSF5FunctionKey},
      {"f6", NSF6FunctionKey},
      {"f7", NSF7FunctionKey},
      {"f8", NSF8FunctionKey},
      {"f9", NSF9FunctionKey},
      {"f10", NSF10FunctionKey},
      {"f11", NSF11FunctionKey},
      {"f12", NSF12FunctionKey},
  };
  for (const NamedKey &entry : table) {
    if (name == entry.name) {
      return [NSString stringWithCharacters:&entry.character length:1];
    }
  }
  return nil;
}

// Maps the portable shortcut text ("cmd+shift+s", parsed once for every backend by primec::ui::parseShortcut) to a key
// equivalent and modifier mask; "cmd" is Command on macOS. Text that is not a shortcut gives an item without one.
void parseShortcut(const char *shortcut, NSString *__strong *key, NSEventModifierFlags *mask) {
  *key = @"";
  *mask = 0;
  const primec::ui::ParsedShortcut parsed = primec::ui::parseShortcut(shortcut);
  if (!parsed.valid) {
    return;
  }
  if (parsed.primary) {
    *mask |= NSEventModifierFlagCommand;
  }
  if (parsed.shift) {
    *mask |= NSEventModifierFlagShift;
  }
  if (parsed.alt) {
    *mask |= NSEventModifierFlagOption;
  }
  if (parsed.control) {
    *mask |= NSEventModifierFlagControl;
  }
  if (parsed.key.size() == 1) {
    *key = toNSString(parsed.key.c_str());
    return;
  }
  NSString *named = namedKeyEquivalent(parsed.key);
  *key = named != nil ? named : @"";
}

NSMenuItem *addMenuItem(NSMenu *menu, NSString *title, SEL action, id target, NSString *key,
                        NSEventModifierFlags mask, NSInteger itemTag) {
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
  item.keyEquivalentModifierMask = mask;
  item.target = target;
  item.tag = itemTag;
  [menu addItem:item];
  return item;
}

void buildApplicationMenu(NSString *appName) {
  NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@""];
  NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:appName action:nil keyEquivalent:@""];
  NSMenu *appMenu = [[NSMenu alloc] initWithTitle:appName];
  addMenuItem(appMenu, [@"About " stringByAppendingString:appName], @selector(orderFrontStandardAboutPanel:), NSApp,
              @"", 0, 0);
  [appMenu addItem:[NSMenuItem separatorItem]];
  addMenuItem(appMenu, [@"Quit " stringByAppendingString:appName], @selector(quitRequested:), controller(), @"q",
              NSEventModifierFlagCommand, 0);
  appItem.submenu = appMenu;
  [mainMenu addItem:appItem];
  NSApp.mainMenu = mainMenu;
}

NSView *findViewOfClass(NSView *root, NSString *className) {
  if (root == nil) {
    return nil;
  }
  if ([NSStringFromClass([root class]) isEqualToString:className]) {
    return root;
  }
  for (NSView *child in root.subviews) {
    if (NSView *found = findViewOfClass(child, className)) {
      return found;
    }
  }
  return nil;
}

void collectViewsOfClass(NSView *root, NSString *className, std::vector<NSView *> &out) {
  if (root == nil) {
    return;
  }
  if ([NSStringFromClass([root class]) isEqualToString:className]) {
    out.push_back(root);
  }
  for (NSView *child in root.subviews) {
    collectViewsOfClass(child, className, out);
  }
}

// The visible window of the pop-up menu being tracked, if any.
NSWindow *openMenuWindow(NSWindow *except) {
  for (NSWindow *candidate in NSApp.windows) {
    if (candidate != except && candidate.isVisible &&
        [NSStringFromClass([candidate class]) containsString:@"Menu"]) {
      return candidate;
    }
  }
  return nil;
}

void dumpViews(NSView *view, int depth);

void captureSnapshot(NSWindow *menuWindow = nil) {
  State &s = state();
  NSWindow *window = liveWindow(s.snapshotWindow);
  s.snapshotTaken = true;
  if (window == nil) {
    return;
  }
  NSView *view = window.contentView.superview != nil ? window.contentView.superview : window.contentView;
  NSRect bounds = view.bounds;
  if (bounds.size.width <= 0 || bounds.size.height <= 0) {
    std::fprintf(stderr, "native ui: frame view is %gx%g; window frame %gx%g, content %s %gx%g\n",
                 bounds.size.width, bounds.size.height, window.frame.size.width, window.frame.size.height,
                 window.contentView != nil ? NSStringFromClass([window.contentView class]).UTF8String : "nil",
                 window.contentView.bounds.size.width, window.contentView.bounds.size.height);
    view = window.contentView;
    bounds = view.bounds;
  }
  NSBitmapImageRep *rep = [view bitmapImageRepForCachingDisplayInRect:bounds];
  if (rep == nil) {
    std::fprintf(stderr, "native ui: no bitmap for a %gx%g view\n", bounds.size.width, bounds.size.height);
    return;
  }
  if (std::getenv("PRIMESTRUCT_UI_DUMP_WINDOW") != nullptr) {
    dumpViews(view, 0);
  }
  [view cacheDisplayInRect:bounds toBitmapImageRep:rep];
  drawPreviewWeb(s.snapshotWindow, view, rep);
  if (menuWindow != nil) {
    // An open menu is a window of its own: draw it over the picture at its place.
    // The glass backdrop of a pop-up menu does not draw offscreen, but its item
    // table does; the backdrop is filled in below.
    NSView *menuView = findViewOfClass(menuWindow.contentView.superview, @"NSMenuScrollView");
    if (menuView == nil) {
      menuView = menuWindow.contentView;
    }
    NSBitmapImageRep *menuRep = [menuView bitmapImageRepForCachingDisplayInRect:menuView.bounds];
    if (menuRep != nil) {
      [menuView cacheDisplayInRect:menuView.bounds toBitmapImageRep:menuRep];
      NSBitmapImageRep *combined = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                           pixelsWide:rep.pixelsWide
                                                                           pixelsHigh:rep.pixelsHigh
                                                                        bitsPerSample:8
                                                                      samplesPerPixel:4
                                                                             hasAlpha:YES
                                                                             isPlanar:NO
                                                                       colorSpaceName:NSCalibratedRGBColorSpace
                                                                          bytesPerRow:0
                                                                         bitsPerPixel:0];
      combined.size = rep.size;
      NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:combined];
      [NSGraphicsContext saveGraphicsState];
      NSGraphicsContext.currentContext = context;
      [rep drawInRect:NSMakeRect(0, 0, rep.size.width, rep.size.height)];
      const NSRect frame = menuWindow.frame;
      const NSRect place = NSMakeRect(frame.origin.x - window.frame.origin.x, frame.origin.y - window.frame.origin.y,
                                      frame.size.width, frame.size.height);
      NSBezierPath *backdrop = [NSBezierPath bezierPathWithRoundedRect:place xRadius:10 yRadius:10];
      [[NSColor colorWithWhite:0.24 alpha:1.0] setFill];
      [backdrop fill];
      [[NSColor colorWithWhite:0.4 alpha:1.0] setStroke];
      backdrop.lineWidth = 1;
      [backdrop stroke];
      // Each row draws itself (text, shortcut, separator) on the backdrop.
      std::vector<NSView *> rows;
      collectViewsOfClass(menuWindow.contentView.superview, @"NSContextMenuItemView", rows);
      for (NSView *row : rows) {
        NSBitmapImageRep *rowRep = [row bitmapImageRepForCachingDisplayInRect:row.bounds];
        if (rowRep == nil) {
          continue;
        }
        [row cacheDisplayInRect:row.bounds toBitmapImageRep:rowRep];
        const NSRect inWindow = [row convertRect:row.bounds toView:nil];
        [rowRep drawInRect:NSMakeRect(place.origin.x + inWindow.origin.x, place.origin.y + inWindow.origin.y,
                                      inWindow.size.width, inWindow.size.height)
                  fromRect:NSZeroRect
                 operation:NSCompositingOperationSourceOver
                  fraction:1.0
            respectFlipped:YES
                     hints:nil];
      }
      [NSGraphicsContext restoreGraphicsState];
      rep = combined;
    }
  }
  NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
  NSString *path = toNSString(s.snapshotPath.c_str());
  NSError *error = nil;
  if (png == nil || ![png writeToFile:path options:NSDataWritingAtomic error:&error]) {
    std::fprintf(stderr, "native ui: could not write snapshot %s: %s\n", s.snapshotPath.c_str(),
                 error != nil ? error.localizedDescription.UTF8String : "no PNG data");
  }
}

void dumpViews(NSView *view, int depth) {
  if (view == nil || depth > 8) {
    return;
  }
  std::fprintf(stderr, "%*s%s %g,%g %gx%g\n", depth * 2, "", NSStringFromClass([view class]).UTF8String,
               view.frame.origin.x, view.frame.origin.y, view.frame.size.width, view.frame.size.height);
  for (NSView *child in view.subviews) {
    dumpViews(child, depth + 1);
  }
}

// PRIMESTRUCT_UI_TABS_REPORT: the tabs of the snapshot window in tab-bar order, one line each (its path, or its
// title when it has none, with "*" before the selected one; whether it has its toolbar and preview page, or they
// wait until it is shown), and how many windows there were at the first frame.
void writeTabsReport() {
  State &s = state();
  NSWindow *window = liveWindow(s.snapshotWindow);
  NSMutableString *body = [NSMutableString stringWithFormat:@"first_frame=%d\nwindows_at_first_frame=%zu\n",
                                                            s.firstFrameDelivered ? 1 : 0, s.windowsAtFirstFrame];
  // The launch work turned off (TODO-5756): window restoration, and on the first text view completion, inline
  // predictions and Writing Tools.
  const auto content = s.windowContent.find(s.snapshotWindow);
  NSTextView *firstText = content != s.windowContent.end() ? textView(content->second) : nil;
  if (firstText != nil) {
    int predictions = 0;
    int writingTools = 0;
    if (@available(macOS 14.0, *)) {
      predictions = firstText.inlinePredictionType == NSTextInputTraitTypeNo ? 0 : 1;
    }
    if (@available(macOS 15.0, *)) {
      writingTools = firstText.writingToolsBehavior == NSWritingToolsBehaviorNone ? 0 : 1;
    }
    [body appendFormat:@"restoration=%d completion=%d predictions=%d writing_tools=%d\n",
                       [NSUserDefaults.standardUserDefaults boolForKey:@"ApplePersistenceIgnoreState"] ? 0 : 1,
                       firstText.automaticTextCompletionEnabled ? 1 : 0, predictions, writingTools];
  }
  NSArray<NSWindow *> *tabs = window == nil ? @[] : window.tabbedWindows.count > 0 ? window.tabbedWindows : @[ window ];
  NSWindow *selected = window.tabGroup != nil ? window.tabGroup.selectedWindow : window;
  for (NSWindow *tab in tabs) {
    const uint64_t handle = handleOf(tab);
    const auto path = s.windowPaths.find(handle);
    NSString *name = path != s.windowPaths.end() ? toNSString(path->second.c_str()) : tab.title;
    // What the tab has built: its toolbar (or one waiting until it is shown) and its preview's page.
    NSString *toolbar = tab.toolbar != nil ? @"yes" : s.pendingToolbars.count(handle) != 0 ? @"waiting" : @"none";
    NSString *page = s.previewWebs.count(handle) != 0           ? @"web"
                     : s.previewPlaceholders.count(handle) != 0 ? @"waiting"
                                                                 : @"none";
    [body appendFormat:@"tab=%@%@ toolbar=%@ page=%@\n", tab == selected ? @"*" : @"", name, toolbar, page];
  }
  // The menus of the selected tab's toolbar (a markdown toolbar's Heading, Blocks and Table): one line each, the item
  // titles in order with "-" for a separator.
  for (NSToolbarItem *item in selected.toolbar.items) {
    if (![item isKindOfClass:NSMenuToolbarItem.class]) {
      continue;
    }
    NSMutableArray<NSString *> *titles = [NSMutableArray array];
    for (NSMenuItem *entry in static_cast<NSMenuToolbarItem *>(item).menu.itemArray) {
      [titles addObject:entry.separatorItem ? @"-" : entry.title];
    }
    [body appendFormat:@"toolbar_menu=%@: %@\n", item.label, [titles componentsJoinedByString:@"|"]];
  }
  [body writeToFile:toNSString(s.snapshotTabsReportPath.c_str()) atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

// Snapshot of the window with the named menu-bar menu open.
void captureWithOpenMenu(const std::string &name) {
  State &s = state();
  NSWindow *window = liveWindow(s.snapshotWindow);
  NSMenuItem *item = [NSApp.mainMenu itemWithTitle:toNSString(name.c_str())];
  NSMenu *menu = item.submenu;
  if (window == nil || menu == nil) {
    std::fprintf(stderr, "native ui: no menu named %s; taking the plain snapshot\n", name.c_str());
    captureSnapshot();
    return;
  }
  NSTimer *timer = [NSTimer timerWithTimeInterval:1.0
                                          repeats:NO
                                            block:^(NSTimer *) {
                                              NSWindow *open = openMenuWindow(window);
                                              if (open == nil) {
                                                std::fprintf(stderr, "native ui: the menu window was not found\n");
                                              }
                                              if (std::getenv("PRIMESTRUCT_UI_DUMP_VIEWS") != nullptr && open != nil) {
                                                std::fprintf(stderr, "menu window %s frame %g,%g %gx%g\n",
                                                             NSStringFromClass([open class]).UTF8String,
                                                             open.frame.origin.x, open.frame.origin.y,
                                                             open.frame.size.width, open.frame.size.height);
                                                dumpViews(open.contentView.superview, 0);
                                              }
                                              captureSnapshot(open);
                                              [menu cancelTracking];
                                            }];
  [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSRunLoopCommonModes];
  NSView *content = window.contentView;
  // Just below the top edge of the content, whichever way its y axis points.
  const CGFloat top = content.isFlipped ? 2 : content.bounds.size.height - 2;
  [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(8, top) inView:content];
  if (!s.snapshotTaken) {
    // Tracking ended before the timer fired (the window server closed the menu, for
    // instance because the user switched apps): still leave a picture of the window.
    std::fprintf(stderr, "native ui: the menu closed early; taking the plain snapshot\n");
    captureSnapshot();
  }
}

} // namespace

static std::vector<std::string> recentFilePaths() {
  State &s = state();
  if (s.prefOverridesActive) {
    return s.recentOverride;
  }
  // The list is kept in the app's own defaults: the system recent documents are tied to the app's
  // code signature and bundle, so they are lost whenever the app is replaced by an update.
  std::vector<std::string> paths;
  for (NSString *path in [NSUserDefaults.standardUserDefaults stringArrayForKey:@"ps.recent.files"]) {
    paths.push_back(path.UTF8String);
  }
  return paths;
}

static void storeRecentFilePaths(const std::vector<std::string> &paths) {
  NSMutableArray<NSString *> *list = [NSMutableArray array];
  for (const std::string &path : paths) {
    [list addObject:toNSString(path.c_str())];
  }
  [NSUserDefaults.standardUserDefaults setObject:list forKey:@"ps.recent.files"];
}

// The bar of line numbers to the left of a text view: one number per paragraph (the layout fragments
// of TextKit 2, so wrapped lines carry none), drawn for the visible part only. Counting the
// newlines before the first visible paragraph is cached between redraws and dropped on every edit
// of the characters.
@interface PSLineNumberRuler : NSRulerView
- (instancetype)initForTextView:(NSTextView *)textView scrollView:(NSScrollView *)scrollView;
@end

@implementation PSLineNumberRuler {
  __weak NSTextView *_textView;
  NSUInteger _cachedOffset;
  NSUInteger _cachedNewlines;
  NSUInteger _totalLines;
}

static NSUInteger countNewlines(NSString *text, NSUInteger from, NSUInteger to) {
  unichar buffer[2048];
  NSUInteger count = 0;
  while (from < to) {
    const NSUInteger chunk = std::min<NSUInteger>(2048, to - from);
    [text getCharacters:buffer range:NSMakeRange(from, chunk)];
    for (NSUInteger i = 0; i < chunk; ++i) {
      count += buffer[i] == '\n' ? 1 : 0;
    }
    from += chunk;
  }
  return count;
}

- (instancetype)initForTextView:(NSTextView *)textView scrollView:(NSScrollView *)scrollView {
  self = [super initWithScrollView:scrollView orientation:NSVerticalRuler];
  if (self != nil) {
    _textView = textView;
    self.clientView = textView;
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [center addObserver:self
               selector:@selector(storageEdited:)
                   name:NSTextStorageDidProcessEditingNotification
                 object:textView.textStorage];
    scrollView.contentView.postsBoundsChangedNotifications = YES;
    [center addObserver:self
               selector:@selector(scrolled:)
                   name:NSViewBoundsDidChangeNotification
                 object:scrollView.contentView];
    [self recount];
  }
  return self;
}

- (void)dealloc {
  [NSNotificationCenter.defaultCenter removeObserver:self];
}

- (void)recount {
  NSString *text = _textView.string;
  _cachedOffset = 0;
  _cachedNewlines = 0;
  _totalLines = 1 + countNewlines(text, 0, text.length);
  NSUInteger digits = 1;
  for (NSUInteger lines = _totalLines; lines >= 10; lines /= 10) {
    ++digits;
  }
  NSFont *font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
  const CGFloat digitWidth = [@"0" sizeWithAttributes:@{NSFontAttributeName : font}].width;
  const CGFloat thickness = std::max<CGFloat>(32, std::ceil(digitWidth * std::max<NSUInteger>(digits, 2) + 18));
  if (thickness != self.ruleThickness) {
    self.ruleThickness = thickness;
  }
  self.needsDisplay = YES;
}

- (void)storageEdited:(NSNotification *)note {
  NSTextStorage *storage = note.object;
  if ((storage.editedMask & NSTextStorageEditedCharacters) != 0) {
    [self recount];
  }
}

- (void)scrolled:(NSNotification *)note {
  self.needsDisplay = YES;
}

- (NSUInteger)newlinesBefore:(NSUInteger)offset text:(NSString *)text {
  if (offset < _cachedOffset) {
    _cachedOffset = 0;
    _cachedNewlines = 0;
  }
  _cachedNewlines += countNewlines(text, _cachedOffset, offset);
  _cachedOffset = offset;
  return _cachedNewlines;
}

- (void)drawHashMarksAndLabelsInRect:(NSRect)rect {
  NSTextView *textView = _textView;
  NSTextLayoutManager *layout = textView.textLayoutManager;
  // Only the bar's own strip: the dirty rect can be larger than the ruler (a snapshot of an ancestor).
  const NSRect strip = NSIntersectionRect(rect, self.bounds);
  [NSColor.controlBackgroundColor setFill];
  NSRectFill(strip);
  [NSColor.separatorColor setFill];
  NSRectFill(NSMakeRect(NSMaxX(self.bounds) - 1, strip.origin.y, 1, strip.size.height));
  if (textView == nil || layout == nil) {
    return;
  }
  NSFont *font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
  NSDictionary *attributes = @{NSFontAttributeName : font, NSForegroundColorAttributeName : NSColor.secondaryLabelColor};
  NSString *text = textView.string;
  const NSPoint origin = textView.textContainerOrigin;
  const CGFloat visibleBottom = NSMaxY(textView.visibleRect);
  NSTextRange *viewport = layout.textViewportLayoutController.viewportRange;
  id<NSTextLocation> start = viewport != nil ? viewport.location : layout.documentRange.location;
  const NSInteger startOffset = [layout offsetFromLocation:layout.documentRange.location toLocation:start];
  __block NSUInteger line = 1 + [self newlinesBefore:(NSUInteger)std::max<NSInteger>(startOffset, 0) text:text];
  __block CGFloat lastBottom = origin.y;
  __block CGFloat lastTop = origin.y;
  __block NSTextLineFragment *lastLine = nil;
  __block BOOL reachedEnd = YES;
  void (^drawNumber)(NSUInteger, CGFloat, CGFloat) = ^(NSUInteger number, CGFloat top, CGFloat height) {
    NSString *label = [NSString stringWithFormat:@"%lu", (unsigned long)number];
    const NSSize size = [label sizeWithAttributes:attributes];
    const CGFloat y = [self convertPoint:NSMakePoint(0, top) fromView:textView].y;
    if (y + height < rect.origin.y || y > NSMaxY(rect)) {
      return;
    }
    [label drawAtPoint:NSMakePoint(NSMaxX(self.bounds) - 7 - size.width, y + (height - size.height) / 2)
        withAttributes:attributes];
  };
  // The viewport controller has laid out what is visible; forcing layout from a draw would disturb it.
  const NSTextLayoutFragmentEnumerationOptions options =
      viewport != nil ? NSTextLayoutFragmentEnumerationOptionsNone : NSTextLayoutFragmentEnumerationOptionsEnsuresLayout;
  [layout enumerateTextLayoutFragmentsFromLocation:start
                                           options:options
                                        usingBlock:^BOOL(NSTextLayoutFragment *fragment) {
                                          const CGRect frame = fragment.layoutFragmentFrame;
                                          const CGFloat top = frame.origin.y + origin.y;
                                          if (top > visibleBottom) {
                                            reachedEnd = NO;
                                            return NO;
                                          }
                                          NSTextLineFragment *first = fragment.textLineFragments.firstObject;
                                          const CGFloat height =
                                              first != nil ? first.typographicBounds.size.height : frame.size.height;
                                          drawNumber(line, top, height);
                                          ++line;
                                          lastBottom = top + frame.size.height;
                                          lastTop = top;
                                          lastLine = fragment.textLineFragments.lastObject;
                                          return YES;
                                        }];
  // The empty last paragraph after a final newline is the empty last line fragment of the paragraph
  // before it (or, in an empty text, the first line).
  if (reachedEnd && line <= _totalLines) {
    CGFloat top = lastBottom;
    CGFloat height = font.pointSize + 4;
    if (lastLine != nil && lastLine.characterRange.length == 0) {
      top = lastTop + lastLine.typographicBounds.origin.y;
      height = lastLine.typographicBounds.size.height;
    }
    if (top <= visibleBottom) {
      drawNumber(line, top, height);
    }
  }
}

@end

namespace {
// What a snapshot run exits with when the process it watches is gone (TODO-5823).
constexpr int OrphanedSnapshotExit = 70;

// PRIMESTRUCT_UI_MEMORY_REPORT=<path> (a snapshot run only): the footprints of the app and of each preview's web
// content process, written before the picture is taken (NativeUiAppKitMemoryReport.h).
// PRIMESTRUCT_UI_MEMORY_REFRESHES=1,50,200 refreshes every preview that many times first, one refresh per loop turn
// once the page of the one before has loaded, and samples after each count.
void startMemoryReport() {
  const char *path = std::getenv("PRIMESTRUCT_UI_MEMORY_REPORT");
  if (path == nullptr || *path == '\0') {
    return;
  }
  std::vector<int> steps;
  if (const char *list = std::getenv("PRIMESTRUCT_UI_MEMORY_REFRESHES"); list != nullptr) {
    for (const char *at = list; *at != '\0';) {
      char *end = nullptr;
      const long count = std::strtol(at, &end, 10);
      if (end == at) {
        break;
      }
      if (count > 0) {
        steps.push_back(static_cast<int>(count));
      }
      at = *end == ',' ? end + 1 : end;
    }
  }
  primec::ui::appkit::memoryReportBegin(path, steps);
}

// The previews' web views, in window order.
std::vector<std::pair<uint64_t, NSView *>> memoryReportPages() {
  std::vector<std::pair<uint64_t, NSView *>> ordered(state().previewWebs.begin(), state().previewWebs.end());
  std::sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  return ordered;
}

std::vector<NSView *> memoryReportViews() {
  std::vector<NSView *> views;
  for (const auto &entry : memoryReportPages()) {
    views.push_back(entry.second);
  }
  return views;
}

// True while scripted refreshes remain; the report is written once they are done.
bool advanceMemoryReport() {
  static bool written = false;
  const bool more = primec::ui::appkit::memoryReportAdvance(memoryReportViews(), [] {
    // PRIMESTRUCT_UI_MEMORY_EDIT=1: every refresh follows a real edit (a paragraph added in the middle of the text),
    // not a refresh of the same text.
    static const bool edit = std::getenv("PRIMESTRUCT_UI_MEMORY_EDIT") != nullptr;
    static int edits = 0;
    for (const auto &entry : memoryReportPages()) {
      const auto content = state().windowContent.find(entry.first);
      if (NSTextView *view = edit && content != state().windowContent.end() ? textView(content->second) : nil) {
        NSString *added = [NSString stringWithFormat:@"\n\nEdited paragraph %d.\n\n", ++edits];
        [view.textStorage replaceCharactersInRange:NSMakeRange(view.string.length / 2, 0) withString:added];
      }
      renderPreview(entry.first);
    }
  });
  if (!more && !written) {
    written = true;
    primec::ui::appkit::memoryReportWrite();
  }
  return more;
}

// After the picture: one more sample (the picture's own cost), written over the report.
void finishMemoryReport() {
  if (primec::ui::appkit::memoryReportEnabled()) {
    primec::ui::appkit::memoryReportSample("after_picture", memoryReportViews());
    primec::ui::appkit::memoryReportWrite();
  }
}

[[noreturn]] void endOrphanedSnapshotRun(pid_t watched) {
  std::fprintf(stderr, "native ui: snapshot run ended: the process that started it (pid %d) is gone\n",
               static_cast<int>(watched));
  std::_Exit(OrphanedSnapshotExit);
}

// Ends a snapshot run as soon as the process that started it exits (CTest killing a driver at its time limit, a shell
// that started the app in the background and left): a thread blocked on a kqueue NOTE_EXIT of that process. It is the
// parent, or PRIMESTRUCT_UI_WATCH_PID for a run that Launch Services started (`open -a`: the parent is launchd, which
// is not watched). A process already gone when the watch starts ends the run at once.
void guardSnapshotRun() {
  pid_t watched = getppid();
  if (const char *pid = std::getenv("PRIMESTRUCT_UI_WATCH_PID"); pid != nullptr && *pid != '\0') {
    watched = static_cast<pid_t>(std::atoi(pid));
  }
  if (watched <= 1) {
    return;
  }
  const int queue = kqueue();
  if (queue < 0) {
    return;
  }
  struct kevent change;
  EV_SET(&change, static_cast<uintptr_t>(watched), EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, nullptr);
  if (kevent(queue, &change, 1, nullptr, 0, nullptr) != 0) {
    const int error = errno;
    close(queue);
    if (error == ESRCH) {
      endOrphanedSnapshotRun(watched);
    }
    return;
  }
  std::thread([queue, watched] {
    struct kevent fired;
    while (kevent(queue, nullptr, 0, &fired, 1, nullptr) < 0 && errno == EINTR) {
    }
    endOrphanedSnapshotRun(watched);
  }).detach();
}
} // namespace

extern "C" {

int32_t ps_ui_abi_version(void) { requireOwnerThread("ps_ui_abi_version"); return PS_UI_ABI_VERSION; }

bool ps_ui_init(const char *appName) {
  requireOwnerThread("ps_ui_init");
  State &s = state();
  if (s.initialized) {
    return false;
  }
  @autoreleasepool {
    if (const char *path = std::getenv("PRIMESTRUCT_UI_SNAPSHOT"); path != nullptr && *path != '\0') {
      s.snapshotPath = path;
      s.snapshotHold = std::getenv("PRIMESTRUCT_UI_SNAPSHOT_HOLD") != nullptr;
      startMemoryReport();
      guardSnapshotRun();
      if (s.snapshotHold) {
        // The guard watches its process now (scripts/start_orphaned_snapshot_run.py waits for this line).
        std::fputs("native ui: snapshot run held\n", stdout);
        std::fflush(stdout);
      }
    }
    if (const char *open = std::getenv("PRIMESTRUCT_UI_OPEN"); open != nullptr && *open != '\0') {
      s.snapshotOpenPath = open;
    }
    if (const char *commands = std::getenv("PRIMESTRUCT_UI_COMMANDS"); commands != nullptr && *commands != '\0') {
      s.snapshotCommands = commands;
      if (s.snapshotCommands[0] == '+') { // "+120": sent after PRIMESTRUCT_UI_OPEN has loaded its file
        s.snapshotCommands.erase(0, 1);
        s.snapshotCommandsAfterOpen = true;
      }
    }
    if (const char *select = std::getenv("PRIMESTRUCT_UI_SELECT"); select != nullptr && *select != '\0') {
      s.snapshotSelect = select;
    }
    if (const char *undo = std::getenv("PRIMESTRUCT_UI_UNDO"); undo != nullptr && *undo != '\0') {
      s.snapshotUndoCount = std::atoi(undo);
    }
    if (const char *menu = std::getenv("PRIMESTRUCT_UI_MENU"); menu != nullptr && *menu != '\0') {
      s.snapshotMenu = menu;
    }
    if (const char *scroll = std::getenv("PRIMESTRUCT_UI_SCROLL"); scroll != nullptr && *scroll != '\0') {
      s.snapshotScroll = scroll;
    }
    if (const char *click = std::getenv("PRIMESTRUCT_UI_CLICK"); click != nullptr && *click != '\0') {
      s.snapshotClicks = click;
    }
    if (const char *caret = std::getenv("PRIMESTRUCT_UI_CARET"); caret != nullptr && *caret != '\0') {
      s.snapshotCaretLine = std::atoi(caret);
    }
    s.snapshotTypeAfterScroll = std::getenv("PRIMESTRUCT_UI_TYPE_AFTER_SCROLL") != nullptr;
    if (const char *drop = std::getenv("PRIMESTRUCT_UI_DROP"); drop != nullptr && *drop != '\0') {
      s.snapshotDrop = drop;
    }
    if (const char *drop = std::getenv("PRIMESTRUCT_UI_DROP_PREVIEW"); drop != nullptr && *drop != '\0') {
      s.snapshotDropPreview = drop;
    }
    if (const char *request = std::getenv("PRIMESTRUCT_UI_OPEN_FILE_EVENT"); request != nullptr && *request != '\0') {
      if (request[0] == '!') {
        // "!path": the request is there before the program's first wait, as when the Finder launches the app to open
        // a document.
        enqueue(PS_UI_EVENT_OPEN_FILE, 0, 0, 0, request + 1);
      } else {
        s.snapshotOpenFileEvent = request;
      }
    }
    if (const char *await = std::getenv("PRIMESTRUCT_UI_AWAIT_OPEN_FILE"); await != nullptr) {
      s.snapshotAwaitOpenFile = await;
    }
    if (const char *slices = std::getenv("PRIMESTRUCT_UI_OPEN_FILE_EVENT_SLICES"); slices != nullptr && *slices != '\0') {
      s.snapshotOpenFileSlices = std::atoi(slices);
    }
    if (const char *tabs = std::getenv("PRIMESTRUCT_UI_TABS_REPORT"); tabs != nullptr && *tabs != '\0') {
      s.snapshotTabsReportPath = tabs;
    }
    if (const char *report = std::getenv("PRIMESTRUCT_UI_REPORT"); report != nullptr && *report != '\0') {
      s.snapshotReportPath = report;
    }
    s.snapshotOpenOnLoad = std::getenv("PRIMESTRUCT_UI_OPEN_ON_LOAD") != nullptr;
    if (const char *typed = std::getenv("PRIMESTRUCT_UI_TYPE"); typed != nullptr && *typed != '\0') {
      s.snapshotTypeText = typed;
      for (size_t at = s.snapshotTypeText.find("\\n"); at != std::string::npos;
           at = s.snapshotTypeText.find("\\n", at + 1)) {
        s.snapshotTypeText.replace(at, 2, "\n");
      }
    }
    if (const char *prefs = std::getenv("PRIMESTRUCT_UI_PREFS"); prefs != nullptr) {
      s.prefOverridesActive = true;
      const std::string list = prefs;
      for (size_t start = 0; start < list.size();) {
        size_t comma = list.find(',', start);
        comma = comma == std::string::npos ? list.size() : comma;
        const std::string item = list.substr(start, comma - start);
        const size_t equals = item.find('=');
        if (equals != std::string::npos) {
          s.prefOverrides[item.substr(0, equals)] = item.substr(equals + 1) == "1";
          s.intOverrides[item.substr(0, equals)] = std::atoi(item.substr(equals + 1).c_str());
        }
        start = comma + 1;
      }
    }
    if (const char *lists = std::getenv("PRIMESTRUCT_UI_LISTS"); lists != nullptr) {
      // PRIMESTRUCT_UI_LISTS=session.files=/a:/b;session.previews=0:1 presets list preferences.
      s.prefOverridesActive = true;
      const std::string all = lists;
      for (size_t start = 0; start < all.size();) {
        size_t semicolon = all.find(';', start);
        semicolon = semicolon == std::string::npos ? all.size() : semicolon;
        const std::string item = all.substr(start, semicolon - start);
        const size_t equals = item.find('=');
        if (equals != std::string::npos) {
          std::vector<std::string> &values = s.listOverrides[item.substr(0, equals)];
          const std::string list = item.substr(equals + 1);
          for (size_t from = 0; from < list.size();) {
            size_t colon = list.find(':', from);
            colon = colon == std::string::npos ? list.size() : colon;
            values.push_back(list.substr(from, colon - from));
            from = colon + 1;
          }
        }
        start = semicolon + 1;
      }
    }
    if (const char *recent = std::getenv("PRIMESTRUCT_UI_RECENT"); recent != nullptr) {
      s.prefOverridesActive = true;
      const std::string list = recent;
      for (size_t start = 0; start < list.size();) {
        size_t colon = list.find(':', start);
        colon = colon == std::string::npos ? list.size() : colon;
        if (colon > start) {
          s.recentOverride.push_back(list.substr(start, colon - start));
        }
        start = colon + 1;
      }
    }
    if (!s.snapshotPath.empty()) {
      s.prefOverridesActive = true;
    }
    // Launch work an editor has no use for (TODO-5756): no window restoration (the program brings its session back
    // itself; AppKit would look its saved state up), no AutoFill heuristics on the text views (they start the AutoFill
    // helper process), and no Writing Tools items added to the menus. Registered defaults, so a person's own setting
    // still wins.
    [NSUserDefaults.standardUserDefaults registerDefaults:@{
      @"ApplePersistenceIgnoreState" : @YES,
      @"ApplePersistenceIgnoreStateQuietly" : @YES,
      @"NSQuitAlwaysKeepsWindows" : @NO,
      @"NSAutoFillHeuristicsEnabled" : @NO,
      @"NSEnableTextInputContextBasedAutoFill" : @NO,
      @"NSAutoFillSystemInsertMenuEnabled" : @NO,
      @"NSMenuDoesNotAutomaticallyInsertWritingToolsItems" : @YES,
    }];
    {
      primec::ui::appkit::MemoryPhase phase("nsapplication_shared");
      [NSApplication sharedApplication];
    }
    // Snapshot runs stay out of the user's way: no Dock icon and no activation, so the app the user works in keeps
    // the keyboard. Accessory is not enough (the app still became active once its window was shown); Prohibited
    // cannot become active at all. The open-menu snapshot (PRIMESTRUCT_UI_MENU) needs an active app to track the
    // menu, so it keeps Accessory.
    [NSApp setActivationPolicy:s.snapshotPath.empty()   ? NSApplicationActivationPolicyRegular
                               : s.snapshotMenu.empty() ? NSApplicationActivationPolicyProhibited
                                                        : NSApplicationActivationPolicyAccessory];
    NSApp.delegate = controller();
    {
      primec::ui::appkit::MemoryPhase phase("application_menu");
      buildApplicationMenu(toNSString(appName));
    }
    if (!s.snapshotPath.empty()) {
      // A snapshot run that became the active app took the keyboard from the user. Outside the open-menu step that
      // is a bug, so the run exits with status 3 at the end and every AppKit test driver fails on it
      // (cmake/NativeUiTestGuards.cmake).
      static bool tookFocus = false;
      const bool mayActivate = !s.snapshotMenu.empty();
      [[NSNotificationCenter defaultCenter] addObserverForName:NSApplicationDidBecomeActiveNotification
                                                        object:NSApp
                                                         queue:nil
                                                    usingBlock:^(NSNotification *) {
                                                      std::fprintf(stderr, "native ui: snapshot run took focus\n");
                                                      tookFocus = !mayActivate;
                                                    }];
      std::atexit([] {
        if (tookFocus) {
          std::fflush(nullptr);
          std::_Exit(3);
        }
      });
    }
    {
      primec::ui::appkit::MemoryPhase phase("finish_launching");
      [NSApp finishLaunching];
    }
  }
  s.initialized = true;
  s.owner = std::this_thread::get_id();
  return true;
}

void ps_ui_quit(void) {
  requireOwnerThread("ps_ui_quit");
  if (usable()) {
    state().quitting = true;
    state().folderWatches.clear();
    // The children that still run end with the app (the host kills them and joins its threads, which does not wait for them).
    state().processes.clear();
    state().processHost.reset();
  }
}

int32_t ps_ui_platform(void) { requireOwnerThread("ps_ui_platform"); return PS_UI_PLATFORM_MACOS; }

namespace {
bool attachPreviewWeb(uint64_t window);

// A tab that was behind the selected one and is shown now gets what it was waiting for: its toolbar (with the segment
// the program chose) and its preview's web view.
void realizeShownTabs() {
  State &s = state();
  if (s.pendingToolbars.empty() && s.previewPlaceholders.empty()) {
    return;
  }
  std::vector<uint64_t> ready;
  for (const auto &entry : s.pendingToolbars) {
    NSWindow *w = liveWindow(entry.first);
    if (w != nil && !isBackgroundTab(w)) {
      ready.push_back(entry.first);
    }
  }
  for (const uint64_t window : ready) {
    const uint64_t toolbar = s.pendingToolbars[window];
    s.pendingToolbars.erase(window);
    const auto chosen = s.toolbarSelected.find(window);
    const int32_t command = chosen != s.toolbarSelected.end() ? chosen->second : -1;
    ps_ui_window_set_toolbar(window, toolbar);
    if (command >= 0) {
      ps_ui_window_toolbar_select(window, command);
    }
  }
  ready.clear();
  for (const auto &entry : s.previewPlaceholders) {
    NSWindow *w = liveWindow(entry.first);
    if (w != nil && !isBackgroundTab(w)) {
      ready.push_back(entry.first);
    }
  }
  for (const uint64_t window : ready) {
    attachPreviewWeb(window);
  }
}
} // namespace

namespace {
void noteProcessEventTaken(const PendingEvent &event);
} // namespace

int32_t ps_ui_wait_event(void) {
  requireOwnerThread("ps_ui_wait_event");
  if (!usable()) {
    return PS_UI_EVENT_NONE;
  }
  State &s = state();
  s.current = PendingEvent{};
  primec::ui::appkit::memoryReportSampleOnce("loop_entered");
  for (;;) {
    if (!s.pending.empty()) {
      s.current = s.pending.front();
      s.pending.pop_front();
      noteProcessEventTaken(s.current);
      return s.current.kind;
    }
    if (s.quitting) {
      s.current.kind = PS_UI_EVENT_QUIT_REQUESTED;
      return s.current.kind;
    }
    @autoreleasepool {
      const bool snapshotting = !s.snapshotPath.empty() && !s.snapshotTaken && s.snapshotWindow != 0;
      NSDate *until = snapshotting ? [NSDate dateWithTimeIntervalSinceNow:0.05] : [NSDate distantFuture];
      NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                          untilDate:until
                                             inMode:NSDefaultRunLoopMode
                                            dequeue:YES];
      if (event != nil) {
        dispatchEvent(event);
      }
      [NSApp updateWindows];
      // A click on a tab (or a shortcut) shows it before the next display: its toolbar and page come now.
      realizeShownTabs();
      if (snapshotting && event == nil) {
        ++s.snapshotIdleSlices;
        primec::ui::appkit::memoryReportSampleOnce("first_idle");
        if (!s.snapshotSelect.empty() && !s.snapshotSelected && s.snapshotIdleSlices >= 1) {
          // Selects a range of the first text view, as the user would with the mouse.
          s.snapshotSelected = true;
          s.snapshotIdleSlices = 0;
          NSTextView *target = nil;
          uint64_t picked = UINT64_MAX;
          for (const auto &entry : s.textViews) {
            if (entry.first < picked) {
              picked = entry.first;
              target = entry.second;
            }
          }
          const size_t colon = s.snapshotSelect.find(':');
          if (target != nil && colon != std::string::npos) {
            const NSUInteger from = static_cast<NSUInteger>(std::atoll(s.snapshotSelect.c_str()));
            const NSUInteger to = static_cast<NSUInteger>(std::atoll(s.snapshotSelect.c_str() + colon + 1));
            [target.window makeFirstResponder:target];
            target.selectedRange = NSMakeRange(std::min(from, target.string.length),
                                               std::min(to, target.string.length) - std::min(from, target.string.length));
          }
        } else if (s.snapshotUndoCount > 0 && s.snapshotCommandsSent && !s.snapshotUndone && s.snapshotIdleSlices >= 10) {
          // Undoes edits of the first text view, as Edit > Undo would.
          s.snapshotUndone = true;
          s.snapshotIdleSlices = 0;
          NSTextView *target = nil;
          uint64_t picked = UINT64_MAX;
          for (const auto &entry : s.textViews) {
            if (entry.first < picked) {
              picked = entry.first;
              target = entry.second;
            }
          }
          for (int i = 0; i < s.snapshotUndoCount && target != nil; ++i) {
            [target.undoManager undo];
          }
        } else if (!s.snapshotCommands.empty() && !s.snapshotCommandsSent && s.snapshotIdleSlices >= 2 &&
                   (!s.snapshotCommandsAfterOpen || s.snapshotOpenPath.empty() || s.snapshotOpened)) {
          // Menu commands as if chosen by the user (the program's own handling runs).
          s.snapshotCommandsSent = true;
          s.snapshotIdleSlices = 0;
          size_t start = 0;
          while (start < s.snapshotCommands.size()) {
            size_t comma = s.snapshotCommands.find(',', start);
            comma = comma == std::string::npos ? s.snapshotCommands.size() : comma;
            enqueue(PS_UI_EVENT_COMMAND, 0, 0, std::atoi(s.snapshotCommands.substr(start, comma - start).c_str()));
            start = comma + 1;
          }
        } else if (!s.snapshotOpenPath.empty() && !s.snapshotOpened && !s.snapshotOpenOnLoad &&
                   s.snapshotIdleSlices >= 4) {
          snapshotOpenNow();
        } else if (s.snapshotCaretLine >= 0 && !s.snapshotCareted && s.snapshotIdleSlices >= 5) {
          // Puts the text cursor at the start of a line, as a click there would.
          s.snapshotCareted = true;
          s.snapshotIdleSlices = 0;
          const bool lastTab = std::getenv("PRIMESTRUCT_UI_TARGET_LAST") != nullptr;
          uint64_t picked = lastTab ? 0 : UINT64_MAX;
          NSTextView *target = nil;
          for (const auto &entry : s.textViews) {
            if (lastTab ? entry.first > picked : entry.first < picked) {
              picked = entry.first;
              target = entry.second;
            }
          }
          if (target != nil) {
            const LineSpot spot = lineSpotOfLine(target.string, static_cast<NSUInteger>(s.snapshotCaretLine));
            [target.window makeFirstResponder:target];
            [target setSelectedRange:NSMakeRange(spot.found ? spot.start : target.string.length, 0)];
          }
        } else if (!s.snapshotTypeText.empty() && !s.snapshotTyped && s.snapshotIdleSlices >= 6 &&
                   (!s.snapshotTypeAfterScroll || s.snapshotScroll.empty() || s.snapshotScrolled)) {
          // Types into the first text view so the picture shows an edited document.
          s.snapshotTyped = true;
          s.snapshotIdleSlices = 0;
          NSTextView *target = nil;
          const bool lastTab = std::getenv("PRIMESTRUCT_UI_TARGET_LAST") != nullptr;
          uint64_t picked = lastTab ? 0 : UINT64_MAX;
          for (const auto &entry : s.textViews) {
            if (lastTab ? entry.first > picked : entry.first < picked) {
              picked = entry.first;
              target = entry.second;
            }
          }
          if (target != nil) {
            [target.window makeFirstResponder:target];
            [target insertText:toNSString(s.snapshotTypeText.c_str()) replacementRange:NSMakeRange(NSNotFound, 0)];
          }
        } else if (!s.snapshotDropPreview.empty() && !s.snapshotDroppedPreview && s.snapshotIdleSlices >= 10 &&
                   !s.previewWebs.empty() && !anyPreviewLoading()) {
          // A file dropped on the markdown preview: the same code as a real drop.
          s.snapshotDroppedPreview = true;
          s.snapshotIdleSlices = 0;
          dropOnPreviewWeb(s.previewWebs.begin()->second, toNSString(s.snapshotDropPreview.c_str()));
        } else if (!s.snapshotDrop.empty() && !s.snapshotDropped && s.snapshotIdleSlices >= 6) {
          // A file dropped on the text view: the same code as a real drop.
          s.snapshotDropped = true;
          s.snapshotIdleSlices = 0;
          handleDroppedFiles(@[ [NSURL fileURLWithPath:toNSString(s.snapshotDrop.c_str())] ]);
        } else if (!s.snapshotOpenFileEvent.empty() && !s.snapshotOpenFileSent &&
                   s.snapshotIdleSlices >= s.snapshotOpenFileSlices) {
          // The system asking the app to open a file (a double click in the Finder).
          s.snapshotOpenFileSent = true;
          noteOpenFileRequest(s.snapshotOpenFileEvent);
          s.snapshotIdleSlices = 0;
          enqueue(PS_UI_EVENT_OPEN_FILE, 0, 0, 0, s.snapshotOpenFileEvent);
        } else if (!s.snapshotClicks.empty() && !s.snapshotClicked && s.snapshotIdleSlices >= 6) {
          // Clicks controls through their actions, as the user would; the program hears about each.
          s.snapshotClicked = true;
          s.snapshotIdleSlices = 0;
          applySnapshotClicks(s.snapshotClicks);
        } else if (!s.snapshotScroll.empty() && !s.snapshotScrolled && s.snapshotIdleSlices >= 8 &&
                   !anyPreviewLoading()) {
          // Scrolls one of the two views, as the user would; the other one follows.
          s.snapshotScrolled = true;
          s.snapshotIdleSlices = 0;
          applySnapshotScroll(s.snapshotWindow, s.snapshotScroll);
        } else if (primec::ui::appkit::memoryReportEnabled() && s.snapshotIdleSlices >= 12 && !anyPreviewLoading() &&
                   advanceMemoryReport()) {
          // A scripted refresh of the previews is under way; its page is waited for before the next one.
        } else if (!s.snapshotReportPath.empty() && !s.snapshotReportStarted && s.snapshotIdleSlices >= 12 &&
                   !anyPreviewLoading()) {
          // Writes where both views are, once everything has settled; the picture follows.
          if (std::getenv("PRIMESTRUCT_UI_TARGET_LAST") != nullptr) {
            for (const auto &entry : s.windows) {
              s.snapshotWindow = std::max(s.snapshotWindow, entry.first);
            }
          }
          s.snapshotReportStarted = true;
          startSnapshotReport(s.snapshotWindow);
        } else if (s.snapshotIdleSlices >= 12 && !anyPreviewLoading() && !s.snapshotHold &&
                   (s.snapshotAwaitOpenFile.empty() || s.openFileRequestSeen) &&
                   (s.snapshotReportPath.empty() || s.snapshotReportDone)) {
          // (A preview still loading its page is waited for, however long a loaded machine takes: its navigation
          // ends in didFinish, didFail or the end of its web content process, all of which clear the flag.)
          if (std::getenv("PRIMESTRUCT_UI_TARGET_LAST") != nullptr) {
            for (const auto &entry : s.windows) {
              s.snapshotWindow = std::max(s.snapshotWindow, entry.first);
            }
          }
          if (!s.snapshotTabsReportPath.empty()) {
            writeTabsReport();
          }
          if (s.snapshotMenu.empty()) {
            captureSnapshot();
          } else {
            captureWithOpenMenu(s.snapshotMenu);
          }
          finishMemoryReport();
          if (!s.snapshotTypeText.empty() || !s.snapshotMenu.empty()) {
            // The typed text is unsaved, so a graceful quit would ask about it.
            std::fflush(nullptr);
            std::_Exit(0);
          }
          enqueue(PS_UI_EVENT_QUIT_REQUESTED);
        }
      }
    }
  }
}

uint64_t ps_ui_event_window(void) { requireOwnerThread("ps_ui_event_window"); return usable() ? state().current.window : 0; }
uint64_t ps_ui_event_widget(void) { requireOwnerThread("ps_ui_event_widget"); return usable() ? state().current.widget : 0; }
int32_t ps_ui_event_command(void) { requireOwnerThread("ps_ui_event_command"); return usable() ? state().current.command : 0; }

bool ps_ui_supports(int32_t feature) {
  requireOwnerThread("ps_ui_supports");
  return feature == PS_UI_FEATURE_INPUT_EVENTS || feature == PS_UI_FEATURE_FIRST_FRAME ||
         feature == PS_UI_FEATURE_FOLDER_WATCH || feature == PS_UI_FEATURE_FOLDER_TREE ||
         feature == PS_UI_FEATURE_PROCESS || feature == PS_UI_FEATURE_DISPLAY;
}

// The first frame: an observer of the main run loop that runs after AppKit has displayed the windows that needed it
// and Core Animation has committed them. Both happen as the run loop goes to sleep or leaves (the first display is
// often on the way out of the first pump, with no sleep in it), so it observes both moments with the highest order.
// The first such moment after the first window was shown, with that window's views no longer waiting to be drawn, is
// the first frame: the work kept for after it runs (the system's recent-document entry), the program's event is queued
// behind what came before it (a file the system asked the app to open at launch), and the observer goes away. A window
// that is not drawn soon (a launch into the background) reaches it from a timer after FirstFrameLimit instead, so
// nothing waits on it for long. Nothing is installed until a program asks for the event or work is kept for it.
namespace {
void wakeEventLoop();
constexpr CFTimeInterval FirstFrameLimit = 0.5;

void reachFirstFrame(bool drawnOnly) {
  State &s = state();
  NSWindow *window = s.firstShown != 0 ? liveWindow(s.firstShown) : nil;
  if (s.firstFrameDone || window == nil || (drawnOnly && window.viewsNeedDisplay)) {
    return;
  }
  s.firstFrameDone = true;
  if (s.firstFrameObserver != nullptr) {
    CFRunLoopObserverInvalidate(s.firstFrameObserver);
    CFRelease(s.firstFrameObserver);
    s.firstFrameObserver = nullptr;
  }
  if (s.firstFrameTimer != nullptr) {
    CFRunLoopTimerInvalidate(s.firstFrameTimer);
    CFRelease(s.firstFrameTimer);
    s.firstFrameTimer = nullptr;
  }
  // The system's recent-document entry (a Spotlight donation and the document controller) waits for the first frame.
  for (const std::string &path : s.recentAfterFirstFrame) {
    [NSDocumentController.sharedDocumentController noteNewRecentDocumentURL:[NSURL fileURLWithPath:toNSString(path.c_str())]];
  }
  s.recentAfterFirstFrame.clear();
  if (s.firstFrameWatched && !s.firstFrameDelivered) {
    s.firstFrameDelivered = true;
    s.windowsAtFirstFrame = s.windows.size();
    enqueue(PS_UI_EVENT_FIRST_FRAME, s.firstShown);
    wakeEventLoop();
  }
}

void watchForFirstFrame() {
  State &s = state();
  if (s.firstFrameDone || s.firstFrameObserver != nullptr) {
    return;
  }
  s.firstFrameObserver = CFRunLoopObserverCreateWithHandler(
      kCFAllocatorDefault, kCFRunLoopBeforeWaiting | kCFRunLoopExit, true, std::numeric_limits<CFIndex>::max(),
      ^(CFRunLoopObserverRef, CFRunLoopActivity) { reachFirstFrame(true); });
  CFRunLoopAddObserver(CFRunLoopGetMain(), s.firstFrameObserver, kCFRunLoopCommonModes);
  s.firstFrameTimer = CFRunLoopTimerCreateWithHandler(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + FirstFrameLimit,
                                                      0, 0, 0, ^(CFRunLoopTimerRef) { reachFirstFrame(false); });
  CFRunLoopAddTimer(CFRunLoopGetMain(), s.firstFrameTimer, kCFRunLoopCommonModes);
}
} // namespace

bool ps_ui_watch_first_frame(void) {
  requireOwnerThread("ps_ui_watch_first_frame");
  State &s = state();
  if (!usable() || s.firstFrameDelivered) {
    return false;
  }
  s.firstFrameWatched = true;
  if (s.firstFrameDone) {
    // Drawn already: the event comes at the next wait.
    s.firstFrameDelivered = true;
    s.windowsAtFirstFrame = s.windows.size();
    enqueue(PS_UI_EVENT_FIRST_FRAME, s.firstShown);
    return true;
  }
  watchForFirstFrame();
  return true;
}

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

} // namespace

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
    return (event.kind == PS_UI_EVENT_PROCESS_OUTPUT || event.kind == PS_UI_EVENT_PROCESS_EXIT) && event.widget == process;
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
  primec::ui::appkit::setDisplayClickSink([window](uint64_t display, const std::string &id) {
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

namespace {
uint64_t addDisplayNode(uint64_t display,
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
} // namespace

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
  return addDisplayNode(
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
  return addDisplayNode(display,
                        parent,
                        primec::ui::appkit::DisplayNodeKind::Label,
                        x,
                        y,
                        width,
                        height,
                        color,
                        text);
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
  return addDisplayNode(display,
                        parent,
                        primec::ui::appkit::DisplayNodeKind::Badge,
                        x,
                        y,
                        width,
                        height,
                        color,
                        text);
}

bool ps_ui_path_is_file(const char *path) {
  requireOwnerThread("ps_ui_path_is_file");
  return usable() && path != nullptr && primec::ui::isFilePath(path);
}

const char *ps_ui_project_entry(const char *folder) {
  requireOwnerThread("ps_ui_project_entry");
  State &s = state();
  s.returnedText = usable() && folder != nullptr ? primec::ui::projectEntry(folder) : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_path_is_folder(const char *path) {
  requireOwnerThread("ps_ui_path_is_folder");
  return usable() && path != nullptr && primec::ui::isFolderPath(path);
}

// Adds the tracking area of a hover watch, or removes it with the hover bit; keys and presses need nothing installed.
bool ps_ui_widget_watch(uint64_t widget, int32_t mask) {
  requireOwnerThread("ps_ui_widget_watch");
  NSView *frame = usable() ? watchedFrameView(widget) : nil;
  if (frame == nil || (mask & ~AllWatchBits) != 0) {
    return false;
  }
  State &s = state();
  WatchInfo &watch = s.watches[widget];
  if ((mask & PS_UI_WATCH_HOVER) != 0 && watch.area == nil) {
    PSHoverOwner *owner = [PSHoverOwner new];
    owner.handle = widget;
    watch.owner = owner;
    watch.area = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingActiveInActiveApp | NSTrackingInVisibleRect
               owner:owner
            userInfo:nil];
    [frame addTrackingArea:watch.area];
  } else if ((mask & PS_UI_WATCH_HOVER) == 0 && watch.area != nil) {
    [frame removeTrackingArea:watch.area];
    watch.area = nil;
    watch.owner = nil;
  }
  watch.mask = mask;
  if (mask == 0) {
    s.watches.erase(widget);
  }
  return true;
}

int32_t ps_ui_event_button(void) { requireOwnerThread("ps_ui_event_button"); return usable() ? state().current.button : PS_UI_BUTTON_NONE; }
int32_t ps_ui_event_x(void) { requireOwnerThread("ps_ui_event_x"); return usable() ? state().current.x : 0; }
int32_t ps_ui_event_y(void) { requireOwnerThread("ps_ui_event_y"); return usable() ? state().current.y : 0; }
int32_t ps_ui_event_modifiers(void) { requireOwnerThread("ps_ui_event_modifiers"); return usable() ? state().current.modifiers : 0; }
int32_t ps_ui_event_click_count(void) { requireOwnerThread("ps_ui_event_click_count"); return usable() ? state().current.clickCount : 0; }
int32_t ps_ui_event_key(void) { requireOwnerThread("ps_ui_event_key"); return usable() ? state().current.key : 0; }
bool ps_ui_event_repeat(void) { requireOwnerThread("ps_ui_event_repeat"); return usable() && state().current.repeat; }

// A double click on the title bar of a window with a toolbar zooms it (maximizes or restores), as it does on any
// window; the toolbar's own controls keep their clicks.
static void installTitleBarZoom() {
  static id monitor = nil;
  if (monitor != nil) {
    return;
  }
  monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown
                                                  handler:^NSEvent *(NSEvent *event) {
    NSWindow *w = event.window;
    if (w == nil || event.clickCount != 2 || w.toolbar == nil || state().windowTitles.empty() ||
        w.delegate != controller()) {
      return event;
    }
    const NSPoint at = event.locationInWindow;
    if (at.y < NSMaxY([w contentLayoutRect])) {
      return event; // below the title bar
    }
    for (NSToolbarItem *item in w.toolbar.items) {
      NSView *view = item.view;
      if (view != nil && view.window == w &&
          NSPointInRect(at, [view convertRect:view.bounds toView:nil])) {
        return event; // a toolbar control
      }
    }
    [w performZoom:nil];
    return nil;
  }];
}

uint64_t ps_ui_window_create(const char *title, int32_t width, int32_t height) {
  requireOwnerThread("ps_ui_window_create");
  primec::ui::appkit::MemoryPhase memoryPhase("window_create");
  if (!usable() || width <= 0 || height <= 0) {
    return 0;
  }
  State &s = state();
  @autoreleasepool {
    const NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                    NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
                                                   styleMask:style
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    window.releasedWhenClosed = NO;
    window.restorable = NO;
    window.delegate = controller();
    installTitleBarZoom();
    window.title = toNSString(title);
    window.tabbingMode = NSWindowTabbingModePreferred;
    window.tabbingIdentifier = @"PrimeStructDocument";
    [window center];
    if (!s.snapshotPath.empty()) {
      // Before anything can order it in (joining a tab group does): a snapshot window never shows.
      prepareSnapshotWindow(window);
    }
    const uint64_t handle = s.nextHandle++;
    tag(window, handle);
    s.windows[handle] = window;
    return handle;
  }
}

bool ps_ui_window_set_title(uint64_t window, const char *title) {
  requireOwnerThread("ps_ui_window_set_title");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  state().windowTitles[window] = title != nullptr ? title : "";
  w.title = toNSString(title);
  applyWindowTitle(w);
  return true;
}

bool ps_ui_window_set_content(uint64_t window, uint64_t widget) {
  requireOwnerThread("ps_ui_window_set_content");
  primec::ui::appkit::MemoryPhase memoryPhase("window_set_content");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  State &s = state();
  if (w != nil && usable() && controlInfo(widget) != nullptr) {
    // A control (a form, tabs, ...) as the content: its holder must be this window or none.
    const ControlInfo *root = controlInfo(widget);
    const uint64_t holder = windowOfControl(widget);
    if (root->parent != 0 || (holder != 0 && holder != window)) {
      return false;
    }
    if (holder == window) {
      return true;
    }
    w.contentView = windowContentFor(widget);
    s.windowContent[window] = widget;
    if (w.tabbingMode == NSWindowTabbingModeDisallowed) {
      fitSettingsWindow(w, window);
    }
    return true;
  }
  NSTextView *view = usable() ? textView(widget) : nil;
  if (w == nil || view == nil || (view.window != nil && view.window != w)) {
    return false;
  }
  NSScrollView *scroll = s.scrollViews[widget];
  scroll.frame = primec::ui::appkit::windowBodyRect(window, w);
  scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  primec::ui::appkit::setWindowBody(window, w, scroll);
  [w makeFirstResponder:view];
  s.windowContent[window] = widget;
  return true;
}

bool ps_ui_window_set_edited(uint64_t window, bool edited) {
  requireOwnerThread("ps_ui_window_set_edited");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  w.documentEdited = edited;
  return true;
}

// Brings a window to the front. A snapshot run (the tests) only needs the window to lay out and draw itself into a
// picture, so there it stays transparent, takes no mouse events and is parked in a corner: a test run neither shows
// windows nor changes the pointer's cursor under the user's hand. (The open-menu snapshot is the one step that cannot
// be invisible; PRIMESTRUCT_UI_SHOW_WINDOWS=1 shows the windows on purpose.)
static void presentWindow(NSWindow *w) {
  if (!state().snapshotPath.empty()) {
    const char *snapWEnv = std::getenv("PRIMESTRUCT_UI_SNAPSHOT_WIDTH");
    const char *snapHEnv = std::getenv("PRIMESTRUCT_UI_SNAPSHOT_HEIGHT");
    const int snapW = (snapWEnv != nullptr && *snapWEnv != '\0') ? std::atoi(snapWEnv) : 0;
    const int snapH = (snapHEnv != nullptr && *snapHEnv != '\0') ? std::atoi(snapHEnv) : 0;
    if (snapW > 0 || snapH > 0) {
      const NSRect contentRect = [w contentRectForFrameRect:w.frame];
      const NSSize target = NSMakeSize(snapW > 0 ? snapW : contentRect.size.width,
                                       snapH > 0 ? snapH : contentRect.size.height);
      [w setContentSize:target];
      [w layoutIfNeeded];
    }
    prepareSnapshotWindow(w);
    if (state().snapshotMenu.empty()) {
      // Ordered in (so it lays out and draws) without becoming key: the user's keyboard stays where it is. The
      // harness sets the first responder and inserts text directly, which needs no key window.
      [w orderFrontRegardless];
      placeSnapshotWindow(w);
      return;
    }
  }
  [w makeKeyAndOrderFront:nil];
}

bool ps_ui_window_show(uint64_t window) {
  requireOwnerThread("ps_ui_window_show");
  primec::ui::appkit::MemoryPhase memoryPhase("window_show");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  State &s = state();
  presentWindow(w);
  if (s.firstShown == 0) {
    s.firstShown = window;
  }
  if (s.snapshotPath.empty()) {
    [NSApp activateIgnoringOtherApps:YES];
  } else if (s.snapshotWindow == 0) {
    s.snapshotWindow = window;
  }
  return true;
}

namespace {
void releaseWindowScript(uint64_t window);
void hideOutputPane(uint64_t window);
} // namespace

bool ps_ui_window_close(uint64_t window) {
  requireOwnerThread("ps_ui_window_close");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  w.delegate = nil;
  releaseWindowScript(window);
  [w close];
  state().outputSplits.erase(window);
  state().outputMains.erase(window);
  state().outputViews.erase(window);
  state().windows.erase(window);
  state().windowContent.erase(window);
  state().windowPaths.erase(window);
  state().windowTitles.erase(window);
  state().windowToolbars.erase(window);
  state().pendingToolbars.erase(window);
  state().activeSheets.erase(window);
  for (auto it = state().activeSheets.begin(); it != state().activeSheets.end();) {
    if (it->second == window) {
      it = state().activeSheets.erase(it);
    } else {
      ++it;
    }
  }
  primec::ui::appkit::forgetWindowSidebar(window);
  dropPreviewState(window);
  return true;
}

bool ps_ui_window_begin_sheet(uint64_t parentWindow, uint64_t sheetWindow) {
  requireOwnerThread("ps_ui_window_begin_sheet");
  if (!usable() || parentWindow == sheetWindow) {
    return false;
  }
  NSWindow *parent = liveWindow(parentWindow);
  NSWindow *sheet = liveWindow(sheetWindow);
  State &s = state();
  if (parent == nil || sheet == nil || s.activeSheets.count(parentWindow) != 0) {
    return false;
  }
  for (const auto &entry : s.activeSheets) {
    if (entry.second == sheetWindow) {
      return false;
    }
  }
  s.activeSheets[parentWindow] = sheetWindow;
  if (s.snapshotPath.empty()) {
    [parent beginSheet:sheet completionHandler:^(NSModalResponse) {}];
  } else {
    prepareSnapshotWindow(sheet);
    [parent beginSheet:sheet completionHandler:^(NSModalResponse) {}];
  }
  return true;
}

bool ps_ui_window_end_sheet(uint64_t parentWindow, uint64_t sheetWindow) {
  requireOwnerThread("ps_ui_window_end_sheet");
  if (!usable()) {
    return false;
  }
  NSWindow *parent = liveWindow(parentWindow);
  NSWindow *sheet = liveWindow(sheetWindow);
  State &s = state();
  auto it = s.activeSheets.find(parentWindow);
  if (parent == nil || sheet == nil || it == s.activeSheets.end() || it->second != sheetWindow) {
    return false;
  }
  s.activeSheets.erase(it);
  [parent endSheet:sheet];
  return true;
}

namespace {
// Puts `tab` right after `host` in host's tab group. Inserting into the group lays out only the tab bar (about 3 ms a
// tab, against 20 to 30 ms for -[NSWindow addTabbedWindow:ordered:], which lays out the whole group).
void joinTabGroup(NSWindow *host, NSWindow *tab) {
  NSWindowTabGroup *group = host.tabGroup;
  if (group == nil) {
    [host addTabbedWindow:tab ordered:NSWindowAbove];
    return;
  }
  const NSUInteger at = [group.windows indexOfObject:host];
  [group insertWindow:tab atIndex:at == NSNotFound ? group.windows.count : at + 1];
}
} // namespace

bool ps_ui_window_add_tab(uint64_t host, uint64_t tab) {
  requireOwnerThread("ps_ui_window_add_tab");
  primec::ui::appkit::MemoryPhase memoryPhase("window_add_tab");
  NSWindow *h = usable() ? liveWindow(host) : nil;
  NSWindow *t = usable() ? liveWindow(tab) : nil;
  if (h == nil || t == nil || h == t || t.tabbedWindows.count > 1 ||
      h.tabbingMode == NSWindowTabbingModeDisallowed || t.tabbingMode == NSWindowTabbingModeDisallowed) {
    return false; // a settings window is never a tab
  }
  joinTabGroup(h, t);
  presentWindow(t);
  realizeShownTabs();
  return true;
}

bool ps_ui_window_add_background_tab(uint64_t host, uint64_t tab) {
  requireOwnerThread("ps_ui_window_add_background_tab");
  primec::ui::appkit::MemoryPhase memoryPhase("window_add_tab");
  NSWindow *h = usable() ? liveWindow(host) : nil;
  NSWindow *t = usable() ? liveWindow(tab) : nil;
  if (h == nil || t == nil || h == t || t.tabbedWindows.count > 1 ||
      h.tabbingMode == NSWindowTabbingModeDisallowed || t.tabbingMode == NSWindowTabbingModeDisallowed) {
    return false;
  }
  if (!state().snapshotPath.empty()) {
    prepareSnapshotWindow(t);
  }
  joinTabGroup(h, t); // not ordered in: AppKit lays it out when the user picks it
  return true;
}

uint64_t ps_ui_active_window(void) {
  requireOwnerThread("ps_ui_active_window");
  if (!usable()) {
    return 0;
  }
  State &s = state();
  PS_TRACE(@"activeWindow key=%llu main=%llu windows=%lu", handleOf(NSApp.keyWindow), handleOf(NSApp.mainWindow),
           static_cast<unsigned long>(s.windows.size()));
  for (const uint64_t handle : {handleOf(NSApp.keyWindow), handleOf(NSApp.mainWindow)}) {
    if (handle != 0 && s.windows.count(handle) != 0) {
      return handle;
    }
  }
  if (std::getenv("PRIMESTRUCT_UI_TARGET_LAST") != nullptr) {
    // Snapshot runs have no key window: act on the newest tab, as the user would.
    uint64_t newest = 0;
    for (const auto &entry : s.windows) {
      newest = std::max(newest, entry.first);
    }
    return newest;
  }
  if (s.snapshotWindow != 0 && s.windows.count(s.snapshotWindow) != 0) {
    return s.snapshotWindow;
  }
  uint64_t lowest = 0;
  for (const auto &entry : s.windows) {
    lowest = lowest == 0 ? entry.first : std::min(lowest, entry.first);
  }
  return lowest;
}

int32_t ps_ui_window_tab_count(uint64_t window) {
  requireOwnerThread("ps_ui_window_tab_count");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return 0;
  }
  return w.tabbedWindows.count > 0 ? static_cast<int32_t>(w.tabbedWindows.count) : 1;
}

uint64_t ps_ui_window_tab_at(uint64_t window, int32_t index) {
  requireOwnerThread("ps_ui_window_tab_at");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || index < 0) {
    return 0;
  }
  NSArray<NSWindow *> *tabs = w.tabbedWindows.count > 0 ? w.tabbedWindows : @[ w ];
  return static_cast<NSUInteger>(index) < tabs.count ? handleOf(tabs[static_cast<NSUInteger>(index)]) : 0;
}

bool ps_ui_window_select(uint64_t window) {
  requireOwnerThread("ps_ui_window_select");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  if (w.tabGroup != nil) {
    w.tabGroup.selectedWindow = w;
  }
  presentWindow(w);
  realizeShownTabs();
  return true;
}

uint64_t ps_ui_window_content(uint64_t window) {
  requireOwnerThread("ps_ui_window_content");
  State &s = state();
  auto it = usable() && liveWindow(window) != nil ? s.windowContent.find(window) : s.windowContent.end();
  return it != s.windowContent.end() ? it->second : 0;
}

int32_t ps_ui_window_count(void) { requireOwnerThread("ps_ui_window_count"); return usable() ? static_cast<int32_t>(state().windows.size()) : 0; }

uint64_t ps_ui_window_at(int32_t index) {
  requireOwnerThread("ps_ui_window_at");
  if (!usable() || index < 0) {
    return 0;
  }
  std::vector<uint64_t> handles;
  for (const auto &entry : state().windows) {
    handles.push_back(entry.first);
  }
  std::sort(handles.begin(), handles.end());
  return static_cast<size_t>(index) < handles.size() ? handles[static_cast<size_t>(index)] : 0;
}

bool ps_ui_window_set_path(uint64_t window, const char *path) {
  requireOwnerThread("ps_ui_window_set_path");
  if (!usable() || liveWindow(window) == nil) {
    return false;
  }
  state().windowPaths[window] = path != nullptr ? path : "";
  PS_TRACE(@"setPath window=%llu path=%s", window, path != nullptr ? path : "(null)");
  return true;
}

const char *ps_ui_window_path(uint64_t window) {
  requireOwnerThread("ps_ui_window_path");
  State &s = state();
  auto it = usable() && liveWindow(window) != nil ? s.windowPaths.find(window) : s.windowPaths.end();
  s.returnedText = it != s.windowPaths.end() ? it->second : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_window_has_path(uint64_t window) {
  requireOwnerThread("ps_ui_window_has_path");
  State &s = state();
  auto it = usable() && liveWindow(window) != nil ? s.windowPaths.find(window) : s.windowPaths.end();
  return it != s.windowPaths.end() && !it->second.empty();
}

uint64_t ps_ui_text_view_create(void) {
  requireOwnerThread("ps_ui_text_view_create");
  primec::ui::appkit::MemoryPhase memoryPhase("text_view_create");
  if (!usable()) {
    return 0;
  }
  State &s = state();
  @autoreleasepool {
    NSScrollView *scroll = [NSTextView scrollableTextView];
    NSTextView *view = scroll.documentView;
    object_setClass(view, [PSDropTextView class]);
    view.richText = NO;
    view.allowsUndo = YES;
    view.automaticQuoteSubstitutionEnabled = NO;
    view.automaticDashSubstitutionEnabled = NO;
    view.automaticTextReplacementEnabled = NO;
    view.automaticSpellingCorrectionEnabled = NO;
    // Nothing that starts a helper process or a model as the view appears: no completion while typing, no inline
    // predictions, no Writing Tools (TODO-5756). Spelling stays as the system has it.
    view.automaticTextCompletionEnabled = NO;
    if (@available(macOS 14.0, *)) {
      view.inlinePredictionType = NSTextInputTraitTypeNo;
    }
    if (@available(macOS 15.0, *)) {
      view.writingToolsBehavior = NSWritingToolsBehaviorNone;
    }
    view.textContainerInset = NSMakeSize(8, 8);
    view.delegate = controller();
    // Undo and redo change the text without the view telling its delegate: the program hears of them here.
    static id undoObservers[2] = {nil, nil};
    if (undoObservers[0] == nil) {
      int next = 0;
      for (NSNotificationName name : {NSUndoManagerDidUndoChangeNotification, NSUndoManagerDidRedoChangeNotification}) {
        undoObservers[next++] = [NSNotificationCenter.defaultCenter
            addObserverForName:name
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification *note) {
                      for (const auto &entry : state().textViews) {
                        NSTextView *candidate = entry.second;
                        if (candidate.undoManager == note.object && candidate.window.firstResponder == candidate) {
                          state().modified[entry.first] = true;
                          enqueue(PS_UI_EVENT_TEXT_CHANGED, handleOf(candidate.window), entry.first);
                        }
                      }
                    }];
      }
    }
    const uint64_t handle = s.nextHandle++;
    tag(view, handle);
    s.textViews[handle] = view;
    s.baseFonts[handle] = view.font;
    s.scrollViews[handle] = scroll;
    s.modified[handle] = false;
    return handle;
  }
}

const char *ps_ui_text_view_get_text(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_get_text");
  State &s = state();
  NSTextView *v = usable() ? textView(view) : nil;
  s.returnedText = v != nil ? std::string(v.string.UTF8String) : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_text_view_set_text(uint64_t view, const char *text) {
  requireOwnerThread("ps_ui_text_view_set_text");
  primec::ui::appkit::MemoryPhase memoryPhase("text_view_set_text");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  v.string = toNSString(text);
  state().modified[view] = false;
  [v.undoManager removeAllActions];
  return true;
}

bool ps_ui_text_view_set_monospace(uint64_t view, bool monospace) {
  requireOwnerThread("ps_ui_text_view_set_monospace");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  const auto points = state().fontPoints.find(view);
  const CGFloat size = points != state().fontPoints.end() ? points->second : 13;
  v.font = monospace ? [NSFont monospacedSystemFontOfSize:size weight:NSFontWeightRegular]
                     : [NSFont systemFontOfSize:size];
  state().baseFonts[view] = v.font;
  return true;
}

bool ps_ui_text_view_set_line_numbers(uint64_t view, bool visible) {
  requireOwnerThread("ps_ui_text_view_set_line_numbers");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  @autoreleasepool {
    NSScrollView *scroll = state().scrollViews[view];
    if (visible && ![scroll.verticalRulerView isKindOfClass:PSLineNumberRuler.class]) {
      scroll.verticalRulerView = [[PSLineNumberRuler alloc] initForTextView:v scrollView:scroll];
      scroll.hasVerticalRuler = YES;
    }
    scroll.rulersVisible = visible;
  }
  return true;
}

bool ps_ui_text_view_set_wrapping(uint64_t view, bool wrap) {
  requireOwnerThread("ps_ui_text_view_set_wrapping");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  NSScrollView *scroll = state().scrollViews[view];
  NSTextContainer *container = v.textContainer;
  if (wrap) {
    container.widthTracksTextView = YES;
    v.horizontallyResizable = NO;
    v.autoresizingMask = NSViewWidthSizable;
    scroll.hasHorizontalScroller = NO;
    container.containerSize = NSMakeSize(scroll.contentSize.width, CGFLOAT_MAX);
  } else {
    container.widthTracksTextView = NO;
    container.containerSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    v.horizontallyResizable = YES;
    v.autoresizingMask = NSViewNotSizable;
    v.maxSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    scroll.hasHorizontalScroller = YES;
  }
  [v sizeToFit];
  return true;
}

bool ps_ui_text_view_clear_styles(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_clear_styles");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  NSFont *base = state().baseFonts[view];
  NSTextStorage *storage = v.textStorage;
  const NSRange all = NSMakeRange(0, storage.length);
  [v.undoManager disableUndoRegistration];
  [storage beginEditing];
  [storage addAttribute:NSForegroundColorAttributeName value:[NSColor textColor] range:all];
  if (base != nil) {
    [storage addAttribute:NSFontAttributeName value:base range:all];
  }
  [storage endEditing];
  [v.undoManager enableUndoRegistration];
  return true;
}

// Restyles the whole text in one edit: the lexer's runs are in order and do not
// overlap, so byte offsets become UTF-16 offsets in a single pass and the cost is
// linear in the text, however many runs there are.
bool ps_ui_text_view_highlight(uint64_t view, const char *path) {
  requireOwnerThread("ps_ui_text_view_highlight");
  primec::ui::appkit::MemoryPhase memoryPhase("text_view_highlight");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  const char *utf8 = v.string.UTF8String;
  const std::string text = utf8 != nullptr ? utf8 : "";
  const primec::ui::Language language = primec::ui::languageForPath(path != nullptr ? path : "");
  const bool styled = language != primec::ui::Language::None && text.size() <= primec::ui::MaxHighlightBytes;
  NSFont *base = state().baseFonts[view];
  NSTextStorage *storage = v.textStorage;
  size_t runCount = 0;
  [v.undoManager disableUndoRegistration];
  [storage beginEditing];
  const NSRange all = NSMakeRange(0, storage.length);
  [storage addAttribute:NSForegroundColorAttributeName value:[NSColor textColor] range:all];
  if (base != nil) {
    [storage addAttribute:NSFontAttributeName value:base range:all];
  }
  if (styled) {
    NSFontManager *manager = [NSFontManager sharedFontManager];
    NSFont *fonts[4] = {base, nil, nil, nil}; // by flags: bold = 1, italic = 2
    auto fontFor = [&](int32_t flags) -> NSFont * {
      const int index = flags & 3;
      if (fonts[index] == nil && base != nil) {
        NSFont *font = base;
        if ((index & PS_UI_STYLE_BOLD) != 0) {
          font = [manager convertFont:font toHaveTrait:NSBoldFontMask];
        }
        if ((index & PS_UI_STYLE_ITALIC) != 0) {
          font = [manager convertFont:font toHaveTrait:NSItalicFontMask];
        }
        fonts[index] = font;
      }
      return fonts[index];
    };
    size_t bytePos = 0;
    NSUInteger utf16Pos = 0;
    auto advanceTo = [&](size_t target) {
      while (bytePos < target && bytePos < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[bytePos]);
        const size_t length = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        utf16Pos += length == 4 ? 2 : 1;
        bytePos += length;
      }
    };
    for (const primec::ui::HighlightRun &run : primec::ui::highlight(language, text)) {
      advanceTo(static_cast<size_t>(run.start));
      const NSUInteger begin = utf16Pos;
      advanceTo(static_cast<size_t>(run.end));
      if (utf16Pos <= begin || utf16Pos > storage.length) {
        continue;
      }
      const NSRange range = NSMakeRange(begin, utf16Pos - begin);
      [storage addAttribute:NSForegroundColorAttributeName
                      value:[NSColor colorWithSRGBRed:((run.rgb >> 16) & 0xFF) / 255.0
                                                green:((run.rgb >> 8) & 0xFF) / 255.0
                                                 blue:(run.rgb & 0xFF) / 255.0
                                                alpha:1.0]
                      range:range];
      if (NSFont *font = fontFor(run.flags); font != nil && (run.flags & 3) != 0) {
        [storage addAttribute:NSFontAttributeName value:font range:range];
      }
      ++runCount;
    }
  }
  [storage endEditing];
  [v.undoManager enableUndoRegistration];
  PS_TRACE(@"highlight view=%llu window=%llu path=%s textBytes=%lu runs=%lu", view, handleOf(v.window),
           path != nullptr ? path : "(null)", static_cast<unsigned long>(text.size()),
           static_cast<unsigned long>(runCount));
  return true;
}

bool ps_ui_text_view_add_style(uint64_t view, int32_t startByte, int32_t endByte, int32_t rgb, int32_t flags) {
  requireOwnerThread("ps_ui_text_view_add_style");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || startByte < 0 || endByte <= startByte) {
    return false;
  }
  const char *utf8 = v.string.UTF8String;
  const size_t size = std::strlen(utf8);
  auto boundary = [&](int32_t at) {
    return static_cast<size_t>(at) == size || (static_cast<unsigned char>(utf8[at]) & 0xC0) != 0x80;
  };
  if (static_cast<size_t>(endByte) > size || !boundary(startByte) || !boundary(endByte)) {
    return false;
  }
  // Byte offsets of the UTF-8 text become UTF-16 offsets of the NSString.
  NSString *head = [[NSString alloc] initWithBytes:utf8 length:static_cast<NSUInteger>(startByte)
                                          encoding:NSUTF8StringEncoding];
  NSString *body = [[NSString alloc] initWithBytes:utf8 + startByte length:static_cast<NSUInteger>(endByte - startByte)
                                          encoding:NSUTF8StringEncoding];
  if (head == nil || body == nil) {
    return false;
  }
  const NSRange range = NSMakeRange(head.length, body.length);
  NSColor *color = [NSColor colorWithSRGBRed:((rgb >> 16) & 0xFF) / 255.0
                                       green:((rgb >> 8) & 0xFF) / 255.0
                                        blue:(rgb & 0xFF) / 255.0
                                       alpha:1.0];
  NSFont *font = state().baseFonts[view];
  if (font != nil && (flags & (PS_UI_STYLE_BOLD | PS_UI_STYLE_ITALIC)) != 0) {
    NSFontManager *manager = [NSFontManager sharedFontManager];
    if ((flags & PS_UI_STYLE_BOLD) != 0) {
      font = [manager convertFont:font toHaveTrait:NSBoldFontMask];
    }
    if ((flags & PS_UI_STYLE_ITALIC) != 0) {
      font = [manager convertFont:font toHaveTrait:NSItalicFontMask];
    }
  }
  NSTextStorage *storage = v.textStorage;
  // Presentation only: no undo entry, and the program-visible modified flag is
  // tracked from user edits, which attribute changes are not.
  [v.undoManager disableUndoRegistration];
  [storage beginEditing];
  [storage addAttribute:NSForegroundColorAttributeName value:color range:range];
  if (font != nil) {
    [storage addAttribute:NSFontAttributeName value:font range:range];
  }
  [storage endEditing];
  [v.undoManager enableUndoRegistration];
  return true;
}

bool ps_ui_text_view_is_modified(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_is_modified");
  return usable() && textView(view) != nil && state().modified[view];
}

bool ps_ui_text_view_goto_line(uint64_t view, int32_t line) {
  requireOwnerThread("ps_ui_text_view_goto_line");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || line < 1) {
    return false;
  }
  NSString *text = v.string;
  // A line past the last one is the last (the empty line after a final line break is not a line).
  NSUInteger start = 0;
  NSUInteger end = 0;
  NSUInteger contentsEnd = 0;
  [text getLineStart:&start end:&end contentsEnd:&contentsEnd forRange:NSMakeRange(0, 0)];
  for (int32_t at = 1; at < line && end < text.length; ++at) {
    [text getLineStart:&start end:&end contentsEnd:&contentsEnd forRange:NSMakeRange(end, 0)];
  }
  const NSRange range = NSMakeRange(start, contentsEnd - start);
  [v setSelectedRange:range];
  [v scrollRangeToVisible:range];
  return true;
}

int32_t ps_ui_text_view_first_line(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_first_line");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return 0;
  }
  NSScrollView *scroll = v.enclosingScrollView;
  if (scroll == nil || scroll.documentView != v) {
    return 1;
  }
  // The empty line after a final line break is not a line.
  NSString *text = v.string;
  const bool endsInBreak = text.length > 1 && [text characterAtIndex:text.length - 1] == '\n';
  const double lines = textLineCount(v) - (endsInBreak ? 1 : 0);
  return static_cast<int32_t>(std::min(std::floor(textScrollLine(scroll, true)) + 1, lines));
}

bool ps_ui_text_view_set_first_line(uint64_t view, int32_t line) {
  requireOwnerThread("ps_ui_text_view_set_first_line");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || line < 1) {
    return false;
  }
  NSScrollView *scroll = v.enclosingScrollView;
  if (scroll != nil && scroll.documentView == v) {
    // The view's height follows its text only after a layout turn: a text just set (a file just read) has the height
    // of the one before, which would clamp the scroll.
    ensureTextLayout(v);
    [v sizeToFit];
    [scroll layoutSubtreeIfNeeded];
    setTextScrollLine(scroll, static_cast<double>(line - 1));
  }
  return true;
}

bool ps_ui_text_view_clear_modified(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_clear_modified");
  if (!usable() || textView(view) == nil) {
    return false;
  }
  state().modified[view] = false;
  return true;
}

bool ps_ui_text_view_load_file(uint64_t view, const char *path) {
  requireOwnerThread("ps_ui_text_view_load_file");
  primec::ui::appkit::MemoryPhase memoryPhase("text_view_load_file");
  State &s = state();
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    s.lastError = "invalid text view";
    return false;
  }
  @autoreleasepool {
    NSError *error = nil;
    // The stamp is taken before the read: a change after it shows up later as a different stamp.
    primec::ui::FileStamp stamp;
    const bool stamped = path != nullptr && primec::ui::fileStamp(path, stamp);
    NSString *contents = [NSString stringWithContentsOfFile:toNSString(path) encoding:NSUTF8StringEncoding error:&error];
    if (contents == nil) {
      s.lastError = std::string("cannot read ") + (path != nullptr ? path : "") + ": " +
                    (error != nil ? error.localizedDescription.UTF8String : "not valid UTF-8 text");
      return false;
    }
    v.string = contents;
    v.selectedRange = NSMakeRange(0, 0); // a document opens with its cursor at the start
    s.modified[view] = false;
    [v.undoManager removeAllActions];
    s.diskRecords[view] = State::DiskRecord{path, stamped ? stamp : primec::ui::FileStamp{}};
    PS_TRACE(@"loadFile view=%llu window=%llu path=%s", view, handleOf(v.window), path != nullptr ? path : "(null)");
    return true;
  }
}

bool ps_ui_text_view_save_file(uint64_t view, const char *path) {
  requireOwnerThread("ps_ui_text_view_save_file");
  State &s = state();
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    s.lastError = "invalid text view";
    return false;
  }
  @autoreleasepool {
    NSError *error = nil;
    if (![v.string writeToFile:toNSString(path) atomically:YES encoding:NSUTF8StringEncoding error:&error]) {
      s.lastError = std::string("cannot write ") + (path != nullptr ? path : "") + ": " +
                    (error != nil ? error.localizedDescription.UTF8String : "unknown error");
      return false;
    }
    primec::ui::FileStamp stamp;
    s.diskRecords[view] = State::DiskRecord{
        path, primec::ui::fileStamp(path, stamp) ? stamp : primec::ui::FileStamp{}};
    return true;
  }
}

bool ps_ui_text_view_changed_on_disk(uint64_t view, const char *path) {
  requireOwnerThread("ps_ui_text_view_changed_on_disk");
  State &s = state();
  const auto record = s.diskRecords.find(view);
  if (!usable() || textView(view) == nil || path == nullptr || record == s.diskRecords.end() ||
      record->second.path != path || record->second.stamp.size < 0) {
    return false;
  }
  primec::ui::FileStamp now;
  return primec::ui::fileStamp(path, now) && !(now == record->second.stamp);
}

const char *ps_ui_last_error(void) { requireOwnerThread("ps_ui_last_error"); return state().lastError.c_str(); }

uint64_t ps_ui_menu_create(const char *title) {
  requireOwnerThread("ps_ui_menu_create");
  primec::ui::appkit::MemoryPhase memoryPhase("menus");
  if (!usable()) {
    return 0;
  }
  State &s = state();
  NSMenu *menu = [[NSMenu alloc] initWithTitle:toNSString(title)];
  menu.autoenablesItems = YES;
  const uint64_t handle = s.nextHandle++;
  tag(menu, handle);
  s.menus[handle] = menu;
  return handle;
}

bool ps_ui_menu_add_item(uint64_t menuHandle, const char *title, const char *shortcut, int32_t commandId) {
  requireOwnerThread("ps_ui_menu_add_item");
  primec::ui::appkit::MemoryPhase memoryPhase("menus");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  NSString *key = nil;
  NSEventModifierFlags mask = 0;
  parseShortcut(shortcut, &key, &mask);
  addMenuItem(menu, toNSString(title), @selector(menuCommand:), controller(), key, mask, commandId);
  return true;
}

bool ps_ui_menu_set_checked(uint64_t menuHandle, int32_t commandId, bool checked) {
  requireOwnerThread("ps_ui_menu_set_checked");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  bool found = false;
  for (NSMenuItem *item in menu.itemArray) {
    if (item.action == @selector(menuCommand:) && item.tag == commandId) {
      item.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
      found = true;
    }
  }
  return found;
}

bool ps_ui_menu_set_enabled(uint64_t menuHandle, int32_t commandId, bool enabled) {
  requireOwnerThread("ps_ui_menu_set_enabled");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  bool found = false;
  for (NSMenuItem *item in menu.itemArray) {
    if (item.action == @selector(menuCommand:) && item.tag == commandId) {
      item.enabled = enabled;
      found = true;
    }
  }
  if (found) {
    if (enabled) {
      state().disabledMenuItems.erase(commandId);
    } else {
      state().disabledMenuItems.insert(commandId);
    }
  }
  return found;
}

bool ps_ui_window_set_autosave_name(uint64_t window, const char *name) {
  requireOwnerThread("ps_ui_window_set_autosave_name");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || name == nullptr || *name == '\0') {
    return false;
  }
  if (state().prefOverridesActive) {
    return true; // test and snapshot runs neither read nor write the user's saved frames
  }
  return [w setFrameAutosaveName:toNSString(name)];
}

// ---- toolbar, preview modes and markdown edits (docs/NativeUiPlan.md section 17) -------------------------

uint64_t ps_ui_toolbar_create(void) {
  requireOwnerThread("ps_ui_toolbar_create");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  if (!usable()) {
    return 0;
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  s.toolbarDescs[handle];
  return handle;
}

namespace {

ToolbarDesc *toolbarDesc(uint64_t handle) {
  auto it = state().toolbarDescs.find(handle);
  return it != state().toolbarDescs.end() ? &it->second : nullptr;
}

} // namespace

bool ps_ui_toolbar_add_button(uint64_t toolbar, const char *title, const char *symbol, int32_t commandId) {
  requireOwnerThread("ps_ui_toolbar_add_button");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  if (desc == nullptr) {
    return false;
  }
  ToolbarItemDesc item;
  item.title = title != nullptr ? title : "";
  item.symbol = symbol != nullptr ? symbol : "";
  item.id = commandId;
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_toolbar_add_segments(uint64_t toolbar, const char *titles, int32_t firstCommandId) {
  requireOwnerThread("ps_ui_toolbar_add_segments");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  if (desc == nullptr || titles == nullptr || *titles == '\0') {
    return false;
  }
  ToolbarItemDesc item;
  item.kind = ToolbarItemDesc::Kind::Segments;
  item.id = firstCommandId;
  std::string current;
  for (const char *p = titles; *p != '\0'; ++p) {
    if (*p == '|') {
      item.segments.push_back(current);
      current.clear();
    } else {
      current += *p;
    }
  }
  item.segments.push_back(current);
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_toolbar_add_menu(uint64_t toolbar, const char *title, const char *symbol, uint64_t menu) {
  requireOwnerThread("ps_ui_toolbar_add_menu");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  NSMenu *items = usable() ? menuFor(menu) : nil;
  if (desc == nullptr || items == nil || items.supermenu != nil) {
    return false;
  }
  ToolbarItemDesc item;
  item.kind = ToolbarItemDesc::Kind::Menu;
  item.title = title != nullptr ? title : "";
  item.symbol = symbol != nullptr ? symbol : "";
  item.menu = menu;
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_toolbar_add_separator(uint64_t toolbar) {
  requireOwnerThread("ps_ui_toolbar_add_separator");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  if (desc == nullptr) {
    return false;
  }
  ToolbarItemDesc item;
  item.kind = ToolbarItemDesc::Kind::Separator;
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_window_set_toolbar(uint64_t window, uint64_t toolbar) {
  requireOwnerThread("ps_ui_window_set_toolbar");
  primec::ui::appkit::MemoryPhase memoryPhase("window_set_toolbar");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || (toolbar != 0 && toolbarDesc(toolbar) == nullptr)) {
    return false;
  }
  State &s = state();
  const auto shown = s.windowToolbars.find(window);
  if (toolbar != 0 && shown != s.windowToolbars.end() && w.toolbar == shown->second &&
      static_cast<PSToolbarDelegate *>(shown->second.delegate).toolbarHandle == toolbar) {
    return true; // the same toolbar again changes nothing
  }
  s.pendingToolbars.erase(window);
  if (toolbar == 0) {
    w.toolbar = nil;
    s.windowToolbars.erase(window);
    s.toolbarSelected.erase(window);
    applyWindowTitle(w);
    return true;
  }
  s.toolbarSelected.erase(window);
  if (isBackgroundTab(w)) {
    // Its toolbar (tens of milliseconds of layout each) comes when the tab is first shown.
    w.toolbar = nil;
    s.windowToolbars.erase(window);
    s.pendingToolbars[window] = toolbar;
    return true;
  }
  @autoreleasepool {
    NSToolbar *bar = [[NSToolbar alloc]
        initWithIdentifier:[NSString stringWithFormat:@"ps.toolbar.%llu.%llu", toolbar, window]];
    PSToolbarDelegate *delegate = [[PSToolbarDelegate alloc] init];
    delegate.toolbarHandle = toolbar;
    delegate.windowHandle = window;
    bar.delegate = delegate;
    objc_setAssociatedObject(bar, "ps.toolbar.delegate", delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    bar.displayMode = NSToolbarDisplayModeIconAndLabel;
    bar.allowsUserCustomization = NO;
    w.toolbar = bar;
    s.windowToolbars[window] = bar;
  }
  applyWindowTitle(w);
  return true;
}

// ---- running scripts (docs/NativeUiPlan.md section 18) ----------------------------------------------------------

namespace {

// Wakes ps_ui_wait_event, which sleeps in nextEvent until something arrives.
void wakeEventLoop() {
  NSEvent *wake = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                     location:NSZeroPoint
                                modifierFlags:0
                                    timestamp:0
                                 windowNumber:0
                                      context:nil
                                      subtype:0
                                        data1:0
                                        data2:0];
  [NSApp postEvent:wake atStart:NO];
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

bool ps_ui_script_running(uint64_t window) { requireOwnerThread("ps_ui_script_running"); return usable() && state().scripts.count(window) != 0; }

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

bool ps_ui_window_toolbar_select(uint64_t window, int32_t commandId) {
  requireOwnerThread("ps_ui_window_toolbar_select");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  const auto bar = state().windowToolbars.find(window);
  const auto pending = state().pendingToolbars.find(window);
  if (w == nil || (bar == state().windowToolbars.end() && pending == state().pendingToolbars.end())) {
    return false;
  }
  // The control may not exist yet (items are built when the toolbar first needs them, or the whole toolbar when a
  // tab behind the selected one is shown): remember the choice too.
  const uint64_t handle = bar != state().windowToolbars.end()
                              ? ((PSToolbarDelegate *)bar->second.delegate).toolbarHandle
                              : pending->second;
  const auto described = state().toolbarDescs.find(handle);
  bool known = false;
  if (described != state().toolbarDescs.end()) {
    for (const ToolbarItemDesc &item : described->second.items) {
      known = known || (item.kind == ToolbarItemDesc::Kind::Segments && commandId >= item.id &&
                        commandId < item.id + static_cast<int32_t>(item.segments.size()));
    }
  }
  if (!known) {
    return false;
  }
  state().toolbarSelected[window] = commandId;
  if (bar == state().windowToolbars.end()) {
    return true;
  }
  for (NSToolbarItem *item in bar->second.items) {
    NSSegmentedControl *segments = [item.view isKindOfClass:[NSSegmentedControl class]] ? (NSSegmentedControl *)item.view : nil;
    if (segments != nil && commandId >= segments.tag && commandId < segments.tag + segments.segmentCount) {
      segments.selectedSegment = commandId - segments.tag;
    }
  }
  return true;
}

namespace {

// Byte offsets of the library and UTF-16 offsets of NSTextView.
size_t byteOffset(NSString *text, NSUInteger location) {
  return [[text substringToIndex:std::min(location, text.length)] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
}

NSUInteger utf16Offset(const std::string &utf8, size_t bytes) {
  NSString *head = [[NSString alloc] initWithBytes:utf8.data()
                                            length:std::min(bytes, utf8.size())
                                          encoding:NSUTF8StringEncoding];
  return head.length;
}

} // namespace

bool ps_ui_text_view_markdown_edit(uint64_t view, int32_t operation, int32_t a, int32_t b) {
  requireOwnerThread("ps_ui_text_view_markdown_edit");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || operation < PS_UI_MARKDOWN_BOLD || operation > PS_UI_MARKDOWN_TABLE_PREVIOUS_CELL) {
    return false;
  }
  const char *utf8 = v.string.UTF8String;
  const std::string text = utf8 != nullptr ? utf8 : "";
  const NSRange selected = v.selectedRange;
  const primec::ui::MarkdownEditResult result =
      primec::ui::markdownEdit(text, byteOffset(v.string, selected.location),
                               byteOffset(v.string, NSMaxRange(selected)),
                               static_cast<primec::ui::MarkdownEditOp>(operation), a, b);
  if (!result.applied) {
    return false;
  }
  const NSUInteger from = utf16Offset(text, result.replaceStart);
  const NSRange replaced = NSMakeRange(from, utf16Offset(text, result.replaceEnd) - from);
  NSString *replacement = toNSString(result.replacement.c_str());
  // One edit through the text view's own path: it is undoable as a unit, marks the view modified and tells the
  // delegate (PS_UI_EVENT_TEXT_CHANGED); the scroll position stays.
  if (![v shouldChangeTextInRange:replaced replacementString:replacement]) {
    return false;
  }
  [v replaceCharactersInRange:replaced withString:replacement];
  [v didChangeText];
  const std::string now = primec::ui::applyMarkdownEdit(text, result);
  const NSUInteger start = utf16Offset(now, result.selectionStart);
  const NSUInteger end = utf16Offset(now, result.selectionEnd);
  v.selectedRange = NSMakeRange(start, end - start);
  [v scrollRangeToVisible:v.selectedRange];
  return true;
}

bool ps_ui_text_view_set_markdown_editing(uint64_t view, bool on) {
  requireOwnerThread("ps_ui_text_view_set_markdown_editing");
  if (!usable() || textView(view) == nil) {
    return false;
  }
  if (on) {
    state().markdownEditingViews.insert(view);
  } else {
    state().markdownEditingViews.erase(view);
  }
  return true;
}

// The text view's scroll view is hidden in the preview-only mode (the split view gives the page the whole window).
bool ps_ui_window_set_preview_mode(uint64_t window, int32_t mode) {
  requireOwnerThread("ps_ui_window_set_preview_mode");
  primec::ui::appkit::MemoryPhase memoryPhase("preview");
  if (!usable() || liveWindow(window) == nil || mode < PS_UI_PREVIEW_TEXT || mode > PS_UI_PREVIEW_ONLY) {
    return false;
  }
  if (mode == PS_UI_PREVIEW_TEXT) {
    return ps_ui_window_set_preview(window, false);
  }
  State &s = state();
  if (!previewOn(window) && !ps_ui_window_set_preview(window, true)) {
    return false;
  }
  NSScrollView *scroll = previewTextScroll(window);
  NSSplitView *split = s.previewSplits[window];
  if (scroll == nil || split == nil) {
    return false;
  }
  if (mode == PS_UI_PREVIEW_ONLY) {
    scroll.hidden = YES;
    [split adjustSubviews];
  } else if (scroll.hidden) {
    scroll.hidden = NO;
    [split setPosition:split.bounds.size.width / 2 ofDividerAtIndex:0];
    [liveWindow(window) makeFirstResponder:textView(s.windowContent[window])];
  }
  s.previewModes[window] = mode;
  return true;
}

int32_t ps_ui_window_preview_mode(uint64_t window) {
  requireOwnerThread("ps_ui_window_preview_mode");
  if (!usable() || liveWindow(window) == nil || !previewOn(window)) {
    return PS_UI_PREVIEW_TEXT;
  }
  const auto mode = state().previewModes.find(window);
  return mode != state().previewModes.end() ? mode->second : PS_UI_PREVIEW_SPLIT;
}

namespace {
// The web view of a preview whose split view holds a placeholder: made, put in the placeholder's place, and given the
// page. False when WebKit is missing.
bool attachPreviewWeb(uint64_t window) {
  State &s = state();
  const auto placeholder = s.previewPlaceholders.find(window);
  if (placeholder == s.previewPlaceholders.end()) {
    return true;
  }
  Class configurationClass = webKitClass(@"WKWebViewConfiguration");
  Class webClass = dropWebViewClass();
  if (webClass == Nil) {
    webClass = webKitClass(@"WKWebView");
  }
  NSScrollView *scroll = previewTextScroll(window);
  if (configurationClass == Nil || webClass == Nil || scroll == nil) {
    return false;
  }
  @autoreleasepool {
    NSView *spot = placeholder->second;
    id configuration = [[configurationClass alloc] init];
    // The page is fixed text: nothing in it runs.
    [[configuration valueForKey:@"defaultWebpagePreferences"] setValue:@NO forKey:@"allowsContentJavaScript"];
    NSView *web = ((id(*)(id, SEL, NSRect, id))objc_msgSend)([webClass alloc],
                                                             NSSelectorFromString(@"initWithFrame:configuration:"),
                                                             spot.frame, configuration);
    static id delegate = [[previewDelegateClass() alloc] init];
    [web setValue:delegate forKey:@"navigationDelegate"];
    tag(web, window);
    [web registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    [spot.superview replaceSubview:spot with:web];
    s.previewPlaceholders.erase(window);
    s.previewWebs[window] = web;
    // The page follows the text view when it scrolls (the text view follows the page through the monitor).
    scroll.contentView.postsBoundsChangedNotifications = YES;
    s.previewObservers[window] =
        [NSNotificationCenter.defaultCenter addObserverForName:NSViewBoundsDidChangeNotification
                                                        object:scroll.contentView
                                                         queue:nil
                                                    usingBlock:^(NSNotification *) {
                                                      if (!state().previewSyncing[window]) {
                                                        syncWebFromText(window, false);
                                                      }
                                                    }];
    ensurePreviewEventMonitor();
    renderPreview(window);
  }
  return true;
}
} // namespace

bool ps_ui_window_set_preview(uint64_t window, bool on) {
  requireOwnerThread("ps_ui_window_set_preview");
  primec::ui::appkit::MemoryPhase memoryPhase("preview");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  State &s = state();
  const auto content = s.windowContent.find(window);
  NSTextView *view = content != s.windowContent.end() ? textView(content->second) : nil;
  NSScrollView *scroll = previewTextScroll(window);
  if (on == previewOn(window)) {
    return true; // already as asked
  }
  hideOutputPane(window); // the preview lays the window's content out itself
  const NSRect contentRect = primec::ui::appkit::windowBodyRect(window, w);
  if (!on) {
    // The text view alone again.
    if (const auto web = s.previewWebs.find(window); web != s.previewWebs.end()) {
      [web->second removeFromSuperview];
    }
    if (const auto placeholder = s.previewPlaceholders.find(window); placeholder != s.previewPlaceholders.end()) {
      [placeholder->second removeFromSuperview];
    }
    if (scroll != nil) {
      scroll.hidden = NO;
      [scroll removeFromSuperview];
      scroll.frame = contentRect;
      scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
      primec::ui::appkit::setWindowBody(window, w, scroll);
      [w makeFirstResponder:view];
    }
    dropPreviewState(window);
    return true;
  }
  if (view == nil || scroll == nil) {
    return false;
  }
  if (webKitClass(@"WKWebViewConfiguration") == Nil || (dropWebViewClass() == Nil && webKitClass(@"WKWebView") == Nil)) {
    return false;
  }
  @autoreleasepool {
    NSSplitView *split = [[NSSplitView alloc] initWithFrame:contentRect];
    split.vertical = YES;
    split.dividerStyle = NSSplitViewDividerStyleThin;
    split.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    primec::ui::appkit::setWindowBody(window, w, split);
    [split addSubview:scroll];
    // A tab behind the selected one shows no page yet: a plain view holds its place until the tab is first shown,
    // so restoring a session with previews loads no web view for the tabs nobody looks at.
    NSView *placeholder = [[NSView alloc] initWithFrame:contentRect];
    [split addSubview:placeholder];
    [split setPosition:contentRect.size.width / 2 ofDividerAtIndex:0];
    [w makeFirstResponder:view];
    s.previews[window] = true;
    s.previewModes[window] = PS_UI_PREVIEW_SPLIT;
    s.previewSplits[window] = split;
    s.previewPlaceholders[window] = placeholder;
    if (!isBackgroundTab(w)) {
      attachPreviewWeb(window);
    }
  }
  return true;
}

bool ps_ui_window_has_preview(uint64_t window) {
  requireOwnerThread("ps_ui_window_has_preview");
  return usable() && liveWindow(window) != nil && previewOn(window);
}

// Refreshes that follow each other closely (every keystroke) become one page load per run-loop turn.
bool ps_ui_window_refresh_preview(uint64_t window) {
  requireOwnerThread("ps_ui_window_refresh_preview");
  if (!ps_ui_window_has_preview(window)) {
    return false;
  }
  State &s = state();
  if (!s.previewRefreshPending[window]) {
    s.previewRefreshPending[window] = true;
    s.previewLoading[window] = true; // a snapshot waits for the page
    dispatch_async(dispatch_get_main_queue(), ^{
      state().previewRefreshPending[window] = false;
      if (previewOn(window)) {
        renderPreview(window);
      } else {
        state().previewLoading[window] = false;
      }
    });
  }
  return true;
}

bool ps_ui_menu_follow_preview(uint64_t menuHandle, int32_t commandId) {
  requireOwnerThread("ps_ui_menu_follow_preview");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  bool found = false;
  for (NSMenuItem *item in menu.itemArray) {
    if (item.action == @selector(menuCommand:) && item.tag == commandId) {
      found = true;
    }
  }
  if (found) {
    state().previewMenuItems.insert(commandId);
  }
  return found;
}

uint64_t ps_ui_label_create(const char *text) {
  requireOwnerThread("ps_ui_label_create");
  return usable() ? createControl(ControlInfo::Kind::Label, [NSTextField labelWithString:toNSString(text)]) : 0;
}

bool ps_ui_label_set_text(uint64_t label, const char *text) {
  requireOwnerThread("ps_ui_label_set_text");
  ControlInfo *info = controlOfKind(label, ControlInfo::Kind::Label);
  if (info == nullptr || text == nullptr) {
    return false;
  }
  NSTextField *field = (NSTextField *)info->view;
  field.stringValue = toNSString(text);
  [field invalidateIntrinsicContentSize];
  return true;
}

uint64_t ps_ui_checkbox_create(const char *title, bool checked) {
  requireOwnerThread("ps_ui_checkbox_create");
  if (!usable()) {
    return 0;
  }
  NSButton *box = [NSButton checkboxWithTitle:toNSString(title) target:controller() action:@selector(controlChanged:)];
  box.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
  // A title stays on one line: wrapping would make the control's fitting width the width of a word.
  box.lineBreakMode = NSLineBreakByClipping;
  [box setContentCompressionResistancePriority:NSLayoutPriorityRequired forOrientation:NSLayoutConstraintOrientationHorizontal];
  return createControl(ControlInfo::Kind::CheckBox, box);
}

bool ps_ui_checkbox_set_checked(uint64_t checkbox, bool checked) {
  requireOwnerThread("ps_ui_checkbox_set_checked");
  ControlInfo *info = controlOfKind(checkbox, ControlInfo::Kind::CheckBox);
  if (info == nullptr) {
    return false;
  }
  ((NSButton *)info->view).state = checked ? NSControlStateValueOn : NSControlStateValueOff;
  return true;
}

bool ps_ui_checkbox_checked(uint64_t checkbox) {
  requireOwnerThread("ps_ui_checkbox_checked");
  ControlInfo *info = controlOfKind(checkbox, ControlInfo::Kind::CheckBox);
  return info != nullptr && ((NSButton *)info->view).state == NSControlStateValueOn;
}

uint64_t ps_ui_popup_create(void) {
  requireOwnerThread("ps_ui_popup_create");
  if (!usable()) {
    return 0;
  }
  NSPopUpButton *popup = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  popup.menu.autoenablesItems = NO;
  popup.target = controller();
  popup.action = @selector(controlChanged:);
  return createControl(ControlInfo::Kind::Popup, popup);
}

bool ps_ui_popup_add_item(uint64_t popup, const char *title) {
  requireOwnerThread("ps_ui_popup_add_item");
  ControlInfo *info = controlOfKind(popup, ControlInfo::Kind::Popup);
  if (info == nullptr || title == nullptr) {
    return false;
  }
  NSPopUpButton *button = (NSPopUpButton *)info->view;
  // The menu is used directly: addItemWithTitle: on the button drops an item whose title is already there.
  NSMenuItem *item = [button.menu addItemWithTitle:toNSString(title) action:nil keyEquivalent:@""];
  item.enabled = YES;
  if (button.numberOfItems == 1) {
    [button selectItemAtIndex:0];
  }
  return true;
}

bool ps_ui_popup_select(uint64_t popup, int32_t index) {
  requireOwnerThread("ps_ui_popup_select");
  ControlInfo *info = controlOfKind(popup, ControlInfo::Kind::Popup);
  NSPopUpButton *button = info != nullptr ? (NSPopUpButton *)info->view : nil;
  if (button == nil || index < 0 || index >= button.numberOfItems) {
    return false;
  }
  [button selectItemAtIndex:index];
  return true;
}

int32_t ps_ui_popup_selected(uint64_t popup) {
  requireOwnerThread("ps_ui_popup_selected");
  ControlInfo *info = controlOfKind(popup, ControlInfo::Kind::Popup);
  return info != nullptr ? static_cast<int32_t>(((NSPopUpButton *)info->view).indexOfSelectedItem) : -1;
}

uint64_t ps_ui_form_create(void) {
  requireOwnerThread("ps_ui_form_create");
  if (!usable()) {
    return 0;
  }
  NSGridView *grid = [NSGridView gridViewWithNumberOfColumns:2 rows:0];
  grid.columnSpacing = 12;
  grid.rowSpacing = 10;
  grid.rowAlignment = NSGridRowAlignmentFirstBaseline;
  [grid columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
  [grid columnAtIndex:1].xPlacement = NSGridCellPlacementLeading;
  return createControl(ControlInfo::Kind::Form, grid);
}

bool ps_ui_form_add_heading(uint64_t form, const char *title) {
  requireOwnerThread("ps_ui_form_add_heading");
  ControlInfo *info = controlOfKind(form, ControlInfo::Kind::Form);
  if (info == nullptr || title == nullptr) {
    return false;
  }
  NSGridView *grid = (NSGridView *)info->view;
  NSTextField *heading = [NSTextField labelWithString:toNSString(title)];
  heading.font = [NSFont boldSystemFontOfSize:NSFont.systemFontSize];
  NSGridRow *row = [grid addRowWithViews:@[ heading, [NSGridCell emptyContentView] ]];
  [row mergeCellsInRange:NSMakeRange(0, 2)];
  [row cellAtIndex:0].xPlacement = NSGridCellPlacementLeading;
  if ([grid indexOfRow:row] > 0) {
    row.topPadding = 12;
  }
  return true;
}

bool ps_ui_form_add_row(uint64_t form, const char *label, uint64_t control) {
  requireOwnerThread("ps_ui_form_add_row");
  ControlInfo *info = controlOfKind(form, ControlInfo::Kind::Form);
  ControlInfo *child = info != nullptr && control != form ? freeControl(control) : nullptr;
  if (child == nullptr || label == nullptr) {
    return false;
  }
  [(NSGridView *)info->view addRowWithViews:@[ [NSTextField labelWithString:toNSString(label)], child->view ]];
  child->parent = form;
  return true;
}

bool ps_ui_form_add_control(uint64_t form, uint64_t control) {
  requireOwnerThread("ps_ui_form_add_control");
  ControlInfo *info = controlOfKind(form, ControlInfo::Kind::Form);
  ControlInfo *child = info != nullptr && control != form ? freeControl(control) : nullptr;
  if (child == nullptr) {
    return false;
  }
  // The blank first cell is an empty label, not the grid's empty-content marker: a column of only markers and
  // merged headings takes no width, and the controls beside it would not count in the form's size.
  [(NSGridView *)info->view addRowWithViews:@[ [NSTextField labelWithString:@""], child->view ]];
  child->parent = form;
  return true;
}

uint64_t ps_ui_tabs_create(void) {
  requireOwnerThread("ps_ui_tabs_create");
  if (!usable()) {
    return 0;
  }
  return createControl(ControlInfo::Kind::Tabs, [[NSTabView alloc] initWithFrame:NSZeroRect]);
}

bool ps_ui_tabs_add(uint64_t tabs, const char *title, uint64_t content) {
  requireOwnerThread("ps_ui_tabs_add");
  ControlInfo *info = controlOfKind(tabs, ControlInfo::Kind::Tabs);
  ControlInfo *page = info != nullptr && content != tabs ? freeControl(content) : nullptr;
  if (page == nullptr || title == nullptr) {
    return false;
  }
  NSTabViewItem *item = [[NSTabViewItem alloc] initWithIdentifier:@(content)];
  item.label = toNSString(title);
  item.view = paddedView(page->view, PageMargin);
  [(NSTabView *)info->view addTabViewItem:item];
  page->parent = tabs;
  return true;
}

bool ps_ui_tabs_select(uint64_t tabs, int32_t index) {
  requireOwnerThread("ps_ui_tabs_select");
  ControlInfo *info = controlOfKind(tabs, ControlInfo::Kind::Tabs);
  NSTabView *view = info != nullptr ? (NSTabView *)info->view : nil;
  if (view == nil || index < 0 || index >= view.numberOfTabViewItems) {
    return false;
  }
  [view selectTabViewItemAtIndex:index];
  return true;
}

// A settings window is never a tab, is as large as its content needs, and has no minimize or zoom; a
// document window is the default.
bool ps_ui_window_set_style(uint64_t window, int32_t style) {
  requireOwnerThread("ps_ui_window_set_style");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || (style != PS_UI_WINDOW_DOCUMENT && style != PS_UI_WINDOW_SETTINGS)) {
    return false;
  }
  if (style == PS_UI_WINDOW_SETTINGS) {
    if (w.tabbedWindows.count > 1) {
      return false;
    }
    w.tabbingMode = NSWindowTabbingModeDisallowed;
    w.styleMask = w.styleMask & ~(NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable);
    [w standardWindowButton:NSWindowZoomButton].enabled = NO;
    [w standardWindowButton:NSWindowMiniaturizeButton].enabled = NO;
    fitSettingsWindow(w, window);
  } else {
    w.tabbingMode = NSWindowTabbingModePreferred;
    w.styleMask = w.styleMask | NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable;
    [w standardWindowButton:NSWindowZoomButton].enabled = YES;
    [w standardWindowButton:NSWindowMiniaturizeButton].enabled = YES;
  }
  return true;
}

// The text's size in points: the base font and every styled run keep their weight and slant at the new size,
// so a highlighted document changes size at once.
bool ps_ui_text_view_set_font_size(uint64_t view, int32_t points) {
  requireOwnerThread("ps_ui_text_view_set_font_size");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || points < 6 || points > 96) {
    return false;
  }
  State &s = state();
  s.fontPoints[view] = points;
  NSFont *base = s.baseFonts[view];
  if (base != nil) {
    s.baseFonts[view] = [NSFont fontWithDescriptor:base.fontDescriptor size:points];
  }
  NSTextStorage *storage = v.textStorage;
  [v.undoManager disableUndoRegistration];
  [storage beginEditing];
  [storage enumerateAttribute:NSFontAttributeName
                      inRange:NSMakeRange(0, storage.length)
                      options:0
                   usingBlock:^(id value, NSRange range, BOOL *stop) {
                     if ([value isKindOfClass:[NSFont class]]) {
                       NSFont *font = value;
                       [storage addAttribute:NSFontAttributeName
                                       value:[NSFont fontWithDescriptor:font.fontDescriptor size:points]
                                       range:range];
                     }
                   }];
  [storage endEditing];
  [v.undoManager enableUndoRegistration];
  NSMutableDictionary *typing = [v.typingAttributes mutableCopy];
  typing[NSFontAttributeName] = s.baseFonts[view] != nil ? s.baseFonts[view] : [NSFont systemFontOfSize:points];
  v.typingAttributes = typing;
  return true;
}

bool ps_ui_preview_set_scroll_mode(int32_t mode) {
  requireOwnerThread("ps_ui_preview_set_scroll_mode");
  if (!usable() || mode < PS_UI_SCROLL_OFF || mode > PS_UI_SCROLL_CURSOR) {
    return false;
  }
  state().previewScrollMode = mode;
  applyScrollModeToPreviews();
  return true;
}

const char *ps_ui_event_text(void) {
  requireOwnerThread("ps_ui_event_text");
  State &s = state();
  s.returnedText = usable() ? s.current.text : std::string();
  return s.returnedText.c_str();
}

uint64_t ps_ui_button_create(const char *title) {
  requireOwnerThread("ps_ui_button_create");
  if (!usable()) {
    return 0;
  }
  NSButton *button = [NSButton buttonWithTitle:toNSString(title) target:controller() action:@selector(controlChanged:)];
  return createControl(ControlInfo::Kind::Button, button);
}

bool ps_ui_button_set_title(uint64_t button, const char *title) {
  requireOwnerThread("ps_ui_button_set_title");
  ControlInfo *info = controlOfKind(button, ControlInfo::Kind::Button);
  if (info == nullptr || title == nullptr) {
    return false;
  }
  [(NSButton *)info->view setTitle:toNSString(title)];
  return true;
}

// ---- lists --------------------------------------------------------------------------------------------------

uint64_t ps_ui_list_create(void) {
  requireOwnerThread("ps_ui_list_create");
  if (!usable()) {
    return 0;
  }
  PSListModel *model = [[PSListModel alloc] init];
  model.items = [NSMutableArray array];
  NSTableView *table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"text"];
  column.resizingMask = NSTableColumnAutoresizingMask;
  [table addTableColumn:column];
  table.headerView = nil;
  table.allowsMultipleSelection = YES;
  table.allowsEmptySelection = YES;
  table.usesAlternatingRowBackgroundColors = YES;
  table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  table.dataSource = model;
  table.delegate = model;
  model.table = table;
  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.documentView = table;
  scroll.hasVerticalScroller = YES;
  scroll.borderType = NSBezelBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.widthAnchor constraintEqualToConstant:520].active = YES;
  [scroll.heightAnchor constraintEqualToConstant:260].active = YES;
  const uint64_t handle = createControl(ControlInfo::Kind::List, scroll);
  model.handle = handle;
  state().controls[handle].model = model;
  return handle;
}

namespace {
PSListModel *listModel(uint64_t list) {
  ControlInfo *info = controlOfKind(list, ControlInfo::Kind::List);
  return info != nullptr ? (PSListModel *)info->model : nil;
}
} // namespace

bool ps_ui_list_add_item(uint64_t list, const char *text) {
  requireOwnerThread("ps_ui_list_add_item");
  PSListModel *model = listModel(list);
  if (model == nil || text == nullptr) {
    return false;
  }
  model.quiet = YES;
  [model.items addObject:toNSString(text)];
  [model.table reloadData];
  model.quiet = NO;
  return true;
}

bool ps_ui_list_set_item(uint64_t list, int32_t index, const char *text) {
  requireOwnerThread("ps_ui_list_set_item");
  PSListModel *model = listModel(list);
  if (model == nil || text == nullptr || index < 0 || static_cast<NSUInteger>(index) >= model.items.count) {
    return false;
  }
  model.quiet = YES;
  model.items[static_cast<NSUInteger>(index)] = toNSString(text);
  [model.table reloadDataForRowIndexes:[NSIndexSet indexSetWithIndex:static_cast<NSUInteger>(index)]
                         columnIndexes:[NSIndexSet indexSetWithIndex:0]];
  model.quiet = NO;
  return true;
}

int32_t ps_ui_list_item_count(uint64_t list) {
  requireOwnerThread("ps_ui_list_item_count");
  PSListModel *model = listModel(list);
  return model != nil ? static_cast<int32_t>(model.items.count) : 0;
}

bool ps_ui_list_set_selected(uint64_t list, int32_t index, bool selected) {
  requireOwnerThread("ps_ui_list_set_selected");
  PSListModel *model = listModel(list);
  if (model == nil || index < 0 || static_cast<NSUInteger>(index) >= model.items.count) {
    return false;
  }
  model.quiet = YES;
  if (selected) {
    [model.table selectRowIndexes:[NSIndexSet indexSetWithIndex:static_cast<NSUInteger>(index)] byExtendingSelection:YES];
  } else {
    [model.table deselectRow:index];
  }
  model.quiet = NO;
  return true;
}

bool ps_ui_list_is_selected(uint64_t list, int32_t index) {
  requireOwnerThread("ps_ui_list_is_selected");
  PSListModel *model = listModel(list);
  return model != nil && index >= 0 && [model.table isRowSelected:index];
}

// ---- file types and the default application ---------------------------------------------------------------

extern "C++" {
namespace {
struct DocumentTypeInfo {
  std::string name;
  std::string extensions;
};

// The kinds of file the bundle's Info.plist declares (CFBundleDocumentTypes), read once.
const std::vector<DocumentTypeInfo> &bundleDocumentTypes() {
  static const std::vector<DocumentTypeInfo> types = [] {
    std::vector<DocumentTypeInfo> found;
    NSArray *declared = NSBundle.mainBundle.infoDictionary[@"CFBundleDocumentTypes"];
    if ([declared isKindOfClass:[NSArray class]]) {
      for (NSDictionary *entry in declared) {
        NSString *name = entry[@"CFBundleTypeName"];
        NSArray *extensions = entry[@"CFBundleTypeExtensions"];
        if (![name isKindOfClass:[NSString class]] || ![extensions isKindOfClass:[NSArray class]]) {
          continue;
        }
        found.push_back({name.UTF8String, [extensions componentsJoinedByString:@","].UTF8String});
      }
    }
    return found;
  }();
  return types;
}

// The content type of an extension ("md" or ".md"); nil when the system does not know it.
UTType *typeOfExtension(NSString *extension) {
  NSString *name = [extension hasPrefix:@"."] ? [extension substringFromIndex:1] : extension;
  return name.length > 0 ? [UTType typeWithFilenameExtension:name] : nil;
}
} // namespace
}

int32_t ps_ui_document_type_count(void) { requireOwnerThread("ps_ui_document_type_count"); return static_cast<int32_t>(bundleDocumentTypes().size()); }

const char *ps_ui_document_type_name(int32_t index) {
  requireOwnerThread("ps_ui_document_type_name");
  State &s = state();
  const auto &types = bundleDocumentTypes();
  s.returnedText = index >= 0 && static_cast<size_t>(index) < types.size() ? types[static_cast<size_t>(index)].name : "";
  return s.returnedText.c_str();
}

const char *ps_ui_document_type_extensions(int32_t index) {
  requireOwnerThread("ps_ui_document_type_extensions");
  State &s = state();
  const auto &types = bundleDocumentTypes();
  s.returnedText =
      index >= 0 && static_cast<size_t>(index) < types.size() ? types[static_cast<size_t>(index)].extensions : "";
  return s.returnedText.c_str();
}

const char *ps_ui_app_path(void) {
  requireOwnerThread("ps_ui_app_path");
  State &s = state();
  NSString *path = NSBundle.mainBundle.bundlePath;
  s.returnedText = [path hasSuffix:@".app"] ? path.UTF8String : "";
  return s.returnedText.c_str();
}

const char *ps_ui_default_app(const char *extension) {
  requireOwnerThread("ps_ui_default_app");
  State &s = state();
  s.returnedText.clear();
  @autoreleasepool {
    UTType *type = typeOfExtension(toNSString(extension));
    NSURL *url = type != nil ? [NSWorkspace.sharedWorkspace URLForApplicationToOpenContentType:type] : nil;
    if (url != nil && url.path != nil) {
      s.returnedText = url.path.UTF8String;
    }
  }
  return s.returnedText.c_str();
}

// The system asks the user to confirm every content type it is asked to change, one question each (the older
// Launch Services call does not change anything any more, it only reports success). So the request is cut down to
// what the system must be asked: extensions that share a content type (txt and text) count once, and the types the
// application already is the default of are left out. The answers are awaited with the run loop running.
// PRIMESTRUCT_UI_DEFAULT_APP_PLAN=file only writes those content types to the file (tests): nothing is changed.
bool ps_ui_set_default_app(const char *extensions, const char *appPath) {
  requireOwnerThread("ps_ui_set_default_app");
  if (!usable() || extensions == nullptr) {
    return false;
  }
  @autoreleasepool {
    NSString *application = appPath != nullptr && *appPath != '\0' ? toNSString(appPath) : NSBundle.mainBundle.bundlePath;
    NSURL *applicationURL = [NSURL fileURLWithPath:application];
    NSMutableArray<UTType *> *types = [NSMutableArray array];
    NSMutableSet<NSString *> *seen = [NSMutableSet set];
    bool failed = false;
    for (NSString *extension in [toNSString(extensions) componentsSeparatedByString:@","]) {
      NSString *trimmed = [extension stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
      if (trimmed.length == 0) {
        continue;
      }
      UTType *type = typeOfExtension(trimmed);
      if (type == nil) {
        failed = true; // the system does not know the extension (the app is not registered yet)
        continue;
      }
      if (![seen containsObject:type.identifier]) {
        [seen addObject:type.identifier];
        [types addObject:type];
      }
    }
    NSMutableArray<UTType *> *changes = [NSMutableArray array];
    for (UTType *type in types) {
      NSURL *current = [NSWorkspace.sharedWorkspace URLForApplicationToOpenContentType:type];
      if (current == nil || ![current.path isEqualToString:applicationURL.path]) {
        [changes addObject:type];
      }
    }
    if (const char *plan = std::getenv("PRIMESTRUCT_UI_DEFAULT_APP_PLAN"); plan != nullptr && *plan != '\0') {
      NSMutableString *text = [NSMutableString string];
      for (UTType *type in changes) {
        [text appendFormat:@"%@\n", type.identifier];
      }
      [text writeToFile:toNSString(plan) atomically:YES encoding:NSUTF8StringEncoding error:nil];
      return !failed && types.count > 0;
    }
    for (UTType *type in changes) {
      __block BOOL done = NO;
      __block BOOL succeeded = NO;
      [NSWorkspace.sharedWorkspace setDefaultApplicationAtURL:applicationURL
                                           toOpenContentType:type
                                           completionHandler:^(NSError *error) {
                                             succeeded = error == nil;
                                             done = YES;
                                           }];
      NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:60];
      while (!done && limit.timeIntervalSinceNow > 0) {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
      }
      failed = failed || !succeeded;
    }
    return !failed && types.count > 0;
  }
}


int32_t ps_ui_pref_get_int(const char *key, int32_t fallback) {
  requireOwnerThread("ps_ui_pref_get_int");
  if (!usable() || key == nullptr || *key == '\0') {
    return fallback;
  }
  State &s = state();
  if (const auto it = s.intOverrides.find(key); it != s.intOverrides.end()) {
    return it->second;
  }
  if (s.prefOverridesActive) {
    return fallback;
  }
  NSString *name = [@"ps.pref." stringByAppendingString:toNSString(key)];
  NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
  return [defaults objectForKey:name] != nil ? static_cast<int32_t>([defaults integerForKey:name]) : fallback;
}

bool ps_ui_pref_set_int(const char *key, int32_t value) {
  requireOwnerThread("ps_ui_pref_set_int");
  if (!usable() || key == nullptr || *key == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.intOverrides[key] = value;
    return true;
  }
  [NSUserDefaults.standardUserDefaults setInteger:value forKey:[@"ps.pref." stringByAppendingString:toNSString(key)]];
  return true;
}

static NSString *listName(const char *key) { return [@"ps.list." stringByAppendingString:toNSString(key)]; }

bool ps_ui_pref_list_clear(const char *key) {
  requireOwnerThread("ps_ui_pref_list_clear");
  if (!usable() || key == nullptr || *key == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.listOverrides[key].clear();
  } else {
    [NSUserDefaults.standardUserDefaults setObject:@[] forKey:listName(key)];
  }
  return true;
}

bool ps_ui_pref_list_add(const char *key, const char *text) {
  requireOwnerThread("ps_ui_pref_list_add");
  if (!usable() || key == nullptr || *key == '\0' || text == nullptr) {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.listOverrides[key].push_back(text);
  } else {
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    NSMutableArray *items = [([defaults arrayForKey:listName(key)] ?: @[]) mutableCopy];
    [items addObject:toNSString(text)];
    [defaults setObject:items forKey:listName(key)];
  }
  return true;
}

int32_t ps_ui_pref_list_count(const char *key) {
  requireOwnerThread("ps_ui_pref_list_count");
  if (!usable() || key == nullptr || *key == '\0') {
    return 0;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    const auto it = s.listOverrides.find(key);
    return it != s.listOverrides.end() ? static_cast<int32_t>(it->second.size()) : 0;
  }
  return static_cast<int32_t>([NSUserDefaults.standardUserDefaults arrayForKey:listName(key)].count);
}

const char *ps_ui_pref_list_get(const char *key, int32_t index) {
  requireOwnerThread("ps_ui_pref_list_get");
  State &s = state();
  s.returnedText.clear();
  if (usable() && key != nullptr && *key != '\0' && index >= 0) {
    if (s.prefOverridesActive) {
      const auto it = s.listOverrides.find(key);
      if (it != s.listOverrides.end() && static_cast<size_t>(index) < it->second.size()) {
        s.returnedText = it->second[static_cast<size_t>(index)];
      }
    } else {
      NSArray *items = [NSUserDefaults.standardUserDefaults arrayForKey:listName(key)];
      if (static_cast<NSUInteger>(index) < items.count && [items[static_cast<NSUInteger>(index)] isKindOfClass:NSString.class]) {
        s.returnedText = [items[static_cast<NSUInteger>(index)] UTF8String];
      }
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_menu_add_submenu(uint64_t menuHandle, const char *title, uint64_t submenuHandle) {
  requireOwnerThread("ps_ui_menu_add_submenu");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  NSMenu *child = usable() ? menuFor(submenuHandle) : nil;
  if (menu == nil || child == nil || menu == child || child.supermenu != nil) {
    return false;
  }
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:toNSString(title) action:nil keyEquivalent:@""];
  child.title = toNSString(title);
  item.submenu = child;
  [menu addItem:item];
  return true;
}

bool ps_ui_menu_clear(uint64_t menuHandle) {
  requireOwnerThread("ps_ui_menu_clear");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  [menu removeAllItems];
  return true;
}

int32_t ps_ui_menu_add_recent_files(uint64_t menuHandle, int32_t firstCommandId, int32_t maxItems) {
  requireOwnerThread("ps_ui_menu_add_recent_files");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil || maxItems <= 0) {
    return 0;
  }
  const std::vector<std::string> paths = recentFilePaths();
  int32_t added = 0;
  for (size_t i = 0; i < paths.size() && added < maxItems; ++i) {
    addMenuItem(menu, toNSString(primec::ui::recentFileTitle(paths, i).c_str()), @selector(menuCommand:),
                controller(), @"", 0, firstCommandId + static_cast<int32_t>(i));
    ++added;
  }
  return added;
}

bool ps_ui_recent_add(const char *path) {
  requireOwnerThread("ps_ui_recent_add");
  if (!usable() || path == nullptr || *path == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.recentOverride.erase(std::remove(s.recentOverride.begin(), s.recentOverride.end(), std::string(path)),
                           s.recentOverride.end());
    s.recentOverride.insert(s.recentOverride.begin(), path);
    if (s.recentOverride.size() > 10) {
      s.recentOverride.resize(10);
    }
    return true;
  }
  std::vector<std::string> paths = recentFilePaths();
  paths.erase(std::remove(paths.begin(), paths.end(), std::string(path)), paths.end());
  paths.insert(paths.begin(), path);
  if (paths.size() > 10) {
    paths.resize(10);
  }
  storeRecentFilePaths(paths);
  if (s.firstFrameDone) {
    [NSDocumentController.sharedDocumentController noteNewRecentDocumentURL:[NSURL fileURLWithPath:toNSString(path)]];
  } else {
    // A document opened at launch: the system's entry (the document controller and a Spotlight donation) comes after
    // the first frame.
    s.recentAfterFirstFrame.emplace_back(path);
    watchForFirstFrame();
  }
  return true;
}

const char *ps_ui_recent_path(int32_t index) {
  requireOwnerThread("ps_ui_recent_path");
  State &s = state();
  const std::vector<std::string> paths = usable() ? recentFilePaths() : std::vector<std::string>();
  s.returnedText = index >= 0 && static_cast<size_t>(index) < paths.size() ? paths[static_cast<size_t>(index)]
                                                                           : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_recent_clear(void) {
  requireOwnerThread("ps_ui_recent_clear");
  if (!usable()) {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.recentOverride.clear();
  } else {
    storeRecentFilePaths({});
    [NSDocumentController.sharedDocumentController clearRecentDocuments:nil];
  }
  return true;
}

bool ps_ui_pref_get_bool(const char *key, bool fallback) {
  requireOwnerThread("ps_ui_pref_get_bool");
  if (!usable() || key == nullptr || *key == '\0') {
    return fallback;
  }
  State &s = state();
  if (const auto it = s.prefOverrides.find(key); it != s.prefOverrides.end()) {
    return it->second;
  }
  if (s.prefOverridesActive) {
    return fallback;
  }
  NSString *name = [@"ps.pref." stringByAppendingString:toNSString(key)];
  NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
  return [defaults objectForKey:name] != nil ? [defaults boolForKey:name] : fallback;
}

bool ps_ui_pref_set_bool(const char *key, bool value) {
  requireOwnerThread("ps_ui_pref_set_bool");
  if (!usable() || key == nullptr || *key == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.prefOverrides[key] = value;
    return true;
  }
  [NSUserDefaults.standardUserDefaults setBool:value forKey:[@"ps.pref." stringByAppendingString:toNSString(key)]];
  return true;
}

bool ps_ui_menu_add_separator(uint64_t menuHandle) {
  requireOwnerThread("ps_ui_menu_add_separator");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  [menu addItem:[NSMenuItem separatorItem]];
  return true;
}

bool ps_ui_menu_add_standard(uint64_t menuHandle, int32_t standardId) {
  requireOwnerThread("ps_ui_menu_add_standard");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  // Titles and shortcuts come from the table the headless backend reports too.
  const primec::ui::StandardItemInfo info = primec::ui::standardItemInfo(standardId);
  if (info.title == nullptr) {
    return false;
  }
  SEL action = nil;
  id target = nil; // nil: the first responder, so the focused text view handles it
  NSInteger itemTag = 0;
  switch (standardId) {
  case PS_UI_STANDARD_UNDO: action = @selector(undo:); break;
  case PS_UI_STANDARD_REDO: action = @selector(redo:); break;
  case PS_UI_STANDARD_CUT: action = @selector(cut:); break;
  case PS_UI_STANDARD_COPY: action = @selector(copy:); break;
  case PS_UI_STANDARD_PASTE: action = @selector(paste:); break;
  case PS_UI_STANDARD_SELECT_ALL: action = @selector(selectAll:); break;
  case PS_UI_STANDARD_FIND:
    action = @selector(performTextFinderAction:);
    itemTag = NSTextFinderActionShowFindInterface;
    break;
  case PS_UI_STANDARD_QUIT:
    action = @selector(quitRequested:);
    target = controller();
    break;
  case PS_UI_STANDARD_ABOUT:
    action = @selector(orderFrontStandardAboutPanel:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_HIDE:
    action = @selector(hide:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_HIDE_OTHERS:
    action = @selector(hideOtherApplications:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_MINIMIZE: action = @selector(performMiniaturize:); break;
  case PS_UI_STANDARD_ZOOM: action = @selector(performZoom:); break;
  case PS_UI_STANDARD_BRING_ALL_TO_FRONT:
    action = @selector(arrangeInFront:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_FULL_SCREEN: action = @selector(toggleFullScreen:); break;
  case PS_UI_STANDARD_HELP:
    action = @selector(showHelp:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_SHOW_TAB_BAR: action = @selector(toggleTabBar:); break;
  case PS_UI_STANDARD_MERGE_ALL_WINDOWS: action = @selector(mergeAllWindows:); break;
  case PS_UI_STANDARD_MOVE_TAB_TO_NEW_WINDOW: action = @selector(moveTabToNewWindow:); break;
  case PS_UI_STANDARD_NEXT_TAB: action = @selector(selectNextTab:); break;
  case PS_UI_STANDARD_PREVIOUS_TAB: action = @selector(selectPreviousTab:); break;
  default:
    return false;
  }
  NSString *key = nil;
  NSEventModifierFlags mask = 0;
  parseShortcut(info.shortcut, &key, &mask);
  addMenuItem(menu, toNSString(info.title), action, target, key, mask, itemTag);
  return true;
}

bool ps_ui_menu_bar_add_role(uint64_t menuHandle, int32_t role) {
  requireOwnerThread("ps_ui_menu_bar_add_role");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil || menu.supermenu != nil || role < PS_UI_MENU_ROLE_APP || role > PS_UI_MENU_ROLE_HELP) {
    return false;
  }
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:menu.title action:nil keyEquivalent:@""];
  item.submenu = menu;
  if (role == PS_UI_MENU_ROLE_APP) {
    if (NSApp.mainMenu.numberOfItems > 0) {
      [NSApp.mainMenu removeItemAtIndex:0]; // the default application menu
    }
    [NSApp.mainMenu insertItem:item atIndex:0];
  } else {
    [NSApp.mainMenu addItem:item];
    if (role == PS_UI_MENU_ROLE_WINDOW) {
      NSApp.windowsMenu = menu;
    } else {
      NSApp.helpMenu = menu;
    }
  }
  return true;
}

bool ps_ui_menu_bar_add(uint64_t menuHandle) {
  requireOwnerThread("ps_ui_menu_bar_add");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil || menu.supermenu != nil) {
    return false;
  }
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:menu.title action:nil keyEquivalent:@""];
  item.submenu = menu;
  [NSApp.mainMenu addItem:item];
  return true;
}

const char *ps_ui_open_panel(const char *title) {
  requireOwnerThread("ps_ui_open_panel");
  State &s = state();
  s.returnedText.clear();
  s.panelChosen = false;
  if (!usable()) {
    return s.returnedText.c_str();
  }
  if (const char *answer = std::getenv("PRIMESTRUCT_UI_OPEN_PANEL"); answer != nullptr && *answer != '\0') {
    // Snapshot runs have nobody to click: the Open panel answers with this path.
    s.returnedText = answer;
    s.panelChosen = true;
    return s.returnedText.c_str();
  }
  @autoreleasepool {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.title = toNSString(title);
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
      s.returnedText = panel.URL.path.UTF8String;
      s.panelChosen = !s.returnedText.empty();
    }
  }
  return s.returnedText.c_str();
}

const char *ps_ui_open_folder_panel(const char *title) {
  requireOwnerThread("ps_ui_open_folder_panel");
  State &s = state();
  s.returnedText.clear();
  s.panelChosen = false;
  if (!usable()) {
    return s.returnedText.c_str();
  }
  if (const char *answer = std::getenv("PRIMESTRUCT_UI_OPEN_FOLDER_PANEL");
      answer != nullptr && *answer != '\0') {
    // Snapshot runs have nobody to click: the panel answers with this path.
    s.returnedText = answer;
    s.panelChosen = true;
    return s.returnedText.c_str();
  }
  if (!s.snapshotPath.empty()) {
    return s.returnedText.c_str(); // a snapshot run shows no panel: it is cancelled
  }
  @autoreleasepool {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.title = toNSString(title);
    panel.canChooseDirectories = YES;
    panel.canChooseFiles = NO;
    panel.canCreateDirectories = YES;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
      s.returnedText = panel.URL.path.UTF8String;
      s.panelChosen = !s.returnedText.empty();
    }
  }
  return s.returnedText.c_str();
}

const char *ps_ui_save_panel(const char *title, const char *suggestedName) {
  requireOwnerThread("ps_ui_save_panel");
  State &s = state();
  s.returnedText.clear();
  s.panelChosen = false;
  if (!usable()) {
    return s.returnedText.c_str();
  }
  if (!s.snapshotPath.empty()) {
    // Snapshot runs have nobody to click and must not show a panel: answer with PRIMESTRUCT_UI_SAVE_PANEL, or cancel.
    if (const char *answer = std::getenv("PRIMESTRUCT_UI_SAVE_PANEL"); answer != nullptr && *answer != '\0') {
      s.returnedText = answer;
      s.panelChosen = true;
    }
    return s.returnedText.c_str();
  }
  @autoreleasepool {
    NSSavePanel *panel = [NSSavePanel savePanel];
    panel.title = toNSString(title);
    panel.nameFieldStringValue = toNSString(suggestedName);
    if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
      s.returnedText = panel.URL.path.UTF8String;
      s.panelChosen = !s.returnedText.empty();
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_panel_chosen(void) { requireOwnerThread("ps_ui_panel_chosen"); return state().panelChosen; }

int32_t ps_ui_alert(const char *message, const char *detail, const char *buttons) {
  requireOwnerThread("ps_ui_alert");
  if (!usable()) {
    return -1;
  }
  if (!state().snapshotPath.empty()) {
    // Snapshot runs show no dialog. The answer is button PRIMESTRUCT_UI_ALERT_BUTTON (default 1: "Don't Save" in
    // the editor's Save / Don't Save / Cancel prompt), kept inside the buttons that exist.
    int32_t count = 1;
    for (const char *c = buttons; c != nullptr && *c != '\0'; ++c) {
      count += *c == '\n' ? 1 : 0;
    }
    int32_t answer = 1;
    if (const char *text = std::getenv("PRIMESTRUCT_UI_ALERT_BUTTON"); text != nullptr && *text != '\0') {
      answer = std::atoi(text);
    }
    return std::max<int32_t>(0, std::min<int32_t>(answer, count - 1));
  }
  @autoreleasepool {
    NSAlert *alert = [[NSAlert alloc] init];
    alert.messageText = toNSString(message);
    alert.informativeText = toNSString(detail);
    NSArray<NSString *> *titles = [toNSString(buttons) componentsSeparatedByString:@"\n"];
    for (NSString *title in titles) {
      [alert addButtonWithTitle:title.length > 0 ? title : @"OK"];
    }
    const NSModalResponse response = [alert runModal];
    return static_cast<int32_t>(response - NSAlertFirstButtonReturn);
  }
}

// ---- editable text fields and search fields ---------------------------------------------------------------

extern "C++" {
namespace {
std::vector<std::string> splitUs(const char *text) {
  std::vector<std::string> parts;
  if (text == nullptr || *text == '\0') {
    return parts;
  }
  const std::string s(text);
  for (size_t from = 0;;) {
    const size_t sep = s.find('\x1F', from);
    if (sep == std::string::npos) {
      parts.push_back(s.substr(from));
      break;
    }
    parts.push_back(s.substr(from, sep - from));
    from = sep + 1;
  }
  return parts;
}

ControlInfo *textFieldControl(uint64_t field) {
  if (!usable()) {
    return nullptr;
  }
  ControlInfo *info = controlInfo(field);
  if (info == nullptr ||
      (info->kind != ControlInfo::Kind::TextField && info->kind != ControlInfo::Kind::SearchField)) {
    return nullptr;
  }
  return info;
}

PSTableModel *tableModel(uint64_t table) {
  ControlInfo *info = controlOfKind(table, ControlInfo::Kind::Table);
  return info != nullptr ? (PSTableModel *)info->model : nil;
}
} // namespace
}

uint64_t ps_ui_text_field_create(uint64_t parent, const char *placeholder, const char *initialText) {
  requireOwnerThread("ps_ui_text_field_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
  field.editable = YES;
  field.selectable = YES;
  field.bezeled = YES;
  field.drawsBackground = YES;
  field.bezelStyle = NSTextFieldRoundedBezel;
  field.placeholderString = toNSString(placeholder);
  field.stringValue = toNSString(initialText);
  if ([field.cell isKindOfClass:[NSTextFieldCell class]]) {
    ((NSTextFieldCell *)field.cell).sendsActionOnEndEditing = NO;
  }
  PSTextFieldDelegate *delegate = [[PSTextFieldDelegate alloc] init];
  field.delegate = delegate;
  field.target = delegate;
  field.action = @selector(textFieldSubmitted:);
  const uint64_t handle = createControl(ControlInfo::Kind::TextField, field);
  delegate.handle = handle;
  state().controls[handle].model = delegate;
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_search_field_create(uint64_t parent, const char *placeholder, const char *initialText) {
  requireOwnerThread("ps_ui_search_field_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSSearchField *field = [[NSSearchField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
  field.placeholderString = toNSString(placeholder);
  field.stringValue = toNSString(initialText);
  if ([field.cell isKindOfClass:[NSTextFieldCell class]]) {
    ((NSTextFieldCell *)field.cell).sendsActionOnEndEditing = NO;
  }
  field.sendsSearchStringImmediately = NO;
  field.sendsWholeSearchString = YES;
  PSTextFieldDelegate *delegate = [[PSTextFieldDelegate alloc] init];
  field.delegate = delegate;
  field.target = delegate;
  field.action = @selector(textFieldSubmitted:);
  const uint64_t handle = createControl(ControlInfo::Kind::SearchField, field);
  delegate.handle = handle;
  state().controls[handle].model = delegate;
  attachWidgetToParent(handle, parent);
  return handle;
}

const char *ps_ui_text_field_get_text(uint64_t field) {
  requireOwnerThread("ps_ui_text_field_get_text");
  State &s = state();
  ControlInfo *info = textFieldControl(field);
  if (info == nullptr) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  const char *utf8 = ((NSTextField *)info->view).stringValue.UTF8String;
  s.returnedText = utf8 != nullptr ? utf8 : "";
  return s.returnedText.c_str();
}

bool ps_ui_text_field_set_text(uint64_t field, const char *text) {
  requireOwnerThread("ps_ui_text_field_set_text");
  ControlInfo *info = textFieldControl(field);
  if (info == nullptr || text == nullptr) {
    return false;
  }
  PSTextFieldDelegate *delegate = (PSTextFieldDelegate *)info->model;
  delegate.quiet = YES;
  ((NSTextField *)info->view).stringValue = toNSString(text);
  delegate.quiet = NO;
  return true;
}

// ---- multi-column tables ----------------------------------------------------------------------------------

uint64_t ps_ui_table_create(uint64_t parent, const char *columnsUs) {
  requireOwnerThread("ps_ui_table_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  const std::vector<std::string> headers = splitUs(columnsUs);
  if (headers.empty()) {
    return 0;
  }
  PSTableModel *model = [[PSTableModel alloc] init];
  model.rowIds = [NSMutableArray array];
  model.rows = [NSMutableArray array];
  model.contextMenuItems = [NSMutableArray array];
  model.columnCount = headers.size();
  model.clickedRow = -1;

  NSTableView *table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  for (size_t i = 0; i < headers.size(); ++i) {
    NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:[NSString stringWithFormat:@"%zu", i]];
    column.title = toNSString(headers[i].c_str());
    column.editable = NO;
    column.resizingMask = NSTableColumnAutoresizingMask | NSTableColumnUserResizingMask;
    [table addTableColumn:column];
  }
  table.allowsMultipleSelection = NO;
  table.allowsEmptySelection = YES;
  table.usesAlternatingRowBackgroundColors = YES;
  table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  table.dataSource = model;
  table.delegate = model;
  table.target = model;
  table.doubleAction = @selector(rowDoubleClicked:);

  NSMenu *contextMenu = [[NSMenu alloc] initWithTitle:@""];
  contextMenu.delegate = model;
  table.menu = contextMenu;
  model.table = table;

  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.documentView = table;
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = YES;
  scroll.borderType = NSBezelBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.widthAnchor constraintGreaterThanOrEqualToConstant:360].active = YES;
  [scroll.heightAnchor constraintGreaterThanOrEqualToConstant:200].active = YES;

  const uint64_t handle = createControl(ControlInfo::Kind::Table, scroll);
  model.handle = handle;
  state().controls[handle].model = model;
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_table_clear(uint64_t table) {
  requireOwnerThread("ps_ui_table_clear");
  PSTableModel *model = tableModel(table);
  if (model == nil) {
    return false;
  }
  model.quiet = YES;
  [model.rowIds removeAllObjects];
  [model.rows removeAllObjects];
  [model.table deselectAll:nil];
  [model.table reloadData];
  model.quiet = NO;
  return true;
}

bool ps_ui_table_add_row(uint64_t table, const char *rowId, const char *cellsUs) {
  requireOwnerThread("ps_ui_table_add_row");
  PSTableModel *model = tableModel(table);
  if (model == nil || rowId == nullptr || cellsUs == nullptr) {
    return false;
  }
  const std::vector<std::string> parsed = splitUs(cellsUs);
  NSMutableArray<NSString *> *cells = [NSMutableArray arrayWithCapacity:model.columnCount];
  for (size_t i = 0; i < model.columnCount; ++i) {
    if (i < parsed.size()) {
      [cells addObject:toNSString(parsed[i].c_str())];
    } else {
      [cells addObject:@""];
    }
  }
  model.quiet = YES;
  [model.rowIds addObject:toNSString(rowId)];
  [model.rows addObject:cells];
  [model.table reloadData];
  model.quiet = NO;
  return true;
}

const char *ps_ui_table_selected_row(uint64_t table) {
  requireOwnerThread("ps_ui_table_selected_row");
  State &s = state();
  s.returnedText.clear();
  PSTableModel *model = tableModel(table);
  if (model == nil) {
    return s.returnedText.c_str();
  }
  const NSInteger row = model.table.selectedRow;
  if (row >= 0 && static_cast<NSUInteger>(row) < model.rowIds.count) {
    const char *utf8 = model.rowIds[static_cast<NSUInteger>(row)].UTF8String;
    if (utf8 != nullptr) {
      s.returnedText = utf8;
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_table_set_selected_row(uint64_t table, const char *rowId) {
  requireOwnerThread("ps_ui_table_set_selected_row");
  PSTableModel *model = tableModel(table);
  if (model == nil || rowId == nullptr) {
    return false;
  }
  if (*rowId == '\0') {
    model.quiet = YES;
    [model.table deselectAll:nil];
    model.quiet = NO;
    return true;
  }
  NSString *target = toNSString(rowId);
  const NSUInteger index = [model.rowIds indexOfObject:target];
  if (index == NSNotFound) {
    return false;
  }
  model.quiet = YES;
  [model.table selectRowIndexes:[NSIndexSet indexSetWithIndex:index] byExtendingSelection:NO];
  model.quiet = NO;
  return true;
}

bool ps_ui_table_set_context_menu(uint64_t table, const char *itemsUs) {
  requireOwnerThread("ps_ui_table_set_context_menu");
  PSTableModel *model = tableModel(table);
  if (model == nil || itemsUs == nullptr) {
    return false;
  }
  [model.contextMenuItems removeAllObjects];
  const std::vector<std::string> entries = splitUs(itemsUs);
  for (const std::string &entry : entries) {
    const size_t tab = entry.find('\t');
    if (tab == std::string::npos || tab == 0 || tab + 1 >= entry.size()) {
      continue;
    }
    NSString *itemId = toNSString(entry.substr(0, tab).c_str());
    NSString *label = toNSString(entry.substr(tab + 1).c_str());
    [model.contextMenuItems addObject:@[ itemId, label ]];
  }
  return true;
}

// ---- progress indicators ----------------------------------------------------------------------------------

uint64_t ps_ui_progress_create(uint64_t parent, bool indeterminate) {
  requireOwnerThread("ps_ui_progress_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSProgressIndicator *bar = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(0, 0, 240, 20)];
  bar.style = NSProgressIndicatorStyleBar;
  bar.minValue = 0.0;
  bar.maxValue = 100.0;
  bar.doubleValue = 0.0;
  bar.indeterminate = indeterminate ? YES : NO;
  const uint64_t handle = createControl(ControlInfo::Kind::Progress, bar);
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_progress_set_value(uint64_t progress, double percent) {
  requireOwnerThread("ps_ui_progress_set_value");
  ControlInfo *info = controlOfKind(progress, ControlInfo::Kind::Progress);
  if (info == nullptr || !std::isfinite(percent)) {
    return false;
  }
  ((NSProgressIndicator *)info->view).doubleValue = std::clamp(percent, 0.0, 100.0);
  return true;
}

bool ps_ui_progress_set_indeterminate(uint64_t progress, bool indeterminate) {
  requireOwnerThread("ps_ui_progress_set_indeterminate");
  ControlInfo *info = controlOfKind(progress, ControlInfo::Kind::Progress);
  if (info == nullptr) {
    return false;
  }
  ((NSProgressIndicator *)info->view).indeterminate = indeterminate ? YES : NO;
  return true;
}

bool ps_ui_progress_start(uint64_t progress) {
  requireOwnerThread("ps_ui_progress_start");
  ControlInfo *info = controlOfKind(progress, ControlInfo::Kind::Progress);
  if (info == nullptr) {
    return false;
  }
  [(NSProgressIndicator *)info->view startAnimation:nil];
  return true;
}

bool ps_ui_progress_stop(uint64_t progress) {
  requireOwnerThread("ps_ui_progress_stop");
  ControlInfo *info = controlOfKind(progress, ControlInfo::Kind::Progress);
  if (info == nullptr) {
    return false;
  }
  [(NSProgressIndicator *)info->view stopAnimation:nil];
  return true;
}

// ---- fluid Auto Layout containers -------------------------------------------------------------------------

uint64_t ps_ui_pane_split_create(uint64_t parent, bool vertical) {
  requireOwnerThread("ps_ui_pane_split_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSSplitView *split = [[NSSplitView alloc] initWithFrame:NSZeroRect];
  split.vertical = vertical ? YES : NO;
  split.dividerStyle = NSSplitViewDividerStyleThin;
  split.translatesAutoresizingMaskIntoConstraints = NO;
  const uint64_t handle = createControl(ControlInfo::Kind::PaneSplit, split);
  state().controls[handle].vertical = vertical;
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_pane_split_add_pane(uint64_t split,
                                   int32_t minSize,
                                   int32_t idealSize,
                                   int32_t holdingPriority,
                                   bool vibrantSidebar) {
  requireOwnerThread("ps_ui_pane_split_add_pane");
  ControlInfo *splitInfo = controlOfKind(split, ControlInfo::Kind::PaneSplit);
  if (splitInfo == nullptr || minSize < 0 || idealSize < 0) {
    return 0;
  }
  NSSplitView *splitView = (NSSplitView *)splitInfo->view;
  NSView *pane = nil;
  if (vibrantSidebar) {
    NSVisualEffectView *fx = [[NSVisualEffectView alloc] initWithFrame:NSZeroRect];
    fx.material = NSVisualEffectMaterialSidebar;
    fx.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    fx.state = NSVisualEffectStateFollowsWindowActiveState;
    pane = fx;
  } else {
    pane = [[NSView alloc] initWithFrame:NSZeroRect];
  }
  pane.translatesAutoresizingMaskIntoConstraints = NO;
  const NSInteger index = static_cast<NSInteger>(splitView.arrangedSubviews.count);
  [splitView addArrangedSubview:pane];
  const NSLayoutPriority clampedHold =
      static_cast<NSLayoutPriority>(std::clamp<int32_t>(holdingPriority, 1, 1000));
  [splitView setHoldingPriority:clampedHold forSubviewAtIndex:index];

  if (splitInfo->vertical) {
    if (minSize > 0) {
      [pane.widthAnchor constraintGreaterThanOrEqualToConstant:minSize].active = YES;
    }
    if (idealSize > 0) {
      NSLayoutConstraint *ideal = [pane.widthAnchor constraintEqualToConstant:idealSize];
      ideal.priority = (holdingPriority > 250) ? 245.0f : 220.0f;
      ideal.active = YES;
    }
  } else {
    if (minSize > 0) {
      [pane.heightAnchor constraintGreaterThanOrEqualToConstant:minSize].active = YES;
    }
    if (idealSize > 0) {
      NSLayoutConstraint *ideal = [pane.heightAnchor constraintEqualToConstant:idealSize];
      ideal.priority = (holdingPriority > 250) ? 245.0f : 220.0f;
      ideal.active = YES;
    }
  }

  const uint64_t handle = createControl(ControlInfo::Kind::Pane, pane);
  state().controls[handle].parent = split;
  return handle;
}

uint64_t ps_ui_vstack_create(uint64_t parent, int32_t spacing, int32_t padding) {
  requireOwnerThread("ps_ui_vstack_create");
  if (!usable() || !validWidgetParent(parent) || spacing < 0 || padding < 0) {
    return 0;
  }
  NSStackView *stack = [[NSStackView alloc] initWithFrame:NSZeroRect];
  stack.orientation = NSUserInterfaceLayoutOrientationVertical;
  stack.alignment = NSLayoutAttributeLeading;
  stack.spacing = spacing;
  stack.edgeInsets = NSEdgeInsetsMake(padding, padding, padding, padding);
  stack.detachesHiddenViews = YES;
  stack.translatesAutoresizingMaskIntoConstraints = NO;
  [stack setHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
  [stack setHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationVertical];
  const uint64_t handle = createControl(ControlInfo::Kind::VStack, stack);
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_hstack_create(uint64_t parent, int32_t spacing, int32_t padding) {
  requireOwnerThread("ps_ui_hstack_create");
  if (!usable() || !validWidgetParent(parent) || spacing < 0 || padding < 0) {
    return 0;
  }
  NSStackView *stack = [[NSStackView alloc] initWithFrame:NSZeroRect];
  stack.orientation = NSUserInterfaceLayoutOrientationHorizontal;
  stack.alignment = NSLayoutAttributeCenterY;
  stack.spacing = spacing;
  stack.edgeInsets = NSEdgeInsetsMake(padding, padding, padding, padding);
  stack.detachesHiddenViews = YES;
  stack.translatesAutoresizingMaskIntoConstraints = NO;
  [stack setHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
  [stack setHuggingPriority:NSLayoutPriorityDefaultHigh forOrientation:NSLayoutConstraintOrientationVertical];
  const uint64_t handle = createControl(ControlInfo::Kind::HStack, stack);
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_spacer_create(uint64_t parent) {
  requireOwnerThread("ps_ui_spacer_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSView *spacer = [[NSView alloc] initWithFrame:NSZeroRect];
  spacer.translatesAutoresizingMaskIntoConstraints = NO;
  [spacer setContentHuggingPriority:NSLayoutPriorityDefaultLow - 10
                     forOrientation:NSLayoutConstraintOrientationHorizontal];
  [spacer setContentHuggingPriority:NSLayoutPriorityDefaultLow - 10
                     forOrientation:NSLayoutConstraintOrientationVertical];
  [spacer setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 10
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
  [spacer setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 10
                                   forOrientation:NSLayoutConstraintOrientationVertical];
  const uint64_t handle = createControl(ControlInfo::Kind::Spacer, spacer);
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_divider_create(uint64_t parent, bool vertical) {
  requireOwnerThread("ps_ui_divider_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSBox *box = [[NSBox alloc] initWithFrame:NSZeroRect];
  box.boxType = NSBoxSeparator;
  box.translatesAutoresizingMaskIntoConstraints = NO;
  if (vertical) {
    [box.widthAnchor constraintEqualToConstant:1.0].active = YES;
  } else {
    [box.heightAnchor constraintEqualToConstant:1.0].active = YES;
  }
  const uint64_t handle = createControl(ControlInfo::Kind::Divider, box);
  state().controls[handle].vertical = vertical;
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_scroll_view_create(uint64_t parent) {
  requireOwnerThread("ps_ui_scroll_view_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = NO;
  scroll.autohidesScrollers = YES;
  scroll.drawsBackground = NO;
  scroll.borderType = NSNoBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;

  PSFlippedStackView *doc = [[PSFlippedStackView alloc] initWithFrame:NSZeroRect];
  doc.orientation = NSUserInterfaceLayoutOrientationVertical;
  doc.alignment = NSLayoutAttributeLeading;
  doc.spacing = 0;
  doc.detachesHiddenViews = YES;
  doc.translatesAutoresizingMaskIntoConstraints = NO;
  scroll.documentView = doc;

  [NSLayoutConstraint activateConstraints:@[
    [doc.topAnchor constraintEqualToAnchor:scroll.contentView.topAnchor],
    [doc.leadingAnchor constraintEqualToAnchor:scroll.contentView.leadingAnchor],
    [doc.trailingAnchor constraintEqualToAnchor:scroll.contentView.trailingAnchor],
  ]];

  const uint64_t handle = createControl(ControlInfo::Kind::ScrollView, scroll);
  state().controls[handle].model = doc;
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_container_add(uint64_t container, uint64_t childHandle) {
  requireOwnerThread("ps_ui_container_add");
  if (!usable() || container == 0 || childHandle == 0 || container == childHandle) {
    return false;
  }
  ControlInfo *parent = controlInfo(container);
  ControlInfo *child = controlInfo(childHandle);
  if (parent == nullptr || child == nullptr) {
    return false;
  }
  if (child->parent != 0 || child->ownerWindow != 0 || windowOfControl(childHandle) != 0) {
    return false;
  }
  if (parent->kind != ControlInfo::Kind::Form && !isLayoutContainer(parent)) {
    return false;
  }
  attachWidgetToParent(childHandle, container);
  return true;
}

// ---- rich native list -------------------------------------------------------------------------------------

extern "C++" {
namespace {
PSRichListModel *richListModel(uint64_t list) {
  ControlInfo *info = controlOfKind(list, ControlInfo::Kind::RichList);
  return info != nullptr ? (PSRichListModel *)info->model : nil;
}
} // namespace
}

uint64_t ps_ui_rich_list_create(uint64_t parent, int32_t style) {
  requireOwnerThread("ps_ui_rich_list_create");
  if (!usable() || !validWidgetParent(parent) || style < PS_UI_RICH_LIST_WORKSPACE_2LINE ||
      style > PS_UI_RICH_LIST_REPO_COMPACT) {
    return 0;
  }
  PSRichListModel *model = [[PSRichListModel alloc] init];
  model.items = [NSMutableArray array];
  model.contextMenuItems = [NSMutableArray array];
  model.style = style;
  model.clickedRow = -1;

  NSTableView *table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"main"];
  column.editable = NO;
  column.resizingMask = NSTableColumnAutoresizingMask;
  [table addTableColumn:column];
  table.headerView = nil;
  table.allowsMultipleSelection = NO;
  table.allowsEmptySelection = YES;
  table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  table.intercellSpacing = NSMakeSize(0, 0);
  if (style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    table.backgroundColor = NSColor.clearColor;
    table.selectionHighlightStyle = NSTableViewSelectionHighlightStyleRegular;
    if (@available(macOS 11.0, *)) {
      table.style = NSTableViewStylePlain;
    }
  } else {
    table.usesAlternatingRowBackgroundColors = NO;
    table.gridStyleMask = NSTableViewSolidHorizontalGridLineMask;
    table.gridColor = [NSColor.separatorColor colorWithAlphaComponent:0.5];
  }
  table.dataSource = model;
  table.delegate = model;
  table.target = model;
  table.doubleAction = @selector(rowDoubleClicked:);

  NSMenu *contextMenu = [[NSMenu alloc] initWithTitle:@""];
  contextMenu.delegate = model;
  table.menu = contextMenu;
  model.table = table;

  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.documentView = table;
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = NO;
  scroll.autohidesScrollers = YES;
  scroll.borderType = NSNoBorder;
  scroll.drawsBackground = (style != PS_UI_RICH_LIST_SIDEBAR_COMPACT);
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  if (style == PS_UI_RICH_LIST_REPO_COMPACT) {
    NSLayoutConstraint *heightConstraint = [scroll.heightAnchor constraintEqualToConstant:36.0];
    heightConstraint.priority = NSLayoutPriorityRequired;
    heightConstraint.active = YES;
    model.heightConstraint = heightConstraint;
  }

  const uint64_t handle = createControl(ControlInfo::Kind::RichList, scroll);
  model.handle = handle;
  state().controls[handle].model = model;
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_rich_list_clear(uint64_t list) {
  requireOwnerThread("ps_ui_rich_list_clear");
  PSRichListModel *model = richListModel(list);
  if (model == nil) {
    return false;
  }
  model.quiet = YES;
  [model.items removeAllObjects];
  [model.table deselectAll:nil];
  [model.table reloadData];
  [model updateCompactHeight];
  model.quiet = NO;
  return true;
}

bool ps_ui_rich_list_add_item(uint64_t list,
                              const char *itemId,
                              const char *title,
                              const char *subtitle,
                              const char *meta,
                              const char *badge,
                              const char *colorHex) {
  requireOwnerThread("ps_ui_rich_list_add_item");
  PSRichListModel *model = richListModel(list);
  if (model == nil || itemId == nullptr || title == nullptr) {
    return false;
  }
  PSRichListItemObj *item = [[PSRichListItemObj alloc] init];
  item.itemId = toNSString(itemId);
  item.title = toNSString(title);
  item.subtitle = toNSString(subtitle);
  item.meta = toNSString(meta);
  item.badge = toNSString(badge);
  item.colorHex = toNSString(colorHex);
  model.quiet = YES;
  [model.items addObject:item];
  [model.table reloadData];
  [model updateCompactHeight];
  model.quiet = NO;
  return true;
}

const char *ps_ui_rich_list_selected_id(uint64_t list) {
  requireOwnerThread("ps_ui_rich_list_selected_id");
  State &s = state();
  s.returnedText.clear();
  PSRichListModel *model = richListModel(list);
  if (model == nil) {
    return s.returnedText.c_str();
  }
  const NSInteger row = model.table.selectedRow;
  if (row >= 0 && static_cast<NSUInteger>(row) < model.items.count) {
    const char *utf8 = model.items[static_cast<NSUInteger>(row)].itemId.UTF8String;
    if (utf8 != nullptr) {
      s.returnedText = utf8;
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_rich_list_set_selected_id(uint64_t list, const char *itemId) {
  requireOwnerThread("ps_ui_rich_list_set_selected_id");
  PSRichListModel *model = richListModel(list);
  if (model == nil || itemId == nullptr) {
    return false;
  }
  if (*itemId == '\0') {
    model.quiet = YES;
    [model.table deselectAll:nil];
    model.quiet = NO;
    return true;
  }
  NSString *target = toNSString(itemId);
  NSUInteger found = NSNotFound;
  for (NSUInteger i = 0; i < model.items.count; ++i) {
    if ([model.items[i].itemId isEqualToString:target]) {
      found = i;
      break;
    }
  }
  if (found == NSNotFound) {
    return false;
  }
  model.quiet = YES;
  [model.table selectRowIndexes:[NSIndexSet indexSetWithIndex:found] byExtendingSelection:NO];
  [model.table scrollRowToVisible:static_cast<NSInteger>(found)];
  model.quiet = NO;
  return true;
}

bool ps_ui_rich_list_set_context_menu(uint64_t list, const char *itemsUs) {
  requireOwnerThread("ps_ui_rich_list_set_context_menu");
  PSRichListModel *model = richListModel(list);
  if (model == nil || itemsUs == nullptr) {
    return false;
  }
  [model.contextMenuItems removeAllObjects];
  for (const std::string &entry : splitUs(itemsUs)) {
    const size_t tab = entry.find('\t');
    if (tab == std::string::npos || tab == 0 || tab + 1 >= entry.size()) {
      continue;
    }
    NSString *itemId = toNSString(entry.substr(0, tab).c_str());
    NSString *label = toNSString(entry.substr(tab + 1).c_str());
    [model.contextMenuItems addObject:@[ itemId, label ]];
  }
  return true;
}

// ---- segmented storage bar --------------------------------------------------------------------------------

uint64_t ps_ui_segmented_bar_create(uint64_t parent, int32_t height) {
  requireOwnerThread("ps_ui_segmented_bar_create");
  if (!usable() || !validWidgetParent(parent) || height <= 0) {
    return 0;
  }
  PSSegmentedBarView *bar = [[PSSegmentedBarView alloc] initWithFrame:NSZeroRect];
  bar.segments = [NSMutableArray array];
  bar.translatesAutoresizingMaskIntoConstraints = NO;
  [bar.heightAnchor constraintEqualToConstant:height].active = YES;
  const uint64_t handle = createControl(ControlInfo::Kind::SegmentedBar, bar);
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_segmented_bar_set_segments(uint64_t bar, const char *segmentsUs) {
  requireOwnerThread("ps_ui_segmented_bar_set_segments");
  ControlInfo *info = controlOfKind(bar, ControlInfo::Kind::SegmentedBar);
  if (info == nullptr || segmentsUs == nullptr) {
    return false;
  }
  PSSegmentedBarView *view = (PSSegmentedBarView *)info->view;
  [view.segments removeAllObjects];
  NSMutableArray<NSString *> *tips = [NSMutableArray array];
  for (const std::string &entry : splitUs(segmentsUs)) {
    const size_t t1 = entry.find('\t');
    if (t1 == std::string::npos) {
      continue;
    }
    const size_t t2 = entry.find('\t', t1 + 1);
    const double weight = std::strtod(entry.substr(0, t1).c_str(), nullptr);
    if (!std::isfinite(weight) || weight <= 0.0) {
      continue;
    }
    const std::string colorStr =
        (t2 == std::string::npos) ? entry.substr(t1 + 1) : entry.substr(t1 + 1, t2 - t1 - 1);
    const std::string tipStr = (t2 == std::string::npos) ? std::string() : entry.substr(t2 + 1);
    NSColor *parsed = nil;
    parseHexColor(colorStr.c_str(), &parsed);
    PSSegmentEntry *seg = [[PSSegmentEntry alloc] init];
    seg.weight = weight;
    seg.color = parsed ?: NSColor.controlAccentColor;
    seg.tooltip = toNSString(tipStr.c_str());
    [view.segments addObject:seg];
    if (seg.tooltip.length > 0) {
      [tips addObject:seg.tooltip];
    }
  }
  view.toolTip = tips.count > 0 ? [tips componentsJoinedByString:@"  •  "] : nil;
  [view setNeedsDisplay:YES];
  return true;
}

// ---- control styling, visibility & text areas -------------------------------------------------------------

bool ps_ui_label_set_style(uint64_t label, int32_t style) {
  requireOwnerThread("ps_ui_label_set_style");
  ControlInfo *info = controlOfKind(label, ControlInfo::Kind::Label);
  if (info == nullptr || style < PS_UI_LABEL_BODY || style > PS_UI_LABEL_BADGE_PILL) {
    return false;
  }
  NSTextField *field = (NSTextField *)info->view;
  info->labelStyle = style;
  field.alignment = NSTextAlignmentNatural;
  field.drawsBackground = NO;
  field.wantsLayer = NO;
  switch (style) {
  case PS_UI_LABEL_BODY:
    field.font = [NSFont systemFontOfSize:13 weight:NSFontWeightRegular];
    field.textColor = NSColor.labelColor;
    break;
  case PS_UI_LABEL_TITLE:
    field.font = [NSFont systemFontOfSize:18 weight:NSFontWeightBold];
    field.textColor = NSColor.labelColor;
    field.lineBreakMode = NSLineBreakByTruncatingTail;
    field.usesSingleLineMode = YES;
    field.maximumNumberOfLines = 1;
    [field setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                    forOrientation:NSLayoutConstraintOrientationVertical];
    [field setContentHuggingPriority:NSLayoutPriorityRequired
                      forOrientation:NSLayoutConstraintOrientationVertical];
    [field sizeToFit];
    break;
  case PS_UI_LABEL_SECTION_HEADER:
    field.font = [NSFont systemFontOfSize:11 weight:NSFontWeightSemibold];
    field.textColor = NSColor.secondaryLabelColor;
    field.stringValue = [field.stringValue uppercaseString];
    break;
  case PS_UI_LABEL_MUTED_CAPTION:
    field.font = [NSFont systemFontOfSize:11 weight:NSFontWeightRegular];
    field.textColor = NSColor.secondaryLabelColor;
    break;
  case PS_UI_LABEL_MONO_SMALL:
    field.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    field.textColor = NSColor.secondaryLabelColor;
    break;
  case PS_UI_LABEL_BADGE_PILL:
    field.font = [NSFont systemFontOfSize:11 weight:NSFontWeightSemibold];
    field.textColor = NSColor.labelColor;
    field.alignment = NSTextAlignmentCenter;
    field.wantsLayer = YES;
    field.layer.cornerRadius = 6.0;
    field.layer.backgroundColor = [NSColor.controlAccentColor colorWithAlphaComponent:0.16].CGColor;
    break;
  default:
    return false;
  }
  [field invalidateIntrinsicContentSize];
  return true;
}

bool ps_ui_label_set_color(uint64_t label, const char *colorHex) {
  requireOwnerThread("ps_ui_label_set_color");
  ControlInfo *info = controlOfKind(label, ControlInfo::Kind::Label);
  NSColor *parsed = nil;
  if (info == nullptr || !parseHexColor(colorHex, &parsed)) {
    return false;
  }
  NSTextField *field = (NSTextField *)info->view;
  field.textColor = parsed != nil ? parsed : NSColor.labelColor;
  return true;
}

bool ps_ui_button_set_style(uint64_t button, int32_t style) {
  requireOwnerThread("ps_ui_button_set_style");
  ControlInfo *info = controlOfKind(button, ControlInfo::Kind::Button);
  if (info == nullptr || style < PS_UI_BUTTON_STANDARD || style > PS_UI_BUTTON_SUBTLE_BORDERLESS) {
    return false;
  }
  NSButton *btn = (NSButton *)info->view;
  switch (style) {
  case PS_UI_BUTTON_STANDARD:
    btn.bordered = YES;
    btn.bezelStyle = NSBezelStyleRounded;
    btn.bezelColor = nil;
    btn.keyEquivalent = @"";
    break;
  case PS_UI_BUTTON_PRIMARY_ACCENT:
    btn.bordered = YES;
    btn.bezelStyle = NSBezelStyleRounded;
    btn.bezelColor = NSColor.controlAccentColor;
    btn.keyEquivalent = @"\r";
    break;
  case PS_UI_BUTTON_DESTRUCTIVE:
    btn.bordered = YES;
    btn.bezelStyle = NSBezelStyleRounded;
    btn.bezelColor = NSColor.systemRedColor;
    btn.keyEquivalent = @"";
    break;
  case PS_UI_BUTTON_SUBTLE_BORDERLESS:
    btn.bordered = NO;
    btn.bezelColor = nil;
    btn.keyEquivalent = @"";
    break;
  default:
    return false;
  }
  return true;
}

bool ps_ui_widget_set_tooltip(uint64_t widget, const char *tooltip) {
  requireOwnerThread("ps_ui_widget_set_tooltip");
  ControlInfo *info = usable() ? controlInfo(widget) : nullptr;
  if (info == nullptr || tooltip == nullptr) {
    return false;
  }
  NSString *tip = toNSString(tooltip);
  info->view.toolTip = tip.length > 0 ? tip : nil;
  return true;
}

bool ps_ui_widget_set_visible(uint64_t widget, bool visible) {
  requireOwnerThread("ps_ui_widget_set_visible");
  ControlInfo *info = usable() ? controlInfo(widget) : nullptr;
  if (info == nullptr) {
    return false;
  }
  info->view.hidden = visible ? NO : YES;
  return true;
}

bool ps_ui_widget_set_enabled(uint64_t widget, bool enabled) {
  requireOwnerThread("ps_ui_widget_set_enabled");
  ControlInfo *info = usable() ? controlInfo(widget) : nullptr;
  if (info == nullptr) {
    return false;
  }
  if ([info->view isKindOfClass:[NSControl class]]) {
    ((NSControl *)info->view).enabled = enabled ? YES : NO;
  } else if (info->kind == ControlInfo::Kind::TextArea && info->model != nil) {
    PSTextAreaDelegate *delegate = (PSTextAreaDelegate *)info->model;
    delegate.textView.editable = enabled ? YES : NO;
  }
  return true;
}

uint64_t ps_ui_text_area_create(uint64_t parent, const char *placeholder, const char *initialText, int32_t height) {
  requireOwnerThread("ps_ui_text_area_create");
  if (!usable() || !validWidgetParent(parent) || height <= 0) {
    return 0;
  }
  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 260, height)];
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = NO;
  scroll.autohidesScrollers = YES;
  scroll.borderType = NSBezelBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.heightAnchor constraintEqualToConstant:height].active = YES;

  NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 260, height)];
  tv.editable = YES;
  tv.selectable = YES;
  tv.richText = NO;
  tv.automaticQuoteSubstitutionEnabled = NO;
  tv.automaticDashSubstitutionEnabled = NO;
  tv.font = [NSFont systemFontOfSize:13 weight:NSFontWeightRegular];
  tv.textColor = NSColor.labelColor;
  tv.minSize = NSMakeSize(0, height);
  tv.maxSize = NSMakeSize(FLT_MAX, FLT_MAX);
  tv.verticallyResizable = YES;
  tv.horizontallyResizable = NO;
  tv.autoresizingMask = NSViewWidthSizable;
  tv.textContainer.widthTracksTextView = YES;
  tv.textContainer.containerSize = NSMakeSize(260, FLT_MAX);
  tv.string = toNSString(initialText);
  if (placeholder != nullptr && *placeholder != '\0') {
    scroll.toolTip = toNSString(placeholder);
  }
  scroll.documentView = tv;

  PSTextAreaDelegate *delegate = [[PSTextAreaDelegate alloc] init];
  delegate.textView = tv;
  tv.delegate = delegate;

  const uint64_t handle = createControl(ControlInfo::Kind::TextArea, scroll);
  delegate.handle = handle;
  state().controls[handle].model = delegate;
  attachWidgetToParent(handle, parent);
  return handle;
}

const char *ps_ui_text_area_get_text(uint64_t area) {
  requireOwnerThread("ps_ui_text_area_get_text");
  State &s = state();
  ControlInfo *info = controlOfKind(area, ControlInfo::Kind::TextArea);
  if (info == nullptr || info->model == nil) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  PSTextAreaDelegate *delegate = (PSTextAreaDelegate *)info->model;
  const char *utf8 = delegate.textView.string.UTF8String;
  s.returnedText = utf8 != nullptr ? utf8 : "";
  return s.returnedText.c_str();
}

bool ps_ui_text_area_set_text(uint64_t area, const char *text) {
  requireOwnerThread("ps_ui_text_area_set_text");
  ControlInfo *info = controlOfKind(area, ControlInfo::Kind::TextArea);
  if (info == nullptr || info->model == nil || text == nullptr) {
    return false;
  }
  PSTextAreaDelegate *delegate = (PSTextAreaDelegate *)info->model;
  delegate.quiet = YES;
  delegate.textView.string = toNSString(text);
  delegate.quiet = NO;
  return true;
}

} // extern "C"
