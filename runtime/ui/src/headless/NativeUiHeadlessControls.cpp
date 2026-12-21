#include "NativeUiHeadlessState.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

// The controls of the headless backend (labels, check boxes, pop-ups, forms and tabs), the settings window
// style, the font size of a text view and the preview's scroll lock: the part of the C ABI in
// primec/ui/NativeUi.h that builds a settings window. The widget tree, the call log and the helpers are
// NativeUiHeadlessState.h; the rest of the ABI is NativeUiHeadless.cpp.

using namespace primec::ui::headless;
using namespace primec::ui::headless::detail;

namespace {

uint64_t createControl(const std::string &call, Control::Kind kind, std::string text) {
  if (!usable()) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = kind;
  created.text = std::move(text);
  return loggedHandle(call, handle);
}

// A control that may be put into a container: it exists and nothing holds it yet.
Control *freeControl(uint64_t handle) {
  Control *c = control(handle);
  return c != nullptr && c->parent == 0 && c->ownerWindow == 0 && windowOfControl(handle) == 0 ? c : nullptr;
}

Control *controlOfKind(uint64_t handle, Control::Kind kind) {
  Control *c = usable() ? control(handle) : nullptr;
  return c != nullptr && c->kind == kind ? c : nullptr;
}

bool isLayoutContainer(const Control *c) {
  return c != nullptr &&
         (c->kind == Control::Kind::Pane || c->kind == Control::Kind::VStack || c->kind == Control::Kind::HStack ||
          c->kind == Control::Kind::ScrollView);
}

bool validWidgetParent(uint64_t parent) {
  if (parent == 0) {
    return true;
  }
  if (liveWindow(parent) != nullptr) {
    return true;
  }
  const Control *c = control(parent);
  return c != nullptr && (c->kind == Control::Kind::Form || isLayoutContainer(c));
}

void attachWidgetToParent(uint64_t handle, uint64_t parent) {
  if (parent == 0) {
    return;
  }
  Control *child = control(handle);
  if (child == nullptr) {
    return;
  }
  if (Control *form = controlOfKind(parent, Control::Kind::Form); form != nullptr) {
    Control::Row row;
    row.kind = Control::Row::Kind::Plain;
    row.control = handle;
    form->rows.push_back(std::move(row));
    child->parent = parent;
    return;
  }
  if (Control *container = control(parent); isLayoutContainer(container)) {
    container->children.push_back(handle);
    child->parent = parent;
    return;
  }
  if (Window *w = liveWindow(parent); w != nullptr) {
    child->ownerWindow = parent;
    if (w->state.content == 0) {
      w->state.content = handle;
    }
  }
}

bool validHexColor(const char *colorHex) {
  if (colorHex == nullptr) {
    return false;
  }
  const std::string s(colorHex);
  if (s.empty()) {
    return true;
  }
  if (s.front() != '#' || (s.size() != 7 && s.size() != 9)) {
    return false;
  }
  for (size_t i = 1; i < s.size(); ++i) {
    if (!std::isxdigit(static_cast<unsigned char>(s[i]))) {
      return false;
    }
  }
  return true;
}

std::vector<std::string> splitUs(const char *text) {
  std::vector<std::string> parts;
  if (text == nullptr || *text == '\0') {
    return parts;
  }
  const std::string s(text);
  for (size_t from = 0;;) {
    const size_t sep = s.find('\x1F', from);
    if (sep == std::string::npos) {
      parts.push_back(s.substr(from));
      break;
    }
    parts.push_back(s.substr(from, sep - from));
    from = sep + 1;
  }
  return parts;
}

Control *textFieldControl(uint64_t field) {
  Control *c = usable() ? control(field) : nullptr;
  if (c == nullptr || (c->kind != Control::Kind::TextField && c->kind != Control::Kind::SearchField)) {
    return nullptr;
  }
  return c;
}

void parseContextMenuEntries(const char *itemsUs, std::vector<Control::ContextMenuItem> &out) {
  out.clear();
  for (const std::string &entry : splitUs(itemsUs)) {
    const size_t tab = entry.find('\t');
    const std::string actionId = tab == std::string::npos ? entry : entry.substr(0, tab);
    if (actionId == "-") {
      out.push_back(Control::ContextMenuItem{"-", "-", true});
      continue;
    }
    if (tab == std::string::npos || tab == 0 || tab + 1 >= entry.size()) {
      continue;
    }
    out.push_back(Control::ContextMenuItem{actionId, entry.substr(tab + 1), false});
  }
}

} // namespace

namespace primec::ui::headless::detail {

bool deliverRichListDisclosure(const Action &action) {
  const Control *list = control(action.handle);
  if (list == nullptr || list->kind != Control::Kind::RichList) {
    return false;
  }
  const bool expandable = std::any_of(
      list->richListItems.begin(), list->richListItems.end(),
      [&](const Control::RichListItem &r) { return r.id == action.text && r.hasChildren; });
  if (!expandable) {
    return false;
  }
  setEvent(PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED, windowOfControl(action.handle), action.handle, 0, action.text);
  return true;
}

} // namespace primec::ui::headless::detail

extern "C" {

uint64_t ps_ui_label_create(const char *text) {
  return createControl("ps_ui_label_create(" + quote(text) + ")", Control::Kind::Label, text != nullptr ? text : "");
}

bool ps_ui_label_set_text(uint64_t label, const char *text) {
  const std::string call = "ps_ui_label_set_text(" + std::to_string(label) + ", " + quote(text) + ")";
  Control *c = controlOfKind(label, Control::Kind::Label);
  const bool ok = c != nullptr && text != nullptr;
  if (ok) {
    c->text = text;
  }
  return loggedFlag(call, ok);
}

uint64_t ps_ui_checkbox_create(const char *title, bool checked) {
  const uint64_t handle = createControl("ps_ui_checkbox_create(" + quote(title) + ", " + flag(checked) + ")",
                                        Control::Kind::CheckBox, title != nullptr ? title : "");
  if (handle != 0) {
    state().controls[handle].checked = checked;
  }
  return handle;
}

bool ps_ui_checkbox_set_checked(uint64_t checkbox, bool checked) {
  const std::string call = "ps_ui_checkbox_set_checked(" + std::to_string(checkbox) + ", " + flag(checked) + ")";
  Control *c = controlOfKind(checkbox, Control::Kind::CheckBox);
  if (c != nullptr) {
    c->checked = checked;
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_checkbox_checked(uint64_t checkbox) {
  const Control *c = controlOfKind(checkbox, Control::Kind::CheckBox);
  return loggedFlag("ps_ui_checkbox_checked(" + std::to_string(checkbox) + ")", c != nullptr && c->checked);
}

uint64_t ps_ui_button_create(const char *title) {
  return createControl("ps_ui_button_create(" + quote(title) + ")", Control::Kind::Button, title != nullptr ? title : "");
}

bool ps_ui_button_set_title(uint64_t button, const char *title) {
  const std::string call = "ps_ui_button_set_title(" + std::to_string(button) + ", " + quote(title) + ")";
  Control *c = controlOfKind(button, Control::Kind::Button);
  const bool ok = c != nullptr && title != nullptr;
  if (ok) {
    c->text = title;
  }
  return loggedFlag(call, ok);
}

uint64_t ps_ui_popup_create(void) { return createControl("ps_ui_popup_create()", Control::Kind::Popup, ""); }

bool ps_ui_popup_add_item(uint64_t popup, const char *title) {
  const std::string call = "ps_ui_popup_add_item(" + std::to_string(popup) + ", " + quote(title) + ")";
  Control *c = controlOfKind(popup, Control::Kind::Popup);
  const bool ok = c != nullptr && title != nullptr;
  if (ok) {
    c->items.push_back(title);
    if (c->selected < 0) {
      c->selected = 0; // the first item is chosen, as in a platform pop-up
    }
  }
  return loggedFlag(call, ok);
}

bool ps_ui_popup_select(uint64_t popup, int32_t index) {
  const std::string call = "ps_ui_popup_select(" + std::to_string(popup) + ", " + std::to_string(index) + ")";
  Control *c = controlOfKind(popup, Control::Kind::Popup);
  const bool ok = c != nullptr && index >= 0 && static_cast<size_t>(index) < c->items.size();
  if (ok) {
    c->selected = index;
  }
  return loggedFlag(call, ok);
}

int32_t ps_ui_popup_selected(uint64_t popup) {
  const Control *c = controlOfKind(popup, Control::Kind::Popup);
  const int32_t selected = c != nullptr ? c->selected : -1;
  return logged("ps_ui_popup_selected(" + std::to_string(popup) + ")", selected, std::to_string(selected));
}

uint64_t ps_ui_form_create(void) { return createControl("ps_ui_form_create()", Control::Kind::Form, ""); }

bool ps_ui_form_add_heading(uint64_t form, const char *title) {
  const std::string call = "ps_ui_form_add_heading(" + std::to_string(form) + ", " + quote(title) + ")";
  Control *f = controlOfKind(form, Control::Kind::Form);
  const bool ok = f != nullptr && title != nullptr;
  if (ok) {
    Control::Row row;
    row.kind = Control::Row::Kind::Heading;
    row.label = title;
    f->rows.push_back(std::move(row));
  }
  return loggedFlag(call, ok);
}

bool ps_ui_form_add_row(uint64_t form, const char *label, uint64_t controlHandle) {
  const std::string call = "ps_ui_form_add_row(" + std::to_string(form) + ", " + quote(label) + ", " +
                           std::to_string(controlHandle) + ")";
  Control *f = controlOfKind(form, Control::Kind::Form);
  Control *child = f != nullptr && controlHandle != form ? freeControl(controlHandle) : nullptr;
  const bool ok = child != nullptr && label != nullptr;
  if (ok) {
    Control::Row row;
    row.kind = Control::Row::Kind::Labelled;
    row.label = label;
    row.control = controlHandle;
    f->rows.push_back(std::move(row));
    child->parent = form;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_form_add_control(uint64_t form, uint64_t controlHandle) {
  const std::string call = "ps_ui_form_add_control(" + std::to_string(form) + ", " + std::to_string(controlHandle) + ")";
  Control *f = controlOfKind(form, Control::Kind::Form);
  Control *child = f != nullptr && controlHandle != form ? freeControl(controlHandle) : nullptr;
  if (child != nullptr) {
    Control::Row row;
    row.kind = Control::Row::Kind::Plain;
    row.control = controlHandle;
    f->rows.push_back(std::move(row));
    child->parent = form;
  }
  return loggedFlag(call, child != nullptr);
}

uint64_t ps_ui_tabs_create(void) { return createControl("ps_ui_tabs_create()", Control::Kind::Tabs, ""); }

bool ps_ui_tabs_add(uint64_t tabs, const char *title, uint64_t content) {
  const std::string call = "ps_ui_tabs_add(" + std::to_string(tabs) + ", " + quote(title) + ", " +
                           std::to_string(content) + ")";
  Control *t = controlOfKind(tabs, Control::Kind::Tabs);
  Control *page = t != nullptr && content != tabs ? freeControl(content) : nullptr;
  const bool ok = page != nullptr && title != nullptr;
  if (ok) {
    Control::Page added;
    added.title = title;
    added.content = content;
    t->pages.push_back(std::move(added));
    page->parent = tabs;
    if (t->selected < 0) {
      t->selected = 0;
    }
  }
  return loggedFlag(call, ok);
}

bool ps_ui_tabs_select(uint64_t tabs, int32_t index) {
  const std::string call = "ps_ui_tabs_select(" + std::to_string(tabs) + ", " + std::to_string(index) + ")";
  Control *t = controlOfKind(tabs, Control::Kind::Tabs);
  const bool ok = t != nullptr && index >= 0 && static_cast<size_t>(index) < t->pages.size();
  if (ok) {
    t->selected = index;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_window_set_style(uint64_t window, int32_t style) {
  const std::string call = "ps_ui_window_set_style(" + std::to_string(window) + ", " + std::to_string(style) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  // A settings window is never a tab, so a window already in a tab group stays a document.
  const bool ok = w != nullptr && (style == PS_UI_WINDOW_DOCUMENT || (style == PS_UI_WINDOW_SETTINGS && w->group == 0));
  if (ok) {
    w->state.style = style;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_text_view_set_font_size(uint64_t view, int32_t points) {
  const std::string call = "ps_ui_text_view_set_font_size(" + std::to_string(view) + ", " + std::to_string(points) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  const bool ok = v != nullptr && points >= 6 && points <= 96;
  if (ok) {
    v->fontSize = points;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_preview_set_scroll_mode(int32_t mode) {
  const std::string call = "ps_ui_preview_set_scroll_mode(" + std::to_string(mode) + ")";
  const bool ok = usable() && mode >= PS_UI_SCROLL_OFF && mode <= PS_UI_SCROLL_CURSOR;
  if (ok) {
    state().scrollMode = mode;
  }
  return loggedFlag(call, ok);
}

uint64_t ps_ui_list_create(void) { return createControl("ps_ui_list_create()", Control::Kind::List, ""); }

bool ps_ui_list_add_item(uint64_t list, const char *text) {
  const std::string call = "ps_ui_list_add_item(" + std::to_string(list) + ", " + quote(text) + ")";
  Control *c = controlOfKind(list, Control::Kind::List);
  const bool ok = c != nullptr && text != nullptr;
  if (ok) {
    c->items.push_back(text);
  }
  return loggedFlag(call, ok);
}

bool ps_ui_list_set_item(uint64_t list, int32_t index, const char *text) {
  const std::string call = "ps_ui_list_set_item(" + std::to_string(list) + ", " + std::to_string(index) + ", " + quote(text) + ")";
  Control *c = controlOfKind(list, Control::Kind::List);
  const bool ok = c != nullptr && text != nullptr && index >= 0 && static_cast<size_t>(index) < c->items.size();
  if (ok) {
    c->items[static_cast<size_t>(index)] = text;
  }
  return loggedFlag(call, ok);
}

int32_t ps_ui_list_item_count(uint64_t list) {
  const Control *c = controlOfKind(list, Control::Kind::List);
  const int32_t count = c != nullptr ? static_cast<int32_t>(c->items.size()) : 0;
  return logged("ps_ui_list_item_count(" + std::to_string(list) + ")", count, std::to_string(count));
}

bool ps_ui_list_set_selected(uint64_t list, int32_t index, bool selected) {
  const std::string call =
      "ps_ui_list_set_selected(" + std::to_string(list) + ", " + std::to_string(index) + ", " + flag(selected) + ")";
  Control *c = controlOfKind(list, Control::Kind::List);
  const bool ok = c != nullptr && index >= 0 && static_cast<size_t>(index) < c->items.size();
  if (ok) {
    if (selected) {
      c->picked.insert(index);
    } else {
      c->picked.erase(index);
    }
  }
  return loggedFlag(call, ok);
}

bool ps_ui_list_is_selected(uint64_t list, int32_t index) {
  const Control *c = controlOfKind(list, Control::Kind::List);
  return loggedFlag("ps_ui_list_is_selected(" + std::to_string(list) + ", " + std::to_string(index) + ")",
                    c != nullptr && c->picked.count(index) != 0);
}

int32_t ps_ui_document_type_count(void) {
  const int32_t count = static_cast<int32_t>(documentTypes().size());
  return logged("ps_ui_document_type_count()", count, std::to_string(count));
}

const char *ps_ui_document_type_name(int32_t index) {
  State &s = state();
  const auto &types = documentTypes();
  s.returnedText = index >= 0 && static_cast<size_t>(index) < types.size() ? types[static_cast<size_t>(index)].name : "";
  return logged("ps_ui_document_type_name(" + std::to_string(index) + ")", s.returnedText.c_str(), quote(s.returnedText));
}

const char *ps_ui_document_type_extensions(int32_t index) {
  State &s = state();
  const auto &types = documentTypes();
  s.returnedText = index >= 0 && static_cast<size_t>(index) < types.size() ? types[static_cast<size_t>(index)].extensions : "";
  return logged("ps_ui_document_type_extensions(" + std::to_string(index) + ")", s.returnedText.c_str(),
                quote(s.returnedText));
}

const char *ps_ui_app_path(void) {
  State &s = state();
  s.returnedText = HeadlessAppPath;
  return logged("ps_ui_app_path()", s.returnedText.c_str(), quote(s.returnedText));
}

extern "C++" {
namespace {
// "MD" and ".md" are the extension "md".
std::string normalExtension(const char *extension) {
  std::string name = extension != nullptr ? extension : "";
  if (!name.empty() && name.front() == '.') {
    name.erase(0, 1);
  }
  for (char &c : name) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return name;
}
} // namespace
}

const char *ps_ui_default_app(const char *extension) {
  State &s = state();
  const auto found = s.defaultApps.find(normalExtension(extension));
  s.returnedText = found != s.defaultApps.end() ? found->second : "";
  return logged("ps_ui_default_app(" + quote(extension) + ")", s.returnedText.c_str(), quote(s.returnedText));
}

bool ps_ui_set_default_app(const char *extensions, const char *appPath) {
  const std::string call = "ps_ui_set_default_app(" + quote(extensions) + ", " + quote(appPath) + ")";
  State &s = state();
  const std::string list = extensions != nullptr ? extensions : "";
  const std::string app = appPath != nullptr && *appPath != '\0' ? appPath : HeadlessAppPath;
  bool any = false;
  for (size_t from = 0; usable() && from <= list.size();) {
    size_t comma = list.find(',', from);
    comma = comma == std::string::npos ? list.size() : comma;
    const std::string extension = normalExtension(list.substr(from, comma - from).c_str());
    if (!extension.empty()) {
      s.defaultApps[extension] = app;
      any = true;
    }
    from = comma + 1;
  }
  return loggedFlag(call, any);
}

// ---- editable text fields and search fields ---------------------------------------------------------------

uint64_t ps_ui_text_field_create(uint64_t parent, const char *placeholder, const char *initialText) {
  const std::string call = "ps_ui_text_field_create(" + std::to_string(parent) + ", " + quote(placeholder) + ", " +
                           quote(initialText) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::TextField;
  created.placeholder = placeholder != nullptr ? placeholder : "";
  created.text = initialText != nullptr ? initialText : "";
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_search_field_create(uint64_t parent, const char *placeholder, const char *initialText) {
  const std::string call = "ps_ui_search_field_create(" + std::to_string(parent) + ", " + quote(placeholder) + ", " +
                           quote(initialText) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::SearchField;
  created.placeholder = placeholder != nullptr ? placeholder : "";
  created.text = initialText != nullptr ? initialText : "";
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

const char *ps_ui_text_field_get_text(uint64_t field) {
  State &s = state();
  const Control *c = textFieldControl(field);
  s.returnedText = c != nullptr ? c->text : "";
  return logged("ps_ui_text_field_get_text(" + std::to_string(field) + ")", s.returnedText.c_str(),
                quote(s.returnedText));
}

bool ps_ui_text_field_set_text(uint64_t field, const char *text) {
  const std::string call = "ps_ui_text_field_set_text(" + std::to_string(field) + ", " + quote(text) + ")";
  Control *c = textFieldControl(field);
  const bool ok = c != nullptr && text != nullptr;
  if (ok) {
    c->text = text;
  }
  return loggedFlag(call, ok);
}

// ---- multi-column tables ----------------------------------------------------------------------------------

uint64_t ps_ui_table_create(uint64_t parent, const char *columnsUs) {
  const std::string call = "ps_ui_table_create(" + std::to_string(parent) + ", " + quote(columnsUs) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  std::vector<std::string> headers = splitUs(columnsUs);
  if (headers.empty()) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::Table;
  created.tableColumns = std::move(headers);
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_table_clear(uint64_t table) {
  const std::string call = "ps_ui_table_clear(" + std::to_string(table) + ")";
  Control *c = controlOfKind(table, Control::Kind::Table);
  if (c != nullptr) {
    c->tableRows.clear();
    c->selectedRowId.clear();
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_table_add_row(uint64_t table, const char *rowId, const char *cellsUs) {
  const std::string call =
      "ps_ui_table_add_row(" + std::to_string(table) + ", " + quote(rowId) + ", " + quote(cellsUs) + ")";
  Control *c = controlOfKind(table, Control::Kind::Table);
  const bool ok = c != nullptr && rowId != nullptr && cellsUs != nullptr;
  if (ok) {
    std::vector<std::string> parsed = splitUs(cellsUs);
    Control::TableRow row;
    row.id = rowId;
    row.cells.resize(c->tableColumns.size());
    for (size_t i = 0; i < c->tableColumns.size() && i < parsed.size(); ++i) {
      row.cells[i] = std::move(parsed[i]);
    }
    c->tableRows.push_back(std::move(row));
  }
  return loggedFlag(call, ok);
}

const char *ps_ui_table_selected_row(uint64_t table) {
  State &s = state();
  const Control *c = controlOfKind(table, Control::Kind::Table);
  s.returnedText = c != nullptr ? c->selectedRowId : "";
  return logged("ps_ui_table_selected_row(" + std::to_string(table) + ")", s.returnedText.c_str(),
                quote(s.returnedText));
}

bool ps_ui_table_set_selected_row(uint64_t table, const char *rowId) {
  const std::string call = "ps_ui_table_set_selected_row(" + std::to_string(table) + ", " + quote(rowId) + ")";
  Control *c = controlOfKind(table, Control::Kind::Table);
  if (c == nullptr || rowId == nullptr) {
    return loggedFlag(call, false);
  }
  if (*rowId == '\0') {
    c->selectedRowId.clear();
    return loggedFlag(call, true);
  }
  const auto found = std::find_if(c->tableRows.begin(), c->tableRows.end(),
                                  [&](const Control::TableRow &r) { return r.id == rowId; });
  if (found == c->tableRows.end()) {
    return loggedFlag(call, false);
  }
  c->selectedRowId = rowId;
  return loggedFlag(call, true);
}

bool ps_ui_table_set_context_menu(uint64_t table, const char *itemsUs) {
  const std::string call = "ps_ui_table_set_context_menu(" + std::to_string(table) + ", " + quote(itemsUs) + ")";
  Control *c = controlOfKind(table, Control::Kind::Table);
  const bool ok = c != nullptr && itemsUs != nullptr;
  if (ok) {
    parseContextMenuEntries(itemsUs, c->contextMenu);
  }
  return loggedFlag(call, ok);
}

// ---- progress indicators ----------------------------------------------------------------------------------

uint64_t ps_ui_progress_create(uint64_t parent, bool indeterminate) {
  const std::string call = "ps_ui_progress_create(" + std::to_string(parent) + ", " + flag(indeterminate) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::Progress;
  created.progressIndeterminate = indeterminate;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_progress_set_value(uint64_t progress, double percent) {
  const std::string call = "ps_ui_progress_set_value(" + std::to_string(progress) + ", " + std::to_string(percent) + ")";
  Control *c = controlOfKind(progress, Control::Kind::Progress);
  const bool ok = c != nullptr && std::isfinite(percent);
  if (ok) {
    c->progressValue = std::clamp(percent, 0.0, 100.0);
  }
  return loggedFlag(call, ok);
}

bool ps_ui_progress_set_indeterminate(uint64_t progress, bool indeterminate) {
  const std::string call =
      "ps_ui_progress_set_indeterminate(" + std::to_string(progress) + ", " + flag(indeterminate) + ")";
  Control *c = controlOfKind(progress, Control::Kind::Progress);
  if (c != nullptr) {
    c->progressIndeterminate = indeterminate;
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_progress_start(uint64_t progress) {
  const std::string call = "ps_ui_progress_start(" + std::to_string(progress) + ")";
  Control *c = controlOfKind(progress, Control::Kind::Progress);
  if (c != nullptr) {
    c->progressAnimating = true;
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_progress_stop(uint64_t progress) {
  const std::string call = "ps_ui_progress_stop(" + std::to_string(progress) + ")";
  Control *c = controlOfKind(progress, Control::Kind::Progress);
  if (c != nullptr) {
    c->progressAnimating = false;
  }
  return loggedFlag(call, c != nullptr);
}

// ---- fluid Auto Layout containers -------------------------------------------------------------------------

uint64_t ps_ui_pane_split_create(uint64_t parent, bool vertical) {
  const std::string call = "ps_ui_pane_split_create(" + std::to_string(parent) + ", " + flag(vertical) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::PaneSplit;
  created.vertical = vertical;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_pane_split_add_pane(uint64_t split,
                                   int32_t minSize,
                                   int32_t idealSize,
                                   int32_t holdingPriority,
                                   bool vibrantSidebar) {
  const std::string call = "ps_ui_pane_split_add_pane(" + std::to_string(split) + ", " + std::to_string(minSize) +
                           ", " + std::to_string(idealSize) + ", " + std::to_string(holdingPriority) + ", " +
                           flag(vibrantSidebar) + ")";
  Control *parentSplit = controlOfKind(split, Control::Kind::PaneSplit);
  if (parentSplit == nullptr || minSize < 0 || idealSize < 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &pane = s.controls[handle];
  pane.kind = Control::Kind::Pane;
  pane.minSize = minSize;
  pane.idealSize = idealSize;
  pane.holdingPriority = holdingPriority;
  pane.vibrantSidebar = vibrantSidebar;
  pane.parent = split;
  // Re-fetch after map insertion in case of reallocation (std::map does not invalidate, but keep clean).
  s.controls[split].children.push_back(handle);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_vstack_create(uint64_t parent, int32_t spacing, int32_t padding) {
  const std::string call =
      "ps_ui_vstack_create(" + std::to_string(parent) + ", " + std::to_string(spacing) + ", " + std::to_string(padding) + ")";
  if (!usable() || !validWidgetParent(parent) || spacing < 0 || padding < 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::VStack;
  created.spacing = spacing;
  created.padding = padding;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_hstack_create(uint64_t parent, int32_t spacing, int32_t padding) {
  const std::string call =
      "ps_ui_hstack_create(" + std::to_string(parent) + ", " + std::to_string(spacing) + ", " + std::to_string(padding) + ")";
  if (!usable() || !validWidgetParent(parent) || spacing < 0 || padding < 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::HStack;
  created.spacing = spacing;
  created.padding = padding;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_spacer_create(uint64_t parent) {
  const std::string call = "ps_ui_spacer_create(" + std::to_string(parent) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::Spacer;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_divider_create(uint64_t parent, bool vertical) {
  const std::string call = "ps_ui_divider_create(" + std::to_string(parent) + ", " + flag(vertical) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::Divider;
  created.vertical = vertical;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

uint64_t ps_ui_scroll_view_create(uint64_t parent) {
  const std::string call = "ps_ui_scroll_view_create(" + std::to_string(parent) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::ScrollView;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_container_add(uint64_t container, uint64_t childHandle) {
  const std::string call = "ps_ui_container_add(" + std::to_string(container) + ", " + std::to_string(childHandle) + ")";
  if (!usable() || container == 0 || childHandle == 0 || container == childHandle) {
    return loggedFlag(call, false);
  }
  Control *parent = control(container);
  if (parent == nullptr || (parent->kind != Control::Kind::Form && !isLayoutContainer(parent))) {
    return loggedFlag(call, false);
  }
  auto attachToParent = [&]() {
    if (parent->kind == Control::Kind::Form) {
      Control::Row row;
      row.kind = Control::Row::Kind::Plain;
      row.control = childHandle;
      parent->rows.push_back(std::move(row));
    } else {
      parent->children.push_back(childHandle);
    }
  };
  if (Control *child = freeControl(childHandle); child != nullptr) {
    attachToParent();
    child->parent = container;
    return loggedFlag(call, true);
  }
  if (TextView *tv = textView(childHandle); tv != nullptr && tv->parent == 0 && tv->window == 0) {
    attachToParent();
    tv->parent = container;
    return loggedFlag(call, true);
  }
  if (folderTree(childHandle) != nullptr && state().treeParents.count(childHandle) == 0) {
    attachToParent();
    state().treeParents[childHandle] = container;
    return loggedFlag(call, true);
  }
  return loggedFlag(call, false);
}

// ---- rich native list -------------------------------------------------------------------------------------

uint64_t ps_ui_rich_list_create(uint64_t parent, int32_t style) {
  const std::string call = "ps_ui_rich_list_create(" + std::to_string(parent) + ", " + std::to_string(style) + ")";
  if (!usable() || !validWidgetParent(parent) || style < PS_UI_RICH_LIST_WORKSPACE_2LINE ||
      style > PS_UI_RICH_LIST_REPO_COMPACT) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::RichList;
  created.richListStyle = style;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_rich_list_clear(uint64_t list) {
  const std::string call = "ps_ui_rich_list_clear(" + std::to_string(list) + ")";
  Control *c = controlOfKind(list, Control::Kind::RichList);
  if (c != nullptr) {
    c->richListItems.clear();
    c->selectedRowId.clear();
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_rich_list_add_item(uint64_t list,
                              const char *itemId,
                              const char *title,
                              const char *subtitle,
                              const char *meta,
                              const char *badge,
                              const char *colorHex) {
  const std::string call = "ps_ui_rich_list_add_item(" + std::to_string(list) + ", " + quote(itemId) + ", " +
                           quote(title) + ", " + quote(subtitle) + ", " + quote(meta) + ", " + quote(badge) + ", " +
                           quote(colorHex) + ")";
  Control *c = controlOfKind(list, Control::Kind::RichList);
  const bool ok = c != nullptr && itemId != nullptr && title != nullptr;
  if (ok) {
    Control::RichListItem item;
    item.id = itemId;
    item.title = title;
    item.subtitle = subtitle != nullptr ? subtitle : "";
    item.meta = meta != nullptr ? meta : "";
    item.badge = badge != nullptr ? badge : "";
    item.colorHex = colorHex != nullptr ? colorHex : "";
    c->richListItems.push_back(std::move(item));
  }
  return loggedFlag(call, ok);
}

bool ps_ui_rich_list_add_tree_item(uint64_t list,
                                   const char *itemId,
                                   int32_t depth,
                                   bool hasChildren,
                                   bool expanded,
                                   const char *title,
                                   const char *subtitle,
                                   const char *meta,
                                   const char *badge,
                                   const char *colorHex) {
  const std::string call = "ps_ui_rich_list_add_tree_item(" + std::to_string(list) + ", " + quote(itemId) + ", " +
                           std::to_string(depth) + ", " + flag(hasChildren) + ", " + flag(expanded) + ", " +
                           quote(title) + ", " + quote(subtitle) + ", " + quote(meta) + ", " + quote(badge) + ", " +
                           quote(colorHex) + ")";
  Control *c = controlOfKind(list, Control::Kind::RichList);
  const bool ok = c != nullptr && itemId != nullptr && title != nullptr;
  if (ok) {
    Control::RichListItem item;
    item.id = itemId;
    item.depth = std::clamp<int32_t>(depth, 0, 12);
    item.hasChildren = hasChildren;
    item.expanded = expanded;
    item.title = title;
    item.subtitle = subtitle != nullptr ? subtitle : "";
    item.meta = meta != nullptr ? meta : "";
    item.badge = badge != nullptr ? badge : "";
    item.colorHex = colorHex != nullptr ? colorHex : "";
    c->richListItems.push_back(std::move(item));
  }
  return loggedFlag(call, ok);
}

const char *ps_ui_rich_list_selected_id(uint64_t list) {
  State &s = state();
  const Control *c = controlOfKind(list, Control::Kind::RichList);
  s.returnedText = c != nullptr ? c->selectedRowId : "";
  return logged("ps_ui_rich_list_selected_id(" + std::to_string(list) + ")", s.returnedText.c_str(),
                quote(s.returnedText));
}

bool ps_ui_rich_list_set_selected_id(uint64_t list, const char *itemId) {
  const std::string call = "ps_ui_rich_list_set_selected_id(" + std::to_string(list) + ", " + quote(itemId) + ")";
  Control *c = controlOfKind(list, Control::Kind::RichList);
  if (c == nullptr || itemId == nullptr) {
    return loggedFlag(call, false);
  }
  if (*itemId == '\0') {
    c->selectedRowId.clear();
    return loggedFlag(call, true);
  }
  const auto found = std::find_if(c->richListItems.begin(), c->richListItems.end(),
                                  [&](const Control::RichListItem &item) { return item.id == itemId; });
  if (found == c->richListItems.end()) {
    return loggedFlag(call, false);
  }
  c->selectedRowId = itemId;
  return loggedFlag(call, true);
}

bool ps_ui_rich_list_set_context_menu(uint64_t list, const char *itemsUs) {
  const std::string call = "ps_ui_rich_list_set_context_menu(" + std::to_string(list) + ", " + quote(itemsUs) + ")";
  Control *c = controlOfKind(list, Control::Kind::RichList);
  const bool ok = c != nullptr && itemsUs != nullptr;
  if (ok) {
    parseContextMenuEntries(itemsUs, c->contextMenu);
  }
  return loggedFlag(call, ok);
}

// ---- segmented storage bar --------------------------------------------------------------------------------

uint64_t ps_ui_segmented_bar_create(uint64_t parent, int32_t height) {
  const std::string call = "ps_ui_segmented_bar_create(" + std::to_string(parent) + ", " + std::to_string(height) + ")";
  if (!usable() || !validWidgetParent(parent) || height <= 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::SegmentedBar;
  created.height = height;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_segmented_bar_set_segments(uint64_t bar, const char *segmentsUs) {
  const std::string call = "ps_ui_segmented_bar_set_segments(" + std::to_string(bar) + ", " + quote(segmentsUs) + ")";
  Control *c = controlOfKind(bar, Control::Kind::SegmentedBar);
  const bool ok = c != nullptr && segmentsUs != nullptr;
  if (ok) {
    c->segments.clear();
    for (const std::string &entry : splitUs(segmentsUs)) {
      const size_t t1 = entry.find('\t');
      if (t1 == std::string::npos) {
        continue;
      }
      const size_t t2 = entry.find('\t', t1 + 1);
      const double weight = std::strtod(entry.substr(0, t1).c_str(), nullptr);
      if (!std::isfinite(weight) || weight <= 0.0) {
        continue;
      }
      Control::Segment seg;
      seg.weight = weight;
      if (t2 == std::string::npos) {
        seg.colorHex = entry.substr(t1 + 1);
      } else {
        seg.colorHex = entry.substr(t1 + 1, t2 - t1 - 1);
        seg.tooltip = entry.substr(t2 + 1);
      }
      c->segments.push_back(std::move(seg));
    }
  }
  return loggedFlag(call, ok);
}

// ---- control styling, visibility & text areas -------------------------------------------------------------

bool ps_ui_label_set_style(uint64_t label, int32_t style) {
  const std::string call = "ps_ui_label_set_style(" + std::to_string(label) + ", " + std::to_string(style) + ")";
  Control *c = controlOfKind(label, Control::Kind::Label);
  const bool ok = c != nullptr && style >= PS_UI_LABEL_BODY && style <= PS_UI_LABEL_BADGE_PILL;
  if (ok) {
    c->labelStyle = style;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_label_set_color(uint64_t label, const char *colorHex) {
  const std::string call = "ps_ui_label_set_color(" + std::to_string(label) + ", " + quote(colorHex) + ")";
  Control *c = controlOfKind(label, Control::Kind::Label);
  const bool ok = c != nullptr && validHexColor(colorHex);
  if (ok) {
    c->labelColor = colorHex;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_button_set_style(uint64_t button, int32_t style) {
  const std::string call = "ps_ui_button_set_style(" + std::to_string(button) + ", " + std::to_string(style) + ")";
  Control *c = controlOfKind(button, Control::Kind::Button);
  const bool ok = c != nullptr && style >= PS_UI_BUTTON_STANDARD && style <= PS_UI_BUTTON_SUBTLE_BORDERLESS;
  if (ok) {
    c->buttonStyle = style;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_widget_set_tooltip(uint64_t widget, const char *tooltip) {
  const std::string call = "ps_ui_widget_set_tooltip(" + std::to_string(widget) + ", " + quote(tooltip) + ")";
  Control *c = usable() ? control(widget) : nullptr;
  const bool ok = c != nullptr && tooltip != nullptr;
  if (ok) {
    c->tooltip = tooltip;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_widget_set_visible(uint64_t widget, bool visible) {
  const std::string call = "ps_ui_widget_set_visible(" + std::to_string(widget) + ", " + flag(visible) + ")";
  Control *c = usable() ? control(widget) : nullptr;
  if (c != nullptr) {
    c->visible = visible;
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_widget_set_enabled(uint64_t widget, bool enabled) {
  const std::string call = "ps_ui_widget_set_enabled(" + std::to_string(widget) + ", " + flag(enabled) + ")";
  Control *c = usable() ? control(widget) : nullptr;
  if (c != nullptr) {
    c->enabled = enabled;
  }
  return loggedFlag(call, c != nullptr);
}

uint64_t ps_ui_text_area_create(uint64_t parent, const char *placeholder, const char *initialText, int32_t height) {
  const std::string call = "ps_ui_text_area_create(" + std::to_string(parent) + ", " + quote(placeholder) + ", " +
                           quote(initialText) + ", " + std::to_string(height) + ")";
  if (!usable() || !validWidgetParent(parent) || height <= 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::TextArea;
  created.placeholder = placeholder != nullptr ? placeholder : "";
  created.text = initialText != nullptr ? initialText : "";
  created.height = height;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

const char *ps_ui_text_area_get_text(uint64_t area) {
  State &s = state();
  const Control *c = controlOfKind(area, Control::Kind::TextArea);
  s.returnedText = c != nullptr ? c->text : "";
  return logged("ps_ui_text_area_get_text(" + std::to_string(area) + ")", s.returnedText.c_str(),
                quote(s.returnedText));
}

bool ps_ui_text_area_set_text(uint64_t area, const char *text) {
  const std::string call = "ps_ui_text_area_set_text(" + std::to_string(area) + ", " + quote(text) + ")";
  Control *c = controlOfKind(area, Control::Kind::TextArea);
  const bool ok = c != nullptr && text != nullptr;
  if (ok) {
    c->text = text;
  }
  return loggedFlag(call, ok);
}

uint64_t
ps_ui_date_picker_create(uint64_t parent, const char *initialIsoDate, bool graphicalCalendar) {
  const std::string call = "ps_ui_date_picker_create(" + std::to_string(parent) + ", " +
                           quote(initialIsoDate) + ", " + flag(graphicalCalendar) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::DatePicker;
  created.text =
      parseIsoDate(initialIsoDate) ? std::string(initialIsoDate) : std::string("2000-01-01");
  created.graphicalCalendar = graphicalCalendar;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

const char *ps_ui_date_picker_get_date(uint64_t picker) {
  State &s = state();
  const Control *c = controlOfKind(picker, Control::Kind::DatePicker);
  s.returnedText = c != nullptr ? c->text : "";
  return logged("ps_ui_date_picker_get_date(" + std::to_string(picker) + ")",
                s.returnedText.c_str(),
                quote(s.returnedText));
}

bool ps_ui_date_picker_set_date(uint64_t picker, const char *isoDate) {
  const std::string call =
      "ps_ui_date_picker_set_date(" + std::to_string(picker) + ", " + quote(isoDate) + ")";
  Control *c = controlOfKind(picker, Control::Kind::DatePicker);
  const bool ok = c != nullptr && parseIsoDate(isoDate);
  if (ok) {
    c->text = isoDate;
  }
  return loggedFlag(call, ok);
}

} // extern "C"
