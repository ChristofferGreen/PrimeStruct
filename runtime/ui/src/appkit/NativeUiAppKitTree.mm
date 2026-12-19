// The folder trees of the AppKit backend: the shared FolderTree data as an NSOutlineView in a window's sidebar, with the
// operating system's own icon for every row (NSWorkspace iconForFile:, asked only for the rows the outline view makes a
// view for, so the rows on screen). A folder is listed when it is opened; nothing here runs before the first tree is
// made (the launch of an editor with no folder open never gets here).

#include "NativeUiAppKitTree.h"

#include "NativeUiAppKitDisplay.h"

#include "primec/ui/FolderTree.h"

#import <AppKit/AppKit.h>

#include <memory>
#include <unordered_map>
#include <utility>

using primec::ui::FolderTree;

namespace {

constexpr CGFloat SidebarWidth = 220;
constexpr CGFloat SidebarMinimum = 120;
constexpr CGFloat SidebarMaximum = 480;
constexpr CGFloat DevelopmentAreaWidth = 480;
constexpr CGFloat IconSize = 16;

NSString *stringOf(const std::string &text) { return [NSString stringWithUTF8String:text.c_str()] ?: @""; }

} // namespace

// One item of a tree as the outline view holds it; one object per path, so the outline view finds an item again.
@interface PSTreeItem : NSObject
@property(nonatomic, copy) NSString *path;
@property(nonatomic, copy) NSString *name;
@property(nonatomic) BOOL folder;
@end

@implementation PSTreeItem
@end

// The data source and delegate of every outline view that shows one tree.
@interface PSTreeController : NSObject <NSOutlineViewDataSource, NSOutlineViewDelegate>
- (instancetype)initWithTree:(uint64_t)tree model:(FolderTree *)model;
- (NSScrollView *)makeScrollWithOutline:(NSOutlineView *__autoreleasing *)outline;
- (void)forgetOutline:(NSOutlineView *)outline;
- (void)reloadAll;
- (void)reloadFolder:(const FolderTree::Node *)folder;
- (void)syncAllViews;
- (BOOL)chooseRow:(NSInteger)row inView:(NSOutlineView *)view;
@end

namespace {

// The user chose a file; the backend turns it into an event (setTreeFileSink).
primec::ui::appkit::TreeFileSink &fileSink() {
  static primec::ui::appkit::TreeFileSink sink;
  return sink;
}

} // namespace

@implementation PSTreeController {
  uint64_t _tree;
  FolderTree *_model;
  NSMutableDictionary<NSString *, PSTreeItem *> *_items;
  NSHashTable<NSOutlineView *> *_views;
  BOOL _syncing;
}

- (instancetype)initWithTree:(uint64_t)tree model:(FolderTree *)model {
  if ((self = [super init])) {
    _tree = tree;
    _model = model;
    _items = [NSMutableDictionary dictionary];
    _views = [NSHashTable weakObjectsHashTable];
  }
  return self;
}

// Items are keyed by path, a folder's with a "/" after it: a file replaced by a folder of the same name is another item.
- (PSTreeItem *)itemForNode:(const FolderTree::Node *)node {
  NSString *key = [stringOf(node->path) stringByAppendingString:node->folder ? @"/" : @""];
  PSTreeItem *item = _items[key];
  if (item == nil) {
    item = [[PSTreeItem alloc] init];
    item.path = stringOf(node->path);
    item.name = stringOf(node->name);
    item.folder = node->folder;
    _items[key] = item;
  }
  return item;
}

- (const FolderTree::Node *)nodeForItem:(PSTreeItem *)item {
  const FolderTree::Node *node = _model->find(item.path.UTF8String);
  return node != nullptr && node->folder == (item.folder != NO) ? node : nullptr;
}

- (NSScrollView *)makeScrollWithOutline:(NSOutlineView *__autoreleasing *)outlineOut {
  NSOutlineView *outline = [[NSOutlineView alloc] initWithFrame:NSMakeRect(0, 0, SidebarWidth, 400)];
  NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"ps.tree"];
  column.resizingMask = NSTableColumnAutoresizingMask;
  [outline addTableColumn:column];
  outline.outlineTableColumn = column;
  outline.headerView = nil;
  outline.style = NSTableViewStyleFullWidth;
  outline.rowSizeStyle = NSTableViewRowSizeStyleSmall;
  outline.indentationPerLevel = 14;
  outline.allowsMultipleSelection = NO;
  outline.focusRingType = NSFocusRingTypeNone;
  outline.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
  outline.accessibilityLabel = @"Folder";
  outline.target = self;
  outline.action = @selector(rowClicked:);
  outline.delegate = self;
  [_views addObject:outline];
  outline.dataSource = self; // loads the rows
  [self syncExpansionOfView:outline];
  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, SidebarWidth, 400)];
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = NO;
  scroll.autohidesScrollers = YES;
  scroll.borderType = NSNoBorder;
  scroll.documentView = outline;
  *outlineOut = outline;
  return scroll;
}

- (void)forgetOutline:(NSOutlineView *)outline {
  outline.dataSource = nil;
  outline.delegate = nil;
  [_views removeObject:outline];
}

// Makes `view` show the folders the model has open (no event of its own reaches the model).
- (void)syncExpansionOfView:(NSOutlineView *)view {
  const BOOL before = _syncing;
  _syncing = YES;
  if (_model->root() != nullptr) {
    [self apply:_model->root() toView:view];
  }
  _syncing = before;
}

- (void)apply:(const FolderTree::Node *)node toView:(NSOutlineView *)view {
  if (!node->folder) {
    return;
  }
  PSTreeItem *item = [self itemForNode:node];
  if (node->expanded) {
    if (![view isItemExpanded:item]) {
      [view expandItem:item];
    }
    for (const auto &child : node->children) {
      [self apply:child.get() toView:view];
    }
  } else if ([view isItemExpanded:item]) {
    [view collapseItem:item];
  }
}

- (void)syncAllViews {
  for (NSOutlineView *view in _views.allObjects) {
    [self syncExpansionOfView:view];
  }
}

// Drops the items of paths that are gone (or changed kind), so a deleted folder does not stay alive in the cache.
- (void)pruneItems {
  for (NSString *key in _items.allKeys) {
    PSTreeItem *item = _items[key];
    if ([self nodeForItem:item] == nullptr) {
      [_items removeObjectForKey:key];
    }
  }
}

- (void)reloadAll {
  [_items removeAllObjects];
  const BOOL before = _syncing;
  _syncing = YES;
  for (NSOutlineView *view in _views.allObjects) {
    [view reloadData];
  }
  _syncing = before;
  [self syncAllViews];
}

- (void)reloadFolder:(const FolderTree::Node *)folder {
  [self pruneItems];
  PSTreeItem *item = [self itemForNode:folder];
  const BOOL before = _syncing;
  _syncing = YES;
  for (NSOutlineView *view in _views.allObjects) {
    [view reloadItem:item reloadChildren:YES];
  }
  _syncing = before;
  [self syncAllViews];
}

// ---- data source -----------------------------------------------------------------------------------------------

- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(id)item {
  if (item == nil) {
    return _model->root() != nullptr ? 1 : 0;
  }
  const FolderTree::Node *node = [self nodeForItem:item];
  return node != nullptr && node->folder && node->loaded ? static_cast<NSInteger>(node->children.size()) : 0;
}

- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(id)item {
  if (item == nil) {
    return [self itemForNode:_model->root()];
  }
  const FolderTree::Node *node = [self nodeForItem:item];
  return [self itemForNode:node->children[static_cast<size_t>(index)].get()];
}

- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item {
  PSTreeItem *entry = item;
  if (!entry.folder) {
    return NO;
  }
  const FolderTree::Node *node = [self nodeForItem:entry];
  return node == nullptr || !node->loaded || !node->children.empty();
}

// ---- delegate --------------------------------------------------------------------------------------------------

- (NSView *)outlineView:(NSOutlineView *)outlineView viewForTableColumn:(NSTableColumn *)column item:(id)item {
  PSTreeItem *entry = item;
  NSTableCellView *cell = [outlineView makeViewWithIdentifier:@"ps.tree.cell" owner:self];
  if (cell == nil) {
    cell = [[NSTableCellView alloc] initWithFrame:NSMakeRect(0, 0, SidebarWidth, 20)];
    cell.identifier = @"ps.tree.cell";
    NSImageView *icon = [[NSImageView alloc] initWithFrame:NSMakeRect(0, 0, IconSize, IconSize)];
    icon.imageScaling = NSImageScaleProportionallyDown;
    icon.translatesAutoresizingMaskIntoConstraints = NO;
    NSTextField *label = [NSTextField labelWithString:@""];
    label.lineBreakMode = NSLineBreakByTruncatingMiddle;
    label.translatesAutoresizingMaskIntoConstraints = NO;
    [cell addSubview:icon];
    [cell addSubview:label];
    cell.imageView = icon;
    cell.textField = label;
    [NSLayoutConstraint activateConstraints:@[
      [icon.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:2],
      [icon.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
      [icon.widthAnchor constraintEqualToConstant:IconSize],
      [icon.heightAnchor constraintEqualToConstant:IconSize],
      [label.leadingAnchor constraintEqualToAnchor:icon.trailingAnchor constant:6],
      [label.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-2],
      [label.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
    ]];
  }
  cell.textField.stringValue = entry.name;
  // The icon the system shows for this very file or folder (a document's own icon, a folder's custom icon), made when
  // the row is: for the rows on screen, and for no others.
  NSImage *icon = [[NSWorkspace.sharedWorkspace iconForFile:entry.path] copy];
  icon.size = NSMakeSize(IconSize, IconSize);
  cell.imageView.image = icon;
  return cell;
}

- (void)outlineViewItemWillExpand:(NSNotification *)notification {
  if (_syncing) {
    return;
  }
  PSTreeItem *item = notification.userInfo[@"NSObject"];
  _model->setExpanded(item.path.UTF8String, true);
  [self syncOthersThan:notification.object];
}

- (void)outlineViewItemDidCollapse:(NSNotification *)notification {
  if (_syncing) {
    return;
  }
  PSTreeItem *item = notification.userInfo[@"NSObject"];
  _model->setExpanded(item.path.UTF8String, false);
  [self syncOthersThan:notification.object];
}

// The windows that share the tree follow what the user opened in one of them.
- (void)syncOthersThan:(NSOutlineView *)view {
  for (NSOutlineView *other in _views.allObjects) {
    if (other != view) {
      [self syncExpansionOfView:other];
    }
  }
}

- (void)rowClicked:(id)sender {
  NSOutlineView *view = sender;
  if (view.clickedRow >= 0) {
    [self chooseRow:view.clickedRow inView:view];
  }
}

// A file is chosen (the program hears of it); a folder opens or closes.
- (BOOL)chooseRow:(NSInteger)row inView:(NSOutlineView *)view {
  if (row < 0 || row >= view.numberOfRows) {
    return NO;
  }
  PSTreeItem *item = [view itemAtRow:row];
  if (item.folder) {
    if ([view isItemExpanded:item]) {
      [view collapseItem:item];
    } else {
      [view expandItem:item];
    }
  } else if (fileSink()) {
    fileSink()(_tree, item.path.UTF8String);
  }
  return YES;
}

@end

// Keeps the sidebar's width when the window is resized, and within sensible limits when the user drags the divider.
@interface PSSidebarSplitDelegate : NSObject <NSSplitViewDelegate>
@end

@implementation PSSidebarSplitDelegate
- (CGFloat)splitView:(NSSplitView *)splitView constrainMinCoordinate:(CGFloat)proposed ofSubviewAt:(NSInteger)index {
  return index == 0 ? SidebarMinimum : proposed;
}
- (CGFloat)splitView:(NSSplitView *)splitView constrainMaxCoordinate:(CGFloat)proposed ofSubviewAt:(NSInteger)index {
  return index == 0 ? SidebarMaximum : proposed;
}
- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview {
  return NO;
}
- (BOOL)splitView:(NSSplitView *)splitView shouldAdjustSizeOfSubview:(NSView *)view {
  return view == splitView.subviews.lastObject;
}
@end

namespace primec::ui::appkit {

namespace {

// A window's sidebar: the split view that is its content view, the view that holds the body at its right, and the
// outline view at its left.
struct Sidebar {
  NSSplitView *split = nil;
  NSView *holder = nil;
  NSScrollView *scroll = nil;
  NSOutlineView *outline = nil;
  NSView *development = nil; // the empty development area between the outline and the holder, nil for none
  uint64_t tree = 0;
};

struct Trees {
  std::unordered_map<uint64_t, std::unique_ptr<FolderTree>> models;
  std::unordered_map<uint64_t, PSTreeController *> controllers;
  std::unordered_map<uint64_t, Sidebar> sidebars;
  PSSidebarSplitDelegate *splitDelegate = nil;
};

Trees *&instance() {
  static Trees *trees = nullptr;
  return trees;
}

Trees *existing() { return instance(); }

Trees &trees() {
  if (instance() == nullptr) {
    instance() = new Trees();
    instance()->splitDelegate = [[PSSidebarSplitDelegate alloc] init];
  }
  return *instance();
}

const Sidebar *sidebarOf(uint64_t window) {
  Trees *all = existing();
  if (all == nullptr) {
    return nullptr;
  }
  const auto found = all->sidebars.find(window);
  return found != all->sidebars.end() ? &found->second : nullptr;
}

} // namespace

void setTreeFileSink(TreeFileSink sink) { fileSink() = std::move(sink); }

void createTree(uint64_t tree) {
  Trees &all = trees();
  all.models[tree] = std::make_unique<FolderTree>();
  all.controllers[tree] = [[PSTreeController alloc] initWithTree:tree model:all.models[tree].get()];
}

bool treeExists(uint64_t tree) {
  Trees *all = existing();
  return all != nullptr && all->models.count(tree) != 0;
}

NSScrollView *createTreeScrollView(uint64_t tree, NSOutlineView *__autoreleasing *outlineOut) {
  if (!treeExists(tree)) {
    return nil;
  }
  NSOutlineView *outline = nil;
  NSScrollView *scroll = [trees().controllers[tree] makeScrollWithOutline:&outline];
  if (outlineOut != nullptr) {
    *outlineOut = outline;
  }
  return scroll;
}

bool setTreeRoot(uint64_t tree, const std::string &path) {
  if (!treeExists(tree) || !trees().models[tree]->setRoot(path)) {
    return false;
  }
  [trees().controllers[tree] reloadAll];
  return true;
}

bool treeItemChanged(uint64_t tree, const std::string &path) {
  if (!treeExists(tree)) {
    return false;
  }
  const FolderTree::Node *folder = trees().models[tree]->itemChanged(path);
  if (folder == nullptr) {
    return false;
  }
  [trees().controllers[tree] reloadFolder:folder];
  return true;
}

bool setTreeExpanded(uint64_t tree, const std::string &path, bool expanded) {
  if (!treeExists(tree) || !trees().models[tree]->setExpanded(path, expanded)) {
    return false;
  }
  [trees().controllers[tree] syncAllViews];
  return true;
}

bool windowHasSidebar(uint64_t window) { return sidebarOf(window) != nullptr; }

NSView *windowBody(uint64_t window, NSWindow *w) {
  const Sidebar *sidebar = sidebarOf(window);
  return sidebar != nullptr ? sidebar->holder.subviews.firstObject : w.contentView;
}

void setWindowBody(uint64_t window, NSWindow *w, NSView *view) {
  const Sidebar *sidebar = sidebarOf(window);
  if (sidebar == nullptr) {
    w.contentView = view;
    return;
  }
  for (NSView *old in [sidebar->holder.subviews copy]) {
    [old removeFromSuperview];
  }
  view.frame = sidebar->holder.bounds;
  view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  [sidebar->holder addSubview:view];
}

NSRect windowBodyRect(uint64_t window, NSWindow *w) {
  const Sidebar *sidebar = sidebarOf(window);
  if (sidebar != nullptr) {
    return sidebar->holder.bounds;
  }
  NSRect rect = [w contentRectForFrameRect:w.frame];
  rect.origin = NSZeroPoint;
  return rect;
}

NSView *windowDevelopmentView(uint64_t window) {
  const Sidebar *sidebar = sidebarOf(window);
  return sidebar != nullptr ? sidebar->development : nil;
}

bool setWindowDevelopmentArea(uint64_t window, NSWindow *w, bool shown) {
  (void)w;
  Trees *all = existing();
  const Sidebar *current = sidebarOf(window);
  if (current == nullptr) {
    return false;
  }
  if (shown == (current->development != nil)) {
    return true;
  }
  Sidebar changed = *current;
  if (shown) {
    NSView *area = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, DevelopmentAreaWidth, changed.split.bounds.size.height)];
    area.autoresizingMask = NSViewHeightSizable;
    [changed.split addSubview:area positioned:NSWindowAbove relativeTo:changed.scroll];
    [changed.split setPosition:SidebarWidth + DevelopmentAreaWidth ofDividerAtIndex:1];
    changed.development = area;
  } else {
    forgetWindowDisplay(window);
    [changed.development removeFromSuperview];
    changed.development = nil;
  }
  all->sidebars[window] = changed;
  return true;
}

bool setWindowSidebar(uint64_t window, NSWindow *w, uint64_t tree) {
  Trees *all = existing();
  const Sidebar *current = sidebarOf(window);
  if (tree == 0) {
    if (current == nullptr) {
      return true;
    }
    Sidebar gone = *current;
    id responder = w.firstResponder;
    NSView *body = gone.holder.subviews.firstObject;
    [body removeFromSuperview];
    [all->controllers[gone.tree] forgetOutline:gone.outline];
    forgetWindowDisplay(window);
    all->sidebars.erase(window);
    if (body != nil) {
      NSRect rect = [w contentRectForFrameRect:w.frame];
      rect.origin = NSZeroPoint;
      body.frame = rect;
      body.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
      w.contentView = body;
    }
    if ([responder isKindOfClass:[NSView class]] && [(NSView *)responder isDescendantOf:w.contentView]) {
      [w makeFirstResponder:responder];
    }
    return true;
  }
  if (!treeExists(tree)) {
    return false;
  }
  if (current != nullptr && current->tree == tree) {
    return true;
  }
  id responder = w.firstResponder;
  PSTreeController *controller = all->controllers[tree];
  NSOutlineView *outline = nil;
  NSScrollView *scroll = [controller makeScrollWithOutline:&outline];
  if (current != nullptr) {
    // Another tree in the sidebar: it takes the place of the first.
    Sidebar changed = *current;
    [all->controllers[changed.tree] forgetOutline:changed.outline];
    scroll.frame = changed.scroll.frame;
    scroll.autoresizingMask = NSViewHeightSizable;
    [changed.split replaceSubview:changed.scroll with:scroll];
    changed.scroll = scroll;
    changed.outline = outline;
    changed.tree = tree;
    all->sidebars[window] = changed;
    return true;
  }
  NSRect rect = [w contentRectForFrameRect:w.frame];
  rect.origin = NSZeroPoint;
  NSView *body = w.contentView;
  NSSplitView *split = [[NSSplitView alloc] initWithFrame:rect];
  split.vertical = YES;
  split.dividerStyle = NSSplitViewDividerStyleThin;
  split.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  split.delegate = trees().splitDelegate;
  NSView *holder = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, rect.size.width - SidebarWidth, rect.size.height)];
  holder.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  scroll.frame = NSMakeRect(0, 0, SidebarWidth, rect.size.height);
  scroll.autoresizingMask = NSViewHeightSizable;
  w.contentView = split;
  [split addSubview:scroll];
  [split addSubview:holder];
  [split setPosition:SidebarWidth ofDividerAtIndex:0];
  if (body != nil) {
    body.frame = holder.bounds;
    body.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [holder addSubview:body];
  }
  Sidebar added;
  added.split = split;
  added.holder = holder;
  added.scroll = scroll;
  added.outline = outline;
  added.tree = tree;
  all->sidebars[window] = added;
  if ([responder isKindOfClass:[NSView class]] && [(NSView *)responder isDescendantOf:w.contentView]) {
    [w makeFirstResponder:responder];
  }
  return true;
}

void forgetWindowSidebar(uint64_t window) {
  Trees *all = existing();
  const Sidebar *sidebar = sidebarOf(window);
  if (all == nullptr || sidebar == nullptr) {
    return;
  }
  [all->controllers[sidebar->tree] forgetOutline:sidebar->outline];
  forgetWindowDisplay(window);
  all->sidebars.erase(window);
}

NSOutlineView *treeSidebarOutlineView(uint64_t tree) {
  Trees *all = existing();
  if (all == nullptr) {
    return nil;
  }
  for (const auto &entry : all->sidebars) {
    if (entry.second.tree == tree && entry.second.outline != nil) {
      return entry.second.outline;
    }
  }
  return nil;
}

std::vector<std::string> sidebarRows(uint64_t window) {
  std::vector<std::string> rows;
  const Sidebar *sidebar = sidebarOf(window);
  if (sidebar == nullptr) {
    return rows;
  }
  NSOutlineView *outline = sidebar->outline;
  for (NSInteger row = 0; row < outline.numberOfRows; ++row) {
    PSTreeItem *item = [outline itemAtRow:row];
    NSTableCellView *cell = [outline viewAtColumn:0 row:row makeIfNecessary:YES];
    NSImage *icon = [cell isKindOfClass:[NSTableCellView class]] ? cell.imageView.image : nil;
    std::string size = "none";
    if (icon != nil) {
      size = std::to_string(static_cast<int>(icon.size.width)) + "x" + std::to_string(static_cast<int>(icon.size.height));
    }
    rows.push_back(std::to_string([outline levelForRow:row]) + "|" + item.name.UTF8String + "|" +
                   (item.folder ? "folder" : "file") + "|" + size);
  }
  return rows;
}

bool chooseSidebarRow(uint64_t window, int row) {
  const Sidebar *sidebar = sidebarOf(window);
  return sidebar != nullptr && [trees().controllers[sidebar->tree] chooseRow:row inView:sidebar->outline];
}

bool expandSidebarRow(uint64_t window, int row) {
  const Sidebar *sidebar = sidebarOf(window);
  if (sidebar == nullptr || row < 0 || row >= sidebar->outline.numberOfRows) {
    return false;
  }
  [sidebar->outline expandItem:[sidebar->outline itemAtRow:row]];
  return true;
}

} // namespace primec::ui::appkit
