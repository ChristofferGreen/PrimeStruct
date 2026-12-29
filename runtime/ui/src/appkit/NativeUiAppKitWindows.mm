// Window lifecycle, tabs, sheets, title formatting, and settings windows for the AppKit backend.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitMemoryReport.h"
#include "NativeUiAppKitTree.h"

#include <algorithm>
#include <cstdlib>

namespace primec::ui::appkit::detail {

namespace {
constexpr CGFloat PageMargin = 20;
constexpr CGFloat TabsMargin = 16;

// A double click on the title bar of a window with a toolbar zooms it (maximizes or restores), as it does on any
// window; the toolbar's own controls keep their clicks.
void installTitleBarZoom() {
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

// Shows the window's full title, or only the file name (the part after the last '/') when the full one would not fit
// beside the window buttons and the toolbar.
void applyWindowTitle(NSWindow *w) {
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

// Brings a window to the front. A snapshot run (the tests) only needs the window to lay out and draw itself into a
// picture, so there it stays transparent, takes no mouse events and is parked in a corner: a test run neither shows
// windows nor changes the pointer's cursor under the user's hand. (The open-menu snapshot is the one step that cannot
// be invisible; PRIMESTRUCT_UI_SHOW_WINDOWS=1 shows the windows on purpose.)
void presentWindow(NSWindow *w) {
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

} // namespace primec::ui::appkit::detail

using namespace primec::ui::appkit::detail;

extern "C" {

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
  if (w == nil || !usable() || widget == 0) {
    return false;
  }
  State &s = state();
  auto detachPreviousContent = [&]() {
    const auto activeIt = s.windowContent.find(window);
    if (activeIt == s.windowContent.end() || activeIt->second == 0 || activeIt->second == widget) {
      return;
    }
    if (ControlInfo *prevCtrl = controlInfo(activeIt->second)) {
      [prevCtrl->view removeFromSuperview];
      if (prevCtrl->ownerWindow == window) {
        prevCtrl->ownerWindow = 0;
      }
    } else if (auto prevScroll = s.scrollViews.find(activeIt->second); prevScroll != s.scrollViews.end()) {
      [prevScroll->second removeFromSuperview];
    }
  };
  if (ControlInfo *root = controlInfo(widget); root != nullptr) {
    // A control (a form, tabs, ...) as the content: its holder must be this window or none.
    const uint64_t holder = windowOfControl(widget);
    if (root->parent != 0 || (holder != 0 && holder != window)) {
      return false;
    }
    const auto activeIt = s.windowContent.find(window);
    if (activeIt != s.windowContent.end() && activeIt->second == widget) {
      return true;
    }
    detachPreviousContent();
    [root->view removeFromSuperview];
    primec::ui::appkit::setWindowBody(window, w, windowContentFor(widget));
    s.windowContent[window] = widget;
    if (w.tabbingMode == NSWindowTabbingModeDisallowed) {
      fitSettingsWindow(w, window);
    }
    [w.contentView layoutSubtreeIfNeeded];
    return true;
  }
  NSTextView *view = textView(widget);
  if (view == nil || s.textViewParents.count(widget) != 0) {
    return false;
  }
  if (view.window != nil && view.window != w) {
    return false;
  }
  for (const auto &entry : s.windowContent) {
    if (entry.first != window && entry.second == widget && liveWindow(entry.first) != nil) {
      return false;
    }
  }
  const auto activeIt = s.windowContent.find(window);
  if (activeIt != s.windowContent.end() && activeIt->second == widget) {
    [w makeFirstResponder:view];
    return true;
  }
  detachPreviousContent();
  NSScrollView *scroll = s.scrollViews[widget];
  [scroll removeFromSuperview];
  scroll.translatesAutoresizingMaskIntoConstraints = YES;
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

bool ps_ui_window_close(uint64_t window) {
  requireOwnerThread("ps_ui_window_close");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  w.delegate = nil;
  releaseWindowScript(window);
  dropCanvasOfWindow(window);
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

void *ps_ui_window_native_content_view(uint64_t window) {
  requireOwnerThread("ps_ui_window_native_content_view");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  return w != nil ? (__bridge void *)w.contentView : nullptr;
}

int32_t ps_ui_window_count(void) {
  requireOwnerThread("ps_ui_window_count");
  return usable() ? static_cast<int32_t>(state().windows.size()) : 0;
}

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

} // extern "C"
