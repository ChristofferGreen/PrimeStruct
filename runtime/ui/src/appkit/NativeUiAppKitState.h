#pragma once

// Internal state and cross-unit helpers shared across the macOS (AppKit)
// native UI backend translation units under runtime/ui/src/appkit/.

#import <AppKit/AppKit.h>
#import <os/log.h>

#include "NativeUiAppKitFolderWatch.h"
#include "primec/ui/FileStamp.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/ProcessHost.h"
#include "primec/ui/ScriptRunner.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Unified-log trace of document and styling calls, off unless PRIMESTRUCT_UI_TRACE is set.
#define PS_TRACE(...)                                                                              \
  do {                                                                                             \
    static const bool traceOn = std::getenv("PRIMESTRUCT_UI_TRACE") != nullptr;                    \
    if (traceOn) {                                                                                 \
      static os_log_t traceLog = os_log_create("com.primestruct.ui", "trace");                     \
      os_log(traceLog, "%{public}s", [[NSString stringWithFormat:__VA_ARGS__] UTF8String]);        \
    }                                                                                              \
  } while (0)

@interface PSController : NSObject <NSApplicationDelegate, NSWindowDelegate, NSTextViewDelegate>
- (void)menuCommand:(id)sender;
- (void)controlChanged:(id)sender;
- (void)toolbarSegments:(id)sender;
- (void)quitRequested:(id)sender;
@end

namespace primec::ui::appkit::detail {

struct PendingEvent {
  std::string text; // the path of an open-file request
  int32_t kind = PS_UI_EVENT_NONE;
  uint64_t window = 0;
  uint64_t widget = 0;
  int32_t command = 0;
  int32_t folderChange = 0; // the PS_UI_FOLDER_* kind of a PS_UI_EVENT_FOLDER_CHANGED
  int32_t processStream = 0;
  int32_t processStatus = 0;
  bool processTimedOut = false;
  int32_t button = PS_UI_BUTTON_NONE;
  int32_t x = 0;
  int32_t y = 0;
  int32_t modifiers = 0;
  int32_t clickCount = 0;
  int32_t key = 0;
  bool repeat = false;
  int32_t progressPercent = 0;
  bool progressDone = false;
  bool progressOk = false;
  double scrollX = 0; // the distance of a PS_UI_EVENT_SCROLL
  double scrollY = 0;
};

struct WatchInfo {
  int32_t mask = 0;
  NSTrackingArea *area = nil;
  id owner = nil;
};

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
    TextArea,
    DatePicker,
    Slot,
    TabBar,
    Terminal
  } kind = Kind::Label;
  NSView *view = nil;
  id model = nil;
  NSLayoutConstraint *minConstraint = nil;
  NSLayoutConstraint *idealConstraint = nil;
  uint64_t parent = 0;
  uint64_t ownerWindow = 0;
  uint64_t slotChild = 0;
  int32_t minSize = 0;
  int32_t idealSize = 0;
  bool vertical = false;
  int32_t labelStyle = 0;
};

struct ToolbarItemDesc {
  enum class Kind { Button, Segments, Menu, Separator } kind = Kind::Button;
  std::string title;
  std::string symbol;
  int32_t id = 0;
  std::vector<std::string> segments;
  uint64_t menu = 0;
};

struct ToolbarDesc {
  std::vector<ToolbarItemDesc> items;
};

struct LineSpot {
  NSUInteger line = 0;
  NSUInteger start = 0;
  NSUInteger length = 0;
  bool found = true;
};

struct State {
  std::atomic<bool> initialized{false};
  std::atomic<bool> quitting{false};
  std::thread::id owner;
  std::atomic<uint64_t> nextHandle{1};
  std::unordered_map<uint64_t, NSWindow *> windows;
  std::unordered_map<uint64_t, uint64_t> activeSheets;
  std::unordered_map<uint64_t, uint64_t> windowContent;
  std::unordered_map<uint64_t, std::string> windowPaths;
  std::unordered_map<uint64_t, std::string> windowTitles;
  std::unordered_map<uint64_t, bool> previews;
  std::unordered_map<uint64_t, NSSplitView *> previewSplits;
  std::unordered_map<uint64_t, NSView *> previewWebs;
  std::unordered_map<uint64_t, bool> previewLoading;
  std::unordered_map<uint64_t, bool> previewShellLoaded;
  std::unordered_map<uint64_t, bool> previewLoadInFlight;
  std::unordered_map<uint64_t, bool> previewRerender;
  std::unordered_map<uint64_t, std::vector<std::string>> previewBlocks;
  std::unordered_map<uint64_t, int> previewNavigations;
  std::unordered_map<uint64_t, id> previewNavigation;
  std::unordered_map<uint64_t, double> previewKeepY;
  std::unordered_map<uint64_t, int> previewScriptsPending;
  std::unordered_map<uint64_t, double> previewFraction;
  std::unordered_map<uint64_t, bool> previewSyncing;
  std::unordered_map<uint64_t, id> previewObservers;
  id previewEventMonitor = nil;
  int32_t previewScrollMode = PS_UI_SCROLL_BLOCKS;
  std::unordered_map<uint64_t, bool> previewRefreshPending;
  std::unordered_map<uint64_t, int32_t> previewModes;
  std::unordered_map<uint64_t, NSView *> previewPlaceholders;
  std::unordered_map<uint64_t, uint64_t> pendingToolbars;
  struct ScriptSession {
    PsScriptRun *run = nullptr;
    int32_t endCommand = 0;
    uint64_t token = 0;
    void *context = nullptr;
  };
  std::unordered_map<uint64_t, ScriptSession> scripts;
  uint64_t nextScriptToken = 1;
  std::unordered_map<uint64_t, NSSplitView *> outputSplits;
  std::unordered_map<uint64_t, NSView *> outputMains;
  std::unordered_map<uint64_t, NSTextView *> outputViews;
  std::unordered_map<uint64_t, ToolbarDesc> toolbarDescs;
  std::unordered_map<uint64_t, NSToolbar *> windowToolbars;
  std::unordered_map<uint64_t, int32_t> toolbarSelected;
  std::unordered_set<uint64_t> markdownEditingViews;
  std::unordered_set<int32_t> disabledMenuItems;
  std::unordered_set<int32_t> previewMenuItems;
  std::unordered_map<uint64_t, ControlInfo> controls;
  std::unordered_map<uint64_t, double> fontPoints;
  std::unordered_map<uint64_t, NSTextView *> textViews;
  std::unordered_map<uint64_t, NSFont *> baseFonts;
  std::unordered_map<uint64_t, NSScrollView *> scrollViews;
  std::unordered_map<uint64_t, NSUndoManager *> undoManagers;
  std::unordered_map<uint64_t, uint64_t> textViewParents;
  std::unordered_map<uint64_t, uint64_t> treeParents;
  std::unordered_map<uint64_t, NSScrollView *> embeddedTreeScrolls;
  std::unordered_map<uint64_t, NSMenu *> menus;
  std::unordered_map<uint64_t, bool> modified;
  // ps_ui_text_view_set_gutter_marks and ps_ui_text_view_watch_selection, per text view; `selectionPending` is set from the
  // first selection move of a turn of the run loop until its event is queued; `programSelecting` is above 0 while the
  // program itself moves a selection (it raises no event).
  std::unordered_map<uint64_t, std::string> gutterMarks;
  std::unordered_map<uint64_t, bool> watchSelection;
  std::unordered_map<uint64_t, bool> selectionPending;
  struct LineAnnotation {
    int32_t line = 0;
    std::string rawText;
    std::string displayText;
  };
  std::unordered_map<uint64_t, LineAnnotation> lineAnnotations;
  int programSelecting = 0;
  bool prefOverridesActive = false;
  std::unordered_map<std::string, int32_t> intOverrides;
  std::unordered_map<std::string, std::vector<std::string>> listOverrides;
  std::vector<std::string> recentOverride;
  std::unordered_map<std::string, bool> prefOverrides;
  std::deque<PendingEvent> pending;
  PendingEvent current;
  std::unordered_map<uint64_t, std::unique_ptr<primec::ui::appkit::FolderWatcher>> folderWatches;
  std::unique_ptr<primec::ui::ProcessHost> processHost;
  std::unordered_set<uint64_t> processes;
  struct DiskRecord {
    std::string path;
    primec::ui::FileStamp stamp;
  };
  std::unordered_map<uint64_t, DiskRecord> diskRecords;
  std::unordered_map<uint64_t, WatchInfo> watches;
  uint64_t pressWidget = 0;
  int32_t pressButton = PS_UI_BUTTON_NONE;
  uint64_t keyProbe = 0;
  bool keyProbeUnconsumed = false;
  std::unordered_map<unsigned short, uint64_t> keysPassed;
  std::string returnedText;
  std::string lastError;
  bool panelChosen = false;
  std::string snapshotPath;
  std::string snapshotTypeText;
  std::string snapshotOpenPath;
  std::string snapshotMenu;
  std::string snapshotScroll;
  bool snapshotScrolled = false;
  std::string snapshotClicks;
  bool snapshotClicked = false;
  std::string snapshotOpenFileEvent;
  bool snapshotOpenFileSent = false;
  int snapshotOpenFileSlices = 6;
  std::string snapshotAwaitOpenFile;
  bool openFileRequestSeen = false;
  std::string snapshotDrop;
  bool snapshotDropped = false;
  std::string snapshotDropPreview;
  bool snapshotDroppedPreview = false;
  int snapshotCaretLine = -1;
  bool snapshotCareted = false;
  bool snapshotTypeAfterScroll = false;
  std::string snapshotReportPath;
  bool snapshotReportStarted = false;
  bool snapshotReportDone = false;
  std::string snapshotCommands;
  std::string snapshotSelect;
  bool snapshotSelected = false;
  int snapshotUndoCount = 0;
  bool snapshotUndone = false;
  bool snapshotCommandsSent = false;
  bool snapshotCommandsAfterOpen = false;
  bool snapshotOpened = false;
  bool snapshotOpenOnLoad = false;
  bool snapshotTyped = false;
  bool snapshotTaken = false;
  uint64_t snapshotWindow = 0;
  int snapshotIdleSlices = 0;
  bool snapshotHold = false;
  std::string snapshotTabsReportPath;
  uint64_t firstShown = 0;
  bool firstFrameWatched = false;
  bool firstFrameDelivered = false;
  CFRunLoopObserverRef firstFrameObserver = nullptr;
  CFRunLoopTimerRef firstFrameTimer = nullptr;
  bool firstFrameDone = false;
  std::vector<std::string> recentAfterFirstFrame;
  size_t windowsAtFirstFrame = 0;
  std::mutex progressCancelMutex;
  std::unordered_set<uint64_t> cancelledOps;
  dispatch_source_t appTimer = nil;
  int32_t appTimerIntervalMs = 0;
  int32_t appTimerCommandId = 0;
  uint64_t appTimerGeneration = 0;
};

// Core runtime state and shared utilities (NativeUiAppKit.mm).
State &state();
PSController *controller();
uint64_t handleOf(id object);
void tag(id object, uint64_t handle);
NSString *toNSString(const char *text);
bool usable();
void requireOwnerThread(const char *function);
void enqueue(int32_t kind,
             uint64_t window = 0,
             uint64_t widget = 0,
             int32_t command = 0,
             std::string text = std::string());
void wakeEventLoop();
NSWindow *liveWindow(uint64_t handle);
NSTextView *textView(uint64_t handle);
NSMenu *menuFor(uint64_t handle);
bool parseHexColor(const char *colorHex, NSColor *__autoreleasing *outColor);
std::vector<std::string> splitUs(const char *text);
NSArray<NSURL *> *droppedFileURLs(id<NSDraggingInfo> info);
void watchForFirstFrame();

// Window lifecycle helpers (NativeUiAppKitWindows.mm).
void applyWindowTitle(NSWindow *w);
bool isBackgroundTab(NSWindow *w);
void presentWindow(NSWindow *w);
void fitSettingsWindow(NSWindow *w, uint64_t window);
void realizeShownTabs();

// Control and layout helpers (NativeUiAppKitControls.mm).
ControlInfo *controlInfo(uint64_t handle);
ControlInfo *controlOfKind(uint64_t handle, ControlInfo::Kind kind);
uint64_t windowOfControl(uint64_t handle);
ControlInfo *freeControl(uint64_t handle);
uint64_t createControl(ControlInfo::Kind kind, NSView *view);
NSView *paddedView(NSView *content, CGFloat margin);
NSSize controlFittingSize(uint64_t handle);
NSView *windowContentFor(uint64_t handle);
bool isLayoutContainer(const ControlInfo *info);
bool validWidgetParent(uint64_t parent);
void attachWidgetToParent(uint64_t handle, uint64_t parent);

// Text layout, scroll math, and text-area helpers (NativeUiAppKitText.mm).
uint64_t windowOfTextView(uint64_t handle);
LineSpot lineSpotAtIndex(NSString *text, NSUInteger index);
LineSpot lineSpotOfLine(NSString *text, NSUInteger line);
double textLineCount(NSTextView *view);
void ensureTextLayout(NSTextView *view);
double textScrollFraction(NSScrollView *scroll);
void setTextScrollFraction(NSScrollView *scroll, double fraction);
double textScrollLine(NSScrollView *scroll, bool firstLine = false);
void setTextScrollLine(NSScrollView *scroll, double line);
void setTextAreaEditable(ControlInfo *info, bool editable);
void drawTextViewLineAnnotation(NSTextView *view, NSRect dirtyRect);
void drawTextViewDiagnostics(NSTextView *view, NSRect dirtyRect);
void installTextViewDiagnosticTracking(NSTextView *view);
void updateTextViewDiagnosticToolTip(NSTextView *view, NSPoint localPoint);
void clearTextViewDiagnosticToolTip(NSTextView *view);
void clearTextViewDiagnostics(uint64_t view);

// Menu, toolbar, and recent-file helpers (NativeUiAppKitMenus.mm).
void buildApplicationMenu(NSString *appName);
std::vector<std::string> recentFilePaths();
void storeRecentFilePaths(const std::vector<std::string> &paths);

// Markdown preview helpers (NativeUiAppKitPreview.mm).
bool previewOn(uint64_t window);
NSScrollView *previewTextScroll(uint64_t window);
bool anyPreviewLoading();
bool attachPreviewWeb(uint64_t window);
void renderPreview(uint64_t window);
void dropPreviewState(uint64_t window);
void syncWebToCursor(NSTextView *view);
void syncTextFromWeb(uint64_t window);
void applyScrollModeToPreviews();
void evaluateScript(NSView *web, NSString *script, void (^done)(id));
NSString *webLineScript(double total);
NSString *webScrollScript(double fraction);
void drawPreviewWeb(uint64_t window, NSView *view, NSBitmapImageRep *rep);
void dropOnPreviewWeb(NSView *web, NSString *path);

// Host process and script-output helpers (NativeUiAppKitHost.mm).
void releaseWindowScript(uint64_t window);
void hideOutputPane(uint64_t window);
void noteProcessEventTaken(const PendingEvent &event);

// Input event helpers (NativeUiAppKitInput.mm).
void dispatchEvent(NSEvent *event);
bool applySnapshotInput(const std::string &kind, uint64_t handle, const std::string &entry);

// Snapshot harness and memory-report helpers (NativeUiAppKitSnapshot.mm).
void initEnvironmentOverrides();
void prepareSnapshotWindow(NSWindow *w);
void placeSnapshotWindow(NSWindow *w);
bool snapshotWindowsHidden();
void noteOpenFileRequest(const std::string &path);
void handleDroppedFiles(NSArray<NSURL *> *urls);
void snapshotOpenNow();
void openSnapshotFileOnLoad();
void advanceSnapshotStep();
void startMemoryReport();
void guardSnapshotRun();

// Interactive PTY terminal cleanup (NativeUiAppKitTerminal.mm).
void shutdownAllTerminals();
// Forgets the canvas of a window that closes and takes its controls (ps_ui_canvas_place) off it.
void dropCanvasOfWindow(uint64_t window);
// Draws a plain text field (ps_ui_text_field_set_plain) at `scale` points per unit; false when `widget` is not one.
bool scalePlainTextField(uint64_t widget, double scale);
// A window whose canvas has a design size (ps_ui_canvas_set_design, NativeUiAppKitCanvas.mm): the window delegate
// asks these when the user resizes or zooms it. They leave other windows as they are.
void canvasLiveResizeStarted(NSWindow *window);
NSSize canvasConstrainResize(NSWindow *window, NSSize frameSize);
bool canvasStandardFrame(NSWindow *window, NSRect available, NSRect *standard);
void canvasFrameChanged(NSWindow *window);

// LSP client cleanup (NativeUiAppKitLsp.mm).
void shutdownAllLspClients();

// Button extension helpers (NativeUiAppKitButtonExt.mm).
void refreshButtonExt(uint64_t button);
void resetButtonExtState();

} // namespace primec::ui::appkit::detail
