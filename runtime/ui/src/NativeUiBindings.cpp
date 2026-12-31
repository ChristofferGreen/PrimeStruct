#include "primec/ui/NativeUiBindings.h"

#include "primec/ui/NativeUi.h"

#include <string>
#include <string_view>

namespace primec::ui {
namespace {

std::string text(std::string_view value) { return std::string(value); }
std::string text(embed::HostTextView value) { return std::string(value.value); }

// Calls `bindOne(name, callable)` once per ABI function. Strings arrive as
// string_view (fixed labels) or HostTextView (program-built text); they are copied to NUL-terminated
// text for the C functions. Text results return as HostText, which the VM turns into a String.
template <class Binder> void forEachBinding(Binder &&bindOne) {
  bindOne("ps_ui_abi_version", [] { return ps_ui_abi_version(); });
  bindOne("ps_ui_init", [](std::string_view appName) { return ps_ui_init(text(appName).c_str()); });
  bindOne("ps_ui_quit", [] { ps_ui_quit(); });
  bindOne("ps_ui_platform", [] { return ps_ui_platform(); });

  bindOne("ps_ui_wait_event", [] { return ps_ui_wait_event(); });
  bindOne("ps_ui_event_window", [] { return ps_ui_event_window(); });
  bindOne("ps_ui_event_widget", [] { return ps_ui_event_widget(); });
  bindOne("ps_ui_event_command", [] { return ps_ui_event_command(); });
  bindOne("ps_ui_supports", [](int32_t feature) { return ps_ui_supports(feature); });
  bindOne("ps_ui_timer_set", [](int32_t intervalMs, int32_t commandId) {
    return ps_ui_timer_set(intervalMs, commandId);
  });
  bindOne("ps_ui_widget_watch", [](uint64_t widget, int32_t mask) { return ps_ui_widget_watch(widget, mask); });
  bindOne("ps_ui_event_button", [] { return ps_ui_event_button(); });
  bindOne("ps_ui_event_x", [] { return ps_ui_event_x(); });
  bindOne("ps_ui_event_y", [] { return ps_ui_event_y(); });
  bindOne("ps_ui_event_modifiers", [] { return ps_ui_event_modifiers(); });
  bindOne("ps_ui_event_click_count", [] { return ps_ui_event_click_count(); });
  bindOne("ps_ui_event_key", [] { return ps_ui_event_key(); });
  bindOne("ps_ui_event_repeat", [] { return ps_ui_event_repeat(); });
  bindOne("ps_ui_watch_first_frame", [] { return ps_ui_watch_first_frame(); });

  bindOne("ps_ui_window_create", [](std::string_view title, int32_t width, int32_t height) {
    return ps_ui_window_create(text(title).c_str(), width, height);
  });
  bindOne("ps_ui_window_set_title", [](uint64_t window, embed::HostTextView title) {
    return ps_ui_window_set_title(window, text(title).c_str());
  });
  bindOne("ps_ui_window_set_autosave_name", [](uint64_t window, std::string_view name) {
    return ps_ui_window_set_autosave_name(window, text(name).c_str());
  });
  bindOne("ps_ui_window_set_preview",
          [](uint64_t window, bool on) { return ps_ui_window_set_preview(window, on); });
  bindOne("ps_ui_window_set_preview_mode",
          [](uint64_t window, int32_t mode) { return ps_ui_window_set_preview_mode(window, mode); });
  bindOne("ps_ui_window_preview_mode", [](uint64_t window) { return ps_ui_window_preview_mode(window); });
  bindOne("ps_ui_toolbar_create", [] { return ps_ui_toolbar_create(); });
  bindOne("ps_ui_toolbar_add_button",
          [](uint64_t toolbar, std::string_view title, std::string_view symbol, int32_t commandId) {
            return ps_ui_toolbar_add_button(toolbar, text(title).c_str(), text(symbol).c_str(), commandId);
          });
  bindOne("ps_ui_toolbar_add_segments", [](uint64_t toolbar, std::string_view titles, int32_t firstCommandId) {
    return ps_ui_toolbar_add_segments(toolbar, text(titles).c_str(), firstCommandId);
  });
  bindOne("ps_ui_toolbar_add_menu",
          [](uint64_t toolbar, std::string_view title, std::string_view symbol, uint64_t menu) {
            return ps_ui_toolbar_add_menu(toolbar, text(title).c_str(), text(symbol).c_str(), menu);
          });
  bindOne("ps_ui_toolbar_add_separator", [](uint64_t toolbar) { return ps_ui_toolbar_add_separator(toolbar); });
  bindOne("ps_ui_window_set_toolbar",
          [](uint64_t window, uint64_t toolbar) { return ps_ui_window_set_toolbar(window, toolbar); });
  bindOne("ps_ui_script_run", [](uint64_t window, embed::HostTextView name, embed::HostTextView value,
                                 int32_t endCommand) {
    return ps_ui_script_run(window, text(name).c_str(), text(value).c_str(), endCommand);
  });
  bindOne("ps_ui_script_stop", [](uint64_t window) { return ps_ui_script_stop(window); });
  bindOne("ps_ui_script_running", [](uint64_t window) { return ps_ui_script_running(window); });
  bindOne("ps_ui_window_set_output_visible",
          [](uint64_t window, bool visible) { return ps_ui_window_set_output_visible(window, visible); });
  bindOne("ps_ui_window_output_visible", [](uint64_t window) { return ps_ui_window_output_visible(window); });
  bindOne("ps_ui_window_toolbar_select",
          [](uint64_t window, int32_t commandId) { return ps_ui_window_toolbar_select(window, commandId); });
  bindOne("ps_ui_text_view_markdown_edit", [](uint64_t view, int32_t operation, int32_t a, int32_t b) {
    return ps_ui_text_view_markdown_edit(view, operation, a, b);
  });
  bindOne("ps_ui_text_view_set_markdown_editing",
          [](uint64_t view, bool on) { return ps_ui_text_view_set_markdown_editing(view, on); });
  bindOne("ps_ui_window_has_preview", [](uint64_t window) { return ps_ui_window_has_preview(window); });
  bindOne("ps_ui_window_refresh_preview", [](uint64_t window) { return ps_ui_window_refresh_preview(window); });
  bindOne("ps_ui_menu_follow_preview",
          [](uint64_t menu, int32_t commandId) { return ps_ui_menu_follow_preview(menu, commandId); });
  bindOne("ps_ui_label_create", [](std::string_view value) { return ps_ui_label_create(text(value).c_str()); });
  bindOne("ps_ui_label_set_text", [](uint64_t label, std::string_view value) {
    return ps_ui_label_set_text(label, text(value).c_str());
  });
  bindOne("ps_ui_checkbox_create", [](std::string_view title, bool checked) {
    return ps_ui_checkbox_create(text(title).c_str(), checked);
  });
  bindOne("ps_ui_checkbox_set_checked",
          [](uint64_t box, bool checked) { return ps_ui_checkbox_set_checked(box, checked); });
  bindOne("ps_ui_checkbox_checked", [](uint64_t box) { return ps_ui_checkbox_checked(box); });
  bindOne("ps_ui_popup_create", [] { return ps_ui_popup_create(); });
  bindOne("ps_ui_popup_add_item", [](uint64_t popup, std::string_view title) {
    return ps_ui_popup_add_item(popup, text(title).c_str());
  });
  bindOne("ps_ui_popup_select", [](uint64_t popup, int32_t index) { return ps_ui_popup_select(popup, index); });
  bindOne("ps_ui_popup_selected", [](uint64_t popup) { return ps_ui_popup_selected(popup); });
  bindOne("ps_ui_form_create", [] { return ps_ui_form_create(); });
  bindOne("ps_ui_form_add_heading", [](uint64_t form, std::string_view title) {
    return ps_ui_form_add_heading(form, text(title).c_str());
  });
  bindOne("ps_ui_form_add_row", [](uint64_t form, std::string_view label, uint64_t control) {
    return ps_ui_form_add_row(form, text(label).c_str(), control);
  });
  bindOne("ps_ui_form_add_control",
          [](uint64_t form, uint64_t control) { return ps_ui_form_add_control(form, control); });
  bindOne("ps_ui_tabs_create", [] { return ps_ui_tabs_create(); });
  bindOne("ps_ui_tabs_add", [](uint64_t tabs, std::string_view title, uint64_t content) {
    return ps_ui_tabs_add(tabs, text(title).c_str(), content);
  });
  bindOne("ps_ui_tabs_select", [](uint64_t tabs, int32_t index) { return ps_ui_tabs_select(tabs, index); });
  bindOne("ps_ui_window_set_style", [](uint64_t window, int32_t style) { return ps_ui_window_set_style(window, style); });
  bindOne("ps_ui_text_view_set_font_size",
          [](uint64_t view, int32_t points) { return ps_ui_text_view_set_font_size(view, points); });
  bindOne("ps_ui_preview_set_scroll_mode", [](int32_t mode) { return ps_ui_preview_set_scroll_mode(mode); });
  bindOne("ps_ui_event_text", [] { return embed::HostText(ps_ui_event_text()); });
  bindOne("ps_ui_list_create", [] { return ps_ui_list_create(); });
  bindOne("ps_ui_list_add_item", [](uint64_t list, embed::HostTextView item) {
    return ps_ui_list_add_item(list, text(item).c_str());
  });
  bindOne("ps_ui_list_set_item", [](uint64_t list, int32_t index, embed::HostTextView item) {
    return ps_ui_list_set_item(list, index, text(item).c_str());
  });
  bindOne("ps_ui_list_item_count", [](uint64_t list) { return ps_ui_list_item_count(list); });
  bindOne("ps_ui_list_set_selected", [](uint64_t list, int32_t index, bool selected) {
    return ps_ui_list_set_selected(list, index, selected);
  });
  bindOne("ps_ui_list_is_selected", [](uint64_t list, int32_t index) { return ps_ui_list_is_selected(list, index); });
  bindOne("ps_ui_button_create", [](std::string_view title) { return ps_ui_button_create(text(title).c_str()); });
  bindOne("ps_ui_button_set_title", [](uint64_t button, embed::HostTextView title) {
    return ps_ui_button_set_title(button, text(title).c_str());
  });
  bindOne("ps_ui_document_type_count", [] { return ps_ui_document_type_count(); });
  bindOne("ps_ui_document_type_name", [](int32_t index) { return embed::HostText(ps_ui_document_type_name(index)); });
  bindOne("ps_ui_document_type_extensions",
          [](int32_t index) { return embed::HostText(ps_ui_document_type_extensions(index)); });
  bindOne("ps_ui_app_path", [] { return embed::HostText(ps_ui_app_path()); });
  bindOne("ps_ui_default_app", [](embed::HostTextView extension) {
    return embed::HostText(ps_ui_default_app(text(extension).c_str()));
  });
  bindOne("ps_ui_set_default_app", [](embed::HostTextView extensions, embed::HostTextView appPath) {
    return ps_ui_set_default_app(text(extensions).c_str(), text(appPath).c_str());
  });
  bindOne("ps_ui_window_set_content",
          [](uint64_t window, uint64_t widget) { return ps_ui_window_set_content(window, widget); });
  bindOne("ps_ui_window_set_edited",
          [](uint64_t window, bool edited) { return ps_ui_window_set_edited(window, edited); });
  bindOne("ps_ui_window_show", [](uint64_t window) { return ps_ui_window_show(window); });
  bindOne("ps_ui_window_close", [](uint64_t window) { return ps_ui_window_close(window); });
  bindOne("ps_ui_window_begin_sheet", [](uint64_t parentWindow, uint64_t sheetWindow) {
    return ps_ui_window_begin_sheet(parentWindow, sheetWindow);
  });
  bindOne("ps_ui_window_end_sheet", [](uint64_t parentWindow, uint64_t sheetWindow) {
    return ps_ui_window_end_sheet(parentWindow, sheetWindow);
  });

  bindOne("ps_ui_text_view_create", [] { return ps_ui_text_view_create(); });
  bindOne("ps_ui_text_view_destroy", [](uint64_t view) { return ps_ui_text_view_destroy(view); });
  bindOne("ps_ui_text_view_get_text",
          [](uint64_t view) { return embed::HostText(ps_ui_text_view_get_text(view)); });
  bindOne("ps_ui_text_view_set_text", [](uint64_t view, embed::HostTextView value) {
    return ps_ui_text_view_set_text(view, text(value).c_str());
  });
  bindOne("ps_ui_text_view_set_monospace",
          [](uint64_t view, bool monospace) { return ps_ui_text_view_set_monospace(view, monospace); });
  bindOne("ps_ui_text_view_set_line_numbers",
          [](uint64_t view, bool visible) { return ps_ui_text_view_set_line_numbers(view, visible); });
  bindOne("ps_ui_text_view_set_gutter_marks", [](uint64_t view, embed::HostTextView lines) {
    return ps_ui_text_view_set_gutter_marks(view, text(lines).c_str());
  });
  bindOne("ps_ui_text_view_watch_selection", [](uint64_t view, bool enabled) {
    return ps_ui_text_view_watch_selection(view, enabled);
  });
  bindOne("ps_ui_text_view_set_line_annotation",
          [](uint64_t view, int32_t line, embed::HostTextView annotation) {
            return ps_ui_text_view_set_line_annotation(view, line, text(annotation).c_str());
          });
  bindOne("ps_ui_text_view_set_wrapping",
          [](uint64_t view, bool wrap) { return ps_ui_text_view_set_wrapping(view, wrap); });
  bindOne("ps_ui_text_view_set_editable",
          [](uint64_t view, bool editable) { return ps_ui_text_view_set_editable(view, editable); });
  bindOne("ps_ui_text_view_is_editable",
          [](uint64_t view) { return ps_ui_text_view_is_editable(view); });
  bindOne("ps_ui_text_view_selected_text",
          [](uint64_t view) { return embed::HostText(ps_ui_text_view_selected_text(view)); });
  bindOne("ps_ui_text_view_selection_end_line",
          [](uint64_t view) { return ps_ui_text_view_selection_end_line(view); });
  bindOne("ps_ui_text_view_find",
          [](uint64_t view, embed::HostTextView query, bool forward, bool caseSensitive, bool wrap) {
            return ps_ui_text_view_find(view, text(query).c_str(), forward, caseSensitive, wrap);
          });
  bindOne("ps_ui_text_view_replace_text",
          [](uint64_t view,
             embed::HostTextView query,
             embed::HostTextView replacement,
             bool caseSensitive,
             bool replaceAll) {
            return ps_ui_text_view_replace_text(
                view, text(query).c_str(), text(replacement).c_str(), caseSensitive, replaceAll);
          });
  bindOne("ps_ui_text_view_is_modified", [](uint64_t view) { return ps_ui_text_view_is_modified(view); });
  bindOne("ps_ui_text_view_changed_on_disk", [](uint64_t view, embed::HostTextView path) {
    return ps_ui_text_view_changed_on_disk(view, text(path).c_str());
  });
  bindOne("ps_ui_text_view_clear_modified", [](uint64_t view) { return ps_ui_text_view_clear_modified(view); });

  bindOne("ps_ui_text_view_load_file", [](uint64_t view, embed::HostTextView path) {
    return ps_ui_text_view_load_file(view, text(path).c_str());
  });
  bindOne("ps_ui_text_view_save_file", [](uint64_t view, embed::HostTextView path) {
    return ps_ui_text_view_save_file(view, text(path).c_str());
  });
  bindOne("ps_ui_window_add_tab", [](uint64_t host, uint64_t tab) { return ps_ui_window_add_tab(host, tab); });
  bindOne("ps_ui_window_add_background_tab",
          [](uint64_t host, uint64_t tab) { return ps_ui_window_add_background_tab(host, tab); });
  bindOne("ps_ui_active_window", [] { return ps_ui_active_window(); });
  bindOne("ps_ui_window_tab_count", [](uint64_t window) { return ps_ui_window_tab_count(window); });
  bindOne("ps_ui_window_tab_at", [](uint64_t window, int32_t index) { return ps_ui_window_tab_at(window, index); });
  bindOne("ps_ui_window_select", [](uint64_t window) { return ps_ui_window_select(window); });
  bindOne("ps_ui_window_content", [](uint64_t window) { return ps_ui_window_content(window); });
  bindOne("ps_ui_window_count", [] { return ps_ui_window_count(); });
  bindOne("ps_ui_window_at", [](int32_t index) { return ps_ui_window_at(index); });
  bindOne("ps_ui_window_set_path", [](uint64_t window, embed::HostTextView path) {
    return ps_ui_window_set_path(window, text(path).c_str());
  });
  bindOne("ps_ui_window_path", [](uint64_t window) { return embed::HostText(ps_ui_window_path(window)); });
  bindOne("ps_ui_window_has_path", [](uint64_t window) { return ps_ui_window_has_path(window); });
  bindOne("ps_ui_text_view_clear_styles", [](uint64_t view) { return ps_ui_text_view_clear_styles(view); });
  bindOne("ps_ui_text_view_add_style", [](uint64_t view, int32_t start, int32_t end, int32_t rgb, int32_t flags) {
    return ps_ui_text_view_add_style(view, start, end, rgb, flags);
  });
  bindOne("ps_ui_text_view_highlight", [](uint64_t view, embed::HostTextView path) {
    return ps_ui_text_view_highlight(view, text(path).c_str());
  });
  bindOne("ps_ui_last_error", [] { return embed::HostText(ps_ui_last_error()); });

  bindOne("ps_ui_menu_create", [](std::string_view title) { return ps_ui_menu_create(text(title).c_str()); });
  bindOne("ps_ui_menu_add_item",
          [](uint64_t menu, std::string_view title, std::string_view shortcut, int32_t commandId) {
            return ps_ui_menu_add_item(menu, text(title).c_str(), text(shortcut).c_str(), commandId);
          });
  bindOne("ps_ui_menu_set_checked", [](uint64_t menu, int32_t commandId, bool checked) {
    return ps_ui_menu_set_checked(menu, commandId, checked);
  });
  bindOne("ps_ui_menu_set_enabled", [](uint64_t menu, int32_t commandId, bool enabled) {
    return ps_ui_menu_set_enabled(menu, commandId, enabled);
  });
  bindOne("ps_ui_menu_add_submenu", [](uint64_t menu, std::string_view title, uint64_t submenu) {
    return ps_ui_menu_add_submenu(menu, text(title).c_str(), submenu);
  });
  bindOne("ps_ui_menu_clear", [](uint64_t menu) { return ps_ui_menu_clear(menu); });
  bindOne("ps_ui_menu_add_recent_files", [](uint64_t menu, int32_t firstCommandId, int32_t maxItems) {
    return ps_ui_menu_add_recent_files(menu, firstCommandId, maxItems);
  });
  bindOne("ps_ui_recent_add", [](embed::HostTextView path) { return ps_ui_recent_add(text(path).c_str()); });
  bindOne("ps_ui_recent_path", [](int32_t index) { return embed::HostText(ps_ui_recent_path(index)); });
  bindOne("ps_ui_recent_clear", [] { return ps_ui_recent_clear(); });
  bindOne("ps_ui_pref_get_int", [](std::string_view key, int32_t fallback) {
    return ps_ui_pref_get_int(text(key).c_str(), fallback);
  });
  bindOne("ps_ui_pref_set_int", [](std::string_view key, int32_t value) {
    return ps_ui_pref_set_int(text(key).c_str(), value);
  });
  bindOne("ps_ui_pref_list_clear", [](std::string_view key) { return ps_ui_pref_list_clear(text(key).c_str()); });
  bindOne("ps_ui_pref_list_add", [](std::string_view key, embed::HostTextView item) {
    return ps_ui_pref_list_add(text(key).c_str(), text(item).c_str());
  });
  bindOne("ps_ui_pref_list_count", [](std::string_view key) { return ps_ui_pref_list_count(text(key).c_str()); });
  bindOne("ps_ui_pref_list_get", [](std::string_view key, int32_t index) {
    return embed::HostText(ps_ui_pref_list_get(text(key).c_str(), index));
  });
  bindOne("ps_ui_pref_get_bool", [](std::string_view key, bool fallback) {
    return ps_ui_pref_get_bool(text(key).c_str(), fallback);
  });
  bindOne("ps_ui_pref_set_bool", [](std::string_view key, bool value) {
    return ps_ui_pref_set_bool(text(key).c_str(), value);
  });
  bindOne("ps_ui_menu_add_separator", [](uint64_t menu) { return ps_ui_menu_add_separator(menu); });
  bindOne("ps_ui_menu_add_standard",
          [](uint64_t menu, int32_t standardId) { return ps_ui_menu_add_standard(menu, standardId); });
  bindOne("ps_ui_menu_bar_add", [](uint64_t menu) { return ps_ui_menu_bar_add(menu); });
  bindOne("ps_ui_menu_bar_add_role",
          [](uint64_t menu, int32_t role) { return ps_ui_menu_bar_add_role(menu, role); });

  bindOne("ps_ui_open_panel", [](std::string_view title) { return embed::HostText(ps_ui_open_panel(text(title).c_str())); });
  bindOne("ps_ui_save_panel", [](std::string_view title, std::string_view suggestedName) {
    return embed::HostText(ps_ui_save_panel(text(title).c_str(), text(suggestedName).c_str()));
  });
  bindOne("ps_ui_open_folder_panel", [](std::string_view title) {
    return embed::HostText(ps_ui_open_folder_panel(text(title).c_str()));
  });
  bindOne("ps_ui_folder_watch",
          [](embed::HostTextView path) { return ps_ui_folder_watch(text(path).c_str()); });
  bindOne("ps_ui_folder_unwatch", [](uint64_t watch) { return ps_ui_folder_unwatch(watch); });
  bindOne("ps_ui_event_folder_change", [] { return ps_ui_event_folder_change(); });
  bindOne("ps_ui_process_start",
          [](embed::HostTextView program,
             embed::HostTextView arguments,
             embed::HostTextView folder,
             int32_t timeoutMs) {
            return ps_ui_process_start(
                text(program).c_str(), text(arguments).c_str(), text(folder).c_str(), timeoutMs);
          });
  bindOne("ps_ui_process_start_ex",
          [](embed::HostTextView program,
             embed::HostTextView arguments,
             embed::HostTextView environment,
             embed::HostTextView folder,
             int32_t timeoutMs) {
            return ps_ui_process_start_ex(text(program).c_str(),
                                          text(arguments).c_str(),
                                          text(environment).c_str(),
                                          text(folder).c_str(),
                                          timeoutMs);
          });
  bindOne("ps_ui_process_pid", [](uint64_t process) { return ps_ui_process_pid(process); });
  bindOne("ps_ui_process_write", [](uint64_t process, embed::HostTextView input) {
    return ps_ui_process_write(process, text(input).c_str());
  });
  bindOne("ps_ui_process_close_input",
          [](uint64_t process) { return ps_ui_process_close_input(process); });
  bindOne("ps_ui_process_stop", [](uint64_t process) { return ps_ui_process_stop(process); });
  bindOne("ps_ui_event_process_stream", [] { return ps_ui_event_process_stream(); });
  bindOne("ps_ui_event_process_status", [] { return ps_ui_event_process_status(); });
  bindOne("ps_ui_event_process_timed_out", [] { return ps_ui_event_process_timed_out(); });
  bindOne("ps_ui_tree_create", [] { return ps_ui_tree_create(); });
  bindOne("ps_ui_tree_set_root", [](uint64_t tree, embed::HostTextView path) {
    return ps_ui_tree_set_root(tree, text(path).c_str());
  });
  bindOne("ps_ui_tree_item_changed", [](uint64_t tree, embed::HostTextView path) {
    return ps_ui_tree_item_changed(tree, text(path).c_str());
  });
  bindOne("ps_ui_tree_set_expanded", [](uint64_t tree, embed::HostTextView path, bool expanded) {
    return ps_ui_tree_set_expanded(tree, text(path).c_str(), expanded);
  });
  bindOne("ps_ui_window_set_sidebar",
          [](uint64_t window, uint64_t tree) { return ps_ui_window_set_sidebar(window, tree); });
  bindOne("ps_ui_window_set_development_area", [](uint64_t window, bool shown) {
    return ps_ui_window_set_development_area(window, shown);
  });
  bindOne("ps_ui_display_create", [](uint64_t window) { return ps_ui_display_create(window); });
  bindOne("ps_ui_display_area_width",
          [](uint64_t display) { return ps_ui_display_area_width(display); });
  bindOne("ps_ui_display_clear", [](uint64_t display) { return ps_ui_display_clear(display); });
  bindOne("ps_ui_display_set_size", [](uint64_t display, int32_t width, int32_t height) {
    return ps_ui_display_set_size(display, width, height);
  });
  bindOne("ps_ui_display_add_box",
          [](uint64_t display,
             uint64_t parent,
             int32_t x,
             int32_t y,
             int32_t width,
             int32_t height,
             embed::HostTextView color,
             embed::HostTextView id) {
            return ps_ui_display_add_box(
                display, parent, x, y, width, height, text(color).c_str(), text(id).c_str());
          });
  bindOne("ps_ui_display_add_label",
          [](uint64_t display,
             uint64_t parent,
             int32_t x,
             int32_t y,
             int32_t width,
             int32_t height,
             embed::HostTextView color,
             embed::HostTextView label) {
            return ps_ui_display_add_label(
                display, parent, x, y, width, height, text(color).c_str(), text(label).c_str());
          });
  bindOne("ps_ui_display_set_tooltip",
          [](uint64_t display, uint64_t node, embed::HostTextView tip) {
            return ps_ui_display_set_tooltip(display, node, text(tip).c_str());
          });
  bindOne("ps_ui_display_add_badge",
          [](uint64_t display,
             uint64_t parent,
             int32_t x,
             int32_t y,
             int32_t width,
             int32_t height,
             embed::HostTextView color,
             embed::HostTextView label) {
            return ps_ui_display_add_badge(
                display, parent, x, y, width, height, text(color).c_str(), text(label).c_str());
          });
  bindOne("ps_ui_text_view_goto_line",
          [](uint64_t view, int32_t line) { return ps_ui_text_view_goto_line(view, line); });
  bindOne("ps_ui_text_view_cursor_line",
          [](uint64_t view) { return ps_ui_text_view_cursor_line(view); });
  bindOne("ps_ui_text_view_first_line",
          [](uint64_t view) { return ps_ui_text_view_first_line(view); });
  bindOne("ps_ui_text_view_set_first_line",
          [](uint64_t view, int32_t line) { return ps_ui_text_view_set_first_line(view, line); });
  bindOne("ps_ui_text_view_replace_range",
          [](uint64_t view,
             int32_t startLine,
             int32_t startColumn,
             int32_t endLine,
             int32_t endColumn,
             embed::HostTextView value) {
            return ps_ui_text_view_replace_range(
                view, startLine, startColumn, endLine, endColumn, text(value).c_str());
          });
  bindOne("ps_ui_note_step",
          [](embed::HostTextView step) { return ps_ui_note_step(text(step).c_str()); });
  bindOne("ps_ui_path_is_folder",
          [](embed::HostTextView path) { return ps_ui_path_is_folder(text(path).c_str()); });
  bindOne("ps_ui_project_entry", [](embed::HostTextView folder) {
    return embed::HostText(ps_ui_project_entry(text(folder).c_str()));
  });
  bindOne("ps_ui_read_text", [](embed::HostTextView path) {
    return embed::HostText(ps_ui_read_text(text(path).c_str()));
  });
  bindOne("ps_ui_write_text", [](embed::HostTextView path, embed::HostTextView contents) {
    return ps_ui_write_text(text(path).c_str(), text(contents).c_str());
  });
  bindOne("ps_ui_today", [] { return embed::HostText(ps_ui_today()); });
  bindOne("ps_ui_path_is_file",
          [](embed::HostTextView path) { return ps_ui_path_is_file(text(path).c_str()); });
  bindOne("ps_ui_panel_chosen", [] { return ps_ui_panel_chosen(); });
  bindOne("ps_ui_alert",[](std::string_view message, embed::HostTextView detail, std::string_view buttons) {
    return ps_ui_alert(text(message).c_str(), text(detail).c_str(), text(buttons).c_str());
  });

  bindOne("ps_ui_text_field_create",
          [](uint64_t parent, embed::HostTextView placeholder, embed::HostTextView initialText) {
            return ps_ui_text_field_create(parent, text(placeholder).c_str(), text(initialText).c_str());
          });
  bindOne("ps_ui_search_field_create",
          [](uint64_t parent, embed::HostTextView placeholder, embed::HostTextView initialText) {
            return ps_ui_search_field_create(parent, text(placeholder).c_str(), text(initialText).c_str());
          });
  bindOne("ps_ui_text_field_get_text",
          [](uint64_t field) { return embed::HostText(ps_ui_text_field_get_text(field)); });
  bindOne("ps_ui_text_field_set_text", [](uint64_t field, embed::HostTextView value) {
    return ps_ui_text_field_set_text(field, text(value).c_str());
  });

  bindOne("ps_ui_table_create", [](uint64_t parent, embed::HostTextView columnsUs) {
    return ps_ui_table_create(parent, text(columnsUs).c_str());
  });
  bindOne("ps_ui_table_clear", [](uint64_t table) { return ps_ui_table_clear(table); });
  bindOne("ps_ui_table_add_row", [](uint64_t table, embed::HostTextView rowId, embed::HostTextView cellsUs) {
    return ps_ui_table_add_row(table, text(rowId).c_str(), text(cellsUs).c_str());
  });
  bindOne("ps_ui_table_selected_row",
          [](uint64_t table) { return embed::HostText(ps_ui_table_selected_row(table)); });
  bindOne("ps_ui_table_set_selected_row", [](uint64_t table, embed::HostTextView rowId) {
    return ps_ui_table_set_selected_row(table, text(rowId).c_str());
  });
  bindOne("ps_ui_table_set_context_menu", [](uint64_t table, embed::HostTextView itemsUs) {
    return ps_ui_table_set_context_menu(table, text(itemsUs).c_str());
  });

  bindOne("ps_ui_progress_create",
          [](uint64_t parent, bool indeterminate) { return ps_ui_progress_create(parent, indeterminate); });
  bindOne("ps_ui_progress_set_value",
          [](uint64_t progress, double percent) { return ps_ui_progress_set_value(progress, percent); });
  bindOne("ps_ui_progress_set_indeterminate", [](uint64_t progress, bool indeterminate) {
    return ps_ui_progress_set_indeterminate(progress, indeterminate);
  });
  bindOne("ps_ui_progress_start", [](uint64_t progress) { return ps_ui_progress_start(progress); });
  bindOne("ps_ui_progress_stop", [](uint64_t progress) { return ps_ui_progress_stop(progress); });

  bindOne("ps_ui_pane_split_create",
          [](uint64_t parent, bool vertical) { return ps_ui_pane_split_create(parent, vertical); });
  bindOne("ps_ui_pane_split_add_pane",
          [](uint64_t split, int32_t minSize, int32_t idealSize, int32_t holdingPriority, bool vibrantSidebar) {
            return ps_ui_pane_split_add_pane(split, minSize, idealSize, holdingPriority, vibrantSidebar);
          });
  bindOne("ps_ui_vstack_create", [](uint64_t parent, int32_t spacing, int32_t padding) {
    return ps_ui_vstack_create(parent, spacing, padding);
  });
  bindOne("ps_ui_hstack_create", [](uint64_t parent, int32_t spacing, int32_t padding) {
    return ps_ui_hstack_create(parent, spacing, padding);
  });
  bindOne("ps_ui_spacer_create", [](uint64_t parent) { return ps_ui_spacer_create(parent); });
  bindOne("ps_ui_divider_create", [](uint64_t parent, bool vertical) { return ps_ui_divider_create(parent, vertical); });
  bindOne("ps_ui_scroll_view_create", [](uint64_t parent) { return ps_ui_scroll_view_create(parent); });
  bindOne("ps_ui_container_add",
          [](uint64_t container, uint64_t child) { return ps_ui_container_add(container, child); });

  bindOne("ps_ui_rich_list_create", [](uint64_t parent, int32_t style) { return ps_ui_rich_list_create(parent, style); });
  bindOne("ps_ui_rich_list_clear", [](uint64_t list) { return ps_ui_rich_list_clear(list); });
  bindOne("ps_ui_rich_list_add_item",
          [](uint64_t list,
             embed::HostTextView itemId,
             embed::HostTextView title,
             embed::HostTextView subtitle,
             embed::HostTextView meta,
             embed::HostTextView badge,
             embed::HostTextView colorHex) {
            return ps_ui_rich_list_add_item(list,
                                            text(itemId).c_str(),
                                            text(title).c_str(),
                                            text(subtitle).c_str(),
                                            text(meta).c_str(),
                                            text(badge).c_str(),
                                            text(colorHex).c_str());
          });
  bindOne("ps_ui_rich_list_add_tree_item",
          [](uint64_t list,
             embed::HostTextView itemId,
             int32_t depth,
             bool hasChildren,
             bool expanded,
             embed::HostTextView title,
             embed::HostTextView subtitle,
             embed::HostTextView meta,
             embed::HostTextView badge,
             embed::HostTextView colorHex) {
            return ps_ui_rich_list_add_tree_item(list,
                                                 text(itemId).c_str(),
                                                 depth,
                                                 hasChildren,
                                                 expanded,
                                                 text(title).c_str(),
                                                 text(subtitle).c_str(),
                                                 text(meta).c_str(),
                                                 text(badge).c_str(),
                                                 text(colorHex).c_str());
          });
  bindOne("ps_ui_rich_list_selected_id",
          [](uint64_t list) { return embed::HostText(ps_ui_rich_list_selected_id(list)); });
  bindOne("ps_ui_rich_list_set_selected_id", [](uint64_t list, embed::HostTextView itemId) {
    return ps_ui_rich_list_set_selected_id(list, text(itemId).c_str());
  });
  bindOne("ps_ui_rich_list_set_context_menu", [](uint64_t list, embed::HostTextView itemsUs) {
    return ps_ui_rich_list_set_context_menu(list, text(itemsUs).c_str());
  });

  bindOne("ps_ui_segmented_bar_create",
          [](uint64_t parent, int32_t height) { return ps_ui_segmented_bar_create(parent, height); });
  bindOne("ps_ui_segmented_bar_set_segments", [](uint64_t bar, embed::HostTextView segmentsUs) {
    return ps_ui_segmented_bar_set_segments(bar, text(segmentsUs).c_str());
  });

  bindOne("ps_ui_label_set_style", [](uint64_t label, int32_t style) { return ps_ui_label_set_style(label, style); });
  bindOne("ps_ui_label_set_color", [](uint64_t label, embed::HostTextView colorHex) {
    return ps_ui_label_set_color(label, text(colorHex).c_str());
  });
  bindOne("ps_ui_button_set_style", [](uint64_t button, int32_t style) { return ps_ui_button_set_style(button, style); });
  bindOne("ps_ui_button_set_symbol", [](uint64_t button, embed::HostTextView symbolName) {
    return ps_ui_button_set_symbol(button, text(symbolName).c_str());
  });
  bindOne("ps_ui_button_set_active", [](uint64_t button, bool active) {
    return ps_ui_button_set_active(button, active);
  });
  bindOne("ps_ui_button_set_tint", [](uint64_t button, embed::HostTextView colorHex) {
    return ps_ui_button_set_tint(button, text(colorHex).c_str());
  });
  bindOne("ps_ui_button_set_menu", [](uint64_t button, uint64_t menu) {
    return ps_ui_button_set_menu(button, menu);
  });
  bindOne("ps_ui_widget_set_tooltip", [](uint64_t widget, embed::HostTextView tooltip) {
    return ps_ui_widget_set_tooltip(widget, text(tooltip).c_str());
  });
  bindOne("ps_ui_widget_set_visible",
          [](uint64_t widget, bool visible) { return ps_ui_widget_set_visible(widget, visible); });
  bindOne("ps_ui_widget_set_enabled",
          [](uint64_t widget, bool enabled) { return ps_ui_widget_set_enabled(widget, enabled); });
  bindOne("ps_ui_widget_focus", [](uint64_t widget) { return ps_ui_widget_focus(widget); });

  bindOne("ps_ui_text_area_create",
          [](uint64_t parent, embed::HostTextView placeholder, embed::HostTextView initialText, int32_t height) {
            return ps_ui_text_area_create(parent, text(placeholder).c_str(), text(initialText).c_str(), height);
          });
  bindOne("ps_ui_text_area_get_text",
          [](uint64_t area) { return embed::HostText(ps_ui_text_area_get_text(area)); });
  bindOne("ps_ui_text_area_set_text", [](uint64_t area, embed::HostTextView value) {
    return ps_ui_text_area_set_text(area, text(value).c_str());
  });

  bindOne("ps_ui_date_picker_create",
          [](uint64_t parent, embed::HostTextView initialIsoDate, bool graphicalCalendar) {
            return ps_ui_date_picker_create(
                parent, text(initialIsoDate).c_str(), graphicalCalendar);
          });
  bindOne("ps_ui_date_picker_get_date",
          [](uint64_t picker) { return embed::HostText(ps_ui_date_picker_get_date(picker)); });
  bindOne("ps_ui_date_picker_set_date", [](uint64_t picker, embed::HostTextView isoDate) {
    return ps_ui_date_picker_set_date(picker, text(isoDate).c_str());
  });

  bindOne("ps_ui_post_progress",
          [](uint64_t opId, int32_t stepIndex, int32_t percent, embed::HostTextView detail, bool done, bool ok) {
            return ps_ui_post_progress(opId, stepIndex, percent, text(detail).c_str(), done, ok);
          });
  bindOne("ps_ui_wake", [] { ps_ui_wake(); });
  bindOne("ps_ui_event_progress_percent", [] { return ps_ui_event_progress_percent(); });
  bindOne("ps_ui_event_progress_done", [] { return ps_ui_event_progress_done(); });
  bindOne("ps_ui_event_progress_ok", [] { return ps_ui_event_progress_ok(); });
  bindOne("ps_ui_progress_reset_cancel", [](uint64_t opId) { return ps_ui_progress_reset_cancel(opId); });
  bindOne("ps_ui_progress_request_cancel", [](uint64_t opId) { return ps_ui_progress_request_cancel(opId); });
  bindOne("ps_ui_progress_is_cancelled", [](uint64_t opId) { return ps_ui_progress_is_cancelled(opId); });

  bindOne("ps_ui_slot_create", [](uint64_t parent) { return ps_ui_slot_create(parent); });
  bindOne("ps_ui_slot_set_content",
          [](uint64_t slot, uint64_t child) { return ps_ui_slot_set_content(slot, child); });

  bindOne("ps_ui_tab_bar_create", [](uint64_t parent) { return ps_ui_tab_bar_create(parent); });
  bindOne("ps_ui_tab_bar_clear", [](uint64_t bar) { return ps_ui_tab_bar_clear(bar); });
  bindOne("ps_ui_tab_bar_add_tab",
          [](uint64_t bar,
             embed::HostTextView tabId,
             embed::HostTextView title,
             embed::HostTextView tooltip,
             bool dirty) {
            return ps_ui_tab_bar_add_tab(
                bar, text(tabId).c_str(), text(title).c_str(), text(tooltip).c_str(), dirty);
          });
  bindOne("ps_ui_tab_bar_set_tab_dirty", [](uint64_t bar, embed::HostTextView tabId, bool dirty) {
    return ps_ui_tab_bar_set_tab_dirty(bar, text(tabId).c_str(), dirty);
  });
  bindOne("ps_ui_tab_bar_set_selected_id", [](uint64_t bar, embed::HostTextView tabId) {
    return ps_ui_tab_bar_set_selected_id(bar, text(tabId).c_str());
  });
  bindOne("ps_ui_tab_bar_selected_id",
          [](uint64_t bar) { return embed::HostText(ps_ui_tab_bar_selected_id(bar)); });
  bindOne("ps_ui_tab_bar_set_context_menu", [](uint64_t bar, embed::HostTextView itemsUs) {
    return ps_ui_tab_bar_set_context_menu(bar, text(itemsUs).c_str());
  });

  bindOne("ps_ui_terminal_create", [](uint64_t parent) { return ps_ui_terminal_create(parent); });
  bindOne("ps_ui_terminal_destroy", [](uint64_t terminal) { return ps_ui_terminal_destroy(terminal); });
  bindOne("ps_ui_terminal_start",
          [](uint64_t terminal,
             embed::HostTextView shellProgram,
             embed::HostTextView workingFolder,
             embed::HostTextView environmentUs) {
            return ps_ui_terminal_start(terminal,
                                        text(shellProgram).c_str(),
                                        text(workingFolder).c_str(),
                                        text(environmentUs).c_str());
          });
  bindOne("ps_ui_terminal_start_ex",
          [](uint64_t terminal,
             embed::HostTextView program,
             embed::HostTextView argumentsUs,
             embed::HostTextView workingFolder,
             embed::HostTextView environmentUs) {
            return ps_ui_terminal_start_ex(terminal,
                                           text(program).c_str(),
                                           text(argumentsUs).c_str(),
                                           text(workingFolder).c_str(),
                                           text(environmentUs).c_str());
          });
  bindOne("ps_ui_terminal_write", [](uint64_t terminal, embed::HostTextView data) {
    return ps_ui_terminal_write(terminal, text(data).c_str());
  });
  bindOne("ps_ui_terminal_clear", [](uint64_t terminal) { return ps_ui_terminal_clear(terminal); });
  bindOne("ps_ui_terminal_stop", [](uint64_t terminal) { return ps_ui_terminal_stop(terminal); });
  bindOne("ps_ui_terminal_is_running", [](uint64_t terminal) { return ps_ui_terminal_is_running(terminal); });
  bindOne("ps_ui_terminal_get_text",
          [](uint64_t terminal) { return embed::HostText(ps_ui_terminal_get_text(terminal)); });
  bindOne("ps_ui_terminal_idle_ms",
          [](uint64_t terminal) { return ps_ui_terminal_idle_ms(terminal); });

  // Canvases, timers, images, audio and HTTP (PS_UI_FEATURE_CANVAS, _AUDIO, _HTTP).
  bindOne("ps_ui_canvas_create", [](uint64_t window, bool underTitlebar) {
    return ps_ui_canvas_create(window, underTitlebar);
  });
  bindOne("ps_ui_canvas_width", [](uint64_t canvas) { return ps_ui_canvas_width(canvas); });
  bindOne("ps_ui_canvas_height", [](uint64_t canvas) { return ps_ui_canvas_height(canvas); });
  bindOne("ps_ui_canvas_set_design",
          [](uint64_t canvas,
             double width,
             double height,
             double minHeight,
             double maxHeight,
             double minScale,
             double maxScale) {
            return ps_ui_canvas_set_design(
                canvas, width, height, minHeight, maxHeight, minScale, maxScale);
          });
  bindOne("ps_ui_canvas_scale", [](uint64_t canvas) { return ps_ui_canvas_scale(canvas); });
  bindOne("ps_ui_canvas_place",
          [](uint64_t canvas, uint64_t widget, double x, double y, double width, double height) {
            return ps_ui_canvas_place(canvas, widget, x, y, width, height);
          });
  bindOne("ps_ui_text_field_set_plain", [](uint64_t field, double size, uint64_t color) {
    return ps_ui_text_field_set_plain(field, size, color);
  });
  bindOne("ps_ui_secure_field_create",
          [](embed::HostTextView placeholder, embed::HostTextView initialText) {
            return ps_ui_secure_field_create(text(placeholder).c_str(), text(initialText).c_str());
          });
  bindOne("ps_ui_open_url",
          [](embed::HostTextView url) { return ps_ui_open_url(text(url).c_str()); });
  bindOne("ps_ui_http_set_timeout", [](double seconds) { return ps_ui_http_set_timeout(seconds); });
  bindOne("ps_ui_canvas_begin", [](uint64_t canvas) { return ps_ui_canvas_begin(canvas); });
  bindOne("ps_ui_canvas_end", [](uint64_t canvas) { return ps_ui_canvas_end(canvas); });
  bindOne("ps_ui_canvas_fill_rect",
          [](uint64_t canvas,
             double x,
             double y,
             double width,
             double height,
             double radius,
             uint64_t color) {
            return ps_ui_canvas_fill_rect(canvas, x, y, width, height, radius, color);
          });
  bindOne("ps_ui_canvas_stroke_rect",
          [](uint64_t canvas,
             double x,
             double y,
             double width,
             double height,
             double radius,
             double lineWidth,
             uint64_t color) {
            return ps_ui_canvas_stroke_rect(canvas, x, y, width, height, radius, lineWidth, color);
          });
  bindOne("ps_ui_canvas_fill_gradient",
          [](uint64_t canvas,
             double x,
             double y,
             double width,
             double height,
             double radius,
             uint64_t from,
             uint64_t to,
             bool vertical) {
            return ps_ui_canvas_fill_gradient(
                canvas, x, y, width, height, radius, from, to, vertical);
          });
  bindOne("ps_ui_canvas_shadow",
          [](uint64_t canvas,
             double x,
             double y,
             double width,
             double height,
             double radius,
             double blur,
             double offsetY,
             uint64_t color) {
            return ps_ui_canvas_shadow(canvas, x, y, width, height, radius, blur, offsetY, color);
          });
  bindOne("ps_ui_canvas_fill_circle",
          [](uint64_t canvas, double cx, double cy, double radius, uint64_t color) {
            return ps_ui_canvas_fill_circle(canvas, cx, cy, radius, color);
          });
  bindOne(
      "ps_ui_canvas_stroke_circle",
      [](uint64_t canvas, double cx, double cy, double radius, double lineWidth, uint64_t color) {
        return ps_ui_canvas_stroke_circle(canvas, cx, cy, radius, lineWidth, color);
      });
  bindOne(
      "ps_ui_canvas_line",
      [](uint64_t canvas,
         double x1,
         double y1,
         double x2,
         double y2,
         double lineWidth,
         uint64_t color) { return ps_ui_canvas_line(canvas, x1, y1, x2, y2, lineWidth, color); });
  bindOne("ps_ui_canvas_fill_triangle",
          [](uint64_t canvas,
             double x1,
             double y1,
             double x2,
             double y2,
             double x3,
             double y3,
             uint64_t color) {
            return ps_ui_canvas_fill_triangle(canvas, x1, y1, x2, y2, x3, y3, color);
          });
  bindOne("ps_ui_canvas_text",
          [](uint64_t canvas,
             double x,
             double y,
             double size,
             int32_t weight,
             uint64_t color,
             int32_t align,
             double tracking,
             embed::HostTextView value) {
            return ps_ui_canvas_text(
                canvas, x, y, size, weight, color, align, tracking, text(value).c_str());
          });
  bindOne(
      "ps_ui_canvas_text_width",
      [](uint64_t canvas, double size, int32_t weight, double tracking, embed::HostTextView value) {
        return ps_ui_canvas_text_width(canvas, size, weight, tracking, text(value).c_str());
      });
  bindOne("ps_ui_canvas_image",
          [](uint64_t canvas,
             uint64_t image,
             double x,
             double y,
             double width,
             double height,
             double radius,
             double opacity) {
            return ps_ui_canvas_image(canvas, image, x, y, width, height, radius, opacity);
          });
  bindOne("ps_ui_canvas_push_clip",
          [](uint64_t canvas, double x, double y, double width, double height, double radius) {
            return ps_ui_canvas_push_clip(canvas, x, y, width, height, radius);
          });
  bindOne("ps_ui_canvas_push_transform", [](uint64_t canvas, double dx, double dy, double angle) {
    return ps_ui_canvas_push_transform(canvas, dx, dy, angle);
  });
  bindOne("ps_ui_canvas_pop", [](uint64_t canvas) { return ps_ui_canvas_pop(canvas); });
  bindOne("ps_ui_canvas_set_cursor",
          [](uint64_t canvas, int32_t cursor) { return ps_ui_canvas_set_cursor(canvas, cursor); });
  bindOne("ps_ui_canvas_focus", [](uint64_t canvas) { return ps_ui_canvas_focus(canvas); });
  bindOne("ps_ui_canvas_popup_menu", [](uint64_t canvas, uint64_t menu, double x, double y) {
    return ps_ui_canvas_popup_menu(canvas, menu, x, y);
  });
  bindOne("ps_ui_event_scroll_x", [] { return ps_ui_event_scroll_x(); });
  bindOne("ps_ui_event_scroll_y", [] { return ps_ui_event_scroll_y(); });
  bindOne("ps_ui_window_set_content_size", [](uint64_t window, int32_t width, int32_t height) {
    return ps_ui_window_set_content_size(window, width, height);
  });
  bindOne("ps_ui_window_set_size_limits",
          [](uint64_t window,
             int32_t minWidth,
             int32_t minHeight,
             int32_t maxWidth,
             int32_t maxHeight) {
            return ps_ui_window_set_size_limits(window, minWidth, minHeight, maxWidth, maxHeight);
          });
  bindOne("ps_ui_timer_start", [](int32_t intervalMs) { return ps_ui_timer_start(intervalMs); });
  bindOne("ps_ui_timer_stop", [](uint64_t timer) { return ps_ui_timer_stop(timer); });
  bindOne("ps_ui_clock_ms", [] { return ps_ui_clock_ms(); });
  bindOne("ps_ui_unix_time", [] { return ps_ui_unix_time(); });
  bindOne("ps_ui_image_load",
          [](embed::HostTextView path) { return ps_ui_image_load(text(path).c_str()); });
  bindOne("ps_ui_image_free", [](uint64_t image) { return ps_ui_image_free(image); });
  bindOne("ps_ui_image_accent", [](uint64_t image) { return ps_ui_image_accent(image); });
  bindOne("ps_ui_image_read_begin",
          [](embed::HostTextView path) { return ps_ui_image_read_begin(text(path).c_str()); });
  bindOne("ps_ui_image_read_width", [] { return ps_ui_image_read_width(); });
  bindOne("ps_ui_image_read_height", [] { return ps_ui_image_read_height(); });
  bindOne("ps_ui_image_read_byte",
          [](int32_t index) { return ps_ui_image_read_byte(index); });
  bindOne("ps_ui_image_read_end", [] { ps_ui_image_read_end(); });
  bindOne("ps_ui_data_folder", [] { return embed::HostText(ps_ui_data_folder()); });
  bindOne("ps_ui_music_folder", [] { return embed::HostText(ps_ui_music_folder()); });
  bindOne("ps_ui_new_uuid", [] { return embed::HostText(ps_ui_new_uuid()); });
  bindOne("ps_ui_audio_create", [] { return ps_ui_audio_create(); });
  bindOne("ps_ui_audio_open", [](uint64_t player, embed::HostTextView location) {
    return ps_ui_audio_open(player, text(location).c_str());
  });
  bindOne("ps_ui_audio_play", [](uint64_t player) { return ps_ui_audio_play(player); });
  bindOne("ps_ui_audio_pause", [](uint64_t player) { return ps_ui_audio_pause(player); });
  bindOne("ps_ui_audio_stop", [](uint64_t player) { return ps_ui_audio_stop(player); });
  bindOne("ps_ui_audio_seek",
          [](uint64_t player, double seconds) { return ps_ui_audio_seek(player, seconds); });
  bindOne("ps_ui_audio_set_volume",
          [](uint64_t player, double volume) { return ps_ui_audio_set_volume(player, volume); });
  bindOne("ps_ui_audio_state", [](uint64_t player) { return ps_ui_audio_state(player); });
  bindOne("ps_ui_audio_position", [](uint64_t player) { return ps_ui_audio_position(player); });
  bindOne("ps_ui_audio_duration", [](uint64_t player) { return ps_ui_audio_duration(player); });
  bindOne("ps_ui_audio_level", [](uint64_t player, int32_t band, int32_t bands) {
    return ps_ui_audio_level(player, band, bands);
  });
  bindOne("ps_ui_audio_sample", [](uint64_t player, int32_t index, int32_t count) {
    return ps_ui_audio_sample(player, index, count);
  });
  bindOne("ps_ui_waveform_create", [](embed::HostTextView location, int32_t buckets) {
    return ps_ui_waveform_create(text(location).c_str(), buckets);
  });
  bindOne("ps_ui_waveform_value",
          [](uint64_t waveform, int32_t index) { return ps_ui_waveform_value(waveform, index); });
  bindOne("ps_ui_waveform_free", [](uint64_t waveform) { return ps_ui_waveform_free(waveform); });
  bindOne("ps_ui_media_tags", [](embed::HostTextView path) {
    return embed::HostText(ps_ui_media_tags(text(path).c_str()));
  });
  bindOne("ps_ui_media_artwork", [](embed::HostTextView path, embed::HostTextView imagePath) {
    return ps_ui_media_artwork(text(path).c_str(), text(imagePath).c_str());
  });
  bindOne("ps_ui_media_scan",
          [](embed::HostTextView folder) { return ps_ui_media_scan(text(folder).c_str()); });
  bindOne("ps_ui_http_get", [](embed::HostTextView url, embed::HostTextView headers) {
    return ps_ui_http_get(text(url).c_str(), text(headers).c_str());
  });
  bindOne("ps_ui_http_post",
          [](embed::HostTextView url, embed::HostTextView headers, embed::HostTextView body) {
            return ps_ui_http_post(text(url).c_str(), text(headers).c_str(), text(body).c_str());
          });
  bindOne("ps_ui_http_put",
          [](embed::HostTextView url, embed::HostTextView headers, embed::HostTextView body) {
            return ps_ui_http_put(text(url).c_str(), text(headers).c_str(), text(body).c_str());
          });
  bindOne("ps_ui_http_download",
          [](embed::HostTextView url, embed::HostTextView headers, embed::HostTextView path) {
            return ps_ui_http_download(
                text(url).c_str(), text(headers).c_str(), text(path).c_str());
          });

  bindOne("ps_ui_text_view_cursor_column",
          [](uint64_t view) { return ps_ui_text_view_cursor_column(view); });
  bindOne("ps_ui_text_view_goto_position", [](uint64_t view, int32_t line, int32_t column) {
    return ps_ui_text_view_goto_position(view, line, column);
  });
  bindOne("ps_ui_text_view_set_diagnostics", [](uint64_t view, embed::HostTextView diagnosticsUs) {
    return ps_ui_text_view_set_diagnostics(view, text(diagnosticsUs).c_str());
  });

  bindOne("ps_ui_lsp_start",
          [](embed::HostTextView serverProgram,
             embed::HostTextView argumentsUs,
             embed::HostTextView rootPath,
             embed::HostTextView environmentUs) {
            return ps_ui_lsp_start(text(serverProgram).c_str(),
                                   text(argumentsUs).c_str(),
                                   text(rootPath).c_str(),
                                   text(environmentUs).c_str());
          });
  bindOne("ps_ui_lsp_stop", [](uint64_t lsp) { return ps_ui_lsp_stop(lsp); });
  bindOne("ps_ui_lsp_is_running", [](uint64_t lsp) { return ps_ui_lsp_is_running(lsp); });
  bindOne("ps_ui_lsp_did_open",
          [](uint64_t lsp,
             embed::HostTextView filePath,
             embed::HostTextView languageId,
             embed::HostTextView docText) {
            return ps_ui_lsp_did_open(
                lsp, text(filePath).c_str(), text(languageId).c_str(), text(docText).c_str());
          });
  bindOne("ps_ui_lsp_did_change",
          [](uint64_t lsp, embed::HostTextView filePath, embed::HostTextView docText) {
            return ps_ui_lsp_did_change(lsp, text(filePath).c_str(), text(docText).c_str());
          });
  bindOne("ps_ui_lsp_did_save", [](uint64_t lsp, embed::HostTextView filePath) {
    return ps_ui_lsp_did_save(lsp, text(filePath).c_str());
  });
  bindOne("ps_ui_lsp_did_close", [](uint64_t lsp, embed::HostTextView filePath) {
    return ps_ui_lsp_did_close(lsp, text(filePath).c_str());
  });
  bindOne("ps_ui_lsp_request_definition",
          [](uint64_t lsp, embed::HostTextView filePath, int32_t line, int32_t column) {
            return ps_ui_lsp_request_definition(lsp, text(filePath).c_str(), line, column);
          });
  bindOne("ps_ui_lsp_request_hover",
          [](uint64_t lsp, embed::HostTextView filePath, int32_t line, int32_t column) {
            return ps_ui_lsp_request_hover(lsp, text(filePath).c_str(), line, column);
          });
}

const char *typeName(embed::HostType type) {
  switch (type) {
  case embed::HostType::Void:
    return "void";
  case embed::HostType::I32:
    return "i32";
  case embed::HostType::I64:
    return "i64";
  case embed::HostType::U64:
    return "u64";
  case embed::HostType::F32:
    return "f32";
  case embed::HostType::F64:
    return "f64";
  case embed::HostType::Bool:
    return "bool";
  case embed::HostType::String:
    return "string";
  case embed::HostType::U8:
    return "u8";
  case embed::HostType::Text:
    return "text";
  }
  return "?";
}

bool isThreadSafeNativeUiFunction(std::string_view name) {
  return name == "ps_ui_post_progress" || name == "ps_ui_wake" ||
         name == "ps_ui_progress_reset_cancel" || name == "ps_ui_progress_request_cancel" ||
         name == "ps_ui_progress_is_cancelled" || name == "ps_ui_media_artwork" ||
         name == "ps_ui_image_load" || name == "ps_ui_image_free" || name == "ps_ui_image_accent";
}

} // namespace

// Every UI function belongs to the thread that initialized the UI, except the thread-safe progress posting,
// cancellation, artwork extraction, and image load/accent/free functions, which can be called from any thread
// (including worker threads).
void bindNativeUi(embed::ScriptEngine &engine) {
  forEachBinding([&engine](const char *name, auto callable) {
    engine.bind(name, std::move(callable));
    engine.setHostThreading(name,
                            isThreadSafeNativeUiFunction(name) ? embed::HostThreading::Reentrant
                                                               : embed::HostThreading::MainThreadOnly);
  });
}

void bindNativeUi(embed::Script &script) {
  forEachBinding([&script](const char *name, auto callable) {
    script.bind(name, std::move(callable));
    script.setHostThreading(name,
                            isThreadSafeNativeUiFunction(name) ? embed::HostThreading::Reentrant
                                                               : embed::HostThreading::MainThreadOnly);
  });
}

std::vector<std::string> nativeUiBindingSignatures() {
  embed::HostBindings bindings;
  forEachBinding([&bindings](const char *name, auto callable) { bindings.bind(name, std::move(callable)); });
  std::vector<std::string> signatures;
  for (const auto &entry : bindings.entries()) {
    std::string line = entry.name + "(";
    for (size_t i = 0; i < entry.parameters.size(); ++i) {
      line += (i == 0 ? "" : ", ") + std::string(typeName(entry.parameters[i]));
    }
    signatures.push_back(line + ") -> " + typeName(entry.returnType));
  }
  return signatures;
}

} // namespace primec::ui
