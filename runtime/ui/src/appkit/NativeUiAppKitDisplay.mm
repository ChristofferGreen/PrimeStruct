// The displays of the AppKit backend: boxes, labels and badges as native views in a scroll area. A box draws its own fill and
// line with the current appearance (so a change between light and dark needs no work here), a label is a non-editable text
// field that lets clicks through to the box under it, and a badge is a rounded plate that holds a label. Nothing here runs
// before the first display is made.

#include "NativeUiAppKitDisplay.h"

#include "NativeUiAppKitTree.h"

#import <AppKit/AppKit.h>

#include <unordered_map>
#include <utility>

namespace {

// One line of a label is 16 layout units tall and a character 8 wide (`/std/outline` metrics): a monospaced font of 13.33
// points is 8 wide.
constexpr CGFloat LabelFontSize = 13.3333;

NSString *stringOf(const std::string &text) {
  return [NSString stringWithUTF8String:text.c_str()] ?: @"";
}

// The system color a token stands for in a box or a badge; nil for a token with no plate.
NSColor *plateColor(const std::string &token) {
  if (token == "namespace")
    return NSColor.systemGrayColor;
  if (token == "struct")
    return NSColor.systemBlueColor;
  if (token == "enum")
    return NSColor.systemPurpleColor;
  if (token == "sum")
    return NSColor.systemPinkColor;
  if (token == "function")
    return NSColor.systemGreenColor;
  if (token == "method")
    return NSColor.systemTealColor;
  if (token == "public")
    return NSColor.systemGreenColor;
  if (token == "private")
    return NSColor.systemGrayColor;
  if (token == "network")
    return NSColor.systemOrangeColor;
  if (token == "files")
    return NSColor.systemIndigoColor;
  if (token == "state")
    return NSColor.systemRedColor;
  // The states of the structure lens (docs/spec/stdlib-reference.md, Outline display description).
  if (token == "ok")
    return NSColor.systemGreenColor;
  if (token == "large")
    return NSColor.systemOrangeColor;
  if (token == "duplicate")
    return NSColor.systemYellowColor;
  if (token == "dead")
    return NSColor.systemRedColor;
  // The levels of the purity lens, from pure to a definition that touches the world.
  if (token == "pure")
    return NSColor.systemGreenColor;
  if (token == "allocates")
    return NSColor.systemYellowColor;
  if (token == "mutates_arguments")
    return NSColor.systemOrangeColor;
  if (token == "mutates_global")
    return NSColor.systemBrownColor;
  if (token == "touches_world")
    return NSColor.systemRedColor;
  // The classes of the change lens, from nothing changed to a definition that is gone.
  if (token == "unchanged")
    return NSColor.systemGrayColor;
  if (token == "reinstantiated")
    return NSColor.systemBlueColor;
  if (token == "added")
    return NSColor.systemGreenColor;
  if (token == "body_changed")
    return NSColor.systemYellowColor;
  if (token == "signature_changed")
    return NSColor.systemOrangeColor;
  if (token == "effects_changed")
    return NSColor.systemRedColor;
  if (token == "contract_changed")
    return NSColor.systemPurpleColor;
  if (token == "removed")
    return NSColor.systemBrownColor;
  // The level lens: a box the raise lint finds something in, one that only holds deliberately low-level constructs, the rest.
  if (token == "raisable")
    return NSColor.systemYellowColor;
  if (token == "low_level")
    return NSColor.systemPurpleColor;
  if (token == "plain")
    return NSColor.systemGreenColor;
  // The coverage lens: every instruction reached, some of them, none, and a box the coverage document does not list.
  if (token == "covered")
    return NSColor.systemGreenColor;
  if (token == "partial")
    return NSColor.systemYellowColor;
  if (token == "uncovered")
    return NSColor.systemRedColor;
  if (token == "unknown")
    return NSColor.systemGrayColor;
  // The trust lens: no evidence beyond compiling, reached by a test, checked by a contract at run time. A namespace or type
  // with no function beneath it is `unknown` (above).
  if (token == "none")
    return NSColor.systemRedColor;
  if (token == "tested")
    return NSColor.systemYellowColor;
  if (token == "contracted")
    return NSColor.systemGreenColor;
  // The review marks of a box (a reviewed definition, one changed since its review).
  if (token == "reviewed")
    return NSColor.systemGreenColor;
  if (token == "changed")
    return NSColor.systemOrangeColor;
  return nil;
}

// The color of a text token.
NSColor *textColor(const std::string &token) {
  if (token == "muted")
    return NSColor.secondaryLabelColor;
  if (token == "link")
    return NSColor.linkColor;
  if (token == "error")
    return NSColor.systemRedColor;
  // A summary written for an older body, and the note that there is none.
  if (token == "stale")
    return NSColor.systemOrangeColor;
  if (token == "missing")
    return NSColor.tertiaryLabelColor;
  return NSColor.labelColor;
}

} // namespace

// A rectangle that holds other nodes and draws its fill and line itself. Its y axis points down, like the description's.
@interface PSDisplayBox : NSView
@property(nonatomic, copy) NSString *token;
@property(nonatomic, copy) NSString *boxId; // empty for a box that cannot be clicked
@property(nonatomic) uint64_t displayHandle;
@property(nonatomic) BOOL plate; // a badge: a filled, rounded plate
@end

@implementation PSDisplayBox
- (BOOL)isFlipped {
  return YES;
}
- (void)drawRect:(NSRect)dirty {
  (void)dirty;
  const std::string token = self.token.UTF8String;
  NSColor *base = plateColor(token);
  const NSRect rect = NSInsetRect(self.bounds, 0.5, 0.5);
  if (token == "background") {
    [NSColor.textBackgroundColor setFill];
    NSRectFill(self.bounds);
  } else if (token == "header") {
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:rect xRadius:4 yRadius:4];
    [NSColor.controlBackgroundColor setFill];
    [path fill];
    [NSColor.separatorColor setStroke];
    [path stroke];
  } else if (base != nil) {
    const CGFloat radius = self.plate ? 3 : 4;
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:rect
                                                         xRadius:radius
                                                         yRadius:radius];
    [[base colorWithAlphaComponent:self.plate ? 0.28 : 0.10] setFill];
    [path fill];
    if (!self.plate) {
      [[base colorWithAlphaComponent:0.55] setStroke];
      [path stroke];
    }
  }
}
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
  (void)event;
  return YES;
}
- (void)mouseDown:(NSEvent *)event {
  if (self.boxId.length == 0) {
    [super mouseDown:event];
    return;
  }
  primec::ui::appkit::notifyDisplayClick(self.displayHandle, self.boxId.UTF8String);
}
- (void)resetCursorRects {
  if (self.boxId.length != 0) {
    [self addCursorRect:self.bounds cursor:NSCursor.pointingHandCursor];
  }
}
@end

// One line of text; clicks go to the view under it.
@interface PSDisplayLabel : NSTextField
@end

@implementation PSDisplayLabel
- (NSView *)hitTest:(NSPoint)point {
  (void)point;
  return nil;
}
@end

// The root of the scroll area's content; flipped, so the description's coordinates apply as they are.
@interface PSDisplayRoot : NSView
@end

@implementation PSDisplayRoot
- (BOOL)isFlipped {
  return YES;
}
@end

namespace primec::ui::appkit {

namespace {

struct Node {
  NSView *view = nil;
  int x = 0; // absolute origin in the display
  int y = 0;
  bool box = false;
};

struct DisplayView {
  uint64_t window = 0;
  NSScrollView *scroll = nil;
  PSDisplayRoot *root = nil;
  id frameObserver = nil; // the observer of the scroll area's frame, removed with the display
  int reportedWidth = 0;  // the width the program last read
  bool resizePending = false; // a resize event is on its way and the width has not been read since
  std::unordered_map<uint64_t, Node> nodes;
};

struct Displays {
  std::unordered_map<uint64_t, DisplayView> byDisplay;
  std::unordered_map<uint64_t, uint64_t> byWindow;
  DisplayClickSink sink;
  DisplayResizeSink resizeSink;
};

Displays *&instance() {
  static Displays *displays = nullptr;
  return displays;
}

Displays &displays() {
  if (instance() == nullptr) {
    instance() = new Displays();
  }
  return *instance();
}

DisplayView *viewOf(uint64_t display) {
  Displays *all = instance();
  if (all == nullptr) {
    return nullptr;
  }
  const auto found = all->byDisplay.find(display);
  return found != all->byDisplay.end() ? &found->second : nullptr;
}

NSFont *labelFont(bool bold) {
  return [NSFont monospacedSystemFontOfSize:LabelFontSize
                                     weight:bold ? NSFontWeightSemibold : NSFontWeightRegular];
}

PSDisplayLabel *makeLabel(const std::string &color, const std::string &text, NSRect frame) {
  PSDisplayLabel *label = [[PSDisplayLabel alloc] initWithFrame:frame];
  label.editable = NO;
  label.selectable = NO;
  label.bordered = NO;
  label.drawsBackground = NO;
  label.stringValue = stringOf(text);
  label.font = labelFont(color == "title");
  label.textColor = textColor(color);
  label.lineBreakMode = NSLineBreakByClipping;
  label.usesSingleLineMode = YES;
  return label;
}

void dumpViews(NSView *view, int depth, std::vector<std::string> &lines) {
  for (NSView *child in view.subviews) {
    const NSRect f = child.frame;
    std::string kind = "box";
    std::string text;
    if ([child isKindOfClass:[PSDisplayLabel class]]) {
      kind = "label";
      text = ((PSDisplayLabel *)child).stringValue.UTF8String;
    } else if ([child isKindOfClass:[PSDisplayBox class]]) {
      PSDisplayBox *box = (PSDisplayBox *)child;
      kind = box.plate ? "badge" : "box";
      text = box.boxId.UTF8String;
    }
    lines.push_back(std::to_string(depth) + "|" + kind + "|" +
                    std::to_string(static_cast<int>(f.origin.x)) + "," +
                    std::to_string(static_cast<int>(f.origin.y)) + " " +
                    std::to_string(static_cast<int>(f.size.width)) + "x" +
                    std::to_string(static_cast<int>(f.size.height)) + "|" + text);
    dumpViews(child, depth + 1, lines);
  }
}

PSDisplayBox *findClickable(NSView *view, NSString *boxId) {
  for (NSView *child in view.subviews) {
    if ([child isKindOfClass:[PSDisplayBox class]] &&
        [((PSDisplayBox *)child).boxId isEqualToString:boxId]) {
      return (PSDisplayBox *)child;
    }
    if (PSDisplayBox *inner = findClickable(child, boxId)) {
      return inner;
    }
  }
  return nil;
}

} // namespace

void setDisplayClickSink(DisplayClickSink sink) {
  displays().sink = std::move(sink);
}

void setDisplayResizeSink(DisplayResizeSink sink) {
  displays().resizeSink = std::move(sink);
}

namespace {
int areaWidthOf(const DisplayView &view) {
  return static_cast<int>(view.scroll.contentSize.width);
}

// The scroll area's frame changed: tell the program once until it reads the width, and only for a change of the width.
void areaFrameChanged(uint64_t display) {
  DisplayView *view = viewOf(display);
  if (view == nullptr || view->resizePending || areaWidthOf(*view) == view->reportedWidth) {
    return;
  }
  view->resizePending = true;
  const DisplayResizeSink &sink = displays().resizeSink;
  if (sink) {
    sink(view->window, display);
  }
}
} // namespace

int displayAreaWidth(uint64_t display) {
  DisplayView *view = viewOf(display);
  if (view == nullptr) {
    return 0;
  }
  view->reportedWidth = areaWidthOf(*view);
  view->resizePending = false;
  return view->reportedWidth;
}

bool resizeDisplayArea(uint64_t window, int width) {
  DisplayView *view = viewOf(windowDisplay(window));
  if (view == nullptr || width < 0) {
    return false;
  }
  [view->scroll setFrameSize:NSMakeSize(width, view->scroll.frame.size.height)];
  return true;
}

void notifyDisplayClick(uint64_t display, const std::string &id) {
  const DisplayClickSink &sink = displays().sink;
  const DisplayView *view = viewOf(display);
  if (sink && view != nullptr) {
    sink(view->window, display, id);
  }
}

bool createDisplay(uint64_t window, uint64_t display) {
  NSView *area = windowDevelopmentView(window);
  if (area == nil) {
    return false;
  }
  Displays &all = displays();
  if (all.byWindow.count(window) != 0) {
    return true;
  }
  DisplayView made;
  made.window = window;
  made.scroll = [[NSScrollView alloc] initWithFrame:area.bounds];
  made.scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  made.scroll.hasVerticalScroller = YES;
  made.scroll.hasHorizontalScroller = YES;
  made.scroll.autohidesScrollers = YES;
  made.scroll.drawsBackground = YES;
  made.scroll.backgroundColor = NSColor.textBackgroundColor;
  made.root = [[PSDisplayRoot alloc] initWithFrame:NSMakeRect(0, 0, 0, 0)];
  made.scroll.documentView = made.root;
  [area addSubview:made.scroll];
  // The width of the area is the program's to read: a change of the scroll area's frame, as a drag of the divider makes,
  // tells it.
  made.scroll.postsFrameChangedNotifications = YES;
  made.reportedWidth = areaWidthOf(made);
  made.frameObserver = [NSNotificationCenter.defaultCenter
      addObserverForName:NSViewFrameDidChangeNotification
                  object:made.scroll
                   queue:nil
              usingBlock:^(NSNotification *note) {
                (void)note;
                areaFrameChanged(display);
              }];
  all.byDisplay[display] = std::move(made);
  all.byWindow[window] = display;
  return true;
}

uint64_t windowDisplay(uint64_t window) {
  Displays *all = instance();
  if (all == nullptr) {
    return 0;
  }
  const auto found = all->byWindow.find(window);
  return found != all->byWindow.end() ? found->second : 0;
}

void forgetWindowDisplay(uint64_t window) {
  Displays *all = instance();
  if (all == nullptr) {
    return;
  }
  const auto found = all->byWindow.find(window);
  if (found == all->byWindow.end()) {
    return;
  }
  DisplayView *view = viewOf(found->second);
  if (view != nullptr) {
    [NSNotificationCenter.defaultCenter removeObserver:view->frameObserver];
    [view->scroll removeFromSuperview];
    all->byDisplay.erase(found->second);
  }
  all->byWindow.erase(found);
}

bool displayExists(uint64_t display) {
  return viewOf(display) != nullptr;
}

bool clearDisplay(uint64_t display) {
  DisplayView *view = viewOf(display);
  if (view == nullptr) {
    return false;
  }
  for (NSView *child in [view->root.subviews copy]) {
    [child removeFromSuperview];
  }
  view->nodes.clear();
  [view->root setFrameSize:NSMakeSize(0, 0)];
  return true;
}

bool setDisplaySize(uint64_t display, int width, int height) {
  DisplayView *view = viewOf(display);
  if (view == nullptr || width < 0 || height < 0) {
    return false;
  }
  [view->root setFrameSize:NSMakeSize(width, height)];
  return true;
}

bool addDisplayNode(uint64_t display,
                    uint64_t node,
                    uint64_t parent,
                    DisplayNodeKind kind,
                    int x,
                    int y,
                    int width,
                    int height,
                    const std::string &color,
                    const std::string &text) {
  DisplayView *view = viewOf(display);
  if (view == nullptr || width < 0 || height < 0) {
    return false;
  }
  NSView *holder = view->root;
  int originX = 0;
  int originY = 0;
  if (parent != 0) {
    const auto found = view->nodes.find(parent);
    if (found == view->nodes.end() || !found->second.box) {
      return false;
    }
    holder = found->second.view;
    originX = found->second.x;
    originY = found->second.y;
  }
  const NSRect frame = NSMakeRect(x - originX, y - originY, width, height);
  Node made;
  made.x = x;
  made.y = y;
  NSView *created = nil;
  if (kind == DisplayNodeKind::Label) {
    created = makeLabel(color, text, frame);
  } else {
    PSDisplayBox *box = [[PSDisplayBox alloc] initWithFrame:frame];
    box.token = stringOf(color);
    box.displayHandle = display;
    box.plate = kind == DisplayNodeKind::Badge;
    box.boxId = @"";
    if (kind == DisplayNodeKind::Box) {
      box.boxId = stringOf(text);
      made.box = true;
    } else {
      [box addSubview:makeLabel("text", text, NSMakeRect(0, 0, width, height))];
    }
    created = box;
  }
  made.view = created;
  [holder addSubview:created];
  view->nodes[node] = made;
  return true;
}

bool setDisplayTooltip(uint64_t display, uint64_t node, const std::string &text) {
  DisplayView *view = viewOf(display);
  if (view == nullptr) {
    return false;
  }
  const auto found = view->nodes.find(node);
  if (found == view->nodes.end()) {
    return false;
  }
  found->second.view.toolTip = text.empty() ? nil : stringOf(text);
  return true;
}

std::vector<std::string> displayViews(uint64_t window) {
  std::vector<std::string> lines;
  DisplayView *view = viewOf(windowDisplay(window));
  if (view != nullptr) {
    dumpViews(view->root, 0, lines);
  }
  return lines;
}

bool clickDisplayBox(uint64_t window, const std::string &id) {
  DisplayView *view = viewOf(windowDisplay(window));
  if (view == nullptr || id.empty()) {
    return false;
  }
  PSDisplayBox *box = findClickable(view->root, stringOf(id));
  if (box == nil) {
    return false;
  }
  // The code a click on the box runs.
  notifyDisplayClick(box.displayHandle, id);
  return true;
}

std::string displayDocumentSize(uint64_t window) {
  DisplayView *view = viewOf(windowDisplay(window));
  if (view == nullptr) {
    return "";
  }
  const NSSize size = view->root.frame.size;
  return std::to_string(static_cast<int>(size.width)) + "x" +
         std::to_string(static_cast<int>(size.height));
}

} // namespace primec::ui::appkit
