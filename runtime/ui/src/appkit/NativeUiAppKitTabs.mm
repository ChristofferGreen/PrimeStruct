// Single-child host Slot container and scrollable IDE-style TabBar for the AppKit backend.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitTree.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace primec::ui::appkit::detail;

@interface PSTabBarItem : NSObject
@property(nonatomic, copy) NSString *tabId;
@property(nonatomic, copy) NSString *title;
@property(nonatomic, copy) NSString *tooltip;
@property(nonatomic) BOOL dirty;
@property(nonatomic) NSRect rect;
@property(nonatomic) NSRect closeRect;
@end

@implementation PSTabBarItem
@end

@interface PSTabStripDocumentView : NSView
@property(nonatomic) uint64_t handle;
@property(nonatomic, strong) NSMutableArray<PSTabBarItem *> *tabs;
@property(nonatomic, copy) NSString *selectedTabId;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *contextMenuItems;
@property(nonatomic) NSInteger hoveredTabIndex;
@property(nonatomic) NSInteger hoveredCloseIndex;
- (void)updateLayout;
- (NSInteger)tabIndexAtPoint:(NSPoint)point;
- (void)scrollSelectedTabToVisible;
- (void)contextMenuAction:(NSMenuItem *)sender;
@end

@implementation PSTabStripDocumentView {
  NSTrackingArea *_trackingArea;
}

static constexpr CGFloat kTabBarHeight = 32.0;
static constexpr CGFloat kTabMinWidth = 110.0;
static constexpr CGFloat kTabMaxWidth = 220.0;

static NSBezierPath *roundedTopCardPath(NSRect rect, CGFloat radius) {
  const CGFloat minX = NSMinX(rect);
  const CGFloat maxX = NSMaxX(rect);
  const CGFloat minY = NSMinY(rect);
  const CGFloat maxY = NSMaxY(rect);
  const CGFloat r = std::min(radius, std::min(rect.size.width * 0.5, rect.size.height));
  NSBezierPath *path = [NSBezierPath bezierPath];
  [path moveToPoint:NSMakePoint(minX, maxY)];
  [path lineToPoint:NSMakePoint(minX, minY + r)];
  [path appendBezierPathWithArcFromPoint:NSMakePoint(minX, minY)
                                 toPoint:NSMakePoint(minX + r, minY)
                                  radius:r];
  [path lineToPoint:NSMakePoint(maxX - r, minY)];
  [path appendBezierPathWithArcFromPoint:NSMakePoint(maxX, minY)
                                 toPoint:NSMakePoint(maxX, minY + r)
                                  radius:r];
  [path lineToPoint:NSMakePoint(maxX, maxY)];
  [path closePath];
  return path;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
  self = [super initWithFrame:frameRect];
  if (self != nil) {
    _tabs = [NSMutableArray array];
    _selectedTabId = @"";
    _contextMenuItems = [NSMutableArray array];
    _hoveredTabIndex = -1;
    _hoveredCloseIndex = -1;
  }
  return self;
}

- (BOOL)isFlipped {
  return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
  return YES;
}

- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  if (_trackingArea != nil) {
    [self removeTrackingArea:_trackingArea];
  }
  _trackingArea = [[NSTrackingArea alloc]
      initWithRect:NSZeroRect
           options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways |
                   NSTrackingInVisibleRect
             owner:self
          userInfo:nil];
  [self addTrackingArea:_trackingArea];
}

- (NSInteger)tabIndexAtPoint:(NSPoint)point {
  for (NSUInteger i = 0; i < self.tabs.count; ++i) {
    if (NSPointInRect(point, self.tabs[i].rect)) {
      return static_cast<NSInteger>(i);
    }
  }
  return -1;
}

- (void)updateHoverForPoint:(NSPoint)point {
  const NSInteger tabIdx = [self tabIndexAtPoint:point];
  NSInteger closeIdx = -1;
  if (tabIdx >= 0 && NSPointInRect(point, self.tabs[static_cast<NSUInteger>(tabIdx)].closeRect)) {
    closeIdx = tabIdx;
  }
  if (tabIdx != self.hoveredTabIndex || closeIdx != self.hoveredCloseIndex) {
    self.hoveredTabIndex = tabIdx;
    self.hoveredCloseIndex = closeIdx;
    self.needsDisplay = YES;
  }
}

- (void)mouseEntered:(NSEvent *)event {
  [self updateHoverForPoint:[self convertPoint:event.locationInWindow fromView:nil]];
}

- (void)mouseMoved:(NSEvent *)event {
  [self updateHoverForPoint:[self convertPoint:event.locationInWindow fromView:nil]];
}

- (void)mouseExited:(NSEvent *)event {
  if (self.hoveredTabIndex != -1 || self.hoveredCloseIndex != -1) {
    self.hoveredTabIndex = -1;
    self.hoveredCloseIndex = -1;
    self.needsDisplay = YES;
  }
}

- (void)updateLayout {
  NSFont *measureFont = [NSFont systemFontOfSize:12.0 weight:NSFontWeightMedium];
  NSDictionary *measureAttrs = @{NSFontAttributeName : measureFont};
  CGFloat x = 0.0;
  for (PSTabBarItem *item in self.tabs) {
    NSString *shownTitle = item.title ?: @"";
    const CGFloat titleW = std::ceil([shownTitle sizeWithAttributes:measureAttrs].width);
    const CGFloat leftPad = item.dirty ? 24.0 : 12.0;
    const CGFloat width = std::clamp<CGFloat>(leftPad + titleW + 8.0 + 28.0, kTabMinWidth, kTabMaxWidth);
    item.rect = NSMakeRect(x, 0.0, width, kTabBarHeight);
    item.closeRect = NSMakeRect(x + width - 24.0, 6.0, 20.0, 20.0);
    x += width;
  }
  const CGFloat clipWidth =
      self.enclosingScrollView != nil ? self.enclosingScrollView.contentView.bounds.size.width : 0.0;
  const CGFloat docWidth = std::max<CGFloat>(x, clipWidth);
  if (!NSEqualSizes(self.frame.size, NSMakeSize(docWidth, kTabBarHeight))) {
    self.frame = NSMakeRect(0.0, 0.0, docWidth, kTabBarHeight);
  }
  [self removeAllToolTips];
  for (PSTabBarItem *item in self.tabs) {
    if (item.tooltip.length > 0) {
      [self addToolTipRect:item.rect owner:self userData:NULL];
    }
  }
  if (self.hoveredTabIndex >= static_cast<NSInteger>(self.tabs.count)) {
    self.hoveredTabIndex = -1;
    self.hoveredCloseIndex = -1;
  }
  self.needsDisplay = YES;
}

- (NSString *)view:(NSView *)view
    stringForToolTip:(NSToolTipTag)tag
               point:(NSPoint)point
            userData:(void *)data {
  const NSInteger idx = [self tabIndexAtPoint:point];
  if (idx >= 0 && static_cast<NSUInteger>(idx) < self.tabs.count) {
    return self.tabs[static_cast<NSUInteger>(idx)].tooltip ?: @"";
  }
  return @"";
}

- (void)scrollSelectedTabToVisible {
  if (self.selectedTabId.length == 0) {
    return;
  }
  for (PSTabBarItem *item in self.tabs) {
    if ([item.tabId isEqualToString:self.selectedTabId]) {
      [self scrollRectToVisible:item.rect];
      break;
    }
  }
}

- (void)mouseDown:(NSEvent *)event {
  if ((event.modifierFlags & NSEventModifierFlagControl) != 0 && self.contextMenuItems.count > 0) {
    [super mouseDown:event];
    return;
  }
  const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
  const NSInteger idx = [self tabIndexAtPoint:point];
  if (idx < 0 || static_cast<NSUInteger>(idx) >= self.tabs.count) {
    return;
  }
  PSTabBarItem *item = self.tabs[static_cast<NSUInteger>(idx)];
  const char *utf8 = item.tabId.UTF8String;
  const std::string tabId = utf8 != nullptr ? utf8 : "";
  if (NSPointInRect(point, item.closeRect)) {
    enqueue(PS_UI_EVENT_TAB_CLOSE_REQUESTED, windowOfControl(self.handle), self.handle, 0, tabId);
    return;
  }
  self.selectedTabId = item.tabId ?: @"";
  [self scrollRectToVisible:item.rect];
  self.needsDisplay = YES;
  enqueue(PS_UI_EVENT_TAB_SELECTED, windowOfControl(self.handle), self.handle, 0, tabId);
}

- (void)otherMouseDown:(NSEvent *)event {
  if (event.buttonNumber == 2) {
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    const NSInteger idx = [self tabIndexAtPoint:point];
    if (idx >= 0 && static_cast<NSUInteger>(idx) < self.tabs.count) {
      PSTabBarItem *item = self.tabs[static_cast<NSUInteger>(idx)];
      const char *utf8 = item.tabId.UTF8String;
      enqueue(PS_UI_EVENT_TAB_CLOSE_REQUESTED,
              windowOfControl(self.handle),
              self.handle,
              0,
              utf8 != nullptr ? utf8 : "");
      return;
    }
  }
  [super otherMouseDown:event];
}

- (NSMenu *)menuForEvent:(NSEvent *)event {
  if (self.contextMenuItems.count == 0) {
    return nil;
  }
  const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
  const NSInteger idx = [self tabIndexAtPoint:point];
  if (idx < 0 || static_cast<NSUInteger>(idx) >= self.tabs.count) {
    return nil;
  }
  PSTabBarItem *tab = self.tabs[static_cast<NSUInteger>(idx)];
  NSMenu *menu = [[NSMenu alloc] initWithTitle:@""];
  menu.autoenablesItems = NO;
  for (NSArray<NSString *> *pair in self.contextMenuItems) {
    if (pair.count >= 1 && [pair[0] isEqualToString:@"-"]) {
      [menu addItem:[NSMenuItem separatorItem]];
      continue;
    }
    if (pair.count < 2) {
      continue;
    }
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:pair[1]
                                                  action:@selector(contextMenuAction:)
                                           keyEquivalent:@""];
    item.target = self;
    item.enabled = YES;
    item.representedObject = @[ tab.tabId ?: @"", pair[0] ];
    [menu addItem:item];
  }
  return menu.numberOfItems > 0 ? menu : nil;
}

- (void)contextMenuAction:(NSMenuItem *)sender {
  NSArray<NSString *> *info = sender.representedObject;
  if (![info isKindOfClass:[NSArray class]] || info.count < 2) {
    return;
  }
  const char *tabUtf8 = info[0].UTF8String;
  const char *actUtf8 = info[1].UTF8String;
  std::string payload = tabUtf8 != nullptr ? tabUtf8 : "";
  payload.push_back('\x1F');
  payload += actUtf8 != nullptr ? actUtf8 : "";
  enqueue(PS_UI_EVENT_TAB_CONTEXT_MENU, windowOfControl(self.handle), self.handle, 0, std::move(payload));
}

- (void)drawRect:(NSRect)dirtyRect {
  const NSRect bounds = self.bounds;
  if (bounds.size.width <= 0 || bounds.size.height <= 0) {
    return;
  }
  NSAppearanceName match = [self.effectiveAppearance
      bestMatchFromAppearancesWithNames:@[ NSAppearanceNameDarkAqua, NSAppearanceNameAqua ]];
  const BOOL isDark = [match isEqualToString:NSAppearanceNameDarkAqua];

  NSColor *stripFill = isDark ? [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.20]
                              : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.04];
  [stripFill setFill];
  NSRectFillUsingOperation(NSIntersectionRect(bounds, dirtyRect), NSCompositingOperationSourceOver);

  NSColor *borderColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.11]
                                : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.12];
  [borderColor setFill];
  NSRectFillUsingOperation(NSMakeRect(0.0, bounds.size.height - 1.0, bounds.size.width, 1.0),
                           NSCompositingOperationSourceOver);

  NSFont *activeFont = [NSFont systemFontOfSize:12.0 weight:NSFontWeightMedium];
  NSFont *inactiveFont = [NSFont systemFontOfSize:12.0 weight:NSFontWeightRegular];
  NSMutableParagraphStyle *para = [[NSMutableParagraphStyle alloc] init];
  para.lineBreakMode = NSLineBreakByTruncatingTail;

  NSColor *activeCardFill = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.12]
                                   : [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.96];
  NSColor *activeCardStroke = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10]
                                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.10];
  NSColor *accentColor = isDark ? [NSColor colorWithSRGBRed:0x38 / 255.0 green:0xBD / 255.0 blue:0xF8 / 255.0 alpha:1.0]
                                : [NSColor colorWithSRGBRed:0x02 / 255.0 green:0x84 / 255.0 blue:0xC7 / 255.0 alpha:1.0];
  NSColor *hoverCardFill = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.06]
                                  : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.05];
  NSColor *activeTextColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.96]
                                    : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.90];
  NSColor *inactiveTextColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.65]
                                      : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.62];
  NSColor *dividerColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10]
                                 : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.10];
  NSColor *dirtyAmber = [NSColor colorWithSRGBRed:0xF5 / 255.0 green:0x9E / 255.0 blue:0x0B / 255.0 alpha:1.0];

  const NSUInteger count = self.tabs.count;
  for (NSUInteger i = 0; i < count; ++i) {
    PSTabBarItem *item = self.tabs[i];
    if (!NSIntersectsRect(item.rect, dirtyRect)) {
      continue;
    }
    const BOOL isSelected =
        (self.selectedTabId.length > 0 && [item.tabId isEqualToString:self.selectedTabId]);
    const BOOL isHovered = (self.hoveredTabIndex == static_cast<NSInteger>(i));
    const BOOL isCloseHovered = (self.hoveredCloseIndex == static_cast<NSInteger>(i));

    if (isSelected) {
      const NSRect cardRect = NSMakeRect(item.rect.origin.x + 1.0, 2.0, item.rect.size.width - 2.0,
                                         kTabBarHeight - 2.0);
      NSBezierPath *cardPath = roundedTopCardPath(cardRect, 6.0);
      [activeCardFill setFill];
      [cardPath fill];
      [NSGraphicsContext saveGraphicsState];
      [cardPath addClip];
      [accentColor setFill];
      NSRectFill(NSMakeRect(cardRect.origin.x, cardRect.origin.y, cardRect.size.width, 2.0));
      [NSGraphicsContext restoreGraphicsState];
      [activeCardStroke setStroke];
      cardPath.lineWidth = 1.0;
      [cardPath stroke];
    } else {
      if (isHovered) {
        const NSRect hoverRect = NSMakeRect(item.rect.origin.x + 1.0, 3.0, item.rect.size.width - 2.0,
                                            kTabBarHeight - 4.0);
        NSBezierPath *hoverPath = roundedTopCardPath(hoverRect, 5.0);
        [hoverCardFill setFill];
        [hoverPath fill];
      }
      const BOOL nextSelected =
          (i + 1 < count && self.selectedTabId.length > 0 &&
           [self.tabs[i + 1].tabId isEqualToString:self.selectedTabId]);
      if (!nextSelected) {
        [dividerColor setFill];
        NSRectFillUsingOperation(NSMakeRect(NSMaxX(item.rect) - 1.0, 8.0, 1.0, kTabBarHeight - 16.0),
                                 NSCompositingOperationSourceOver);
      }
    }

    if (item.dirty) {
      [dirtyAmber setFill];
      [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(item.rect.origin.x + 11.0, 12.5, 7.0, 7.0)] fill];
    }

    NSFont *font = isSelected ? activeFont : inactiveFont;
    NSColor *textColor = isSelected ? activeTextColor : inactiveTextColor;
    NSDictionary *textAttrs = @{
      NSFontAttributeName : font,
      NSForegroundColorAttributeName : textColor,
      NSParagraphStyleAttributeName : para,
    };
    NSString *title = item.title ?: @"";
    const NSSize textSize = [title sizeWithAttributes:textAttrs];
    const CGFloat textX = item.rect.origin.x + (item.dirty ? 24.0 : 12.0);
    const CGFloat textMaxW = std::max<CGFloat>(0.0, item.closeRect.origin.x - 4.0 - textX);
    const CGFloat textY = std::floor((kTabBarHeight - textSize.height) * 0.5);
    [title drawInRect:NSMakeRect(textX, textY, textMaxW, textSize.height + 2.0) withAttributes:textAttrs];

    if (isCloseHovered) {
      NSColor *closeHoverBg = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.16]
                                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.10];
      const NSRect pill = NSMakeRect(NSMidX(item.closeRect) - 8.0, NSMidY(item.closeRect) - 8.0, 16.0, 16.0);
      [closeHoverBg setFill];
      [[NSBezierPath bezierPathWithRoundedRect:pill xRadius:4.0 yRadius:4.0] fill];
    }

    NSColor *crossColor = nil;
    if (isCloseHovered) {
      crossColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.95]
                          : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.88];
    } else if (isSelected || isHovered) {
      crossColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.68]
                          : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.60];
    } else {
      crossColor = isDark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.40]
                          : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.38];
    }
    const CGFloat cx = NSMidX(item.closeRect);
    const CGFloat cy = NSMidY(item.closeRect);
    const CGFloat half = 3.25;
    NSBezierPath *cross = [NSBezierPath bezierPath];
    cross.lineWidth = 1.35;
    cross.lineCapStyle = NSLineCapStyleRound;
    [cross moveToPoint:NSMakePoint(cx - half, cy - half)];
    [cross lineToPoint:NSMakePoint(cx + half, cy + half)];
    [cross moveToPoint:NSMakePoint(cx - half, cy + half)];
    [cross lineToPoint:NSMakePoint(cx + half, cy - half)];
    [crossColor setStroke];
    [cross stroke];
  }
}

@end

@interface PSTabBarScrollView : NSScrollView
@property(nonatomic, weak) PSTabStripDocumentView *stripView;
@end

@implementation PSTabBarScrollView

- (void)layout {
  [super layout];
  [self.stripView updateLayout];
}

- (void)scrollWheel:(NSEvent *)event {
  if (std::fabs(event.scrollingDeltaX) < 0.01 && std::fabs(event.scrollingDeltaY) > 0.01 &&
      self.documentView != nil) {
    const CGFloat maxScrollX =
        std::max<CGFloat>(0.0, self.documentView.frame.size.width - self.contentView.bounds.size.width);
    NSPoint origin = self.contentView.bounds.origin;
    const CGFloat step = event.hasPreciseScrollingDeltas ? event.scrollingDeltaY : event.scrollingDeltaY * 12.0;
    origin.x = std::clamp<CGFloat>(origin.x - step, 0.0, maxScrollX);
    [self.contentView scrollToPoint:origin];
    [self reflectScrolledClipView:self.contentView];
    return;
  }
  [super scrollWheel:event];
}

@end

namespace {

PSTabStripDocumentView *tabStripView(uint64_t bar) {
  ControlInfo *info = controlOfKind(bar, ControlInfo::Kind::TabBar);
  return info != nullptr && [info->model isKindOfClass:[PSTabStripDocumentView class]]
             ? (PSTabStripDocumentView *)info->model
             : nil;
}

void detachSlotChild(uint64_t slotHandle, ControlInfo *slotInfo) {
  if (slotInfo == nullptr || slotInfo->slotChild == 0) {
    return;
  }
  const uint64_t old = slotInfo->slotChild;
  slotInfo->slotChild = 0;
  State &s = state();
  if (ControlInfo *oldCtrl = controlInfo(old); oldCtrl != nullptr) {
    [oldCtrl->view removeFromSuperview];
    if (oldCtrl->parent == slotHandle) {
      oldCtrl->parent = 0;
    }
    return;
  }
  if (auto scrollIt = s.scrollViews.find(old); scrollIt != s.scrollViews.end()) {
    if (NSTextView *tv = textView(old); tv != nil && tv.window != nil && tv.window.firstResponder == tv) {
      [tv.window makeFirstResponder:nil];
    }
    [scrollIt->second removeFromSuperview];
    if (auto parentIt = s.textViewParents.find(old);
        parentIt != s.textViewParents.end() && parentIt->second == slotHandle) {
      s.textViewParents.erase(parentIt);
    }
    return;
  }
  if (auto treeIt = s.treeParents.find(old); treeIt != s.treeParents.end() && treeIt->second == slotHandle) {
    if (auto scrollIt = s.embeddedTreeScrolls.find(old); scrollIt != s.embeddedTreeScrolls.end()) {
      [scrollIt->second removeFromSuperview];
      s.embeddedTreeScrolls.erase(scrollIt);
    }
    s.treeParents.erase(treeIt);
  }
}

bool isSlotAncestorOf(uint64_t candidateAncestor, uint64_t slotHandle) {
  uint64_t cur = slotHandle;
  for (int depth = 0; depth < 64 && cur != 0; ++depth) {
    if (cur == candidateAncestor) {
      return true;
    }
    const ControlInfo *info = controlInfo(cur);
    cur = info != nullptr ? info->parent : 0;
  }
  return false;
}

} // namespace

extern "C" {

uint64_t ps_ui_slot_create(uint64_t parent) {
  requireOwnerThread("ps_ui_slot_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSView *slotView = [[NSView alloc] initWithFrame:NSZeroRect];
  slotView.translatesAutoresizingMaskIntoConstraints = NO;
  [slotView setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationHorizontal];
  [slotView setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationVertical];
  [slotView setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                     forOrientation:NSLayoutConstraintOrientationHorizontal];
  [slotView setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                     forOrientation:NSLayoutConstraintOrientationVertical];
  const uint64_t handle = createControl(ControlInfo::Kind::Slot, slotView);
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_slot_set_content(uint64_t slot, uint64_t child) {
  requireOwnerThread("ps_ui_slot_set_content");
  ControlInfo *slotInfo = controlOfKind(slot, ControlInfo::Kind::Slot);
  if (slotInfo == nullptr || child == slot) {
    return false;
  }
  if (child == 0) {
    detachSlotChild(slot, slotInfo);
    return true;
  }
  if (slotInfo->slotChild == child) {
    return true;
  }
  if (isSlotAncestorOf(child, slot)) {
    return false;
  }

  State &s = state();
  NSView *childRootView = nil;
  NSTextView *mountedTextView = nil;
  uint64_t previousSlotParent = 0;
  bool isTreeChild = false;

  if (ControlInfo *childCtrl = controlInfo(child); childCtrl != nullptr) {
    if (childCtrl->parent != 0) {
      ControlInfo *existingParent = controlInfo(childCtrl->parent);
      if (existingParent == nullptr || existingParent->kind != ControlInfo::Kind::Slot) {
        return false;
      }
      previousSlotParent = childCtrl->parent;
    } else if (childCtrl->ownerWindow != 0 || windowOfControl(child) != 0) {
      return false;
    }
    childRootView = childCtrl->view;
  } else if (NSTextView *tv = textView(child); tv != nil) {
    if (auto parentIt = s.textViewParents.find(child); parentIt != s.textViewParents.end()) {
      ControlInfo *existingParent = controlInfo(parentIt->second);
      if (existingParent == nullptr || existingParent->kind != ControlInfo::Kind::Slot) {
        return false;
      }
      previousSlotParent = parentIt->second;
    } else {
      for (const auto &entry : s.windowContent) {
        if (entry.second == child && liveWindow(entry.first) != nil) {
          return false;
        }
      }
    }
    NSScrollView *scroll = s.scrollViews[child];
    if (scroll == nil) {
      return false;
    }
    childRootView = scroll;
    mountedTextView = tv;
  } else if (primec::ui::appkit::treeExists(child)) {
    if (auto parentIt = s.treeParents.find(child); parentIt != s.treeParents.end()) {
      ControlInfo *existingParent = controlInfo(parentIt->second);
      if (existingParent == nullptr || existingParent->kind != ControlInfo::Kind::Slot) {
        return false;
      }
      previousSlotParent = parentIt->second;
    }
    NSOutlineView *outline = nil;
    NSScrollView *scroll = primec::ui::appkit::createTreeScrollView(child, &outline);
    if (scroll == nil) {
      return false;
    }
    childRootView = scroll;
    isTreeChild = true;
  } else {
    return false;
  }

  NSView *slotView = slotInfo->view;
  NSWindow *win = slotView.window;
  BOOL shouldFocusTextView = NO;
  if (win != nil && mountedTextView != nil) {
    NSResponder *resp = win.firstResponder;
    if (resp == nil || resp == win ||
        ([resp isKindOfClass:[NSView class]] && [(NSView *)resp isDescendantOf:slotView])) {
      shouldFocusTextView = YES;
    }
  }

  if (previousSlotParent != 0) {
    detachSlotChild(previousSlotParent, controlInfo(previousSlotParent));
  }
  detachSlotChild(slot, slotInfo);

  childRootView.translatesAutoresizingMaskIntoConstraints = NO;
  [slotView addSubview:childRootView];
  [NSLayoutConstraint activateConstraints:@[
    [childRootView.leadingAnchor constraintEqualToAnchor:slotView.leadingAnchor],
    [childRootView.trailingAnchor constraintEqualToAnchor:slotView.trailingAnchor],
    [childRootView.topAnchor constraintEqualToAnchor:slotView.topAnchor],
    [childRootView.bottomAnchor constraintEqualToAnchor:slotView.bottomAnchor],
  ]];

  slotInfo->slotChild = child;
  if (ControlInfo *childCtrl = controlInfo(child); childCtrl != nullptr) {
    childCtrl->parent = slot;
  } else if (mountedTextView != nil) {
    s.textViewParents[child] = slot;
  } else if (isTreeChild) {
    s.treeParents[child] = slot;
    s.embeddedTreeScrolls[child] = (NSScrollView *)childRootView;
  }

  [slotView layoutSubtreeIfNeeded];
  if (shouldFocusTextView && slotView.window != nil) {
    [slotView.window makeFirstResponder:mountedTextView];
  }
  return true;
}

uint64_t ps_ui_tab_bar_create(uint64_t parent) {
  requireOwnerThread("ps_ui_tab_bar_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  PSTabBarScrollView *scroll = [[PSTabBarScrollView alloc] initWithFrame:NSMakeRect(0, 0, 320, kTabBarHeight)];
  scroll.drawsBackground = NO;
  scroll.borderType = NSNoBorder;
  scroll.hasHorizontalScroller = NO;
  scroll.hasVerticalScroller = NO;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.heightAnchor constraintEqualToConstant:kTabBarHeight].active = YES;
  [scroll setContentHuggingPriority:NSLayoutPriorityDefaultLow
                     forOrientation:NSLayoutConstraintOrientationHorizontal];
  [scroll setContentHuggingPriority:NSLayoutPriorityRequired
                     forOrientation:NSLayoutConstraintOrientationVertical];
  [scroll setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
  [scroll setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                   forOrientation:NSLayoutConstraintOrientationVertical];

  PSTabStripDocumentView *strip =
      [[PSTabStripDocumentView alloc] initWithFrame:NSMakeRect(0, 0, 320, kTabBarHeight)];
  scroll.documentView = strip;
  scroll.stripView = strip;

  const uint64_t handle = createControl(ControlInfo::Kind::TabBar, scroll);
  strip.handle = handle;
  state().controls[handle].model = strip;
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_tab_bar_clear(uint64_t bar) {
  requireOwnerThread("ps_ui_tab_bar_clear");
  PSTabStripDocumentView *strip = tabStripView(bar);
  if (strip == nil) {
    return false;
  }
  [strip.tabs removeAllObjects];
  strip.selectedTabId = @"";
  strip.hoveredTabIndex = -1;
  strip.hoveredCloseIndex = -1;
  if (NSScrollView *scroll = strip.enclosingScrollView; scroll != nil) {
    [scroll.contentView scrollToPoint:NSZeroPoint];
    [scroll reflectScrolledClipView:scroll.contentView];
  }
  [strip updateLayout];
  return true;
}

bool ps_ui_tab_bar_add_tab(uint64_t bar,
                           const char *tabId,
                           const char *title,
                           const char *tooltip,
                           bool dirty) {
  requireOwnerThread("ps_ui_tab_bar_add_tab");
  PSTabStripDocumentView *strip = tabStripView(bar);
  if (strip == nil || tabId == nullptr || *tabId == '\0' || title == nullptr) {
    return false;
  }
  NSString *nsId = toNSString(tabId);
  for (PSTabBarItem *existing in strip.tabs) {
    if ([existing.tabId isEqualToString:nsId]) {
      return false;
    }
  }
  PSTabBarItem *item = [[PSTabBarItem alloc] init];
  item.tabId = nsId;
  item.title = toNSString(title);
  item.tooltip = toNSString(tooltip);
  item.dirty = dirty ? YES : NO;
  [strip.tabs addObject:item];
  [strip updateLayout];
  return true;
}

bool ps_ui_tab_bar_set_tab_dirty(uint64_t bar, const char *tabId, bool dirty) {
  requireOwnerThread("ps_ui_tab_bar_set_tab_dirty");
  PSTabStripDocumentView *strip = tabStripView(bar);
  if (strip == nil || tabId == nullptr || *tabId == '\0') {
    return false;
  }
  NSString *nsId = toNSString(tabId);
  for (PSTabBarItem *item in strip.tabs) {
    if ([item.tabId isEqualToString:nsId]) {
      const BOOL nextDirty = dirty ? YES : NO;
      if (item.dirty != nextDirty) {
        item.dirty = nextDirty;
        [strip updateLayout];
      }
      return true;
    }
  }
  return false;
}

bool ps_ui_tab_bar_set_selected_id(uint64_t bar, const char *tabId) {
  requireOwnerThread("ps_ui_tab_bar_set_selected_id");
  PSTabStripDocumentView *strip = tabStripView(bar);
  if (strip == nil || tabId == nullptr) {
    return false;
  }
  if (*tabId == '\0') {
    strip.selectedTabId = @"";
    strip.needsDisplay = YES;
    return true;
  }
  NSString *nsId = toNSString(tabId);
  for (PSTabBarItem *item in strip.tabs) {
    if ([item.tabId isEqualToString:nsId]) {
      strip.selectedTabId = nsId;
      [strip updateLayout];
      [strip scrollSelectedTabToVisible];
      strip.needsDisplay = YES;
      return true;
    }
  }
  return false;
}

const char *ps_ui_tab_bar_selected_id(uint64_t bar) {
  requireOwnerThread("ps_ui_tab_bar_selected_id");
  State &s = state();
  s.returnedText.clear();
  PSTabStripDocumentView *strip = tabStripView(bar);
  if (strip != nil && strip.selectedTabId.length > 0) {
    const char *utf8 = strip.selectedTabId.UTF8String;
    if (utf8 != nullptr) {
      s.returnedText = utf8;
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_tab_bar_set_context_menu(uint64_t bar, const char *itemsUs) {
  requireOwnerThread("ps_ui_tab_bar_set_context_menu");
  PSTabStripDocumentView *strip = tabStripView(bar);
  if (strip == nil || itemsUs == nullptr) {
    return false;
  }
  [strip.contextMenuItems removeAllObjects];
  for (const std::string &entry : splitUs(itemsUs)) {
    const size_t tab = entry.find('\t');
    const std::string actionId = tab == std::string::npos ? entry : entry.substr(0, tab);
    if (actionId == "-") {
      [strip.contextMenuItems addObject:@[ @"-" ]];
      continue;
    }
    if (tab == std::string::npos || tab == 0 || tab + 1 >= entry.size()) {
      continue;
    }
    [strip.contextMenuItems addObject:@[ toNSString(actionId.c_str()), toNSString(entry.substr(tab + 1).c_str()) ]];
  }
  return true;
}

} // extern "C"
