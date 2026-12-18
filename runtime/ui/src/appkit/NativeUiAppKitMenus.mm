// Menus, keyboard shortcuts, toolbars, recent files, and preferences for the AppKit backend.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitMemoryReport.h"
#include "primec/ui/NativeUiRecentFiles.h"
#include "primec/ui/NativeUiShortcut.h"
#include "primec/ui/NativeUiStandardItems.h"

#import <objc/runtime.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace primec::ui::appkit::detail;

// Toolbar segmented control that renders its capsule thumb and segment labels directly with explicit
// Dark/Light contrast instead of AppKit's vibrantColorMatrix/destOut hosting subview (which produces
// white-on-white selected labels and black-on-dark unselected labels inside Liquid Glass toolbars).
@interface PSToolbarSegmentsView : NSSegmentedControl
@end

@implementation PSToolbarSegmentsView
- (void)suppressHostingSubviews {
  for (NSView *sub in self.subviews) {
    sub.hidden = YES;
  }
}

- (void)didAddSubview:(NSView *)subview {
  [super didAddSubview:subview];
  subview.hidden = YES;
}

- (void)layout {
  [super layout];
  [self suppressHostingSubviews];
}

- (void)viewDidMoveToWindow {
  [super viewDidMoveToWindow];
  [self suppressHostingSubviews];
  [self setNeedsDisplay:YES];
}

- (void)viewDidChangeEffectiveAppearance {
  [super viewDidChangeEffectiveAppearance];
  [self setNeedsDisplay:YES];
}

- (void)setSelectedSegment:(NSInteger)selectedSegment {
  [super setSelectedSegment:selectedSegment];
  [self setNeedsDisplay:YES];
}

- (void)setEnabled:(BOOL)enabled {
  [super setEnabled:enabled];
  [self setNeedsDisplay:YES];
}

- (void)setEnabled:(BOOL)enabled forSegment:(NSInteger)segment {
  [super setEnabled:enabled forSegment:segment];
  [self setNeedsDisplay:YES];
}

- (void)setLabel:(NSString *)label forSegment:(NSInteger)segment {
  [super setLabel:label forSegment:segment];
  [self invalidateIntrinsicContentSize];
  [self setNeedsDisplay:YES];
}

- (BOOL)isFlipped {
  return YES;
}

- (CGFloat)naturalSegmentWidth:(NSInteger)index font:(NSFont *)font {
  const CGFloat explicitWidth = [self widthForSegment:index];
  if (explicitWidth > 0.0) {
    return explicitWidth;
  }
  NSString *label = [self labelForSegment:index] ?: @"";
  return std::ceil([label sizeWithAttributes:@{NSFontAttributeName : font}].width) + 26.0;
}

- (NSSize)intrinsicContentSize {
  NSFont *font = [NSFont systemFontOfSize:13.0 weight:NSFontWeightSemibold];
  CGFloat total = 8.0;
  for (NSInteger i = 0; i < self.segmentCount; ++i) {
    total += [self naturalSegmentWidth:i font:font];
  }
  return NSMakeSize(std::max<CGFloat>(total, 48.0), 32.0);
}

- (NSRect)rectForSegment:(NSInteger)index inTrack:(NSRect)track {
  const NSInteger count = self.segmentCount;
  if (count <= 0 || index < 0 || index >= count) {
    return NSZeroRect;
  }
  NSFont *font = [NSFont systemFontOfSize:13.0 weight:NSFontWeightSemibold];
  CGFloat total = 0.0;
  for (NSInteger i = 0; i < count; ++i) {
    total += [self naturalSegmentWidth:i font:font];
  }
  const CGFloat scale = total > 0.0 ? track.size.width / total : 1.0;
  CGFloat x = track.origin.x;
  for (NSInteger i = 0; i < count; ++i) {
    const CGFloat w =
        (i == count - 1) ? (NSMaxX(track) - x) : std::round([self naturalSegmentWidth:i font:font] * scale);
    if (i == index) {
      return NSMakeRect(x, track.origin.y, w, track.size.height);
    }
    x += w;
  }
  return NSZeroRect;
}

- (void)drawRect:(NSRect)dirtyRect {
  [self suppressHostingSubviews];
  const NSInteger count = self.segmentCount;
  if (count <= 0) {
    return;
  }
  const BOOL dark = [self.effectiveAppearance
                        bestMatchFromAppearancesWithNames:@[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]] ==
                    NSAppearanceNameDarkAqua;
  BOOL inToolbarPlatter = NO;
  for (NSView *anc = self.superview; anc != nil; anc = anc.superview) {
    NSString *cls = NSStringFromClass([anc class]);
    if ([cls containsString:@"Platter"] || [cls containsString:@"GlassEffect"]) {
      inToolbarPlatter = YES;
      break;
    }
  }
  if (!inToolbarPlatter) {
    const NSRect outer = NSInsetRect(self.bounds, 0.5, 1.0);
    const CGFloat outerRadius = outer.size.height * 0.5;
    NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:outer xRadius:outerRadius yRadius:outerRadius];
    [(dark ? [NSColor colorWithWhite:1.0 alpha:0.08] : [NSColor colorWithWhite:0.0 alpha:0.05]) setFill];
    [bg fill];
    [(dark ? [NSColor colorWithWhite:1.0 alpha:0.14] : [NSColor colorWithWhite:0.0 alpha:0.12]) setStroke];
    bg.lineWidth = 1.0;
    [bg stroke];
  }

  const NSRect track = NSInsetRect(self.bounds, 4.0, 4.0);
  for (NSInteger i = 0; i < count; ++i) {
    const NSRect segRect = [self rectForSegment:i inTrack:track];
    const BOOL selected = (self.selectedSegment == i);
    const BOOL enabled = self.isEnabled && [self isEnabledForSegment:i];
    if (selected && segRect.size.width > 0.0 && segRect.size.height > 0.0) {
      const CGFloat radius = segRect.size.height * 0.5;
      NSBezierPath *pill = [NSBezierPath bezierPathWithRoundedRect:segRect xRadius:radius yRadius:radius];
      NSColor *fill = dark ? [NSColor colorWithWhite:1.0 alpha:0.22] : [NSColor colorWithWhite:0.0 alpha:0.11];
      NSColor *border = dark ? [NSColor colorWithWhite:1.0 alpha:0.18] : [NSColor colorWithWhite:0.0 alpha:0.10];
      [fill setFill];
      [pill fill];
      [border setStroke];
      pill.lineWidth = 0.75;
      [pill stroke];
    }
    NSString *label = [self labelForSegment:i] ?: @"";
    NSFont *font = [NSFont systemFontOfSize:13.0 weight:selected ? NSFontWeightSemibold : NSFontWeightMedium];
    NSColor *fg = nil;
    if (!enabled) {
      fg = dark ? [NSColor colorWithWhite:1.0 alpha:0.35] : [NSColor colorWithWhite:0.0 alpha:0.35];
    } else if (selected) {
      fg = dark ? [NSColor colorWithWhite:0.98 alpha:1.0] : [NSColor colorWithWhite:0.08 alpha:1.0];
    } else {
      fg = dark ? [NSColor colorWithWhite:0.76 alpha:1.0] : [NSColor colorWithWhite:0.36 alpha:1.0];
    }
    NSDictionary *attrs = @{NSFontAttributeName : font, NSForegroundColorAttributeName : fg};
    const NSSize sz = [label sizeWithAttributes:attrs];
    const NSPoint pt =
        NSMakePoint(std::round(NSMidX(segRect) - sz.width * 0.5), std::round(NSMidY(segRect) - sz.height * 0.5));
    [label drawAtPoint:pt withAttributes:attrs];
  }
}

- (NSView *)hitTest:(NSPoint)point {
  return NSPointInRect(point, self.frame) ? self : nil;
}

- (void)mouseDown:(NSEvent *)event {
  if (!self.isEnabled) {
    return;
  }
  const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
  const NSRect track = NSInsetRect(self.bounds, 4.0, 4.0);
  for (NSInteger i = 0; i < self.segmentCount; ++i) {
    if (![self isEnabledForSegment:i]) {
      continue;
    }
    NSRect hitRect = [self rectForSegment:i inTrack:track];
    hitRect.origin.y = 0.0;
    hitRect.size.height = self.bounds.size.height;
    if (NSPointInRect(local, hitRect)) {
      if (self.selectedSegment != i) {
        self.selectedSegment = i;
      }
      [self sendAction:self.action to:self.target];
      return;
    }
  }
}

- (void)moveLeft:(id)sender {
  if (!self.isEnabled || self.segmentCount <= 0) {
    return;
  }
  for (NSInteger i = std::max<NSInteger>(self.selectedSegment, 0) - 1; i >= 0; --i) {
    if ([self isEnabledForSegment:i]) {
      self.selectedSegment = i;
      [self sendAction:self.action to:self.target];
      return;
    }
  }
}

- (void)moveRight:(id)sender {
  if (!self.isEnabled || self.segmentCount <= 0) {
    return;
  }
  for (NSInteger i = self.selectedSegment + 1; i < self.segmentCount; ++i) {
    if ([self isEnabledForSegment:i]) {
      self.selectedSegment = i;
      [self sendAction:self.action to:self.target];
      return;
    }
  }
}

- (void)keyDown:(NSEvent *)event {
  [self interpretKeyEvents:@[ event ]];
}
@end

// The items of a toolbar for NSToolbar: one identifier per item ("ps.N"), built when the toolbar asks for it.
@interface PSToolbarDelegate : NSObject <NSToolbarDelegate>
@property(nonatomic) uint64_t toolbarHandle;
@property(nonatomic) uint64_t windowHandle;
@end

@implementation PSToolbarDelegate
- (NSArray<NSToolbarItemIdentifier> *)identifiers {
  NSMutableArray *ids = [NSMutableArray array];
  const auto desc = state().toolbarDescs.find(self.toolbarHandle);
  if (desc != state().toolbarDescs.end()) {
    for (size_t i = 0; i < desc->second.items.size(); ++i) {
      [ids addObject:desc->second.items[i].kind == ToolbarItemDesc::Kind::Separator
                         ? NSToolbarSpaceItemIdentifier
                         : [NSString stringWithFormat:@"ps.%zu", i]];
    }
  }
  return ids;
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
  return [self identifiers];
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
  return [self identifiers];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)identifier
    willBeInsertedIntoToolbar:(BOOL)flag {
  const auto desc = state().toolbarDescs.find(self.toolbarHandle);
  if (desc == state().toolbarDescs.end() || ![identifier hasPrefix:@"ps."]) {
    return nil;
  }
  const size_t index = static_cast<size_t>([[identifier substringFromIndex:3] integerValue]);
  if (index >= desc->second.items.size()) {
    return nil;
  }
  const ToolbarItemDesc &item = desc->second.items[index];
  NSString *title = toNSString(item.title.c_str());
  NSImage *image = nil;
  if (!item.symbol.empty()) {
    image = [NSImage imageWithSystemSymbolName:toNSString(item.symbol.c_str()) accessibilityDescription:title];
  }
  if (item.kind == ToolbarItemDesc::Kind::Segments) {
    NSMutableArray *titles = [NSMutableArray array];
    for (const std::string &segment : item.segments) {
      [titles addObject:toNSString(segment.c_str())];
    }
    // A segmented control of its own (an NSToolbarItemGroup did not keep its selection).
    PSToolbarSegmentsView *segments = [PSToolbarSegmentsView segmentedControlWithLabels:titles
                                                                           trackingMode:NSSegmentSwitchTrackingSelectOne
                                                                                 target:controller()
                                                                                 action:@selector(toolbarSegments:)];
    [segments setFrameSize:segments.intrinsicContentSize];
    segments.tag = item.id;
    const auto picked = state().toolbarSelected.find(self.windowHandle);
    const int32_t at = picked != state().toolbarSelected.end() ? picked->second - item.id : 0;
    segments.selectedSegment = at >= 0 && at < static_cast<int32_t>(item.segments.size()) ? at : 0;
    NSToolbarItem *group = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
    group.view = segments;
    group.label = title;
    group.visibilityPriority = NSToolbarItemVisibilityPriorityHigh; // the last to move into the overflow menu
    return group;
  }
  if (item.kind == ToolbarItemDesc::Kind::Menu) {
    NSMenuToolbarItem *menuItem = [[NSMenuToolbarItem alloc] initWithItemIdentifier:identifier];
    menuItem.label = title;
    menuItem.toolTip = title;
    menuItem.image = image;
    menuItem.menu = menuFor(item.menu);
    menuItem.showsIndicator = YES;
    menuItem.visibilityPriority = NSToolbarItemVisibilityPriorityHigh;
    return menuItem;
  }
  NSToolbarItem *button = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
  button.label = title;
  button.toolTip = title;
  button.image = image;
  button.bordered = YES;
  button.tag = item.id;
  button.target = controller();
  button.action = @selector(menuCommand:);
  return button;
}
@end

namespace primec::ui::appkit::detail {

namespace {

// The key equivalent AppKit takes for a named key of primec::ui::ParsedShortcut::key: one character, never the name.
// A key of one printable character is its own equivalent and is not looked up here. Returns nil for a name that is not
// a named key.
NSString *namedKeyEquivalent(const std::string &name) {
  struct NamedKey {
    const char *name;
    unichar character;
  };
  static const NamedKey table[] = {
      {"return", '\r'},
      {"tab", '\t'},
      {"escape", 0x1B},
      {"space", ' '},
      {"backspace", NSBackspaceCharacter}, // the Delete key of a Mac keyboard, which deletes backwards
      {"delete", NSDeleteFunctionKey},     // the forward delete key
      {"left", NSLeftArrowFunctionKey},
      {"right", NSRightArrowFunctionKey},
      {"up", NSUpArrowFunctionKey},
      {"down", NSDownArrowFunctionKey},
      {"home", NSHomeFunctionKey},
      {"end", NSEndFunctionKey},
      {"pageup", NSPageUpFunctionKey},
      {"pagedown", NSPageDownFunctionKey},
      {"f1", NSF1FunctionKey},
      {"f2", NSF2FunctionKey},
      {"f3", NSF3FunctionKey},
      {"f4", NSF4FunctionKey},
      {"f5", NSF5FunctionKey},
      {"f6", NSF6FunctionKey},
      {"f7", NSF7FunctionKey},
      {"f8", NSF8FunctionKey},
      {"f9", NSF9FunctionKey},
      {"f10", NSF10FunctionKey},
      {"f11", NSF11FunctionKey},
      {"f12", NSF12FunctionKey},
  };
  for (const NamedKey &entry : table) {
    if (name == entry.name) {
      return [NSString stringWithCharacters:&entry.character length:1];
    }
  }
  return nil;
}

// Maps the portable shortcut text ("cmd+shift+s", parsed once for every backend by primec::ui::parseShortcut) to a key
// equivalent and modifier mask; "cmd" is Command on macOS. Text that is not a shortcut gives an item without one.
void parseShortcut(const char *shortcut, NSString *__strong *key, NSEventModifierFlags *mask) {
  *key = @"";
  *mask = 0;
  const primec::ui::ParsedShortcut parsed = primec::ui::parseShortcut(shortcut);
  if (!parsed.valid) {
    return;
  }
  if (parsed.primary) {
    *mask |= NSEventModifierFlagCommand;
  }
  if (parsed.shift) {
    *mask |= NSEventModifierFlagShift;
  }
  if (parsed.alt) {
    *mask |= NSEventModifierFlagOption;
  }
  if (parsed.control) {
    *mask |= NSEventModifierFlagControl;
  }
  if (parsed.key.size() == 1) {
    *key = toNSString(parsed.key.c_str());
    return;
  }
  NSString *named = namedKeyEquivalent(parsed.key);
  *key = named != nil ? named : @"";
}

NSMenuItem *addMenuItem(NSMenu *menu,
                        NSString *title,
                        SEL action,
                        id target,
                        NSString *key,
                        NSEventModifierFlags mask,
                        NSInteger itemTag) {
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
  item.keyEquivalentModifierMask = mask;
  item.target = target;
  item.tag = itemTag;
  [menu addItem:item];
  return item;
}

ToolbarDesc *toolbarDesc(uint64_t handle) {
  auto it = state().toolbarDescs.find(handle);
  return it != state().toolbarDescs.end() ? &it->second : nullptr;
}

NSString *listName(const char *key) {
  return [@"ps.list." stringByAppendingString:toNSString(key)];
}

} // namespace

void buildApplicationMenu(NSString *appName) {
  NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@""];
  NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:appName action:nil keyEquivalent:@""];
  NSMenu *appMenu = [[NSMenu alloc] initWithTitle:appName];
  addMenuItem(appMenu, [@"About " stringByAppendingString:appName], @selector(orderFrontStandardAboutPanel:), NSApp,
              @"", 0, 0);
  [appMenu addItem:[NSMenuItem separatorItem]];
  addMenuItem(appMenu, [@"Quit " stringByAppendingString:appName], @selector(quitRequested:), controller(), @"q",
              NSEventModifierFlagCommand, 0);
  appItem.submenu = appMenu;
  [mainMenu addItem:appItem];
  NSApp.mainMenu = mainMenu;
}

std::vector<std::string> recentFilePaths() {
  State &s = state();
  if (s.prefOverridesActive) {
    return s.recentOverride;
  }
  // The list is kept in the app's own defaults: the system recent documents are tied to the app's
  // code signature and bundle, so they are lost whenever the app is replaced by an update.
  std::vector<std::string> paths;
  for (NSString *path in [NSUserDefaults.standardUserDefaults stringArrayForKey:@"ps.recent.files"]) {
    paths.push_back(path.UTF8String);
  }
  return paths;
}

void storeRecentFilePaths(const std::vector<std::string> &paths) {
  NSMutableArray<NSString *> *list = [NSMutableArray array];
  for (const std::string &path : paths) {
    [list addObject:toNSString(path.c_str())];
  }
  [NSUserDefaults.standardUserDefaults setObject:list forKey:@"ps.recent.files"];
}

} // namespace primec::ui::appkit::detail

extern "C" {

uint64_t ps_ui_menu_create(const char *title) {
  requireOwnerThread("ps_ui_menu_create");
  primec::ui::appkit::MemoryPhase memoryPhase("menus");
  if (!usable()) {
    return 0;
  }
  State &s = state();
  NSMenu *menu = [[NSMenu alloc] initWithTitle:toNSString(title)];
  menu.autoenablesItems = YES;
  const uint64_t handle = s.nextHandle++;
  tag(menu, handle);
  s.menus[handle] = menu;
  return handle;
}

bool ps_ui_menu_add_item(uint64_t menuHandle, const char *title, const char *shortcut, int32_t commandId) {
  requireOwnerThread("ps_ui_menu_add_item");
  primec::ui::appkit::MemoryPhase memoryPhase("menus");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  NSString *key = nil;
  NSEventModifierFlags mask = 0;
  parseShortcut(shortcut, &key, &mask);
  addMenuItem(menu, toNSString(title), @selector(menuCommand:), controller(), key, mask, commandId);
  return true;
}

bool ps_ui_menu_set_checked(uint64_t menuHandle, int32_t commandId, bool checked) {
  requireOwnerThread("ps_ui_menu_set_checked");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  bool found = false;
  for (NSMenuItem *item in menu.itemArray) {
    if (item.action == @selector(menuCommand:) && item.tag == commandId) {
      item.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
      found = true;
    }
  }
  return found;
}

bool ps_ui_menu_set_enabled(uint64_t menuHandle, int32_t commandId, bool enabled) {
  requireOwnerThread("ps_ui_menu_set_enabled");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  bool found = false;
  for (NSMenuItem *item in menu.itemArray) {
    if (item.action == @selector(menuCommand:) && item.tag == commandId) {
      item.enabled = enabled;
      found = true;
    }
  }
  if (found) {
    if (enabled) {
      state().disabledMenuItems.erase(commandId);
    } else {
      state().disabledMenuItems.insert(commandId);
    }
  }
  return found;
}

bool ps_ui_menu_follow_preview(uint64_t menuHandle, int32_t commandId) {
  requireOwnerThread("ps_ui_menu_follow_preview");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  bool found = false;
  for (NSMenuItem *item in menu.itemArray) {
    if (item.action == @selector(menuCommand:) && item.tag == commandId) {
      found = true;
    }
  }
  if (found) {
    state().previewMenuItems.insert(commandId);
  }
  return found;
}

bool ps_ui_menu_add_submenu(uint64_t menuHandle, const char *title, uint64_t submenuHandle) {
  requireOwnerThread("ps_ui_menu_add_submenu");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  NSMenu *child = usable() ? menuFor(submenuHandle) : nil;
  if (menu == nil || child == nil || menu == child || child.supermenu != nil) {
    return false;
  }
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:toNSString(title) action:nil keyEquivalent:@""];
  child.title = toNSString(title);
  item.submenu = child;
  [menu addItem:item];
  return true;
}

bool ps_ui_menu_clear(uint64_t menuHandle) {
  requireOwnerThread("ps_ui_menu_clear");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  [menu removeAllItems];
  return true;
}

int32_t ps_ui_menu_add_recent_files(uint64_t menuHandle, int32_t firstCommandId, int32_t maxItems) {
  requireOwnerThread("ps_ui_menu_add_recent_files");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil || maxItems <= 0) {
    return 0;
  }
  const std::vector<std::string> paths = recentFilePaths();
  int32_t added = 0;
  for (size_t i = 0; i < paths.size() && added < maxItems; ++i) {
    addMenuItem(menu, toNSString(primec::ui::recentFileTitle(paths, i).c_str()), @selector(menuCommand:),
                controller(), @"", 0, firstCommandId + static_cast<int32_t>(i));
    ++added;
  }
  return added;
}

bool ps_ui_menu_add_separator(uint64_t menuHandle) {
  requireOwnerThread("ps_ui_menu_add_separator");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  [menu addItem:[NSMenuItem separatorItem]];
  return true;
}

bool ps_ui_menu_add_standard(uint64_t menuHandle, int32_t standardId) {
  requireOwnerThread("ps_ui_menu_add_standard");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil) {
    return false;
  }
  // Titles and shortcuts come from the table the headless backend reports too.
  const primec::ui::StandardItemInfo info = primec::ui::standardItemInfo(standardId);
  if (info.title == nullptr) {
    return false;
  }
  SEL action = nil;
  id target = nil; // nil: the first responder, so the focused text view handles it
  NSInteger itemTag = 0;
  switch (standardId) {
  case PS_UI_STANDARD_UNDO: action = @selector(undo:); break;
  case PS_UI_STANDARD_REDO: action = @selector(redo:); break;
  case PS_UI_STANDARD_CUT: action = @selector(cut:); break;
  case PS_UI_STANDARD_COPY: action = @selector(copy:); break;
  case PS_UI_STANDARD_PASTE: action = @selector(paste:); break;
  case PS_UI_STANDARD_SELECT_ALL: action = @selector(selectAll:); break;
  case PS_UI_STANDARD_FIND:
    action = @selector(performTextFinderAction:);
    itemTag = NSTextFinderActionShowFindInterface;
    break;
  case PS_UI_STANDARD_QUIT:
    action = @selector(quitRequested:);
    target = controller();
    break;
  case PS_UI_STANDARD_ABOUT:
    action = @selector(orderFrontStandardAboutPanel:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_HIDE:
    action = @selector(hide:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_HIDE_OTHERS:
    action = @selector(hideOtherApplications:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_MINIMIZE: action = @selector(performMiniaturize:); break;
  case PS_UI_STANDARD_ZOOM: action = @selector(performZoom:); break;
  case PS_UI_STANDARD_BRING_ALL_TO_FRONT:
    action = @selector(arrangeInFront:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_FULL_SCREEN: action = @selector(toggleFullScreen:); break;
  case PS_UI_STANDARD_HELP:
    action = @selector(showHelp:);
    target = NSApp;
    break;
  case PS_UI_STANDARD_SHOW_TAB_BAR: action = @selector(toggleTabBar:); break;
  case PS_UI_STANDARD_MERGE_ALL_WINDOWS: action = @selector(mergeAllWindows:); break;
  case PS_UI_STANDARD_MOVE_TAB_TO_NEW_WINDOW: action = @selector(moveTabToNewWindow:); break;
  case PS_UI_STANDARD_NEXT_TAB: action = @selector(selectNextTab:); break;
  case PS_UI_STANDARD_PREVIOUS_TAB: action = @selector(selectPreviousTab:); break;
  default:
    return false;
  }
  NSString *key = nil;
  NSEventModifierFlags mask = 0;
  parseShortcut(info.shortcut, &key, &mask);
  addMenuItem(menu, toNSString(info.title), action, target, key, mask, itemTag);
  return true;
}

bool ps_ui_menu_bar_add_role(uint64_t menuHandle, int32_t role) {
  requireOwnerThread("ps_ui_menu_bar_add_role");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil || menu.supermenu != nil || role < PS_UI_MENU_ROLE_APP || role > PS_UI_MENU_ROLE_HELP) {
    return false;
  }
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:menu.title action:nil keyEquivalent:@""];
  item.submenu = menu;
  if (role == PS_UI_MENU_ROLE_APP) {
    if (NSApp.mainMenu.numberOfItems > 0) {
      [NSApp.mainMenu removeItemAtIndex:0]; // the default application menu
    }
    [NSApp.mainMenu insertItem:item atIndex:0];
  } else {
    [NSApp.mainMenu addItem:item];
    if (role == PS_UI_MENU_ROLE_WINDOW) {
      NSApp.windowsMenu = menu;
    } else {
      NSApp.helpMenu = menu;
    }
  }
  return true;
}

bool ps_ui_menu_bar_add(uint64_t menuHandle) {
  requireOwnerThread("ps_ui_menu_bar_add");
  NSMenu *menu = usable() ? menuFor(menuHandle) : nil;
  if (menu == nil || menu.supermenu != nil) {
    return false;
  }
  NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:menu.title action:nil keyEquivalent:@""];
  item.submenu = menu;
  [NSApp.mainMenu addItem:item];
  return true;
}

// ---- toolbar (docs/architecture/NativeUiPlan.md section 17) ------------------------------------------------------------

uint64_t ps_ui_toolbar_create(void) {
  requireOwnerThread("ps_ui_toolbar_create");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  if (!usable()) {
    return 0;
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  s.toolbarDescs[handle];
  return handle;
}

bool ps_ui_toolbar_add_button(uint64_t toolbar, const char *title, const char *symbol, int32_t commandId) {
  requireOwnerThread("ps_ui_toolbar_add_button");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  if (desc == nullptr) {
    return false;
  }
  ToolbarItemDesc item;
  item.title = title != nullptr ? title : "";
  item.symbol = symbol != nullptr ? symbol : "";
  item.id = commandId;
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_toolbar_add_segments(uint64_t toolbar, const char *titles, int32_t firstCommandId) {
  requireOwnerThread("ps_ui_toolbar_add_segments");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  if (desc == nullptr || titles == nullptr || *titles == '\0') {
    return false;
  }
  ToolbarItemDesc item;
  item.kind = ToolbarItemDesc::Kind::Segments;
  item.id = firstCommandId;
  std::string current;
  for (const char *p = titles; *p != '\0'; ++p) {
    if (*p == '|') {
      item.segments.push_back(current);
      current.clear();
    } else {
      current += *p;
    }
  }
  item.segments.push_back(current);
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_toolbar_add_menu(uint64_t toolbar, const char *title, const char *symbol, uint64_t menu) {
  requireOwnerThread("ps_ui_toolbar_add_menu");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  NSMenu *items = usable() ? menuFor(menu) : nil;
  if (desc == nullptr || items == nil || items.supermenu != nil) {
    return false;
  }
  ToolbarItemDesc item;
  item.kind = ToolbarItemDesc::Kind::Menu;
  item.title = title != nullptr ? title : "";
  item.symbol = symbol != nullptr ? symbol : "";
  item.menu = menu;
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_toolbar_add_separator(uint64_t toolbar) {
  requireOwnerThread("ps_ui_toolbar_add_separator");
  primec::ui::appkit::MemoryPhase memoryPhase("toolbar");
  ToolbarDesc *desc = usable() ? toolbarDesc(toolbar) : nullptr;
  if (desc == nullptr) {
    return false;
  }
  ToolbarItemDesc item;
  item.kind = ToolbarItemDesc::Kind::Separator;
  desc->items.push_back(std::move(item));
  return true;
}

bool ps_ui_window_set_toolbar(uint64_t window, uint64_t toolbar) {
  requireOwnerThread("ps_ui_window_set_toolbar");
  primec::ui::appkit::MemoryPhase memoryPhase("window_set_toolbar");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || (toolbar != 0 && toolbarDesc(toolbar) == nullptr)) {
    return false;
  }
  State &s = state();
  const auto shown = s.windowToolbars.find(window);
  if (toolbar != 0 && shown != s.windowToolbars.end() && w.toolbar == shown->second &&
      static_cast<PSToolbarDelegate *>(shown->second.delegate).toolbarHandle == toolbar) {
    return true; // the same toolbar again changes nothing
  }
  s.pendingToolbars.erase(window);
  if (toolbar == 0) {
    w.toolbar = nil;
    s.windowToolbars.erase(window);
    s.toolbarSelected.erase(window);
    applyWindowTitle(w);
    return true;
  }
  s.toolbarSelected.erase(window);
  if (isBackgroundTab(w)) {
    // Its toolbar (tens of milliseconds of layout each) comes when the tab is first shown.
    w.toolbar = nil;
    s.windowToolbars.erase(window);
    s.pendingToolbars[window] = toolbar;
    return true;
  }
  @autoreleasepool {
    NSToolbar *bar = [[NSToolbar alloc]
        initWithIdentifier:[NSString stringWithFormat:@"ps.toolbar.%llu.%llu", toolbar, window]];
    PSToolbarDelegate *delegate = [[PSToolbarDelegate alloc] init];
    delegate.toolbarHandle = toolbar;
    delegate.windowHandle = window;
    bar.delegate = delegate;
    objc_setAssociatedObject(bar, "ps.toolbar.delegate", delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    bar.displayMode = NSToolbarDisplayModeIconAndLabel;
    bar.allowsUserCustomization = NO;
    bar.autosavesConfiguration = NO;
    w.toolbar = bar;
    s.windowToolbars[window] = bar;
  }
  applyWindowTitle(w);
  return true;
}

bool ps_ui_window_toolbar_select(uint64_t window, int32_t commandId) {
  requireOwnerThread("ps_ui_window_toolbar_select");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  const auto bar = state().windowToolbars.find(window);
  const auto pending = state().pendingToolbars.find(window);
  if (w == nil || (bar == state().windowToolbars.end() && pending == state().pendingToolbars.end())) {
    return false;
  }
  // The control may not exist yet (items are built when the toolbar first needs them, or the whole toolbar when a
  // tab behind the selected one is shown): remember the choice too.
  const uint64_t handle = bar != state().windowToolbars.end()
                              ? ((PSToolbarDelegate *)bar->second.delegate).toolbarHandle
                              : pending->second;
  const auto described = state().toolbarDescs.find(handle);
  bool known = false;
  if (described != state().toolbarDescs.end()) {
    for (const ToolbarItemDesc &item : described->second.items) {
      known = known || (item.kind == ToolbarItemDesc::Kind::Segments && commandId >= item.id &&
                        commandId < item.id + static_cast<int32_t>(item.segments.size()));
    }
  }
  if (!known) {
    return false;
  }
  state().toolbarSelected[window] = commandId;
  if (bar == state().windowToolbars.end()) {
    return true;
  }
  for (NSToolbarItem *item in bar->second.items) {
    NSSegmentedControl *segments =
        [item.view isKindOfClass:[NSSegmentedControl class]] ? (NSSegmentedControl *)item.view : nil;
    if (segments != nil && commandId >= segments.tag && commandId < segments.tag + segments.segmentCount) {
      segments.selectedSegment = commandId - segments.tag;
    }
  }
  return true;
}

// ---- recent files & preferences ---------------------------------------------------------------------------

bool ps_ui_recent_add(const char *path) {
  requireOwnerThread("ps_ui_recent_add");
  if (!usable() || path == nullptr || *path == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.recentOverride.erase(std::remove(s.recentOverride.begin(), s.recentOverride.end(), std::string(path)),
                           s.recentOverride.end());
    s.recentOverride.insert(s.recentOverride.begin(), path);
    if (s.recentOverride.size() > 10) {
      s.recentOverride.resize(10);
    }
    return true;
  }
  std::vector<std::string> paths = recentFilePaths();
  paths.erase(std::remove(paths.begin(), paths.end(), std::string(path)), paths.end());
  paths.insert(paths.begin(), path);
  if (paths.size() > 10) {
    paths.resize(10);
  }
  storeRecentFilePaths(paths);
  if (s.firstFrameDone) {
    [NSDocumentController.sharedDocumentController
        noteNewRecentDocumentURL:[NSURL fileURLWithPath:toNSString(path)]];
  } else {
    // A document opened at launch: the system's entry (the document controller and a Spotlight donation) comes after
    // the first frame.
    s.recentAfterFirstFrame.emplace_back(path);
    watchForFirstFrame();
  }
  return true;
}

const char *ps_ui_recent_path(int32_t index) {
  requireOwnerThread("ps_ui_recent_path");
  State &s = state();
  const std::vector<std::string> paths = usable() ? recentFilePaths() : std::vector<std::string>();
  s.returnedText =
      index >= 0 && static_cast<size_t>(index) < paths.size() ? paths[static_cast<size_t>(index)] : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_recent_clear(void) {
  requireOwnerThread("ps_ui_recent_clear");
  if (!usable()) {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.recentOverride.clear();
  } else {
    storeRecentFilePaths({});
    [NSDocumentController.sharedDocumentController clearRecentDocuments:nil];
  }
  return true;
}

bool ps_ui_pref_get_bool(const char *key, bool fallback) {
  requireOwnerThread("ps_ui_pref_get_bool");
  if (!usable() || key == nullptr || *key == '\0') {
    return fallback;
  }
  State &s = state();
  if (const auto it = s.prefOverrides.find(key); it != s.prefOverrides.end()) {
    return it->second;
  }
  if (s.prefOverridesActive) {
    return fallback;
  }
  NSString *name = [@"ps.pref." stringByAppendingString:toNSString(key)];
  NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
  return [defaults objectForKey:name] != nil ? [defaults boolForKey:name] : fallback;
}

bool ps_ui_pref_set_bool(const char *key, bool value) {
  requireOwnerThread("ps_ui_pref_set_bool");
  if (!usable() || key == nullptr || *key == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.prefOverrides[key] = value;
    return true;
  }
  [NSUserDefaults.standardUserDefaults setBool:value forKey:[@"ps.pref." stringByAppendingString:toNSString(key)]];
  return true;
}

int32_t ps_ui_pref_get_int(const char *key, int32_t fallback) {
  requireOwnerThread("ps_ui_pref_get_int");
  if (!usable() || key == nullptr || *key == '\0') {
    return fallback;
  }
  State &s = state();
  if (const auto it = s.intOverrides.find(key); it != s.intOverrides.end()) {
    return it->second;
  }
  if (s.prefOverridesActive) {
    return fallback;
  }
  NSString *name = [@"ps.pref." stringByAppendingString:toNSString(key)];
  NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
  return [defaults objectForKey:name] != nil ? static_cast<int32_t>([defaults integerForKey:name]) : fallback;
}

bool ps_ui_pref_set_int(const char *key, int32_t value) {
  requireOwnerThread("ps_ui_pref_set_int");
  if (!usable() || key == nullptr || *key == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.intOverrides[key] = value;
    return true;
  }
  [NSUserDefaults.standardUserDefaults setInteger:value forKey:[@"ps.pref." stringByAppendingString:toNSString(key)]];
  return true;
}

bool ps_ui_pref_list_clear(const char *key) {
  requireOwnerThread("ps_ui_pref_list_clear");
  if (!usable() || key == nullptr || *key == '\0') {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.listOverrides[key].clear();
  } else {
    [NSUserDefaults.standardUserDefaults setObject:@[] forKey:listName(key)];
  }
  return true;
}

bool ps_ui_pref_list_add(const char *key, const char *text) {
  requireOwnerThread("ps_ui_pref_list_add");
  if (!usable() || key == nullptr || *key == '\0' || text == nullptr) {
    return false;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    s.listOverrides[key].push_back(text);
  } else {
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    NSMutableArray *items = [([defaults arrayForKey:listName(key)] ?: @[]) mutableCopy];
    [items addObject:toNSString(text)];
    [defaults setObject:items forKey:listName(key)];
  }
  return true;
}

int32_t ps_ui_pref_list_count(const char *key) {
  requireOwnerThread("ps_ui_pref_list_count");
  if (!usable() || key == nullptr || *key == '\0') {
    return 0;
  }
  State &s = state();
  if (s.prefOverridesActive) {
    const auto it = s.listOverrides.find(key);
    return it != s.listOverrides.end() ? static_cast<int32_t>(it->second.size()) : 0;
  }
  return static_cast<int32_t>([NSUserDefaults.standardUserDefaults arrayForKey:listName(key)].count);
}

const char *ps_ui_pref_list_get(const char *key, int32_t index) {
  requireOwnerThread("ps_ui_pref_list_get");
  State &s = state();
  s.returnedText.clear();
  if (usable() && key != nullptr && *key != '\0' && index >= 0) {
    if (s.prefOverridesActive) {
      const auto it = s.listOverrides.find(key);
      if (it != s.listOverrides.end() && static_cast<size_t>(index) < it->second.size()) {
        s.returnedText = it->second[static_cast<size_t>(index)];
      }
    } else {
      NSArray *items = [NSUserDefaults.standardUserDefaults arrayForKey:listName(key)];
      if (static_cast<NSUInteger>(index) < items.count &&
          [items[static_cast<NSUInteger>(index)] isKindOfClass:NSString.class]) {
        s.returnedText = [items[static_cast<NSUInteger>(index)] UTF8String];
      }
    }
  }
  return s.returnedText.c_str();
}

} // extern "C"
