#include "tests/support/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"

#include "third_party/doctest.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

// The contract of the native UI C ABI (runtime/ui/include/primec/ui/NativeUi.h) for every backend, written against the C calls
// only (docs/architecture/NativeUiPlan.md section 9, Backend contract). The scenarios need no event loop and open no visible
// window. The only backend-specific code of this file is `ContractBackend`; a backend gets the same suite by giving
// that class its own setUp, tearDown and callFromSecondThread.
TEST_SUITE_BEGIN("primestruct.ui.contract");

namespace {

namespace headless = primec::ui::headless;

// What a backend supplies to run the contract: a fresh app that has not started, and the reaction to a call from a
// thread other than the one that started it.
class ContractBackend {
public:
  // A backend with no state of an earlier scenario: ps_ui_init has not been called, the recent files list is in
  // memory (PRIMESTRUCT_UI_RECENT, the way the platform backends keep it in tests) and empty.
  void setUp() {
    headless::reset();
    ::setenv("PRIMESTRUCT_UI_RECENT", "", 1);
  }

  // Ends the app the scenario started and forgets what it made.
  void tearDown() {
    ps_ui_quit();
    headless::reset();
    ::unsetenv("PRIMESTRUCT_UI_RECENT");
  }

  // Runs `call` on a second thread and returns the fault the backend reported for it ("ui call off the main thread:
  // <function>"), or "" when it reported none. The headless backend reports to a hook; a backend that ends the process
  // (exit code 3) runs the call in a child process and reads the message from its stderr.
  std::string callFromSecondThread(const std::function<void()> &call) {
    std::string message;
    headless::setFaultHook([&message](const std::string &fault) { message = fault; });
    std::thread other(call);
    other.join();
    headless::setFaultHook({});
    return message;
  }
};

// A started app for the length of a scenario.
struct ContractApp {
  ContractBackend backend;
  ContractApp() {
    backend.setUp();
    REQUIRE(ps_ui_init("Contract"));
  }
  ~ContractApp() {
    backend.tearDown();
  }
};

std::string scratchFile(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("native_ui_contract");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readAll(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// UTF-8 of every length: one byte, two (e acute), four (a smiling face) and three (two CJK characters).
const char *Utf8Text = "a\xC3\xA9\xF0\x9F\x98\x80z \xE6\x97\xA5\xE6\x9C\xAC";

} // namespace

// ps_ui_abi_version, ps_ui_init, ps_ui_platform
TEST_CASE("contract: the ABI is version 0 and ps_ui_init starts the app once") {
  ContractBackend backend;
  backend.setUp();
  CHECK(ps_ui_abi_version() == 0);
  CHECK(PS_UI_ABI_VERSION == 0);
  // Before ps_ui_init a call fails like a bad handle.
  CHECK(ps_ui_window_create("Early", 100, 100) == 0);
  CHECK(ps_ui_text_view_create() == 0);
  CHECK_FALSE(ps_ui_post_progress(1, 0, 10, "early", false, true));
  ps_ui_wake();
  CHECK_FALSE(ps_ui_progress_reset_cancel(1));
  CHECK_FALSE(ps_ui_progress_request_cancel(1));
  CHECK_FALSE(ps_ui_progress_is_cancelled(1));
  CHECK(ps_ui_event_progress_percent() == 0);
  CHECK_FALSE(ps_ui_event_progress_done());
  CHECK_FALSE(ps_ui_event_progress_ok());
  CHECK(ps_ui_init("Contract"));
  CHECK_FALSE(ps_ui_init("Contract again"));
  const int32_t platform = ps_ui_platform();
  CHECK(platform >= PS_UI_PLATFORM_MACOS);
  CHECK(platform <= PS_UI_PLATFORM_HEADLESS);
  backend.tearDown();
}

// ps_ui_supports, ps_ui_widget_watch, ps_ui_watch_first_frame
TEST_CASE(
    "contract: ps_ui_supports answers for each feature and the feature's calls agree with it") {
  ContractApp app;
  const bool inputEvents = ps_ui_supports(PS_UI_FEATURE_INPUT_EVENTS);
  const bool firstFrame = ps_ui_supports(PS_UI_FEATURE_FIRST_FRAME);
  CHECK_FALSE(ps_ui_supports(0));
  CHECK_FALSE(ps_ui_supports(11));
  CHECK_FALSE(ps_ui_supports(-1));
  CHECK_FALSE(ps_ui_supports(1000));
  // A backend without a feature fails the calls of that feature (docs/architecture/NativeUiPlan.md section 4).
  const uint64_t button = ps_ui_button_create("Go");
  REQUIRE(button != 0);
  CHECK(ps_ui_widget_watch(button, PS_UI_WATCH_HOVER) == inputEvents);
  CHECK_FALSE(ps_ui_widget_watch(button, 1 << 10));
  CHECK_FALSE(ps_ui_widget_watch(0, PS_UI_WATCH_HOVER));
  CHECK(ps_ui_watch_first_frame() == firstFrame);
}

// ps_ui_open_folder_panel, ps_ui_folder_watch, ps_ui_folder_unwatch, ps_ui_event_folder_change
TEST_CASE("contract: the folder calls fail like a bad handle, whether or not the backend watches "
          "folders") {
  ContractApp app;
  const bool supported = ps_ui_supports(PS_UI_FEATURE_FOLDER_WATCH);
  CHECK(ps_ui_folder_watch("") == 0);
  CHECK(ps_ui_folder_watch(nullptr) == 0);
  CHECK_FALSE(ps_ui_folder_unwatch(0));
  CHECK_FALSE(ps_ui_folder_unwatch(123456));
  CHECK(ps_ui_event_folder_change() == 0);
  if (!supported) {
    CHECK(ps_ui_folder_watch("/") == 0);
  }
}

// ps_ui_process_start, ps_ui_process_write, ps_ui_process_close_input, ps_ui_process_stop and the event accessors
TEST_CASE("contract: the process calls fail like a bad handle, whether or not the backend runs "
          "processes") {
  ContractApp app;
  CHECK(ps_ui_process_start("", "", "", 0) == 0);
  CHECK(ps_ui_process_start(nullptr, "", "", 0) == 0);
  CHECK(ps_ui_process_start("/bin/sh", "", "", -1) == 0);
  CHECK_FALSE(ps_ui_process_write(0, "x"));
  CHECK_FALSE(ps_ui_process_write(123456, "x"));
  CHECK_FALSE(ps_ui_process_close_input(0));
  CHECK_FALSE(ps_ui_process_close_input(123456));
  CHECK_FALSE(ps_ui_process_stop(0));
  CHECK_FALSE(ps_ui_process_stop(123456));
  // No process event is current: the accessors of an event kind that is not the current one give 0.
  CHECK(ps_ui_event_process_stream() == 0);
  CHECK(ps_ui_event_process_status() == 0);
  CHECK_FALSE(ps_ui_event_process_timed_out());
}

// ps_ui_tree_create, ps_ui_tree_set_root, ps_ui_tree_item_changed, ps_ui_tree_set_expanded, ps_ui_window_set_sidebar,
// ps_ui_path_is_folder, ps_ui_text_view_changed_on_disk
TEST_CASE("contract: the folder tree calls fail like a bad handle") {
  ContractApp app;
  CHECK_FALSE(ps_ui_tree_set_root(0, "/"));
  CHECK_FALSE(ps_ui_tree_set_root(123456, "/"));
  CHECK_FALSE(ps_ui_tree_item_changed(123456, "/x"));
  CHECK_FALSE(ps_ui_tree_set_expanded(123456, "/", true));
  CHECK_FALSE(ps_ui_window_set_sidebar(123456, 0));
  CHECK_FALSE(ps_ui_text_view_changed_on_disk(123456, "/x"));
  CHECK_FALSE(ps_ui_window_set_development_area(123456, true));
  CHECK_FALSE(ps_ui_path_is_file(nullptr));
  CHECK_FALSE(ps_ui_path_is_file(""));
  CHECK_FALSE(ps_ui_path_is_file("/"));
  CHECK_FALSE(ps_ui_path_is_file("/definitely/not/here"));
  CHECK_FALSE(ps_ui_path_is_folder(nullptr));
  CHECK_FALSE(ps_ui_path_is_folder(""));
  CHECK_FALSE(ps_ui_path_is_folder("/definitely/not/here"));
  if (ps_ui_supports(PS_UI_FEATURE_FOLDER_TREE)) {
    const uint64_t tree = ps_ui_tree_create();
    CHECK(tree != 0);
    CHECK_FALSE(ps_ui_tree_set_root(tree, nullptr));
    CHECK_FALSE(ps_ui_tree_set_root(tree, "/definitely/not/here"));
    CHECK_FALSE(ps_ui_window_set_sidebar(0, tree));
    CHECK_FALSE(ps_ui_window_set_sidebar(123456, tree));
    const uint64_t window = ps_ui_window_create("W", 200, 100);
    CHECK_FALSE(ps_ui_window_set_sidebar(window, 123456));
    CHECK_FALSE(ps_ui_window_set_development_area(window, true));
    CHECK(ps_ui_window_set_sidebar(window, tree));
    CHECK(ps_ui_window_set_development_area(window, true));
    CHECK(ps_ui_window_set_development_area(window, false));
    CHECK(ps_ui_window_set_sidebar(window, 0));
  } else {
    CHECK(ps_ui_tree_create() == 0);
  }
}

// ps_ui_display_create, ps_ui_display_clear, ps_ui_display_set_size, ps_ui_display_add_box, ps_ui_display_add_label,
// ps_ui_display_add_badge, ps_ui_display_area_width, ps_ui_text_view_goto_line
TEST_CASE("contract: the display calls and go-to-line fail like a bad handle") {
  ContractApp app;
  CHECK(ps_ui_display_create(0) == 0);
  CHECK(ps_ui_display_create(123456) == 0);
  CHECK(ps_ui_display_area_width(123456) == 0);
  CHECK_FALSE(ps_ui_display_clear(123456));
  CHECK_FALSE(ps_ui_display_set_size(123456, 10, 10));
  CHECK(ps_ui_display_add_box(123456, 0, 0, 0, 10, 10, "namespace", "/a") == 0);
  CHECK(ps_ui_display_add_label(123456, 0, 0, 0, 10, 10, "text", "a") == 0);
  CHECK(ps_ui_display_add_badge(123456, 0, 0, 0, 10, 10, "public", "a") == 0);
  CHECK_FALSE(ps_ui_display_set_tooltip(123456, 1, "tip"));
  CHECK_FALSE(ps_ui_text_view_goto_line(123456, 1));
  CHECK(ps_ui_text_view_first_line(123456) == 0);
  CHECK_FALSE(ps_ui_text_view_set_first_line(123456, 1));
  const uint64_t window = ps_ui_window_create("W", 200, 100);
  CHECK(ps_ui_display_create(window) == 0); // no development area
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(view != 0);
  CHECK_FALSE(ps_ui_text_view_goto_line(view, 0));
  CHECK_FALSE(ps_ui_text_view_goto_line(view, -3));
  CHECK_FALSE(ps_ui_text_view_set_first_line(view, 0));
  CHECK_FALSE(ps_ui_text_view_set_first_line(view, -3));
  CHECK(ps_ui_text_view_set_first_line(view, 1));
  CHECK(ps_ui_text_view_first_line(view) == 1);
  CHECK(ps_ui_text_view_goto_line(view, 1));
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
}

// ps_ui_window_create, ps_ui_text_view_create, ps_ui_menu_create, ps_ui_checkbox_create, ps_ui_popup_create,
// ps_ui_label_create, ps_ui_window_set_content, ps_ui_form_create, ps_ui_form_add_row
TEST_CASE("contract: creating a widget gives a non-zero handle and a bad parent gives 0 or false") {
  ContractApp app;
  const uint64_t window = ps_ui_window_create("Window", 320, 200);
  const uint64_t view = ps_ui_text_view_create();
  const uint64_t menu = ps_ui_menu_create("File");
  const uint64_t checkbox = ps_ui_checkbox_create("Wrap", true);
  const uint64_t popup = ps_ui_popup_create();
  const uint64_t label = ps_ui_label_create("Name");
  const uint64_t form = ps_ui_form_create();
  for (const uint64_t handle : {window, view, menu, checkbox, popup, label, form}) {
    CHECK(handle != 0);
  }
  CHECK(window != view);
  CHECK(view != menu);
  CHECK(checkbox != popup);
  // Sizes that are not positive make no window.
  CHECK(ps_ui_window_create("Flat", 0, 100) == 0);
  CHECK(ps_ui_window_create("Thin", 100, -5) == 0);
  // A bad handle in either place fails and changes nothing.
  CHECK_FALSE(ps_ui_window_set_content(0, view));
  CHECK_FALSE(ps_ui_window_set_content(window, 0));
  CHECK_FALSE(ps_ui_window_set_content(window, menu));
  CHECK(ps_ui_window_set_content(window, view));
  CHECK(ps_ui_window_content(window) == view);
  CHECK_FALSE(ps_ui_form_add_row(0, "Name", label));
  CHECK_FALSE(ps_ui_form_add_row(form, "Name", 0));
  CHECK(ps_ui_form_add_row(form, "Name", label));
  // A control that a form holds does not go to another.
  const uint64_t other = ps_ui_form_create();
  CHECK_FALSE(ps_ui_form_add_row(other, "Name", label));
  // The state of the controls reads back.
  CHECK(ps_ui_checkbox_checked(checkbox));
  CHECK(ps_ui_checkbox_set_checked(checkbox, false));
  CHECK_FALSE(ps_ui_checkbox_checked(checkbox));
  CHECK(ps_ui_popup_selected(popup) == -1);
  CHECK(ps_ui_popup_add_item(popup, "One"));
  CHECK(ps_ui_popup_add_item(popup, "Two"));
  CHECK(ps_ui_popup_selected(popup) == 0);
  CHECK(ps_ui_popup_select(popup, 1));
  CHECK(ps_ui_popup_selected(popup) == 1);
  CHECK_FALSE(ps_ui_popup_select(popup, 2));
  CHECK_FALSE(ps_ui_checkbox_checked(0));
  CHECK(ps_ui_popup_selected(0) == -1);
}

// ps_ui_text_view_set_text, ps_ui_text_view_get_text, ps_ui_text_view_is_modified
TEST_CASE("contract: set_text and get_text round trip UTF-8 and the empty string") {
  ContractApp app;
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(view != 0);
  CHECK(std::string(ps_ui_text_view_get_text(view)).empty());
  CHECK(ps_ui_text_view_set_text(view, Utf8Text));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == Utf8Text);
  CHECK(ps_ui_text_view_set_text(view, "line one\nline two\n"));
  CHECK(std::string(ps_ui_text_view_get_text(view)) == "line one\nline two\n");
  CHECK(ps_ui_text_view_set_text(view, ""));
  CHECK(std::string(ps_ui_text_view_get_text(view)).empty());
  // A program's own change is not the user's.
  CHECK_FALSE(ps_ui_text_view_is_modified(view));
  // A bad handle fails and reads as "".
  CHECK_FALSE(ps_ui_text_view_set_text(0, "x"));
  CHECK_FALSE(ps_ui_text_view_set_text(view + 1000, "x"));
  CHECK(std::string(ps_ui_text_view_get_text(0)).empty());
}

// ps_ui_text_view_add_style, ps_ui_text_view_clear_styles
TEST_CASE("contract: add_style takes byte ranges on code point boundaries only") {
  ContractApp app;
  const uint64_t view = ps_ui_text_view_create();
  REQUIRE(view != 0);
  // "a" 1 byte, "e acute" bytes 1-2, "smiling face" bytes 3-6, "z" byte 7.
  REQUIRE(ps_ui_text_view_set_text(view, "a\xC3\xA9\xF0\x9F\x98\x80z"));
  CHECK(ps_ui_text_view_add_style(view, 0, 1, 0xFF0000, PS_UI_STYLE_BOLD));
  CHECK(ps_ui_text_view_add_style(view, 1, 3, 0x00FF00, PS_UI_STYLE_ITALIC));
  CHECK(ps_ui_text_view_add_style(view, 3, 7, 0x0000FF, PS_UI_STYLE_BOLD | PS_UI_STYLE_ITALIC));
  CHECK(ps_ui_text_view_add_style(view, 0, 8, 0x808080, 0));
  CHECK_FALSE(ps_ui_text_view_add_style(view, 2, 3, 0, 0));  // inside e acute
  CHECK_FALSE(ps_ui_text_view_add_style(view, 1, 2, 0, 0));  // ends inside e acute
  CHECK_FALSE(ps_ui_text_view_add_style(view, 4, 7, 0, 0));  // starts inside the smiling face
  CHECK_FALSE(ps_ui_text_view_add_style(view, 3, 5, 0, 0));  // ends inside the smiling face
  CHECK_FALSE(ps_ui_text_view_add_style(view, 3, 3, 0, 0));  // empty
  CHECK_FALSE(ps_ui_text_view_add_style(view, 4, 3, 0, 0));  // backwards
  CHECK_FALSE(ps_ui_text_view_add_style(view, -1, 2, 0, 0)); // before the text
  CHECK_FALSE(ps_ui_text_view_add_style(view, 0, 9, 0, 0));  // past the end
  CHECK_FALSE(ps_ui_text_view_add_style(0, 0, 1, 0, 0));     // a bad handle
  CHECK(ps_ui_text_view_clear_styles(view));
  CHECK_FALSE(ps_ui_text_view_clear_styles(0));
}

// ps_ui_text_view_save_file, ps_ui_text_view_load_file, ps_ui_last_error
TEST_CASE(
    "contract: save_file and load_file round trip a file and last_error says why one failed") {
  ContractApp app;
  const uint64_t writer = ps_ui_text_view_create();
  const uint64_t reader = ps_ui_text_view_create();
  REQUIRE(writer != 0);
  REQUIRE(reader != 0);
  CHECK(std::string(ps_ui_last_error()).empty()); // nothing has failed yet
  const std::string path = scratchFile("round_trip.txt");
  REQUIRE(ps_ui_text_view_set_text(writer, Utf8Text));
  CHECK(ps_ui_text_view_save_file(writer, path.c_str()));
  CHECK(readAll(path) == Utf8Text);
  CHECK(ps_ui_text_view_load_file(reader, path.c_str()));
  CHECK(std::string(ps_ui_text_view_get_text(reader)) == Utf8Text);
  CHECK_FALSE(ps_ui_text_view_is_modified(reader));

  // A missing file fails, leaves the view as it was and is explained.
  const std::string missing = scratchFile("no_such_dir/missing.txt");
  CHECK_FALSE(ps_ui_text_view_load_file(reader, missing.c_str()));
  CHECK_FALSE(std::string(ps_ui_last_error()).empty());
  CHECK(std::string(ps_ui_text_view_get_text(reader)) == Utf8Text);
  // So does a write into a folder that does not exist.
  CHECK_FALSE(ps_ui_text_view_save_file(writer, missing.c_str()));
  CHECK_FALSE(std::string(ps_ui_last_error()).empty());

  // A file that is not UTF-8 is refused and the view keeps its text.
  const std::string binary = scratchFile("not_utf8.bin");
  {
    std::ofstream file(binary, std::ios::binary);
    file << "ab\xFF\xFE" << "cd";
  }
  CHECK_FALSE(ps_ui_text_view_load_file(reader, binary.c_str()));
  CHECK_FALSE(std::string(ps_ui_last_error()).empty());
  CHECK(std::string(ps_ui_text_view_get_text(reader)) == Utf8Text);
  // A bad handle fails.
  CHECK_FALSE(ps_ui_text_view_load_file(0, path.c_str()));
  CHECK_FALSE(ps_ui_text_view_save_file(0, path.c_str()));
}

// ps_ui_pref_get_bool, ps_ui_pref_set_bool, ps_ui_pref_get_int, ps_ui_pref_set_int, ps_ui_pref_list_clear,
// ps_ui_pref_list_add, ps_ui_pref_list_count, ps_ui_pref_list_get
TEST_CASE("contract: preferences round trip booleans, integers and lists") {
  ContractApp app;
  const char *flagKey = "contract.test.flag";
  const char *numberKey = "contract.test.number";
  const char *listKey = "contract.test.list";
  CHECK(ps_ui_pref_set_bool(flagKey, true));
  CHECK(ps_ui_pref_get_bool(flagKey, false));
  CHECK(ps_ui_pref_set_bool(flagKey, false));
  CHECK_FALSE(ps_ui_pref_get_bool(flagKey, true));
  CHECK(ps_ui_pref_set_int(numberKey, -42));
  CHECK(ps_ui_pref_get_int(numberKey, 7) == -42);
  CHECK(ps_ui_pref_set_int(numberKey, 2147483647));
  CHECK(ps_ui_pref_get_int(numberKey, 7) == 2147483647);

  CHECK(ps_ui_pref_list_clear(listKey));
  CHECK(ps_ui_pref_list_count(listKey) == 0);
  CHECK(ps_ui_pref_list_add(listKey, "first"));
  CHECK(ps_ui_pref_list_add(listKey, Utf8Text));
  CHECK(ps_ui_pref_list_add(listKey, ""));
  CHECK(ps_ui_pref_list_count(listKey) == 3);
  CHECK(std::string(ps_ui_pref_list_get(listKey, 0)) == "first");
  CHECK(std::string(ps_ui_pref_list_get(listKey, 1)) == Utf8Text);
  CHECK(std::string(ps_ui_pref_list_get(listKey, 2)).empty());
  CHECK(std::string(ps_ui_pref_list_get(listKey, 3)).empty());
  CHECK(std::string(ps_ui_pref_list_get(listKey, -1)).empty());
  CHECK(ps_ui_pref_list_clear(listKey));
  CHECK(ps_ui_pref_list_count(listKey) == 0);

  // An empty key is refused and a key never stored reads as the fallback.
  CHECK_FALSE(ps_ui_pref_set_bool("", true));
  CHECK_FALSE(ps_ui_pref_set_int("", 1));
  CHECK(ps_ui_pref_get_bool("contract.test.never_stored", true));
  CHECK_FALSE(ps_ui_pref_get_bool("contract.test.never_stored", false));
  CHECK(ps_ui_pref_get_int("contract.test.never_stored", 99) == 99);
  ps_ui_pref_set_bool(flagKey, false);
  ps_ui_pref_set_int(numberKey, 0);
}

// ps_ui_recent_add, ps_ui_recent_path, ps_ui_recent_clear
TEST_CASE("contract: recent files list the newest first and clear") {
  ContractApp app;
  CHECK(ps_ui_recent_clear());
  CHECK(std::string(ps_ui_recent_path(0)).empty());
  CHECK(ps_ui_recent_add("/contract/a.txt"));
  CHECK(ps_ui_recent_add("/contract/b.txt"));
  CHECK(std::string(ps_ui_recent_path(0)) == "/contract/b.txt");
  CHECK(std::string(ps_ui_recent_path(1)) == "/contract/a.txt");
  CHECK(std::string(ps_ui_recent_path(2)).empty());
  // A file that is noted again moves to the front instead of appearing twice.
  CHECK(ps_ui_recent_add("/contract/a.txt"));
  CHECK(std::string(ps_ui_recent_path(0)) == "/contract/a.txt");
  CHECK(std::string(ps_ui_recent_path(1)) == "/contract/b.txt");
  CHECK(std::string(ps_ui_recent_path(2)).empty());
  CHECK_FALSE(ps_ui_recent_add(""));
  CHECK(std::string(ps_ui_recent_path(-1)).empty());
  CHECK(ps_ui_recent_clear());
  CHECK(std::string(ps_ui_recent_path(0)).empty());
}

// every function of the ABI, shown with ps_ui_window_create and ps_ui_init
TEST_CASE("contract: a call from a thread other than the one that started the app is a fault") {
  ContractApp app;
  uint64_t foreignWindow = 1;
  bool foreignInit = true;
  const std::string windowFault = app.backend.callFromSecondThread(
      [&foreignWindow] { foreignWindow = ps_ui_window_create("Foreign", 100, 100); });
  CHECK(windowFault == "ui call off the main thread: ps_ui_window_create");
  CHECK(foreignWindow == 0);
  const std::string initFault =
      app.backend.callFromSecondThread([&foreignInit] { foreignInit = ps_ui_init("Second"); });
  CHECK(initFault == "ui call off the main thread: ps_ui_init");
  CHECK_FALSE(foreignInit);
  // The app's own thread is unaffected.
  CHECK(ps_ui_window_create("Own", 100, 100) != 0);
}

TEST_CASE("contract: text fields, tables, sheets and progress indicators reject bad handles") {
  ContractApp app;
  const uint64_t window = ps_ui_window_create("Main", 640, 480);
  const uint64_t sheet = ps_ui_window_create("Sheet", 320, 180);
  REQUIRE(window != 0);
  REQUIRE(sheet != 0);

  // TextField & SearchField
  CHECK(ps_ui_text_field_create(999999, "p", "v") == 0);
  CHECK(ps_ui_search_field_create(999999, "p", "v") == 0);
  const uint64_t tf = ps_ui_text_field_create(0, "Enter name", "init");
  const uint64_t sf = ps_ui_search_field_create(window, "Filter...", "");
  REQUIRE(tf != 0);
  REQUIRE(sf != 0);
  CHECK(std::string(ps_ui_text_field_get_text(tf)) == "init");
  CHECK(ps_ui_text_field_set_text(tf, "updated"));
  CHECK(std::string(ps_ui_text_field_get_text(tf)) == "updated");
  CHECK(ps_ui_text_field_set_text(sf, "query"));
  CHECK(std::string(ps_ui_text_field_get_text(sf)) == "query");
  CHECK_FALSE(ps_ui_text_field_set_text(0, "x"));
  CHECK_FALSE(ps_ui_text_field_set_text(tf, nullptr));
  CHECK(std::string(ps_ui_text_field_get_text(0)).empty());

  // TableView
  CHECK(ps_ui_table_create(0, "") == 0);
  CHECK(ps_ui_table_create(0, nullptr) == 0);
  CHECK(ps_ui_table_create(999999, "Col") == 0);
  const uint64_t table = ps_ui_table_create(window, "Name\x1FStatus");
  REQUIRE(table != 0);
  CHECK(ps_ui_table_add_row(table, "r1", "Alpha\x1FReady"));
  CHECK(ps_ui_table_set_selected_row(table, "r1"));
  CHECK(std::string(ps_ui_table_selected_row(table)) == "r1");
  CHECK_FALSE(ps_ui_table_set_selected_row(table, "missing"));
  CHECK(ps_ui_table_set_selected_row(table, ""));
  CHECK(std::string(ps_ui_table_selected_row(table)).empty());
  CHECK(ps_ui_table_set_context_menu(table, "open\tOpen\x1F-\x1F-\t-\x1F" "del\tDelete"));
  CHECK(ps_ui_table_clear(table));
  CHECK_FALSE(ps_ui_table_clear(0));
  CHECK_FALSE(ps_ui_table_add_row(0, "r1", "a"));

  // Modal sheets
  CHECK_FALSE(ps_ui_window_begin_sheet(window, window));
  CHECK_FALSE(ps_ui_window_begin_sheet(0, sheet));
  CHECK_FALSE(ps_ui_window_end_sheet(window, sheet));
  CHECK(ps_ui_window_begin_sheet(window, sheet));
  CHECK_FALSE(ps_ui_window_begin_sheet(window, sheet));
  CHECK(ps_ui_window_end_sheet(window, sheet));
  CHECK_FALSE(ps_ui_window_end_sheet(window, sheet));

  // ProgressIndicator
  CHECK(ps_ui_progress_create(999999, false) == 0);
  const uint64_t prog = ps_ui_progress_create(window, false);
  REQUIRE(prog != 0);
  CHECK(ps_ui_progress_set_value(prog, 42.5));
  CHECK(ps_ui_progress_set_indeterminate(prog, true));
  CHECK(ps_ui_progress_start(prog));
  CHECK(ps_ui_progress_stop(prog));
  CHECK_FALSE(ps_ui_progress_set_value(0, 10.0));
  CHECK_FALSE(ps_ui_progress_start(0));
  CHECK_FALSE(ps_ui_progress_stop(0));

  // Fluid Auto Layout containers
  CHECK(ps_ui_pane_split_create(999999, true) == 0);
  const uint64_t split = ps_ui_pane_split_create(window, true);
  REQUIRE(split != 0);
  CHECK(ps_ui_pane_split_add_pane(0, 180, 220, 260, true) == 0);
  CHECK(ps_ui_pane_split_add_pane(split, -1, 220, 260, true) == 0);
  const uint64_t leftPane = ps_ui_pane_split_add_pane(split, 180, 220, 260, true);
  const uint64_t rightPane = ps_ui_pane_split_add_pane(split, 320, 480, 250, false);
  REQUIRE(leftPane != 0);
  REQUIRE(rightPane != 0);

  CHECK(ps_ui_vstack_create(999999, 8, 12) == 0);
  CHECK(ps_ui_vstack_create(leftPane, -1, 12) == 0);
  const uint64_t vstack = ps_ui_vstack_create(leftPane, 8, 12);
  const uint64_t hstack = ps_ui_hstack_create(vstack, 6, 0);
  const uint64_t spacer = ps_ui_spacer_create(hstack);
  const uint64_t divider = ps_ui_divider_create(vstack, false);
  const uint64_t scroll = ps_ui_scroll_view_create(rightPane);
  REQUIRE(vstack != 0);
  REQUIRE(hstack != 0);
  REQUIRE(spacer != 0);
  REQUIRE(divider != 0);
  REQUIRE(scroll != 0);

  const uint64_t lbl = ps_ui_label_create("Workspaces");
  const uint64_t btn = ps_ui_button_create("Create");
  REQUIRE(lbl != 0);
  REQUIRE(btn != 0);
  CHECK(ps_ui_container_add(hstack, lbl));
  CHECK(ps_ui_container_add(hstack, btn));
  CHECK_FALSE(ps_ui_container_add(hstack, lbl)); // already parented
  CHECK_FALSE(ps_ui_container_add(0, lbl));

  // RichList
  CHECK(ps_ui_rich_list_create(999999, 0) == 0);
  CHECK(ps_ui_rich_list_create(vstack, -1) == 0);
  CHECK(ps_ui_rich_list_create(vstack, 3) == 0);
  const uint64_t rl = ps_ui_rich_list_create(vstack, PS_UI_RICH_LIST_WORKSPACE_2LINE);
  REQUIRE(rl != 0);
  CHECK(ps_ui_rich_list_add_item(rl, "ws-1", "pvs", "main", "/src/pvs", "4.2 GB", "#22D3EE"));
  CHECK(ps_ui_rich_list_add_tree_item(
      rl, "ws-1-child", 1, true, true, "subagent-1", "worker", "/src/pvs", "running", "#10B981"));
  CHECK(ps_ui_rich_list_add_tree_item(rl, "ws-1-leaf", 25, false, false, "leaf", nullptr, nullptr, nullptr, nullptr));
  CHECK(ps_ui_rich_list_add_tree_item(rl, "ws-neg", -3, false, false, "root-clamped", "", "", "", ""));
  CHECK_FALSE(ps_ui_rich_list_add_tree_item(0, "bad", 0, false, false, "Title", "", "", "", ""));
  CHECK_FALSE(ps_ui_rich_list_add_tree_item(table, "bad", 0, false, false, "Title", "", "", "", ""));
  CHECK_FALSE(ps_ui_rich_list_add_tree_item(rl, nullptr, 0, false, false, "Title", "", "", "", ""));
  CHECK_FALSE(ps_ui_rich_list_add_tree_item(rl, "bad", 0, false, false, nullptr, "", "", "", ""));
  CHECK(ps_ui_rich_list_set_selected_id(rl, "ws-1-child"));
  CHECK(std::string(ps_ui_rich_list_selected_id(rl)) == "ws-1-child");
  CHECK(ps_ui_rich_list_set_selected_id(rl, "ws-1"));
  CHECK(std::string(ps_ui_rich_list_selected_id(rl)) == "ws-1");
  CHECK_FALSE(ps_ui_rich_list_set_selected_id(rl, "missing"));
  CHECK(ps_ui_rich_list_set_selected_id(rl, ""));
  CHECK(std::string(ps_ui_rich_list_selected_id(rl)).empty());
  CHECK(ps_ui_rich_list_set_context_menu(rl, "open\tOpen\x1F-\x1F-\t-\x1F" "del\tDelete"));
  CHECK(ps_ui_rich_list_clear(rl));
  CHECK_FALSE(ps_ui_rich_list_clear(0));

  // SegmentedBar
  CHECK(ps_ui_segmented_bar_create(vstack, 0) == 0);
  CHECK(ps_ui_segmented_bar_create(999999, 10) == 0);
  const uint64_t sbar = ps_ui_segmented_bar_create(vstack, 10);
  REQUIRE(sbar != 0);
  CHECK(ps_ui_segmented_bar_set_segments(sbar, "42.5\t#22D3EE\tActive: 4.2 GB\x1F" "12.0\t#F59E0B\tCache"));
  CHECK_FALSE(ps_ui_segmented_bar_set_segments(0, "1\t#FFFFFF\tA"));

  // Control styling, visibility & TextArea
  CHECK(ps_ui_label_set_style(lbl, PS_UI_LABEL_TITLE));
  CHECK_FALSE(ps_ui_label_set_style(lbl, 99));
  CHECK(ps_ui_label_set_color(lbl, "#22D3EE"));
  CHECK(ps_ui_label_set_color(lbl, ""));
  CHECK_FALSE(ps_ui_label_set_color(lbl, "not-a-hex"));
  CHECK(ps_ui_button_set_style(btn, PS_UI_BUTTON_PRIMARY_ACCENT));
  CHECK_FALSE(ps_ui_button_set_style(btn, 99));
  CHECK(ps_ui_widget_set_tooltip(btn, "Create new workspace"));
  CHECK(ps_ui_widget_set_visible(btn, false));
  CHECK(ps_ui_widget_set_enabled(btn, false));
  CHECK_FALSE(ps_ui_widget_set_visible(0, true));
  CHECK_FALSE(ps_ui_widget_set_enabled(0, true));

  CHECK(ps_ui_text_area_create(scroll, "Notes", "hello", 0) == 0);
  const uint64_t area = ps_ui_text_area_create(scroll, "Notes", "hello", 100);
  REQUIRE(area != 0);
  CHECK(std::string(ps_ui_text_area_get_text(area)) == "hello");
  CHECK(ps_ui_text_area_set_text(area, "line1\nline2"));
  CHECK(std::string(ps_ui_text_area_get_text(area)) == "line1\nline2");
  CHECK_FALSE(ps_ui_text_area_set_text(0, "x"));

  // DatePicker
  CHECK(ps_ui_date_picker_create(999999, "2024-02-29", true) == 0);
  const uint64_t picker = ps_ui_date_picker_create(0, "2024-02-29", true);
  REQUIRE(picker != 0);
  CHECK(std::string(ps_ui_date_picker_get_date(picker)) == "2024-02-29");
  CHECK(ps_ui_container_add(vstack, picker));
  CHECK(ps_ui_date_picker_set_date(picker, "2026-12-15"));
  CHECK(std::string(ps_ui_date_picker_get_date(picker)) == "2026-12-15");
  CHECK_FALSE(ps_ui_date_picker_set_date(picker, "2025-02-29"));
  CHECK_FALSE(ps_ui_date_picker_set_date(picker, "not-a-date"));
  CHECK_FALSE(ps_ui_date_picker_set_date(picker, nullptr));
  CHECK(std::string(ps_ui_date_picker_get_date(picker)) == "2026-12-15");
  CHECK_FALSE(ps_ui_date_picker_set_date(0, "2024-01-01"));
  CHECK(std::string(ps_ui_date_picker_get_date(0)).empty());
  CHECK(ps_ui_widget_set_tooltip(picker, "Pick date"));
  CHECK(ps_ui_widget_set_visible(picker, true));
  CHECK(ps_ui_widget_set_enabled(picker, false));

  // TextView editable toggle
  const uint64_t tv = ps_ui_text_view_create();
  REQUIRE(tv != 0);
  CHECK(ps_ui_text_view_is_editable(tv));
  CHECK(ps_ui_text_view_set_text(tv, "diff --git a/foo b/foo\n+added line\n"));
  CHECK(ps_ui_text_view_set_editable(tv, false));
  CHECK_FALSE(ps_ui_text_view_is_editable(tv));
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));
  CHECK(ps_ui_text_view_set_editable(tv, true));
  CHECK(ps_ui_text_view_is_editable(tv));
  CHECK_FALSE(ps_ui_text_view_set_editable(0, false));
  CHECK_FALSE(ps_ui_text_view_is_editable(0));

  // Embedding TextView and FolderTree inside Pane / VStack and swapping root views + toolbars
  const uint64_t rootA = ps_ui_pane_split_create(0, true);
  const uint64_t rootB = ps_ui_pane_split_create(0, true);
  const uint64_t paneA = ps_ui_pane_split_add_pane(rootA, 200, 300, 250, false);
  const uint64_t paneB = ps_ui_pane_split_add_pane(rootB, 200, 300, 250, false);
  const uint64_t stackB = ps_ui_vstack_create(paneB, 0, 0);
  REQUIRE(rootA != 0);
  REQUIRE(rootB != 0);
  REQUIRE(paneA != 0);
  REQUIRE(paneB != 0);
  REQUIRE(stackB != 0);

  CHECK(ps_ui_container_add(stackB, tv));
  CHECK_FALSE(ps_ui_container_add(paneA, tv)); // already parented
  CHECK_FALSE(ps_ui_window_set_content(window, tv)); // embedded in container

  if (ps_ui_supports(PS_UI_FEATURE_FOLDER_TREE)) {
    const uint64_t tree = ps_ui_tree_create();
    REQUIRE(tree != 0);
    CHECK(ps_ui_container_add(paneA, tree));
    CHECK_FALSE(ps_ui_container_add(paneB, tree)); // already parented
  }

  CHECK(ps_ui_window_set_content(window, rootA));
  CHECK(ps_ui_window_content(window) == rootA);
  CHECK_FALSE(ps_ui_window_set_content(sheet, rootA)); // held by window
  CHECK(ps_ui_window_set_content(window, rootB));
  CHECK(ps_ui_window_content(window) == rootB);
  CHECK(ps_ui_window_set_content(window, rootA));
  CHECK(ps_ui_window_content(window) == rootA);

  const uint64_t tbA = ps_ui_toolbar_create();
  const uint64_t tbB = ps_ui_toolbar_create();
  REQUIRE(tbA != 0);
  REQUIRE(tbB != 0);
  CHECK(ps_ui_toolbar_add_button(tbA, "Dash", "square.grid.2x2", 1));
  CHECK(ps_ui_toolbar_add_button(tbB, "Diff", "doc.text", 2));
  CHECK(ps_ui_window_set_toolbar(window, tbA));
  CHECK(ps_ui_window_set_toolbar(window, tbB));
  CHECK(ps_ui_window_set_toolbar(window, tbA));
}

// ps_ui_post_progress, ps_ui_event_progress_*, ps_ui_progress_*_cancel
TEST_CASE("contract: progress bridge and cancellation enforce opId and thread rules") {
  ContractApp app;
  CHECK(ps_ui_event_progress_percent() == 0);
  CHECK_FALSE(ps_ui_event_progress_done());
  CHECK_FALSE(ps_ui_event_progress_ok());

  CHECK_FALSE(ps_ui_post_progress(0, 0, 10, "bad", false, true));
  CHECK_FALSE(ps_ui_progress_reset_cancel(0));
  CHECK_FALSE(ps_ui_progress_request_cancel(0));
  CHECK_FALSE(ps_ui_progress_is_cancelled(0));

  CHECK(ps_ui_progress_reset_cancel(7));
  CHECK_FALSE(ps_ui_progress_is_cancelled(7));
  CHECK(ps_ui_progress_request_cancel(7));
  CHECK(ps_ui_progress_is_cancelled(7));
  CHECK(ps_ui_progress_reset_cancel(7));
  CHECK_FALSE(ps_ui_progress_is_cancelled(7));

  bool postedOffThread = false;
  bool resetOffThread = false;
  bool requestOffThread = false;
  bool cancelledOffThread = false;
  CHECK(app.backend.callFromSecondThread([&] {
    resetOffThread = ps_ui_progress_reset_cancel(11);
    requestOffThread = ps_ui_progress_request_cancel(11);
    cancelledOffThread = ps_ui_progress_is_cancelled(11);
    postedOffThread = ps_ui_post_progress(11, 1, 40, "worker", false, true);
    ps_ui_wake();
  }).empty());
  CHECK(resetOffThread);
  CHECK(requestOffThread);
  CHECK(cancelledOffThread);
  CHECK(postedOffThread);
  CHECK(ps_ui_progress_is_cancelled(11));

  CHECK(app.backend.callFromSecondThread([] { (void)ps_ui_event_progress_percent(); }) ==
        "ui call off the main thread: ps_ui_event_progress_percent");
  CHECK(app.backend.callFromSecondThread([] { (void)ps_ui_event_progress_done(); }) ==
        "ui call off the main thread: ps_ui_event_progress_done");
  CHECK(app.backend.callFromSecondThread([] { (void)ps_ui_event_progress_ok(); }) ==
        "ui call off the main thread: ps_ui_event_progress_ok");
}

// ps_ui_tab_bar_*, ps_ui_slot_*, ps_ui_text_view_destroy
TEST_CASE("contract: tab bar, slot container, and text view destruction validate handles and state") {
  ContractApp app;
  const uint64_t win = ps_ui_window_create("Editor", 800, 600);
  const uint64_t rootStack = ps_ui_vstack_create(win, 0, 0);
  REQUIRE(win != 0);
  REQUIRE(rootStack != 0);

  // TabBar contract
  CHECK(ps_ui_tab_bar_create(999999) == 0);
  const uint64_t bar = ps_ui_tab_bar_create(rootStack);
  REQUIRE(bar != 0);
  CHECK(std::string(ps_ui_tab_bar_selected_id(bar)).empty());
  CHECK(std::string(ps_ui_tab_bar_selected_id(0)).empty());
  CHECK_FALSE(ps_ui_tab_bar_clear(0));
  CHECK_FALSE(ps_ui_tab_bar_add_tab(0, "t1", "main.prime", "src/main.prime", false));
  CHECK_FALSE(ps_ui_tab_bar_add_tab(bar, nullptr, "main.prime", "", false));
  CHECK_FALSE(ps_ui_tab_bar_add_tab(bar, "", "main.prime", "", false));
  CHECK_FALSE(ps_ui_tab_bar_add_tab(bar, "t1", nullptr, "", false));

  CHECK(ps_ui_tab_bar_add_tab(bar, "t1", "main.prime", "src/main.prime", false));
  CHECK_FALSE(ps_ui_tab_bar_add_tab(bar, "t1", "dup.prime", "", false)); // duplicate tabId rejected
  CHECK(ps_ui_tab_bar_add_tab(bar, "t2", "ui.prime", nullptr, true));

  CHECK(ps_ui_tab_bar_set_selected_id(bar, "t1"));
  CHECK(std::string(ps_ui_tab_bar_selected_id(bar)) == "t1");
  CHECK_FALSE(ps_ui_tab_bar_set_selected_id(bar, "missing"));
  CHECK_FALSE(ps_ui_tab_bar_set_selected_id(bar, nullptr));
  CHECK(std::string(ps_ui_tab_bar_selected_id(bar)) == "t1");
  CHECK(ps_ui_tab_bar_set_selected_id(bar, ""));
  CHECK(std::string(ps_ui_tab_bar_selected_id(bar)).empty());
  CHECK(ps_ui_tab_bar_set_selected_id(bar, "t2"));
  CHECK(std::string(ps_ui_tab_bar_selected_id(bar)) == "t2");

  CHECK(ps_ui_tab_bar_set_tab_dirty(bar, "t1", true));
  CHECK(ps_ui_tab_bar_set_tab_dirty(bar, "t2", false));
  CHECK_FALSE(ps_ui_tab_bar_set_tab_dirty(bar, "missing", true));
  CHECK_FALSE(ps_ui_tab_bar_set_tab_dirty(bar, "", true));
  CHECK_FALSE(ps_ui_tab_bar_set_tab_dirty(0, "t1", true));

  CHECK(ps_ui_tab_bar_set_context_menu(bar, "close\tClose\x1F-\x1F-\t-\x1F" "close_others\tClose Others"));
  CHECK(ps_ui_tab_bar_set_context_menu(bar, ""));
  CHECK_FALSE(ps_ui_tab_bar_set_context_menu(bar, nullptr));
  CHECK_FALSE(ps_ui_tab_bar_set_context_menu(0, ""));

  CHECK(ps_ui_tab_bar_clear(bar));
  CHECK(std::string(ps_ui_tab_bar_selected_id(bar)).empty());

  // Slot + TextView swap & destroy contract
  CHECK(ps_ui_slot_create(999999) == 0);
  const uint64_t slot = ps_ui_slot_create(rootStack);
  REQUIRE(slot != 0);
  CHECK_FALSE(ps_ui_slot_set_content(0, 0));
  CHECK_FALSE(ps_ui_slot_set_content(slot, slot));
  CHECK_FALSE(ps_ui_slot_set_content(slot, rootStack)); // ancestor cycle rejected
  CHECK_FALSE(ps_ui_slot_set_content(slot, bar));       // held by non-slot parent rootStack

  const uint64_t tvA = ps_ui_text_view_create();
  const uint64_t tvB = ps_ui_text_view_create();
  const uint64_t emptyPlaceholder = ps_ui_label_create("No open editors");
  REQUIRE(tvA != 0);
  REQUIRE(tvB != 0);
  REQUIRE(emptyPlaceholder != 0);

  CHECK(ps_ui_text_view_set_text(tvA, "alpha"));
  CHECK(ps_ui_text_view_set_text(tvB, "beta"));

  CHECK(ps_ui_slot_set_content(slot, emptyPlaceholder));
  CHECK(ps_ui_slot_set_content(slot, emptyPlaceholder)); // no-op with same child
  CHECK_FALSE(ps_ui_container_add(rootStack, emptyPlaceholder)); // currently mounted in slot
  CHECK(ps_ui_slot_set_content(slot, tvA));
  CHECK(ps_ui_slot_set_content(slot, tvA)); // no-op with same TextView
  CHECK_FALSE(ps_ui_window_set_content(win, tvA)); // currently mounted in slot

  // Swap to tvB, then back to tvA, then detach with 0, then re-mount emptyPlaceholder
  CHECK(ps_ui_slot_set_content(slot, tvB));
  CHECK(std::string(ps_ui_text_view_get_text(tvA)) == "alpha");
  CHECK(std::string(ps_ui_text_view_get_text(tvB)) == "beta");
  CHECK(ps_ui_slot_set_content(slot, tvA));
  CHECK(ps_ui_slot_set_content(slot, 0));
  CHECK(ps_ui_slot_set_content(slot, tvA)); // detached tvA can be re-mounted
  CHECK(ps_ui_slot_set_content(slot, emptyPlaceholder)); // detached placeholder can be re-mounted

  // Destroy unmounted tvB and mounted tvA
  CHECK_FALSE(ps_ui_text_view_destroy(0));
  CHECK_FALSE(ps_ui_text_view_destroy(bar)); // non-text-view handle rejected
  CHECK(ps_ui_text_view_destroy(tvB));
  CHECK_FALSE(ps_ui_text_view_destroy(tvB)); // double destroy rejected
  CHECK(std::string(ps_ui_text_view_get_text(tvB)).empty());
  CHECK_FALSE(ps_ui_text_view_set_text(tvB, "gone"));

  CHECK(ps_ui_slot_set_content(slot, tvA));
  CHECK(ps_ui_text_view_destroy(tvA)); // destroying while mounted in slot detaches cleanly
  CHECK_FALSE(ps_ui_slot_set_content(slot, tvA));
  CHECK(ps_ui_slot_set_content(slot, emptyPlaceholder));
}

// ps_ui_terminal_*, ps_ui_widget_focus, ps_ui_widget_set_visible on PaneSplit panes
TEST_CASE("contract: interactive terminal, widget focus, and collapsible split panes validate handles and threads") {
  ContractApp app;
  const uint64_t win = ps_ui_window_create("IDE", 1024, 720);
  const uint64_t split = ps_ui_pane_split_create(win, false);
  const uint64_t editorPane = ps_ui_pane_split_add_pane(split, 200, 480, 240, false);
  const uint64_t termPane = ps_ui_pane_split_add_pane(split, 120, 220, 260, false);
  REQUIRE(win != 0);
  REQUIRE(split != 0);
  REQUIRE(editorPane != 0);
  REQUIRE(termPane != 0);

  // Collapsible Pane visibility toggles cleanly.
  CHECK(ps_ui_widget_set_visible(termPane, false));
  CHECK(ps_ui_widget_set_visible(termPane, true));
  CHECK(ps_ui_widget_set_visible(termPane, false));
  CHECK_FALSE(ps_ui_widget_set_visible(0, false));
  CHECK_FALSE(ps_ui_widget_set_visible(win, false));

  // Terminal creation & mounting in container or Slot.
  CHECK(ps_ui_terminal_create(999999) == 0);
  const uint64_t term = ps_ui_terminal_create(0);
  REQUIRE(term != 0);
  const uint64_t editorSlot = ps_ui_slot_create(editorPane);
  const uint64_t tv = ps_ui_text_view_create();
  REQUIRE(editorSlot != 0);
  REQUIRE(tv != 0);
  CHECK(ps_ui_slot_set_content(editorSlot, tv));

  // Unparented terminal can be mounted in a Slot, detached, and then added to termPane via ps_ui_container_add.
  const uint64_t termSlot = ps_ui_slot_create(termPane);
  REQUIRE(termSlot != 0);
  CHECK(ps_ui_slot_set_content(termSlot, term));
  CHECK_FALSE(ps_ui_container_add(termPane, term)); // currently mounted in termSlot
  CHECK(ps_ui_slot_set_content(termSlot, 0));

  const uint64_t termB = ps_ui_terminal_create(0);
  REQUIRE(termB != 0);
  CHECK(ps_ui_container_add(termPane, termB));
  CHECK_FALSE(ps_ui_container_add(editorPane, termB)); // already held
  CHECK(ps_ui_slot_set_content(termSlot, term));

  // Focus validation across TextView, Slot, Terminal, FolderTree, and invalid handles.
  CHECK_FALSE(ps_ui_widget_focus(0));
  CHECK_FALSE(ps_ui_widget_focus(999999));
  CHECK_FALSE(ps_ui_widget_focus(win));
  CHECK(ps_ui_widget_focus(tv));
  CHECK(ps_ui_widget_focus(editorSlot));
  CHECK(ps_ui_widget_focus(term));
  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(tree != 0);
  CHECK(ps_ui_widget_focus(tree));

  // Terminal lifecycle before/during/after start & stop.
  CHECK_FALSE(ps_ui_terminal_is_running(0));
  CHECK_FALSE(ps_ui_terminal_is_running(tv));
  CHECK_FALSE(ps_ui_terminal_is_running(term));
  CHECK(std::string(ps_ui_terminal_get_text(0)).empty());
  CHECK(std::string(ps_ui_terminal_get_text(term)).empty());
  CHECK_FALSE(ps_ui_terminal_write(term, "echo hi\n")); // not running yet
  CHECK_FALSE(ps_ui_terminal_stop(term));               // not running yet
  CHECK(ps_ui_terminal_clear(term));
  CHECK_FALSE(ps_ui_terminal_clear(0));
  CHECK_FALSE(ps_ui_terminal_clear(tv));

  CHECK_FALSE(ps_ui_terminal_start(0, "", "", ""));
  CHECK_FALSE(ps_ui_terminal_start(tv, "", "", ""));
  CHECK_FALSE(ps_ui_terminal_start_ex(0, "/bin/sh", "", "", ""));
  CHECK_FALSE(ps_ui_terminal_start_ex(tv, "/bin/sh", "", "", ""));
  CHECK(ps_ui_terminal_start(term, "/bin/sh", "", "FOO=bar\x1F" "BAZ=1"));
  CHECK(ps_ui_terminal_is_running(term));
  CHECK(ps_ui_terminal_start_ex(
      term, "/bin/sh", "-c\x1F" "echo \"$1\"\x1F" "_\x1F" "hello", "", "FOO=bar\x1F" "BAZ=1"));
  CHECK(ps_ui_terminal_is_running(term));
  CHECK_FALSE(ps_ui_terminal_write(term, nullptr));
  CHECK(ps_ui_terminal_write(term, "echo ready\n"));
  CHECK(ps_ui_terminal_clear(term));
  CHECK(ps_ui_terminal_stop(term));
  CHECK_FALSE(ps_ui_terminal_is_running(term));
  CHECK_FALSE(ps_ui_terminal_stop(term)); // second stop returns false
  CHECK_FALSE(ps_ui_terminal_write(term, "after stop\n"));

  // Off-thread calls fault cleanly.
  CHECK(app.backend.callFromSecondThread([term] { (void)ps_ui_widget_focus(term); }) ==
        "ui call off the main thread: ps_ui_widget_focus");
  CHECK(app.backend.callFromSecondThread([term] { (void)ps_ui_terminal_start_ex(term, "", "", "", ""); }) ==
        "ui call off the main thread: ps_ui_terminal_start_ex");
  CHECK(app.backend.callFromSecondThread([term] { (void)ps_ui_terminal_is_running(term); }) ==
        "ui call off the main thread: ps_ui_terminal_is_running");
  CHECK(app.backend.callFromSecondThread([term] { (void)ps_ui_terminal_get_text(term); }) ==
        "ui call off the main thread: ps_ui_terminal_get_text");

  // Destruction detaches from Slot / container and invalidates handle.
  CHECK_FALSE(ps_ui_terminal_destroy(0));
  CHECK_FALSE(ps_ui_terminal_destroy(tv));
  CHECK(ps_ui_terminal_start(term, "", "", ""));
  CHECK(ps_ui_terminal_destroy(term));
  CHECK_FALSE(ps_ui_terminal_destroy(term));
  CHECK_FALSE(ps_ui_terminal_is_running(term));
  CHECK_FALSE(ps_ui_widget_focus(term));
  CHECK(ps_ui_terminal_destroy(termB));
}

TEST_CASE("contract: terminal idle telemetry, coalesced timer, TextView selection/find/replace, and embedded gutter marks") {
  ContractBackend backend;
  backend.setUp();
  // Before ps_ui_init, every new call fails safely without aborting.
  CHECK_FALSE(ps_ui_timer_set(100, 500));
  CHECK(ps_ui_terminal_idle_ms(1) == -1);
  CHECK(std::string(ps_ui_text_view_selected_text(1)).empty());
  CHECK(ps_ui_text_view_selection_end_line(1) == 0);
  CHECK(ps_ui_text_view_find(1, "x", true, true, true) == 0);
  CHECK(ps_ui_text_view_replace_text(1, "x", "y", true, false) == 0);
  CHECK_FALSE(ps_ui_text_view_set_line_annotation(1, 1, "blame"));
  CHECK_FALSE(ps_ui_rich_list_add_tree_item(1, "id", 1, true, false, "title", "", "", "", ""));
  CHECK(ps_ui_text_view_cursor_column(1) == 0);
  CHECK_FALSE(ps_ui_text_view_goto_position(1, 1, 1));
  CHECK_FALSE(ps_ui_text_view_set_diagnostics(1, ""));
  CHECK(ps_ui_lsp_start("/usr/bin/clangd", "", "", "") == 0);
  CHECK_FALSE(ps_ui_lsp_stop(1));
  CHECK_FALSE(ps_ui_lsp_is_running(1));
  CHECK_FALSE(ps_ui_lsp_did_open(1, "/a.cpp", "cpp", ""));
  CHECK_FALSE(ps_ui_lsp_did_change(1, "/a.cpp", ""));
  CHECK_FALSE(ps_ui_lsp_did_save(1, "/a.cpp"));
  CHECK_FALSE(ps_ui_lsp_did_close(1, "/a.cpp"));
  CHECK(ps_ui_lsp_request_definition(1, "/a.cpp", 1, 1) == 0);
  CHECK(ps_ui_lsp_request_hover(1, "/a.cpp", 1, 1) == 0);

  REQUIRE(ps_ui_init("ContractSearchTimer"));

  const uint64_t win = ps_ui_window_create("Studio", 1024, 720);
  const uint64_t split = ps_ui_pane_split_create(win, true);
  const uint64_t leftPane = ps_ui_pane_split_add_pane(split, 180, 300, 250, false);
  const uint64_t rightPane = ps_ui_pane_split_add_pane(split, 240, 700, 240, false);
  const uint64_t vstack = ps_ui_vstack_create(rightPane, 0, 0);
  const uint64_t slot = ps_ui_slot_create(vstack);
  const uint64_t tv = ps_ui_text_view_create();
  const uint64_t tvPane = ps_ui_text_view_create();
  const uint64_t term = ps_ui_terminal_create(0);
  REQUIRE(win != 0);
  REQUIRE(slot != 0);
  REQUIRE(tv != 0);
  REQUIRE(tvPane != 0);
  REQUIRE(term != 0);
  CHECK(ps_ui_slot_set_content(slot, tv));
  CHECK(ps_ui_container_add(leftPane, tvPane));

  // Embedded TextView gutter marks inside Slot/VStack and Pane work and report window handle on gutter click.
  CHECK(ps_ui_text_view_set_text(tv, "one\ntwo\nthree\nfour"));
  CHECK(ps_ui_text_view_set_line_numbers(tv, true));
  CHECK(ps_ui_text_view_set_gutter_marks(tv, "2,4"));
  CHECK_FALSE(ps_ui_text_view_set_gutter_marks(tv, nullptr));
  CHECK_FALSE(ps_ui_text_view_set_gutter_marks(tv, "2;4"));
  CHECK(headless::gutterMarks(tv) == "2,4");
  CHECK(ps_ui_text_view_set_line_numbers(tvPane, true));
  CHECK(ps_ui_text_view_set_gutter_marks(tvPane, "1,3"));
  CHECK(headless::gutterMarks(tvPane) == "1,3");
  headless::pushGutterClick(tv, 2);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_GUTTER_CLICKED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tv);
  CHECK(ps_ui_event_command() == 2);

  // Embedded TextView selection watch reports window and widget handles, and virtual line annotations do not mutate text/modified.
  CHECK(ps_ui_text_view_watch_selection(tv, true));
  CHECK(ps_ui_text_view_watch_selection(tvPane, true));
  headless::pushSelectText(tv, 4, 7);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_SELECTION_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tv);
  CHECK(ps_ui_text_view_watch_selection(tv, false));
  CHECK_FALSE(ps_ui_text_view_set_line_annotation(0, 2, "blame"));
  CHECK_FALSE(ps_ui_text_view_set_line_annotation(slot, 2, "blame"));
  CHECK(ps_ui_text_view_set_line_annotation(tv, 2, "chrgre01, 2m ago • Fix edge"));
  CHECK(ps_ui_text_view_set_line_annotation(tv, 2, "chrgre01, 2m ago • Fix edge")); // idempotent no-op
  CHECK(headless::textViewAnnotationLine(tv) == 2);
  CHECK(headless::textViewAnnotationText(tv) == "chrgre01, 2m ago • Fix edge");
  CHECK(std::string(ps_ui_text_view_get_text(tv)) == "one\ntwo\nthree\nfour");
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "two");
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));
  CHECK(ps_ui_text_view_set_line_annotation(tv, 0, "ignored"));
  CHECK(headless::textViewAnnotationLine(tv) == 0);
  CHECK(headless::textViewAnnotationText(tv).empty());
  CHECK(ps_ui_text_view_set_line_annotation(tv, 3, "author • commit"));
  CHECK(ps_ui_text_view_set_line_annotation(tv, 3, ""));
  CHECK(headless::textViewAnnotationLine(tv) == 0);
  CHECK(ps_ui_text_view_set_line_annotation(tv, 1, "author • commit"));
  CHECK(ps_ui_text_view_set_line_annotation(tv, 1, nullptr));
  CHECK(headless::textViewAnnotationLine(tv) == 0);
  const uint64_t tempTv = ps_ui_text_view_create();
  REQUIRE(tempTv != 0);
  CHECK(ps_ui_text_view_set_line_annotation(tempTv, 1, "ephemeral blame"));
  CHECK(headless::textViewAnnotationLine(tempTv) == 1);
  CHECK(ps_ui_text_view_destroy(tempTv));
  CHECK(headless::textViewAnnotationLine(tempTv) == 0);
  CHECK(headless::textViewAnnotationText(tempTv).empty());

  // Terminal idle telemetry returns -1 when invalid/stopped and >= 0 while running.
  CHECK(ps_ui_terminal_idle_ms(0) == -1);
  CHECK(ps_ui_terminal_idle_ms(tv) == -1);
  CHECK(ps_ui_terminal_idle_ms(term) == -1);
  CHECK(ps_ui_terminal_start(term, "/bin/sh", "", ""));
  CHECK(ps_ui_terminal_idle_ms(term) >= 0);
  headless::advanceTerminalIdleMs(term, 3500);
  CHECK(ps_ui_terminal_idle_ms(term) >= 3500);
  headless::feedTerminalOutput(term, "ready\r\n");
  CHECK(ps_ui_terminal_idle_ms(term) < 1000);
  CHECK(ps_ui_terminal_stop(term));
  CHECK(ps_ui_terminal_idle_ms(term) == -1);

  // Timer clamping (>= 50ms), coalescing, and cancellation.
  CHECK(ps_ui_timer_set(10, 901));
  CHECK(headless::timerIntervalMs() == 50);
  CHECK(headless::timerCommandId() == 901);
  CHECK(headless::fireTimerTick());
  CHECK_FALSE(headless::fireTimerTick()); // coalesced while 901 is unconsumed
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 901);
  CHECK(ps_ui_timer_set(0, 901));
  CHECK(headless::timerIntervalMs() == 0);
  CHECK_FALSE(headless::fireTimerTick());

  // Selection inspection, find, and undoable replace validation.
  CHECK(std::string(ps_ui_text_view_selected_text(0)).empty());
  CHECK(ps_ui_text_view_selection_end_line(0) == 0);
  CHECK(ps_ui_text_view_find(0, "two", true, true, true) == 0);
  CHECK(ps_ui_text_view_find(tv, "", true, true, true) == 0);
  CHECK(ps_ui_text_view_find(tv, nullptr, true, true, true) == 0);
  CHECK(ps_ui_text_view_find(tv, "TWO", true, true, true) == 0);
  CHECK(ps_ui_text_view_find(tv, "TWO", true, false, true) == 2);
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "two");
  CHECK(ps_ui_text_view_cursor_line(tv) == 2);
  CHECK(ps_ui_text_view_selection_end_line(tv) == 2);
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));

  // Read-only view rejects replace_text without modifying text.
  CHECK(ps_ui_text_view_set_editable(tv, false));
  CHECK(ps_ui_text_view_replace_text(tv, "two", "TWO", false, false) == 0);
  CHECK(ps_ui_text_view_replace_text(tv, "two", "TWO", false, true) == 0);
  CHECK(std::string(ps_ui_text_view_get_text(tv)) == "one\ntwo\nthree\nfour");
  CHECK(ps_ui_text_view_set_editable(tv, true));
  CHECK(ps_ui_text_view_replace_text(tv, "", "x", true, false) == 0);
  CHECK(ps_ui_text_view_replace_text(tv, "two", nullptr, true, false) == 0);

  // Off-thread fault checks for all 6 new ABI entry points.
  CHECK(backend.callFromSecondThread([] { (void)ps_ui_timer_set(100, 1); }) ==
        "ui call off the main thread: ps_ui_timer_set");
  CHECK(backend.callFromSecondThread([term] { (void)ps_ui_terminal_idle_ms(term); }) ==
        "ui call off the main thread: ps_ui_terminal_idle_ms");
  CHECK(backend.callFromSecondThread([tv] { (void)ps_ui_text_view_selected_text(tv); }) ==
        "ui call off the main thread: ps_ui_text_view_selected_text");
  CHECK(backend.callFromSecondThread([tv] { (void)ps_ui_text_view_selection_end_line(tv); }) ==
        "ui call off the main thread: ps_ui_text_view_selection_end_line");
  CHECK(backend.callFromSecondThread([tv] { (void)ps_ui_text_view_find(tv, "a", true, true, true); }) ==
        "ui call off the main thread: ps_ui_text_view_find");
  CHECK(backend.callFromSecondThread(
            [tv] { (void)ps_ui_text_view_replace_text(tv, "a", "b", true, false); }) ==
        "ui call off the main thread: ps_ui_text_view_replace_text");
  CHECK(backend.callFromSecondThread(
            [tv] { (void)ps_ui_text_view_set_line_annotation(tv, 1, "hint"); }) ==
        "ui call off the main thread: ps_ui_text_view_set_line_annotation");
  const uint64_t rl = ps_ui_rich_list_create(vstack, PS_UI_RICH_LIST_SIDEBAR_COMPACT);
  REQUIRE(rl != 0);
  CHECK(backend.callFromSecondThread(
            [rl] { (void)ps_ui_rich_list_add_tree_item(rl, "n1", 1, true, false, "Node", "", "", "", ""); }) ==
        "ui call off the main thread: ps_ui_rich_list_add_tree_item");

  // ps_ui_quit cancels active timer cleanly.
  CHECK(ps_ui_timer_set(120, 902));
  CHECK(headless::timerIntervalMs() == 120);
  ps_ui_quit();
  CHECK(headless::timerIntervalMs() == 0);
  CHECK_FALSE(ps_ui_timer_set(120, 902));
  backend.tearDown();
}

TEST_CASE("contract: cursor column, goto position, diagnostics, and LSP client lifecycle") {
  ContractBackend backend;
  backend.setUp();
  REQUIRE(ps_ui_init("ContractLsp"));

  const uint64_t tv = ps_ui_text_view_create();
  REQUIRE(tv != 0);
  CHECK(ps_ui_text_view_set_text(tv, "alpha\nbeta gamma\nδ"));
  CHECK(ps_ui_text_view_cursor_column(0) == 0);
  CHECK_FALSE(ps_ui_text_view_goto_position(0, 1, 1));
  CHECK_FALSE(ps_ui_text_view_goto_position(tv, 0, 1));
  CHECK_FALSE(ps_ui_text_view_goto_position(tv, 1, 0));
  CHECK(ps_ui_text_view_watch_selection(tv, true));
  CHECK(ps_ui_text_view_goto_position(tv, 2, 6));
  CHECK(ps_ui_text_view_cursor_line(tv) == 2);
  CHECK(ps_ui_text_view_cursor_column(tv) == 6);
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));
  // Inside 2-byte UTF-8 'δ' (line 3, col 2) is rejected.
  CHECK_FALSE(ps_ui_text_view_goto_position(tv, 3, 2));

  CHECK_FALSE(ps_ui_text_view_set_diagnostics(0, "1\t1\t3\t1\terr"));
  CHECK(ps_ui_text_view_set_diagnostics(tv, "2\t6\t11\t1\tunknown symbol\x1F" "1\t1\t5\t2\twarning"));
  CHECK(headless::textViewDiagnosticCount(tv) == 2);
  CHECK(ps_ui_text_view_highlight(tv, "demo.cpp"));
  CHECK(headless::textViewDiagnosticCount(tv) == 2);
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));
  CHECK(ps_ui_text_view_set_diagnostics(tv, ""));
  CHECK(headless::textViewDiagnosticCount(tv) == 0);

  const uint64_t lsp = ps_ui_lsp_start("", "--log=error", "/tmp", "FOO=bar");
  REQUIRE(lsp != 0);
  CHECK(ps_ui_lsp_is_running(lsp));
  CHECK(ps_ui_lsp_did_open(lsp, "/tmp/demo.cpp", "cpp", "int main() {}"));
  CHECK(headless::lspDocumentVersion(lsp, "/tmp/demo.cpp") == 1);
  CHECK(ps_ui_lsp_did_change(lsp, "/tmp/demo.cpp", "int main() { return 0; }"));
  CHECK(headless::lspDocumentVersion(lsp, "/tmp/demo.cpp") == 2);
  CHECK(ps_ui_lsp_did_save(lsp, "/tmp/demo.cpp"));
  const int32_t req1 = ps_ui_lsp_request_definition(lsp, "/tmp/demo.cpp", 1, 5);
  const int32_t req2 = ps_ui_lsp_request_hover(lsp, "/tmp/demo.cpp", 1, 5);
  CHECK(req1 == 1);
  CHECK(req2 == 2);
  CHECK(ps_ui_lsp_request_definition(lsp, "", 1, 1) == 0);
  CHECK(ps_ui_lsp_request_hover(lsp, "/tmp/demo.cpp", 0, 1) == 0);
  CHECK(ps_ui_lsp_did_close(lsp, "/tmp/demo.cpp"));
  CHECK(headless::lspDocumentVersion(lsp, "/tmp/demo.cpp") == 0);

  headless::pushLspDiagnostics(lsp, "/tmp/demo.cpp", "2\t6\t11\t1\tboom");
  headless::pushLspDefinition(lsp, req1, "/tmp/demo.cpp\t1\t5");
  headless::pushLspHover(lsp, req2, "int main()");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_LSP_DIAGNOSTICS);
  CHECK(ps_ui_event_widget() == lsp);
  CHECK(std::string(ps_ui_event_text()) == std::string("/tmp/demo.cpp\x1F" "2\t6\t11\t1\tboom"));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_LSP_DEFINITION);
  CHECK(ps_ui_event_command() == req1);
  CHECK(std::string(ps_ui_event_text()) == "/tmp/demo.cpp\t1\t5");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_LSP_HOVER);
  CHECK(ps_ui_event_command() == req2);
  CHECK(std::string(ps_ui_event_text()) == "int main()");

  CHECK(ps_ui_lsp_stop(lsp));
  CHECK_FALSE(ps_ui_lsp_is_running(lsp));
  CHECK(ps_ui_lsp_request_definition(lsp, "/tmp/demo.cpp", 1, 1) == 0);
  ps_ui_quit();
  backend.tearDown();
}

TEST_CASE("contract: button symbol, active toggle, semantic tint, and dropdown menu") {
  ContractBackend backend;
  backend.setUp();
  REQUIRE(ps_ui_init("ContractButtonExt"));

  const uint64_t btn = ps_ui_button_create("");
  const uint64_t label = ps_ui_label_create("Not a button");
  REQUIRE(btn != 0);
  REQUIRE(label != 0);

  CHECK_FALSE(ps_ui_button_set_symbol(0, "play.fill"));
  CHECK_FALSE(ps_ui_button_set_symbol(label, "play.fill"));
  CHECK(ps_ui_button_set_symbol(btn, "sidebar.left"));
  CHECK(headless::buttonSymbol(btn) == "sidebar.left");
  CHECK(ps_ui_button_set_symbol(btn, ""));
  CHECK(headless::buttonSymbol(btn).empty());
  CHECK(ps_ui_button_set_symbol(btn, "play.fill"));
  CHECK(headless::buttonSymbol(btn) == "play.fill");
  CHECK(ps_ui_button_set_symbol(btn, nullptr));
  CHECK(headless::buttonSymbol(btn).empty());

  CHECK_FALSE(ps_ui_button_set_active(0, true));
  CHECK_FALSE(ps_ui_button_set_active(label, true));
  CHECK_FALSE(headless::buttonActive(btn));
  CHECK(ps_ui_button_set_active(btn, true));
  CHECK(headless::buttonActive(btn));
  CHECK(ps_ui_button_set_active(btn, false));
  CHECK_FALSE(headless::buttonActive(btn));

  CHECK_FALSE(ps_ui_button_set_tint(0, "#EF4444"));
  CHECK_FALSE(ps_ui_button_set_tint(label, "#EF4444"));
  CHECK_FALSE(ps_ui_button_set_tint(btn, "red"));
  CHECK_FALSE(ps_ui_button_set_tint(btn, "#12345"));
  CHECK(ps_ui_button_set_tint(btn, "#EF4444"));
  CHECK(headless::buttonTint(btn) == "#EF4444");
  CHECK_FALSE(ps_ui_button_set_tint(btn, "invalid"));
  CHECK(headless::buttonTint(btn) == "#EF4444");
  CHECK(ps_ui_button_set_tint(btn, "#F59E0BCC"));
  CHECK(headless::buttonTint(btn) == "#F59E0BCC");
  CHECK(ps_ui_button_set_tint(btn, ""));
  CHECK(headless::buttonTint(btn).empty());
  CHECK(ps_ui_button_set_tint(btn, "#22C55E"));
  CHECK(ps_ui_button_set_tint(btn, nullptr));
  CHECK(headless::buttonTint(btn).empty());

  const uint64_t barMenu = ps_ui_menu_create("File");
  const uint64_t subMenu = ps_ui_menu_create("Recent");
  const uint64_t popupMenu = ps_ui_menu_create("Actions");
  REQUIRE(ps_ui_menu_bar_add(barMenu));
  REQUIRE(ps_ui_menu_add_submenu(barMenu, "Recent", subMenu));
  REQUIRE(ps_ui_menu_add_item(popupMenu, "Build", "", 42));

  CHECK_FALSE(ps_ui_button_set_menu(0, popupMenu));
  CHECK_FALSE(ps_ui_button_set_menu(label, popupMenu));
  CHECK_FALSE(ps_ui_button_set_menu(btn, 9999));
  CHECK_FALSE(ps_ui_button_set_menu(btn, barMenu));
  CHECK_FALSE(ps_ui_button_set_menu(btn, subMenu));
  CHECK(ps_ui_button_set_menu(btn, popupMenu));
  CHECK(headless::buttonMenu(btn) == popupMenu);

  // Clicking a button with an attached menu does not emit PS_UI_EVENT_CONTROL_CHANGED.
  headless::pushClickButton(btn);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  // Detaching the menu restores normal click events.
  CHECK(ps_ui_button_set_menu(btn, 0));
  CHECK(headless::buttonMenu(btn) == 0);
  headless::pushClickButton(btn);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_widget() == btn);

  ps_ui_quit();
  backend.tearDown();
  CHECK(headless::buttonSymbol(btn).empty());
  CHECK_FALSE(headless::buttonActive(btn));
  CHECK(headless::buttonTint(btn).empty());
  CHECK(headless::buttonMenu(btn) == 0);
}

TEST_CASE("contract: media artwork and image load/accent/free are thread-safe") {
  ContractBackend backend;
  backend.setUp();
  const auto scratch = primec::testing::testScratchDir("native_ui_artwork_threads");
  std::filesystem::create_directories(scratch);
  const auto coverPath = scratch / "cover.png";
  const auto accentPath = scratch / "cover.png.accent";
  {
    std::ofstream out(coverPath, std::ios::binary);
    out << "PNG-stub";
  }
  {
    std::ofstream out(accentPath, std::ios::binary);
    out << "336699";
  }
  const std::string coverText = coverPath.string();
  const std::string targetText = (scratch / "extracted.png").string();

  // Before ps_ui_init, thread-safe calls return false/0 cleanly.
  CHECK_FALSE(ps_ui_media_artwork(coverText.c_str(), targetText.c_str()));
  CHECK(ps_ui_image_load(coverText.c_str()) == 0);
  CHECK(ps_ui_image_accent(1) == 0);
  CHECK_FALSE(ps_ui_image_free(1));

  REQUIRE(ps_ui_init("ContractArtworkThreads"));
  const uint64_t window = ps_ui_window_create("Canvas", 320, 240);
  const uint64_t canvas = ps_ui_canvas_create(window, false);
  REQUIRE(window != 0);
  REQUIRE(canvas != 0);

  // Off-thread calls to artwork and image load/accent/free must not fault.
  bool artworkOk = true;
  uint64_t workerImage = 0;
  uint64_t workerAccent = 0;
  bool workerFreeOk = false;
  std::thread worker([&] {
    artworkOk = ps_ui_media_artwork(coverText.c_str(), targetText.c_str());
    workerImage = ps_ui_image_load(coverText.c_str());
    workerAccent = ps_ui_image_accent(workerImage);
    workerFreeOk = ps_ui_image_free(workerImage);
  });
  worker.join();
  CHECK_FALSE(artworkOk);
  CHECK(workerImage != 0);
  CHECK(workerAccent == 0x336699ffu);
  CHECK(workerFreeOk);

  // Concurrent workers loading/accenting/freeing images while the main thread draws onto a canvas.
  std::vector<std::thread> workers;
  std::atomic<int> loadedCount{0};
  std::atomic<int> accentMatches{0};
  for (int t = 0; t < 4; ++t) {
    workers.emplace_back([&] {
      for (int i = 0; i < 20; ++i) {
        const uint64_t img = ps_ui_image_load(coverText.c_str());
        if (img != 0) {
          ++loadedCount;
          if (ps_ui_image_accent(img) == 0x336699ffu) {
            ++accentMatches;
          }
          CHECK(ps_ui_image_free(img));
        }
      }
    });
  }
  const uint64_t mainImg = ps_ui_image_load(coverText.c_str());
  REQUIRE(mainImg != 0);
  for (int i = 0; i < 20; ++i) {
    CHECK(ps_ui_canvas_begin(canvas));
    CHECK(ps_ui_canvas_image(canvas, mainImg, 0, 0, 64, 64, 0, 1.0));
    CHECK(ps_ui_canvas_end(canvas));
  }
  for (auto &t : workers) {
    t.join();
  }
  CHECK(loadedCount.load() == 80);
  CHECK(accentMatches.load() == 80);
  CHECK(ps_ui_image_accent(mainImg) == 0x336699ffu);
  CHECK(ps_ui_image_free(mainImg));
  CHECK(ps_ui_image_accent(mainImg) == 0);

  // Canvas mutation calls remain strictly main-thread-only.
  CHECK(backend.callFromSecondThread([canvas] { (void)ps_ui_canvas_end(canvas); }) ==
        "ui call off the main thread: ps_ui_canvas_end");

  ps_ui_quit();
  backend.tearDown();
  std::error_code ignored;
  std::filesystem::remove_all(scratch, ignored);
}

TEST_SUITE_END();
