#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.ui.bindings");

namespace {
const char *EditorScript = R"(
import /std/text/*

[host return<i32>]
ps_ui_abi_version() {
}
[host return<bool>]
ps_ui_init([string] appName) {
}
[host return<void>]
ps_ui_quit() {
}
[host return<i32>]
ps_ui_platform() {
}
[host return<i32>]
ps_ui_wait_event() {
}
[host return<u64>]
ps_ui_event_window() {
}
[host return<u64>]
ps_ui_event_widget() {
}
[host return<i32>]
ps_ui_event_command() {
}
[host return<u64>]
ps_ui_window_create([string] title, [i32] width, [i32] height) {
}
[host return<bool>]
ps_ui_window_set_title([u64] window, [String] title) {
}
[host return<bool>]
ps_ui_window_set_content([u64] window, [u64] widget) {
}
[host return<bool>]
ps_ui_window_set_edited([u64] window, [bool] edited) {
}
[host return<bool>]
ps_ui_window_show([u64] window) {
}
[host return<bool>]
ps_ui_window_close([u64] window) {
}
[host return<u64>]
ps_ui_text_view_create() {
}
[host return<String>]
ps_ui_text_view_get_text([u64] view) {
}
[host return<bool>]
ps_ui_text_view_set_text([u64] view, [String] text) {
}
[host return<bool>]
ps_ui_text_view_set_monospace([u64] view, [bool] monospace) {
}
[host return<bool>]
ps_ui_text_view_is_modified([u64] view) {
}
[host return<bool>]
ps_ui_text_view_clear_modified([u64] view) {
}
[host return<u64>]
ps_ui_menu_create([string] title) {
}
[host return<bool>]
ps_ui_menu_add_item([u64] menu, [string] title, [string] shortcut, [i32] commandId) {
}
[host return<bool>]
ps_ui_menu_add_separator([u64] menu) {
}
[host return<bool>]
ps_ui_menu_add_standard([u64] menu, [i32] standardId) {
}
[host return<bool>]
ps_ui_menu_bar_add([u64] menu) {
}
[host return<String>]
ps_ui_open_panel([string] title) {
}
[host return<String>]
ps_ui_save_panel([string] title, [string] suggestedName) {
}
[host return<i32>]
ps_ui_alert([string] message, [String] detail, [string] buttons) {
}

[return<int> effects(none)]
score([bool] ok) {
  if(ok) {
    return(1i32)
  } else {
    return(0i32)
  }
}

[return<int> effects(heap_alloc)]
main() {
  [bool] started{ps_ui_init("Scripted")}
  [u64] window{ps_ui_window_create("Untitled", 720i32, 480i32)}
  [u64] text{ps_ui_text_view_create()}
  [u64] menu{ps_ui_menu_create("File")}
  [mut] ok{score(started)}
  ok = ok + score(ps_ui_abi_version() == 0i32)
  ok = ok + score(ps_ui_platform() == 5i32)
  ok = ok + score(ps_ui_window_set_content(window, text))
  ok = ok + score(ps_ui_text_view_set_monospace(text, true))
  ok = ok + score(ps_ui_menu_add_item(menu, "Save", "cmd+s", 7i32))
  ok = ok + score(ps_ui_menu_add_separator(menu))
  ok = ok + score(ps_ui_menu_add_standard(menu, 4i32))
  ok = ok + score(ps_ui_menu_bar_add(menu))
  ok = ok + score(ps_ui_window_show(window))
  [String] picked{ps_ui_open_panel("Open")}
  ok = ok + score(ps_ui_text_view_set_text(text, picked))
  ok = ok + score(ps_ui_text_view_clear_modified(text))
  [String] saved{ps_ui_save_panel("Save As", "Untitled.txt")}
  ok = ok + score(ps_ui_window_set_title(window, saved))
  ok = ok + score(ps_ui_alert("Save changes?", stringFrom("Unsaved text"), "Save\nDiscard\nCancel") == 1i32)
  [mut] commands{0i32}
  [mut] running{true}
  while(running) {
    [i32] kind{ps_ui_wait_event()}
    if(kind == 1i32) {
      commands = commands + ps_ui_event_command()
    } else {
      if(kind == 2i32) {
        ok = ok + score(ps_ui_window_close(ps_ui_event_window()))
      } else {
        if(kind == 3i32) {
          ok = ok + score(ps_ui_window_set_title(ps_ui_event_window(), ps_ui_text_view_get_text(ps_ui_event_widget())))
          ok = ok + score(ps_ui_window_set_edited(ps_ui_event_window(), ps_ui_text_view_is_modified(ps_ui_event_widget())))
        } else {
          running = false
        }
      }
    }
  }
  ps_ui_quit()
  return(ok * 1000i32 + commands)
}
)";
} // namespace

TEST_CASE("native ui bindings cover every ABI function once") {
  const auto signatures = primec::ui::nativeUiBindingSignatures();
  CHECK(signatures.size() == 342);
  for (const char *expected :
       {"ps_ui_init(string) -> bool",
        "ps_ui_window_create(string, i32, i32) -> u64",
        "ps_ui_text_view_get_text(u64) -> text",
        "ps_ui_window_set_edited(u64, bool) -> bool",
        "ps_ui_menu_add_item(u64, string, string, i32) -> bool",
        "ps_ui_alert(string, text, string) -> i32",
        "ps_ui_quit() -> void",
        "ps_ui_panel_chosen() -> bool",
        "ps_ui_menu_bar_add_role(u64, i32) -> bool",
        "ps_ui_text_view_add_style(u64, i32, i32, i32, i32) -> bool",
        "ps_ui_text_view_clear_styles(u64) -> bool",
        "ps_ui_text_view_highlight(u64, text) -> bool",
        "ps_ui_window_add_tab(u64, u64) -> bool",
        "ps_ui_active_window() -> u64",
        "ps_ui_window_count() -> i32",
        "ps_ui_window_path(u64) -> text",
        "ps_ui_text_view_set_line_numbers(u64, bool) -> bool",
        "ps_ui_text_view_set_gutter_marks(u64, text) -> bool",
        "ps_ui_text_view_watch_selection(u64, bool) -> bool",
        "ps_ui_text_view_set_line_annotation(u64, i32, text) -> bool",
        "ps_ui_menu_set_checked(u64, i32, bool) -> bool",
        "ps_ui_menu_set_enabled(u64, i32, bool) -> bool",
        "ps_ui_pref_get_bool(string, bool) -> bool",
        "ps_ui_pref_set_bool(string, bool) -> bool",
        "ps_ui_text_view_set_wrapping(u64, bool) -> bool",
        "ps_ui_text_view_set_editable(u64, bool) -> bool",
        "ps_ui_text_view_is_editable(u64) -> bool",
        "ps_ui_menu_add_submenu(u64, string, u64) -> bool",
        "ps_ui_menu_clear(u64) -> bool",
        "ps_ui_menu_add_recent_files(u64, i32, i32) -> i32",
        "ps_ui_recent_add(text) -> bool",
        "ps_ui_recent_path(i32) -> text",
        "ps_ui_recent_clear() -> bool",
        "ps_ui_window_set_autosave_name(u64, string) -> bool",
        "ps_ui_pref_get_int(string, i32) -> i32",
        "ps_ui_pref_list_get(string, i32) -> text",
        "ps_ui_window_set_preview(u64, bool) -> bool",
        "ps_ui_window_has_preview(u64) -> bool",
        "ps_ui_window_set_preview_mode(u64, i32) -> bool",
        "ps_ui_window_preview_mode(u64) -> i32",
        "ps_ui_toolbar_create() -> u64",
        "ps_ui_toolbar_add_button(u64, string, string, i32) -> bool",
        "ps_ui_toolbar_add_segments(u64, string, i32) -> bool",
        "ps_ui_toolbar_add_menu(u64, string, string, u64) -> bool",
        "ps_ui_toolbar_add_separator(u64) -> bool",
        "ps_ui_window_set_toolbar(u64, u64) -> bool",
        "ps_ui_window_toolbar_select(u64, i32) -> bool",
        "ps_ui_text_view_markdown_edit(u64, i32, i32, i32) -> bool",
        "ps_ui_text_view_set_markdown_editing(u64, bool) -> bool",
        "ps_ui_window_refresh_preview(u64) -> bool",
        "ps_ui_menu_follow_preview(u64, i32) -> bool",
        "ps_ui_label_create(string) -> u64",
        "ps_ui_checkbox_create(string, bool) -> u64",
        "ps_ui_popup_selected(u64) -> i32",
        "ps_ui_form_add_row(u64, string, u64) -> bool",
        "ps_ui_tabs_add(u64, string, u64) -> bool",
        "ps_ui_window_set_style(u64, i32) -> bool",
        "ps_ui_text_view_set_font_size(u64, i32) -> bool",
        "ps_ui_preview_set_scroll_mode(i32) -> bool",
        "ps_ui_event_text() -> text",
        "ps_ui_button_create(string) -> u64",
        "ps_ui_button_set_title(u64, text) -> bool",
        "ps_ui_document_type_count() -> i32",
        "ps_ui_document_type_extensions(i32) -> text",
        "ps_ui_default_app(text) -> text",
        "ps_ui_set_default_app(text, text) -> bool",
        "ps_ui_list_create() -> u64",
        "ps_ui_list_add_item(u64, text) -> bool",
        "ps_ui_list_set_item(u64, i32, text) -> bool",
        "ps_ui_list_item_count(u64) -> i32",
        "ps_ui_list_set_selected(u64, i32, bool) -> bool",
        "ps_ui_list_is_selected(u64, i32) -> bool",
        "ps_ui_supports(i32) -> bool",
        "ps_ui_widget_watch(u64, i32) -> bool",
        "ps_ui_event_button() -> i32",
        "ps_ui_event_x() -> i32",
        "ps_ui_event_y() -> i32",
        "ps_ui_event_modifiers() -> i32",
        "ps_ui_event_click_count() -> i32",
        "ps_ui_event_key() -> i32",
        "ps_ui_event_repeat() -> bool",
        "ps_ui_watch_first_frame() -> bool",
        "ps_ui_open_folder_panel(string) -> text",
        "ps_ui_folder_watch(text) -> u64",
        "ps_ui_folder_unwatch(u64) -> bool",
        "ps_ui_event_folder_change() -> i32",
        "ps_ui_process_start(text, text, text, i32) -> u64",
        "ps_ui_process_start_ex(text, text, text, text, i32) -> u64",
        "ps_ui_process_pid(u64) -> i32",
        "ps_ui_process_write(u64, text) -> bool",
        "ps_ui_process_close_input(u64) -> bool",
        "ps_ui_process_stop(u64) -> bool",
        "ps_ui_event_process_stream() -> i32",
        "ps_ui_event_process_status() -> i32",
        "ps_ui_event_process_timed_out() -> bool",
        "ps_ui_tree_create() -> u64",
        "ps_ui_tree_set_root(u64, text) -> bool",
        "ps_ui_tree_item_changed(u64, text) -> bool",
        "ps_ui_tree_set_expanded(u64, text, bool) -> bool",
        "ps_ui_window_set_sidebar(u64, u64) -> bool",
        "ps_ui_window_set_development_area(u64, bool) -> bool",
        "ps_ui_display_create(u64) -> u64",
        "ps_ui_display_area_width(u64) -> i32",
        "ps_ui_display_clear(u64) -> bool",
        "ps_ui_display_set_size(u64, i32, i32) -> bool",
        "ps_ui_display_add_box(u64, u64, i32, i32, i32, i32, text, text) -> u64",
        "ps_ui_display_add_label(u64, u64, i32, i32, i32, i32, text, text) -> u64",
        "ps_ui_display_set_tooltip(u64, u64, text) -> bool",
        "ps_ui_display_add_badge(u64, u64, i32, i32, i32, i32, text, text) -> u64",
        "ps_ui_image_read_begin(text) -> bool",
        "ps_ui_image_read_width() -> i32",
        "ps_ui_image_read_height() -> i32",
        "ps_ui_image_read_byte(i32) -> i32",
        "ps_ui_image_read_end() -> void",
        "ps_ui_text_view_goto_line(u64, i32) -> bool",
        "ps_ui_text_view_cursor_line(u64) -> i32",
        "ps_ui_text_view_first_line(u64) -> i32",
        "ps_ui_text_view_set_first_line(u64, i32) -> bool",
        "ps_ui_text_view_replace_range(u64, i32, i32, i32, i32, text) -> bool",
        "ps_ui_note_step(text) -> bool",
        "ps_ui_path_is_folder(text) -> bool",
        "ps_ui_path_is_file(text) -> bool",
        "ps_ui_project_entry(text) -> text",
        "ps_ui_today() -> text",
        "ps_ui_read_text(text) -> text",
        "ps_ui_write_text(text, text) -> bool",
        "ps_ui_text_view_changed_on_disk(u64, text) -> bool",
        "ps_ui_window_add_background_tab(u64, u64) -> bool",
        "ps_ui_window_begin_sheet(u64, u64) -> bool",
        "ps_ui_window_end_sheet(u64, u64) -> bool",
        "ps_ui_text_field_create(u64, text, text) -> u64",
        "ps_ui_search_field_create(u64, text, text) -> u64",
        "ps_ui_text_field_get_text(u64) -> text",
        "ps_ui_text_field_set_text(u64, text) -> bool",
        "ps_ui_table_create(u64, text) -> u64",
        "ps_ui_table_clear(u64) -> bool",
        "ps_ui_table_add_row(u64, text, text) -> bool",
        "ps_ui_table_selected_row(u64) -> text",
        "ps_ui_table_set_selected_row(u64, text) -> bool",
        "ps_ui_table_set_context_menu(u64, text) -> bool",
        "ps_ui_progress_create(u64, bool) -> u64",
        "ps_ui_progress_set_value(u64, f64) -> bool",
        "ps_ui_progress_set_indeterminate(u64, bool) -> bool",
        "ps_ui_progress_start(u64) -> bool",
        "ps_ui_progress_stop(u64) -> bool",
        "ps_ui_pane_split_create(u64, bool) -> u64",
        "ps_ui_pane_split_add_pane(u64, i32, i32, i32, bool) -> u64",
        "ps_ui_vstack_create(u64, i32, i32) -> u64",
        "ps_ui_hstack_create(u64, i32, i32) -> u64",
        "ps_ui_spacer_create(u64) -> u64",
        "ps_ui_divider_create(u64, bool) -> u64",
        "ps_ui_scroll_view_create(u64) -> u64",
        "ps_ui_container_add(u64, u64) -> bool",
        "ps_ui_rich_list_create(u64, i32) -> u64",
        "ps_ui_rich_list_clear(u64) -> bool",
        "ps_ui_rich_list_add_item(u64, text, text, text, text, text, text) -> bool",
        "ps_ui_rich_list_add_tree_item(u64, text, i32, bool, bool, text, text, text, text, text) "
        "-> bool",
        "ps_ui_rich_list_selected_id(u64) -> text",
        "ps_ui_rich_list_set_selected_id(u64, text) -> bool",
        "ps_ui_rich_list_set_context_menu(u64, text) -> bool",
        "ps_ui_segmented_bar_create(u64, i32) -> u64",
        "ps_ui_segmented_bar_set_segments(u64, text) -> bool",
        "ps_ui_label_set_style(u64, i32) -> bool",
        "ps_ui_label_set_color(u64, text) -> bool",
        "ps_ui_button_set_style(u64, i32) -> bool",
        "ps_ui_widget_set_tooltip(u64, text) -> bool",
        "ps_ui_widget_set_visible(u64, bool) -> bool",
        "ps_ui_widget_set_enabled(u64, bool) -> bool",
        "ps_ui_text_area_create(u64, text, text, i32) -> u64",
        "ps_ui_text_area_get_text(u64) -> text",
        "ps_ui_text_area_set_text(u64, text) -> bool",
        "ps_ui_date_picker_create(u64, text, bool) -> u64",
        "ps_ui_date_picker_get_date(u64) -> text",
        "ps_ui_date_picker_set_date(u64, text) -> bool",
        "ps_ui_post_progress(u64, i32, i32, text, bool, bool) -> bool",
        "ps_ui_wake() -> void",
        "ps_ui_event_progress_percent() -> i32",
        "ps_ui_event_progress_done() -> bool",
        "ps_ui_event_progress_ok() -> bool",
        "ps_ui_progress_reset_cancel(u64) -> bool",
        "ps_ui_progress_request_cancel(u64) -> bool",
        "ps_ui_progress_is_cancelled(u64) -> bool",
        "ps_ui_text_view_destroy(u64) -> bool",
        "ps_ui_slot_create(u64) -> u64",
        "ps_ui_slot_set_content(u64, u64) -> bool",
        "ps_ui_tab_bar_create(u64) -> u64",
        "ps_ui_tab_bar_clear(u64) -> bool",
        "ps_ui_tab_bar_add_tab(u64, text, text, text, bool) -> bool",
        "ps_ui_tab_bar_set_tab_dirty(u64, text, bool) -> bool",
        "ps_ui_tab_bar_set_selected_id(u64, text) -> bool",
        "ps_ui_tab_bar_selected_id(u64) -> text",
        "ps_ui_tab_bar_set_context_menu(u64, text) -> bool",
        "ps_ui_widget_focus(u64) -> bool",
        "ps_ui_terminal_create(u64) -> u64",
        "ps_ui_terminal_destroy(u64) -> bool",
        "ps_ui_terminal_start(u64, text, text, text) -> bool",
        "ps_ui_terminal_start_ex(u64, text, text, text, text) -> bool",
        "ps_ui_terminal_write(u64, text) -> bool",
        "ps_ui_terminal_clear(u64) -> bool",
        "ps_ui_terminal_stop(u64) -> bool",
        "ps_ui_terminal_is_running(u64) -> bool",
        "ps_ui_terminal_get_text(u64) -> text",
        "ps_ui_terminal_idle_ms(u64) -> i32",
        "ps_ui_timer_set(i32, i32) -> bool",
        "ps_ui_text_view_selected_text(u64) -> text",
        "ps_ui_text_view_selection_end_line(u64) -> i32",
        "ps_ui_text_view_find(u64, text, bool, bool, bool) -> i32",
        "ps_ui_text_view_replace_text(u64, text, text, bool, bool) -> i32",
        "ps_ui_text_view_cursor_column(u64) -> i32",
        "ps_ui_text_view_goto_position(u64, i32, i32) -> bool",
        "ps_ui_text_view_set_diagnostics(u64, text) -> bool",
        "ps_ui_lsp_start(text, text, text, text) -> u64",
        "ps_ui_lsp_stop(u64) -> bool",
        "ps_ui_lsp_is_running(u64) -> bool",
        "ps_ui_lsp_did_open(u64, text, text, text) -> bool",
        "ps_ui_lsp_did_change(u64, text, text) -> bool",
        "ps_ui_lsp_did_save(u64, text) -> bool",
        "ps_ui_lsp_did_close(u64, text) -> bool",
        "ps_ui_lsp_request_definition(u64, text, i32, i32) -> i32",
        "ps_ui_lsp_request_hover(u64, text, i32, i32) -> i32",
        "ps_ui_button_set_symbol(u64, text) -> bool",
        "ps_ui_button_set_active(u64, bool) -> bool",
        "ps_ui_button_set_tint(u64, text) -> bool",
        "ps_ui_button_set_menu(u64, u64) -> bool"}) {
    CHECK_MESSAGE(std::find(signatures.begin(), signatures.end(), expected) != signatures.end(),
                  expected);
  }
  std::vector<std::string> names;
  for (const auto &signature : signatures) {
    names.push_back(signature.substr(0, signature.find('(')));
  }
  std::sort(names.begin(), names.end());
  CHECK(std::adjacent_find(names.begin(), names.end()) == names.end());
}

TEST_CASE("a script drives the headless backend through bound host functions") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const auto script = engine.compileSource("/native_ui_editor.prime", EditorScript);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  std::string error;
  REQUIRE_MESSAGE(script.checkHostBindings(error), error);

  headless::reset();
  headless::pushOpenPanelAnswer("/docs/a.txt");
  headless::pushSavePanelAnswer("/out/b.txt");
  headless::pushAlertAnswer(1);
  headless::pushCommand(10);
  headless::pushTypeText(0, "!");
  headless::pushCommand(5);
  headless::pushCloseWindow(1);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  // 14 successful calls before the loop plus 3 in it, and commands 10 + 5.
  CHECK(result.exitCode == 17015);

  const auto window = headless::windowState(1);
  CHECK(window.closed);
  CHECK(window.title == "/docs/a.txt!");
  CHECK(window.edited);
  CHECK(headless::isMonospace(2));
  const std::vector<std::string> menu{"File>Save (cmd+s) #7", "File>-", "File>standard 4"};
  CHECK(headless::menuBarItems() == menu);
  CHECK(headless::callLog().front() == "ps_ui_init(\"Scripted\") -> true");
  CHECK(headless::callLog().back() == "ps_ui_quit() -> ok");
}

TEST_CASE("bindings can be attached to one script instead of the engine") {
  ScriptEngine engine;
  auto script = engine.compileSource("/native_ui_editor_script.prime", EditorScript);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  std::string error;
  CHECK_FALSE(script.checkHostBindings(error));
  primec::ui::bindNativeUi(script);
  CHECK_MESSAGE(script.checkHostBindings(error), error);
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode / 1000 >= 12);
}
