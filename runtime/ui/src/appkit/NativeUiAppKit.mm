// macOS (AppKit) backend of the native UI C ABI (runtime/ui/include/primec/ui/NativeUi.h,
// docs/architecture/NativeUiPlan.md). The program owns the loop: ps_ui_wait_event pumps the
// AppKit event queue until something the program should handle happens.
//
// Startup rules (docs/architecture/NativeUiPlan.md section 1): a plain NSWindow (no
// NSDocument, no state restoration), TextKit 2 through NSTextView's default
// stack, only AppKit and Foundation (the folder watch uses FSEvents from CoreServices,
// which AppKit has loaded already, and only after ps_ui_folder_watch).

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitMemoryReport.h"
#include "primec/ui/FolderTree.h"
#include "primec/ui/ProjectEntry.h"

#import <objc/runtime.h>

#include <algorithm>
#include <ctime>
#include <cstring>
#include <limits>
#include <utility>

namespace primec::ui::appkit::detail {

State &state() {
  static State instance;
  return instance;
}

namespace {
const void *HandleKey = &HandleKey;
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
    [NSDocumentController.sharedDocumentController
        noteNewRecentDocumentURL:[NSURL fileURLWithPath:toNSString(path.c_str())]];
  }
  s.recentAfterFirstFrame.clear();
    if (s.firstFrameWatched && !s.firstFrameDelivered) {
      s.firstFrameDelivered = true;
      s.windowsAtFirstFrame = s.windows.size();
      enqueue(PS_UI_EVENT_FIRST_FRAME, s.firstShown);
      wakeEventLoop();
    }
}

void cancelAppTimer() {
  State &s = state();
  ++s.appTimerGeneration;
  if (s.appTimer != nil) {
    dispatch_source_cancel(s.appTimer);
    s.appTimer = nil;
  }
  s.appTimerIntervalMs = 0;
  s.appTimerCommandId = 0;
}
} // namespace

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
  return s.initialized.load(std::memory_order_acquire) && s.owner == std::this_thread::get_id();
}

// Every entry point of the C ABI starts with this: once the app is initialized, a call from another thread than the one
// that called ps_ui_init (AppKit objects belong to the main thread) faults as the program's fault path does, with the
// message on stderr and exit code 3.
void requireOwnerThread(const char *function) {
  const State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) || s.owner == std::this_thread::get_id()) {
    return;
  }
  std::fprintf(stderr, "ui call off the main thread: %s\n", function);
  std::fflush(stderr);
  std::_Exit(3);
}

void enqueue(int32_t kind, uint64_t window, uint64_t widget, int32_t command, std::string text) {
  PendingEvent event;
  event.text = std::move(text);
  event.kind = kind;
  event.window = window;
  event.widget = widget;
  event.command = command;
  state().pending.push_back(event);
}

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

NSArray<NSURL *> *droppedFileURLs(id<NSDraggingInfo> info) {
  return [info.draggingPasteboard readObjectsForClasses:@[ NSURL.class ]
                                                options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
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

PSController *controller() {
  static PSController *instance = [[PSController alloc] init];
  return instance;
}

} // namespace primec::ui::appkit::detail

using namespace primec::ui::appkit::detail;

@implementation PSController
- (void)menuCommand:(id)sender {
  enqueue(PS_UI_EVENT_COMMAND, 0, 0, static_cast<int32_t>([sender tag]));
}

// A segment of a toolbar's segmented control: its command is the group's first command plus the segment's index.
- (void)toolbarSegments:(id)sender {
  NSSegmentedControl *segments = sender;
  if (segments.selectedSegment >= 0) {
    enqueue(PS_UI_EVENT_COMMAND, 0, 0,
            static_cast<int32_t>(segments.tag) + static_cast<int32_t>(segments.selectedSegment));
  }
}

// Tab and Shift-Tab move between the cells of a markdown table where the view asked for it; anywhere else they
// are ordinary.
- (BOOL)textView:(NSTextView *)view doCommandBySelector:(SEL)selector {
  // While a watched key is handed to the view (dispatchEvent), the commands it has no use for go to the program.
  State &s = state();
  if (s.keyProbe != 0 && s.keyProbe == handleOf(view) &&
      (selector == @selector(noop:) || selector == @selector(cancelOperation:) ||
       ![view respondsToSelector:selector])) {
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
  canvasFrameChanged(notification.object);
}

// A window whose canvas has a design size (ps_ui_canvas_set_design) scales when the user resizes it.
- (void)windowWillStartLiveResize:(NSNotification *)notification {
  canvasLiveResizeStarted(notification.object);
}

- (NSSize)windowWillResize:(NSWindow *)sender toSize:(NSSize)frameSize {
  return canvasConstrainResize(sender, frameSize);
}

- (NSRect)windowWillUseStandardFrame:(NSWindow *)window defaultFrame:(NSRect)newFrame {
  NSRect standard = newFrame;
  return canvasStandardFrame(window, newFrame, &standard) ? standard : newFrame;
}

- (BOOL)windowShouldClose:(NSWindow *)sender {
  enqueue(PS_UI_EVENT_WINDOW_CLOSE_REQUESTED, handleOf(sender));
  return NO;
}

- (void)textDidChange:(NSNotification *)notification {
  NSTextView *view = notification.object;
  const uint64_t widget = handleOf(view);
  if (widget == 0 || textView(widget) == nil) {
    return;
  }
  const uint64_t win = windowOfTextView(widget);
  PS_TRACE(@"textDidChange view=%llu window=%llu", widget, win);
  State &s = state();
  s.modified[widget] = true;
  if (s.lineAnnotations.count(widget) != 0) {
    view.needsDisplay = YES;
  }
  enqueue(PS_UI_EVENT_TEXT_CHANGED, win, widget);
}

- (NSUndoManager *)undoManagerForTextView:(NSTextView *)view {
  const uint64_t widget = handleOf(view);
  const auto found = state().undoManagers.find(widget);
  return found != state().undoManagers.end() ? found->second : view.window.undoManager;
}

// With the cursor scroll mode the preview follows the caret (and the selection's start).
- (void)textViewDidChangeSelection:(NSNotification *)notification {
  NSTextView *view = notification.object;
  if ([view isKindOfClass:[NSTextView class]]) {
    syncWebToCursor(view);
    // A move the user makes: one event per turn of the run loop, however many moves it holds (typing moves the
    // selection too, and the program's own moves raise none).
    const uint64_t widget = handleOf(view);
    State &s = state();
    if (widget != 0 && textView(widget) == view && s.programSelecting == 0 && s.watchSelection[widget] &&
        !s.selectionPending[widget]) {
      s.selectionPending[widget] = true;
      dispatch_async(dispatch_get_main_queue(), ^{
        State &later = state();
        if (!usable() || later.quitting.load(std::memory_order_relaxed) || textView(widget) == nil) {
          return;
        }
        later.selectionPending[widget] = false;
        if (later.watchSelection[widget]) {
          enqueue(PS_UI_EVENT_SELECTION_CHANGED, windowOfTextView(widget), widget);
          wakeEventLoop();
        }
      });
    }
  }
}
@end

extern "C" {

int32_t ps_ui_abi_version(void) {
  requireOwnerThread("ps_ui_abi_version");
  return PS_UI_ABI_VERSION;
}

bool ps_ui_init(const char *appName) {
  requireOwnerThread("ps_ui_init");
  State &s = state();
  if (s.initialized.load(std::memory_order_acquire)) {
    return false;
  }
  @autoreleasepool {
    initEnvironmentOverrides();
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
  s.owner = std::this_thread::get_id();
  s.initialized.store(true, std::memory_order_release);
  return true;
}

void ps_ui_quit(void) {
  requireOwnerThread("ps_ui_quit");
  if (usable()) {
    state().quitting.store(true, std::memory_order_release);
    cancelAppTimer();
    shutdownAllTerminals();
    shutdownAllLspClients();
    resetButtonExtState();
    state().folderWatches.clear();
    // The children that still run end with the app (the host kills them and joins its threads, which does not wait for them).
    state().processes.clear();
    state().processHost.reset();
  }
}

int32_t ps_ui_platform(void) {
  requireOwnerThread("ps_ui_platform");
  return PS_UI_PLATFORM_MACOS;
}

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
        advanceSnapshotStep();
      }
    }
  }
}

uint64_t ps_ui_event_window(void) {
  requireOwnerThread("ps_ui_event_window");
  return usable() ? state().current.window : 0;
}

uint64_t ps_ui_event_widget(void) {
  requireOwnerThread("ps_ui_event_widget");
  return usable() ? state().current.widget : 0;
}

int32_t ps_ui_event_command(void) {
  requireOwnerThread("ps_ui_event_command");
  return usable() ? state().current.command : 0;
}

const char *ps_ui_event_text(void) {
  requireOwnerThread("ps_ui_event_text");
  State &s = state();
  s.returnedText = usable() ? s.current.text : std::string();
  return s.returnedText.c_str();
}

int32_t ps_ui_event_progress_percent(void) {
  requireOwnerThread("ps_ui_event_progress_percent");
  return usable() && state().current.kind == PS_UI_EVENT_PROGRESS ? state().current.progressPercent : 0;
}

bool ps_ui_event_progress_done(void) {
  requireOwnerThread("ps_ui_event_progress_done");
  return usable() && state().current.kind == PS_UI_EVENT_PROGRESS && state().current.progressDone;
}

bool ps_ui_event_progress_ok(void) {
  requireOwnerThread("ps_ui_event_progress_ok");
  return usable() && state().current.kind == PS_UI_EVENT_PROGRESS && state().current.progressOk;
}

bool ps_ui_post_progress(uint64_t opId,
                         int32_t stepIndex,
                         int32_t percent,
                         const char *detail,
                         bool done,
                         bool ok) {
  State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) ||
      s.quitting.load(std::memory_order_acquire) || opId == 0) {
    return false;
  }
  std::string copiedDetail = detail != nullptr ? detail : "";
  dispatch_async(dispatch_get_main_queue(), ^{
    State &mainState = state();
    if (!usable() || mainState.quitting.load(std::memory_order_relaxed)) {
      return;
    }
    PendingEvent event;
    event.kind = PS_UI_EVENT_PROGRESS;
    event.widget = opId;
    event.command = stepIndex;
    event.text = copiedDetail;
    event.progressPercent = percent;
    event.progressDone = done;
    event.progressOk = ok;
    mainState.pending.push_back(std::move(event));
    wakeEventLoop();
  });
  wakeEventLoop();
  return true;
}

void ps_ui_wake(void) {
  State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) ||
      s.quitting.load(std::memory_order_acquire)) {
    return;
  }
  dispatch_async(dispatch_get_main_queue(), ^{
    State &mainState = state();
    if (!usable() || mainState.quitting.load(std::memory_order_relaxed)) {
      return;
    }
    PendingEvent event;
    event.kind = PS_UI_EVENT_WAKE;
    mainState.pending.push_back(std::move(event));
    wakeEventLoop();
  });
  wakeEventLoop();
}

bool ps_ui_progress_reset_cancel(uint64_t opId) {
  State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) || opId == 0) {
    return false;
  }
  std::lock_guard<std::mutex> lock(s.progressCancelMutex);
  s.cancelledOps.erase(opId);
  return true;
}

bool ps_ui_progress_request_cancel(uint64_t opId) {
  State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) || opId == 0) {
    return false;
  }
  std::lock_guard<std::mutex> lock(s.progressCancelMutex);
  s.cancelledOps.insert(opId);
  return true;
}

bool ps_ui_progress_is_cancelled(uint64_t opId) {
  State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) || opId == 0) {
    return false;
  }
  std::lock_guard<std::mutex> lock(s.progressCancelMutex);
  return s.cancelledOps.count(opId) != 0;
}

bool ps_ui_supports(int32_t feature) {
  requireOwnerThread("ps_ui_supports");
  return feature == PS_UI_FEATURE_INPUT_EVENTS || feature == PS_UI_FEATURE_FIRST_FRAME ||
         feature == PS_UI_FEATURE_FOLDER_WATCH || feature == PS_UI_FEATURE_FOLDER_TREE ||
         feature == PS_UI_FEATURE_PROCESS || feature == PS_UI_FEATURE_DISPLAY ||
         feature == PS_UI_FEATURE_TEXT_MARKS || feature == PS_UI_FEATURE_CANVAS || feature == PS_UI_FEATURE_AUDIO ||
         feature == PS_UI_FEATURE_HTTP;
}

bool ps_ui_timer_set(int32_t intervalMs, int32_t commandId) {
  requireOwnerThread("ps_ui_timer_set");
  if (!usable()) {
    return false;
  }
  State &s = state();
  if (intervalMs <= 0) {
    cancelAppTimer();
    return true;
  }
  if (s.quitting.load(std::memory_order_acquire)) {
    return false;
  }
  cancelAppTimer();
  const int32_t clampedMs = std::max<int32_t>(50, intervalMs);
  const uint64_t gen = s.appTimerGeneration;
  dispatch_source_t timer =
      dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
  if (timer == nil) {
    return false;
  }
  const uint64_t intervalNs = static_cast<uint64_t>(clampedMs) * NSEC_PER_MSEC;
  dispatch_source_set_timer(timer,
                            dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(intervalNs)),
                            intervalNs,
                            5 * NSEC_PER_MSEC);
  dispatch_source_set_event_handler(timer, ^{
    State &ms = state();
    if (!usable() || ms.quitting.load(std::memory_order_relaxed) || ms.appTimerGeneration != gen) {
      return;
    }
    const bool alreadyQueued = std::any_of(
        ms.pending.begin(), ms.pending.end(), [commandId](const PendingEvent &ev) {
          return ev.kind == PS_UI_EVENT_COMMAND && ev.command == commandId;
        });
    if (!alreadyQueued) {
      enqueue(PS_UI_EVENT_COMMAND, 0, 0, commandId);
      wakeEventLoop();
    }
  });
  s.appTimer = timer;
  s.appTimerIntervalMs = clampedMs;
  s.appTimerCommandId = commandId;
  dispatch_resume(timer);
  return true;
}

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

const char *ps_ui_read_text(const char *path) {
  requireOwnerThread("ps_ui_read_text");
  State &s = state();
  s.returnedText = usable() && path != nullptr ? primec::ui::readTextFile(path) : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_write_text(const char *path, const char *text) {
  requireOwnerThread("ps_ui_write_text");
  return usable() && path != nullptr && text != nullptr && primec::ui::writeTextFile(path, text);
}

const char *ps_ui_today(void) {
  requireOwnerThread("ps_ui_today");
  State &s = state();
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);
  char buffer[16];
  std::strftime(buffer, sizeof buffer, "%Y-%m-%d", &local);
  s.returnedText = buffer;
  return s.returnedText.c_str();
}

bool ps_ui_note_step(const char *step) {
  requireOwnerThread("ps_ui_note_step");
  return step != nullptr;
}

bool ps_ui_path_is_folder(const char *path) {
  requireOwnerThread("ps_ui_path_is_folder");
  return usable() && path != nullptr && primec::ui::isFolderPath(path);
}

const char *ps_ui_last_error(void) {
  requireOwnerThread("ps_ui_last_error");
  return state().lastError.c_str();
}

} // extern "C"
