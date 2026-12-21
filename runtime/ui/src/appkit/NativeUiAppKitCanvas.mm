// Canvases, timers and images of the AppKit backend (PS_UI_FEATURE_CANVAS, NativeUi.h). A canvas is an NSView that
// keeps the last frame the program described as a list of commands and draws it with Core Graphics whenever AppKit asks,
// so a resize or a window coming forward never waits on the program. Text is drawn with the system font at monospaced
// digits (SF Pro on macOS); images are NSImages drawn to fill their rectangle.

#include "NativeUiAppKitState.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <list>
#include <unordered_map>
#include <vector>

using namespace primec::ui::appkit::detail;

namespace {

struct CanvasCommand {
  enum class Kind {
    FillRect,
    StrokeRect,
    Gradient,
    Shadow,
    FillCircle,
    StrokeCircle,
    Line,
    Triangle,
    Text,
    Image,
    PushClip,
    PushTransform,
    Pop
  } kind = Kind::FillRect;
  double v[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  uint32_t color = 0;
  uint32_t second = 0;
  int32_t weight = 400;
  int32_t align = 0;
  bool flag = false;
  NSImage *image = nil;
  NSAttributedString *text = nil;
};

CGColorRef cgColor(uint32_t color) {
  static CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  const CGFloat parts[4] = {((color >> 24) & 0xff) / 255.0, ((color >> 16) & 0xff) / 255.0,
                            ((color >> 8) & 0xff) / 255.0, (color & 0xff) / 255.0};
  return CGColorCreate(space, parts);
}

NSFontWeight fontWeight(int32_t weight) {
  if (weight <= 150) return NSFontWeightUltraLight;
  if (weight <= 250) return NSFontWeightThin;
  if (weight <= 350) return NSFontWeightLight;
  if (weight <= 450) return NSFontWeightRegular;
  if (weight <= 550) return NSFontWeightMedium;
  if (weight <= 650) return NSFontWeightSemibold;
  if (weight <= 750) return NSFontWeightBold;
  if (weight <= 850) return NSFontWeightHeavy;
  return NSFontWeightBlack;
}

NSFont *canvasFont(double size, int32_t weight) {
  return [NSFont monospacedDigitSystemFontOfSize:size weight:fontWeight(weight)];
}

NSAttributedString *attributed(const char *text, double size, int32_t weight, uint32_t color, double tracking) {
  NSDictionary *attributes = @{
    NSFontAttributeName : canvasFont(size, weight),
    NSKernAttributeName : @(tracking),
    NSForegroundColorAttributeName : [NSColor colorWithSRGBRed:((color >> 24) & 0xff) / 255.0
                                                         green:((color >> 16) & 0xff) / 255.0
                                                          blue:((color >> 8) & 0xff) / 255.0
                                                         alpha:(color & 0xff) / 255.0]
  };
  return [[NSAttributedString alloc] initWithString:toNSString(text) attributes:attributes];
}

void addRoundedRect(CGContextRef context, CGRect rect, CGFloat radius) {
  radius = std::min(radius, std::min(rect.size.width, rect.size.height) / 2);
  if (radius <= 0) {
    CGContextAddRect(context, rect);
    return;
  }
  CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, nullptr);
  CGContextAddPath(context, path);
  CGPathRelease(path);
}

int32_t modifierBitsOf(NSEventModifierFlags flags) {
  return ((flags & NSEventModifierFlagShift) != 0 ? PS_UI_MOD_SHIFT : 0) |
         ((flags & NSEventModifierFlagControl) != 0 ? PS_UI_MOD_CONTROL : 0) |
         ((flags & NSEventModifierFlagOption) != 0 ? PS_UI_MOD_ALT : 0) |
         ((flags & NSEventModifierFlagCommand) != 0 ? PS_UI_MOD_META : 0);
}

int32_t buttonOf(NSEvent *event) {
  switch (event.buttonNumber) {
  case 0:
    return PS_UI_BUTTON_PRIMARY;
  case 1:
    return PS_UI_BUTTON_SECONDARY;
  default:
    return PS_UI_BUTTON_MIDDLE;
  }
}

int32_t keyOf(NSEvent *event) {
  switch (event.keyCode) {
  case 36:
  case 76:
    return PS_UI_KEY_ENTER;
  case 48:
    return PS_UI_KEY_TAB;
  case 53:
    return PS_UI_KEY_ESCAPE;
  case 51:
    return PS_UI_KEY_BACKSPACE;
  case 117:
    return PS_UI_KEY_DELETE;
  case 123:
    return PS_UI_KEY_LEFT;
  case 124:
    return PS_UI_KEY_RIGHT;
  case 125:
    return PS_UI_KEY_DOWN;
  case 126:
    return PS_UI_KEY_UP;
  case 115:
    return PS_UI_KEY_HOME;
  case 119:
    return PS_UI_KEY_END;
  case 116:
    return PS_UI_KEY_PAGE_UP;
  case 121:
    return PS_UI_KEY_PAGE_DOWN;
  default:
    break;
  }
  const bool commandOrControl = (event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0;
  NSString *characters = commandOrControl ? event.charactersIgnoringModifiers : event.characters;
  if (characters.length == 0) {
    return 0;
  }
  const unichar first = [characters characterAtIndex:0];
  if (first >= 0xF700 && first <= 0xF8FF) {
    return 0; // a function key: not reported
  }
  UTF32Char code = first;
  if (CFStringIsSurrogateHighCharacter(first) && characters.length > 1) {
    code = CFStringGetLongCharacterForSurrogatePair(first, [characters characterAtIndex:1]);
  }
  return static_cast<int32_t>(code);
}

// The height, in units, of the strip at the top of a canvas under the title bar that moves the window when dragged.
constexpr CGFloat TitlebarStrip = 28;

} // namespace

@interface PSCanvasView : NSView
@property(nonatomic) uint64_t handle;
@property(nonatomic) uint64_t windowHandle;
@property(nonatomic) BOOL underTitlebar;
@property(nonatomic) int32_t cursorKind;
@end

namespace {

// A control on a canvas (ps_ui_canvas_place) and its frame in units.
struct PlacedControl {
  uint64_t widget = 0;
  NSRect units = NSZeroRect;
};

struct CanvasRecord {
  PSCanvasView *view = nil;
  std::vector<PlacedControl> placed;
  std::vector<CanvasCommand> pending;
  std::vector<CanvasCommand> shown;
  bool building = false;
  int32_t open = 0;
  bool resizePending = false;
  // The design size of ps_ui_canvas_set_design: the canvas is `designWidth` units wide (0 for none, a unit is then a
  // point) and should be `designHeight` units high, which a scaling resize keeps.
  double designWidth = 0;
  double designHeight = 0;
  double minHeight = 0;
  double maxHeight = 0;
  double minScale = 1;
  double maxScale = 1;
  bool liveScaling = false; // the live resize under way scales (a corner or a side), else it changes the height
  double liveStartWidth = 0; // the width of the content when that resize started
  double liveRoom = 0; // the points of height from the edge that resize keeps to the far edge of the screen, or 0
};

struct CanvasWorld {
  std::unordered_map<uint64_t, CanvasRecord> canvases;
  std::unordered_map<uint64_t, NSTimer *> timers;
  std::unordered_map<uint64_t, NSImage *> images;
  std::unordered_map<uint64_t, uint32_t> accents;
  std::unordered_map<std::string, double> widths; // ps_ui_canvas_text_width, keyed by size, weight and text
  std::list<std::string> widthOrder;
};

CanvasWorld &world() {
  static CanvasWorld instance;
  return instance;
}

CanvasRecord *canvasRecord(uint64_t handle) {
  if (!usable()) {
    return nullptr;
  }
  auto it = world().canvases.find(handle);
  return it != world().canvases.end() && it->second.view.window != nil ? &it->second : nullptr;
}

// The points of the view per unit of the canvas.
CGFloat scaleOf(const CanvasRecord &record) {
  const CGFloat width = record.view.bounds.size.width;
  return record.designWidth > 0 && width > 0 ? width / record.designWidth : 1;
}

CGFloat scaleOfView(PSCanvasView *view) {
  auto it = world().canvases.find(view.handle);
  return it != world().canvases.end() ? scaleOf(it->second) : 1;
}

// Gives the controls on the canvas their frames at its scale; one line of text is centred in its rectangle.
void layoutPlaced(CanvasRecord &record) {
  const CGFloat scale = scaleOf(record);
  for (const PlacedControl &placed : record.placed) {
    ControlInfo *info = controlInfo(placed.widget);
    if (info == nullptr || info->view == nil) {
      continue;
    }
    scalePlainTextField(placed.widget, scale);
    // Whole points, so the text is as sharp at 1.5 times as at 1.
    NSRect frame = NSMakeRect(std::round(placed.units.origin.x * scale), std::round(placed.units.origin.y * scale),
                              std::round(placed.units.size.width * scale),
                              std::round(placed.units.size.height * scale));
    if ([info->view isKindOfClass:[NSTextField class]]) {
      const CGFloat line = std::ceil(info->view.fittingSize.height);
      if (line > 0 && line < frame.size.height) {
        frame.origin.y += std::floor((frame.size.height - line) / 2);
        frame.size.height = line;
      }
    }
    info->view.frame = frame;
  }
}

// The height of the canvas in units: the design height while the view is as high as the scale makes it (a window is
// a whole number of points high, the design height times the scale mostly is not).
double unitHeightOf(const CanvasRecord &record) {
  const CGFloat scale = scaleOf(record);
  const CGFloat height = record.view.bounds.size.height;
  if (record.designWidth > 0 && std::abs(height - record.designHeight * scale) < 1) {
    return record.designHeight;
  }
  return height / scale;
}

// The canvas with a design size that is the content of `window`, or null.
CanvasRecord *designCanvasOf(NSWindow *window) {
  for (auto &[handle, record] : world().canvases) {
    if (record.designWidth > 0 && record.view.window == window) {
      return &record;
    }
  }
  return nullptr;
}

NSSize contentSizeOf(NSWindow *window, NSSize frameSize) {
  return [window contentRectForFrameRect:NSMakeRect(0, 0, frameSize.width, frameSize.height)].size;
}

NSSize frameSizeOf(NSWindow *window, NSSize contentSize) {
  return [window frameRectForContentRect:NSMakeRect(0, 0, contentSize.width, contentSize.height)].size;
}

CanvasRecord *building(uint64_t handle) {
  CanvasRecord *record = canvasRecord(handle);
  return record != nullptr && record->building ? record : nullptr;
}

bool add(uint64_t handle, CanvasCommand command) {
  CanvasRecord *record = building(handle);
  if (record == nullptr) {
    return false;
  }
  record->pending.push_back(std::move(command));
  return true;
}

// Queues a pointer, wheel or key event of a canvas; a move replaces a move of the same canvas the program has not
// taken yet.
void queueCanvasEvent(PendingEvent event) {
  State &s = state();
  if (event.kind == PS_UI_EVENT_POINTER_MOVE && !s.pending.empty() && s.pending.back().kind == event.kind &&
      s.pending.back().widget == event.widget) {
    s.pending.back() = event;
  } else {
    s.pending.push_back(event);
  }
  wakeEventLoop();
}

NSCursor *cursorFor(int32_t kind) {
  switch (kind) {
  case PS_UI_CURSOR_HAND:
    return NSCursor.pointingHandCursor;
  case PS_UI_CURSOR_RESIZE_UP_DOWN:
    return NSCursor.resizeUpDownCursor;
  case PS_UI_CURSOR_RESIZE_LEFT_RIGHT:
    return NSCursor.resizeLeftRightCursor;
  case PS_UI_CURSOR_TEXT:
    return NSCursor.IBeamCursor;
  default:
    return NSCursor.arrowCursor;
  }
}

void drawImage(CGContextRef context, NSImage *image, CGRect rect, CGFloat radius, CGFloat opacity) {
  const NSSize size = image.size;
  if (size.width <= 0 || size.height <= 0 || rect.size.width <= 0 || rect.size.height <= 0) {
    return;
  }
  // Fill the rectangle, cropping the middle of the image when the shapes differ.
  const CGFloat scale = std::max(rect.size.width / size.width, rect.size.height / size.height);
  const CGFloat sourceWidth = rect.size.width / scale;
  const CGFloat sourceHeight = rect.size.height / scale;
  const NSRect source = NSMakeRect((size.width - sourceWidth) / 2, (size.height - sourceHeight) / 2, sourceWidth,
                                   sourceHeight);
  CGContextSaveGState(context);
  addRoundedRect(context, rect, radius);
  CGContextClip(context);
  [image drawInRect:NSRectFromCGRect(rect)
           fromRect:source
          operation:NSCompositingOperationSourceOver
           fraction:opacity
     respectFlipped:YES
              hints:@{NSImageHintInterpolation : @(NSImageInterpolationHigh)}];
  CGContextRestoreGState(context);
}

// Draws a frame. `scale` is the points per unit the context is already scaled by: a shadow's blur and offset are
// the one thing Core Graphics does not scale with it.
void drawCommands(CGContextRef context, const std::vector<CanvasCommand> &commands, CGFloat scale) {
  int32_t depth = 0;
  for (const CanvasCommand &c : commands) {
    const double *v = c.v;
    switch (c.kind) {
    case CanvasCommand::Kind::FillRect: {
      CGColorRef color = cgColor(c.color);
      CGContextSetFillColorWithColor(context, color);
      CGColorRelease(color);
      addRoundedRect(context, CGRectMake(v[0], v[1], v[2], v[3]), v[4]);
      CGContextFillPath(context);
      break;
    }
    case CanvasCommand::Kind::StrokeRect: {
      CGColorRef color = cgColor(c.color);
      CGContextSetStrokeColorWithColor(context, color);
      CGColorRelease(color);
      CGContextSetLineWidth(context, v[5]);
      addRoundedRect(context, CGRectMake(v[0], v[1], v[2], v[3]), v[4]);
      CGContextStrokePath(context);
      break;
    }
    case CanvasCommand::Kind::Gradient: {
      CGColorRef from = cgColor(c.color);
      CGColorRef to = cgColor(c.second);
      const void *colors[2] = {from, to};
      CFArrayRef array = CFArrayCreate(nullptr, colors, 2, &kCFTypeArrayCallBacks);
      CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
      CGGradientRef gradient = CGGradientCreateWithColors(space, array, nullptr);
      CGContextSaveGState(context);
      addRoundedRect(context, CGRectMake(v[0], v[1], v[2], v[3]), v[4]);
      CGContextClip(context);
      const CGPoint start = CGPointMake(v[0], v[1]);
      const CGPoint end = c.flag ? CGPointMake(v[0], v[1] + v[3]) : CGPointMake(v[0] + v[2], v[1]);
      CGContextDrawLinearGradient(context, gradient, start, end, 0);
      CGContextRestoreGState(context);
      CGGradientRelease(gradient);
      CGColorSpaceRelease(space);
      CFRelease(array);
      CGColorRelease(from);
      CGColorRelease(to);
      break;
    }
    case CanvasCommand::Kind::Shadow: {
      CGColorRef color = cgColor(c.color);
      CGContextSaveGState(context);
      // Shadow offsets are in the unflipped base space: a negative height moves the shadow down on screen.
      CGContextSetShadowWithColor(context, CGSizeMake(0, -v[6] * scale), v[5] * scale, color);
      CGContextSetFillColorWithColor(context, color);
      addRoundedRect(context, CGRectMake(v[0], v[1], v[2], v[3]), v[4]);
      CGContextFillPath(context);
      CGContextRestoreGState(context);
      CGColorRelease(color);
      break;
    }
    case CanvasCommand::Kind::FillCircle: {
      CGColorRef color = cgColor(c.color);
      CGContextSetFillColorWithColor(context, color);
      CGColorRelease(color);
      CGContextFillEllipseInRect(context, CGRectMake(v[0] - v[2], v[1] - v[2], v[2] * 2, v[2] * 2));
      break;
    }
    case CanvasCommand::Kind::StrokeCircle: {
      CGColorRef color = cgColor(c.color);
      CGContextSetStrokeColorWithColor(context, color);
      CGColorRelease(color);
      CGContextSetLineWidth(context, v[3]);
      CGContextStrokeEllipseInRect(context, CGRectMake(v[0] - v[2], v[1] - v[2], v[2] * 2, v[2] * 2));
      break;
    }
    case CanvasCommand::Kind::Line: {
      CGColorRef color = cgColor(c.color);
      CGContextSetStrokeColorWithColor(context, color);
      CGColorRelease(color);
      CGContextSetLineWidth(context, v[4]);
      CGContextSetLineCap(context, kCGLineCapRound);
      CGContextMoveToPoint(context, v[0], v[1]);
      CGContextAddLineToPoint(context, v[2], v[3]);
      CGContextStrokePath(context);
      break;
    }
    case CanvasCommand::Kind::Triangle: {
      CGColorRef color = cgColor(c.color);
      CGContextSetFillColorWithColor(context, color);
      CGColorRelease(color);
      CGContextMoveToPoint(context, v[0], v[1]);
      CGContextAddLineToPoint(context, v[2], v[3]);
      CGContextAddLineToPoint(context, v[4], v[5]);
      CGContextClosePath(context);
      CGContextFillPath(context);
      break;
    }
    case CanvasCommand::Kind::Text: {
      if (c.text == nil) {
        break;
      }
      CGFloat x = v[0];
      if (c.align != PS_UI_ALIGN_LEFT) {
        // The kern also follows the last letter; it is not part of the text's width.
        const CGFloat width = c.text.size.width - v[3];
        x -= c.align == PS_UI_ALIGN_CENTER ? width / 2 : width;
      }
      // Without NSStringDrawingUsesLineFragmentOrigin the point is the baseline of the line.
      [c.text drawWithRect:NSMakeRect(x, v[1], 0, 0) options:0 context:nil];
      break;
    }
    case CanvasCommand::Kind::Image:
      if (c.image != nil) {
        drawImage(context, c.image, CGRectMake(v[0], v[1], v[2], v[3]), v[4], v[5]);
      }
      break;
    case CanvasCommand::Kind::PushClip:
      CGContextSaveGState(context);
      ++depth;
      addRoundedRect(context, CGRectMake(v[0], v[1], v[2], v[3]), v[4]);
      CGContextClip(context);
      break;
    case CanvasCommand::Kind::PushTransform:
      CGContextSaveGState(context);
      ++depth;
      CGContextTranslateCTM(context, v[0], v[1]);
      CGContextRotateCTM(context, v[2]);
      break;
    case CanvasCommand::Kind::Pop:
      if (depth > 0) {
        CGContextRestoreGState(context);
        --depth;
      }
      break;
    }
  }
  while (depth-- > 0) {
    CGContextRestoreGState(context);
  }
}

} // namespace

@implementation PSCanvasView {
  NSTrackingArea *_tracking;
  BOOL _dragging;
}

- (BOOL)isFlipped {
  return YES;
}

- (BOOL)isOpaque {
  return NO;
}

- (BOOL)acceptsFirstResponder {
  return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
  return YES;
}

- (BOOL)mouseDownCanMoveWindow {
  return NO;
}

- (void)drawRect:(NSRect)dirty {
  auto it = world().canvases.find(self.handle);
  if (it == world().canvases.end()) {
    return;
  }
  CGContextRef context = NSGraphicsContext.currentContext.CGContext;
  const CGFloat scale = scaleOf(it->second);
  CGContextSaveGState(context);
  CGContextScaleCTM(context, scale, scale);
  drawCommands(context, it->second.shown, scale);
  CGContextRestoreGState(context);
}

- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  if (_tracking != nil) {
    [self removeTrackingArea:_tracking];
  }
  _tracking = [[NSTrackingArea alloc]
      initWithRect:NSZeroRect
           options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways |
                   NSTrackingInVisibleRect | NSTrackingCursorUpdate
             owner:self
          userInfo:nil];
  [self addTrackingArea:_tracking];
}

- (void)cursorUpdate:(NSEvent *)event {
  [cursorFor(self.cursorKind) set];
}

- (void)setFrameSize:(NSSize)size {
  const NSSize old = self.frame.size;
  [super setFrameSize:size];
  if (NSEqualSizes(old, size)) {
    return;
  }
  auto it = world().canvases.find(self.handle);
  if (it != world().canvases.end()) {
    layoutPlaced(it->second);
  }
  if (it == world().canvases.end() || it->second.resizePending) {
    return;
  }
  it->second.resizePending = true;
  PendingEvent event;
  event.kind = PS_UI_EVENT_CANVAS_RESIZE;
  event.window = self.windowHandle;
  event.widget = self.handle;
  queueCanvasEvent(event);
}

- (PendingEvent)pointer:(int32_t)kind from:(NSEvent *)event {
  const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
  const CGFloat scale = scaleOfView(self);
  PendingEvent pending;
  pending.kind = kind;
  pending.window = self.windowHandle;
  pending.widget = self.handle;
  pending.x = static_cast<int32_t>(std::lround(point.x / scale));
  pending.y = static_cast<int32_t>(std::lround(point.y / scale));
  pending.modifiers = modifierBitsOf(event.modifierFlags);
  pending.button = PS_UI_BUTTON_NONE;
  return pending;
}

- (BOOL)inTitlebarStrip:(NSEvent *)event {
  const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
  return self.underTitlebar && point.y / scaleOfView(self) < TitlebarStrip;
}

- (void)pressed:(NSEvent *)event {
  [self.window makeFirstResponder:self];
  PendingEvent pending = [self pointer:PS_UI_EVENT_MOUSE_DOWN from:event];
  pending.button = buttonOf(event);
  pending.clickCount = static_cast<int32_t>(event.clickCount);
  _dragging = YES;
  queueCanvasEvent(pending);
}

- (void)released:(NSEvent *)event {
  PendingEvent pending = [self pointer:PS_UI_EVENT_MOUSE_UP from:event];
  pending.button = buttonOf(event);
  pending.clickCount = static_cast<int32_t>(event.clickCount);
  _dragging = NO;
  queueCanvasEvent(pending);
}

- (void)mouseDown:(NSEvent *)event {
  if ([self inTitlebarStrip:event] && event.clickCount < 2) {
    // The program draws the title, the window moves as with a real title bar. It still sees the press, so a
    // button it draws there works; the release comes when the drag ends.
    [self pressed:event];
    [self.window performWindowDragWithEvent:event];
    [self released:event];
    return;
  }
  if ([self inTitlebarStrip:event] && event.clickCount == 2) {
    [self.window performZoom:nil];
    return;
  }
  [self pressed:event];
}

- (void)rightMouseDown:(NSEvent *)event {
  [self pressed:event];
}

- (void)otherMouseDown:(NSEvent *)event {
  [self pressed:event];
}

- (void)mouseUp:(NSEvent *)event {
  [self released:event];
}

- (void)rightMouseUp:(NSEvent *)event {
  [self released:event];
}

- (void)otherMouseUp:(NSEvent *)event {
  [self released:event];
}

- (void)moved:(NSEvent *)event pressed:(BOOL)pressed {
  PendingEvent pending = [self pointer:PS_UI_EVENT_POINTER_MOVE from:event];
  if (pressed) {
    pending.button = buttonOf(event);
  }
  queueCanvasEvent(pending);
}

- (void)mouseMoved:(NSEvent *)event {
  [cursorFor(self.cursorKind) set];
  [self moved:event pressed:NO];
}

- (void)mouseDragged:(NSEvent *)event {
  [self moved:event pressed:YES];
}

- (void)rightMouseDragged:(NSEvent *)event {
  [self moved:event pressed:YES];
}

- (void)mouseExited:(NSEvent *)event {
  if (_dragging) {
    return;
  }
  queueCanvasEvent([self pointer:PS_UI_EVENT_POINTER_LEAVE from:event]);
}

- (void)scrollWheel:(NSEvent *)event {
  PendingEvent pending = [self pointer:PS_UI_EVENT_SCROLL from:event];
  // A line of an old wheel is about three lines of text.
  const CGFloat factor = (event.hasPreciseScrollingDeltas ? 1.0 : 16.0) / scaleOfView(self);
  pending.scrollX = -event.scrollingDeltaX * factor;
  pending.scrollY = -event.scrollingDeltaY * factor;
  State &s = state();
  if (!s.pending.empty() && s.pending.back().kind == PS_UI_EVENT_SCROLL && s.pending.back().widget == self.handle) {
    s.pending.back().scrollX += pending.scrollX;
    s.pending.back().scrollY += pending.scrollY;
    s.pending.back().x = pending.x;
    s.pending.back().y = pending.y;
    return;
  }
  queueCanvasEvent(pending);
}

- (void)keyDown:(NSEvent *)event {
  const int32_t key = keyOf(event);
  if (key == 0) {
    [super keyDown:event];
    return;
  }
  PendingEvent pending;
  pending.kind = PS_UI_EVENT_KEY_DOWN;
  pending.window = self.windowHandle;
  pending.widget = self.handle;
  pending.key = key;
  pending.modifiers = modifierBitsOf(event.modifierFlags);
  pending.repeat = event.ARepeat;
  queueCanvasEvent(pending);
}

@end

extern "C" {

} // extern "C"

namespace primec::ui::appkit::detail {

// The mouse is this near the left or right edge of the window when a resize that scales starts: the corners and the
// sides. A resize from the middle of the top or bottom edge changes the height in units instead.
constexpr CGFloat ScalingEdgeBand = 24;

// The points of height the content of `window` can have before the edge a resize moves (the bottom one when it keeps
// the top one) leaves the screen; 0 when there is no screen to ask.
double roomOf(NSWindow *window, bool keepsTop) {
  NSScreen *screen = window.screen != nil ? window.screen : NSScreen.mainScreen;
  if (screen == nil) {
    return 0;
  }
  const NSRect frame = window.frame;
  const NSRect visible = screen.visibleFrame;
  const CGFloat room = keepsTop ? NSMaxY(frame) - NSMinY(visible) : NSMaxY(visible) - NSMinY(frame);
  return std::max<CGFloat>(0, contentSizeOf(window, NSMakeSize(frame.size.width, room)).height);
}

void dropCanvasOfWindow(uint64_t window) {
  for (auto it = world().canvases.begin(); it != world().canvases.end();) {
    if (it->second.view.windowHandle != window) {
      ++it;
      continue;
    }
    for (const PlacedControl &placed : it->second.placed) {
      if (ControlInfo *info = controlInfo(placed.widget)) {
        [info->view removeFromSuperview];
        info->ownerWindow = 0;
      }
    }
    it = world().canvases.erase(it);
  }
}

void canvasLiveResizeStarted(NSWindow *window) {
  CanvasRecord *record = designCanvasOf(window);
  if (record == nullptr) {
    return;
  }
  // Where the press that started the resize is; the pointer itself, when the resize did not start from a press on
  // this window.
  NSPoint mouse = [window convertPointFromScreen:NSEvent.mouseLocation];
  NSEvent *event = NSApp.currentEvent;
  if (event != nil && event.window == window &&
      (event.type == NSEventTypeLeftMouseDown || event.type == NSEventTypeLeftMouseDragged)) {
    mouse = event.locationInWindow;
  }
  const NSRect frame = window.frame;
  record->liveScaling = mouse.x < ScalingEdgeBand || mouse.x > frame.size.width - ScalingEdgeBand;
  record->liveStartWidth = contentSizeOf(window, frame.size).width;
  // A press in the lower half moves the bottom edge and keeps the top one, and the other way around.
  record->liveRoom = roomOf(window, mouse.y < frame.size.height / 2);
}

NSSize canvasConstrainResize(NSWindow *window, NSSize frameSize) {
  CanvasRecord *record = designCanvasOf(window);
  if (record == nullptr) {
    return frameSize;
  }
  const NSSize proposed = contentSizeOf(window, frameSize);
  const NSSize current = contentSizeOf(window, window.frame.size);
  bool scaling = std::abs(proposed.width - current.width) >= 0.5;
  if (window.inLiveResize) {
    // A resize that asks for another width scales, wherever it started: the top and bottom edges never do.
    record->liveScaling = record->liveScaling || std::abs(proposed.width - record->liveStartWidth) >= 0.5;
    scaling = record->liveScaling;
  }
  NSSize next = current;
  if (scaling) {
    double scale = std::clamp(proposed.width / record->designWidth, record->minScale, record->maxScale);
    double height = record->designHeight;
    const double room = window.inLiveResize ? record->liveRoom : roomOf(window, true);
    if (room > 0 && height * scale > room) {
      // The window does not grow past the edge of the screen: the canvas gets lower in units first (the design
      // height stays the one to come back to), and at its least height the scale stops.
      scale = std::min(scale, std::max(record->minScale, room / record->minHeight));
      height = std::clamp(room / scale, record->minHeight, record->designHeight);
    }
    next = NSMakeSize(std::round(record->designWidth * scale), std::round(height * scale));
  } else {
    const double scale = current.width / record->designWidth;
    const double height = std::clamp(proposed.height / scale, record->minHeight, record->maxHeight);
    record->designHeight = height;
    next.height = std::round(height * scale);
  }
  return frameSizeOf(window, next);
}

bool canvasStandardFrame(NSWindow *window, NSRect available, NSRect *standard) {
  CanvasRecord *record = designCanvasOf(window);
  if (record == nullptr) {
    return false;
  }
  // Zooming keeps the scale and makes the canvas as high as its limit and the screen allow.
  const NSRect frame = window.frame;
  const NSSize content = contentSizeOf(window, frame.size);
  const double scale = content.width / record->designWidth;
  const CGFloat chrome = frame.size.height - content.height;
  const double height = std::clamp((available.size.height - chrome) / scale, record->minHeight, record->maxHeight);
  NSRect next = frame;
  next.size.height = std::round(height * scale) + chrome;
  next.origin.y = std::max(NSMinY(available), NSMaxY(frame) - next.size.height);
  *standard = next;
  return true;
}

void canvasFrameChanged(NSWindow *window) {
  // A change of height that did not come through canvasConstrainResize (a zoom, a frame the program or the system
  // set) is the design height from then on.
  CanvasRecord *record = designCanvasOf(window);
  if (record == nullptr || window.inLiveResize) {
    return;
  }
  const double scale = scaleOf(*record);
  const double height = record->view.bounds.size.height;
  if (std::abs(height - record->designHeight * scale) >= 1) {
    record->designHeight = std::clamp(height / scale, record->minHeight, record->maxHeight);
  }
}

} // namespace primec::ui::appkit::detail

extern "C" {

uint64_t ps_ui_canvas_create(uint64_t window, bool underTitlebar) {
  requireOwnerThread("ps_ui_canvas_create");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return 0;
  }
  for (const auto &[handle, record] : world().canvases) {
    if (record.view.window == w) {
      return handle;
    }
  }
  const uint64_t handle = state().nextHandle++;
  if (underTitlebar) {
    w.styleMask |= NSWindowStyleMaskFullSizeContentView;
    w.titlebarAppearsTransparent = YES;
    w.titleVisibility = NSWindowTitleHidden;
  }
  w.tabbingMode = NSWindowTabbingModeDisallowed;
  PSCanvasView *view = [[PSCanvasView alloc] initWithFrame:NSMakeRect(0, 0, w.contentView.bounds.size.width,
                                                                      w.contentView.bounds.size.height)];
  view.handle = handle;
  view.windowHandle = window;
  view.underTitlebar = underTitlebar;
  view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  tag(view, handle);
  CanvasRecord record;
  record.view = view;
  world().canvases[handle] = record;
  w.contentView = view;
  [w makeFirstResponder:view];
  return handle;
}

double ps_ui_canvas_width(uint64_t canvas) {
  requireOwnerThread("ps_ui_canvas_width");
  CanvasRecord *record = canvasRecord(canvas);
  if (record == nullptr) {
    return 0;
  }
  record->resizePending = false;
  return record->designWidth > 0 ? record->designWidth : record->view.bounds.size.width;
}

double ps_ui_canvas_height(uint64_t canvas) {
  requireOwnerThread("ps_ui_canvas_height");
  CanvasRecord *record = canvasRecord(canvas);
  if (record == nullptr) {
    return 0;
  }
  record->resizePending = false;
  return unitHeightOf(*record);
}

bool ps_ui_canvas_set_design(uint64_t canvas, double width, double height, double minHeight, double maxHeight,
                             double minScale, double maxScale) {
  requireOwnerThread("ps_ui_canvas_set_design");
  CanvasRecord *record = canvasRecord(canvas);
  if (record == nullptr || !(width >= 1) || !(minHeight >= 1) || !(maxHeight >= minHeight) || !(minScale > 0) ||
      !(maxScale >= minScale) || std::isnan(height)) {
    return false;
  }
  NSWindow *w = record->view.window;
  // The scale is the one the window has: the width a user (or the window's saved frame) gave it.
  const NSRect frame = w.frame;
  const NSSize content = contentSizeOf(w, frame.size);
  const double scale = std::clamp(content.width / width, minScale, maxScale);
  record->designWidth = width;
  record->designHeight = std::clamp(height, minHeight, maxHeight);
  record->minHeight = minHeight;
  record->maxHeight = maxHeight;
  record->minScale = minScale;
  record->maxScale = maxScale;
  w.contentMinSize = NSMakeSize(std::ceil(width * minScale), std::ceil(minHeight * minScale));
  w.contentMaxSize = NSMakeSize(std::floor(width * maxScale), std::floor(maxHeight * maxScale));
  // A scaled design has no full-screen form: the green button zooms to the tallest fit instead.
  w.collectionBehavior = (w.collectionBehavior & ~NSWindowCollectionBehaviorFullScreenPrimary) |
                         NSWindowCollectionBehaviorFullScreenNone;
  NSRect next = frame;
  next.size = frameSizeOf(w, NSMakeSize(std::round(width * scale), std::round(record->designHeight * scale)));
  next.origin.y = NSMaxY(frame) - next.size.height;
  if (!NSEqualRects(next, frame)) {
    [w setFrame:next display:YES animate:w.visible];
  }
  record->view.needsDisplay = YES;
  return true;
}

bool ps_ui_canvas_begin(uint64_t canvas) {
  requireOwnerThread("ps_ui_canvas_begin");
  CanvasRecord *record = canvasRecord(canvas);
  if (record == nullptr) {
    return false;
  }
  record->building = true;
  record->open = 0;
  record->pending.clear();
  return true;
}

bool ps_ui_canvas_end(uint64_t canvas) {
  requireOwnerThread("ps_ui_canvas_end");
  CanvasRecord *record = building(canvas);
  if (record == nullptr) {
    return false;
  }
  record->building = false;
  record->shown.swap(record->pending);
  record->pending.clear();
  record->view.needsDisplay = YES;
  return true;
}

bool ps_ui_canvas_fill_rect(uint64_t canvas, double x, double y, double width, double height, double radius,
                            uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::FillRect;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_stroke_rect(uint64_t canvas, double x, double y, double width, double height, double radius,
                              double lineWidth, uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::StrokeRect;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius, c.v[5] = lineWidth;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_fill_gradient(uint64_t canvas, double x, double y, double width, double height, double radius,
                                uint64_t from, uint64_t to, bool vertical) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Gradient;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius;
  c.color = static_cast<uint32_t>(from);
  c.second = static_cast<uint32_t>(to);
  c.flag = vertical;
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_shadow(uint64_t canvas, double x, double y, double width, double height, double radius, double blur,
                         double offsetY, uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Shadow;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius, c.v[5] = blur, c.v[6] = offsetY;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_fill_circle(uint64_t canvas, double cx, double cy, double radius, uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::FillCircle;
  c.v[0] = cx, c.v[1] = cy, c.v[2] = radius;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_stroke_circle(uint64_t canvas, double cx, double cy, double radius, double lineWidth,
                                uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::StrokeCircle;
  c.v[0] = cx, c.v[1] = cy, c.v[2] = radius, c.v[3] = lineWidth;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_line(uint64_t canvas, double x1, double y1, double x2, double y2, double lineWidth,
                       uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Line;
  c.v[0] = x1, c.v[1] = y1, c.v[2] = x2, c.v[3] = y2, c.v[4] = lineWidth;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_fill_triangle(uint64_t canvas, double x1, double y1, double x2, double y2, double x3, double y3,
                                uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Triangle;
  c.v[0] = x1, c.v[1] = y1, c.v[2] = x2, c.v[3] = y2, c.v[4] = x3, c.v[5] = y3;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_text(uint64_t canvas, double x, double y, double size, int32_t weight, uint64_t color, int32_t align,
                       double tracking, const char *text) {
  if (building(canvas) == nullptr || text == nullptr || *text == '\0' || size <= 0) {
    return building(canvas) != nullptr;
  }
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Text;
  c.v[0] = x, c.v[1] = y, c.v[2] = size, c.v[3] = tracking;
  c.weight = weight;
  c.align = align;
  c.color = static_cast<uint32_t>(color);
  c.text = attributed(text, size, weight, c.color, tracking);
  return add(canvas, std::move(c));
}

double ps_ui_canvas_text_width(uint64_t canvas, double size, int32_t weight, double tracking, const char *text) {
  if (canvasRecord(canvas) == nullptr || text == nullptr || *text == '\0' || size <= 0) {
    return 0;
  }
  CanvasWorld &w = world();
  std::string key = std::to_string(size) + "/" + std::to_string(weight) + "/" + std::to_string(tracking) + "/" + text;
  auto it = w.widths.find(key);
  if (it != w.widths.end()) {
    return it->second;
  }
  const double width = attributed(text, size, weight, 0xffffffff, tracking).size.width - tracking;
  w.widths[key] = width;
  w.widthOrder.push_back(key);
  if (w.widthOrder.size() > 4096) {
    w.widths.erase(w.widthOrder.front());
    w.widthOrder.pop_front();
  }
  return width;
}

bool ps_ui_canvas_image(uint64_t canvas, uint64_t image, double x, double y, double width, double height,
                        double radius, double opacity) {
  auto it = world().images.find(image);
  if (it == world().images.end()) {
    return false;
  }
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Image;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius, c.v[5] = opacity;
  c.image = it->second;
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_push_clip(uint64_t canvas, double x, double y, double width, double height, double radius) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::PushClip;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius;
  if (!add(canvas, std::move(c))) {
    return false;
  }
  ++building(canvas)->open;
  return true;
}

bool ps_ui_canvas_push_transform(uint64_t canvas, double dx, double dy, double angle) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::PushTransform;
  c.v[0] = dx, c.v[1] = dy, c.v[2] = angle;
  if (!add(canvas, std::move(c))) {
    return false;
  }
  ++building(canvas)->open;
  return true;
}

bool ps_ui_canvas_pop(uint64_t canvas) {
  CanvasRecord *record = building(canvas);
  if (record == nullptr || record->open == 0) {
    return false;
  }
  --record->open;
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Pop;
  record->pending.push_back(std::move(c));
  return true;
}

bool ps_ui_canvas_set_cursor(uint64_t canvas, int32_t cursor) {
  requireOwnerThread("ps_ui_canvas_set_cursor");
  CanvasRecord *record = canvasRecord(canvas);
  if (record == nullptr || cursor < PS_UI_CURSOR_ARROW || cursor > PS_UI_CURSOR_TEXT) {
    return false;
  }
  if (record->view.cursorKind != cursor) {
    record->view.cursorKind = cursor;
    [cursorFor(cursor) set];
  }
  return true;
}

bool ps_ui_canvas_focus(uint64_t canvas) {
  requireOwnerThread("ps_ui_canvas_focus");
  CanvasRecord *record = canvasRecord(canvas);
  return record != nullptr && [record->view.window makeFirstResponder:record->view];
}

double ps_ui_canvas_scale(uint64_t canvas) {
  requireOwnerThread("ps_ui_canvas_scale");
  CanvasRecord *record = canvasRecord(canvas);
  return record != nullptr ? scaleOf(*record) : 0;
}

bool ps_ui_canvas_place(uint64_t canvas, uint64_t widget, double x, double y, double width, double height) {
  requireOwnerThread("ps_ui_canvas_place");
  CanvasRecord *record = canvasRecord(canvas);
  ControlInfo *info = record != nullptr ? controlInfo(widget) : nullptr;
  if (info == nullptr || info->view == nil || info->parent != 0 ||
      (info->view.superview != nil && info->view.superview != record->view)) {
    return false;
  }
  auto at = std::find_if(record->placed.begin(), record->placed.end(),
                         [widget](const PlacedControl &placed) { return placed.widget == widget; });
  if (!(width > 0) || !(height > 0)) {
    if (at != record->placed.end()) {
      record->placed.erase(at);
    }
    if (info->view.window != nil && info->view.window.firstResponder == info->view) {
      [info->view.window makeFirstResponder:record->view];
    }
    [info->view removeFromSuperview];
    info->ownerWindow = 0;
    [record->view.window recalculateKeyViewLoop];
    return true;
  }
  if (at == record->placed.end()) {
    record->placed.push_back(PlacedControl{widget, NSZeroRect});
    at = std::prev(record->placed.end());
  }
  at->units = NSMakeRect(x, y, width, height);
  if (info->view.superview != record->view) {
    info->view.translatesAutoresizingMaskIntoConstraints = YES;
    info->view.autoresizingMask = NSViewNotSizable;
    [record->view addSubview:info->view];
    info->ownerWindow = record->view.windowHandle;
    // Tab walks the fields in reading order.
    layoutPlaced(*record);
    [record->view.window recalculateKeyViewLoop];
  }
  layoutPlaced(*record);
  return true;
}

bool ps_ui_open_url(const char *url) {
  requireOwnerThread("ps_ui_open_url");
  NSURL *target = usable() && url != nullptr ? [NSURL URLWithString:toNSString(url)] : nil;
  if (target == nil || !([target.scheme isEqualToString:@"http"] || [target.scheme isEqualToString:@"https"])) {
    return false;
  }
  return [NSWorkspace.sharedWorkspace openURL:target];
}

double ps_ui_event_scroll_x(void) {
  requireOwnerThread("ps_ui_event_scroll_x");
  const State &s = state();
  return usable() && s.current.kind == PS_UI_EVENT_SCROLL ? s.current.scrollX : 0;
}

double ps_ui_event_scroll_y(void) {
  requireOwnerThread("ps_ui_event_scroll_y");
  const State &s = state();
  return usable() && s.current.kind == PS_UI_EVENT_SCROLL ? s.current.scrollY : 0;
}

bool ps_ui_window_set_content_size(uint64_t window, int32_t width, int32_t height) {
  requireOwnerThread("ps_ui_window_set_content_size");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || width < 0 || height < 0) {
    return false;
  }
  const NSRect frame = w.frame;
  NSRect content = [w contentRectForFrameRect:frame];
  content.size = NSMakeSize(width, height);
  NSRect next = [w frameRectForContentRect:content];
  next.origin.x = frame.origin.x;
  next.origin.y = NSMaxY(frame) - next.size.height;
  [w setFrame:next display:YES animate:w.visible];
  return true;
}

bool ps_ui_window_set_size_limits(uint64_t window, int32_t minWidth, int32_t minHeight, int32_t maxWidth,
                                  int32_t maxHeight) {
  requireOwnerThread("ps_ui_window_set_size_limits");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || minWidth < 0 || minHeight < 0 || maxWidth < minWidth || maxHeight < minHeight) {
    return false;
  }
  w.contentMinSize = NSMakeSize(minWidth, minHeight);
  w.contentMaxSize = NSMakeSize(maxWidth, maxHeight);
  return true;
}

uint64_t ps_ui_timer_start(int32_t intervalMs) {
  requireOwnerThread("ps_ui_timer_start");
  if (!usable() || intervalMs < 1) {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  NSTimer *timer = [NSTimer timerWithTimeInterval:intervalMs / 1000.0
                                          repeats:YES
                                            block:^(NSTimer *) {
                                              State &s = state();
                                              for (const PendingEvent &event : s.pending) {
                                                if (event.kind == PS_UI_EVENT_TIMER && event.widget == handle) {
                                                  return;
                                                }
                                              }
                                              PendingEvent event;
                                              event.kind = PS_UI_EVENT_TIMER;
                                              event.widget = handle;
                                              s.pending.push_back(event);
                                              wakeEventLoop();
                                            }];
  timer.tolerance = intervalMs / 10000.0;
  [NSRunLoop.mainRunLoop addTimer:timer forMode:NSDefaultRunLoopMode];
  world().timers[handle] = timer;
  return handle;
}

bool ps_ui_timer_stop(uint64_t timer) {
  requireOwnerThread("ps_ui_timer_stop");
  auto it = world().timers.find(timer);
  if (!usable() || it == world().timers.end()) {
    return false;
  }
  [it->second invalidate];
  world().timers.erase(it);
  return true;
}

double ps_ui_clock_ms(void) { return CACurrentMediaTime() * 1000.0; }

uint64_t ps_ui_image_load(const char *path) {
  requireOwnerThread("ps_ui_image_load");
  if (!usable() || path == nullptr || *path == '\0') {
    return 0;
  }
  NSImage *image = [[NSImage alloc] initWithContentsOfFile:toNSString(path)];
  if (image == nil || !image.valid) {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  world().images[handle] = image;
  return handle;
}

bool ps_ui_image_free(uint64_t image) {
  requireOwnerThread("ps_ui_image_free");
  world().accents.erase(image);
  return usable() && world().images.erase(image) > 0;
}

uint64_t ps_ui_image_accent(uint64_t image) {
  requireOwnerThread("ps_ui_image_accent");
  auto it = world().images.find(image);
  if (!usable() || it == world().images.end()) {
    return 0;
  }
  auto known = world().accents.find(image);
  if (known != world().accents.end()) {
    return known->second;
  }
  // Draw the image small and keep the hue most of its saturated, bright pixels share; the accent is their average.
  constexpr int Side = 24;
  NSBitmapImageRep *bitmap = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                                                     pixelsWide:Side
                                                                     pixelsHigh:Side
                                                                  bitsPerSample:8
                                                                samplesPerPixel:4
                                                                       hasAlpha:YES
                                                                       isPlanar:NO
                                                                 colorSpaceName:NSDeviceRGBColorSpace
                                                                    bytesPerRow:Side * 4
                                                                   bitsPerPixel:32];
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap];
  [it->second drawInRect:NSMakeRect(0, 0, Side, Side)];
  [NSGraphicsContext restoreGraphicsState];
  double weight[12] = {0};
  double sum[12][3] = {{0}};
  double allWeight = 0;
  double all[3] = {0, 0, 0};
  const unsigned char *pixels = bitmap.bitmapData;
  for (int i = 0; i < Side * Side; ++i) {
    const double r = pixels[i * 4] / 255.0, g = pixels[i * 4 + 1] / 255.0, b = pixels[i * 4 + 2] / 255.0;
    const double maxC = std::max({r, g, b}), minC = std::min({r, g, b});
    const double saturation = maxC > 0 ? (maxC - minC) / maxC : 0;
    double hue = 0;
    if (maxC > minC) {
      if (maxC == r) {
        hue = std::fmod((g - b) / (maxC - minC), 6.0);
      } else if (maxC == g) {
        hue = (b - r) / (maxC - minC) + 2;
      } else {
        hue = (r - g) / (maxC - minC) + 4;
      }
      if (hue < 0) {
        hue += 6;
      }
    }
    const int bucket = std::clamp(static_cast<int>(hue * 2), 0, 11);
    const double w = saturation * saturation * maxC + 0.001;
    weight[bucket] += w;
    sum[bucket][0] += r * w, sum[bucket][1] += g * w, sum[bucket][2] += b * w;
    allWeight += 1;
    all[0] += r, all[1] += g, all[2] += b;
  }
  int best = 0;
  for (int i = 1; i < 12; ++i) {
    if (weight[i] > weight[best]) {
      best = i;
    }
  }
  double r = 0.5, g = 0.5, b = 0.5;
  if (weight[best] > 0.05 * Side * Side * 0.1) {
    r = sum[best][0] / weight[best], g = sum[best][1] / weight[best], b = sum[best][2] / weight[best];
  } else if (allWeight > 0) {
    r = all[0] / allWeight, g = all[1] / allWeight, b = all[2] / allWeight;
  }
  auto channel = [](double v) { return static_cast<uint32_t>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5); };
  const uint32_t accent = (channel(r) << 24) | (channel(g) << 16) | (channel(b) << 8) | 0xff;
  world().accents[image] = accent;
  return accent;
}

const char *ps_ui_data_folder(void) {
  requireOwnerThread("ps_ui_data_folder");
  State &s = state();
  s.returnedText.clear();
  if (!usable()) {
    return s.returnedText.c_str();
  }
  // PS_UI_DATA_DIR names the folder instead, as on the headless backend, so a test run leaves the user's data alone.
  if (const char *folder = std::getenv("PS_UI_DATA_DIR"); folder != nullptr && *folder != '\0') {
    [NSFileManager.defaultManager createDirectoryAtPath:toNSString(folder)
                            withIntermediateDirectories:YES
                                             attributes:nil
                                                  error:nil];
    s.returnedText = folder;
    return s.returnedText.c_str();
  }
  NSString *name = NSBundle.mainBundle.infoDictionary[@"CFBundleName"];
  if (name.length == 0) {
    name = NSProcessInfo.processInfo.processName;
  }
  NSURL *support = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                        inDomains:NSUserDomainMask].firstObject;
  if (support == nil) {
    return s.returnedText.c_str();
  }
  NSURL *folder = [support URLByAppendingPathComponent:name isDirectory:YES];
  [NSFileManager.defaultManager createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:nil];
  s.returnedText = folder.path.UTF8String;
  return s.returnedText.c_str();
}

const char *ps_ui_music_folder(void) {
  requireOwnerThread("ps_ui_music_folder");
  State &s = state();
  if (const char *folder = std::getenv("PS_UI_MUSIC_DIR"); usable() && folder != nullptr && *folder != '\0') {
    s.returnedText = folder;
    return s.returnedText.c_str();
  }
  NSURL *music = [NSFileManager.defaultManager URLsForDirectory:NSMusicDirectory inDomains:NSUserDomainMask].firstObject;
  s.returnedText = usable() && music != nil ? music.path.UTF8String : "";
  return s.returnedText.c_str();
}

} // extern "C"
