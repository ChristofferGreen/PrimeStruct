#pragma once

// The folder trees of the AppKit backend (ps_ui_tree_*, runtime/ui/include/primec/ui/NativeUi.h): the shared FolderTree data
// (runtime/ui/include/primec/ui/FolderTree.h) shown as an NSOutlineView in the sidebar of any number of windows. Nothing here
// exists until a program makes its first tree: the backend creates no outline view, loads no file icon and reads no
// folder before then, so a launch with no folder open does none of this work.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#ifdef __OBJC__
#import <AppKit/AppKit.h>
#endif

namespace primec::ui::appkit {

// Called on the main thread when the user chooses a file in the tree `tree`.
using TreeFileSink = std::function<void(uint64_t tree, const std::string &path)>;

// The trees and the sidebars. `handle` arguments are the backend's handles (a tree's, a window's).
void setTreeFileSink(TreeFileSink sink);
void createTree(uint64_t tree);
bool treeExists(uint64_t tree);
bool setTreeRoot(uint64_t tree, const std::string &path);
bool treeItemChanged(uint64_t tree, const std::string &path);
bool setTreeExpanded(uint64_t tree, const std::string &path, bool expanded);

// Probes of the real outline views, for tests that open no window (tests/fixtures/ui/tree_probe.cpp): the rows the
// outline view of `window`'s sidebar has, top down, each as "<depth>|<name>|<folder or file>|<icon size>" (the icon
// size is "16x16" for a row whose cell shows an icon, "none" otherwise); empty when the window has no sidebar. The
// user's choice of the row `row` (as a click on it does); false for a row that does not exist. The user opening the
// folder of row `row` in that outline view (the disclosure triangle).
std::vector<std::string> sidebarRows(uint64_t window);
bool chooseSidebarRow(uint64_t window, int row);
bool expandSidebarRow(uint64_t window, int row);

#ifdef __OBJC__
// True when `window` has a sidebar.
bool windowHasSidebar(uint64_t window);
// Puts the tree in the sidebar at the left of `w`, or (tree 0) takes the sidebar away. What the window held stays at its
// right (the window's body).
bool setWindowSidebar(uint64_t window, NSWindow *w, uint64_t tree);
// The window's body: what the program put in it (the text view, the preview, the output pane), which is the content view
// of a window with no sidebar. `setWindowBody` replaces it; `windowBodyRect` is the room it has (the window's content
// rectangle, origin at zero, when there is no sidebar).
NSView *windowBody(uint64_t window, NSWindow *w);
void setWindowBody(uint64_t window, NSWindow *w, NSView *view);
// Shows or hides the empty development area between the sidebar and the body; false for a window with no sidebar.
bool setWindowDevelopmentArea(uint64_t window, NSWindow *w, bool shown);
// The development area's view (what a display fills), nil when the window has none.
NSView *windowDevelopmentView(uint64_t window);
NSRect windowBodyRect(uint64_t window, NSWindow *w);
// Creates an NSScrollView + NSOutlineView for `tree` (reusing the tree's controller, icons, and
// PS_UI_EVENT_TREE_FILE dispatch) for embedding inside a layout container; nil when `tree` does not exist.
NSScrollView *createTreeScrollView(uint64_t tree, NSOutlineView *__autoreleasing *outlineOut);
// Returns an attached sidebar outline view for `tree` if shown in a window sidebar, or nil.
NSOutlineView *treeSidebarOutlineView(uint64_t tree);
#endif
// Forgets the sidebar of a window that closed.
void forgetWindowSidebar(uint64_t window);

} // namespace primec::ui::appkit
