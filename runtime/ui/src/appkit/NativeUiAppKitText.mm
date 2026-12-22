// Text views, line number ruler, highlighting, markdown editing, and text scroll math for the AppKit backend.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitMemoryReport.h"
#include "primec/ui/MarkdownEdit.h"
#include "primec/ui/SyntaxHighlight.h"
#include "primec/ui/TextPosition.h"

#import <objc/runtime.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

using namespace primec::ui::appkit::detail;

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

- (void)drawRect:(NSRect)dirtyRect {
  [super drawRect:dirtyRect];
  drawTextViewDiagnostics(self, dirtyRect);
  drawTextViewLineAnnotation(self, dirtyRect);
}

- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  installTextViewDiagnosticTracking(self);
}

- (void)mouseMoved:(NSEvent *)event {
  const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
  updateTextViewDiagnosticToolTip(self, local);
  [super mouseMoved:event];
}

- (void)mouseExited:(NSEvent *)event {
  clearTextViewDiagnosticToolTip(self);
  [super mouseExited:event];
}
@end

// The bar of line numbers to the left of a text view: one number per paragraph (the layout fragments
// of TextKit 2, so wrapped lines carry none), drawn for the visible part only. Counting the
// newlines before the first visible paragraph is cached between redraws and dropped on every edit
// of the characters.
@interface PSLineNumberRuler : NSRulerView
- (instancetype)initForTextView:(NSTextView *)textView scrollView:(NSScrollView *)scrollView;
// The lines that carry a dot, and what a click on the bar does with the line it hit (from 1).
@property(nonatomic, copy) NSSet<NSNumber *> *marks;
@property(nonatomic, copy) void (^onClick)(NSUInteger line);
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
  const CGFloat thickness = std::max<CGFloat>(38, std::ceil(digitWidth * std::max<NSUInteger>(digits, 2) + 24));
  if (thickness != self.ruleThickness) {
    self.ruleThickness = thickness;
  }
  self.needsDisplay = YES;
}

// A click on the bar names the line (a paragraph, as the numbers count) it hit.
- (void)mouseDown:(NSEvent *)event {
  NSTextView *textView = _textView;
  if (textView == nil || self.onClick == nil) {
    [super mouseDown:event];
    return;
  }
  NSPoint point = [textView convertPoint:[self convertPoint:event.locationInWindow fromView:nil]
                                fromView:self];
  point.x = textView.textContainerOrigin.x + 1;
  NSString *text = textView.string;
  const NSUInteger index =
      std::min<NSUInteger>([textView characterIndexForInsertionAtPoint:point], text.length);
  self.onClick(1 + countNewlines(text, 0, index));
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
    if ([self.marks containsObject:@(number)]) {
      [NSColor.systemRedColor setFill];
      [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(5, y + (height - 8) / 2, 8, 8)] fill];
    }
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

namespace primec::ui::appkit::detail {

namespace {

// While it lives, a selection that moves is the program's own: it raises no PS_UI_EVENT_SELECTION_CHANGED.
struct ProgramSelection {
  ProgramSelection() {
    ++state().programSelecting;
  }
  ~ProgramSelection() {
    --state().programSelecting;
  }
};

CGFloat textScrollRange(NSScrollView *scroll) {
  return scroll.documentView.frame.size.height - scroll.contentView.bounds.size.height;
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

// The line numbers of a comma separated list.
NSSet<NSNumber *> *gutterMarkSet(const std::string &lines) {
  NSMutableSet<NSNumber *> *set = [NSMutableSet set];
  size_t at = 0;
  while (at < lines.size()) {
    size_t end = lines.find(',', at);
    end = end == std::string::npos ? lines.size() : end;
    if (end > at) {
      [set addObject:@(std::atoi(lines.substr(at, end - at).c_str()))];
    }
    at = end + 1;
  }
  return set;
}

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

uint64_t windowOfTextView(uint64_t handle) {
  State &s = state();
  NSTextView *v = textView(handle);
  if (v != nil && v.window != nil) {
    const uint64_t win = handleOf(v.window);
    if (win != 0) {
      return win;
    }
  }
  if (const auto parentIt = s.textViewParents.find(handle); parentIt != s.textViewParents.end()) {
    return windowOfControl(parentIt->second);
  }
  for (const auto &entry : s.windowContent) {
    if (entry.second == handle && liveWindow(entry.first) != nil) {
      return entry.first;
    }
  }
  return 0;
}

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

double textLineCount(NSTextView *view) {
  return static_cast<double>(lineSpotAtIndex(view.string, view.string.length).line + 1);
}

// Lays the whole text out (TextKit estimates the height of what it has not laid out yet, and a line far down
// would be put in the wrong place); notes are small, and a huge text is left to the estimate.
void ensureTextLayout(NSTextView *view) {
  NSTextLayoutManager *layout = view.textLayoutManager;
  if (layout != nil && view.string.length < 4000000) {
    [layout ensureLayoutForRange:layout.documentRange];
  }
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

// The line (with the fraction of it) at the top of the text view's visible area.
// `firstLine`: report the line at the top of the text, as setTextScrollLine puts it (one inset below the top of the
// view), also when scrolled to the end; otherwise the place the page follows, which is the line count at the end.
double textScrollLine(NSScrollView *scroll, bool firstLine) {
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
    const CGFloat y =
        std::max<CGFloat>(top + 1 - view.textContainerOrigin.y + (firstLine ? view.textContainerInset.height : 0), 0);
    NSTextLayoutFragment *fragment = [layout textLayoutFragmentForPosition:CGPointMake(0, y)];
    if (fragment != nil) {
      NSTextContentManager *content = layout.textContentManager;
      const NSInteger offset = [content offsetFromLocation:content.documentRange.location
                                                toLocation:fragment.rangeInElement.location];
      const NSRect frame = fragment.layoutFragmentFrame;
      const double through =
          frame.size.height > 0 ? std::clamp((y - frame.origin.y) / frame.size.height, 0.0, 1.0) : 0;
      return static_cast<double>(
                 lineSpotAtIndex(view.string, static_cast<NSUInteger>(std::max<NSInteger>(offset, 0))).line) +
             through;
    }
  }
  const NSPoint point =
      NSMakePoint(view.textContainerInset.width + 2, std::max<CGFloat>(top, 0) + view.textContainerInset.height + 1);
  const NSUInteger index = [view characterIndexForInsertionAtPoint:point];
  const LineSpot spot = lineSpotAtIndex(view.string, index);
  const double through =
      spot.length > 0 ? static_cast<double>(std::min(index, spot.start + spot.length) - spot.start) / spot.length : 0;
  return static_cast<double>(spot.line) + through;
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

} // namespace primec::ui::appkit::detail

extern "C" {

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
    view.editable = YES;
    view.selectable = YES;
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
                        const auto umIt = state().undoManagers.find(entry.first);
                        const bool ownsManager =
                            (umIt != state().undoManagers.end() && umIt->second == note.object) ||
                            (candidate.undoManager == note.object &&
                             candidate.window.firstResponder == candidate);
                        if (ownsManager) {
                          state().modified[entry.first] = true;
                          enqueue(PS_UI_EVENT_TEXT_CHANGED,
                                  windowOfTextView(entry.first),
                                  entry.first);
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
    s.undoManagers[handle] = [[NSUndoManager alloc] init];
    s.modified[handle] = false;
    return handle;
  }
}

bool ps_ui_text_view_destroy(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_destroy");
  State &s = state();
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  @autoreleasepool {
    NSScrollView *scroll = s.scrollViews[view];
    if (auto watchIt = s.watches.find(view); watchIt != s.watches.end()) {
      if (scroll != nil && watchIt->second.area != nil) {
        [scroll removeTrackingArea:watchIt->second.area];
      }
      s.watches.erase(watchIt);
    }
    if (s.pressWidget == view) {
      s.pressWidget = 0;
    }
    if (s.keyProbe == view) {
      s.keyProbe = 0;
    }
    for (auto it = s.keysPassed.begin(); it != s.keysPassed.end();) {
      if (it->second == view) {
        it = s.keysPassed.erase(it);
      } else {
        ++it;
      }
    }
    if (auto parentIt = s.textViewParents.find(view); parentIt != s.textViewParents.end()) {
      if (ControlInfo *parentCtrl = controlInfo(parentIt->second);
          parentCtrl != nullptr && parentCtrl->slotChild == view) {
        parentCtrl->slotChild = 0;
      }
      s.textViewParents.erase(parentIt);
    }
    for (auto it = s.windowContent.begin(); it != s.windowContent.end();) {
      if (it->second == view) {
        const uint64_t win = it->first;
        dropPreviewState(win);
        it = s.windowContent.erase(it);
      } else {
        ++it;
      }
    }
    if (v.window != nil && v.window.firstResponder == v) {
      [v.window makeFirstResponder:nil];
    }
    v.delegate = nil;
    [v.undoManager removeAllActions];
    if (scroll != nil) {
      scroll.verticalRulerView = nil;
      scroll.hasVerticalRuler = NO;
      [scroll removeFromSuperview];
    }
    [v removeFromSuperview];
    tag(v, 0);
    s.textViews.erase(view);
    s.scrollViews.erase(view);
    s.baseFonts.erase(view);
    s.fontPoints.erase(view);
    s.undoManagers.erase(view);
    s.modified.erase(view);
    s.gutterMarks.erase(view);
    s.watchSelection.erase(view);
    s.selectionPending.erase(view);
    s.lineAnnotations.erase(view);
    clearTextViewDiagnostics(view);
    s.markdownEditingViews.erase(view);
    s.diskRecords.erase(view);
  }
  return true;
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
  {
    const ProgramSelection program;
    v.string = toNSString(text);
  }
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
      PSLineNumberRuler *ruler = [[PSLineNumberRuler alloc] initForTextView:v scrollView:scroll];
      ruler.marks = gutterMarkSet(state().gutterMarks[view]);
      ruler.onClick = ^(NSUInteger line) {
        enqueue(PS_UI_EVENT_GUTTER_CLICKED, windowOfTextView(view), view, static_cast<int32_t>(line));
      };
      scroll.verticalRulerView = ruler;
      scroll.hasVerticalRuler = YES;
    }
    scroll.rulersVisible = visible;
    [scroll tile];
    scroll.needsDisplay = YES;
  }
  return true;
}

bool ps_ui_text_view_set_gutter_marks(uint64_t view, const char *lines) {
  requireOwnerThread("ps_ui_text_view_set_gutter_marks");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || lines == nullptr) {
    return false;
  }
  for (const char *c = lines; *c != '\0'; ++c) {
    if ((*c < '0' || *c > '9') && *c != ',') {
      return false;
    }
  }
  state().gutterMarks[view] = lines;
  NSScrollView *scroll = state().scrollViews[view];
  if ([scroll.verticalRulerView isKindOfClass:PSLineNumberRuler.class]) {
    PSLineNumberRuler *ruler = (PSLineNumberRuler *)scroll.verticalRulerView;
    ruler.marks = gutterMarkSet(lines);
    ruler.needsDisplay = YES;
  }
  return true;
}

bool ps_ui_text_view_watch_selection(uint64_t view, bool enabled) {
  requireOwnerThread("ps_ui_text_view_watch_selection");
  if (!usable() || textView(view) == nil) {
    return false;
  }
  state().watchSelection[view] = enabled;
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

bool ps_ui_text_view_set_editable(uint64_t view, bool editable) {
  requireOwnerThread("ps_ui_text_view_set_editable");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  [v setEditable:(editable ? YES : NO)];
  [v setSelectable:YES];
  return true;
}

bool ps_ui_text_view_is_editable(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_is_editable");
  NSTextView *v = usable() ? textView(view) : nil;
  return v != nil && v.isEditable != NO;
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
  NSString *head = [[NSString alloc] initWithBytes:utf8
                                            length:static_cast<NSUInteger>(startByte)
                                          encoding:NSUTF8StringEncoding];
  NSString *body = [[NSString alloc] initWithBytes:utf8 + startByte
                                            length:static_cast<NSUInteger>(endByte - startByte)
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
  {
    const ProgramSelection program;
    [v setSelectedRange:range];
  }
  [v scrollRangeToVisible:range];
  return true;
}

int32_t ps_ui_text_view_cursor_line(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_cursor_line");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return 0;
  }
  NSString *text = v.string;
  const NSUInteger end = std::min<NSUInteger>(v.selectedRange.location, text.length);
  int32_t line = 1;
  for (NSUInteger index = 0; index < end; ++index) {
    line += [text characterAtIndex:index] == '\n' ? 1 : 0;
  }
  return line;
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
    {
      const ProgramSelection program;
      v.string = contents;
      v.selectedRange = NSMakeRange(0, 0); // a document opens with its cursor at the start
    }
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
    s.diskRecords[view] =
        State::DiskRecord{path, primec::ui::fileStamp(path, stamp) ? stamp : primec::ui::FileStamp{}};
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
      primec::ui::markdownEdit(text,
                               byteOffset(v.string, selected.location),
                               byteOffset(v.string, NSMaxRange(selected)),
                               static_cast<primec::ui::MarkdownEditOp>(operation),
                               a,
                               b);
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
  {
    const ProgramSelection program;
    v.selectedRange = NSMakeRange(start, end - start);
  }
  [v scrollRangeToVisible:v.selectedRange];
  return true;
}

bool ps_ui_text_view_replace_range(uint64_t view,
                                   int32_t startLine,
                                   int32_t startColumn,
                                   int32_t endLine,
                                   int32_t endColumn,
                                   const char *replacementText) {
  requireOwnerThread("ps_ui_text_view_replace_range");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  const char *utf8 = v.string.UTF8String;
  const std::string text = utf8 != nullptr ? utf8 : "";
  size_t start = 0;
  size_t end = 0;
  if (!primec::ui::textPositionOffset(text, startLine, startColumn, start) ||
      !primec::ui::textPositionOffset(text, endLine, endColumn, end) || start > end) {
    return false;
  }
  const NSUInteger from = utf16Offset(text, start);
  const NSRange replaced = NSMakeRange(from, utf16Offset(text, end) - from);
  NSString *replacement = toNSString(replacementText);
  // One edit through the text view's own path, as markdown_edit does: undoable as a unit, marks the view modified and
  // tells the delegate; the scroll position and a selection outside the range stay.
  if (![v shouldChangeTextInRange:replaced replacementString:replacement]) {
    return false;
  }
  [v replaceCharactersInRange:replaced withString:replacement];
  [v didChangeText];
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

} // extern "C"
