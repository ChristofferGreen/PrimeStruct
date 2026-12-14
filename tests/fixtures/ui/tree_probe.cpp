// The AppKit folder tree (ps_ui_tree_*, ps_ui_window_set_sidebar), run against the real backend with no window on
// screen: the driver sets PRIMESTRUCT_UI_SNAPSHOT, so the app is never active, and the probe never shows a window. A
// window is made (the sidebar is a view of it) and never ordered front. The probe reads the rows of the real
// NSOutlineView (with the icon each row's cell shows), opens folders and chooses files through the code a click runs,
// and waits for the events that follow, so nothing waits for a time: a probe that stops getting events is ended by
// the test watchdog (docs/guides/TestWatchdog.md; every wait beats first).
//
//   PRIMESTRUCT_TREE_PROBE_DIR=<scratch folder> native_ui_tree_probe
//
// Exit code 0 when every step passed; otherwise the failed step goes to stderr and the code is 1.

#include "NativeUiAppKitDisplay.h"
#include "NativeUiAppKitTree.h"

#include "primec/support/ProgressBeat.h"
#include "primec/ui/NativeUi.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace appkit = primec::ui::appkit;

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::fprintf(stderr, "tree probe: FAILED: %s\n", what.c_str());
    ++failures;
  }
}

void writeFile(const fs::path &path, const std::string &text) {
  std::ofstream out(path, std::ios::trunc);
  out << text;
}

// The rows of the window's sidebar as "depth|name|kind|icon", joined by ", " for the messages.
std::string joined(const std::vector<std::string> &rows) {
  std::string out;
  for (const std::string &row : rows) {
    out += (out.empty() ? "" : ", ") + row;
  }
  return out;
}

void expectRows(uint64_t window,
                const std::vector<std::string> &expected,
                const std::string &step) {
  const std::vector<std::string> rows = appkit::sidebarRows(window);
  check(rows == expected,
        step + ": rows are [" + joined(rows) + "], expected [" + joined(expected) + "]");
}

void expectDisplay(uint64_t window,
                   const std::vector<std::string> &expected,
                   const std::string &step) {
  const std::vector<std::string> views = appkit::displayViews(window);
  check(views == expected,
        step + ": views are [" + joined(views) + "], expected [" + joined(expected) + "]");
}

} // namespace

int main(int argc, char **) {
  const char *scratch = std::getenv("PRIMESTRUCT_TREE_PROBE_DIR");
  if (argc != 1 || scratch == nullptr || *scratch == '\0') {
    std::fprintf(stderr,
                 "usage: PRIMESTRUCT_TREE_PROBE_DIR=<scratch folder> native_ui_tree_probe\n");
    return 2;
  }
  std::error_code error;
  const fs::path root = fs::weakly_canonical(scratch, error);
  fs::remove_all(root, error);
  fs::create_directories(root / "src");
  fs::create_directories(root / "docs");
  writeFile(root / "src" / "b.txt", "b\n");
  writeFile(root / "src" / "a.prime", "a\n");
  writeFile(root / "readme.md", "# readme\n");
  writeFile(root / "Zed.txt", "zed\n");
  const std::string rootText = root.string();
  const std::string name = root.filename().string();

  check(ps_ui_init("TreeProbe"), "ps_ui_init");
  check(ps_ui_supports(PS_UI_FEATURE_FOLDER_TREE), "the backend supports folder trees");
  check(ps_ui_tree_set_root(12345, rootText.c_str()) == false, "a bad tree has no root");
  check(!ps_ui_window_set_sidebar(12345, 1), "a bad window has no sidebar");
  check(ps_ui_path_is_folder(rootText.c_str()), "the scratch folder is a folder");
  check(!ps_ui_path_is_folder((root / "readme.md").c_str()), "a file is not a folder");

  const uint64_t tree = ps_ui_tree_create();
  check(tree != 0, "a tree is made");
  check(!ps_ui_tree_set_root(tree, (root / "readme.md").c_str()), "a file is not a root");
  check(!ps_ui_tree_set_root(tree, (root / "missing").c_str()), "a missing folder is not a root");
  check(ps_ui_tree_set_root(tree, rootText.c_str()), "the scratch folder is the root");
  check(!ps_ui_window_set_sidebar(12345, tree), "a bad window cannot show a tree");

  const uint64_t window = ps_ui_window_create("Tree probe", 600, 400);
  const uint64_t view = ps_ui_text_view_create();
  check(window != 0 && view != 0, "a window and a text view are made");
  check(ps_ui_window_set_content(window, view), "the text view is the content");
  check(ps_ui_window_set_sidebar(window, tree), "the tree is the sidebar");
  check(ps_ui_window_content(window) == view, "the sidebar leaves the content as it was");

  // The development area sits between the sidebar and the body, and the rows and the content stay as they were.
  check(ps_ui_window_set_development_area(window, true), "the development area is shown");
  check(ps_ui_window_set_development_area(window, true), "showing it again changes nothing");
  check(ps_ui_window_content(window) == view, "the development area leaves the content as it was");
  check(ps_ui_window_set_development_area(window, false), "the development area is taken away");
  check(!ps_ui_window_set_development_area(12345, true), "a bad window has no development area");
  check(ps_ui_path_is_file((root / "readme.md").c_str()), "a file is a file");
  check(!ps_ui_path_is_file(rootText.c_str()), "a folder is not a file");

  // The root is open: its folders first, then its files by name ignoring case; every row shows a 16 point icon.
  expectRows(window,
             {"0|" + name + "|folder|16x16",
              "1|docs|folder|16x16",
              "1|src|folder|16x16",
              "1|readme.md|file|16x16",
              "1|Zed.txt|file|16x16"},
             "the root listed");

  // The user opens src (its disclosure triangle): it is listed then.
  check(appkit::expandSidebarRow(window, 2), "src is opened");
  expectRows(window,
             {"0|" + name + "|folder|16x16",
              "1|docs|folder|16x16",
              "1|src|folder|16x16",
              "2|a.prime|file|16x16",
              "2|b.txt|file|16x16",
              "1|readme.md|file|16x16",
              "1|Zed.txt|file|16x16"},
             "src opened");

  // A second window with the same tree shows what the first one opened, and follows what is opened afterwards.
  const uint64_t other = ps_ui_window_create("Second", 600, 400);
  const uint64_t otherView = ps_ui_text_view_create();
  check(ps_ui_window_set_content(other, otherView), "the second text view is the content");
  check(ps_ui_window_set_sidebar(other, tree), "the tree is in a second sidebar");
  check(appkit::sidebarRows(other) == appkit::sidebarRows(window),
        "the second window shows the same rows");
  check(ps_ui_tree_set_expanded(tree, (root / "docs").c_str(), true),
        "docs is opened by the program");
  check(appkit::sidebarRows(other) == appkit::sidebarRows(window),
        "both windows show the same rows again");

  // Something is created on disk and the program says so: the folder is listed again, the rest stays as it was.
  writeFile(root / "src" / "c.txt", "c\n");
  check(ps_ui_tree_item_changed(tree, (root / "src" / "c.txt").c_str()), "src is listed again");
  expectRows(window,
             {"0|" + name + "|folder|16x16",
              "1|docs|folder|16x16",
              "1|src|folder|16x16",
              "2|a.prime|file|16x16",
              "2|b.txt|file|16x16",
              "2|c.txt|file|16x16",
              "1|readme.md|file|16x16",
              "1|Zed.txt|file|16x16"},
             "a file created");
  fs::remove(root / "src" / "b.txt");
  check(ps_ui_tree_item_changed(tree, (root / "src" / "b.txt").c_str()),
        "src is listed again after a deletion");
  check(appkit::sidebarRows(window).size() == 7,
        "a file deleted: " + joined(appkit::sidebarRows(window)));
  check(!ps_ui_tree_item_changed(tree, (root / "elsewhere" / "x.txt").c_str()),
        "a folder nobody opened is not read");

  // The user chooses a file: the program hears the file's path. Choosing a folder only opens or closes it.
  check(appkit::chooseSidebarRow(window, 3), "a file row is chosen");
  {
    primec::emitProgressBeat("native_ui_tree_probe: waiting for the chosen file");
    const int32_t kind = ps_ui_wait_event();
    check(kind == PS_UI_EVENT_TREE_FILE,
          "the choice arrives as a tree file event, kind " + std::to_string(kind));
    check(ps_ui_event_widget() == tree, "the event names the tree");
    check(std::string(ps_ui_event_text()) == (root / "src" / "a.prime").string(),
          "the event carries the file's path");
  }
  check(appkit::chooseSidebarRow(window, 2), "the src row is chosen: it closes");
  check(appkit::sidebarRows(window).size() == 5,
        "src closed: " + joined(appkit::sidebarRows(window)));
  check(appkit::sidebarRows(other).size() == 5, "src closed in the second window too");
  check(!appkit::chooseSidebarRow(window, 99), "a row that is not there is not chosen");

  // A new root replaces the tree; no root empties it.
  check(ps_ui_tree_set_root(tree, (root / "src").c_str()), "src is the new root");
  check(appkit::sidebarRows(window).size() == 3,
        "the new root is listed: " + joined(appkit::sidebarRows(window)));
  check(ps_ui_tree_set_root(tree, ""), "no root");
  check(appkit::sidebarRows(window).empty(), "no root, no rows");

  // A display in the development area: boxes, labels and badges become real views (frames in the parent's coordinates), a click
  // on a clickable box arrives as an event with its id, and taking the area away takes the display with it.
  check(ps_ui_supports(PS_UI_FEATURE_DISPLAY), "the backend supports displays");
  check(ps_ui_display_create(window) == 0, "no development area, no display");
  check(ps_ui_window_set_development_area(window, true),
        "the development area is shown for a display");
  const uint64_t display = ps_ui_display_create(window);
  check(display != 0, "a display is made");
  check(ps_ui_display_create(window) == display, "the same display again");
  check(appkit::windowDisplay(window) == display, "the window knows its display");
  const uint64_t outer = ps_ui_display_add_box(display, 0, 8, 70, 400, 60, "function", "/app/open");
  check(outer != 0, "a clickable box is added");
  check(ps_ui_display_add_label(display, outer, 16, 78, 72, 16, "title", "open") != 0,
        "a label is added");
  check(ps_ui_display_add_badge(
            display, outer, 100, 78, 160, 16, "network", "touches the network") != 0,
        "a badge is added");
  check(ps_ui_display_add_box(display, 0, 8, 8, 400, 40, "header", "") != 0,
        "a box that cannot be clicked is added");
  check(ps_ui_display_add_label(display, 123456, 0, 0, 8, 16, "text", "x") == 0,
        "a bad parent is refused");
  check(ps_ui_display_set_size(display, 640, 300), "the content size is set");
  check(appkit::displayDocumentSize(window) == "640x300", "the scroll area scrolls 640x300");
  expectDisplay(window,
                {"0|box|8,70 400x60|/app/open",
                 "1|label|8,8 72x16|open",
                 "1|badge|92,8 160x16|",
                 "2|label|0,0 160x16|touches the network",
                 "0|box|8,8 400x40|"},
                "the display's views");
  // A second window with a display made after the first one's: a click names the window of its own display.
  check(ps_ui_window_set_development_area(other, true),
        "the second window shows its development area");
  const uint64_t otherDisplay = ps_ui_display_create(other);
  check(otherDisplay != 0 && otherDisplay != display, "the second window has its own display");
  check(ps_ui_display_add_box(otherDisplay, 0, 8, 8, 400, 40, "function", "/app/other") != 0,
        "a clickable box is added to the second display");
  check(appkit::clickDisplayBox(window, "/app/open"), "the box is clicked");
  {
    primec::emitProgressBeat("native_ui_tree_probe: waiting for the display click");
    const int32_t kind = ps_ui_wait_event();
    check(kind == PS_UI_EVENT_DISPLAY_CLICK,
          "the click arrives as a display click event, kind " + std::to_string(kind));
    check(ps_ui_event_widget() == display, "the event names the display");
    check(ps_ui_event_window() == window, "the event names the window of its own display");
    check(std::string(ps_ui_event_text()) == "/app/open", "the event carries the box's id");
  }
  check(appkit::clickDisplayBox(other, "/app/other"), "the box of the second window is clicked");
  {
    primec::emitProgressBeat("native_ui_tree_probe: waiting for the second display click");
    const int32_t kind = ps_ui_wait_event();
    check(kind == PS_UI_EVENT_DISPLAY_CLICK,
          "the second click arrives, kind " + std::to_string(kind));
    check(ps_ui_event_widget() == otherDisplay, "the second event names the second display");
    check(ps_ui_event_window() == other, "the second event names the second window");
  }
  check(!appkit::clickDisplayBox(window, ""), "a box with no id cannot be clicked");
  check(!appkit::clickDisplayBox(window, "/nowhere"), "a box that is not there cannot be clicked");
  // The width of the area: a drag of the divider changes it many times and the program hears one event until it reads the
  // width again; a change of the height alone is not one.
  const int32_t first = ps_ui_display_area_width(display);
  check(first > 0, "the area has a width: " + std::to_string(first));
  check(appkit::resizeDisplayArea(window, first + 40), "the area is made 40 wider");
  check(appkit::resizeDisplayArea(window, first + 90), "and 90 wider");
  check(appkit::resizeDisplayArea(window, first + 120), "and 120 wider");
  check(appkit::clickDisplayBox(window, "/app/open"), "a box is clicked after the resizes");
  {
    primec::emitProgressBeat("native_ui_tree_probe: waiting for the display resize");
    const int32_t kind = ps_ui_wait_event();
    check(kind == PS_UI_EVENT_DISPLAY_RESIZE,
          "the resizes arrive as a display resize event, kind " + std::to_string(kind));
    check(ps_ui_event_widget() == display, "the resize names the display");
    const int32_t next = ps_ui_wait_event();
    check(next == PS_UI_EVENT_DISPLAY_CLICK,
          "one event stood for the three resizes, next kind " + std::to_string(next));
  }
  const int32_t wider = ps_ui_display_area_width(display);
  check(wider > first + 90 && wider <= first + 120,
        "the width is the last one: " + std::to_string(first) + " to " + std::to_string(wider));
  check(appkit::resizeDisplayArea(window, first + 10), "the area is made narrower");
  {
    const int32_t kind = ps_ui_wait_event();
    check(kind == PS_UI_EVENT_DISPLAY_RESIZE,
          "reading the width re-arms the event, kind " + std::to_string(kind));
  }
  check(ps_ui_display_area_width(display) < wider, "the area is narrower");
  check(ps_ui_display_area_width(display + 1000) == 0, "a bad display has no width");
  check(ps_ui_display_clear(display), "the display is cleared");
  check(appkit::displayViews(window).empty(), "no views after a clear");
  check(ps_ui_window_set_development_area(window, false), "the area is taken away");
  check(!ps_ui_display_clear(display), "its display is gone with it");
  check(appkit::windowDisplay(window) == 0, "the window has no display");

  // The sidebar goes away and leaves the window with its content.
  check(ps_ui_window_set_sidebar(window, 0), "the sidebar is taken away");
  check(appkit::sidebarRows(window).empty(), "the window has no sidebar rows");
  check(ps_ui_window_content(window) == view, "the content is as it was");
  check(ps_ui_window_set_sidebar(window, tree), "the tree is shown again");
  check(ps_ui_window_close(window) && ps_ui_window_close(other), "the windows close");

  ps_ui_quit();
  fs::remove_all(root, error);
  if (failures != 0) {
    return 1;
  }
  std::puts("native ui tree: ok");
  return 0;
}
