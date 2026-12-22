// Widget tree, Auto Layout containers, forms, tabs, labels, buttons, progress, and segmented bars.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitTree.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

@interface PSFlippedStackView : NSStackView
@end

@implementation PSFlippedStackView
- (BOOL)isFlipped {
  return YES;
}
@end

@interface PSSplitViewDelegate : NSObject <NSSplitViewDelegate>
@end

@implementation PSSplitViewDelegate
- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview {
  return YES;
}

- (BOOL)splitView:(NSSplitView *)splitView shouldHideDividerAtIndex:(NSInteger)dividerIndex {
  NSArray<NSView *> *views = splitView.arrangedSubviews;
  if (views.count == 0) {
    views = splitView.subviews;
  }
  if (dividerIndex < 0 || static_cast<NSUInteger>(dividerIndex + 1) >= views.count) {
    return NO;
  }
  return (views[static_cast<NSUInteger>(dividerIndex)].isHidden ||
          views[static_cast<NSUInteger>(dividerIndex + 1)].isHidden)
             ? YES
             : NO;
}
@end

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
      const CGFloat w = (i + 1 == count) ? MAX(0.0, bounds.size.width - x) : (usableWidth * (seg.weight / total));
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

namespace primec::ui::appkit::detail {

namespace {
constexpr CGFloat PageMargin = 20;
constexpr CGFloat TabsMargin = 16;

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
  case ControlInfo::Kind::Slot:
  case ControlInfo::Kind::TabBar:
  case ControlInfo::Kind::Terminal:
    return true;
  case ControlInfo::Kind::Divider:
    return !child->vertical;
  default:
    return false;
  }
}

void addViewToStack(NSStackView *stack,
                    NSView *view,
                    bool isVerticalStack,
                    bool stretchWidthInVStack,
                    bool expandVerticallyInVStack,
                    bool stretchInHStack,
                    bool expandVerticallyInHStack) {
  view.translatesAutoresizingMaskIntoConstraints = NO;
  [stack addArrangedSubview:view];
  if (isVerticalStack) {
    if (stretchWidthInVStack) {
      const CGFloat hInset = stack.edgeInsets.left + stack.edgeInsets.right;
      NSLayoutConstraint *w = [view.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-hInset];
      w.priority = NSLayoutPriorityDefaultHigh + 50;
      w.active = YES;
      if (expandVerticallyInVStack) {
        [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                         forOrientation:NSLayoutConstraintOrientationHorizontal];
      }
    }
    if (expandVerticallyInVStack) {
      [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationVertical];
      [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultHigh
                                     forOrientation:NSLayoutConstraintOrientationVertical];
    }
  } else {
    if (stretchInHStack) {
      [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationHorizontal];
    }
    if (expandVerticallyInHStack) {
      [view setContentHuggingPriority:NSLayoutPriorityDefaultLow - 5
                       forOrientation:NSLayoutConstraintOrientationVertical];
      [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultHigh
                                     forOrientation:NSLayoutConstraintOrientationVertical];
      const CGFloat vInset = stack.edgeInsets.top + stack.edgeInsets.bottom;
      NSLayoutConstraint *h = [view.heightAnchor constraintEqualToAnchor:stack.heightAnchor constant:-vInset];
      h.priority = NSLayoutPriorityDefaultHigh + 50;
      h.active = YES;
    }
  }
}

void attachViewToContainer(ControlInfo *container,
                           NSView *view,
                           bool stretchWidthInVStack,
                           bool expandVerticallyInVStack,
                           bool stretchInHStack,
                           bool expandVerticallyInHStack) {
  if (container->kind == ControlInfo::Kind::Form) {
    [(NSGridView *)container->view addRowWithViews:@[ [NSTextField labelWithString:@""], view ]];
  } else if (container->kind == ControlInfo::Kind::VStack) {
    addViewToStack((NSStackView *)container->view, view, true, stretchWidthInVStack, expandVerticallyInVStack,
                   stretchInHStack, expandVerticallyInHStack);
  } else if (container->kind == ControlInfo::Kind::HStack) {
    addViewToStack((NSStackView *)container->view, view, false, stretchWidthInVStack, expandVerticallyInVStack,
                   stretchInHStack, expandVerticallyInHStack);
  } else if (container->kind == ControlInfo::Kind::ScrollView) {
    addViewToStack((NSStackView *)container->model, view, true, stretchWidthInVStack, expandVerticallyInVStack,
                   stretchInHStack, expandVerticallyInHStack);
  } else if (container->kind == ControlInfo::Kind::Pane) {
    NSView *paneView = container->view;
    view.translatesAutoresizingMaskIntoConstraints = NO;
    [paneView addSubview:view];
    [NSLayoutConstraint activateConstraints:@[
      [view.topAnchor constraintEqualToAnchor:paneView.topAnchor],
      [view.bottomAnchor constraintEqualToAnchor:paneView.bottomAnchor],
      [view.leadingAnchor constraintEqualToAnchor:paneView.leadingAnchor],
      [view.trailingAnchor constraintEqualToAnchor:paneView.trailingAnchor],
    ]];
  }
}

bool textViewIsFree(uint64_t handle) {
  State &s = state();
  NSTextView *v = textView(handle);
  if (v == nil || s.textViewParents.count(handle) != 0 || v.window != nil) {
    return false;
  }
  for (const auto &entry : s.windowContent) {
    if (entry.second == handle && liveWindow(entry.first) != nil) {
      return false;
    }
  }
  return true;
}
} // namespace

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
    const NSSize page = controlFittingSize(static_cast<uint64_t>([item.identifier unsignedLongLongValue]));
    best.width = std::max(best.width, page.width + 2 * PageMargin);
    best.height = std::max(best.height, page.height + 2 * PageMargin);
  }
  const NSRect probe = NSMakeRect(0, 0, 400, 300);
  tabs.frame = probe;
  const NSRect inner = tabs.contentRect;
  return NSMakeSize(best.width + (probe.size.width - inner.size.width),
                    best.height + (probe.size.height - inner.size.height));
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
      info->kind == ControlInfo::Kind::RichList || info->kind == ControlInfo::Kind::Slot ||
      info->kind == ControlInfo::Kind::TabBar || info->kind == ControlInfo::Kind::Terminal) {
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

void attachWidgetToParent(uint64_t handle, uint64_t parent) {
  if (parent == 0) {
    return;
  }
  ControlInfo *child = controlInfo(handle);
  if (child == nullptr) {
    return;
  }
  if (ControlInfo *container = controlInfo(parent);
      container != nullptr && (container->kind == ControlInfo::Kind::Form || isLayoutContainer(container))) {
    const bool expandV = child->kind == ControlInfo::Kind::RichList || child->kind == ControlInfo::Kind::Table ||
                         child->kind == ControlInfo::Kind::ScrollView || child->kind == ControlInfo::Kind::PaneSplit ||
                         child->kind == ControlInfo::Kind::Spacer || child->kind == ControlInfo::Kind::Slot ||
                         child->kind == ControlInfo::Kind::Terminal;
    const bool stretchH = child->kind == ControlInfo::Kind::TextField ||
                          child->kind == ControlInfo::Kind::SearchField ||
                          child->kind == ControlInfo::Kind::SegmentedBar || child->kind == ControlInfo::Kind::Progress ||
                          child->kind == ControlInfo::Kind::Slot || child->kind == ControlInfo::Kind::TabBar ||
                          child->kind == ControlInfo::Kind::Terminal;
    const bool expandVH = child->kind == ControlInfo::Kind::Slot || child->kind == ControlInfo::Kind::Terminal;
    attachViewToContainer(container, child->view, shouldStretchWidthInVStack(child), expandV, stretchH, expandVH);
    if (container->kind == ControlInfo::Kind::HStack && child->kind == ControlInfo::Kind::Divider && child->vertical) {
      [child->view.heightAnchor constraintGreaterThanOrEqualToConstant:16].active = YES;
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

} // namespace primec::ui::appkit::detail

using namespace primec::ui::appkit::detail;

extern "C" {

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
  NSButton *box =
      [NSButton checkboxWithTitle:toNSString(title) target:controller() action:@selector(controlChanged:)];
  box.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
  // A title stays on one line: wrapping would make the control's fitting width the width of a word.
  box.lineBreakMode = NSLineBreakByClipping;
  [box setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                forOrientation:NSLayoutConstraintOrientationHorizontal];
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

uint64_t ps_ui_button_create(const char *title) {
  requireOwnerThread("ps_ui_button_create");
  if (!usable()) {
    return 0;
  }
  NSButton *button =
      [NSButton buttonWithTitle:toNSString(title) target:controller() action:@selector(controlChanged:)];
  return createControl(ControlInfo::Kind::Button, button);
}

bool ps_ui_button_set_title(uint64_t button, const char *title) {
  requireOwnerThread("ps_ui_button_set_title");
  ControlInfo *info = controlOfKind(button, ControlInfo::Kind::Button);
  if (info == nullptr || title == nullptr) {
    return false;
  }
  [(NSButton *)info->view setTitle:toNSString(title)];
  refreshButtonExt(button);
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
  PSSplitViewDelegate *splitDelegate = [[PSSplitViewDelegate alloc] init];
  split.delegate = splitDelegate;
  const uint64_t handle = createControl(ControlInfo::Kind::PaneSplit, split);
  state().controls[handle].vertical = vertical;
  state().controls[handle].model = splitDelegate;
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

  NSLayoutConstraint *minConstraint = nil;
  NSLayoutConstraint *idealConstraint = nil;
  if (splitInfo->vertical) {
    if (minSize > 0) {
      minConstraint = [pane.widthAnchor constraintGreaterThanOrEqualToConstant:minSize];
      minConstraint.active = YES;
    }
    if (idealSize > 0) {
      idealConstraint = [pane.widthAnchor constraintEqualToConstant:idealSize];
      idealConstraint.priority = (holdingPriority > 250) ? 245.0f : 220.0f;
      idealConstraint.active = YES;
    }
  } else {
    if (minSize > 0) {
      minConstraint = [pane.heightAnchor constraintGreaterThanOrEqualToConstant:minSize];
      minConstraint.active = YES;
    }
    if (idealSize > 0) {
      idealConstraint = [pane.heightAnchor constraintEqualToConstant:idealSize];
      idealConstraint.priority = (holdingPriority > 250) ? 245.0f : 220.0f;
      idealConstraint.active = YES;
    }
  }

  const uint64_t handle = createControl(ControlInfo::Kind::Pane, pane);
  ControlInfo &paneInfo = state().controls[handle];
  paneInfo.parent = split;
  paneInfo.minConstraint = minConstraint;
  paneInfo.idealConstraint = idealConstraint;
  paneInfo.minSize = minSize;
  paneInfo.idealSize = idealSize;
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
  if (parent == nullptr || (parent->kind != ControlInfo::Kind::Form && !isLayoutContainer(parent))) {
    return false;
  }
  if (ControlInfo *child = controlInfo(childHandle); child != nullptr) {
    if (child->parent != 0 || child->ownerWindow != 0 || windowOfControl(childHandle) != 0) {
      return false;
    }
    attachWidgetToParent(childHandle, container);
    return true;
  }
  State &s = state();
  if (textView(childHandle) != nil) {
    if (!textViewIsFree(childHandle)) {
      return false;
    }
    NSScrollView *scroll = s.scrollViews[childHandle];
    if (scroll == nil) {
      return false;
    }
    attachViewToContainer(parent, scroll, true, true, true, true);
    s.textViewParents[childHandle] = container;
    return true;
  }
  if (primec::ui::appkit::treeExists(childHandle) && s.treeParents.count(childHandle) == 0) {
    NSOutlineView *outline = nil;
    NSScrollView *scroll = primec::ui::appkit::createTreeScrollView(childHandle, &outline);
    if (scroll == nil) {
      return false;
    }
    if (parent->kind == ControlInfo::Kind::Pane && [parent->view isKindOfClass:[NSVisualEffectView class]]) {
      scroll.drawsBackground = NO;
      outline.backgroundColor = NSColor.clearColor;
    }
    attachViewToContainer(parent, scroll, true, true, true, true);
    s.treeParents[childHandle] = container;
    s.embeddedTreeScrolls[childHandle] = scroll;
    return true;
  }
  return false;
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

// ---- control styling, visibility & enablement -------------------------------------------------------------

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
  refreshButtonExt(button);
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
  if (info->kind == ControlInfo::Kind::Pane) {
    ControlInfo *splitInfo = controlOfKind(info->parent, ControlInfo::Kind::PaneSplit);
    NSSplitView *splitView = splitInfo != nullptr ? (NSSplitView *)splitInfo->view : nil;
    if (!visible) {
      if (info->minConstraint != nil) {
        info->minConstraint.active = NO;
      }
      if (info->idealConstraint != nil) {
        info->idealConstraint.active = NO;
      }
      info->view.hidden = YES;
      if (splitView != nil) {
        [splitView adjustSubviews];
        [splitView setNeedsLayout:YES];
        [splitView setNeedsDisplay:YES];
      }
      return true;
    }
    const BOOL wasHidden = info->view.isHidden;
    info->view.hidden = NO;
    if (info->minConstraint != nil) {
      info->minConstraint.active = YES;
    }
    if (info->idealConstraint != nil) {
      info->idealConstraint.active = YES;
    }
    if (splitView != nil) {
      [splitView adjustSubviews];
      const CGFloat totalLen =
          splitInfo->vertical ? splitView.bounds.size.width : splitView.bounds.size.height;
      const CGFloat currentDim =
          splitInfo->vertical ? info->view.frame.size.width : info->view.frame.size.height;
      const CGFloat target = info->idealSize > 0 ? info->idealSize : info->minSize;
      if ((wasHidden || currentDim < info->minSize) && target > 0 && totalLen > 0) {
        NSArray<NSView *> *views = splitView.arrangedSubviews;
        if (views.count == 0) {
          views = splitView.subviews;
        }
        const NSUInteger idx = [views indexOfObject:info->view];
        if (idx != NSNotFound && views.count >= 2) {
          const CGFloat desired = std::min<CGFloat>(
              totalLen, std::min<CGFloat>(target, std::max<CGFloat>(info->minSize, totalLen * 0.75)));
          if (idx == 0) {
            [splitView setPosition:desired ofDividerAtIndex:0];
          } else if (idx + 1 == views.count) {
            const CGFloat pos = std::max<CGFloat>(0.0, totalLen - splitView.dividerThickness - desired);
            [splitView setPosition:pos ofDividerAtIndex:static_cast<NSInteger>(idx - 1)];
          } else {
            const NSRect f = info->view.frame;
            const CGFloat farEdge = splitInfo->vertical ? NSMaxX(f) : NSMaxY(f);
            [splitView setPosition:std::max<CGFloat>(0.0, farEdge - desired)
                  ofDividerAtIndex:static_cast<NSInteger>(idx - 1)];
          }
        }
      }
      [splitView adjustSubviews];
      [splitView setNeedsLayout:YES];
      [splitView setNeedsDisplay:YES];
    }
    return true;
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
  } else if (info->kind == ControlInfo::Kind::TextArea) {
    setTextAreaEditable(info, enabled);
  }
  return true;
}

} // extern "C"
