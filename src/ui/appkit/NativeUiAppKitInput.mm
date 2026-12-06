// Pointer and key events (PS_UI_FEATURE_INPUT_EVENTS) for the AppKit backend.
// Nothing here runs until the program watches a widget (ps_ui_widget_watch); with no watch, dispatchEvent hands each
// event to NSApp at once. A watched widget's hover comes from a tracking area on its view, added by the watch; its
// presses, releases and keys are read off the events ps_ui_wait_event pumps, before AppKit handles them, so the
// widget keeps working as before. A text view keeps the keys it has a use for: the delegate hears of the others
// (`noop:`, Escape's `cancelOperation:`, commands it does not implement) while a key is handed to it.

#include "NativeUiAppKitState.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

@interface PSHoverOwner : NSObject
@property(nonatomic) uint64_t handle;
@end

namespace primec::ui::appkit::detail {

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

void dispatchEventWithTarget(NSEvent *event, SendTo to) {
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

} // namespace

void dispatchEvent(NSEvent *event) {
  dispatchEventWithTarget(event, SendTo::App);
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
      dispatchEventWithTarget([NSEvent mouseEventWithType:type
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
      dispatchEventWithTarget([NSEvent keyEventWithType:type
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

} // namespace primec::ui::appkit::detail

using namespace primec::ui::appkit::detail;

@implementation PSHoverOwner
- (void)mouseEntered:(NSEvent *)event {
  hoverEvent(PS_UI_EVENT_POINTER_ENTER, self.handle, event);
}
- (void)mouseExited:(NSEvent *)event {
  hoverEvent(PS_UI_EVENT_POINTER_LEAVE, self.handle, event);
}
@end

extern "C" {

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

int32_t ps_ui_event_button(void) {
  requireOwnerThread("ps_ui_event_button");
  return usable() ? state().current.button : PS_UI_BUTTON_NONE;
}

int32_t ps_ui_event_x(void) {
  requireOwnerThread("ps_ui_event_x");
  return usable() ? state().current.x : 0;
}

int32_t ps_ui_event_y(void) {
  requireOwnerThread("ps_ui_event_y");
  return usable() ? state().current.y : 0;
}

int32_t ps_ui_event_modifiers(void) {
  requireOwnerThread("ps_ui_event_modifiers");
  return usable() ? state().current.modifiers : 0;
}

int32_t ps_ui_event_click_count(void) {
  requireOwnerThread("ps_ui_event_click_count");
  return usable() ? state().current.clickCount : 0;
}

int32_t ps_ui_event_key(void) {
  requireOwnerThread("ps_ui_event_key");
  return usable() ? state().current.key : 0;
}

bool ps_ui_event_repeat(void) {
  requireOwnerThread("ps_ui_event_repeat");
  return usable() && state().current.repeat;
}

} // extern "C"
