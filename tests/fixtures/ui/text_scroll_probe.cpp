// The first visible line of the AppKit text view (ps_ui_text_view_first_line, ps_ui_text_view_set_first_line), run
// against the real NSTextView and NSScrollView with no window on screen: the driver sets PRIMESTRUCT_UI_SNAPSHOT, so the
// app is never active, and the probe makes a window and never shows it. It scrolls a long text, loads a shorter file
// (as File > Reload does) and reads the first line back after each step.
//
//   PRIMESTRUCT_TEXT_SCROLL_PROBE_DIR=<scratch folder> native_ui_text_scroll_probe
//
// Exit code 0 when every step passed; otherwise the failed step goes to stderr and the code is 1.

#include "primec/ui/NativeUi.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::fprintf(stderr, "text scroll probe: FAILED: %s\n", what.c_str());
    ++failures;
  }
}

void checkFirstLine(uint64_t view, int32_t expected, const std::string &step) {
  const int32_t line = ps_ui_text_view_first_line(view);
  check(line == expected, step + ": first line is " + std::to_string(line) + ", expected " + std::to_string(expected));
}

std::string numberedLines(const std::string &prefix, int count) {
  std::string text;
  for (int at = 1; at <= count; ++at) {
    text += prefix + std::to_string(at) + "\n";
  }
  return text;
}

} // namespace

int main(int argc, char **) {
  const char *scratch = std::getenv("PRIMESTRUCT_TEXT_SCROLL_PROBE_DIR");
  if (argc != 1 || scratch == nullptr || *scratch == '\0') {
    std::fprintf(stderr, "usage: PRIMESTRUCT_TEXT_SCROLL_PROBE_DIR=<scratch folder> native_ui_text_scroll_probe\n");
    return 2;
  }
  std::error_code error;
  const fs::path root = fs::weakly_canonical(scratch, error);
  fs::remove_all(root, error);
  fs::create_directories(root);
  const std::string longFile = (root / "long.txt").string();
  const std::string shortFile = (root / "short.txt").string();
  std::ofstream(longFile) << numberedLines("line ", 400);
  std::ofstream(shortFile) << numberedLines("short ", 8);

  check(ps_ui_init("TextScrollProbe"), "ps_ui_init");
  check(ps_ui_text_view_first_line(12345) == 0, "a bad view has no first line");
  check(!ps_ui_text_view_set_first_line(12345, 1), "a bad view cannot scroll");

  const uint64_t window = ps_ui_window_create("Text scroll probe", 600, 300);
  const uint64_t view = ps_ui_text_view_create();
  check(window != 0 && view != 0, "a window and a text view are made");
  check(ps_ui_window_set_content(window, view), "the text view is the content");
  check(ps_ui_text_view_set_monospace(view, true), "monospace");
  check(ps_ui_text_view_set_wrapping(view, false), "no wrapping, so a line is a row");
  check(ps_ui_text_view_load_file(view, longFile.c_str()), "the long file is loaded");
  checkFirstLine(view, 1, "a loaded file shows its start");
  check(!ps_ui_text_view_set_first_line(view, 0), "line 0 is refused");
  check(!ps_ui_text_view_set_first_line(view, -4), "a negative line is refused");

  check(ps_ui_text_view_set_first_line(view, 200), "scroll to line 200");
  checkFirstLine(view, 200, "scrolled to line 200");
  check(!ps_ui_text_view_is_modified(view), "scrolling does not modify the text");

  // File > Reload: the file is read again, and the line that was at the top is set again.
  const int32_t kept = ps_ui_text_view_first_line(view);
  check(ps_ui_text_view_load_file(view, longFile.c_str()), "the file is read again");
  check(ps_ui_text_view_set_first_line(view, kept), "the kept line is set");
  checkFirstLine(view, 200, "kept across a reload");

  // A shorter file: the old line is past its end, so the top is a line the file has.
  check(ps_ui_text_view_load_file(view, shortFile.c_str()), "the short file is loaded");
  check(ps_ui_text_view_set_first_line(view, kept), "the old line is set on the short file");
  const int32_t clamped = ps_ui_text_view_first_line(view);
  check(clamped >= 1 && clamped <= 8, "the short file's first line is within it, got " + std::to_string(clamped));

  check(ps_ui_text_view_set_first_line(view, 1), "scroll back to the start");
  checkFirstLine(view, 1, "back at the start");
  check(ps_ui_text_view_set_first_line(view, 100000), "a line past the last is accepted");
  check(ps_ui_text_view_first_line(view) <= 8, "a line past the last stays within the file");

  check(ps_ui_window_close(window), "the window closes");
  ps_ui_quit();
  fs::remove_all(root, error);
  if (failures != 0) {
    return 1;
  }
  std::puts("native ui text scroll: ok");
  return 0;
}
