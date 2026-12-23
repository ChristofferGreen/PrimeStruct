#include "NativeUiHeadlessState.h"

#include "primec/ui/NativeUiHeadless.h"
#include "primec/ui/NativeUiRecentFiles.h"
#include "primec/ui/NativeUiStandardItems.h"

#include <algorithm>
#include <string>
#include <vector>

// The control surface of the headless backend: queueing user actions and scripted answers, presetting
// preferences and recents, and reading back the widget tree, the menus and the call log.
namespace primec::ui::headless {
using namespace detail;

// Text in a scenario entry: ';' separates entries and newlines end a line, so they travel as %XX.
std::string encodeScenarioText(const std::string &text) {
  static const char *Digits = "0123456789ABCDEF";
  std::string out;
  for (const unsigned char c : text) {
    if (c == '%' || c == ';' || c == ',' || c == '\n' || c == '\r') {
      out += '%';
      out += Digits[c >> 4];
      out += Digits[c & 15];
    } else {
      out += static_cast<char>(c);
    }
  }
  return out;
}

void recordScenario(const std::string &entry) {
  std::string &scenario = state().scenario;
  scenario += scenario.empty() ? entry : ";" + entry;
}

void reset() {
  std::lock_guard<std::mutex> lock(progressBridge().mutex);
  std::lock_guard<std::mutex> imageLock(progressBridge().imageMutex);
  progressBridge().initialized.store(false, std::memory_order_release);
  progressBridge().quitting.store(false, std::memory_order_release);
  progressBridge().cancelledOps.clear();
  resetLspState();
  resetButtonExtState();
  state() = State{};
}
void setFaultHook(std::function<void(const std::string &)> hook) { faultHook() = std::move(hook); }
std::string pushedScenario() { return state().scenario; }
void pushCommand(int32_t commandId) {
  Action a;
  a.kind = Action::Kind::Command;
  a.command = commandId;
  recordScenario("cmd:" + std::to_string(commandId));
  enqueueAction(std::move(a));
}
void pushTypeText(uint64_t widget, std::string text) {
  Action a;
  a.kind = Action::Kind::TypeText;
  a.handle = widget;
  recordScenario("type:" + std::to_string(widget) + ":" + encodeScenarioText(text));
  a.text = std::move(text);
  enqueueAction(std::move(a));
}
void pushFirstFrame() {
  Action a;
  a.kind = Action::Kind::FirstFrame;
  recordScenario("frame");
  state().firstFramePlaced = true;
  enqueueAction(std::move(a));
}
void pushWaitScript() {
  Action a;
  a.kind = Action::Kind::WaitScript;
  recordScenario("wait");
  enqueueAction(std::move(a));
}
void pushSelectText(uint64_t view, int32_t start, int32_t end) {
  Action a;
  a.kind = Action::Kind::Selection;
  a.handle = view;
  a.command = start;
  a.text = std::to_string(end);
  recordScenario("select:" + std::to_string(view) + ":" + std::to_string(start) + ":" + std::to_string(end));
  enqueueAction(std::move(a));
}
void pushGutterClick(uint64_t view, int32_t line) {
  Action a;
  a.kind = Action::Kind::GutterClick;
  a.handle = view;
  a.command = line;
  recordScenario("gutter:" + std::to_string(view) + ":" + std::to_string(line));
  enqueueAction(std::move(a));
}
void pushScrollTo(uint64_t view, int32_t line) {
  Action a;
  a.kind = Action::Kind::ScrollTo;
  a.handle = view;
  a.command = line;
  recordScenario("scroll:" + std::to_string(view) + ":" + std::to_string(line));
  enqueueAction(std::move(a));
}
void pushCloseWindow(uint64_t window) {
  Action a;
  a.kind = Action::Kind::CloseWindow;
  a.handle = window;
  recordScenario("close:" + std::to_string(window));
  enqueueAction(std::move(a));
}
void pushQuit() {
  recordScenario("quit");
  enqueueAction(Action{});
}
void pushActivateWindow(uint64_t window) {
  Action a;
  a.kind = Action::Kind::Activate;
  a.handle = window;
  recordScenario("activate:" + std::to_string(window));
  enqueueAction(std::move(a));
}

std::vector<uint64_t> tabGroup(uint64_t window) {
  const auto it = state().windows.find(window);
  std::vector<uint64_t> members;
  if (it == state().windows.end() || it->second.group == 0) {
    return members;
  }
  for (uint64_t member : state().tabGroups[it->second.group]) {
    if (liveWindow(member) != nullptr) {
      members.push_back(member);
    }
  }
  return members;
}

std::string windowPath(uint64_t window) {
  const auto it = state().windows.find(window);
  return it == state().windows.end() ? std::string() : it->second.path;
}
void pushOpenPanelAnswer(std::string path) {
  recordScenario("open:" + encodeScenarioText(path));
  state().openAnswers.push_back(std::move(path));
}
void pushOpenFolderPanelAnswer(std::string path) {
  recordScenario("openfolder:" + encodeScenarioText(path));
  state().folderAnswers.push_back(std::move(path));
}
void pushFolderChange(uint64_t watch, int32_t kind, std::string path) {
  recordScenario("fchange:" + std::to_string(watch) + ":" + std::to_string(kind) + ":" +
                 encodeScenarioText(path));
  Action a;
  a.kind = Action::Kind::FolderChange;
  a.handle = watch;
  a.command = kind;
  a.text = std::move(path);
  enqueueAction(std::move(a));
}
std::vector<std::pair<uint64_t, std::string>> watchedFolders() {
  return std::vector<std::pair<uint64_t, std::string>>(state().folderWatches.begin(),
                                                       state().folderWatches.end());
}
void pushSavePanelAnswer(std::string path) {
  recordScenario("save:" + encodeScenarioText(path));
  state().saveAnswers.push_back(std::move(path));
}
void pushAlertAnswer(int32_t button) {
  recordScenario("alert:" + std::to_string(button));
  state().alertAnswers.push_back(button);
}
const std::vector<std::string> &callLog() { return state().log; }

WindowState windowState(uint64_t window) {
  auto it = state().windows.find(window);
  return it == state().windows.end() ? WindowState{} : it->second.state;
}

std::vector<uint64_t> windowHandles() {
  std::vector<uint64_t> handles;
  for (const auto &entry : state().windows) {
    handles.push_back(entry.first);
  }
  return handles;
}

std::string previewPage(uint64_t window) {
  auto it = state().windows.find(window);
  return it == state().windows.end() ? std::string() : it->second.previewPage;
}

bool isMonospace(uint64_t view) {
  const TextView *v = textView(view);
  return v != nullptr && v->monospace;
}

bool lineNumbersVisible(uint64_t view) {
  const TextView *v = textView(view);
  return v != nullptr && v->lineNumbers;
}

bool menuItemChecked(int32_t commandId) {
  for (const auto &entry : state().menus) {
    for (const MenuEntry &item : entry.second.entries) {
      if (item.kind == MenuEntry::Kind::Item && item.id == commandId && entryChecked(item)) {
        return true;
      }
    }
  }
  return false;
}

bool menuItemEnabled(int32_t commandId) {
  bool found = false;
  bool enabled = false;
  for (const auto &entry : state().menus) {
    for (const MenuEntry &item : entry.second.entries) {
      if (item.kind == MenuEntry::Kind::Item && item.id == commandId) {
        found = true;
        enabled = enabled || item.enabled;
      }
    }
  }
  return !found || enabled;
}

void setBoolPref(const std::string &key, bool value) {
  recordScenario("pref:" + encodeScenarioText(key) + "=" + (value ? "1" : "0"));
  state().prefs[key] = value;
}

void setIntPref(const std::string &key, int32_t value) {
  recordScenario("pint:" + encodeScenarioText(key) + "=" + std::to_string(value));
  state().intPrefs[key] = value;
}

int32_t intPref(const std::string &key, int32_t fallback) {
  const auto it = state().intPrefs.find(key);
  return it != state().intPrefs.end() ? it->second : fallback;
}

void setPrefList(const std::string &key, const std::vector<std::string> &items) {
  std::string joined;
  for (const std::string &item : items) {
    joined += (joined.empty() ? "" : ",") + encodeScenarioText(item);
  }
  recordScenario("plist:" + encodeScenarioText(key) + "=" + joined);
  state().listPrefs[key] = items;
}

std::vector<std::string> prefList(const std::string &key) {
  const auto it = state().listPrefs.find(key);
  return it != state().listPrefs.end() ? it->second : std::vector<std::string>{};
}

bool boolPref(const std::string &key, bool fallback) {
  const auto it = state().prefs.find(key);
  return it != state().prefs.end() ? it->second : fallback;
}

std::vector<StyleRun> styleRuns(uint64_t view) {
  const TextView *v = textView(view);
  return v != nullptr ? v->styles : std::vector<StyleRun>{};
}

namespace {

void outlineOf(const std::string &prefix, const Menu &m, std::vector<std::string> &items) {
  for (const MenuEntry &entry : m.entries) {
    std::string title = entry.title;
    std::string shortcut = entry.shortcut;
    if (entry.kind == MenuEntry::Kind::Separator) {
      items.push_back(prefix + "-");
      continue;
    }
    if (entry.kind == MenuEntry::Kind::Submenu) {
      items.push_back(prefix + entry.title + ">");
      if (const Menu *child = menu(entry.child)) {
        outlineOf(prefix + entry.title + ">", *child, items);
      }
      continue;
    }
    if (entry.kind == MenuEntry::Kind::Standard) {
      const StandardItemInfo info = standardItemInfo(entry.id);
      title = info.title;
      shortcut = info.shortcut;
    }
    items.push_back(prefix + title + (shortcut.empty() ? "" : " (" + shortcut + ")"));
  }
}

void itemsOf(const std::string &prefix, const Menu &m, std::vector<std::string> &items) {
  for (const MenuEntry &entry : m.entries) {
    switch (entry.kind) {
    case MenuEntry::Kind::Item:
      items.push_back(prefix + entry.title +
                      (entry.shortcut.empty() ? "" : " (" + entry.shortcut + ")") + " #" +
                      std::to_string(entry.id) + (entryChecked(entry) ? " [checked]" : "") +
                      (entry.enabled ? "" : " [disabled]"));
      break;
    case MenuEntry::Kind::Separator:
      items.push_back(prefix + "-");
      break;
    case MenuEntry::Kind::Standard:
      items.push_back(prefix + "standard " + std::to_string(entry.id));
      break;
    case MenuEntry::Kind::Submenu:
      items.push_back(prefix + entry.title + ">");
      if (const Menu *child = menu(entry.child)) {
        itemsOf(prefix + entry.title + ">", *child, items);
      }
      break;
    }
  }
}

} // namespace

std::vector<std::string> menuBarOutline() {
  std::vector<std::string> items;
  for (uint64_t handle : state().menuBar) {
    if (const Menu *m = menu(handle)) {
      outlineOf(m->title + ">", *m, items);
    }
  }
  return items;
}

std::vector<std::string> menuBarItems() {
  std::vector<std::string> items;
  for (uint64_t handle : state().menuBar) {
    if (const Menu *m = menu(handle)) {
      itemsOf(m->title + ">", *m, items);
    }
  }
  return items;
}

bool lineWrapping(uint64_t view) {
  const TextView *v = textView(view);
  return v != nullptr && v->wrapping;
}

void pushRecentFile(const std::string &path) {
  recordScenario("recent:" + encodeScenarioText(path));
  std::vector<std::string> &recents = state().recents;
  recents.erase(std::remove(recents.begin(), recents.end(), path), recents.end());
  recents.insert(recents.begin(), path);
  if (recents.size() > 10) {
    recents.resize(10);
  }
}

std::vector<std::string> recentFiles() { return state().recents; }

void pushToggleCheckBox(uint64_t checkBox) {
  recordScenario("check:" + std::to_string(checkBox));
  Action a;
  a.kind = Action::Kind::Toggle;
  a.handle = checkBox;
  enqueueAction(std::move(a));
}

void pushSelectListRows(uint64_t list, std::vector<int32_t> rows) {
  std::string joined;
  for (size_t i = 0; i < rows.size(); ++i) {
    joined += (i == 0 ? "" : ",") + std::to_string(rows[i]);
  }
  recordScenario("rows:" + std::to_string(list) + ":" + joined);
  Action a;
  a.kind = Action::Kind::Rows;
  a.handle = list;
  a.text = joined;
  enqueueAction(std::move(a));
}

std::vector<int32_t> listSelection(uint64_t list) {
  const Control *c = control(list);
  return c != nullptr && c->kind == Control::Kind::List ? std::vector<int32_t>(c->picked.begin(), c->picked.end())
                                                         : std::vector<int32_t>();
}

void pushClickButton(uint64_t button) {
  recordScenario("click:" + std::to_string(button));
  Action a;
  a.kind = Action::Kind::Click;
  a.handle = button;
  enqueueAction(std::move(a));
}

void pushOpenFile(std::string path) {
  recordScenario("openfile:" + encodeScenarioText(path));
  Action a;
  a.kind = Action::Kind::OpenFile;
  a.text = std::move(path);
  enqueueAction(std::move(a));
}

std::string defaultApp(const std::string &extension) {
  std::string name = extension;
  if (!name.empty() && name.front() == '.') {
    name.erase(0, 1);
  }
  const auto found = state().defaultApps.find(name);
  return found != state().defaultApps.end() ? found->second : std::string();
}

void pushSelectPopupItem(uint64_t popup, int32_t index) {
  recordScenario("popup:" + std::to_string(popup) + ":" + std::to_string(index));
  Action a;
  a.kind = Action::Kind::Select;
  a.handle = popup;
  a.command = index;
  enqueueAction(std::move(a));
}

int32_t fontSize(uint64_t view) {
  const TextView *v = textView(view);
  return v != nullptr ? v->fontSize : 0;
}

std::string gutterMarks(uint64_t view) {
  const TextView *v = textView(view);
  return v != nullptr ? v->gutterMarks : std::string();
}

int32_t previewScrollMode() { return state().scrollMode; }

bool checkBoxChecked(uint64_t checkBox) {
  const Control *c = control(checkBox);
  return c != nullptr && c->kind == Control::Kind::CheckBox && c->checked;
}

int32_t popupSelected(uint64_t popup) {
  const Control *c = control(popup);
  return c != nullptr && c->kind == Control::Kind::Popup ? c->selected : -1;
}

namespace {

std::string leafOutline(const Control &c) {
  switch (c.kind) {
  case Control::Kind::Label:
    return "label " + quote(c.text);
  case Control::Kind::CheckBox:
    return "checkbox " + quote(c.text) + (c.checked ? " [checked]" : "");
  case Control::Kind::Button:
    return "button " + quote(c.text);
  case Control::Kind::List: {
    std::string items;
    for (size_t i = 0; i < c.items.size(); ++i) {
      items += (i == 0 ? "" : "|") + c.items[i];
    }
    std::string rows;
    for (const int32_t row : c.picked) {
      rows += (rows.empty() ? "" : ",") + std::to_string(row);
    }
    return "list [" + items + "] selected=" + rows;
  }
  case Control::Kind::Popup: {
    std::string items;
    for (size_t i = 0; i < c.items.size(); ++i) {
      items += (i == 0 ? "" : "|") + c.items[i];
    }
    return "popup [" + items + "] selected=" + std::to_string(c.selected);
  }
  case Control::Kind::TextField:
    return "textfield " + quote(c.text) + " placeholder=" + quote(c.placeholder);
  case Control::Kind::SearchField:
    return "searchfield " + quote(c.text) + " placeholder=" + quote(c.placeholder);
  case Control::Kind::Table: {
    std::string cols;
    for (size_t i = 0; i < c.tableColumns.size(); ++i) {
      cols += (i == 0 ? "" : "|") + c.tableColumns[i];
    }
    return "table [" + cols + "] rows=" + std::to_string(c.tableRows.size()) + " selected=" + quote(c.selectedRowId);
  }
  case Control::Kind::Progress:
    return "progress value=" + std::to_string(static_cast<int32_t>(c.progressValue)) +
           (c.progressIndeterminate ? " [indeterminate]" : "") + (c.progressAnimating ? " [running]" : "");
  case Control::Kind::Spacer:
    return "spacer";
  case Control::Kind::Divider:
    return c.vertical ? "divider [vertical]" : "divider [horizontal]";
  case Control::Kind::RichList:
    return "richlist style=" + std::to_string(c.richListStyle) + " items=" + std::to_string(c.richListItems.size()) +
           " selected=" + quote(c.selectedRowId);
  case Control::Kind::SegmentedBar:
    return "segmentedbar height=" + std::to_string(c.height) + " segments=" + std::to_string(c.segments.size());
  case Control::Kind::TextArea:
    return "textarea " + quote(c.text) + " height=" + std::to_string(c.height);
  case Control::Kind::DatePicker:
    return "datepicker " + quote(c.text) + (c.graphicalCalendar ? " [graphical]" : " [compact]");
  case Control::Kind::TabBar:
    return "tabbar tabs=" + std::to_string(c.tabs.size()) + " selected=" + quote(c.selectedRowId);
  default:
    return "";
  }
}

void describeControl(uint64_t handle, const std::string &indent, const std::string &prefix,
                     std::vector<std::string> &out) {
  const Control *c = control(handle);
  if (c == nullptr) {
    if (const TextView *v = textView(handle)) {
      out.push_back(indent + prefix + "textview" + (v->editable ? "" : " [readonly]"));
    } else if (folderTree(handle) != nullptr) {
      out.push_back(indent + prefix + "foldertree");
    } else {
      out.push_back(indent + prefix + "(none)");
    }
  } else if (c->kind == Control::Kind::Form) {
    out.push_back(indent + prefix + "form");
    for (const Control::Row &row : c->rows) {
      switch (row.kind) {
      case Control::Row::Kind::Heading:
        out.push_back(indent + "  heading " + quote(row.label));
        break;
      case Control::Row::Kind::Labelled:
        describeControl(row.control, indent + "  ", "row " + quote(row.label) + ": ", out);
        break;
      case Control::Row::Kind::Plain:
        describeControl(row.control, indent + "  ", "control: ", out);
        break;
      }
    }
  } else if (c->kind == Control::Kind::Tabs) {
    out.push_back(indent + prefix + "tabs selected=" + std::to_string(c->selected));
    for (const Control::Page &page : c->pages) {
      out.push_back(indent + "  page " + quote(page.title) + ":");
      describeControl(page.content, indent + "    ", "", out);
    }
  } else if (c->kind == Control::Kind::PaneSplit) {
    out.push_back(indent + prefix + (c->vertical ? "panesplit [vertical]" : "panesplit [horizontal]"));
    for (uint64_t child : c->children) {
      describeControl(child, indent + "  ", "", out);
    }
  } else if (c->kind == Control::Kind::Pane) {
    out.push_back(indent + prefix + "pane min=" + std::to_string(c->minSize) +
                  " ideal=" + std::to_string(c->idealSize) + (c->vibrantSidebar ? " [vibrant]" : ""));
    for (uint64_t child : c->children) {
      describeControl(child, indent + "  ", "", out);
    }
  } else if (c->kind == Control::Kind::VStack) {
    out.push_back(indent + prefix + "vstack spacing=" + std::to_string(c->spacing) +
                  " padding=" + std::to_string(c->padding));
    for (uint64_t child : c->children) {
      describeControl(child, indent + "  ", "", out);
    }
  } else if (c->kind == Control::Kind::HStack) {
    out.push_back(indent + prefix + "hstack spacing=" + std::to_string(c->spacing) +
                  " padding=" + std::to_string(c->padding));
    for (uint64_t child : c->children) {
      describeControl(child, indent + "  ", "", out);
    }
  } else if (c->kind == Control::Kind::ScrollView) {
    out.push_back(indent + prefix + "scrollview");
    for (uint64_t child : c->children) {
      describeControl(child, indent + "  ", "", out);
    }
  } else if (c->kind == Control::Kind::Slot) {
    out.push_back(indent + prefix + "slot");
    if (c->slotContent != 0) {
      describeControl(c->slotContent, indent + "  ", "", out);
    }
  } else if (c->kind == Control::Kind::Terminal) {
    const auto termIt = state().terminals.find(handle);
    const bool running = termIt != state().terminals.end() && termIt->second.running;
    out.push_back(indent + prefix + "terminal" + (running ? " [running]" : ""));
  } else {
    out.push_back(indent + prefix + leafOutline(*c));
  }
}

} // namespace

std::vector<std::string> controlOutline(uint64_t root) {
  std::vector<std::string> out;
  describeControl(root, "", "", out);
  return out;
}

void pushTextFieldChange(uint64_t field, std::string text) {
  recordScenario("tfchange:" + std::to_string(field) + ":" + encodeScenarioText(text));
  Action a;
  a.kind = Action::Kind::TextFieldChange;
  a.handle = field;
  a.text = std::move(text);
  enqueueAction(std::move(a));
}

void pushTextFieldSubmit(uint64_t field) {
  recordScenario("tfsubmit:" + std::to_string(field));
  Action a;
  a.kind = Action::Kind::TextFieldSubmit;
  a.handle = field;
  enqueueAction(std::move(a));
}

std::string textFieldText(uint64_t field) {
  const Control *c = control(field);
  if (c != nullptr && (c->kind == Control::Kind::TextField || c->kind == Control::Kind::SearchField)) {
    return c->text;
  }
  return {};
}

std::string textFieldPlaceholder(uint64_t field) {
  const Control *c = control(field);
  if (c != nullptr && (c->kind == Control::Kind::TextField || c->kind == Control::Kind::SearchField)) {
    return c->placeholder;
  }
  return {};
}

void pushTableSelectRow(uint64_t table, std::string rowId) {
  recordScenario("tablesel:" + std::to_string(table) + ":" + encodeScenarioText(rowId));
  Action a;
  a.kind = Action::Kind::TableSelectRow;
  a.handle = table;
  a.text = std::move(rowId);
  enqueueAction(std::move(a));
}

void pushTableActivateRow(uint64_t table, std::string rowId) {
  recordScenario("tableact:" + std::to_string(table) + ":" + encodeScenarioText(rowId));
  Action a;
  a.kind = Action::Kind::TableActivateRow;
  a.handle = table;
  a.text = std::move(rowId);
  enqueueAction(std::move(a));
}

void pushTableContextMenu(uint64_t table, std::string rowId, std::string itemId) {
  recordScenario("tablectx:" + std::to_string(table) + ":" + encodeScenarioText(rowId) + ":" +
                 encodeScenarioText(itemId));
  Action a;
  a.kind = Action::Kind::TableContextMenu;
  a.handle = table;
  a.text = std::move(rowId);
  a.second = std::move(itemId);
  enqueueAction(std::move(a));
}

std::vector<std::string> tableColumns(uint64_t table) {
  const Control *c = control(table);
  return c != nullptr && c->kind == Control::Kind::Table ? c->tableColumns : std::vector<std::string>{};
}

int32_t tableRowCount(uint64_t table) {
  const Control *c = control(table);
  return c != nullptr && c->kind == Control::Kind::Table ? static_cast<int32_t>(c->tableRows.size()) : 0;
}

std::string tableSelectedRow(uint64_t table) {
  const Control *c = control(table);
  return c != nullptr && c->kind == Control::Kind::Table ? c->selectedRowId : std::string{};
}

double progressValue(uint64_t progress) {
  const Control *c = control(progress);
  return c != nullptr && c->kind == Control::Kind::Progress ? c->progressValue : 0.0;
}

bool progressIndeterminate(uint64_t progress) {
  const Control *c = control(progress);
  return c != nullptr && c->kind == Control::Kind::Progress && c->progressIndeterminate;
}

bool progressAnimating(uint64_t progress) {
  const Control *c = control(progress);
  return c != nullptr && c->kind == Control::Kind::Progress && c->progressAnimating;
}

void pushRichListDisclosure(uint64_t list, std::string itemId) {
  recordScenario("listdisc:" + std::to_string(list) + ":" + encodeScenarioText(itemId));
  Action a;
  a.kind = Action::Kind::RichListDisclosure;
  a.handle = list;
  a.text = std::move(itemId);
  enqueueAction(std::move(a));
}

int32_t richListItemCount(uint64_t list) {
  const Control *c = control(list);
  return c != nullptr && c->kind == Control::Kind::RichList ? static_cast<int32_t>(c->richListItems.size()) : 0;
}

std::string richListSelectedId(uint64_t list) {
  const Control *c = control(list);
  return c != nullptr && c->kind == Control::Kind::RichList ? c->selectedRowId : std::string{};
}

int32_t richListItemDepth(uint64_t list, const std::string &itemId) {
  const Control *c = control(list);
  if (c == nullptr || c->kind != Control::Kind::RichList) {
    return -1;
  }
  for (const Control::RichListItem &item : c->richListItems) {
    if (item.id == itemId) {
      return item.depth;
    }
  }
  return -1;
}

bool richListItemHasChildren(uint64_t list, const std::string &itemId) {
  const Control *c = control(list);
  if (c == nullptr || c->kind != Control::Kind::RichList) {
    return false;
  }
  for (const Control::RichListItem &item : c->richListItems) {
    if (item.id == itemId) {
      return item.hasChildren;
    }
  }
  return false;
}

bool richListItemExpanded(uint64_t list, const std::string &itemId) {
  const Control *c = control(list);
  if (c == nullptr || c->kind != Control::Kind::RichList) {
    return false;
  }
  for (const Control::RichListItem &item : c->richListItems) {
    if (item.id == itemId) {
      return item.expanded;
    }
  }
  return false;
}

std::vector<std::string> contextMenuItems(uint64_t widget) {
  const Control *c = control(widget);
  if (c == nullptr ||
      (c->kind != Control::Kind::Table && c->kind != Control::Kind::RichList && c->kind != Control::Kind::TabBar)) {
    return {};
  }
  std::vector<std::string> out;
  out.reserve(c->contextMenu.size());
  for (const Control::ContextMenuItem &item : c->contextMenu) {
    out.push_back(item.separator ? std::string("-") : (item.id + "\t" + item.label));
  }
  return out;
}

int32_t segmentedBarSegmentCount(uint64_t bar) {
  const Control *c = control(bar);
  return c != nullptr && c->kind == Control::Kind::SegmentedBar ? static_cast<int32_t>(c->segments.size()) : 0;
}

int32_t labelStyle(uint64_t label) {
  const Control *c = control(label);
  return c != nullptr && c->kind == Control::Kind::Label ? c->labelStyle : 0;
}

std::string labelColor(uint64_t label) {
  const Control *c = control(label);
  return c != nullptr && c->kind == Control::Kind::Label ? c->labelColor : std::string{};
}

int32_t buttonStyle(uint64_t button) {
  const Control *c = control(button);
  return c != nullptr && c->kind == Control::Kind::Button ? c->buttonStyle : 0;
}

std::string widgetTooltip(uint64_t widget) {
  const Control *c = control(widget);
  return c != nullptr ? c->tooltip : std::string{};
}

bool widgetVisible(uint64_t widget) {
  const Control *c = control(widget);
  return c != nullptr ? c->visible : false;
}

bool widgetEnabled(uint64_t widget) {
  const Control *c = control(widget);
  return c != nullptr ? c->enabled : false;
}

std::string textAreaText(uint64_t area) {
  const Control *c = control(area);
  return c != nullptr && c->kind == Control::Kind::TextArea ? c->text : std::string{};
}

void pushDatePickerChange(uint64_t picker, std::string isoDate) {
  recordScenario("datepicker:" + std::to_string(picker) + ":" + encodeScenarioText(isoDate));
  Action a;
  a.kind = Action::Kind::DatePickerChange;
  a.handle = picker;
  a.text = std::move(isoDate);
  enqueueAction(std::move(a));
}

std::string datePickerDate(uint64_t picker) {
  const Control *c = control(picker);
  return c != nullptr && c->kind == Control::Kind::DatePicker ? c->text : std::string{};
}

bool datePickerGraphical(uint64_t picker) {
  const Control *c = control(picker);
  return c != nullptr && c->kind == Control::Kind::DatePicker && c->graphicalCalendar;
}

void pushTabSelect(uint64_t bar, std::string tabId) {
  recordScenario("tabsel:" + std::to_string(bar) + ":" + encodeScenarioText(tabId));
  Action a;
  a.kind = Action::Kind::TabSelect;
  a.handle = bar;
  a.text = std::move(tabId);
  enqueueAction(std::move(a));
}

void pushTabCloseRequest(uint64_t bar, std::string tabId) {
  recordScenario("tabclose:" + std::to_string(bar) + ":" + encodeScenarioText(tabId));
  Action a;
  a.kind = Action::Kind::TabCloseRequest;
  a.handle = bar;
  a.text = std::move(tabId);
  enqueueAction(std::move(a));
}

void pushTabContextMenu(uint64_t bar, std::string tabId, std::string actionId) {
  recordScenario("tabctx:" + std::to_string(bar) + ":" + encodeScenarioText(tabId) + ":" +
                 encodeScenarioText(actionId));
  Action a;
  a.kind = Action::Kind::TabContextMenu;
  a.handle = bar;
  a.text = std::move(tabId);
  a.second = std::move(actionId);
  enqueueAction(std::move(a));
}

int32_t tabBarTabCount(uint64_t bar) {
  const Control *c = control(bar);
  return c != nullptr && c->kind == Control::Kind::TabBar ? static_cast<int32_t>(c->tabs.size()) : 0;
}

std::string tabBarSelectedId(uint64_t bar) {
  const Control *c = control(bar);
  return c != nullptr && c->kind == Control::Kind::TabBar ? c->selectedRowId : std::string{};
}

bool tabBarTabDirty(uint64_t bar, const std::string &tabId) {
  const Control *c = control(bar);
  if (c == nullptr || c->kind != Control::Kind::TabBar) {
    return false;
  }
  for (const Control::TabItem &tab : c->tabs) {
    if (tab.id == tabId) {
      return tab.dirty;
    }
  }
  return false;
}

uint64_t slotContent(uint64_t slot) {
  const Control *c = control(slot);
  return c != nullptr && c->kind == Control::Kind::Slot ? c->slotContent : 0;
}

} // namespace primec::ui::headless
