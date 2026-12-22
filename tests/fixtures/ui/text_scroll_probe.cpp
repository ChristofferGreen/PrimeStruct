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
  const std::string fallbackSnap = (root / "probe_snapshot.png").string();
  setenv("PRIMESTRUCT_UI_SNAPSHOT", fallbackSnap.c_str(), 0);
  setenv("PRIMESTRUCT_UI_SELECT", "12:12", 1);
  const char *snapEnv = std::getenv("PRIMESTRUCT_UI_SNAPSHOT");
  const fs::path snapPath = snapEnv != nullptr ? fs::path(snapEnv) : fs::path(fallbackSnap);
  fs::remove(snapPath, error);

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

  // Verify embedded TextView (Slot inside Pane) gutter marks, selection inspection, find, and undoable replace on AppKit.
  const uint64_t split = ps_ui_pane_split_create(0, true);
  const uint64_t pane = ps_ui_pane_split_add_pane(split, 120, 300, 250, false);
  const uint64_t slot = ps_ui_slot_create(pane);
  const uint64_t embedded = ps_ui_text_view_create();
  check(split != 0 && pane != 0 && slot != 0 && embedded != 0, "embedded split/pane/slot/textview created");
  check(ps_ui_slot_set_content(slot, embedded), "mount textview in slot");
  check(ps_ui_window_set_content(window, split), "set split as window content");
  check(ps_ui_text_view_set_line_numbers(embedded, true), "enable line numbers on embedded textview");
  check(ps_ui_text_view_set_gutter_marks(embedded, "1,3"), "set gutter marks on embedded textview");
  check(!ps_ui_text_view_set_gutter_marks(embedded, nullptr), "null gutter marks rejected");
  check(ps_ui_text_view_set_text(embedded, "alpha Foo\nbeta foo\ngamma FOO"), "set search text");
  check(ps_ui_text_view_find(embedded, "foo", true, false, true) == 1, "case-insensitive find hits line 1");
  check(std::string(ps_ui_text_view_selected_text(embedded)) == "Foo", "selected text is Foo");
  check(ps_ui_text_view_selection_end_line(embedded) == 1, "selection end line is 1");
  check(!ps_ui_text_view_is_modified(embedded), "find does not mark modified");
  check(ps_ui_text_view_replace_text(embedded, "foo", "BAR", false, false) == 1, "single replace returns 1");
  check(ps_ui_text_view_is_modified(embedded), "replace marks modified");
  check(std::string(ps_ui_text_view_selected_text(embedded)) == "foo", "single replace selects next match");
  check(ps_ui_text_view_replace_text(embedded, "foo", "baz", false, true) == 2, "replaceAll replaces 2 matches");
  check(std::string(ps_ui_text_view_get_text(embedded)) == "alpha BAR\nbeta baz\ngamma baz",
        "replaceAll updated text");

  // Verify AppKit PTY terminal idle telemetry and coalesced main-loop timer.
  const uint64_t term = ps_ui_terminal_create(0);
  check(term != 0 && ps_ui_terminal_idle_ms(term) == -1, "stopped terminal idle_ms is -1");
  check(ps_ui_terminal_start_ex(term, "/bin/sh", "-c\x1F" "sleep 1", "", ""), "start /bin/sh sleep");
  check(ps_ui_terminal_idle_ms(term) >= 0, "running terminal idle_ms >= 0");
  check(ps_ui_terminal_stop(term) && ps_ui_terminal_idle_ms(term) == -1, "stopped terminal idle_ms returns -1");
  check(ps_ui_terminal_destroy(term), "destroy terminal");
  check(ps_ui_timer_set(20, 777), "arm coalesced timer");
  int32_t ev = ps_ui_wait_event();
  while (ev == PS_UI_EVENT_TEXT_CHANGED) {
    ev = ps_ui_wait_event();
  }
  check(ev == PS_UI_EVENT_COMMAND && ps_ui_event_command() == 777, "timer delivered command 777");
  check(ps_ui_timer_set(0, 777), "cancel timer");

  // Verify AppKit RichList hierarchical tree rows and "-" context menu separators across RichList, Table, and TabBar.
  const uint64_t sidePane = ps_ui_pane_split_add_pane(split, 120, 180, 220, true);
  const uint64_t rl = ps_ui_rich_list_create(sidePane, PS_UI_RICH_LIST_WORKSPACE_2LINE);
  const uint64_t tbl = ps_ui_table_create(sidePane, "Name\x1FState");
  const uint64_t tbar = ps_ui_tab_bar_create(sidePane);
  check(sidePane != 0 && rl != 0 && tbl != 0 && tbar != 0, "create AppKit rich_list, table, and tab_bar");
  check(ps_ui_rich_list_add_tree_item(rl, "root", 0, true, true, "Root", "main", "/src", "2", "#22D3EE"), "tree root");
  check(ps_ui_rich_list_add_tree_item(rl, "child", 1, true, false, "Child", "sub", "/src", "1", "#10B981"), "tree child");
  check(ps_ui_rich_list_add_tree_item(rl, "leaf", 2, false, false, "Leaf", "done", "/src", "ok", "#A855F7"), "tree leaf");
  check(ps_ui_rich_list_set_selected_id(rl, "child") && std::string(ps_ui_rich_list_selected_id(rl)) == "child",
        "select AppKit tree item");
  check(ps_ui_rich_list_set_context_menu(rl, "open\tOpen\x1F-\x1F-\t-\x1F" "del\tDelete"), "rich_list menu separators");
  check(ps_ui_table_set_context_menu(tbl, "open\tOpen\x1F-\x1F" "del\tDelete"), "table menu separators");
  check(ps_ui_tab_bar_set_context_menu(tbar, "pin\tPin\x1F-\t-\x1F" "close\tClose"), "tab_bar menu separators");

  // Verify virtual end-of-line ghost annotations and selection watch on embedded AppKit TextView (plus 2-digit gutter dots).
  check(!ps_ui_text_view_set_line_annotation(0, 1, "bad"), "invalid handle rejected by set_line_annotation");
  check(!ps_ui_text_view_set_line_annotation(slot, 1, "bad"), "non-textview handle rejected by set_line_annotation");
  const std::string blameDoc =
      "alpha BAR\nbeta baz\n\ndelta\nline 5\nline 6\nline 7\nline 8\nline 9\nline 10\nline 11\nline 12\n";
  check(ps_ui_text_view_set_text(embedded, blameDoc.c_str()), "set multi-line blame document");
  check(ps_ui_text_view_set_gutter_marks(embedded, "2,10,12"), "set 1-digit and 2-digit gutter marks");
  check(ps_ui_text_view_set_line_annotation(embedded, 3, "empty middle line hint"), "annotate empty middle line");
  check(ps_ui_text_view_set_line_annotation(embedded, 13, "empty trailing line hint"), "annotate empty trailing line");
  check(ps_ui_text_view_set_line_annotation(embedded, 99, "past EOF line hint"), "annotate past-EOF line safely");
  check(ps_ui_text_view_set_line_annotation(embedded, 0, "clear"), "clear annotation via line 0");
  check(ps_ui_text_view_set_line_annotation(embedded, 2, ""), "clear annotation via empty text");
  check(ps_ui_text_view_set_line_annotation(embedded, 2, nullptr), "clear annotation via null text");
  check(ps_ui_text_view_set_line_annotation(embedded, 2, "chrgre01, 2m ago\n• Inline git blame"),
        "set active blame annotation on line 2");
  check(ps_ui_text_view_set_line_annotation(embedded, 2, "chrgre01, 2m ago\n• Inline git blame"),
        "idempotent repeat set_line_annotation");
  check(std::string(ps_ui_text_view_get_text(embedded)) == blameDoc, "annotation never mutates text buffer");
  check(!ps_ui_text_view_is_modified(embedded), "annotation never marks text view modified");

  // Verify cursor column, goto position, and squiggly diagnostics survive highlight and never mark modified.
  check(ps_ui_text_view_goto_position(embedded, 2, 6), "goto_position line 2 col 6");
  check(ps_ui_text_view_cursor_line(embedded) == 2, "cursor_line is 2 after goto_position");
  check(ps_ui_text_view_cursor_column(embedded) == 6, "cursor_column is 6 after goto_position");
  check(ps_ui_text_view_set_diagnostics(embedded, "2\t1\t5\t1\tSample error\x1F" "4\t1\t6\t2\tSample warning"),
        "set diagnostics on embedded textview");
  check(ps_ui_text_view_highlight(embedded, "probe.cpp"), "highlight with active diagnostics");
  check(!ps_ui_text_view_is_modified(embedded), "goto_position + diagnostics left modified=false");

  // Destroy the earlier standalone view so `embedded` is the first live TextView selected by PRIMESTRUCT_UI_SELECT,
  // then run the offscreen snapshot capture to exercise PSDropTextView::drawRect:, PSLineNumberRuler, and watch_selection.
  check(ps_ui_text_view_destroy(view), "destroy standalone view");
  check(ps_ui_text_view_watch_selection(embedded, true), "watch selection on embedded textview");
  check(ps_ui_window_show(window), "show offscreen window in snapshot mode");
  bool sawEmbeddedSelectionEvent = false;
  for (int guard = 0; guard < 64; ++guard) {
    const int32_t kind = ps_ui_wait_event();
    if (kind == PS_UI_EVENT_SELECTION_CHANGED) {
      if (ps_ui_event_window() == window && ps_ui_event_widget() == embedded) {
        sawEmbeddedSelectionEvent = true;
      }
      continue;
    }
    if (kind == PS_UI_EVENT_QUIT_REQUESTED) {
      break;
    }
  }
  check(sawEmbeddedSelectionEvent, "embedded textview delivered PS_UI_EVENT_SELECTION_CHANGED with window handle");
  check(ps_ui_text_view_cursor_line(embedded) == 2, "PRIMESTRUCT_UI_SELECT moved embedded caret to line 2");
  check(!ps_ui_text_view_is_modified(embedded), "selection + ghost hint rendering left modified=false");
  check(fs::exists(snapPath, error) && fs::file_size(snapPath, error) > 0,
        "offscreen snapshot rendered ghost annotation and gutter marks");

  check(ps_ui_window_close(window), "the window closes");
  ps_ui_quit();
  fs::remove_all(root, error);
  if (failures != 0) {
    return 1;
  }
  std::puts("native ui text scroll: ok");
  return 0;
}
