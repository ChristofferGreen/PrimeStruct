#pragma once

// The displays of the AppKit backend (ps_ui_display_*, runtime/ui/include/primec/ui/NativeUi.h): a description of boxes, labels and
// badges drawn with native views in a scroll area that fills the development area of a window. Nothing here exists until a
// program makes its first display, so a launch that never opens a project does none of this work.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace primec::ui::appkit {

// Called on the main thread when the user clicks the clickable box `id` of the display `display` of `window`.
using DisplayClickSink =
    std::function<void(uint64_t window, uint64_t display, const std::string &id)>;
void setDisplayClickSink(DisplayClickSink sink);
// What a click on a clickable box runs: hands the click to the sink.
void notifyDisplayClick(uint64_t display, const std::string &id);

// Called on the main thread when the width of the area of the display `display` of `window` changed and the program has not
// read the width since: a drag of the divider makes one call, not one per step.
using DisplayResizeSink = std::function<void(uint64_t window, uint64_t display)>;
void setDisplayResizeSink(DisplayResizeSink sink);
// The width of the display's area in layout units (0 for a bad display); reading it lets the next change call the sink again.
int displayAreaWidth(uint64_t display);

enum class DisplayNodeKind { Box, Label, Badge };

// The display of `window` (its handle is `display`, which the caller made), put in the window's development area: false
// when the window has none. The same call again keeps the display.
bool createDisplay(uint64_t window, uint64_t display);
// The display of `window`, 0 for none.
uint64_t windowDisplay(uint64_t window);
// Forgets the display of a window whose development area went or that closed (its views go with the area).
void forgetWindowDisplay(uint64_t window);
bool displayExists(uint64_t display);
bool clearDisplay(uint64_t display);
bool setDisplaySize(uint64_t display, int width, int height);
// Adds the node `node` (the caller's handle) to `display`, inside the box `parent` (0 for the display). Positions are
// absolute in the display. `text` is a box's id, or a label's or badge's text. False for a bad display or parent.
bool addDisplayNode(uint64_t display,
                    uint64_t node,
                    uint64_t parent,
                    DisplayNodeKind kind,
                    int x,
                    int y,
                    int width,
                    int height,
                    const std::string &color,
                    const std::string &text);

// Probes of the real views, for tests that open no window (tests/fixtures/ui/tree_probe.cpp): one line per view of the
// display of `window`, depth first, each as "<depth>|<kind>|<x>,<y> <w>x<h>|<text or id>" with the frame in the parent's
// coordinates; empty when it has no display. A click on the box `id` as the mouse does (false when no clickable box has it).
std::vector<std::string> displayViews(uint64_t window);
// Sets the hover text of the view of `node` ("" removes it); false for a bad display or node.
bool setDisplayTooltip(uint64_t display, uint64_t node, const std::string &text);
bool clickDisplayBox(uint64_t window, const std::string &id);
// Gives the area of the window's display `width` points, as dragging the divider does (the views change as they would then);
// false when the window has no display.
bool resizeDisplayArea(uint64_t window, int width);
// The scroll area's document size, "<w>x<h>"; "" when the window has no display.
std::string displayDocumentSize(uint64_t window);

} // namespace primec::ui::appkit
