#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"

#include "third_party/doctest.h"

#include <string>
#include <vector>

namespace headless = primec::ui::headless;

// The display calls of the UI ABI (PS_UI_FEATURE_DISPLAY) on the headless backend: nodes added to the development area of a
// window, the scripted click on a box, and go-to-line. Nothing here opens a window.
TEST_SUITE_BEGIN("primestruct.ui.display");

namespace {
// A window with a sidebar and a development area, as the editor makes for a project; returns its display.
struct Area {
  uint64_t window = 0;
  uint64_t display = 0;
};

Area startArea() {
  headless::reset();
  REQUIRE(ps_ui_init("Test"));
  const uint64_t tree = ps_ui_tree_create();
  Area area;
  area.window = ps_ui_window_create("W", 400, 300);
  REQUIRE(ps_ui_window_set_sidebar(area.window, tree));
  REQUIRE(ps_ui_window_set_development_area(area.window, true));
  area.display = ps_ui_display_create(area.window);
  REQUIRE(area.display != 0);
  return area;
}
} // namespace

TEST_CASE("a display needs the development area and is the same display every time") {
  headless::reset();
  REQUIRE(ps_ui_init("Test"));
  CHECK(ps_ui_supports(PS_UI_FEATURE_DISPLAY));
  const uint64_t window = ps_ui_window_create("W", 400, 300);
  CHECK(ps_ui_display_create(window) == 0);
  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(ps_ui_window_set_sidebar(window, tree));
  CHECK(ps_ui_display_create(window) == 0);
  REQUIRE(ps_ui_window_set_development_area(window, true));
  const uint64_t display = ps_ui_display_create(window);
  CHECK(display != 0);
  CHECK(ps_ui_display_create(window) == display);
  CHECK(headless::windowDisplay(window) == display);
}

TEST_CASE("a display holds boxes, labels and badges with their text, colors and places") {
  const Area area = startArea();
  const uint64_t outer =
      ps_ui_display_add_box(area.display, 0, 8, 70, 944, 40, "function", "/app/open");
  REQUIRE(outer != 0);
  CHECK(ps_ui_display_add_label(area.display, outer, 16, 78, 72, 16, "title", "open") != 0);
  CHECK(ps_ui_display_add_label(area.display, outer, 94, 78, 64, 16, "muted", "function") != 0);
  CHECK(ps_ui_display_add_badge(
            area.display, outer, 164, 78, 160, 16, "network", "touches the network") != 0);
  const uint64_t header = ps_ui_display_add_box(area.display, 0, 8, 8, 944, 56, "header", "");
  CHECK(ps_ui_display_add_label(area.display, header, 16, 16, 56, 16, "title", "program") != 0);
  CHECK(ps_ui_display_set_size(area.display, 960, 400));
  const std::vector<std::string> expected{
      "box 8,70 944x40 function id=/app/open",
      "  label 16,78 72x16 title \"open\"",
      "  label 94,78 64x16 muted \"function\"",
      "  badge 164,78 160x16 network \"touches the network\"",
      "box 8,8 944x56 header",
      "  label 16,16 56x16 title \"program\"",
  };
  CHECK(headless::displayNodes(area.display) == expected);
  CHECK(headless::displaySize(area.display) == std::make_pair(960, 400));
  // A node goes inside a box only; a refused node changes nothing.
  const uint64_t label = ps_ui_display_add_label(area.display, 0, 0, 0, 8, 16, "text", "x");
  REQUIRE(label != 0);
  CHECK(ps_ui_display_add_box(area.display, label, 0, 0, 8, 8, "text", "") == 0);
  CHECK(ps_ui_display_add_box(area.display, 987654, 0, 0, 8, 8, "text", "") == 0);
  CHECK(ps_ui_display_add_box(area.display, 0, 0, 0, -1, 8, "text", "") == 0);
  CHECK_FALSE(ps_ui_display_set_size(area.display, -1, 5));
  CHECK(headless::displayNodes(area.display).size() == expected.size() + 1);
  // Clearing removes every node and the size.
  CHECK(ps_ui_display_clear(area.display));
  CHECK(headless::displayNodes(area.display).empty());
  CHECK(headless::displaySize(area.display) == std::make_pair(0, 0));
}

TEST_CASE("a node of a display has a hover text that can be set and removed") {
  const Area area = startArea();
  const uint64_t box = ps_ui_display_add_box(area.display, 0, 0, 0, 100, 40, "dead", "/app/open");
  const uint64_t label = ps_ui_display_add_label(area.display, box, 4, 4, 40, 16, "title", "open");
  REQUIRE(box != 0);
  REQUIRE(label != 0);
  CHECK(ps_ui_display_set_tooltip(area.display, box, "/app/open: dead, not reached"));
  CHECK(ps_ui_display_set_tooltip(area.display, label, "the name"));
  const std::vector<std::string> shown{
      "box 0,0 100x40 dead id=/app/open tooltip=\"/app/open: dead, not reached\"",
      "  label 4,4 40x16 title \"open\" tooltip=\"the name\"",
  };
  CHECK(headless::displayNodes(area.display) == shown);
  CHECK(ps_ui_display_set_tooltip(area.display, label, ""));
  CHECK(headless::displayNodes(area.display)[1] == "  label 4,4 40x16 title \"open\"");
  // A node the display does not hold, or a display that is not one, refuses.
  CHECK_FALSE(ps_ui_display_set_tooltip(area.display, label + 1000, "x"));
  CHECK_FALSE(ps_ui_display_set_tooltip(area.display + 1000, box, "x"));
  CHECK_FALSE(ps_ui_display_set_tooltip(area.display, box, nullptr));
}

TEST_CASE("a scripted click on a clickable box is an event with its id, others are dropped") {
  const Area area = startArea();
  const uint64_t box =
      ps_ui_display_add_box(area.display, 0, 0, 0, 100, 40, "function", "/app/open");
  REQUIRE(box != 0);
  REQUIRE(ps_ui_display_add_box(area.display, 0, 0, 50, 100, 40, "header", "") != 0);
  headless::pushDisplayClick(area.display, "/app/missing");
  headless::pushDisplayClick(area.display, "");
  headless::pushDisplayClick(area.display, "/app/open");
  headless::pushDisplayClick(area.display + 100, "/app/open");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_DISPLAY_CLICK);
  CHECK(ps_ui_event_widget() == area.display);
  CHECK(ps_ui_event_window() == area.window);
  CHECK(std::string(ps_ui_event_text()) == "/app/open");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  const std::string scenario = headless::pushedScenario();
  CHECK(scenario.find("dclick:" + std::to_string(area.display) + ":/app/missing;dclick:") == 0);
}

TEST_CASE("a scripted resize of the area is an event and resizes that wait merge") {
  const Area area = startArea();
  CHECK(ps_ui_display_area_width(area.display) == 480);
  CHECK(ps_ui_display_area_width(0) == 0);
  CHECK(ps_ui_display_area_width(area.display + 100) == 0);
  headless::pushDisplayResize(area.display, 700);
  headless::pushDisplayResize(area.display, 900);
  CHECK(ps_ui_display_area_width(area.display) == 480); // the area changes when the event arrives
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_DISPLAY_RESIZE);
  CHECK(ps_ui_event_widget() == area.display);
  CHECK(ps_ui_event_window() == area.window);
  CHECK(ps_ui_display_area_width(area.display) == 900);
  // After the delivery a resize is a new event.
  headless::pushDisplayResize(area.display, 520);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_DISPLAY_RESIZE);
  CHECK(ps_ui_display_area_width(area.display) == 520);
  // A display that is not there, and one whose area went, get no event.
  headless::pushDisplayResize(area.display + 100, 300);
  REQUIRE(ps_ui_window_set_development_area(area.window, false));
  headless::pushDisplayResize(area.display, 300);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(ps_ui_display_area_width(area.display) == 0);
}

TEST_CASE("taking the development area away or closing the window ends the display") {
  Area area = startArea();
  REQUIRE(ps_ui_display_add_box(area.display, 0, 0, 0, 10, 10, "function", "/a") != 0);
  CHECK(ps_ui_window_set_development_area(area.window, false));
  CHECK_FALSE(ps_ui_display_clear(area.display));
  CHECK(ps_ui_display_add_label(area.display, 0, 0, 0, 8, 16, "text", "x") == 0);
  CHECK(ps_ui_display_create(area.window) == 0);
  // The last picture stays readable for a test.
  CHECK(headless::displayNodes(area.display).size() == 1);
  // The area comes back with a new, empty display.
  REQUIRE(ps_ui_window_set_development_area(area.window, true));
  const uint64_t again = ps_ui_display_create(area.window);
  CHECK(again != 0);
  CHECK(again != area.display);
  CHECK(headless::displayNodes(again).empty());
  headless::pushDisplayClick(again, "/a");
  CHECK(ps_ui_window_close(area.window));
  CHECK_FALSE(ps_ui_display_clear(again));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("go to line selects the line and leaves the text unmodified") {
  headless::reset();
  REQUIRE(ps_ui_init("Test"));
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_text_view_set_text(view, "one\ntwo\nthree\n"));
  CHECK(ps_ui_text_view_goto_line(view, 2));
  CHECK(headless::selection(view) == std::make_pair(4, 7));
  CHECK(ps_ui_text_view_goto_line(view, 1));
  CHECK(headless::selection(view) == std::make_pair(0, 3));
  CHECK(ps_ui_text_view_goto_line(view, 3));
  CHECK(headless::selection(view) == std::make_pair(8, 13));
  // A line past the last selects the last; the empty line after the final line break is not a line.
  CHECK(ps_ui_text_view_goto_line(view, 99));
  CHECK(headless::selection(view) == std::make_pair(8, 13));
  CHECK_FALSE(ps_ui_text_view_goto_line(view, 0));
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
  REQUIRE(ps_ui_text_view_set_text(view, "no break at the end"));
  CHECK(ps_ui_text_view_goto_line(view, 7));
  CHECK(headless::selection(view) == std::make_pair(0, 19));
}

TEST_CASE("the first visible line is set, read, clamped and reset by loading a file") {
  headless::reset();
  REQUIRE(ps_ui_init("Test"));
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_text_view_set_text(view, "one\ntwo\nthree\n"));
  CHECK(ps_ui_text_view_first_line(view) == 1);
  CHECK(ps_ui_text_view_set_first_line(view, 2));
  CHECK(ps_ui_text_view_first_line(view) == 2);
  // A line past the last is the last; the empty line after the final line break is not a line.
  CHECK(ps_ui_text_view_set_first_line(view, 99));
  CHECK(ps_ui_text_view_first_line(view) == 3);
  CHECK_FALSE(ps_ui_text_view_set_first_line(view, 0));
  CHECK(ps_ui_text_view_first_line(view) == 3);
  // Scrolling is not an edit: the text, the selection and the modified flag stay.
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
  CHECK(headless::selection(view) == std::make_pair(0, 0));
  // Text that is shorter than the scroll position reads back as its last line.
  REQUIRE(ps_ui_text_view_set_text(view, "a\nb"));
  CHECK(ps_ui_text_view_first_line(view) == 2);
  // The user scrolls (scripted); a bad view has no first line.
  headless::pushScrollTo(view, 2);
  CHECK(headless::pushedScenario() == "scroll:" + std::to_string(view) + ":2");
  CHECK(ps_ui_text_view_first_line(123456) == 0);
  CHECK_FALSE(ps_ui_text_view_set_first_line(123456, 1));
}

TEST_SUITE_END();
