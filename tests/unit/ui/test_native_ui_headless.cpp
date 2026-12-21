#include "tests/support/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"
#include "primec/ui/PendingScriptCount.h"
#include "primec/ui/ScriptRunner.h"
#include "primec/ui/ScriptSilenceGuard.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <string>
#include <unordered_map>
#include <thread>
#include <vector>

namespace headless = primec::ui::headless;


TEST_SUITE_BEGIN("primestruct.ui.headless");

namespace {
// Fresh backend with the app started.
void startApp() {
  headless::reset();
  REQUIRE(ps_ui_init("Test"));
}

bool logContains(const std::string &line) {
  for (const auto &entry : headless::callLog()) {
    if (entry == line) {
      return true;
    }
  }
  return false;
}
} // namespace

TEST_CASE("headless backend reports its version and platform") {
  startApp();
  CHECK(ps_ui_abi_version() == PS_UI_ABI_VERSION);
  CHECK(ps_ui_platform() == PS_UI_PLATFORM_HEADLESS);
}

TEST_CASE("headless backend delivers pointer and key events only for watched widgets") {
  startApp();
  CHECK(ps_ui_supports(PS_UI_FEATURE_INPUT_EVENTS));
  CHECK(ps_ui_supports(PS_UI_FEATURE_CANVAS));
  CHECK_FALSE(ps_ui_supports(1000));
  const uint64_t window = ps_ui_window_create("W", 200, 100);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  const uint64_t button = ps_ui_button_create("Go");
  const uint64_t menu = ps_ui_menu_create("File");
  CHECK_FALSE(ps_ui_widget_watch(window, PS_UI_WATCH_HOVER)); // a window is not a widget
  CHECK_FALSE(ps_ui_widget_watch(menu, PS_UI_WATCH_HOVER));
  CHECK_FALSE(ps_ui_widget_watch(button, 32));                 // not a watch bit
  CHECK(ps_ui_widget_watch(button, PS_UI_WATCH_HOVER | PS_UI_WATCH_MOUSE_DOWN));
  CHECK(ps_ui_widget_watch(view, PS_UI_WATCH_KEY_DOWN));
  CHECK(headless::watchedEvents(button) == 3);

  headless::pushMouseUp(button, PS_UI_BUTTON_PRIMARY, 1, 2); // not watched: skipped
  headless::pushMouseDown(button, PS_UI_BUTTON_MIDDLE, 7, 8, PS_UI_MOD_ALT | PS_UI_MOD_CONTROL, 3);
  headless::pushKeyDown(view, 'q', PS_UI_MOD_META, true);
  headless::pushKeyDown(view, 'x'); // typed by the view
  headless::pushKeyDown(view, PS_UI_KEY_RIGHT); // kept by the view
  headless::pushPointerEnter(button, 4, 5);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_MOUSE_DOWN);
  CHECK(ps_ui_event_widget() == button);
  CHECK(ps_ui_event_button() == PS_UI_BUTTON_MIDDLE);
  CHECK(ps_ui_event_x() == 7);
  CHECK(ps_ui_event_y() == 8);
  CHECK(ps_ui_event_modifiers() == (PS_UI_MOD_ALT | PS_UI_MOD_CONTROL));
  CHECK(ps_ui_event_click_count() == 3);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_KEY_DOWN);
  CHECK(ps_ui_event_widget() == view);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_event_key() == 'q');
  CHECK(ps_ui_event_modifiers() == PS_UI_MOD_META);
  CHECK(ps_ui_event_repeat());
  CHECK(ps_ui_event_button() == PS_UI_BUTTON_NONE);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "x");
  CHECK(ps_ui_event_key() == 0); // fields of another kind read as 0
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_POINTER_ENTER);
  CHECK(ps_ui_event_x() == 4);
  CHECK(ps_ui_event_y() == 5);
  CHECK(ps_ui_event_click_count() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(headless::pushedScenario() == "up:" + std::to_string(button) + ":0:1:2:0:1;down:" + std::to_string(button) +
                                          ":2:7:8:6:3;keydown:" + std::to_string(view) + ":113:8:1;keydown:" +
                                          std::to_string(view) + ":120:0:0;keydown:" + std::to_string(view) +
                                          ":-7:0:0;enter:" + std::to_string(button) + ":4:5:0");
  // Stopping the watch stops the events.
  CHECK(ps_ui_widget_watch(button, 0));
  CHECK(headless::watchedEvents(button) == 0);
  headless::pushPointerEnter(button, 1, 1);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("headless backend reports the first frame once, after the first shown window") {
  startApp();
  CHECK(ps_ui_supports(PS_UI_FEATURE_FIRST_FRAME));
  const uint64_t first = ps_ui_window_create("First", 200, 100);
  const uint64_t second = ps_ui_window_create("Second", 200, 100);
  CHECK(ps_ui_watch_first_frame());
  CHECK(ps_ui_window_show(first));
  CHECK(ps_ui_window_show(second));
  headless::pushCommand(7);
  // The window is drawn as soon as it is shown: the first frame comes ahead of the user's actions, with the first
  // window shown.
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_FIRST_FRAME);
  CHECK(ps_ui_event_window() == first);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  // It came once: asking again is refused.
  CHECK_FALSE(ps_ui_watch_first_frame());
  CHECK(headless::callLog().back() == "ps_ui_watch_first_frame() -> false");
}

TEST_CASE("headless backend places the first frame where the scenario puts it") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 200, 100);
  CHECK(ps_ui_window_show(window));
  CHECK(ps_ui_watch_first_frame());
  headless::pushOpenFile(
      "/launch/doc.txt"); // a file the system asked to open before the window was drawn
  headless::pushFirstFrame();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_OPEN_FILE);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_FIRST_FRAME);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(headless::pushedScenario() == "openfile:/launch/doc.txt;frame");
}

TEST_CASE("headless backend sends no first frame unasked or without a shown window") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 200, 100);
  CHECK(ps_ui_window_show(window));
  headless::pushCommand(3);
  headless::pushFirstFrame(); // placed, but the program never asked: skipped
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  // Asked for, but no window was shown: nothing to draw, so no event.
  startApp();
  CHECK(ps_ui_window_create("Hidden", 200, 100) != 0);
  CHECK(ps_ui_watch_first_frame());
  headless::pushCommand(4);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  // Before ps_ui_init the request fails.
  headless::reset();
  CHECK_FALSE(ps_ui_watch_first_frame());
}

TEST_CASE("headless backend starts once and rejects calls before init") {
  headless::reset();
  CHECK(ps_ui_window_create("Early", 100, 100) == 0);
  CHECK(ps_ui_text_view_create() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_NONE);
  CHECK(ps_ui_init("Test"));
  CHECK_FALSE(ps_ui_init("Again"));
  CHECK(ps_ui_window_create("Late", 100, 100) != 0);
}

namespace {
// Installs a fault hook that records the messages, and removes it when the test ends.
struct FaultRecorder {
  std::vector<std::string> messages;
  FaultRecorder() {
    headless::setFaultHook([this](const std::string &message) { messages.push_back(message); });
  }
  ~FaultRecorder() { headless::setFaultHook({}); }
};
} // namespace

TEST_CASE("headless backend calls on the init thread succeed without a fault") {
  startApp();
  FaultRecorder faults;
  const uint64_t window = ps_ui_window_create("Own", 100, 100);
  CHECK(window != 0);
  const uint64_t tab = ps_ui_window_create("Tab", 100, 100);
  CHECK(ps_ui_window_add_tab(window, tab));
  CHECK(ps_ui_window_show(window));
  CHECK(faults.messages.empty());
}

TEST_CASE("headless backend faults a call from another thread") {
  startApp();
  const uint64_t window = ps_ui_window_create("Own", 100, 100);
  const uint64_t tab = ps_ui_window_create("Tab", 100, 100);
  REQUIRE(window != 0);
  REQUIRE(tab != 0);
  const size_t logged = headless::callLog().size();
  FaultRecorder faults;
  uint64_t foreignWindow = 1;
  bool foreignAdd = true;
  std::thread other([&] {
    foreignWindow = ps_ui_window_create("Foreign", 100, 100);
    foreignAdd = ps_ui_window_add_tab(window, tab);
  });
  other.join();
  CHECK(foreignWindow == 0);
  CHECK_FALSE(foreignAdd);
  REQUIRE(faults.messages.size() == 2);
  CHECK(faults.messages[0] == "ui call off the main thread: ps_ui_window_create");
  CHECK(faults.messages[1] == "ui call off the main thread: ps_ui_window_add_tab");
  CHECK(headless::callLog().size() == logged);
  CHECK(headless::tabGroup(window).empty());
  CHECK(ps_ui_window_create("Own again", 100, 100) != 0);
}

TEST_CASE("headless backend faults ps_ui_init from a second thread") {
  startApp();
  FaultRecorder faults;
  bool again = true;
  std::thread other([&] { again = ps_ui_init("Second"); });
  other.join();
  CHECK_FALSE(again);
  REQUIRE(faults.messages.size() == 1);
  CHECK(faults.messages[0] == "ui call off the main thread: ps_ui_init");
}

TEST_CASE("headless backend faults a call before init on no thread") {
  headless::reset();
  FaultRecorder faults;
  std::thread other([] { ps_ui_window_create("Early", 100, 100); });
  other.join();
  CHECK(faults.messages.empty());
}

TEST_CASE("headless windows hold a text view and track title and edited state") {
  startApp();
  const uint64_t window = ps_ui_window_create("Untitled", 720, 480);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(window != 0);
  REQUIRE(view != 0);
  CHECK(window != view);
  CHECK(ps_ui_window_set_content(window, view));
  CHECK(ps_ui_window_set_title(window, "notes.txt"));
  CHECK(ps_ui_window_set_edited(window, true));
  CHECK(ps_ui_window_show(window));
  const auto state = headless::windowState(window);
  CHECK(state.title == "notes.txt");
  CHECK(state.width == 720);
  CHECK(state.height == 480);
  CHECK(state.content == view);
  CHECK(state.edited);
  CHECK(state.shown);
  CHECK_FALSE(state.closed);
}

TEST_CASE("headless windowHandles lists every window of the run, closed ones included") {
  startApp();
  CHECK(headless::windowHandles().empty());
  const uint64_t first = ps_ui_window_create("One", 320, 200);
  const uint64_t second = ps_ui_window_create("Two", 320, 200);
  REQUIRE(first != 0);
  REQUIRE(second != 0);
  CHECK(headless::windowHandles() == std::vector<uint64_t>{first, second});
  CHECK(ps_ui_window_close(first));
  CHECK(headless::windowHandles() == std::vector<uint64_t>{first, second});
}

TEST_CASE("headless windows reject bad sizes handles and shared content") {
  startApp();
  CHECK(ps_ui_window_create("Flat", 0, 100) == 0);
  CHECK(ps_ui_window_create("Thin", 100, -1) == 0);
  const uint64_t first = ps_ui_window_create("First", 100, 100);
  const uint64_t second = ps_ui_window_create("Second", 100, 100);
  const uint64_t view = ps_ui_text_view_create();
  CHECK_FALSE(ps_ui_window_set_content(first, 999));
  CHECK_FALSE(ps_ui_window_set_content(999, view));
  CHECK_FALSE(ps_ui_window_set_content(first, second));
  CHECK(ps_ui_window_set_content(first, view));
  CHECK_FALSE(ps_ui_window_set_content(second, view));
  CHECK_FALSE(ps_ui_window_set_title(999, "x"));
  CHECK_FALSE(ps_ui_window_show(0));
}

TEST_CASE("headless closed windows invalidate their handle") {
  startApp();
  const uint64_t window = ps_ui_window_create("Doomed", 100, 100);
  CHECK(ps_ui_window_close(window));
  CHECK_FALSE(ps_ui_window_close(window));
  CHECK_FALSE(ps_ui_window_show(window));
  CHECK_FALSE(ps_ui_window_set_title(window, "Zombie"));
  const auto state = headless::windowState(window);
  CHECK(state.closed);
  CHECK(state.title == "Doomed");
}

TEST_CASE("headless text views store text and flags") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  CHECK(std::string(ps_ui_text_view_get_text(view)).empty());
  CHECK(ps_ui_text_view_set_text(view, "héllo\nworld"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "héllo\nworld");
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
  CHECK_FALSE(headless::isMonospace(view));
  CHECK(ps_ui_text_view_set_monospace(view, true));
  CHECK(headless::isMonospace(view));
  CHECK(std::string(ps_ui_text_view_get_text(999)).empty());
  CHECK_FALSE(ps_ui_text_view_set_text(999, "x"));
  CHECK_FALSE(ps_ui_text_view_is_modified(999));
  CHECK_FALSE(ps_ui_text_view_clear_modified(999));
}

namespace {
std::string scratchFile(const std::string &name, const std::string &contents) {
  const std::filesystem::path path = primec::testing::testScratchDir("native_ui_headless") / name;
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << contents;
  return path.string();
}

std::string readScratchFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}
} // namespace

TEST_CASE("headless text views load UTF-8 files without marking them modified") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  const std::string path = scratchFile("load.txt", "h\xC3\xA9llo\nw\xC3\xB6rld \xF0\x9F\x99\x82\n");
  REQUIRE(ps_ui_text_view_set_text(view, "old"));
  headless::pushTypeText(view, "!");
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  REQUIRE(ps_ui_text_view_is_modified(view));
  CHECK(ps_ui_text_view_load_file(view, path.c_str()));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "h\xC3\xA9llo\nw\xC3\xB6rld \xF0\x9F\x99\x82\n");
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
  CHECK(std::string(ps_ui_last_error()).empty());
}

TEST_CASE("headless text views report files they cannot load") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_text_view_set_text(view, "keep"));
  CHECK_FALSE(ps_ui_text_view_load_file(view, "/definitely/not/here.txt"));
  CHECK(std::string(ps_ui_last_error()).find("cannot open /definitely/not/here.txt") == 0);
  const std::string bad = scratchFile("bad.txt", "ok \xC3\x28 broken");
  CHECK_FALSE(ps_ui_text_view_load_file(view, bad.c_str()));
  CHECK(std::string(ps_ui_last_error()).find("not valid UTF-8") != std::string::npos);
  const std::string truncated = scratchFile("truncated.txt", "cut \xE2\x82");
  CHECK_FALSE(ps_ui_text_view_load_file(view, truncated.c_str()));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "keep");
  CHECK_FALSE(ps_ui_text_view_load_file(999, bad.c_str()));
  CHECK(std::string(ps_ui_last_error()) == "invalid text view");
}

TEST_CASE("headless text views save their text and report write failures") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_text_view_set_text(view, "line one\nline two"));
  const std::string path = scratchFile("save.txt", "previous contents that are longer");
  CHECK(ps_ui_text_view_save_file(view, path.c_str()));
  CHECK(readScratchFile(path) == "line one\nline two");
  CHECK_FALSE(ps_ui_text_view_save_file(view, "/definitely/not/here/out.txt"));
  CHECK(std::string(ps_ui_last_error()).find("cannot write /definitely/not/here/out.txt") == 0);
  CHECK_FALSE(ps_ui_text_view_save_file(999, path.c_str()));
}

TEST_CASE("headless typing modifies a view and delivers a text changed event") {
  startApp();
  const uint64_t window = ps_ui_window_create("Typing", 100, 100);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  REQUIRE(ps_ui_text_view_set_text(view, "abc"));
  headless::pushTypeText(view, "def");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_event_widget() == view);
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "abcdef");
  CHECK(ps_ui_text_view_is_modified(view));
  CHECK(ps_ui_text_view_clear_modified(view));
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
}

TEST_CASE("headless typing at widget zero targets the first text view") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  headless::pushTypeText(0, "hi");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_widget() == view);
  CHECK(ps_ui_event_window() == 0);
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "hi");
}

TEST_CASE("headless events replay in order and end with a quit request") {
  startApp();
  const uint64_t window = ps_ui_window_create("Events", 100, 100);
  headless::pushCommand(7);
  headless::pushCloseWindow(window);
  headless::pushCommand(9);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 7);
  CHECK(ps_ui_event_window() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_WINDOW_CLOSE_REQUESTED);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_event_command() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 9);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("headless actions aimed at missing targets are skipped") {
  startApp();
  const uint64_t window = ps_ui_window_create("Gone", 100, 100);
  REQUIRE(ps_ui_window_close(window));
  headless::pushCloseWindow(window);
  headless::pushTypeText(0, "nobody home");
  headless::pushCommand(3);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 3);
}

TEST_CASE("headless quit ends the event stream") {
  startApp();
  headless::pushCommand(1);
  ps_ui_quit();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  headless::pushQuit();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("headless menus list their items in the menu bar") {
  startApp();
  const uint64_t file = ps_ui_menu_create("File");
  const uint64_t edit = ps_ui_menu_create("Edit");
  REQUIRE(file != 0);
  CHECK(ps_ui_menu_add_item(file, "Save", "cmd+s", 3));
  CHECK(ps_ui_menu_add_item(file, "Close", "", 4));
  CHECK(ps_ui_menu_add_separator(file));
  CHECK(ps_ui_menu_add_standard(file, PS_UI_STANDARD_QUIT));
  CHECK(ps_ui_menu_add_standard(edit, PS_UI_STANDARD_UNDO));
  CHECK(headless::menuBarItems().empty());
  CHECK(ps_ui_menu_bar_add(file));
  CHECK(ps_ui_menu_bar_add(edit));
  CHECK_FALSE(ps_ui_menu_bar_add(file));
  const std::vector<std::string> expected{"File>Save (cmd+s) #3", "File>Close #4", "File>-", "File>standard 8",
                                          "Edit>standard 1"};
  CHECK(headless::menuBarItems() == expected);
}

TEST_CASE("headless menus reject bad handles and standard ids") {
  startApp();
  const uint64_t menu = ps_ui_menu_create("File");
  CHECK_FALSE(ps_ui_menu_add_item(999, "x", "", 1));
  CHECK_FALSE(ps_ui_menu_add_separator(0));
  CHECK_FALSE(ps_ui_menu_add_standard(menu, 0));
  CHECK_FALSE(ps_ui_menu_add_standard(menu, 99));
  CHECK_FALSE(ps_ui_menu_bar_add(999));
  CHECK(headless::menuBarItems().empty());
}

TEST_CASE("headless text views keep style runs in call order and validate their ranges") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  // "h\xC3\xA9llo \xE6\x97\xA5": bytes 0 h, 1-2 e-acute, 3 l, 4 l, 5 o, 6 space, 7-9 the CJK character.
  REQUIRE(ps_ui_text_view_set_text(view, "h\xC3\xA9llo \xE6\x97\xA5"));
  CHECK(ps_ui_text_view_add_style(view, 0, 6, 0xFF0000, PS_UI_STYLE_BOLD));
  CHECK(ps_ui_text_view_add_style(view, 7, 10, 0x00FF00, PS_UI_STYLE_BOLD | PS_UI_STYLE_ITALIC));
  CHECK(ps_ui_text_view_add_style(view, 3, 5, 0x0000FF, 0));
  const std::vector<headless::StyleRun> runs{{0, 6, 0xFF0000, 1}, {7, 10, 0x00FF00, 3}, {3, 5, 0x0000FF, 0}};
  CHECK(headless::styleRuns(view) == runs);
  // Rejected: empty, reversed, past the end, negative, and inside a code point.
  CHECK_FALSE(ps_ui_text_view_add_style(view, 3, 3, 1, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(view, 5, 3, 1, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(view, 0, 11, 1, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(view, -1, 3, 1, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(view, 2, 4, 1, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(view, 0, 8, 1, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(999, 0, 1, 1, 0));
  CHECK(headless::styleRuns(view).size() == 3);
  // Styling is presentation only.
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
  CHECK(ps_ui_text_view_clear_styles(view));
  CHECK(headless::styleRuns(view).empty());
  CHECK_FALSE(ps_ui_text_view_clear_styles(999));
}

TEST_CASE("headless style runs go away when the text is replaced but survive typing") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_text_view_set_text(view, "abc"));
  REQUIRE(ps_ui_text_view_add_style(view, 0, 3, 0x123456, 0));
  headless::pushTypeText(view, "d");
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(headless::styleRuns(view).size() == 1);
  REQUIRE(ps_ui_text_view_set_text(view, "xyz"));
  CHECK(headless::styleRuns(view).empty());
}

TEST_CASE("headless tab groups hold windows in tab order and select the newest tab") {
  startApp();
  const uint64_t first = ps_ui_window_create("One", 100, 100);
  const uint64_t second = ps_ui_window_create("Two", 100, 100);
  const uint64_t third = ps_ui_window_create("Three", 100, 100);
  REQUIRE(ps_ui_window_show(first));
  CHECK(ps_ui_active_window() == first);
  CHECK(headless::tabGroup(first).empty());
  CHECK(ps_ui_window_add_tab(first, second));
  CHECK(ps_ui_active_window() == second);
  CHECK(ps_ui_window_add_tab(second, third));
  const std::vector<uint64_t> group{first, second, third};
  CHECK(headless::tabGroup(first) == group);
  CHECK(headless::tabGroup(third) == group);
  // Rejected: the same window, a window that already has a group, bad handles.
  CHECK_FALSE(ps_ui_window_add_tab(first, first));
  CHECK_FALSE(ps_ui_window_add_tab(first, third));
  CHECK_FALSE(ps_ui_window_add_tab(first, 999));
  CHECK_FALSE(ps_ui_window_add_tab(999, first));
}

TEST_CASE("headless background tabs join after their host and leave the selection alone") {
  startApp();
  const uint64_t first = ps_ui_window_create("One", 100, 100);
  const uint64_t second = ps_ui_window_create("Two", 100, 100);
  const uint64_t third = ps_ui_window_create("Three", 100, 100);
  REQUIRE(ps_ui_window_show(first));
  CHECK(ps_ui_window_add_background_tab(first, second));
  CHECK(ps_ui_active_window() == first);
  // Right after its host, not at the end of the group.
  CHECK(ps_ui_window_add_background_tab(first, third));
  CHECK(ps_ui_active_window() == first);
  const std::vector<uint64_t> group{first, third, second};
  CHECK(headless::tabGroup(first) == group);
  CHECK(ps_ui_window_select(second));
  CHECK(ps_ui_active_window() == second);
}

TEST_CASE("headless background tabs are refused like other tabs") {
  startApp();
  const uint64_t first = ps_ui_window_create("One", 100, 100);
  const uint64_t second = ps_ui_window_create("Two", 100, 100);
  REQUIRE(ps_ui_window_add_background_tab(first, second));
  CHECK_FALSE(ps_ui_window_add_background_tab(first, first));
  CHECK_FALSE(ps_ui_window_add_background_tab(first, second)); // already in a group
  CHECK_FALSE(ps_ui_window_add_background_tab(first, 999));
  CHECK_FALSE(ps_ui_window_add_background_tab(999, first));
  const uint64_t settings = ps_ui_window_create("Settings", 100, 100);
  REQUIRE(ps_ui_window_set_style(settings, PS_UI_WINDOW_SETTINGS));
  CHECK_FALSE(ps_ui_window_add_background_tab(first, settings)); // a settings window is never a tab
  headless::reset();
  CHECK_FALSE(ps_ui_window_add_background_tab(1, 2)); // before ps_ui_init
}

TEST_CASE("headless windows enumerate in creation order and the active window follows closes") {
  startApp();
  CHECK(ps_ui_active_window() == 0);
  CHECK(ps_ui_window_count() == 0);
  const uint64_t a = ps_ui_window_create("A", 100, 100);
  const uint64_t b = ps_ui_window_create("B", 100, 100);
  const uint64_t c = ps_ui_window_create("C", 100, 100);
  REQUIRE(ps_ui_window_add_tab(a, b));
  REQUIRE(ps_ui_window_add_tab(b, c));
  CHECK(ps_ui_window_count() == 3);
  CHECK(ps_ui_window_at(0) == a);
  CHECK(ps_ui_window_at(2) == c);
  CHECK(ps_ui_window_at(3) == 0);
  CHECK(ps_ui_window_at(-1) == 0);
  CHECK(ps_ui_active_window() == c);
  REQUIRE(ps_ui_window_close(c));
  CHECK(ps_ui_window_count() == 2);
  CHECK(ps_ui_active_window() == b);
  CHECK(headless::tabGroup(a) == std::vector<uint64_t>{a, b});
  headless::pushActivateWindow(a);
  headless::pushQuit();
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(ps_ui_active_window() == a);
  REQUIRE(ps_ui_window_close(a));
  REQUIRE(ps_ui_window_close(b));
  CHECK(ps_ui_window_count() == 0);
  CHECK(ps_ui_active_window() == 0);
}

TEST_CASE("headless tabs can be counted, indexed and selected") {
  startApp();
  const uint64_t a = ps_ui_window_create("A", 100, 100);
  const uint64_t b = ps_ui_window_create("B", 100, 100);
  const uint64_t c = ps_ui_window_create("C", 100, 100);
  // A window in no group is its own single tab.
  CHECK(ps_ui_window_tab_count(a) == 1);
  CHECK(ps_ui_window_tab_at(a, 0) == a);
  CHECK(ps_ui_window_tab_at(a, 1) == 0);
  REQUIRE(ps_ui_window_add_tab(a, b));
  REQUIRE(ps_ui_window_add_tab(a, c));
  for (const uint64_t member : {a, b, c}) {
    CHECK(ps_ui_window_tab_count(member) == 3);
    CHECK(ps_ui_window_tab_at(member, 0) == a);
    CHECK(ps_ui_window_tab_at(member, 2) == c);
  }
  CHECK(ps_ui_window_tab_at(b, 3) == 0);
  CHECK(ps_ui_window_tab_at(b, -1) == 0);
  CHECK(ps_ui_active_window() == c);
  CHECK(ps_ui_window_select(a));
  CHECK(ps_ui_active_window() == a);
  REQUIRE(ps_ui_window_close(b));
  CHECK(ps_ui_window_tab_count(a) == 2);
  CHECK(ps_ui_window_tab_at(a, 1) == c);
  CHECK_FALSE(ps_ui_window_select(b));
  CHECK(ps_ui_window_tab_count(b) == 0);
  CHECK(ps_ui_window_tab_at(999, 0) == 0);
}

TEST_CASE("headless windows keep their own content and document path") {
  startApp();
  const uint64_t a = ps_ui_window_create("A", 100, 100);
  const uint64_t b = ps_ui_window_create("B", 100, 100);
  const uint64_t viewA = ps_ui_text_view_create();
  const uint64_t viewB = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(a, viewA));
  REQUIRE(ps_ui_window_set_content(b, viewB));
  CHECK(ps_ui_window_content(a) == viewA);
  CHECK(ps_ui_window_content(b) == viewB);
  CHECK(ps_ui_window_content(999) == 0);
  CHECK_FALSE(ps_ui_window_has_path(a));
  CHECK(std::string(ps_ui_window_path(a)).empty());
  CHECK(ps_ui_window_set_path(a, "/docs/a.txt"));
  CHECK(ps_ui_window_set_path(b, "/docs/b.txt"));
  CHECK(ps_ui_window_has_path(a));
  CHECK(std::string(ps_ui_window_path(a)) == "/docs/a.txt");
  CHECK(std::string(ps_ui_window_path(b)) == "/docs/b.txt");
  CHECK(headless::windowPath(b) == "/docs/b.txt");
  CHECK(ps_ui_window_set_path(a, ""));
  CHECK_FALSE(ps_ui_window_has_path(a));
  CHECK_FALSE(ps_ui_window_set_path(999, "x"));
  CHECK_FALSE(ps_ui_window_has_path(999));
  REQUIRE(ps_ui_window_close(b));
  CHECK(ps_ui_window_content(b) == 0);
  CHECK(std::string(ps_ui_window_path(b)).empty());
}

TEST_CASE("headless dialogs answer from the script and then default") {
  startApp();
  headless::pushOpenPanelAnswer("/docs/a.txt");
  headless::pushSavePanelAnswer("/docs/b.txt");
  headless::pushAlertAnswer(2);
  CHECK(std::string(ps_ui_open_panel("Open")) == "/docs/a.txt");
  CHECK(ps_ui_panel_chosen());
  CHECK(std::string(ps_ui_open_panel("Open")).empty());
  CHECK_FALSE(ps_ui_panel_chosen());
  CHECK(std::string(ps_ui_save_panel("Save", "Untitled.txt")) == "/docs/b.txt");
  CHECK(ps_ui_panel_chosen());
  CHECK(std::string(ps_ui_save_panel("Save", "Untitled.txt")).empty());
  CHECK_FALSE(ps_ui_panel_chosen());
  CHECK(ps_ui_alert("Save changes?", "Unsaved text", "Save\nDiscard\nCancel") == 2);
  CHECK(ps_ui_alert("Save changes?", "Unsaved text", "Save\nDiscard\nCancel") == 0);
}

TEST_CASE("headless alerts clamp answers outside the offered buttons") {
  startApp();
  headless::pushAlertAnswer(5);
  headless::pushAlertAnswer(-3);
  CHECK(ps_ui_alert("m", "d", "OK") == 0);
  CHECK(ps_ui_alert("m", "d", "OK\nCancel") == 0);
}

TEST_CASE("headless backend records every call in order") {
  startApp();
  const uint64_t window = ps_ui_window_create("Say \"hi\"", 720, 480);
  const uint64_t view = ps_ui_text_view_create();
  ps_ui_window_set_content(window, view);
  ps_ui_text_view_set_text(view, "a\nb");
  ps_ui_text_view_get_text(view);
  ps_ui_window_show(window);
  ps_ui_window_set_edited(window, true);
  ps_ui_window_close(404);
  headless::pushCommand(5);
  ps_ui_wait_event();
  ps_ui_event_command();
  const std::vector<std::string> expected{
      "ps_ui_init(\"Test\") -> true",
      "ps_ui_window_create(\"Say \\\"hi\\\"\", 720, 480) -> 1",
      "ps_ui_text_view_create() -> 2",
      "ps_ui_window_set_content(1, 2) -> true",
      "ps_ui_text_view_set_text(2, \"a\\nb\") -> true",
      "ps_ui_text_view_get_text(2) -> \"a\\nb\"",
      "ps_ui_window_show(1) -> true",
      "ps_ui_window_set_edited(1, true) -> true",
      "ps_ui_window_close(404) -> false",
      "ps_ui_wait_event() -> command",
      "ps_ui_event_command() -> 5",
  };
  CHECK(headless::callLog() == expected);
}

TEST_CASE("headless reset forgets everything and restarts handles") {
  startApp();
  const uint64_t first = ps_ui_window_create("One", 100, 100);
  headless::pushCommand(1);
  headless::reset();
  CHECK(headless::callLog().empty());
  REQUIRE(ps_ui_init("Again"));
  CHECK(ps_ui_window_create("Two", 100, 100) == first);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(logContains("ps_ui_init(\"Again\") -> true"));
}


TEST_CASE("a text view shows or hides its line number bar") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  CHECK_FALSE(headless::lineNumbersVisible(view));
  CHECK(ps_ui_text_view_set_line_numbers(view, true));
  CHECK(headless::lineNumbersVisible(view));
  CHECK_FALSE(headless::styleRuns(view).size() != 0);
  CHECK(ps_ui_text_view_is_modified(view) == false);  // presentation only
  CHECK(ps_ui_text_view_set_line_numbers(view, false));
  CHECK_FALSE(headless::lineNumbersVisible(view));
  CHECK_FALSE(ps_ui_text_view_set_line_numbers(999, true));
  CHECK(logContains("ps_ui_text_view_set_line_numbers(" + std::to_string(view) + ", true) -> true"));
  CHECK(logContains("ps_ui_text_view_set_line_numbers(999, true) -> false"));
}

TEST_CASE("menu items carry a check mark that follows ps_ui_menu_set_checked") {
  startApp();
  const uint64_t menu = ps_ui_menu_create("View");
  REQUIRE(ps_ui_menu_add_item(menu, "Show Line Numbers", "cmd+shift+l", 7));
  REQUIRE(ps_ui_menu_add_item(menu, "Other", "", 8));
  REQUIRE(ps_ui_menu_bar_add(menu));
  CHECK_FALSE(headless::menuItemChecked(7));
  CHECK(ps_ui_menu_set_checked(menu, 7, true));
  CHECK(headless::menuItemChecked(7));
  CHECK_FALSE(headless::menuItemChecked(8));
  const std::vector<std::string> checked{"View>Show Line Numbers (cmd+shift+l) #7 [checked]", "View>Other #8"};
  CHECK(headless::menuBarItems() == checked);
  CHECK(ps_ui_menu_set_checked(menu, 7, false));
  CHECK_FALSE(headless::menuItemChecked(7));
  CHECK_FALSE(ps_ui_menu_set_checked(menu, 99, true));  // no item with that id
  CHECK_FALSE(ps_ui_menu_set_checked(999, 7, true));    // no such menu
}

TEST_CASE("menu items can be disabled with ps_ui_menu_set_enabled") {
  startApp();
  const uint64_t menu = ps_ui_menu_create("File");
  REQUIRE(ps_ui_menu_add_item(menu, "Reload", "", 7));
  REQUIRE(ps_ui_menu_add_item(menu, "Other", "", 8));
  REQUIRE(ps_ui_menu_bar_add(menu));
  CHECK(headless::menuItemEnabled(7));
  CHECK(ps_ui_menu_set_enabled(menu, 7, false));
  CHECK_FALSE(headless::menuItemEnabled(7));
  CHECK(headless::menuItemEnabled(8));
  const std::vector<std::string> disabled{"File>Reload #7 [disabled]", "File>Other #8"};
  CHECK(headless::menuBarItems() == disabled);
  CHECK(ps_ui_menu_set_enabled(menu, 7, true));
  CHECK(headless::menuItemEnabled(7));
  CHECK_FALSE(ps_ui_menu_set_enabled(menu, 99, false)); // no item with that id
  CHECK_FALSE(ps_ui_menu_set_enabled(999, 7, false));   // no such menu
}

TEST_CASE("boolean preferences keep their value and answer the fallback when unset") {
  startApp();
  CHECK(ps_ui_pref_get_bool("lineNumbers", true));
  CHECK_FALSE(ps_ui_pref_get_bool("lineNumbers", false));
  CHECK(ps_ui_pref_set_bool("lineNumbers", true));
  CHECK(ps_ui_pref_get_bool("lineNumbers", false));
  CHECK(headless::boolPref("lineNumbers", false));
  CHECK(ps_ui_pref_set_bool("lineNumbers", false));
  CHECK_FALSE(ps_ui_pref_get_bool("lineNumbers", true));
  CHECK_FALSE(ps_ui_pref_set_bool("", true));
  CHECK_FALSE(ps_ui_pref_set_bool(nullptr, true));
  headless::setBoolPref("preset", true);
  CHECK(ps_ui_pref_get_bool("preset", false));
  CHECK(headless::pushedScenario() == "pref:preset=1");
}


TEST_CASE("a text view wraps long lines until told not to") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  CHECK(headless::lineWrapping(view));
  CHECK(ps_ui_text_view_set_wrapping(view, false));
  CHECK_FALSE(headless::lineWrapping(view));
  CHECK(ps_ui_text_view_set_wrapping(view, true));
  CHECK(headless::lineWrapping(view));
  CHECK_FALSE(ps_ui_text_view_set_wrapping(999, false));
}

TEST_CASE("a submenu hangs off its parent and can be rebuilt") {
  startApp();
  const uint64_t file = ps_ui_menu_create("File");
  const uint64_t recent = ps_ui_menu_create("Open Recent");
  REQUIRE(ps_ui_menu_add_item(file, "Open...", "cmd+o", 2));
  CHECK(ps_ui_menu_add_submenu(file, "Open Recent", recent));
  CHECK_FALSE(ps_ui_menu_add_submenu(file, "Again", recent));      // already attached
  CHECK_FALSE(ps_ui_menu_add_submenu(file, "Itself", file));       // not into itself
  CHECK_FALSE(ps_ui_menu_add_submenu(file, "Bad", 999));
  REQUIRE(ps_ui_menu_add_item(recent, "a.txt", "", 200));
  REQUIRE(ps_ui_menu_bar_add(file));
  const std::vector<std::string> filled{"File>Open... (cmd+o)", "File>Open Recent>", "File>Open Recent>a.txt"};
  CHECK(headless::menuBarOutline() == filled);
  CHECK(ps_ui_menu_set_checked(recent, 200, true));
  CHECK(headless::menuItemChecked(200));
  CHECK(ps_ui_menu_clear(recent));
  const std::vector<std::string> emptied{"File>Open... (cmd+o)", "File>Open Recent>"};
  CHECK(headless::menuBarOutline() == emptied);
  CHECK_FALSE(ps_ui_menu_clear(999));
}

TEST_CASE("recent files keep the latest first, drop repeats and stop at ten") {
  startApp();
  CHECK(ps_ui_recent_add("/a/one.txt"));
  CHECK(ps_ui_recent_add("/a/two.txt"));
  CHECK(ps_ui_recent_add("/a/one.txt"));
  CHECK(std::string(ps_ui_recent_path(0)) == "/a/one.txt");
  CHECK(std::string(ps_ui_recent_path(1)) == "/a/two.txt");
  CHECK(std::string(ps_ui_recent_path(2)).empty());
  CHECK(std::string(ps_ui_recent_path(-1)).empty());
  CHECK_FALSE(ps_ui_recent_add(""));
  CHECK_FALSE(ps_ui_recent_add(nullptr));
  for (int i = 0; i < 12; ++i) {
    CHECK(ps_ui_recent_add(("/b/file" + std::to_string(i) + ".txt").c_str()));
  }
  CHECK(headless::recentFiles().size() == 10);
  CHECK(std::string(ps_ui_recent_path(0)) == "/b/file11.txt");
  CHECK(std::string(ps_ui_recent_path(9)) == "/b/file2.txt");
  CHECK(ps_ui_recent_clear());
  CHECK(headless::recentFiles().empty());
}

TEST_CASE("recent file items are titled with the file name and numbered from the first command id") {
  startApp();
  const uint64_t menu = ps_ui_menu_create("Open Recent");
  REQUIRE(ps_ui_menu_bar_add(menu));
  ps_ui_recent_add("/x/notes.txt");
  ps_ui_recent_add("/y/todo.md");
  ps_ui_recent_add("/z/other.txt");
  CHECK(ps_ui_menu_add_recent_files(menu, 200, 2) == 2);
  const std::vector<std::string> two{"Open Recent>other.txt #200", "Open Recent>todo.md #201"};
  CHECK(headless::menuBarItems() == two);
  CHECK(ps_ui_menu_clear(menu));
  CHECK(ps_ui_menu_add_recent_files(menu, 300, 10) == 3);
  CHECK(ps_ui_menu_add_recent_files(menu, 300, 0) == 0);
  CHECK(ps_ui_menu_add_recent_files(999, 300, 10) == 0);

  // Two files with one name get their folder added.
  ps_ui_recent_clear();
  ps_ui_recent_add("/x/a.txt");
  ps_ui_recent_add("/y/a.txt");
  CHECK(ps_ui_menu_clear(menu));
  CHECK(ps_ui_menu_add_recent_files(menu, 1, 10) == 2);
  const std::vector<std::string> clash{"Open Recent>a.txt \xE2\x80\x94 y #1", "Open Recent>a.txt \xE2\x80\x94 x #2"};
  CHECK(headless::menuBarItems() == clash);
}


TEST_CASE("a window remembers its frame under an autosave name") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 100, 100);
  CHECK(headless::windowState(window).autosaveName.empty());
  CHECK(ps_ui_window_set_autosave_name(window, "Main"));
  CHECK(headless::windowState(window).autosaveName == "Main");
  CHECK_FALSE(ps_ui_window_set_autosave_name(window, ""));
  CHECK_FALSE(ps_ui_window_set_autosave_name(window, nullptr));
  CHECK_FALSE(ps_ui_window_set_autosave_name(999, "Other"));
}

TEST_CASE("a window shows a markdown preview of its text view") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 100, 100);
  CHECK_FALSE(ps_ui_window_has_preview(window));
  CHECK_FALSE(ps_ui_window_set_preview(window, true)); // no text view yet
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  CHECK(ps_ui_text_view_set_text(view, "# Title\n\nbody"));
  CHECK_FALSE(ps_ui_window_refresh_preview(window)); // the preview is off
  CHECK(headless::previewPage(window).empty());

  CHECK(ps_ui_window_set_preview(window, true));
  CHECK(ps_ui_window_has_preview(window));
  CHECK(headless::windowState(window).preview);
  CHECK(headless::previewPage(window).find("<h1 data-line=\"0\">Title</h1>") != std::string::npos);
  CHECK(headless::previewPage(window).find("<!DOCTYPE html>") == 0);

  // The page follows the text when it is refreshed, not before.
  CHECK(ps_ui_text_view_set_text(view, "## Next"));
  CHECK(headless::previewPage(window).find("<h2") == std::string::npos);
  CHECK(ps_ui_window_refresh_preview(window));
  CHECK(headless::previewPage(window).find("<h2 data-line=\"0\">Next</h2>") != std::string::npos);
  CHECK(headless::windowState(window).previewRenders == 2);

  // Turning it on again changes nothing; turning it off drops the page.
  CHECK(ps_ui_window_set_preview(window, true));
  CHECK(headless::windowState(window).previewRenders == 2);
  CHECK(ps_ui_window_set_preview(window, false));
  CHECK_FALSE(ps_ui_window_has_preview(window));
  CHECK(headless::previewPage(window).empty());
  CHECK_FALSE(ps_ui_window_refresh_preview(window));
  CHECK(ps_ui_window_set_preview(window, false)); // already off

  CHECK_FALSE(ps_ui_window_has_preview(999));
  CHECK_FALSE(ps_ui_window_set_preview(999, true));
  CHECK_FALSE(ps_ui_window_refresh_preview(999));
}

TEST_CASE("a menu item's check mark can follow the active window's preview") {
  startApp();
  const uint64_t menu = ps_ui_menu_create("View");
  REQUIRE(ps_ui_menu_add_item(menu, "Preview", "", 10));
  REQUIRE(ps_ui_menu_bar_add(menu));
  CHECK_FALSE(ps_ui_menu_follow_preview(menu, 11));
  CHECK_FALSE(ps_ui_menu_follow_preview(999, 10));
  CHECK(ps_ui_menu_follow_preview(menu, 10));
  const auto windowWithText = [] {
    const uint64_t window = ps_ui_window_create("W", 100, 100);
    REQUIRE(ps_ui_window_set_content(window, ps_ui_text_view_create()));
    return window;
  };
  const uint64_t first = windowWithText();
  const uint64_t second = windowWithText();
  CHECK(ps_ui_window_select(first));
  CHECK_FALSE(headless::menuItemChecked(10));
  CHECK(ps_ui_window_set_preview(first, true));
  CHECK(headless::menuItemChecked(10));
  CHECK(ps_ui_window_select(second));
  CHECK_FALSE(headless::menuItemChecked(10));
  CHECK(ps_ui_window_select(first));
  CHECK(headless::menuItemChecked(10));
  const auto items = headless::menuBarItems();
  CHECK(items == std::vector<std::string>{"View>Preview #10 [checked]"});
  CHECK(ps_ui_window_set_preview(first, false));
  CHECK_FALSE(headless::menuItemChecked(10));
}

TEST_CASE("controls need a started app and bad handles fail") {
  headless::reset();
  CHECK(ps_ui_label_create("x") == 0);
  CHECK(ps_ui_checkbox_create("x", true) == 0);
  CHECK(ps_ui_popup_create() == 0);
  CHECK(ps_ui_form_create() == 0);
  CHECK(ps_ui_tabs_create() == 0);
  CHECK_FALSE(ps_ui_preview_set_scroll_mode(PS_UI_SCROLL_OFF));
  REQUIRE(ps_ui_init("Test"));
  CHECK_FALSE(ps_ui_label_set_text(999, "x"));
  CHECK_FALSE(ps_ui_checkbox_checked(999));
  CHECK(ps_ui_popup_selected(999) == -1);
  CHECK_FALSE(ps_ui_form_add_heading(999, "x"));
  CHECK_FALSE(ps_ui_tabs_select(999, 0));
}

TEST_CASE("labels, check boxes and pop-ups hold their state") {
  startApp();
  const uint64_t label = ps_ui_label_create("Font size");
  const uint64_t box = ps_ui_checkbox_create("Wrap long lines", true);
  const uint64_t popup = ps_ui_popup_create();
  REQUIRE(label != 0);
  REQUIRE(box != 0);
  REQUIRE(popup != 0);
  CHECK(ps_ui_label_set_text(label, "Size"));
  CHECK(headless::controlOutline(label) == std::vector<std::string>{"label \"Size\""});
  CHECK(ps_ui_checkbox_checked(box));
  CHECK(ps_ui_checkbox_set_checked(box, false));
  CHECK_FALSE(ps_ui_checkbox_checked(box));
  CHECK_FALSE(headless::checkBoxChecked(box));

  // A pop-up has no chosen item until it has an item; the first one added is chosen.
  CHECK(ps_ui_popup_selected(popup) == -1);
  CHECK(ps_ui_popup_add_item(popup, "12"));
  CHECK(ps_ui_popup_add_item(popup, "14"));
  CHECK(ps_ui_popup_selected(popup) == 0);
  CHECK(ps_ui_popup_select(popup, 1));
  CHECK(ps_ui_popup_selected(popup) == 1);
  CHECK_FALSE(ps_ui_popup_select(popup, 2));
  CHECK_FALSE(ps_ui_popup_select(popup, -1));
  CHECK(ps_ui_popup_selected(popup) == 1);
  CHECK(headless::controlOutline(popup) == std::vector<std::string>{"popup [12|14] selected=1"});

  // The wrong kind of handle and a missing text fail.
  CHECK_FALSE(ps_ui_checkbox_set_checked(label, true));
  CHECK_FALSE(ps_ui_label_set_text(box, "x"));
  CHECK_FALSE(ps_ui_popup_add_item(box, "x"));
  CHECK_FALSE(ps_ui_popup_add_item(popup, nullptr));
  CHECK(ps_ui_popup_selected(box) == -1);
}

TEST_CASE("forms and tabs hold controls and a window shows them") {
  startApp();
  const uint64_t form = ps_ui_form_create();
  const uint64_t size = ps_ui_popup_create();
  ps_ui_popup_add_item(size, "12");
  ps_ui_popup_add_item(size, "14");
  const uint64_t wrap = ps_ui_checkbox_create("Wrap", true);
  const uint64_t hint = ps_ui_label_create("Applies to every tab");
  CHECK(ps_ui_form_add_heading(form, "Editor"));
  CHECK(ps_ui_form_add_row(form, "Font size", size));
  CHECK(ps_ui_form_add_control(form, wrap));
  CHECK(ps_ui_form_add_control(form, hint));
  const std::vector<std::string> formLines{"form",
                                           "  heading \"Editor\"",
                                           "  row \"Font size\": popup [12|14] selected=0",
                                           "  control: checkbox \"Wrap\" [checked]",
                                           "  control: label \"Applies to every tab\""};
  CHECK(headless::controlOutline(form) == formLines);

  // A control has one holder, a form cannot hold itself, and only a form takes rows.
  const uint64_t other = ps_ui_form_create();
  CHECK_FALSE(ps_ui_form_add_control(other, wrap));
  CHECK_FALSE(ps_ui_form_add_row(other, "Again", size));
  CHECK_FALSE(ps_ui_form_add_control(form, form));
  CHECK_FALSE(ps_ui_form_add_control(size, ps_ui_label_create("x")));
  CHECK_FALSE(ps_ui_form_add_row(form, nullptr, ps_ui_label_create("y")));
  CHECK(headless::controlOutline(form) == formLines);

  const uint64_t tabs = ps_ui_tabs_create();
  CHECK(ps_ui_tabs_add(tabs, "Editor", form));
  CHECK(ps_ui_tabs_add(tabs, "Markdown", other));
  CHECK_FALSE(ps_ui_tabs_add(tabs, "Again", form));
  CHECK_FALSE(ps_ui_tabs_add(tabs, "Itself", tabs));
  CHECK_FALSE(ps_ui_tabs_add(form, "Not tabs", ps_ui_form_create()));
  std::vector<std::string> outline = headless::controlOutline(tabs);
  CHECK(outline.front() == "tabs selected=0");
  CHECK(outline[1] == "  page \"Editor\":");
  CHECK(outline[2] == "    form");
  CHECK(outline[outline.size() - 2] == "  page \"Markdown\":");
  CHECK(outline.back() == "    form");
  CHECK(ps_ui_tabs_select(tabs, 1));
  CHECK_FALSE(ps_ui_tabs_select(tabs, 2));
  CHECK_FALSE(ps_ui_tabs_select(tabs, -1));
  CHECK(headless::controlOutline(tabs).front() == "tabs selected=1");

  // A window takes the tabs as its content, once, and not a control that something holds.
  const uint64_t window = ps_ui_window_create("Settings", 400, 300);
  const uint64_t second = ps_ui_window_create("Other", 400, 300);
  CHECK_FALSE(ps_ui_window_set_content(window, form)); // the tabs hold it
  CHECK(ps_ui_window_set_content(window, tabs));
  CHECK(ps_ui_window_content(window) == tabs);
  CHECK(headless::windowState(window).content == tabs);
  CHECK_FALSE(ps_ui_window_set_content(second, tabs));
  CHECK(ps_ui_window_set_content(window, tabs)); // the same content again
  CHECK_FALSE(ps_ui_form_add_control(ps_ui_form_create(), tabs));
}

TEST_CASE("the user changes controls and the program is told which") {
  startApp();
  const uint64_t window = ps_ui_window_create("Settings", 400, 300);
  const uint64_t form = ps_ui_form_create();
  const uint64_t box = ps_ui_checkbox_create("Wrap", false);
  const uint64_t popup = ps_ui_popup_create();
  ps_ui_popup_add_item(popup, "12");
  ps_ui_popup_add_item(popup, "14");
  ps_ui_popup_add_item(popup, "16");
  REQUIRE(ps_ui_form_add_control(form, box));
  REQUIRE(ps_ui_form_add_row(form, "Size", popup));
  REQUIRE(ps_ui_window_set_content(window, form));
  headless::pushToggleCheckBox(box);
  headless::pushSelectPopupItem(popup, 2);
  headless::pushSelectPopupItem(popup, 9); // no such item: skipped
  headless::pushToggleCheckBox(popup);     // not a check box: skipped
  headless::pushToggleCheckBox(box);
  const std::string b = std::to_string(box);
  const std::string p = std::to_string(popup);
  CHECK(headless::pushedScenario() == "check:" + b + ";popup:" + p + ":2;popup:" + p + ":9;check:" + p + ";check:" + b);

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_widget() == box);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_checkbox_checked(box));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_widget() == popup);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_popup_selected(popup) == 2);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_widget() == box);
  CHECK_FALSE(ps_ui_checkbox_checked(box));
  CHECK(ps_ui_popup_selected(popup) == 2);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(logContains("ps_ui_wait_event() -> control_changed"));

  // The program's own changes make no event.
  CHECK(ps_ui_checkbox_set_checked(box, true));
  CHECK(ps_ui_popup_select(popup, 0));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("a settings window is never a tab") {
  startApp();
  const uint64_t host = ps_ui_window_create("Document", 100, 100);
  const uint64_t settings = ps_ui_window_create("Settings", 100, 100);
  CHECK(headless::windowState(settings).style == PS_UI_WINDOW_DOCUMENT);
  CHECK(ps_ui_window_set_style(settings, PS_UI_WINDOW_SETTINGS));
  CHECK(headless::windowState(settings).style == PS_UI_WINDOW_SETTINGS);
  CHECK_FALSE(ps_ui_window_add_tab(host, settings));
  CHECK_FALSE(ps_ui_window_add_tab(settings, host));
  CHECK(ps_ui_window_tab_count(settings) == 1);
  CHECK_FALSE(ps_ui_window_set_style(settings, 5));
  CHECK_FALSE(ps_ui_window_set_style(999, PS_UI_WINDOW_SETTINGS));

  // A window already in a tab group stays a document.
  const uint64_t tab = ps_ui_window_create("Tab", 100, 100);
  CHECK(ps_ui_window_add_tab(host, tab));
  CHECK_FALSE(ps_ui_window_set_style(tab, PS_UI_WINDOW_SETTINGS));
  CHECK(ps_ui_window_set_style(settings, PS_UI_WINDOW_DOCUMENT));
  CHECK(ps_ui_window_add_tab(host, settings));
}

TEST_CASE("a text view has a font size and the preview's scroll lock can be switched") {
  startApp();
  const uint64_t view = ps_ui_text_view_create();
  CHECK(headless::fontSize(view) == 0);
  CHECK(ps_ui_text_view_set_font_size(view, 13));
  CHECK(headless::fontSize(view) == 13);
  CHECK(ps_ui_text_view_set_font_size(view, 6));
  CHECK(ps_ui_text_view_set_font_size(view, 96));
  CHECK_FALSE(ps_ui_text_view_set_font_size(view, 5));
  CHECK_FALSE(ps_ui_text_view_set_font_size(view, 97));
  CHECK_FALSE(ps_ui_text_view_set_font_size(999, 12));
  CHECK(headless::fontSize(view) == 96);

  CHECK(headless::previewScrollMode() == PS_UI_SCROLL_BLOCKS);
  for (const int32_t mode : {PS_UI_SCROLL_OFF, PS_UI_SCROLL_LINEAR, PS_UI_SCROLL_CURSOR, PS_UI_SCROLL_BLOCKS}) {
    CHECK(ps_ui_preview_set_scroll_mode(mode));
    CHECK(headless::previewScrollMode() == mode);
  }
  CHECK_FALSE(ps_ui_preview_set_scroll_mode(-1));
  CHECK_FALSE(ps_ui_preview_set_scroll_mode(4));
  CHECK(headless::previewScrollMode() == PS_UI_SCROLL_BLOCKS);
}

TEST_CASE("integer preferences keep their value and answer the fallback when unset") {
  startApp();
  CHECK(ps_ui_pref_get_int("session.active", 7) == 7);
  CHECK(ps_ui_pref_set_int("session.active", 3));
  CHECK(ps_ui_pref_get_int("session.active", 7) == 3);
  CHECK(headless::intPref("session.active", 0) == 3);
  CHECK(ps_ui_pref_set_int("session.active", -2));
  CHECK(ps_ui_pref_get_int("session.active", 7) == -2);
  CHECK_FALSE(ps_ui_pref_set_int("", 1));
  CHECK(ps_ui_pref_get_int(nullptr, 5) == 5);
  headless::setIntPref("preset", 12);
  CHECK(ps_ui_pref_get_int("preset", 0) == 12);
  CHECK(headless::pushedScenario() == "pint:preset=12");
}

TEST_CASE("list preferences keep their items in order") {
  startApp();
  CHECK(ps_ui_pref_list_count("files") == 0);
  CHECK(ps_ui_pref_list_add("files", "/a/one.txt"));
  CHECK(ps_ui_pref_list_add("files", "/a/two.txt"));
  CHECK(ps_ui_pref_list_count("files") == 2);
  CHECK(std::string(ps_ui_pref_list_get("files", 0)) == "/a/one.txt");
  CHECK(std::string(ps_ui_pref_list_get("files", 1)) == "/a/two.txt");
  CHECK(std::string(ps_ui_pref_list_get("files", 2)).empty());
  CHECK(std::string(ps_ui_pref_list_get("files", -1)).empty());
  CHECK(std::string(ps_ui_pref_list_get("other", 0)).empty());
  CHECK(ps_ui_pref_list_clear("files"));
  CHECK(ps_ui_pref_list_count("files") == 0);
  CHECK_FALSE(ps_ui_pref_list_add("", "x"));
  CHECK_FALSE(ps_ui_pref_list_add("files", nullptr));
  CHECK_FALSE(ps_ui_pref_list_clear(nullptr));
  headless::setPrefList("plain", {"x", "y,z"});
  CHECK(headless::prefList("plain") == std::vector<std::string>{"x", "y,z"});
  CHECK(headless::pushedScenario() == "plist:plain=x,y%2Cz");
}

TEST_CASE("buttons click into control events") {
  startApp();
  const uint64_t button = ps_ui_button_create("Make Default");
  REQUIRE(button != 0);
  const uint64_t form = ps_ui_form_create();
  CHECK(ps_ui_form_add_row(form, "Application", button));
  const uint64_t window = ps_ui_window_create("Settings", 100, 100);
  CHECK(ps_ui_window_set_content(window, form));
  CHECK(ps_ui_button_set_title(button, "Done"));
  CHECK_FALSE(ps_ui_button_set_title(999, "x"));
  CHECK_FALSE(ps_ui_button_set_title(button, nullptr));
  CHECK(headless::controlOutline(form) == std::vector<std::string>{"form", "  row \"Application\": button \"Done\""});
  headless::pushClickButton(button);
  headless::pushClickButton(999); // a button that is gone is skipped
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_widget() == button);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(headless::pushedScenario() == "click:" + std::to_string(button) + ";click:999");
}

TEST_CASE("a request to open a file is an event with the path") {
  startApp();
  headless::pushOpenFile("/notes/a b.md");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_OPEN_FILE);
  CHECK(std::string(ps_ui_event_text()) == "/notes/a b.md");
  CHECK(ps_ui_event_window() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(std::string(ps_ui_event_text()).empty());
  CHECK(headless::pushedScenario().rfind("openfile:", 0) == 0);
}

namespace {
struct FileTypeLine {
  std::string name;
  std::string extensions;
};

// The lines of apps/text_editor/file_types.txt (comments and blank lines skipped).
std::vector<FileTypeLine> declaredFileTypes() {
  std::ifstream file(std::string(PRIMESTRUCT_SOURCE_DIR) + "/apps/text_editor/file_types.txt");
  std::vector<FileTypeLine> lines;
  for (std::string line; std::getline(file, line);) {
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const size_t first = line.find('|');
    const size_t second = line.find('|', first + 1);
    lines.push_back({line.substr(0, first), line.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1)});
  }
  return lines;
}
} // namespace

TEST_CASE("the app declares the file types of file_types.txt") {
  startApp();
  const auto declared = declaredFileTypes();
  REQUIRE(declared.size() > 5);
  CHECK(ps_ui_document_type_count() == static_cast<int32_t>(declared.size()));
  bool prime = false;
  for (size_t i = 0; i < declared.size(); ++i) {
    CHECK(std::string(ps_ui_document_type_name(static_cast<int32_t>(i))) == declared[i].name);
    CHECK(std::string(ps_ui_document_type_extensions(static_cast<int32_t>(i))) == declared[i].extensions);
    prime = prime || declared[i].extensions == "prime";
  }
  CHECK(prime);
  CHECK(std::string(ps_ui_document_type_name(-1)).empty());
  CHECK(std::string(ps_ui_document_type_extensions(1000)).empty());
}

TEST_CASE("the default application of file extensions can be read and set") {
  startApp();
  CHECK(std::string(ps_ui_app_path()) == "/Headless/PrimeScroll.app");
  CHECK(std::string(ps_ui_default_app("md")).empty());
  CHECK(ps_ui_set_default_app("md,.Markdown", ""));
  CHECK(std::string(ps_ui_default_app("md")) == "/Headless/PrimeScroll.app");
  CHECK(std::string(ps_ui_default_app(".MARKDOWN")) == "/Headless/PrimeScroll.app");
  CHECK(headless::defaultApp("markdown") == "/Headless/PrimeScroll.app");
  CHECK(ps_ui_set_default_app("md", "/Applications/Other.app"));
  CHECK(std::string(ps_ui_default_app("md")) == "/Applications/Other.app");
  CHECK(std::string(ps_ui_default_app("markdown")) == "/Headless/PrimeScroll.app");
  CHECK_FALSE(ps_ui_set_default_app("", ""));
  CHECK_FALSE(ps_ui_set_default_app(nullptr, ""));
  CHECK_FALSE(ps_ui_set_default_app(",,", ""));
}

TEST_CASE("lists keep rows and a selection of any number of rows") {
  startApp();
  const uint64_t list = ps_ui_list_create();
  REQUIRE(list != 0);
  CHECK(ps_ui_list_add_item(list, "one"));
  CHECK(ps_ui_list_add_item(list, "two"));
  CHECK(ps_ui_list_add_item(list, "three"));
  CHECK(ps_ui_list_item_count(list) == 3);
  CHECK(ps_ui_list_set_item(list, 1, "deux"));
  CHECK_FALSE(ps_ui_list_set_item(list, 3, "x"));
  CHECK_FALSE(ps_ui_list_set_item(list, -1, "x"));
  CHECK_FALSE(ps_ui_list_add_item(list, nullptr));
  CHECK_FALSE(ps_ui_list_add_item(999, "x"));
  CHECK(ps_ui_list_item_count(999) == 0);

  CHECK_FALSE(ps_ui_list_is_selected(list, 0));
  CHECK(ps_ui_list_set_selected(list, 0, true));
  CHECK(ps_ui_list_set_selected(list, 2, true));
  CHECK_FALSE(ps_ui_list_set_selected(list, 3, true));
  CHECK(ps_ui_list_is_selected(list, 0));
  CHECK(ps_ui_list_is_selected(list, 2));
  CHECK_FALSE(ps_ui_list_is_selected(list, 1));
  CHECK(ps_ui_list_set_selected(list, 0, false));
  CHECK(headless::listSelection(list) == std::vector<int32_t>{2});

  const uint64_t form = ps_ui_form_create();
  CHECK(ps_ui_form_add_control(form, list));
  CHECK(headless::controlOutline(form) ==
        std::vector<std::string>{"form", "  control: list [one|deux|three] selected=2"});
}

TEST_CASE("the user's selection of list rows is a control event; the program's own is not") {
  startApp();
  const uint64_t list = ps_ui_list_create();
  ps_ui_list_add_item(list, "a");
  ps_ui_list_add_item(list, "b");
  ps_ui_list_add_item(list, "c");
  const uint64_t form = ps_ui_form_create();
  ps_ui_form_add_control(form, list);
  const uint64_t window = ps_ui_window_create("Settings", 100, 100);
  CHECK(ps_ui_window_set_content(window, form));
  ps_ui_list_set_selected(list, 0, true); // no event
  headless::pushSelectListRows(list, {1, 2, 9}); // the user selects rows 1 and 2 (9 is not a row)
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_widget() == list);
  CHECK(ps_ui_event_window() == window);
  CHECK(headless::listSelection(list) == std::vector<int32_t>{1, 2});
  headless::pushSelectListRows(list, {});
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(headless::listSelection(list).empty());
  CHECK(headless::pushedScenario() == "rows:" + std::to_string(list) + ":1,2,9;rows:" + std::to_string(list) + ":");
}

TEST_CASE("a window's preview has three modes") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 100, 100);
  CHECK(ps_ui_window_preview_mode(window) == PS_UI_PREVIEW_TEXT);
  CHECK_FALSE(ps_ui_window_set_preview_mode(window, PS_UI_PREVIEW_ONLY)); // no text view yet
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  ps_ui_text_view_set_text(view, "# T");
  CHECK_FALSE(ps_ui_window_set_preview_mode(window, 3));
  CHECK_FALSE(ps_ui_window_set_preview_mode(window, -1));

  CHECK(ps_ui_window_set_preview_mode(window, PS_UI_PREVIEW_ONLY));
  CHECK(ps_ui_window_preview_mode(window) == PS_UI_PREVIEW_ONLY);
  CHECK(ps_ui_window_has_preview(window));
  CHECK(headless::previewPage(window).find("<h1") != std::string::npos);
  CHECK(ps_ui_window_set_preview_mode(window, PS_UI_PREVIEW_SPLIT));
  CHECK(headless::windowState(window).previewRenders == 1); // the page was already there
  CHECK(ps_ui_window_set_preview(window, false));
  CHECK(ps_ui_window_preview_mode(window) == PS_UI_PREVIEW_TEXT);
  CHECK(ps_ui_window_set_preview(window, true));
  CHECK(ps_ui_window_preview_mode(window) == PS_UI_PREVIEW_SPLIT);
  CHECK(ps_ui_window_set_preview_mode(window, PS_UI_PREVIEW_TEXT));
  CHECK_FALSE(ps_ui_window_has_preview(window));
  CHECK(headless::previewPage(window).empty());
  CHECK(ps_ui_window_preview_mode(999) == 0);
  CHECK_FALSE(ps_ui_window_set_preview_mode(999, 1));
}

TEST_CASE("a toolbar is a row of commands on a window") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 100, 100);
  const uint64_t bar = ps_ui_toolbar_create();
  REQUIRE(bar != 0);
  CHECK(ps_ui_toolbar_add_segments(bar, "Editor|Split|Preview", 1));
  CHECK(ps_ui_toolbar_add_separator(bar));
  CHECK(ps_ui_toolbar_add_button(bar, "Bold", "bold", 20));
  const uint64_t headings = ps_ui_menu_create("Heading");
  REQUIRE(ps_ui_menu_add_item(headings, "Heading 1", "", 31));
  REQUIRE(ps_ui_menu_add_separator(headings));
  REQUIRE(ps_ui_menu_add_item(headings, "Paragraph", "", 30));
  CHECK(ps_ui_toolbar_add_menu(bar, "Heading", "textformat", headings));
  CHECK_FALSE(ps_ui_toolbar_add_segments(bar, "", 5));
  CHECK_FALSE(ps_ui_toolbar_add_button(999, "x", "", 1));
  CHECK_FALSE(ps_ui_toolbar_add_menu(bar, "x", "", 999));

  CHECK(headless::toolbarOutline(window).empty());
  CHECK(ps_ui_window_set_toolbar(window, bar));
  CHECK(headless::windowState(window).toolbar == bar);
  const std::vector<std::string> outline{"segments Editor|Split|Preview #1", "-", "button Bold [bold] #20",
                                         "menu Heading [textformat]", "  Heading 1 #31", "  -", "  Paragraph #30"};
  CHECK(headless::toolbarOutline(window) == outline);

  CHECK(ps_ui_window_toolbar_select(window, 2));
  CHECK_FALSE(ps_ui_window_toolbar_select(window, 20)); // a button is not a segment
  CHECK_FALSE(ps_ui_window_toolbar_select(window, 4));
  CHECK(headless::toolbarOutline(window).front() == "segments Editor|Split|Preview #1 [selected 1]");

  CHECK_FALSE(ps_ui_window_set_toolbar(window, 999));
  CHECK_FALSE(ps_ui_window_set_toolbar(999, bar));
  CHECK(ps_ui_window_set_toolbar(window, 0));
  CHECK(headless::toolbarOutline(window).empty());

  // A toolbar item is a command: it reaches the program like a menu item.
  headless::pushCommand(20);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 20);
}

TEST_CASE("markdown edits change the text through the selection and report it") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 100, 100);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  ps_ui_text_view_set_text(view, "a word b");
  CHECK_FALSE(ps_ui_text_view_is_modified(view));

  headless::pushSelectText(view, 2, 6);
  headless::pushCommand(7); // the program's next event comes after the selection
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(headless::selection(view) == std::make_pair(2, 6));
  CHECK(ps_ui_text_view_markdown_edit(view, PS_UI_MARKDOWN_BOLD, 0, 0));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "a **word** b");
  CHECK(headless::selection(view) == std::make_pair(4, 8));
  CHECK(ps_ui_text_view_is_modified(view));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_widget() == view);
  CHECK(ps_ui_event_window() == window);

  // Not applicable: a table operation outside a table changes nothing and raises nothing.
  CHECK_FALSE(ps_ui_text_view_markdown_edit(view, PS_UI_MARKDOWN_TABLE_FORMAT, 0, 0));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "a **word** b");
  CHECK_FALSE(ps_ui_text_view_markdown_edit(view, 99, 0, 0));
  CHECK_FALSE(ps_ui_text_view_markdown_edit(999, PS_UI_MARKDOWN_BOLD, 0, 0));

  CHECK(ps_ui_text_view_set_markdown_editing(view, true));
  CHECK_FALSE(ps_ui_text_view_set_markdown_editing(999, true));
  CHECK(headless::pushedScenario() == "select:" + std::to_string(view) + ":2:6;cmd:7");
}

TEST_CASE("replace_range edits the text between two positions as one change and reports it") {
  startApp();
  const uint64_t window = ps_ui_window_create("W", 100, 100);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  ps_ui_text_view_set_text(view, "one\ntwo 0i32 x\nh\xC3\xA9llo\n");
  CHECK_FALSE(ps_ui_text_view_is_modified(view));

  // Line 2, columns 5 to 9 (bytes, the end exclusive) is `0i32`.
  CHECK(ps_ui_text_view_replace_range(view, 2, 5, 2, 9, "0"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "one\ntwo 0 x\nh\xC3\xA9llo\n");
  CHECK(ps_ui_text_view_is_modified(view));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_widget() == view);
  // A range over two lines, the column counted in bytes (the e-acute is two), and an insertion with an empty range.
  CHECK(ps_ui_text_view_replace_range(view, 2, 7, 3, 4, "_"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "one\ntwo 0 _llo\n");
  CHECK(ps_ui_text_view_replace_range(view, 1, 1, 1, 1, ">"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == ">one\ntwo 0 _llo\n");
  // A line past the last is the end of the text, a column past the end of its line the end of the line.
  CHECK(ps_ui_text_view_replace_range(view, 99, 1, 99, 1, "end"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == ">one\ntwo 0 _llo\nend");
  CHECK(ps_ui_text_view_replace_range(view, 1, 50, 1, 99, "!"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == ">one!\ntwo 0 _llo\nend");

  // Refused, with the text unchanged: a bad view, a position below 1, a range that ends before it starts and a column
  // inside a code point.
  ps_ui_text_view_set_text(view, "h\xC3\xA9llo");
  CHECK_FALSE(ps_ui_text_view_replace_range(999, 1, 1, 1, 1, "x"));
  CHECK_FALSE(ps_ui_text_view_replace_range(view, 0, 1, 1, 1, "x"));
  CHECK_FALSE(ps_ui_text_view_replace_range(view, 1, 0, 1, 1, "x"));
  CHECK_FALSE(ps_ui_text_view_replace_range(view, 1, 4, 1, 2, "x"));
  CHECK_FALSE(ps_ui_text_view_replace_range(view, 1, 3, 1, 4, "x"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "h\xC3\xA9llo");
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
}

TEST_CASE("a script run shows its output in the output pane and ends with a command") {
  startApp();
  const uint64_t window = ps_ui_window_create("Run", 400, 300);
  REQUIRE(window != 0);
  CHECK_FALSE(headless::windowState(window).outputVisible);
  const char *source = "[return<i32> effects(io_out, io_err)]\nmain() {\n  print_line(\"hello\"utf8)\n"
                       "  print_line_error(\"oops\"utf8)\n  return(4i32)\n}\n";
  REQUIRE(ps_ui_script_run(window, "hello.prime", source, 77));
  CHECK(ps_ui_script_running(window));
  CHECK_FALSE(ps_ui_script_run(window, "hello.prime", source, 77)); // one run at a time
  CHECK(headless::windowState(window).outputVisible);
  // Nothing else to do: the run's end arrives as the command, with the output in place.
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 77);
  CHECK(ps_ui_event_window() == window);
  CHECK_FALSE(ps_ui_script_running(window));
  CHECK(headless::windowState(window).output == "hello\noops\n[exit code 4]\n");
  // A new run clears the pane.
  REQUIRE(ps_ui_script_run(window, "again.prime", "[return<i32>]\nmain() {\n  return(0i32)\n}\n", 77));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(headless::windowState(window).output == "[exit code 0]\n");
}

TEST_CASE("a script that does not compile shows its diagnostic") {
  startApp();
  const uint64_t window = ps_ui_window_create("Run", 400, 300);
  REQUIRE(ps_ui_script_run(window, "broken.prime", "[return<i32>]\nmain() {\n  return(missing_helper())\n}\n", 5));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  const std::string output = headless::windowState(window).output;
  CHECK(output.find("missing_helper") != std::string::npos);
  CHECK(output.find("[exit code") == std::string::npos);
}

TEST_CASE("a queued stop ends a script that does not end") {
  startApp();
  const uint64_t window = ps_ui_window_create("Run", 400, 300);
  REQUIRE(ps_ui_script_run(window, "forever.prime",
                           "[return<i32>]\nmain() {\n  [mut] n{0i32}\n  while(true) {\n    n = n + 1i32\n  }\n"
                           "  return(n)\n}\n",
                           9));
  CHECK(ps_ui_script_stop(window));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 9);
  CHECK(headless::windowState(window).output == "[stopped]\n");
  CHECK_FALSE(ps_ui_script_stop(window)); // nothing runs any more
}

namespace {
// Runs `body` with PRIMESTRUCT_SCRIPT_RUNNER naming an executable shell script that has `lines` as its body.
template <typename Body>
void withFakeRunner(const std::string &name, const std::string &lines, Body body) {
  const std::string runner = scratchFile(name, "#!/bin/sh\n" + lines);
  std::filesystem::permissions(
      runner, std::filesystem::perms::owner_all, std::filesystem::perm_options::add);
  const char *previous = std::getenv("PRIMESTRUCT_SCRIPT_RUNNER");
  const std::string saved = previous != nullptr ? previous : "";
  REQUIRE(setenv("PRIMESTRUCT_SCRIPT_RUNNER", runner.c_str(), 1) == 0);
  body();
  if (previous != nullptr) {
    setenv("PRIMESTRUCT_SCRIPT_RUNNER", saved.c_str(), 1);
  } else {
    unsetenv("PRIMESTRUCT_SCRIPT_RUNNER");
  }
}
} // namespace

TEST_CASE("the script silence guard counts the time the progress counter stood still") {
  using Guard = primec::ui::ScriptSilenceGuard;
  const Guard::Clock::time_point start{};
  Guard guard{std::chrono::seconds(20)};
  CHECK_FALSE(guard.silent(0, start));
  CHECK_FALSE(guard.silent(0, start + std::chrono::seconds(19)));
  // A run that goes on compiling for far longer than the limit, but keeps advancing, is never silent.
  for (int step = 1; step <= 6; ++step) {
    CHECK_FALSE(
        guard.silent(static_cast<uint64_t>(step), start + std::chrono::seconds(10 * (step + 2))));
  }
  CHECK_FALSE(guard.silent(6, start + std::chrono::seconds(10 * 8 + 19)));
  CHECK(guard.silent(6, start + std::chrono::seconds(10 * 8 + 20)));
  CHECK(guard.silent(6, start + std::chrono::seconds(10 * 8 + 90)));
  CHECK_FALSE(guard.silent(
      7, start + std::chrono::seconds(10 * 8 + 91))); // a sign of life starts the count again
}

TEST_CASE("a script run that is started and then shows nothing is stopped by the silence guard") {
  startApp();
  const uint64_t window = ps_ui_window_create("Run", 400, 300);
  headless::setScriptSilenceLimit(std::chrono::milliseconds(300));
  // The runner says its script runs (the end of the compile) and then does nothing at all.
  withFakeRunner(
      "silent_runner.sh", "echo 'script: running' >&3\nwhile :; do sleep 1; done\n", [&] {
        REQUIRE(ps_ui_script_run(window, "silent.prime", "", 9));
        CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
      });
  headless::setScriptSilenceLimit(std::chrono::seconds(20));
  CHECK(ps_ui_event_command() == 9);
  CHECK(headless::windowState(window).output == "[stopped]\n");
}

TEST_CASE("the beats of a runner are progress of its script run") {
  std::promise<int> finished;
  withFakeRunner("beating_runner.sh",
                 "cat >/dev/null\necho 'compile: one' >&3\necho 'compile: two' >&3\n",
                 [&] {
                   PsScriptRun *run = ps_script_start(
                       "beats.prime",
                       "",
                       "",
                       nullptr,
                       [](int status, int, void *user) {
                         static_cast<std::promise<int> *>(user)->set_value(status);
                       },
                       &finished);
                   REQUIRE(run != nullptr);
                   CHECK(finished.get_future().get() == 0);
                   CHECK(ps_script_progress(run) >= 2);
                   ps_script_release(run);
                 });
}

TEST_CASE("the output pane is shown and hidden by the program and a closed window ends its run") {
  startApp();
  const uint64_t window = ps_ui_window_create("Run", 400, 300);
  CHECK(ps_ui_window_set_output_visible(window, true));
  CHECK(ps_ui_window_output_visible(window));
  CHECK(ps_ui_window_set_output_visible(window, false));
  CHECK_FALSE(ps_ui_window_output_visible(window));
  CHECK_FALSE(ps_ui_window_set_output_visible(999, true));
  REQUIRE(ps_ui_script_run(window, "forever.prime",
                           "[return<i32>]\nmain() {\n  while(true) {\n  }\n  return(0i32)\n}\n", 9));
  CHECK(ps_ui_window_close(window)); // ends the process and joins the worker
  CHECK_FALSE(ps_ui_script_running(window));
}

TEST_CASE("a script run has the native UI bound, as a program of its own") {
  // The script declares the host function itself: importing the whole native module would make the run cost
  // seconds of compile time, which a loaded machine stretches past the backend's guard.
  startApp();
  const uint64_t window = ps_ui_window_create("Run", 400, 300);
  REQUIRE(ps_ui_script_run(
      window,
      "ui.prime",
      "[host return<i32>]\nps_ui_abi_version() {\n}\n\n[return<i32> effects(io_out)]\nmain() {\n"
      "  print_line(ps_ui_abi_version())\n  return(0i32)\n}\n",
      5));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(headless::windowState(window).output == std::to_string(PS_UI_ABI_VERSION) + "\n[exit code 0]\n");
}

TEST_CASE("a runner that ends without reading its input does not end the program") {
  // `true` exits without reading: the text is larger than a pipe holds, so the write cannot finish before the reader
  // is gone and always fails. That failure used to be a SIGPIPE that ended the program (seen as a stop sent before
  // the runner read its input).
  const char *runner = std::filesystem::exists("/usr/bin/true") ? "/usr/bin/true" : "/bin/true";
  const char *previous = std::getenv("PRIMESTRUCT_SCRIPT_RUNNER");
  const std::string saved = previous != nullptr ? previous : "";
  REQUIRE(setenv("PRIMESTRUCT_SCRIPT_RUNNER", runner, 1) == 0);
  const std::string text(4u * 1024u * 1024u, ' ');
  std::promise<int> finished;
  PsScriptRun *run = ps_script_start(
      "ignored.prime",
      text.c_str(),
      "",
      nullptr,
      [](int status, int, void *user) {
        static_cast<std::promise<int> *>(user)->set_value(status);
      },
      &finished);
  if (previous != nullptr) {
    setenv("PRIMESTRUCT_SCRIPT_RUNNER", saved.c_str(), 1);
  } else {
    unsetenv("PRIMESTRUCT_SCRIPT_RUNNER");
  }
  REQUIRE(run != nullptr);
  CHECK(finished.get_future().get() == 0); // `true` exits with 0 and nothing stopped it
  ps_script_release(run);
}

TEST_CASE("a stopped runner that exits with a code is reported as stopped") {
  // The runner traps SIGTERM and exits with code 3 (not by the signal), and says "ready" once the trap is set, so the
  // stop is sent only to a runner that will answer it with that exit.
  const std::string runner = scratchFile("stop_exit_runner.sh",
                                         "#!/bin/sh\ntrap 'exit 3' TERM\necho ready\nwhile :; do :; done\n");
  std::filesystem::permissions(runner,
                               std::filesystem::perms::owner_all,
                               std::filesystem::perm_options::add);
  struct Watch {
    std::promise<void> ready;
    std::promise<int> finished;
    std::string output;
    bool readySent = false;
    int code = -1;
  } watch;
  const char *previous = std::getenv("PRIMESTRUCT_SCRIPT_RUNNER");
  const std::string saved = previous != nullptr ? previous : "";
  REQUIRE(setenv("PRIMESTRUCT_SCRIPT_RUNNER", runner.c_str(), 1) == 0);
  PsScriptRun *run = ps_script_start(
      "ignored.prime",
      "",
      "",
      [](int, const char *chunk, size_t size, void *user) {
        auto *w = static_cast<Watch *>(user);
        w->output.append(chunk, size);
        if (!w->readySent && w->output.find("ready\n") != std::string::npos) {
          w->readySent = true;
          w->ready.set_value();
        }
      },
      [](int status, int code, void *user) {
        auto *w = static_cast<Watch *>(user);
        w->code = code;
        w->finished.set_value(status);
      },
      &watch);
  if (previous != nullptr) {
    setenv("PRIMESTRUCT_SCRIPT_RUNNER", saved.c_str(), 1);
  } else {
    unsetenv("PRIMESTRUCT_SCRIPT_RUNNER");
  }
  REQUIRE(run != nullptr);
  watch.ready.get_future().get();
  ps_script_stop(run);
  CHECK(watch.finished.get_future().get() == 2);
  CHECK(watch.code == 0);
  CHECK(watch.output.find("[stopped]\n") != std::string::npos);
  CHECK(watch.output.find("exited with code") == std::string::npos);
  ps_script_release(run);
}

TEST_CASE("a late script answer neither creates nor lowers a window's pending count below zero") {
  std::unordered_map<uint64_t, int> pending;
  pending[7] = 2;
  primec::ui::finishPendingScript(pending, 7);
  CHECK(pending[7] == 1);
  primec::ui::finishPendingScript(pending, 7);
  CHECK(pending[7] == 0);
  primec::ui::finishPendingScript(pending, 7);
  CHECK(pending[7] == 0);

  // The window's preview was dropped (its entry erased) before the answer came: nothing is created, so the next
  // preview of that window counts its first script as 1, not 0.
  pending.erase(7);
  primec::ui::finishPendingScript(pending, 7);
  CHECK(pending.count(7) == 0);
  pending[7] += 1;
  CHECK(pending[7] == 1);
}

TEST_CASE("headless backend answers the folder panel from scripted answers") {
  startApp();
  CHECK(ps_ui_supports(PS_UI_FEATURE_FOLDER_WATCH));
  headless::pushOpenFolderPanelAnswer("/work/project");
  CHECK(std::string(ps_ui_open_folder_panel("Open Folder")) == "/work/project");
  CHECK(ps_ui_panel_chosen());
  CHECK(headless::callLog().back() == "ps_ui_panel_chosen() -> true");
  // No answer left: the user cancelled.
  CHECK(std::string(ps_ui_open_folder_panel("Open Folder")).empty());
  CHECK_FALSE(ps_ui_panel_chosen());
  // The file panel's answers are a separate queue.
  headless::pushOpenPanelAnswer("/work/file.txt");
  CHECK(std::string(ps_ui_open_folder_panel("Open Folder")).empty());
  CHECK(std::string(ps_ui_open_panel("Open")) == "/work/file.txt");
  CHECK(headless::pushedScenario() == "openfolder:/work/project;open:/work/file.txt");
}

TEST_CASE("headless backend delivers scripted folder changes as events with the path") {
  startApp();
  const uint64_t watch = ps_ui_folder_watch("/work/project");
  REQUIRE(watch != 0);
  CHECK(headless::callLog().back() ==
        "ps_ui_folder_watch(\"/work/project\") -> " + std::to_string(watch));
  CHECK(headless::watchedFolders() ==
        std::vector<std::pair<uint64_t, std::string>>{{watch, "/work/project"}});
  headless::pushFolderChange(watch, PS_UI_FOLDER_CREATED, "/work/project/new.prime");
  headless::pushFolderChange(watch, PS_UI_FOLDER_CHANGED, "/work/project/main.prime");
  headless::pushFolderChange(watch, PS_UI_FOLDER_DELETED, "/work/project/old;name.prime");

  struct Expected {
    int32_t change;
    const char *path;
  };
  for (const Expected &expected :
       {Expected{PS_UI_FOLDER_CREATED, "/work/project/new.prime"},
        Expected{PS_UI_FOLDER_CHANGED, "/work/project/main.prime"},
        Expected{PS_UI_FOLDER_DELETED, "/work/project/old;name.prime"}}) {
    CHECK(ps_ui_wait_event() == PS_UI_EVENT_FOLDER_CHANGED);
    CHECK(ps_ui_event_widget() == watch);
    CHECK(ps_ui_event_window() == 0);
    CHECK(ps_ui_event_folder_change() == expected.change);
    CHECK(std::string(ps_ui_event_text()) == expected.path);
  }
  CHECK(headless::callLog().back() == "ps_ui_event_text() -> \"/work/project/old;name.prime\"");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(ps_ui_event_folder_change() == 0); // the field reads 0 for the other kinds
  CHECK(headless::pushedScenario() ==
        "fchange:" + std::to_string(watch) + ":1:/work/project/new.prime;fchange:" +
            std::to_string(watch) + ":2:/work/project/main.prime;fchange:" + std::to_string(watch) +
            ":3:/work/project/old%3Bname.prime");
}

TEST_CASE("headless backend drops folder changes of a watch that is not live when they replay") {
  startApp();
  CHECK(ps_ui_folder_watch("") == 0);
  const uint64_t first = ps_ui_folder_watch("/a");
  const uint64_t second = ps_ui_folder_watch("/b");
  REQUIRE((first != 0 && second != 0 && first != second));
  headless::pushFolderChange(first, PS_UI_FOLDER_CHANGED, "/a/x");
  headless::pushFolderChange(second, PS_UI_FOLDER_CHANGED, "/b/y");
  headless::pushFolderChange(99, PS_UI_FOLDER_CHANGED, "/nowhere"); // never a watch
  CHECK(ps_ui_folder_unwatch(first));
  CHECK_FALSE(ps_ui_folder_unwatch(first));
  CHECK_FALSE(ps_ui_folder_unwatch(0));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_FOLDER_CHANGED);
  CHECK(ps_ui_event_widget() == second);
  CHECK(std::string(ps_ui_event_text()) == "/b/y");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("headless backend refuses folder calls before init") {
  headless::reset();
  CHECK(ps_ui_folder_watch("/a") == 0);
  CHECK_FALSE(ps_ui_folder_unwatch(1));
  CHECK(std::string(ps_ui_open_folder_panel("Open")).empty());
  CHECK(ps_ui_event_folder_change() == 0);
}

namespace {
// A scratch folder of the folder tree cases:
//   <root>/docs/guide.md, <root>/src/main.prime, <root>/src/util/helper.prime, <root>/Zed.txt, <root>/alpha.txt,
//   <root>/.DS_Store
std::string makeTreeFixture(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_tree_" + name);
  fs::remove_all(root);
  fs::create_directories(root / "docs");
  fs::create_directories(root / "src" / "util");
  std::ofstream(root / "docs" / "guide.md") << "# guide\n";
  std::ofstream(root / "src" / "main.prime") << "main\n";
  std::ofstream(root / "src" / "util" / "helper.prime") << "helper\n";
  std::ofstream(root / "Zed.txt") << "zed\n";
  std::ofstream(root / "alpha.txt") << "alpha\n";
  std::ofstream(root / ".DS_Store") << "finder\n";
  return root.string();
}

std::vector<std::string> rowsOf(uint64_t tree) {
  return headless::treeRows(tree);
}
} // namespace

TEST_CASE("headless folder tree lists a folder when it is opened, folders first and then by name") {
  startApp();
  CHECK(ps_ui_supports(PS_UI_FEATURE_FOLDER_TREE));
  const std::string root = makeTreeFixture("lists");
  const std::string name = std::filesystem::path(root).filename().string();
  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(tree != 0);
  CHECK(rowsOf(tree).empty());
  CHECK_FALSE(ps_ui_tree_set_root(tree, (root + "/alpha.txt").c_str())); // a file
  CHECK_FALSE(ps_ui_tree_set_root(tree, (root + "/nothing").c_str()));
  CHECK_FALSE(ps_ui_tree_set_root(tree, nullptr));
  CHECK(ps_ui_tree_set_root(tree, (root + "/").c_str())); // trailing slashes are dropped
  // The root is open; its folders are listed when they are opened, never before. The Finder's .DS_Store is not shown,
  // and the order ignores case (alpha before Zed).
  CHECK(rowsOf(tree) ==
        std::vector<std::string>{name + "/", "  docs/", "  src/", "  alpha.txt", "  Zed.txt"});
  CHECK(ps_ui_tree_set_expanded(tree, (root + "/src").c_str(), true));
  CHECK(rowsOf(tree) == std::vector<std::string>{name + "/",
                                                 "  docs/",
                                                 "  src/",
                                                 "    util/",
                                                 "    main.prime",
                                                 "  alpha.txt",
                                                 "  Zed.txt"});
  CHECK(ps_ui_tree_set_expanded(tree, (root + "/src/util").c_str(), true));
  CHECK(rowsOf(tree).size() == 8);
  CHECK(rowsOf(tree)[4] == "      helper.prime");
  // Closing a folder hides what is under it and keeps what was open below it open.
  CHECK(ps_ui_tree_set_expanded(tree, (root + "/src").c_str(), false));
  CHECK(rowsOf(tree).size() == 5);
  CHECK(ps_ui_tree_set_expanded(tree, (root + "/src").c_str(), true));
  CHECK(rowsOf(tree).size() == 8);
  CHECK_FALSE(ps_ui_tree_set_expanded(tree, (root + "/alpha.txt").c_str(), true)); // a file
  CHECK_FALSE(ps_ui_tree_set_expanded(tree, (root + "/missing").c_str(), true));
  CHECK_FALSE(ps_ui_tree_set_expanded(tree + 100, (root + "/src").c_str(), true));
  // No root empties the tree.
  CHECK(ps_ui_tree_set_root(tree, ""));
  CHECK(rowsOf(tree).empty());
  CHECK(headless::callLog().back() ==
        "ps_ui_tree_set_root(" + std::to_string(tree) + ", \"\") -> true");
}

TEST_CASE("headless folder tree is listed again only where it was opened, keeping what is open") {
  startApp();
  namespace fs = std::filesystem;
  const std::string root = makeTreeFixture("changes");
  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(ps_ui_tree_set_root(tree, root.c_str()));
  REQUIRE(ps_ui_tree_set_expanded(tree, (root + "/src").c_str(), true));
  REQUIRE(ps_ui_tree_set_expanded(tree, (root + "/src/util").c_str(), true));
  const size_t before = rowsOf(tree).size();
  // A file appears in src, and a folder was never opened: only src is listed again, util stays open.
  std::ofstream(root + "/src/extra.prime") << "extra\n";
  CHECK(ps_ui_tree_item_changed(tree, (root + "/src/extra.prime").c_str()));
  CHECK(rowsOf(tree).size() == before + 1);
  CHECK(rowsOf(tree)[4] == "      helper.prime");
  std::ofstream(root + "/docs/new.md") << "new\n";
  CHECK_FALSE(
      ps_ui_tree_item_changed(tree, (root + "/docs/new.md").c_str())); // docs was never opened
  CHECK(ps_ui_tree_set_expanded(tree, (root + "/docs").c_str(), true));
  CHECK(rowsOf(tree)[2] == "    guide.md");
  CHECK(rowsOf(tree)[3] == "    new.md");
  // A deletion, and a folder that goes with all it holds.
  fs::remove(root + "/src/main.prime");
  CHECK(ps_ui_tree_item_changed(tree, (root + "/src/main.prime").c_str()));
  fs::remove_all(root + "/src/util");
  CHECK(ps_ui_tree_item_changed(tree, (root + "/src/util").c_str()));
  for (const std::string &row : rowsOf(tree)) {
    CHECK(row.find("util") == std::string::npos);
    CHECK(row.find("main.prime") == std::string::npos);
    CHECK(row.find("helper") == std::string::npos);
  }
  // Outside the tree, and the root itself: nothing to list.
  CHECK_FALSE(ps_ui_tree_item_changed(tree, "/elsewhere/file.txt"));
  CHECK_FALSE(ps_ui_tree_item_changed(tree, root.c_str()));
  CHECK_FALSE(ps_ui_tree_item_changed(tree + 100, (root + "/src/x").c_str()));
}

TEST_CASE("headless folder tree delivers the user's choices and the disk's changes in the order "
          "scripted") {
  startApp();
  const std::string root = makeTreeFixture("script");
  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(ps_ui_tree_set_root(tree, root.c_str()));
  // A file in a folder that is closed is not on screen, so the user cannot choose it; once the folder is opened it is.
  headless::pushTreeFile(tree, root + "/src/main.prime");
  headless::pushTreeExpand(tree, root + "/src", true);
  headless::pushTreeFile(tree, root + "/src/main.prime");
  headless::pushTreeFile(tree, root + "/src"); // a folder is not a file
  headless::pushDiskWrite(root + "/src/made.prime", "made\n");
  headless::pushDiskMakeFolder(root + "/src/fresh");
  headless::pushDiskRemove(root + "/Zed.txt");
  headless::pushTreeExpand(tree, root + "/src", false);
  headless::pushTreeFile(tree, root + "/alpha.txt");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TREE_FILE);
  CHECK(ps_ui_event_widget() == tree);
  CHECK(std::string(ps_ui_event_text()) == root + "/src/main.prime");
  // The disk changes are applied as the actions are replayed, before the event that follows them.
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TREE_FILE);
  CHECK(std::string(ps_ui_event_text()) == root + "/alpha.txt");
  CHECK(std::filesystem::exists(root + "/src/made.prime"));
  CHECK(std::filesystem::is_directory(root + "/src/fresh"));
  CHECK_FALSE(std::filesystem::exists(root + "/Zed.txt"));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  const std::string scenario = headless::pushedScenario();
  CHECK(scenario.find("treefile:" + std::to_string(tree) + ":" + root +
                      "/src/main.prime;treeopen:") == 0);
  CHECK(scenario.find("diskwrite:" + root + "/src/made.prime:made%0A;diskfolder:" + root +
                      "/src/fresh;diskremove:") != std::string::npos);
  CHECK(scenario.find(";treeclose:" + std::to_string(tree) + ":" + root + "/src;") !=
        std::string::npos);
}

TEST_CASE("headless folder tree drops a choice for a tree that is gone") {
  startApp();
  headless::pushTreeFile(77, "/nowhere/file.txt");
  headless::pushTreeExpand(77, "/nowhere", true);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
}

TEST_CASE("headless sidebar shows one tree in any number of windows") {
  startApp();
  const std::string root = makeTreeFixture("sidebar");
  const uint64_t tree = ps_ui_tree_create();
  const uint64_t other = ps_ui_tree_create();
  const uint64_t first = ps_ui_window_create("One", 400, 300);
  const uint64_t second = ps_ui_window_create("Two", 400, 300);
  CHECK(headless::windowState(first).sidebar == 0);
  CHECK(ps_ui_window_set_sidebar(first, tree));
  CHECK(ps_ui_window_set_sidebar(second, tree));
  CHECK(headless::windowState(first).sidebar == tree);
  CHECK(headless::windowState(second).sidebar == tree);
  CHECK(ps_ui_window_set_sidebar(first, other));
  CHECK(headless::windowState(first).sidebar == other);
  CHECK(headless::windowState(second).sidebar == tree);
  CHECK(ps_ui_window_set_sidebar(first, 0));
  CHECK(headless::windowState(first).sidebar == 0);
  CHECK_FALSE(ps_ui_window_set_sidebar(first, 999));
  CHECK_FALSE(ps_ui_window_set_sidebar(999, tree));
  CHECK(headless::callLog().back() ==
        "ps_ui_window_set_sidebar(999, " + std::to_string(tree) + ") -> false");
  CHECK(ps_ui_tree_set_root(tree, root.c_str()));
  CHECK(headless::windowState(second).sidebar == tree);
}

TEST_CASE("headless path_is_folder tells folders from files and links") {
  startApp();
  namespace fs = std::filesystem;
  const std::string root = makeTreeFixture("kinds");
  fs::create_directory_symlink(root + "/docs", root + "/docs_link");
  CHECK(ps_ui_path_is_folder(root.c_str()));
  CHECK(ps_ui_path_is_folder((root + "/docs_link").c_str()));
  CHECK_FALSE(ps_ui_path_is_folder((root + "/alpha.txt").c_str()));
  CHECK_FALSE(ps_ui_path_is_folder((root + "/missing").c_str()));
  CHECK_FALSE(ps_ui_path_is_folder(""));
  // A link is shown as what it points to.
  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(ps_ui_tree_set_root(tree, root.c_str()));
  const std::vector<std::string> rows = rowsOf(tree);
  CHECK(std::find(rows.begin(), rows.end(), "  docs_link/") != rows.end());
}

TEST_CASE("headless text view tells when its file changed on disk since it read or wrote it") {
  startApp();
  namespace fs = std::filesystem;
  const std::string root = makeTreeFixture("stamp");
  const std::string path = root + "/alpha.txt";
  const uint64_t view = ps_ui_text_view_create();
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, path.c_str())); // it never read a file
  REQUIRE(ps_ui_text_view_load_file(view, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, (root + "/Zed.txt").c_str())); // another file
  headless::pushDiskWrite(path, "changed by someone else\n");
  headless::pushCommand(1);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND); // the disk change was applied on the way
  CHECK(ps_ui_text_view_changed_on_disk(view, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, (root + "/Zed.txt").c_str()));
  // Reading it again, or writing the view's text to it, makes the file what the view left.
  REQUIRE(ps_ui_text_view_load_file(view, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, path.c_str()));
  REQUIRE(ps_ui_text_view_set_text(view, "my text\n"));
  REQUIRE(ps_ui_text_view_save_file(view, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, path.c_str()));
  // A file that is gone is not "changed".
  fs::remove(path);
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(view + 50, path.c_str()));
}

TEST_CASE("cursor_line counts the line that holds the start of the selection") {
  startApp();
  const uint64_t window = ps_ui_window_create("Cursor", 400, 300);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  ps_ui_text_view_set_text(view, "one\ntwo\nthree");
  CHECK(ps_ui_text_view_cursor_line(view) == 1);
  headless::pushSelectText(view, 4, 6);
  headless::pushCommand(7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_text_view_cursor_line(view) == 2);
  headless::pushSelectText(view, 13, 13);
  headless::pushCommand(7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_text_view_cursor_line(view) == 3);
  // A view that does not exist has no line.
  CHECK(ps_ui_text_view_cursor_line(9999) == 0);
}

TEST_CASE("a watched text view raises an event when its selection moves, and a gutter click names "
          "its line") {
  startApp();
  CHECK(ps_ui_supports(PS_UI_FEATURE_TEXT_MARKS));
  const uint64_t window = ps_ui_window_create("Marks", 400, 300);
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(ps_ui_window_set_content(window, view));
  ps_ui_text_view_set_text(view, "one\ntwo\nthree");
  // Not watched: a selection that moves raises nothing, so the command is the next event.
  headless::pushSelectText(view, 4, 4);
  headless::pushCommand(7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  REQUIRE(ps_ui_text_view_watch_selection(view, true));
  headless::pushSelectText(view, 8, 8);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_SELECTION_CHANGED);
  CHECK(ps_ui_event_widget() == view);
  CHECK(ps_ui_event_window() == window);
  CHECK(ps_ui_text_view_cursor_line(view) == 3);
  // The same selection again is no move; the program's own go-to-line raises none.
  headless::pushSelectText(view, 8, 8);
  headless::pushCommand(7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  REQUIRE(ps_ui_text_view_goto_line(view, 1));
  headless::pushCommand(7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  // Marks: numbers and commas only; a view that does not exist takes none.
  CHECK(ps_ui_text_view_set_gutter_marks(view, "2,3"));
  CHECK(ps_ui_text_view_set_gutter_marks(view, ""));
  CHECK_FALSE(ps_ui_text_view_set_gutter_marks(view, "2;3"));
  CHECK_FALSE(ps_ui_text_view_set_gutter_marks(9999, "2"));
  CHECK_FALSE(ps_ui_text_view_watch_selection(9999, true));
  // A click in the gutter needs the line numbers to be shown.
  headless::pushGutterClick(view, 2);
  headless::pushCommand(7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  REQUIRE(ps_ui_text_view_set_line_numbers(view, true));
  headless::pushGutterClick(view, 2);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_GUTTER_CLICKED);
  CHECK(ps_ui_event_widget() == view);
  CHECK(ps_ui_event_command() == 2);
}

TEST_CASE("text fields placed on a canvas follow it, tell when the keyboard comes and goes, and "
          "leave with the window") {
  startApp();
  CHECK(ps_ui_supports(PS_UI_FEATURE_CANVAS));
  const uint64_t window = ps_ui_window_create("W", 400, 300);
  const uint64_t canvas = ps_ui_canvas_create(window, false);
  REQUIRE(canvas != 0);
  REQUIRE(ps_ui_canvas_set_design(canvas, 200, 150, 150, 150, 2, 2));
  CHECK(ps_ui_canvas_scale(canvas) == doctest::Approx(2.0));
  CHECK(ps_ui_canvas_scale(9999) == 0);

  // A context menu opens at a point of the canvas; its items are commands like any menu's.
  const uint64_t popup = ps_ui_menu_create("Look");
  REQUIRE(popup != 0);
  CHECK(ps_ui_menu_add_item(popup, "Bars", "", 41));
  CHECK(ps_ui_canvas_popup_menu(canvas, popup, 20, 30));
  CHECK(logContains("ps_ui_canvas_popup_menu(" + std::to_string(canvas) + ", " +
                    std::to_string(popup) + ", 20, 30) -> true"));
  CHECK_FALSE(ps_ui_canvas_popup_menu(canvas, 9999, 20, 30));
  CHECK_FALSE(ps_ui_canvas_popup_menu(9999, popup, 20, 30));

  const uint64_t address = ps_ui_text_field_create(0, "server", "");
  const uint64_t secret = ps_ui_secure_field_create("token", "abc");
  REQUIRE(address != 0);
  REQUIRE(secret != 0);
  CHECK(std::string(ps_ui_text_field_get_text(secret)) == "abc");
  CHECK(ps_ui_text_field_set_plain(address, 12.5, 0xeceef2ffu));
  CHECK(ps_ui_text_field_set_plain(secret, 12.5, 0xeceef2ffu));
  CHECK_FALSE(ps_ui_text_field_set_plain(address, 0, 0xeceef2ffu));
  CHECK_FALSE(ps_ui_text_field_set_plain(9999, 12, 0));

  CHECK(ps_ui_canvas_place(canvas, address, 10, 10, 100, 20));
  CHECK(ps_ui_canvas_place(canvas, secret, 10, 40, 100, 20));
  CHECK_FALSE(ps_ui_canvas_place(9999, address, 10, 10, 100, 20));
  CHECK_FALSE(ps_ui_canvas_place(canvas, 9999, 10, 10, 100, 20));
  // A field of another canvas stays there until it is taken off.
  const uint64_t otherWindow = ps_ui_window_create("O", 200, 100);
  const uint64_t other = ps_ui_canvas_create(otherWindow, false);
  CHECK_FALSE(ps_ui_canvas_place(other, address, 0, 0, 50, 20));

  // A plain field says when it gets the keyboard and when it loses it.
  REQUIRE(ps_ui_widget_focus(address));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_FOCUS);
  CHECK(ps_ui_event_widget() == address);
  CHECK(ps_ui_event_command() == 1);
  REQUIRE(ps_ui_widget_focus(secret));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_FOCUS);
  CHECK(ps_ui_event_widget() == address);
  CHECK(ps_ui_event_command() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_FOCUS);
  CHECK(ps_ui_event_widget() == secret);
  CHECK(ps_ui_event_command() == 1);

  // Taking a field off frees it for another canvas; closing the window takes the rest off and keeps the fields.
  CHECK(ps_ui_canvas_place(canvas, address, 0, 0, 0, 0));
  CHECK(ps_ui_canvas_place(other, address, 0, 0, 50, 20));
  REQUIRE(ps_ui_window_close(window));
  CHECK(std::string(ps_ui_text_field_get_text(secret)) == "abc");
  CHECK(ps_ui_canvas_place(other, secret, 0, 30, 50, 20));

  CHECK(ps_ui_open_url("https://example.com/help"));
  CHECK_FALSE(ps_ui_open_url("file:///etc/hosts"));
  CHECK_FALSE(ps_ui_open_url(nullptr));
  CHECK(ps_ui_http_set_timeout(8));
  CHECK_FALSE(ps_ui_http_set_timeout(0));
  CHECK_FALSE(ps_ui_http_set_timeout(1000));
}

TEST_CASE("a POST ends with an http event as a GET does, and new identifiers differ") {
  startApp();
  CHECK(ps_ui_http_post("ftp://example.com/pins", "", "") == 0);
  CHECK(ps_ui_http_post(nullptr, "", "") == 0);
  // No fixture answers: the status is that of a missing page.
  const uint64_t request =
      ps_ui_http_post("https://example.com/api/pins?strong=true", "Accept: application/json", "");
  REQUIRE(request != 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_HTTP);
  CHECK(ps_ui_event_widget() == request);
  CHECK(ps_ui_event_command() == 404);
  CHECK(logContains("ps_ui_http_post(\"https://example.com/api/pins?strong=true\") -> " +
                    std::to_string(request)));

  // A PUT is answered the same way.
  CHECK(ps_ui_http_put("ftp://example.com/rate", "", "") == 0);
  CHECK(ps_ui_http_put(nullptr, "", "") == 0);
  const uint64_t change = ps_ui_http_put("https://example.com/rate?key=7&rating=9", "", "");
  REQUIRE(change != 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_HTTP);
  CHECK(ps_ui_event_widget() == change);
  CHECK(ps_ui_event_command() == 404);
  CHECK(logContains("ps_ui_http_put(\"https://example.com/rate?key=7&rating=9\") -> " +
                    std::to_string(change)));

  // The time of day starts at the first day of 2000 and never goes back.
  const double started = ps_ui_unix_time();
  CHECK(started >= 946684800.0);
  CHECK(ps_ui_unix_time() >= started);

  // A file's loudness is read; a stream has none, and the event says so.
  const uint64_t outline = ps_ui_waveform_create("/music/song.flac", 8);
  REQUIRE(outline != 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_WAVEFORM);
  CHECK(ps_ui_event_widget() == outline);
  CHECK(ps_ui_event_command() == 1);
  CHECK(ps_ui_waveform_value(outline, 3) > 0.0);
  const uint64_t stream = ps_ui_waveform_create("https://example.com/song.flac", 8);
  REQUIRE(stream != 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_WAVEFORM);
  CHECK(ps_ui_event_widget() == stream);
  CHECK(ps_ui_event_command() == 0);
  CHECK(ps_ui_waveform_value(stream, 3) == 0.0);
  CHECK(ps_ui_waveform_free(outline));
  CHECK(ps_ui_waveform_free(stream));

  const std::string first = ps_ui_new_uuid();
  const std::string second = ps_ui_new_uuid();
  CHECK(first.size() == 36);
  CHECK(second.size() == 36);
  CHECK(first != second);
}
