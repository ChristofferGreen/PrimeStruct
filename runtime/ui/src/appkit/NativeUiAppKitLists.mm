// Single-column list, multi-column table, and view-based rich list controls for the AppKit backend.

#include "NativeUiAppKitState.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace primec::ui::appkit::detail;

// A list's rows, and the selection the user makes in it.
@interface PSListModel : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(nonatomic, strong) NSMutableArray<NSString *> *items;
@property(nonatomic, weak) NSTableView *table;
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet; // the program changes the list: no event
@end

@implementation PSListModel
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
  return static_cast<NSInteger>(self.items.count);
}

- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)column row:(NSInteger)row {
  return row >= 0 && static_cast<NSUInteger>(row) < self.items.count ? self.items[static_cast<NSUInteger>(row)] : @"";
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
  if (!self.quiet) {
    enqueue(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(self.handle), self.handle);
  }
}
@end

// Multi-column table model with double-click activation and row context menu support.
@interface PSTableModel : NSObject <NSTableViewDataSource, NSTableViewDelegate, NSMenuDelegate>
@property(nonatomic, strong) NSMutableArray<NSString *> *rowIds;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *rows;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *contextMenuItems;
@property(nonatomic, weak) NSTableView *table;
@property(nonatomic) uint64_t handle;
@property(nonatomic) NSUInteger columnCount;
@property(nonatomic) NSInteger clickedRow;
@property(nonatomic) BOOL quiet;
- (void)rowDoubleClicked:(id)sender;
- (void)contextMenuAction:(NSMenuItem *)sender;
@end

@implementation PSTableModel
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
  return static_cast<NSInteger>(self.rowIds.count);
}

- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)column row:(NSInteger)row {
  if (row < 0 || static_cast<NSUInteger>(row) >= self.rows.count) {
    return @"";
  }
  NSArray<NSString *> *cells = self.rows[static_cast<NSUInteger>(row)];
  const NSInteger colIndex = [column.identifier integerValue];
  if (colIndex < 0 || static_cast<NSUInteger>(colIndex) >= cells.count) {
    return @"";
  }
  return cells[static_cast<NSUInteger>(colIndex)];
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
  if (self.quiet) {
    return;
  }
  const NSInteger row = self.table.selectedRow;
  std::string rowId;
  if (row >= 0 && static_cast<NSUInteger>(row) < self.rowIds.count) {
    const char *utf8 = self.rowIds[static_cast<NSUInteger>(row)].UTF8String;
    if (utf8 != nullptr) {
      rowId = utf8;
    }
  }
  enqueue(PS_UI_EVENT_TABLE_SELECTION_CHANGED, windowOfControl(self.handle), self.handle, 0, std::move(rowId));
}

- (void)rowDoubleClicked:(id)sender {
  NSInteger row = self.table.clickedRow;
  if (row < 0) {
    row = self.table.selectedRow;
  }
  if (row < 0 || static_cast<NSUInteger>(row) >= self.rowIds.count) {
    return;
  }
  const char *utf8 = self.rowIds[static_cast<NSUInteger>(row)].UTF8String;
  enqueue(PS_UI_EVENT_TABLE_ROW_ACTIVATED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}

- (void)menuNeedsUpdate:(NSMenu *)menu {
  [menu removeAllItems];
  const NSInteger row = self.table.clickedRow;
  self.clickedRow = row;
  if (row < 0 || static_cast<NSUInteger>(row) >= self.rowIds.count || self.contextMenuItems.count == 0) {
    return;
  }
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
    item.representedObject = pair[0];
    [menu addItem:item];
  }
}

- (void)contextMenuAction:(NSMenuItem *)sender {
  if (self.clickedRow < 0 || static_cast<NSUInteger>(self.clickedRow) >= self.rowIds.count) {
    return;
  }
  NSString *rowId = self.rowIds[static_cast<NSUInteger>(self.clickedRow)];
  NSString *itemId = sender.representedObject;
  std::string payload = (rowId.UTF8String != nullptr ? rowId.UTF8String : "");
  payload.push_back('\x1F');
  payload += (itemId.UTF8String != nullptr ? itemId.UTF8String : "");
  enqueue(PS_UI_EVENT_TABLE_CONTEXT_MENU, windowOfControl(self.handle), self.handle, 0, std::move(payload));
}
@end

// Item entry for PSRichListModel.
@interface PSRichListItemObj : NSObject
@property(nonatomic, copy) NSString *itemId;
@property(nonatomic) int32_t depth;
@property(nonatomic) BOOL hasChildren;
@property(nonatomic) BOOL expanded;
@property(nonatomic, copy) NSString *title;
@property(nonatomic, copy) NSString *subtitle;
@property(nonatomic, copy) NSString *meta;
@property(nonatomic, copy) NSString *badge;
@property(nonatomic, copy) NSString *colorHex;
@end

@implementation PSRichListItemObj
@end

// View-based rich list cell and row views (styles: 0 = workspace_2line, 1 = sidebar_compact, 2 = repo_compact).
@interface PSRichListCellView : NSTableCellView
@property(nonatomic, weak) NSButton *disclosureButton;
@property(nonatomic, weak) NSTextField *titleLabel;
@property(nonatomic, weak) NSTextField *subtitleLabel;
@property(nonatomic, weak) NSTextField *metaLabel;
@property(nonatomic, weak) NSTextField *badgeLabel;
@property(nonatomic) BOOL hasBadgePill;
@property(nonatomic) BOOL emphasizedRow;
@property(nonatomic) int32_t treeDepth;
@property(nonatomic) CGFloat baseLeadingPad;
@end

@implementation PSRichListCellView
- (void)setBackgroundStyle:(NSBackgroundStyle)backgroundStyle {
  [super setBackgroundStyle:backgroundStyle];
  const BOOL emphasized = (backgroundStyle == NSBackgroundStyleEmphasized);
  if (self.emphasizedRow != emphasized) {
    self.emphasizedRow = emphasized;
    if (self.treeDepth > 0) {
      self.needsDisplay = YES;
    }
  }
  if (self.disclosureButton != nil) {
    if (@available(macOS 10.14, *)) {
      self.disclosureButton.contentTintColor =
          emphasized ? NSColor.alternateSelectedControlTextColor : NSColor.secondaryLabelColor;
    }
  }
  if (self.titleLabel != nil) {
    self.titleLabel.textColor = emphasized ? NSColor.alternateSelectedControlTextColor : NSColor.labelColor;
  }
  if (self.subtitleLabel != nil) {
    self.subtitleLabel.textColor =
        emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.85]
                   : NSColor.secondaryLabelColor;
  }
  if (self.metaLabel != nil) {
    self.metaLabel.textColor =
        emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.80]
                   : NSColor.secondaryLabelColor;
  }
  if (self.badgeLabel != nil) {
    self.badgeLabel.textColor =
        emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.90]
                   : NSColor.secondaryLabelColor;
    if (self.hasBadgePill && self.badgeLabel.wantsLayer) {
      self.badgeLabel.layer.backgroundColor =
          (emphasized ? [NSColor.alternateSelectedControlTextColor colorWithAlphaComponent:0.22]
                      : [NSColor.labelColor colorWithAlphaComponent:0.08])
              .CGColor;
    }
  }
}

- (void)drawRect:(NSRect)dirtyRect {
  [super drawRect:dirtyRect];
  if (self.treeDepth <= 0) {
    return;
  }
  NSColor *guideColor = self.emphasizedRow ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.35]
                                           : [NSColor.separatorColor colorWithAlphaComponent:0.55];
  [guideColor setStroke];
  const NSRect bounds = self.bounds;
  const CGFloat midY = std::floor(NSMidY(bounds)) + 0.5;
  NSBezierPath *guides = [NSBezierPath bezierPath];
  guides.lineWidth = 1.0;
  for (int32_t level = 0; level < self.treeDepth; ++level) {
    const CGFloat gx = self.baseLeadingPad + static_cast<CGFloat>(level) * 16.0 + 7.5;
    [guides moveToPoint:NSMakePoint(gx, NSMinY(bounds))];
    [guides lineToPoint:NSMakePoint(gx, NSMaxY(bounds))];
    if (level == self.treeDepth - 1) {
      [guides moveToPoint:NSMakePoint(gx, midY)];
      [guides lineToPoint:NSMakePoint(gx + 6.0, midY)];
    }
  }
  [guides stroke];
}
@end

@interface PSSidebarTableRowView : NSTableRowView
@end

@implementation PSSidebarTableRowView
- (NSBackgroundStyle)interiorBackgroundStyle {
  return (self.selected && self.emphasized) ? NSBackgroundStyleEmphasized : NSBackgroundStyleNormal;
}

- (void)drawSelectionInRect:(NSRect)dirtyRect {
  if (self.selectionHighlightStyle == NSTableViewSelectionHighlightStyleNone) {
    return;
  }
  const NSRect pillRect = NSInsetRect(self.bounds, 0.0, 1.0);
  NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pillRect xRadius:6.0 yRadius:6.0];
  NSColor *fill = self.emphasized ? NSColor.selectedContentBackgroundColor
                                  : NSColor.unemphasizedSelectedContentBackgroundColor;
  [fill setFill];
  [path fill];
}
@end

// View-based rich list model (styles: 0 = workspace_2line, 1 = sidebar_compact, 2 = repo_compact).
@interface PSRichListModel : NSObject <NSTableViewDataSource, NSTableViewDelegate, NSMenuDelegate>
@property(nonatomic, strong) NSMutableArray<PSRichListItemObj *> *items;
@property(nonatomic, strong) NSMutableArray<NSArray<NSString *> *> *contextMenuItems;
@property(nonatomic, weak) NSTableView *table;
@property(nonatomic, strong) NSLayoutConstraint *heightConstraint;
@property(nonatomic) uint64_t handle;
@property(nonatomic) int32_t style;
@property(nonatomic) NSInteger clickedRow;
@property(nonatomic) BOOL quiet;
- (void)updateCompactHeight;
- (void)rowDoubleClicked:(id)sender;
- (void)disclosureClicked:(NSButton *)sender;
- (BOOL)handleHorizontalArrow:(BOOL)isRight;
- (void)contextMenuAction:(NSMenuItem *)sender;
@end

@interface PSRichListTableView : NSTableView
@property(nonatomic, weak) PSRichListModel *richModel;
@end

@implementation PSRichListTableView
- (void)keyDown:(NSEvent *)event {
  const NSEventModifierFlags disallowed =
      NSEventModifierFlagCommand | NSEventModifierFlagOption | NSEventModifierFlagControl;
  if (self.richModel != nil && (event.modifierFlags & disallowed) == 0) {
    NSString *chars = event.charactersIgnoringModifiers;
    const unichar ch = chars.length > 0 ? [chars characterAtIndex:0] : 0;
    const BOOL isLeft = (event.keyCode == 123 || ch == NSLeftArrowFunctionKey);
    const BOOL isRight = (event.keyCode == 124 || ch == NSRightArrowFunctionKey);
    if ((isLeft || isRight) && [self.richModel handleHorizontalArrow:isRight]) {
      return;
    }
  }
  [super keyDown:event];
}
@end

@implementation PSRichListModel
- (void)updateCompactHeight {
  if (self.style != PS_UI_RICH_LIST_REPO_COMPACT || self.heightConstraint == nil) {
    return;
  }
  const CGFloat count = static_cast<CGFloat>(self.items.count);
  const CGFloat desired = std::max<CGFloat>(36.0, std::min<CGFloat>(220.0, count * 32.0 + 8.0));
  self.heightConstraint.constant = desired;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
  return static_cast<NSInteger>(self.items.count);
}

- (CGFloat)tableView:(NSTableView *)tableView heightOfRow:(NSInteger)row {
  if (self.style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    return 28.0;
  }
  if (self.style == PS_UI_RICH_LIST_REPO_COMPACT) {
    return 32.0;
  }
  return 56.0;
}

- (NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row {
  if (self.style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    return [[PSSidebarTableRowView alloc] initWithFrame:NSZeroRect];
  }
  return nil;
}

- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count) {
    return nil;
  }
  PSRichListItemObj *item = self.items[static_cast<NSUInteger>(row)];
  PSRichListCellView *cell = [[PSRichListCellView alloc] initWithFrame:NSZeroRect];
  cell.translatesAutoresizingMaskIntoConstraints = NO;

  NSColor *dotColor = nil;
  if (item.colorHex.length > 0 && parseHexColor(item.colorHex.UTF8String, &dotColor) && dotColor != nil) {
    // parsed successfully
  } else {
    dotColor = NSColor.tertiaryLabelColor;
  }

  const CGFloat basePad = (self.style == PS_UI_RICH_LIST_WORKSPACE_2LINE) ? 12.0 : 10.0;
  const CGFloat leadingOffset = basePad + static_cast<CGFloat>(item.depth) * 16.0;
  cell.treeDepth = item.depth;
  cell.baseLeadingPad = basePad;

  const CGFloat dotSize = (self.style == PS_UI_RICH_LIST_WORKSPACE_2LINE) ? 10.0 : 8.0;
  NSView *dot = [[NSView alloc] initWithFrame:NSZeroRect];
  dot.translatesAutoresizingMaskIntoConstraints = NO;
  dot.wantsLayer = YES;
  dot.layer.cornerRadius = dotSize / 2.0;
  dot.layer.backgroundColor = dotColor.CGColor;
  [cell addSubview:dot];

  NSLayoutXAxisAnchor *dotLeadingAnchor = cell.leadingAnchor;
  CGFloat dotLeadingConstant = leadingOffset;
  if (item.hasChildren) {
    NSButton *chevron = [[NSButton alloc] initWithFrame:NSZeroRect];
    chevron.translatesAutoresizingMaskIntoConstraints = NO;
    chevron.bordered = NO;
    chevron.bezelStyle = NSBezelStyleRegularSquare;
    [chevron setButtonType:NSButtonTypeMomentaryChange];
    chevron.refusesFirstResponder = YES;
    chevron.identifier = item.itemId ?: @"";
    chevron.target = self;
    chevron.action = @selector(disclosureClicked:);
    NSImage *chevronImg = nil;
    if (@available(macOS 11.0, *)) {
      NSString *sym = item.expanded ? @"chevron.down" : @"chevron.right";
      chevronImg = [NSImage imageWithSystemSymbolName:sym
                             accessibilityDescription:item.expanded ? @"Collapse" : @"Expand"];
      if (chevronImg != nil) {
        NSImageSymbolConfiguration *cfg =
            [NSImageSymbolConfiguration configurationWithPointSize:10.0 weight:NSFontWeightSemibold];
        chevronImg = [chevronImg imageWithSymbolConfiguration:cfg];
      }
    }
    if (chevronImg != nil) {
      chevron.image = chevronImg;
      chevron.imagePosition = NSImageOnly;
      chevron.imageScaling = NSImageScaleProportionallyDown;
    } else {
      chevron.title = item.expanded ? @"▾" : @"▸";
      chevron.font = [NSFont systemFontOfSize:11.0 weight:NSFontWeightSemibold];
    }
    if (@available(macOS 10.14, *)) {
      chevron.contentTintColor = NSColor.secondaryLabelColor;
    }
    [cell addSubview:chevron];
    cell.disclosureButton = chevron;
    [NSLayoutConstraint activateConstraints:@[
      [chevron.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:leadingOffset],
      [chevron.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [chevron.widthAnchor constraintEqualToConstant:18.0],
      [chevron.heightAnchor constraintEqualToConstant:18.0],
    ]];
    dotLeadingAnchor = chevron.trailingAnchor;
    dotLeadingConstant = 2.0;
  }
  [NSLayoutConstraint activateConstraints:@[
    [dot.leadingAnchor constraintEqualToAnchor:dotLeadingAnchor constant:dotLeadingConstant],
    [dot.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
    [dot.widthAnchor constraintEqualToConstant:dotSize],
    [dot.heightAnchor constraintEqualToConstant:dotSize],
  ]];

  if (self.style == PS_UI_RICH_LIST_WORKSPACE_2LINE) {
    NSTextField *titleLabel = [NSTextField labelWithString:item.title ?: @""];
    titleLabel.font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
    titleLabel.textColor = NSColor.labelColor;
    titleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    titleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [titleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *subtitleLabel = [NSTextField labelWithString:item.subtitle ?: @""];
    subtitleLabel.font = [NSFont systemFontOfSize:12 weight:NSFontWeightRegular];
    subtitleLabel.textColor = NSColor.secondaryLabelColor;
    subtitleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    subtitleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [subtitleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 5
                                            forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *badgeLabel = [NSTextField labelWithString:item.badge ?: @""];
    badgeLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightMedium];
    badgeLabel.textColor = NSColor.secondaryLabelColor;
    badgeLabel.alignment = NSTextAlignmentRight;
    badgeLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [badgeLabel setContentHuggingPriority:NSLayoutPriorityRequired
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    [badgeLabel setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *metaLabel = [NSTextField labelWithString:item.meta ?: @""];
    metaLabel.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    metaLabel.textColor = NSColor.secondaryLabelColor;
    metaLabel.lineBreakMode = NSLineBreakByTruncatingMiddle;
    metaLabel.translatesAutoresizingMaskIntoConstraints = NO;

    [cell addSubview:titleLabel];
    [cell addSubview:subtitleLabel];
    [cell addSubview:badgeLabel];
    [cell addSubview:metaLabel];
    cell.textField = titleLabel;
    cell.titleLabel = titleLabel;
    cell.subtitleLabel = subtitleLabel;
    cell.badgeLabel = badgeLabel;
    cell.metaLabel = metaLabel;

    [NSLayoutConstraint activateConstraints:@[
      [titleLabel.leadingAnchor constraintEqualToAnchor:dot.trailingAnchor constant:10],
      [titleLabel.topAnchor constraintEqualToAnchor:cell.topAnchor constant:9],

      [subtitleLabel.leadingAnchor constraintEqualToAnchor:titleLabel.trailingAnchor constant:8],
      [subtitleLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],
      [subtitleLabel.trailingAnchor constraintLessThanOrEqualToAnchor:badgeLabel.leadingAnchor constant:-8],

      [badgeLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-12],
      [badgeLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],

      [metaLabel.leadingAnchor constraintEqualToAnchor:titleLabel.leadingAnchor],
      [metaLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-12],
      [metaLabel.topAnchor constraintEqualToAnchor:titleLabel.bottomAnchor constant:4],
    ]];
  } else if (self.style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    NSTextField *titleLabel = [NSTextField labelWithString:item.title ?: @""];
    titleLabel.font = [NSFont systemFontOfSize:13 weight:NSFontWeightRegular];
    titleLabel.textColor = NSColor.labelColor;
    titleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    titleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [titleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *badgeLabel = [NSTextField labelWithString:item.badge ?: @""];
    badgeLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightSemibold];
    badgeLabel.textColor = NSColor.secondaryLabelColor;
    badgeLabel.alignment = NSTextAlignmentCenter;
    badgeLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [badgeLabel setContentHuggingPriority:NSLayoutPriorityRequired
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    [badgeLabel setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];
    if (item.badge.length > 0) {
      badgeLabel.wantsLayer = YES;
      badgeLabel.layer.cornerRadius = 7.0;
      badgeLabel.layer.backgroundColor = [NSColor.labelColor colorWithAlphaComponent:0.08].CGColor;
    }

    [cell addSubview:titleLabel];
    [cell addSubview:badgeLabel];
    cell.textField = titleLabel;
    cell.titleLabel = titleLabel;
    cell.badgeLabel = badgeLabel;
    cell.hasBadgePill = (item.badge.length > 0);

    [NSLayoutConstraint activateConstraints:@[
      [titleLabel.leadingAnchor constraintEqualToAnchor:dot.trailingAnchor constant:8],
      [titleLabel.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [titleLabel.trailingAnchor constraintLessThanOrEqualToAnchor:badgeLabel.leadingAnchor constant:-8],

      [badgeLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-10],
      [badgeLabel.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [badgeLabel.widthAnchor constraintGreaterThanOrEqualToConstant:item.badge.length > 0 ? 22.0 : 0.0],
    ]];
  } else {
    // PS_UI_RICH_LIST_REPO_COMPACT (32pt)
    NSTextField *titleLabel = [NSTextField labelWithString:item.title ?: @""];
    titleLabel.font = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightMedium];
    titleLabel.textColor = NSColor.labelColor;
    titleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    titleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [titleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *subtitleLabel = [NSTextField labelWithString:item.subtitle ?: @""];
    subtitleLabel.font = [NSFont systemFontOfSize:11 weight:NSFontWeightRegular];
    subtitleLabel.textColor = NSColor.secondaryLabelColor;
    subtitleLabel.lineBreakMode = NSLineBreakByTruncatingTail;
    subtitleLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [subtitleLabel setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 5
                                            forOrientation:NSLayoutConstraintOrientationHorizontal];

    NSTextField *badgeLabel = [NSTextField labelWithString:item.badge ?: @""];
    badgeLabel.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
    badgeLabel.textColor = NSColor.secondaryLabelColor;
    badgeLabel.alignment = NSTextAlignmentRight;
    badgeLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [badgeLabel setContentHuggingPriority:NSLayoutPriorityRequired
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    [badgeLabel setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                         forOrientation:NSLayoutConstraintOrientationHorizontal];

    [cell addSubview:titleLabel];
    [cell addSubview:subtitleLabel];
    [cell addSubview:badgeLabel];
    cell.textField = titleLabel;
    cell.titleLabel = titleLabel;
    cell.subtitleLabel = subtitleLabel;
    cell.badgeLabel = badgeLabel;

    [NSLayoutConstraint activateConstraints:@[
      [titleLabel.leadingAnchor constraintEqualToAnchor:dot.trailingAnchor constant:8],
      [titleLabel.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],

      [subtitleLabel.leadingAnchor constraintEqualToAnchor:titleLabel.trailingAnchor constant:8],
      [subtitleLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],
      [subtitleLabel.trailingAnchor constraintLessThanOrEqualToAnchor:badgeLabel.leadingAnchor constant:-8],

      [badgeLabel.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-10],
      [badgeLabel.firstBaselineAnchor constraintEqualToAnchor:titleLabel.firstBaselineAnchor],
    ]];
  }
  return cell;
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
  if (self.quiet) {
    return;
  }
  const NSInteger row = self.table.selectedRow;
  std::string itemId;
  if (row >= 0 && static_cast<NSUInteger>(row) < self.items.count) {
    const char *utf8 = self.items[static_cast<NSUInteger>(row)].itemId.UTF8String;
    if (utf8 != nullptr) {
      itemId = utf8;
    }
  }
  enqueue(PS_UI_EVENT_TABLE_SELECTION_CHANGED, windowOfControl(self.handle), self.handle, 0, std::move(itemId));
}

- (void)disclosureClicked:(NSButton *)sender {
  NSString *itemId = nil;
  const NSInteger row = self.table != nil ? [self.table rowForView:sender] : -1;
  if (row >= 0 && static_cast<NSUInteger>(row) < self.items.count) {
    itemId = self.items[static_cast<NSUInteger>(row)].itemId;
  } else {
    itemId = sender.identifier;
  }
  if (itemId == nil) {
    return;
  }
  const char *utf8 = itemId.UTF8String;
  enqueue(PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
  wakeEventLoop();
}

- (BOOL)handleHorizontalArrow:(BOOL)isRight {
  const NSInteger row = self.table != nil ? self.table.selectedRow : -1;
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count) {
    return NO;
  }
  PSRichListItemObj *item = self.items[static_cast<NSUInteger>(row)];
  if (!item.hasChildren || ((isRight && item.expanded) || (!isRight && !item.expanded))) {
    return NO;
  }
  const char *utf8 = item.itemId.UTF8String;
  enqueue(PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
  wakeEventLoop();
  return YES;
}

- (void)rowDoubleClicked:(id)sender {
  NSInteger row = self.table.clickedRow;
  if (row < 0) {
    row = self.table.selectedRow;
  }
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count) {
    return;
  }
  const char *utf8 = self.items[static_cast<NSUInteger>(row)].itemId.UTF8String;
  enqueue(PS_UI_EVENT_TABLE_ROW_ACTIVATED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}

- (void)menuNeedsUpdate:(NSMenu *)menu {
  [menu removeAllItems];
  const NSInteger row = self.table.clickedRow;
  self.clickedRow = row;
  if (row < 0 || static_cast<NSUInteger>(row) >= self.items.count || self.contextMenuItems.count == 0) {
    return;
  }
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
    item.representedObject = pair[0];
    [menu addItem:item];
  }
}

- (void)contextMenuAction:(NSMenuItem *)sender {
  if (self.clickedRow < 0 || static_cast<NSUInteger>(self.clickedRow) >= self.items.count) {
    return;
  }
  NSString *rowId = self.items[static_cast<NSUInteger>(self.clickedRow)].itemId;
  NSString *itemId = sender.representedObject;
  std::string payload = (rowId.UTF8String != nullptr ? rowId.UTF8String : "");
  payload.push_back('\x1F');
  payload += (itemId.UTF8String != nullptr ? itemId.UTF8String : "");
  enqueue(PS_UI_EVENT_TABLE_CONTEXT_MENU, windowOfControl(self.handle), self.handle, 0, std::move(payload));
}
@end

namespace {

PSListModel *listModel(uint64_t list) {
  ControlInfo *info = controlOfKind(list, ControlInfo::Kind::List);
  return info != nullptr ? (PSListModel *)info->model : nil;
}

PSTableModel *tableModel(uint64_t table) {
  ControlInfo *info = controlOfKind(table, ControlInfo::Kind::Table);
  return info != nullptr ? (PSTableModel *)info->model : nil;
}

PSRichListModel *richListModel(uint64_t list) {
  ControlInfo *info = controlOfKind(list, ControlInfo::Kind::RichList);
  return info != nullptr ? (PSRichListModel *)info->model : nil;
}

void parseContextMenuItems(const char *itemsUs, NSMutableArray<NSArray<NSString *> *> *out) {
  [out removeAllObjects];
  for (const std::string &entry : splitUs(itemsUs)) {
    const size_t tab = entry.find('\t');
    const std::string actionId = tab == std::string::npos ? entry : entry.substr(0, tab);
    if (actionId == "-") {
      [out addObject:@[ @"-" ]];
      continue;
    }
    if (tab == std::string::npos || tab == 0 || tab + 1 >= entry.size()) {
      continue;
    }
    [out addObject:@[ toNSString(actionId.c_str()), toNSString(entry.substr(tab + 1).c_str()) ]];
  }
}

bool addRichListItem(PSRichListModel *model,
                     const char *itemId,
                     int32_t depth,
                     bool hasChildren,
                     bool expanded,
                     const char *title,
                     const char *subtitle,
                     const char *meta,
                     const char *badge,
                     const char *colorHex) {
  if (model == nil || itemId == nullptr || title == nullptr) {
    return false;
  }
  PSRichListItemObj *item = [[PSRichListItemObj alloc] init];
  item.itemId = toNSString(itemId);
  item.depth = std::clamp<int32_t>(depth, 0, 12);
  item.hasChildren = hasChildren ? YES : NO;
  item.expanded = expanded ? YES : NO;
  item.title = toNSString(title);
  item.subtitle = toNSString(subtitle);
  item.meta = toNSString(meta);
  item.badge = toNSString(badge);
  item.colorHex = toNSString(colorHex);
  model.quiet = YES;
  [model.items addObject:item];
  [model.table reloadData];
  [model updateCompactHeight];
  model.quiet = NO;
  return true;
}

} // namespace

extern "C" {

// ---- lists --------------------------------------------------------------------------------------------------

uint64_t ps_ui_list_create(void) {
  requireOwnerThread("ps_ui_list_create");
  if (!usable()) {
    return 0;
  }
  PSListModel *model = [[PSListModel alloc] init];
  model.items = [NSMutableArray array];
  NSTableView *table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"text"];
  column.resizingMask = NSTableColumnAutoresizingMask;
  [table addTableColumn:column];
  table.headerView = nil;
  table.allowsMultipleSelection = YES;
  table.allowsEmptySelection = YES;
  table.usesAlternatingRowBackgroundColors = YES;
  table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  table.dataSource = model;
  table.delegate = model;
  model.table = table;
  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.documentView = table;
  scroll.hasVerticalScroller = YES;
  scroll.borderType = NSBezelBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.widthAnchor constraintEqualToConstant:520].active = YES;
  [scroll.heightAnchor constraintEqualToConstant:260].active = YES;
  const uint64_t handle = createControl(ControlInfo::Kind::List, scroll);
  model.handle = handle;
  state().controls[handle].model = model;
  return handle;
}

bool ps_ui_list_add_item(uint64_t list, const char *text) {
  requireOwnerThread("ps_ui_list_add_item");
  PSListModel *model = listModel(list);
  if (model == nil || text == nullptr) {
    return false;
  }
  model.quiet = YES;
  [model.items addObject:toNSString(text)];
  [model.table reloadData];
  model.quiet = NO;
  return true;
}

bool ps_ui_list_set_item(uint64_t list, int32_t index, const char *text) {
  requireOwnerThread("ps_ui_list_set_item");
  PSListModel *model = listModel(list);
  if (model == nil || text == nullptr || index < 0 || static_cast<NSUInteger>(index) >= model.items.count) {
    return false;
  }
  model.quiet = YES;
  model.items[static_cast<NSUInteger>(index)] = toNSString(text);
  [model.table reloadDataForRowIndexes:[NSIndexSet indexSetWithIndex:static_cast<NSUInteger>(index)]
                         columnIndexes:[NSIndexSet indexSetWithIndex:0]];
  model.quiet = NO;
  return true;
}

int32_t ps_ui_list_item_count(uint64_t list) {
  requireOwnerThread("ps_ui_list_item_count");
  PSListModel *model = listModel(list);
  return model != nil ? static_cast<int32_t>(model.items.count) : 0;
}

bool ps_ui_list_set_selected(uint64_t list, int32_t index, bool selected) {
  requireOwnerThread("ps_ui_list_set_selected");
  PSListModel *model = listModel(list);
  if (model == nil || index < 0 || static_cast<NSUInteger>(index) >= model.items.count) {
    return false;
  }
  model.quiet = YES;
  if (selected) {
    [model.table selectRowIndexes:[NSIndexSet indexSetWithIndex:static_cast<NSUInteger>(index)] byExtendingSelection:YES];
  } else {
    [model.table deselectRow:index];
  }
  model.quiet = NO;
  return true;
}

bool ps_ui_list_is_selected(uint64_t list, int32_t index) {
  requireOwnerThread("ps_ui_list_is_selected");
  PSListModel *model = listModel(list);
  return model != nil && index >= 0 && [model.table isRowSelected:index];
}

// ---- multi-column tables ----------------------------------------------------------------------------------

uint64_t ps_ui_table_create(uint64_t parent, const char *columnsUs) {
  requireOwnerThread("ps_ui_table_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  const std::vector<std::string> headers = splitUs(columnsUs);
  if (headers.empty()) {
    return 0;
  }
  PSTableModel *model = [[PSTableModel alloc] init];
  model.rowIds = [NSMutableArray array];
  model.rows = [NSMutableArray array];
  model.contextMenuItems = [NSMutableArray array];
  model.columnCount = headers.size();
  model.clickedRow = -1;

  NSTableView *table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  for (size_t i = 0; i < headers.size(); ++i) {
    NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:[NSString stringWithFormat:@"%zu", i]];
    column.title = toNSString(headers[i].c_str());
    column.editable = NO;
    column.resizingMask = NSTableColumnAutoresizingMask | NSTableColumnUserResizingMask;
    [table addTableColumn:column];
  }
  table.allowsMultipleSelection = NO;
  table.allowsEmptySelection = YES;
  table.usesAlternatingRowBackgroundColors = YES;
  table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  table.dataSource = model;
  table.delegate = model;
  table.target = model;
  table.doubleAction = @selector(rowDoubleClicked:);

  NSMenu *contextMenu = [[NSMenu alloc] initWithTitle:@""];
  contextMenu.delegate = model;
  table.menu = contextMenu;
  model.table = table;

  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.documentView = table;
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = YES;
  scroll.borderType = NSBezelBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.widthAnchor constraintGreaterThanOrEqualToConstant:360].active = YES;
  [scroll.heightAnchor constraintGreaterThanOrEqualToConstant:200].active = YES;

  const uint64_t handle = createControl(ControlInfo::Kind::Table, scroll);
  model.handle = handle;
  state().controls[handle].model = model;
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_table_clear(uint64_t table) {
  requireOwnerThread("ps_ui_table_clear");
  PSTableModel *model = tableModel(table);
  if (model == nil) {
    return false;
  }
  model.quiet = YES;
  [model.rowIds removeAllObjects];
  [model.rows removeAllObjects];
  [model.table deselectAll:nil];
  [model.table reloadData];
  model.quiet = NO;
  return true;
}

bool ps_ui_table_add_row(uint64_t table, const char *rowId, const char *cellsUs) {
  requireOwnerThread("ps_ui_table_add_row");
  PSTableModel *model = tableModel(table);
  if (model == nil || rowId == nullptr || cellsUs == nullptr) {
    return false;
  }
  const std::vector<std::string> parsed = splitUs(cellsUs);
  NSMutableArray<NSString *> *cells = [NSMutableArray arrayWithCapacity:model.columnCount];
  for (size_t i = 0; i < model.columnCount; ++i) {
    if (i < parsed.size()) {
      [cells addObject:toNSString(parsed[i].c_str())];
    } else {
      [cells addObject:@""];
    }
  }
  model.quiet = YES;
  [model.rowIds addObject:toNSString(rowId)];
  [model.rows addObject:cells];
  [model.table reloadData];
  model.quiet = NO;
  return true;
}

const char *ps_ui_table_selected_row(uint64_t table) {
  requireOwnerThread("ps_ui_table_selected_row");
  State &s = state();
  s.returnedText.clear();
  PSTableModel *model = tableModel(table);
  if (model == nil) {
    return s.returnedText.c_str();
  }
  const NSInteger row = model.table.selectedRow;
  if (row >= 0 && static_cast<NSUInteger>(row) < model.rowIds.count) {
    const char *utf8 = model.rowIds[static_cast<NSUInteger>(row)].UTF8String;
    if (utf8 != nullptr) {
      s.returnedText = utf8;
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_table_set_selected_row(uint64_t table, const char *rowId) {
  requireOwnerThread("ps_ui_table_set_selected_row");
  PSTableModel *model = tableModel(table);
  if (model == nil || rowId == nullptr) {
    return false;
  }
  if (*rowId == '\0') {
    model.quiet = YES;
    [model.table deselectAll:nil];
    model.quiet = NO;
    return true;
  }
  NSString *target = toNSString(rowId);
  const NSUInteger index = [model.rowIds indexOfObject:target];
  if (index == NSNotFound) {
    return false;
  }
  model.quiet = YES;
  [model.table selectRowIndexes:[NSIndexSet indexSetWithIndex:index] byExtendingSelection:NO];
  model.quiet = NO;
  return true;
}

bool ps_ui_table_set_context_menu(uint64_t table, const char *itemsUs) {
  requireOwnerThread("ps_ui_table_set_context_menu");
  PSTableModel *model = tableModel(table);
  if (model == nil || itemsUs == nullptr) {
    return false;
  }
  parseContextMenuItems(itemsUs, model.contextMenuItems);
  return true;
}

// ---- rich native list -------------------------------------------------------------------------------------

uint64_t ps_ui_rich_list_create(uint64_t parent, int32_t style) {
  requireOwnerThread("ps_ui_rich_list_create");
  if (!usable() || !validWidgetParent(parent) || style < PS_UI_RICH_LIST_WORKSPACE_2LINE ||
      style > PS_UI_RICH_LIST_REPO_COMPACT) {
    return 0;
  }
  PSRichListModel *model = [[PSRichListModel alloc] init];
  model.items = [NSMutableArray array];
  model.contextMenuItems = [NSMutableArray array];
  model.style = style;
  model.clickedRow = -1;

  PSRichListTableView *table = [[PSRichListTableView alloc] initWithFrame:NSZeroRect];
  table.richModel = model;
  NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"main"];
  column.editable = NO;
  column.resizingMask = NSTableColumnAutoresizingMask;
  [table addTableColumn:column];
  table.headerView = nil;
  table.allowsMultipleSelection = NO;
  table.allowsEmptySelection = YES;
  table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  table.intercellSpacing = NSMakeSize(0, 0);
  if (style == PS_UI_RICH_LIST_SIDEBAR_COMPACT) {
    table.backgroundColor = NSColor.clearColor;
    table.selectionHighlightStyle = NSTableViewSelectionHighlightStyleRegular;
    if (@available(macOS 11.0, *)) {
      table.style = NSTableViewStylePlain;
    }
  } else {
    table.usesAlternatingRowBackgroundColors = NO;
    table.gridStyleMask = NSTableViewSolidHorizontalGridLineMask;
    table.gridColor = [NSColor.separatorColor colorWithAlphaComponent:0.5];
  }
  table.dataSource = model;
  table.delegate = model;
  table.target = model;
  table.doubleAction = @selector(rowDoubleClicked:);

  NSMenu *contextMenu = [[NSMenu alloc] initWithTitle:@""];
  contextMenu.delegate = model;
  table.menu = contextMenu;
  model.table = table;

  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.documentView = table;
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = NO;
  scroll.autohidesScrollers = YES;
  scroll.borderType = NSNoBorder;
  scroll.drawsBackground = (style != PS_UI_RICH_LIST_SIDEBAR_COMPACT);
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  if (style == PS_UI_RICH_LIST_REPO_COMPACT) {
    NSLayoutConstraint *heightConstraint = [scroll.heightAnchor constraintEqualToConstant:36.0];
    heightConstraint.priority = NSLayoutPriorityRequired;
    heightConstraint.active = YES;
    model.heightConstraint = heightConstraint;
  }

  const uint64_t handle = createControl(ControlInfo::Kind::RichList, scroll);
  model.handle = handle;
  state().controls[handle].model = model;
  attachWidgetToParent(handle, parent);
  return handle;
}

bool ps_ui_rich_list_clear(uint64_t list) {
  requireOwnerThread("ps_ui_rich_list_clear");
  PSRichListModel *model = richListModel(list);
  if (model == nil) {
    return false;
  }
  model.quiet = YES;
  [model.items removeAllObjects];
  [model.table deselectAll:nil];
  [model.table reloadData];
  [model updateCompactHeight];
  model.quiet = NO;
  return true;
}

bool ps_ui_rich_list_add_item(uint64_t list,
                              const char *itemId,
                              const char *title,
                              const char *subtitle,
                              const char *meta,
                              const char *badge,
                              const char *colorHex) {
  requireOwnerThread("ps_ui_rich_list_add_item");
  return addRichListItem(richListModel(list), itemId, 0, false, false, title, subtitle, meta, badge, colorHex);
}

bool ps_ui_rich_list_add_tree_item(uint64_t list,
                                   const char *itemId,
                                   int32_t depth,
                                   bool hasChildren,
                                   bool expanded,
                                   const char *title,
                                   const char *subtitle,
                                   const char *meta,
                                   const char *badge,
                                   const char *colorHex) {
  requireOwnerThread("ps_ui_rich_list_add_tree_item");
  return addRichListItem(
      richListModel(list), itemId, depth, hasChildren, expanded, title, subtitle, meta, badge, colorHex);
}

const char *ps_ui_rich_list_selected_id(uint64_t list) {
  requireOwnerThread("ps_ui_rich_list_selected_id");
  State &s = state();
  s.returnedText.clear();
  PSRichListModel *model = richListModel(list);
  if (model == nil) {
    return s.returnedText.c_str();
  }
  const NSInteger row = model.table.selectedRow;
  if (row >= 0 && static_cast<NSUInteger>(row) < model.items.count) {
    const char *utf8 = model.items[static_cast<NSUInteger>(row)].itemId.UTF8String;
    if (utf8 != nullptr) {
      s.returnedText = utf8;
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_rich_list_set_selected_id(uint64_t list, const char *itemId) {
  requireOwnerThread("ps_ui_rich_list_set_selected_id");
  PSRichListModel *model = richListModel(list);
  if (model == nil || itemId == nullptr) {
    return false;
  }
  if (*itemId == '\0') {
    model.quiet = YES;
    [model.table deselectAll:nil];
    model.quiet = NO;
    return true;
  }
  NSString *target = toNSString(itemId);
  NSUInteger found = NSNotFound;
  for (NSUInteger i = 0; i < model.items.count; ++i) {
    if ([model.items[i].itemId isEqualToString:target]) {
      found = i;
      break;
    }
  }
  if (found == NSNotFound) {
    return false;
  }
  model.quiet = YES;
  [model.table selectRowIndexes:[NSIndexSet indexSetWithIndex:found] byExtendingSelection:NO];
  [model.table scrollRowToVisible:static_cast<NSInteger>(found)];
  model.quiet = NO;
  return true;
}

bool ps_ui_rich_list_set_context_menu(uint64_t list, const char *itemsUs) {
  requireOwnerThread("ps_ui_rich_list_set_context_menu");
  PSRichListModel *model = richListModel(list);
  if (model == nil || itemsUs == nullptr) {
    return false;
  }
  parseContextMenuItems(itemsUs, model.contextMenuItems);
  return true;
}

} // extern "C"
