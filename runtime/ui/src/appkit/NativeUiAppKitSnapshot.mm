// Snapshot test harness, offscreen bitmap/menu capture, memory-report plumbing,
// environment overrides, and orphan-process guard for the AppKit backend.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitMemoryReport.h"
#include "primec/ui/PendingScriptCount.h"

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/event.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace primec::ui::appkit::detail {

namespace {

// What a snapshot run exits with when the process it watches is gone (TODO-5823).
constexpr int OrphanedSnapshotExit = 70;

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

// Snapshot runs: "check:6" clicks check box 6, "popup:8:3" chooses item 3 of pop-up 8, through the controls'
// own actions (the program hears about each as a control event).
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
  NSString *head = [NSString
      stringWithFormat:@"mode=%d\nweb_navigations=%d\ntext_line=%.3f\ntext_fraction=%.4f\ncaret_line=%lu\ntext_lines=%.0f\n",
                       s.previewScrollMode, s.previewNavigations[window], textScrollLine(scroll),
                       textScrollFraction(scroll),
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
    NSString *line = [NSString
        stringWithFormat:@"web_line=%.3f\n",
                         [lineResult respondsToSelector:@selector(doubleValue)] ? [lineResult doubleValue] : -1.0];
    evaluateScript(page, @"window.scrollY+','+(document.documentElement.scrollHeight-window.innerHeight)",
                   ^(id positions) {
                     NSArray<NSString *> *parts = [[positions description] componentsSeparatedByString:@","];
                     NSString *body =
                         [NSString stringWithFormat:@"%@%@web_y=%@\nweb_max=%@\n", head, line,
                                                    parts.count > 0 ? parts[0] : @"-1",
                                                    parts.count > 1 ? parts[1] : @"-1"];
                     [body writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil];
                     State &now = state();
                     primec::ui::finishPendingScript(now.previewScriptsPending, window);
                     now.snapshotReportDone = true;
                   });
  });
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

// Draws `view` into `rep` (made for `bounds`) one strip at a time and copies each strip's rows into the picture: the
// transient memory of a draw grows with the area drawn, so a strip costs a fraction of the whole. A strip that does not
// have the picture's pixel layout (or a view that does not draw the same in a strip) falls back to one draw of the whole.
void drawViewInStrips(NSView *view, NSRect bounds, NSBitmapImageRep *rep) {
  constexpr CGFloat StripHeight = 64;
  const CGFloat scale = bounds.size.height > 0 ? static_cast<CGFloat>(rep.pixelsHigh) / bounds.size.height : 0;
  const bool whole = scale <= 0 || scale != std::floor(scale) || rep.bitmapData == nullptr;
  if (!whole) {
    for (CGFloat offset = 0; offset < bounds.size.height; offset += StripHeight) {
      @autoreleasepool {
        const CGFloat height = std::min(StripHeight, bounds.size.height - offset);
        // The strip's place in the view: rows count from the top of the picture.
        const CGFloat y = view.isFlipped ? bounds.origin.y + offset
                                         : bounds.origin.y + bounds.size.height - offset - height;
        const NSRect strip = NSMakeRect(bounds.origin.x, y, bounds.size.width, height);
        NSBitmapImageRep *part = [view bitmapImageRepForCachingDisplayInRect:strip];
        if (part == nil || part.pixelsWide != rep.pixelsWide || part.bytesPerRow != rep.bytesPerRow ||
            part.bitsPerPixel != rep.bitsPerPixel || part.pixelsHigh != static_cast<NSInteger>(height * scale)) {
          [view cacheDisplayInRect:bounds toBitmapImageRep:rep];
          return;
        }
        [view cacheDisplayInRect:strip toBitmapImageRep:part];
        std::memcpy(rep.bitmapData + static_cast<size_t>(offset * scale) * rep.bytesPerRow, part.bitmapData,
                    static_cast<size_t>(part.pixelsHigh) * part.bytesPerRow);
      }
    }
    return;
  }
  [view cacheDisplayInRect:bounds toBitmapImageRep:rep];
}

void captureSnapshotInPool(NSWindow *menuWindow) {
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
  primec::ui::appkit::memoryReportSample("capture_bitmap_made", {});
  drawViewInStrips(view, bounds, rep);
  primec::ui::appkit::memoryReportSample("capture_view_drawn", {});
  drawPreviewWeb(s.snapshotWindow, view, rep);
  primec::ui::appkit::memoryReportSample("capture_web_drawn", {});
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
  primec::ui::appkit::memoryReportSample("capture_png_encoded", {});
  NSString *path = toNSString(s.snapshotPath.c_str());
  NSError *error = nil;
  if (png == nil || ![png writeToFile:path options:NSDataWritingAtomic error:&error]) {
    std::fprintf(stderr, "native ui: could not write snapshot %s: %s\n", s.snapshotPath.c_str(),
                 error != nil ? error.localizedDescription.UTF8String : "no PNG data");
  }
}

void captureSnapshot(NSWindow *menuWindow = nil) {
  // The bitmap, the menu's bitmaps and the encoded PNG are autoreleased: drain them here, so the picture's memory is
  // given back before the next sample instead of at the end of the run-loop turn.
  primec::ui::appkit::memoryReportSample("before_capture", {});
  @autoreleasepool {
    captureSnapshotInPool(menuWindow);
  }
  primec::ui::appkit::memoryReportSample("after_capture", {});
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
  NSArray<NSWindow *> *tabs =
      window == nil ? @[] : window.tabbedWindows.count > 0 ? window.tabbedWindows : @[ window ];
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

void initEnvironmentOverrides() {
  State &s = state();
  if (const char *path = std::getenv("PRIMESTRUCT_UI_SNAPSHOT"); path != nullptr && *path != '\0') {
    s.snapshotPath = path;
    s.snapshotHold = std::getenv("PRIMESTRUCT_UI_SNAPSHOT_HOLD") != nullptr;
    startMemoryReport();
    guardSnapshotRun();
    if (s.snapshotHold) {
      // The guard watches its process now (scripts/dev/start_orphaned_snapshot_run.py waits for this line).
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
  if (const char *slices = std::getenv("PRIMESTRUCT_UI_OPEN_FILE_EVENT_SLICES");
      slices != nullptr && *slices != '\0') {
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
}

void prepareSnapshotWindow(NSWindow *w) {
  w.alphaValue = snapshotWindowsHidden() || !state().snapshotMenu.empty() ? 0 : 1;
  w.ignoresMouseEvents = YES;
  w.hasShadow = NO;
  w.collectionBehavior |=
      NSWindowCollectionBehaviorTransient | NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorStationary;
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

// Opens the snapshot's file into the first text view, as the program would on Open.
void snapshotOpenNow() {
  State &s = state();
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

void advanceSnapshotStep() {
  State &s = state();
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
  } else if (!s.snapshotOpenPath.empty() && !s.snapshotOpened && !s.snapshotOpenOnLoad && s.snapshotIdleSlices >= 4) {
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
  } else if (!s.snapshotScroll.empty() && !s.snapshotScrolled && s.snapshotIdleSlices >= 8 && !anyPreviewLoading()) {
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

} // namespace primec::ui::appkit::detail
