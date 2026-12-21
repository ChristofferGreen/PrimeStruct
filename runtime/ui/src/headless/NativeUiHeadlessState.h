#pragma once

// The state the headless native UI backend (runtime/ui/src/headless/) shares between its translation units:
// the widget tree, the queued actions, the call log, and the helpers every ABI function uses. The ABI
// itself is NativeUiHeadless.cpp, the control surface of primec/ui/NativeUiHeadless.h is
// NativeUiHeadlessControl.cpp. One instance exists per process (`state()`).

#include "primec/ui/FileStamp.h"
#include "primec/ui/FolderTree.h"
#include "primec/ui/Markdown.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"
#include "primec/ui/TerminalScreen.h"

#include "NativeUiHeadlessCanvas.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace primec::ui::headless::detail {

struct MenuEntry {
  enum class Kind { Item, Separator, Standard, Submenu } kind = Kind::Item;
  std::string title;
  std::string shortcut;
  int32_t id = 0;
  bool checked = false;
  bool enabled = true; // ps_ui_menu_set_enabled
  uint64_t child = 0; // the submenu of a Submenu entry
  bool followsPreview = false; // the check mark shows whether the active window has a preview
};

struct Menu {
  std::string title;
  std::vector<MenuEntry> entries;
  bool inBar = false;
};

// A label, check box, pop-up, form or tabs (the controls of a settings window).
struct Control {
  enum class Kind {
    Label,
    CheckBox,
    Popup,
    Form,
    Tabs,
    Button,
    List,
    TextField,
    SearchField,
    Table,
    Progress,
    PaneSplit,
    Pane,
    VStack,
    HStack,
    Spacer,
    Divider,
    ScrollView,
    RichList,
    SegmentedBar,
    TextArea,
    DatePicker,
    Slot,
    TabBar,
    Terminal
  } kind = Kind::Label;
  std::string text;                // a label's text, a check box's title, a text/search field/area's value
  std::string placeholder;         // a text/search field/area's placeholder
  bool checked = false;            // a check box
  std::vector<std::string> items;  // a pop-up's or a list's items
  std::set<int32_t> picked;        // a list's selected rows
  int32_t selected = -1;           // a pop-up's chosen item, the page tabs show
  struct Row {
    enum class Kind { Heading, Labelled, Plain } kind = Kind::Plain;
    std::string label;
    uint64_t control = 0;
  };
  std::vector<Row> rows;           // a form's rows
  struct Page {
    std::string title;
    uint64_t content = 0;
  };
  std::vector<Page> pages;         // tabs' pages
  struct TableRow {
    std::string id;
    std::vector<std::string> cells;
  };
  struct ContextMenuItem {
    std::string id;
    std::string label;
    bool separator = false;
  };
  struct RichListItem {
    std::string id;
    int32_t depth = 0;
    bool hasChildren = false;
    bool expanded = false;
    std::string title;
    std::string subtitle;
    std::string meta;
    std::string badge;
    std::string colorHex;
  };
  struct Segment {
    double weight = 0.0;
    std::string colorHex;
    std::string tooltip;
  };
  struct TabItem {
    std::string id;
    std::string title;
    std::string tooltip;
    bool dirty = false;
  };
  std::vector<std::string> tableColumns;
  std::vector<TableRow> tableRows;
  std::string selectedRowId;
  std::vector<ContextMenuItem> contextMenu;
  double progressValue = 0.0;
  bool progressIndeterminate = false;
  bool progressAnimating = false;
  bool vertical = false;
  int32_t spacing = 0;
  int32_t padding = 0;
  int32_t minSize = 0;
  int32_t idealSize = 0;
  int32_t holdingPriority = 0;
  bool vibrantSidebar = false;
  int32_t height = 0;
  std::vector<uint64_t> children;
  int32_t richListStyle = 0;
  std::vector<RichListItem> richListItems;
  std::vector<Segment> segments;
  std::vector<TabItem> tabs;
  uint64_t slotContent = 0;
  int32_t labelStyle = 0;
  std::string labelColor;
  int32_t buttonStyle = 0;
  std::string tooltip;
  bool visible = true;
  bool enabled = true;
  bool graphicalCalendar = false;
  bool secure = false;             // a text field of ps_ui_secure_field_create
  double plainSize = 0;            // a plain text field's text size (ps_ui_text_field_set_plain), 0 for a framed one
  uint32_t plainColor = 0;
  uint64_t parent = 0;             // the form, tabs, or layout container that holds it
  uint64_t ownerWindow = 0;        // the window that owns it when created with parent = window
};

// A toolbar: items in order; a segmented control is one item with several segments.
struct ToolbarItem {
  enum class Kind { Button, Segments, Menu, Separator } kind = Kind::Button;
  std::string title;
  std::string symbol;
  int32_t id = 0;                 // a button's command, a segmented control's first command
  std::vector<std::string> segments;
  uint64_t menu = 0;
};

struct Toolbar {
  std::vector<ToolbarItem> items;
};

struct TextView {
  std::string text;
  bool monospace = false;
  bool lineNumbers = false;
  bool wrapping = true;
  bool editable = true;
  bool modified = false;
  int32_t fontSize = 0; // set with ps_ui_text_view_set_font_size
  size_t selectionStart = 0; // byte offsets; a caret when equal
  size_t selectionEnd = 0;
  int32_t firstLine = 1; // the line at the top of the visible text (ps_ui_text_view_set_first_line)
  bool markdownEditing = false; // ps_ui_text_view_set_markdown_editing
  std::string gutterMarks;      // ps_ui_text_view_set_gutter_marks
  bool watchSelection = false;  // ps_ui_text_view_watch_selection
  int32_t annotationLine = 0;   // ps_ui_text_view_set_line_annotation
  std::string annotationText;
  uint64_t window = 0;
  uint64_t parent = 0; // container holding this text view when embedded via ps_ui_container_add
  std::vector<StyleRun> styles;
  std::string
      diskPath; // the file the view last read or wrote, and how it looked then (ps_ui_text_view_changed_on_disk)
  FileStamp diskStamp;
};

// A script run on a worker thread (NativeUiHeadlessScript.cpp); the destructor stops and joins the worker.
struct ScriptSession;

// A node of a display (ps_ui_display_add_box, _label, _badge).
struct DisplayNode {
  enum class Kind { Box, Label, Badge } kind = Kind::Box;
  uint64_t parent = 0; // 0 for a node of the display itself
  int32_t x = 0;
  int32_t y = 0;
  int32_t width = 0;
  int32_t height = 0;
  std::string color;
  std::string id;   // a box: what a click reports ("" for a box that is not clickable)
  std::string text; // a label or badge
  std::string tooltip; // the hover text (ps_ui_display_set_tooltip), "" for none
};

// The display in a window's development area (ps_ui_display_create), NativeUiHeadlessDisplay.cpp.
struct Display {
  uint64_t window = 0;
  bool closed =
      false; // its area went or its window closed: calls fail, and the last picture stays readable
  int32_t width = 0;
  int32_t height = 0;
  int32_t areaWidth = 480; // the width of the area, which a scripted resize changes
  std::map<uint64_t, DisplayNode> nodes;
  std::vector<uint64_t> order; // the nodes in the order they were added
};

struct Window {
  WindowState state;
  uint64_t display = 0; // the display of the development area, 0 for none
  std::shared_ptr<ScriptSession> script;
  std::string previewPage;
  std::string path;
  uint64_t group = 0; // tab group id; 0 when the window is not in a tab group
};

// The fields of a pointer or key event (PS_UI_EVENT_POINTER_ENTER ... PS_UI_EVENT_KEY_UP), NativeUiHeadlessInput.cpp.
struct InputFields {
  int32_t button = PS_UI_BUTTON_NONE;
  int32_t x = 0;
  int32_t y = 0;
  int32_t modifiers = 0;
  int32_t clickCount = 0;
  int32_t key = 0;
  bool repeat = false;
};

struct Action;
// Turns a Canvas action into its event (NativeUiHeadlessCanvas.cpp); false when it makes none.
bool deliverCanvasAction(const Action &action);
// Delivers an event a call of the canvas section raised (a player that started, a request that ended) ahead of the
// scripted actions; false when none waits.
bool deliverImmediateCanvasEvent();

struct Action {
  enum class Kind {
    Command,
    TypeText,
    CloseWindow,
    Quit,
    Activate,
    Toggle,
    Select,
    Click,
    OpenFile,
    Rows,
    Selection,
    GutterClick, // the user clicks line `command` in the gutter of the text view `handle`
    ScrollTo,    // the user scrolls the text view `handle` so that line `command` is at the top
    TextChanged,
    WaitScript,
    Input,
    FirstFrame,
    FolderChange,
    TreeFile,   // the user chooses the file `text` in the tree `handle`
    TreeExpand, // the user opens (`command` 1) or closes (0) the folder `text` of the tree `handle`
    DiskWrite,  // the disk changes while the scenario runs: the file `text` gets the text `second`,
    DiskRemove, //   the file or folder `text` is removed,
    DiskFolder, //   the folder `text` is made
    DisplayClick,  // the user clicks the box with the id `text` of the display `handle`
    DisplayResize, // the area of the display `handle` becomes `command` wide
    ProcessOutput, // the process `handle` wrote `text` to the stream `command`
    ProcessExit, // the process `handle` ended with status `command` (`second` is "t" when it ran out of time)
    TextFieldChange,
    TextFieldSubmit,
    TableSelectRow,
    TableActivateRow,
    TableContextMenu,
    Progress,
    DatePickerChange,
    TabSelect,
    TabCloseRequest,
    TabContextMenu,
    TerminalOutput,
    TerminalExit,
    TerminalLinkClick,
    TimerTick,
    RichListDisclosure,
    Canvas // a canvas, timer, player or request event, or a `snap` of the canvas script (NativeUiHeadlessCanvas.cpp)
  } kind = Kind::Quit;
  int32_t command =
      0; // the event kind of an Input action, the PS_UI_FOLDER_* kind of a FolderChange (handle: the watch)
  uint64_t handle = 0;
  std::string text;
  std::string second;
  InputFields input;
  int32_t progressPercent = 0;
  bool progressDone = false;
  bool progressOk = false;
};

// A process the program started (ps_ui_process_start), as the headless backend keeps it: what it was asked, and what the
// program wrote to its input.
struct ProcessRecord {
  std::string program;
  std::string arguments;
  std::string environment;
  std::string workingFolder;
  int32_t timeoutMs = 0;
  int32_t pid = 0;
  std::string input;
  bool inputClosed = false;
};

struct HeadlessTerminal {
  primec::ui::TerminalScreen screen;
  bool running = false;
  std::string shellProgram;
  std::string argumentsUs;
  std::string workingFolder;
  std::string environmentUs;
  std::string writtenInput;
  std::chrono::steady_clock::time_point lastOutputAt{};
};

struct State {
  bool initialized = false;
  bool quitting = false;
  std::thread::id owner;
  uint64_t nextHandle = 1;
  std::map<uint64_t, Window> windows;
  std::map<uint64_t, std::vector<uint64_t>> tabGroups; // group id -> windows in tab order
  uint64_t nextGroup = 1;
  uint64_t activeWindow = 0;
  std::map<uint64_t, TextView> textViews;
  std::map<uint64_t, Control> controls;
  int32_t scrollMode = 2; // the preview's scroll mode (PS_UI_SCROLL_BLOCKS)
  std::map<uint64_t, Menu> menus;
  std::map<uint64_t, Toolbar> toolbars;
  std::vector<uint64_t> menuBar;
  std::deque<Action> actions;
  std::deque<std::string> openAnswers;
  std::deque<std::string> saveAnswers;
  std::deque<std::string> folderAnswers;
  std::map<uint64_t, std::string> folderWatches; // watch -> the folder (ps_ui_folder_watch)
  std::map<uint64_t, ProcessRecord> processes;   // the processes that run (ps_ui_process_start)
  std::deque<primec::ui::headless::ProcessAnswer> processAnswers;
  std::map<uint64_t, std::unique_ptr<primec::ui::FolderTree>> trees; // ps_ui_tree_create
  std::map<uint64_t, uint64_t> treeParents;                          // embedded tree -> container
  std::map<uint64_t, HeadlessTerminal> terminals;                    // ps_ui_terminal_create
  uint64_t focusedWidget = 0;                                        // ps_ui_widget_focus
  int32_t timerIntervalMs = 0;                                       // ps_ui_timer_set
  int32_t timerCommandId = 0;
  std::map<uint64_t, Display> displays;                              // ps_ui_display_create
  CanvasWorld canvas;                                                // ps_ui_canvas_create and the rest of its section
  std::deque<int32_t> alertAnswers;
  std::map<std::string, std::string> defaultApps;   // extension -> the application that opens it by default
  std::map<std::string, bool> prefs;
  std::map<std::string, int32_t> intPrefs;
  std::map<std::string, std::vector<std::string>> listPrefs;
  std::vector<std::string> recents; // most recent first
  std::string scenario; // every push, in the text form of tests/fixtures/host_calls/scenario.h
  int32_t eventKind = PS_UI_EVENT_NONE;
  uint64_t eventWindow = 0;
  uint64_t eventWidget = 0;
  int32_t eventCommand = 0;
  int32_t eventFolderChange = 0; // the PS_UI_FOLDER_* kind of a PS_UI_EVENT_FOLDER_CHANGED
  int32_t eventProcessStream = 0; // the PS_UI_PROCESS_* stream of a PS_UI_EVENT_PROCESS_OUTPUT
  int32_t eventProcessStatus = 0; // the status of a PS_UI_EVENT_PROCESS_EXIT
  bool eventProcessTimedOut = false;
  int32_t eventProgressPercent = 0;
  bool eventProgressDone = false;
  bool eventProgressOk = false;
  std::string eventText;
  InputFields eventInput;
  std::map<uint64_t, int32_t> watches;            // widget -> PS_UI_WATCH_* bits (ps_ui_widget_watch)
  std::set<std::pair<uint64_t, int32_t>> keysPassed; // (text view, key) whose key down the view did not keep
  // The first frame (PS_UI_FEATURE_FIRST_FRAME): the first window shown, whether the program asked for the event,
  // whether it was delivered, and whether the scenario places it itself (pushFirstFrame); otherwise it comes at the
  // first wait after the first window was shown.
  uint64_t firstShown = 0;
  bool firstFrameWatched = false;
  bool firstFrameDelivered = false;
  bool firstFramePlaced = false;
  std::string returnedText;
  std::string lastError;
  bool panelChosen = false;
  std::vector<std::string> log;
};

// True when `isoDate` is strictly "YYYY-MM-DD" (4-digit year >= 1, month 01..12, valid day for month/leap-year).
inline bool parseIsoDate(const char *isoDate) {
  if (isoDate == nullptr) {
    return false;
  }
  for (int i = 0; i < 10; ++i) {
    const char ch = isoDate[i];
    if (ch == '\0') {
      return false;
    }
    if (i == 4 || i == 7) {
      if (ch != '-') {
        return false;
      }
    } else if (ch < '0' || ch > '9') {
      return false;
    }
  }
  if (isoDate[10] != '\0') {
    return false;
  }
  const int year = (isoDate[0] - '0') * 1000 + (isoDate[1] - '0') * 100 + (isoDate[2] - '0') * 10 +
                   (isoDate[3] - '0');
  const int month = (isoDate[5] - '0') * 10 + (isoDate[6] - '0');
  const int day = (isoDate[8] - '0') * 10 + (isoDate[9] - '0');
  if (year < 1 || month < 1 || month > 12) {
    return false;
  }
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
  const int maxDay = (month == 2 && leap) ? 29 : kDays[month - 1];
  return day >= 1 && day <= maxDay;
}

// True when `text` is well-formed UTF-8 (no overlongs, surrogates or values past U+10FFFF).
inline bool validUtf8(const std::string &text) {
  size_t i = 0;
  const size_t size = text.size();
  auto at = [&](size_t index) { return static_cast<unsigned char>(text[index]); };
  while (i < size) {
    const unsigned char lead = at(i);
    size_t extra = 0;
    uint32_t value = 0;
    if (lead < 0x80) {
      ++i;
      continue;
    } else if (lead >= 0xC2 && lead <= 0xDF) {
      extra = 1;
      value = lead & 0x1Fu;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
      extra = 2;
      value = lead & 0x0Fu;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
      extra = 3;
      value = lead & 0x07u;
    } else {
      return false;
    }
    if (i + extra >= size) {
      return false;
    }
    for (size_t k = 1; k <= extra; ++k) {
      const unsigned char next = at(i + k);
      if ((next & 0xC0u) != 0x80u) {
        return false;
      }
      value = (value << 6) | (next & 0x3Fu);
    }
    if ((extra == 2 && value < 0x800) || (extra == 3 && value < 0x10000) || value > 0x10FFFF ||
        (value >= 0xD800 && value <= 0xDFFF)) {
      return false;
    }
    i += extra + 1;
  }
  return true;
}

struct ProgressBridge {
  std::mutex mutex;
  std::atomic<bool> initialized{false};
  std::atomic<bool> quitting{false};
  std::unordered_set<uint64_t> cancelledOps;
};

inline ProgressBridge &progressBridge() {
  static ProgressBridge instance;
  return instance;
}

inline State &state() {
  static State instance;
  return instance;
}

inline void enqueueAction(Action action) {
  std::lock_guard<std::mutex> lock(progressBridge().mutex);
  state().actions.push_back(std::move(action));
}

inline std::string quote(const char *text) {
  std::string out = "\"";
  for (const char *p = text ? text : ""; *p != '\0'; ++p) {
    switch (*p) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    default:
      out += *p;
    }
  }
  return out + "\"";
}

inline std::string quote(const std::string &text) { return quote(text.c_str()); }

inline std::string flag(bool value) { return value ? "true" : "false"; }

// The file types the headless "app" declares: the same list as apps/text_editor/file_types.txt (a test keeps
// them equal).
struct DocumentType {
  const char *name;
  const char *extensions;
};

inline const std::vector<DocumentType> &documentTypes() {
  static const std::vector<DocumentType> types = {
      {"Plain text", "txt,text"},
      {"Markdown", "md,markdown"},
      {"PrimeStruct source", "prime"},
      {"JSON", "json"},
      {"YAML", "yml,yaml"},
      {"Configuration", "toml,ini,cfg,conf"},
      {"C and C++", "c,h,cc,cpp,hpp,cxx"},
      {"Shell scripts", "sh,bash,zsh"},
      {"Python", "py"},
      {"Web scripts and styles", "js,css"},
      {"Logs", "log"},
  };
  return types;
}

inline const char *HeadlessAppPath = "/Headless/PrimeScroll.app";

inline const char *eventName(int32_t kind) {
  switch (kind) {
  case PS_UI_EVENT_COMMAND:
    return "command";
  case PS_UI_EVENT_WINDOW_CLOSE_REQUESTED:
    return "window_close_requested";
  case PS_UI_EVENT_TEXT_CHANGED:
    return "text_changed";
  case PS_UI_EVENT_QUIT_REQUESTED:
    return "quit_requested";
  case PS_UI_EVENT_CONTROL_CHANGED:
    return "control_changed";
  case PS_UI_EVENT_OPEN_FILE:
    return "open_file";
  case PS_UI_EVENT_POINTER_ENTER:
    return "pointer_enter";
  case PS_UI_EVENT_POINTER_LEAVE:
    return "pointer_leave";
  case PS_UI_EVENT_MOUSE_DOWN:
    return "mouse_down";
  case PS_UI_EVENT_MOUSE_UP:
    return "mouse_up";
  case PS_UI_EVENT_KEY_DOWN:
    return "key_down";
  case PS_UI_EVENT_KEY_UP:
    return "key_up";
  case PS_UI_EVENT_FIRST_FRAME:
    return "first_frame";
  case PS_UI_EVENT_FOLDER_CHANGED:
    return "folder_changed";
  case PS_UI_EVENT_TREE_FILE:
    return "tree_file";
  case PS_UI_EVENT_PROCESS_OUTPUT:
    return "process_output";
  case PS_UI_EVENT_PROCESS_EXIT:
    return "process_exit";
  case PS_UI_EVENT_DISPLAY_CLICK:
    return "display_click";
  case PS_UI_EVENT_DISPLAY_RESIZE:
    return "display_resize";
  case PS_UI_EVENT_TEXT_FIELD_CHANGED:
    return "text_field_changed";
  case PS_UI_EVENT_TEXT_FIELD_SUBMITTED:
    return "text_field_submitted";
  case PS_UI_EVENT_TABLE_SELECTION_CHANGED:
    return "table_selection_changed";
  case PS_UI_EVENT_TABLE_ROW_ACTIVATED:
    return "table_row_activated";
  case PS_UI_EVENT_TABLE_CONTEXT_MENU:
    return "table_context_menu";
  case PS_UI_EVENT_PROGRESS:
    return "progress";
  case PS_UI_EVENT_SELECTION_CHANGED:
    return "selection_changed";
  case PS_UI_EVENT_GUTTER_CLICKED:
    return "gutter_clicked";
  case PS_UI_EVENT_TAB_SELECTED:
    return "tab_selected";
  case PS_UI_EVENT_TAB_CLOSE_REQUESTED:
    return "tab_close_requested";
  case PS_UI_EVENT_TAB_CONTEXT_MENU:
    return "tab_context_menu";
  case PS_UI_EVENT_TERMINAL_EXIT:
    return "terminal_exit";
  case PS_UI_EVENT_TERMINAL_LINK_CLICKED:
    return "terminal_link_clicked";
  case PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED:
    return "list_disclosure_toggled";
  default:
    return "none";
  }
}

// The function a test installs to observe an off-thread call (setFaultHook); empty means exit 3.
inline std::function<void(const std::string &)> &faultHook() {
  static std::function<void(const std::string &)> hook;
  return hook;
}

// True when the app runs and the call comes from another thread than the one that called ps_ui_init.
inline bool calledOffOwnerThread() {
  const State &s = state();
  return s.initialized && s.owner != std::this_thread::get_id();
}

// Faults an off-thread call as the program's fault path does: the message on stderr and exit code 3, or the test's
// hook when one is installed. `call` is a logged call text such as `ps_ui_window_add_tab(1, 2)`.
inline void faultOffMainThread(const std::string &call) {
  const std::string message = "ui call off the main thread: " + call.substr(0, call.find('('));
  if (faultHook()) {
    faultHook()(message);
    return;
  }
  std::fprintf(stderr, "%s\n", message.c_str());
  std::fflush(stderr);
  std::_Exit(3);
}

// Logs one call and passes its result through. A call from another thread than the app's faults instead and leaves
// the log alone.
template <class T> T logged(const std::string &call, T result, const std::string &shown) {
  if (calledOffOwnerThread()) {
    faultOffMainThread(call);
    return result;
  }
  state().log.push_back(call + " -> " + shown);
  return result;
}

inline bool loggedFlag(const std::string &call, bool result) { return logged(call, result, flag(result)); }

inline uint64_t loggedHandle(const std::string &call, uint64_t result) {
  return logged(call, result, std::to_string(result));
}

// True when the app is running and the call comes from its thread.
inline bool usable() {
  const State &s = state();
  return s.initialized && s.owner == std::this_thread::get_id();
}

inline Window *liveWindow(uint64_t handle) {
  auto it = state().windows.find(handle);
  return it != state().windows.end() && !it->second.state.closed ? &it->second : nullptr;
}

// The lines of `text`: a line ends at a line break, the empty line after a final line break is not a line, and an empty
// text has one.
inline int32_t textLineCount(const std::string &text) {
  int32_t lines = 1;
  for (size_t at = 0; at < text.size(); ++at) {
    if (text[at] == '\n' && at + 1 < text.size()) {
      ++lines;
    }
  }
  return lines;
}

inline TextView *textView(uint64_t handle) {
  auto it = state().textViews.find(handle);
  return it != state().textViews.end() ? &it->second : nullptr;
}

inline Toolbar *toolbar(uint64_t handle) {
  auto it = state().toolbars.find(handle);
  return it != state().toolbars.end() ? &it->second : nullptr;
}

inline Menu *menu(uint64_t handle) {
  auto it = state().menus.find(handle);
  return it != state().menus.end() ? &it->second : nullptr;
}

inline primec::ui::FolderTree *folderTree(uint64_t handle) {
  auto it = state().trees.find(handle);
  return it != state().trees.end() ? it->second.get() : nullptr;
}

inline Control *control(uint64_t handle) {
  auto it = state().controls.find(handle);
  return it != state().controls.end() ? &it->second : nullptr;
}

// The window whose content holds the control (directly or through forms and tabs); 0 when none.
inline uint64_t windowOfControl(uint64_t handle) {
  uint64_t root = handle;
  for (int depth = 0; depth < 64; ++depth) {
    const Control *c = control(root);
    if (c == nullptr) {
      break;
    }
    if (c->ownerWindow != 0 && liveWindow(c->ownerWindow) != nullptr) {
      return c->ownerWindow;
    }
    if (c->parent == 0) {
      break;
    }
    root = c->parent;
  }
  for (const auto &entry : state().windows) {
    if (!entry.second.state.closed && entry.second.state.content == root) {
      return entry.first;
    }
  }
  return 0;
}

inline uint64_t windowOfTextView(uint64_t handle) {
  const TextView *v = textView(handle);
  if (v == nullptr) {
    return 0;
  }
  if (v->window != 0 && liveWindow(v->window) != nullptr) {
    return v->window;
  }
  return v->parent != 0 ? windowOfControl(v->parent) : 0;
}

// The live display `handle`; `displayEvenClosed` also finds one whose area went or whose window closed.
inline Display *displayEvenClosed(uint64_t handle) {
  auto it = state().displays.find(handle);
  return it != state().displays.end() ? &it->second : nullptr;
}

inline Display *display(uint64_t handle) {
  Display *found = displayEvenClosed(handle);
  return found != nullptr && !found->closed ? found : nullptr;
}

// Takes the display of `window` away (its area went, or the window closed), NativeUiHeadlessDisplay.cpp.
void dropWindowDisplay(uint64_t window);
// True when the display has a clickable box with this id.
bool displayHasClickable(const Display &display, const std::string &id);

// Changes the disk as a scripted action asks (DiskWrite, DiskRemove, DiskFolder), NativeUiHeadlessTree.cpp.
void applyDiskAction(const Action &action);

// With no user action left: waits for the running script of the first window that has one, appends its output to the
// window's output text and delivers the end command. False when no script runs.
bool deliverScriptEvent();
// A queued pointer or key action: true when it produced an event (the widget watches it), NativeUiHeadlessInput.cpp.
bool deliverInputAction(const Action &action);
// A queued terminal output, exit, or Command-click link action: true when it produced an event, NativeUiHeadlessTerminal.cpp.
bool deliverTerminalAction(const Action &action);
// A queued periodic timer tick: true when timer is active and no unconsumed matching command is queued, NativeUiHeadlessTextSearch.cpp.
bool deliverTimerTick();
// A queued hierarchical RichList disclosure toggle: true when list has an item with `hasChildren`, NativeUiHeadlessControls.cpp.
bool deliverRichListDisclosure(const Action &action);

inline bool activeWindowHasPreview() {
  const Window *w = liveWindow(state().activeWindow);
  return w != nullptr && w->state.preview;
}

inline bool entryChecked(const MenuEntry &entry) {
  return entry.checked || (entry.followsPreview && activeWindowHasPreview());
}

inline void renderPreview(Window &w, const TextView &view) {
  w.previewPage = primec::ui::markdownPreviewPage(view.text);
  ++w.state.previewRenders;
}

inline void setEvent(int32_t kind, uint64_t window = 0, uint64_t widget = 0, int32_t command = 0,
                     std::string text = std::string()) {
  State &s = state();
  s.eventKind = kind;
  s.eventText = std::move(text);
  s.eventWindow = window;
  s.eventWidget = widget;
  s.eventCommand = command;
  s.eventFolderChange = 0;
  s.eventProcessStream = 0;
  s.eventProcessStatus = 0;
  s.eventProcessTimedOut = false;
  s.eventProgressPercent = 0;
  s.eventProgressDone = false;
  s.eventProgressOk = false;
  s.eventInput = InputFields{};
}

// Applies queued actions until one produces an event. Returns false when the
// queue ran dry.
// Delivers the first frame when the program asked for it and a window was shown.
inline bool deliverFirstFrame() {
  State &s = state();
  if (!s.firstFrameWatched || s.firstFrameDelivered || s.firstShown == 0) {
    return false;
  }
  s.firstFrameDelivered = true;
  setEvent(PS_UI_EVENT_FIRST_FRAME, s.firstShown);
  return true;
}

inline bool deliverNextEvent() {
  State &s = state();
  if (deliverImmediateCanvasEvent()) {
    return true;
  }
  if (!s.firstFramePlaced && deliverFirstFrame()) {
    return true;
  }
  for (;;) {
    Action action;
    {
      std::lock_guard<std::mutex> lock(progressBridge().mutex);
      if (s.actions.empty()) {
        break;
      }
      action = std::move(s.actions.front());
      s.actions.pop_front();
    }
    switch (action.kind) {
    case Action::Kind::Command:
      setEvent(PS_UI_EVENT_COMMAND, 0, 0, action.command);
      return true;
    case Action::Kind::Quit:
      setEvent(PS_UI_EVENT_QUIT_REQUESTED);
      return true;
    case Action::Kind::Activate:
      if (liveWindow(action.handle) != nullptr) {
        s.activeWindow = action.handle;
      }
      break;
    case Action::Kind::CloseWindow:
      if (liveWindow(action.handle) != nullptr) {
        setEvent(PS_UI_EVENT_WINDOW_CLOSE_REQUESTED, action.handle);
        return true;
      }
      break;
    case Action::Kind::Toggle: {
      Control *box = control(action.handle);
      if (box != nullptr && box->kind == Control::Kind::CheckBox) {
        box->checked = !box->checked;
        setEvent(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(action.handle), action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::Select: {
      Control *popup = control(action.handle);
      if (popup != nullptr && popup->kind == Control::Kind::Popup && action.command >= 0 &&
          static_cast<size_t>(action.command) < popup->items.size()) {
        popup->selected = action.command;
        setEvent(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(action.handle), action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::Click: {
      const Control *button = control(action.handle);
      if (button != nullptr && button->kind == Control::Kind::Button) {
        setEvent(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(action.handle), action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::OpenFile:
      setEvent(PS_UI_EVENT_OPEN_FILE, 0, 0, 0, action.text);
      return true;
    case Action::Kind::FolderChange:
      // Delivered only for a watch that is live at replay time, as a pointer event is only for a watched widget.
      if (s.folderWatches.count(action.handle) != 0) {
        setEvent(PS_UI_EVENT_FOLDER_CHANGED, 0, action.handle, 0, action.text);
        s.eventFolderChange = action.command;
        return true;
      }
      break;
    case Action::Kind::ProcessOutput:
      // Delivered only for a process that runs at replay time (not one that was stopped or has ended).
      if (s.processes.count(action.handle) != 0) {
        setEvent(PS_UI_EVENT_PROCESS_OUTPUT, 0, action.handle, 0, action.text);
        s.eventProcessStream = action.command;
        return true;
      }
      break;
    case Action::Kind::ProcessExit:
      if (s.processes.count(action.handle) != 0) {
        s.processes.erase(action.handle);
        setEvent(PS_UI_EVENT_PROCESS_EXIT, 0, action.handle);
        s.eventProcessStatus = action.command;
        s.eventProcessTimedOut = action.second == "t";
        return true;
      }
      break;
    case Action::Kind::TreeFile: {
      const primec::ui::FolderTree *tree = folderTree(action.handle);
      const primec::ui::FolderTree::Node *item =
          tree != nullptr ? tree->find(action.text) : nullptr;
      if (item != nullptr && !item->folder) {
        setEvent(PS_UI_EVENT_TREE_FILE, 0, action.handle, 0, action.text);
        return true;
      }
      break;
    }
    case Action::Kind::DisplayClick: {
      const Display *shown = display(action.handle);
      if (shown != nullptr && displayHasClickable(*shown, action.text)) {
        setEvent(PS_UI_EVENT_DISPLAY_CLICK, shown->window, action.handle, 0, action.text);
        return true;
      }
      break;
    }
    case Action::Kind::DisplayResize: {
      Display *shown = display(action.handle);
      if (shown != nullptr) {
        shown->areaWidth = action.command;
        setEvent(PS_UI_EVENT_DISPLAY_RESIZE, shown->window, action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::TreeExpand:
      if (primec::ui::FolderTree *tree = folderTree(action.handle); tree != nullptr) {
        tree->setExpanded(action.text, action.command != 0);
      }
      break;
    case Action::Kind::DiskWrite:
    case Action::Kind::DiskRemove:
    case Action::Kind::DiskFolder:
      applyDiskAction(action);
      break;
    case Action::Kind::Rows: {
      Control *list = control(action.handle);
      if (list != nullptr && list->kind == Control::Kind::List) {
        list->picked.clear();
        for (size_t from = 0; from < action.text.size();) {
          size_t comma = action.text.find(',', from);
          comma = comma == std::string::npos ? action.text.size() : comma;
          const int32_t row = std::atoi(action.text.substr(from, comma - from).c_str());
          if (row >= 0 && static_cast<size_t>(row) < list->items.size()) {
            list->picked.insert(row);
          }
          from = comma + 1;
        }
        setEvent(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(action.handle), action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::Selection: {
      TextView *view = textView(action.handle);
      if (view != nullptr) {
        const size_t size = view->text.size();
        const size_t start = view->selectionStart;
        const size_t end = view->selectionEnd;
        view->selectionStart = std::min(static_cast<size_t>(action.command), size);
        view->selectionEnd = std::min(static_cast<size_t>(std::atoll(action.text.c_str())), size);
        if (view->watchSelection && (start != view->selectionStart || end != view->selectionEnd)) {
          setEvent(PS_UI_EVENT_SELECTION_CHANGED, windowOfTextView(action.handle), action.handle);
          return true;
        }
      }
      break;
    }
    case Action::Kind::GutterClick: {
      const TextView *view = textView(action.handle);
      if (view != nullptr && view->lineNumbers) {
        setEvent(PS_UI_EVENT_GUTTER_CLICKED, windowOfTextView(action.handle), action.handle, action.command);
        return true;
      }
      break;
    }
    case Action::Kind::ScrollTo: {
      TextView *view = textView(action.handle);
      if (view != nullptr) {
        view->firstLine = std::max<int32_t>(action.command, 1);
      }
      break;
    }
    case Action::Kind::TextChanged: {
      const TextView *view = textView(action.handle);
      if (view != nullptr) {
        setEvent(PS_UI_EVENT_TEXT_CHANGED, windowOfTextView(action.handle), action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::Canvas:
      // An action that is no event itself may have raised one (the keyboard moving to a field): it comes first.
      if (deliverCanvasAction(action) || deliverImmediateCanvasEvent()) {
        return true;
      }
      break;
    case Action::Kind::Input:
      if (deliverInputAction(action)) {
        return true;
      }
      break;
    case Action::Kind::WaitScript:
      if (deliverScriptEvent()) {
        return true;
      }
      break;
    case Action::Kind::FirstFrame:
      if (deliverFirstFrame()) {
        return true;
      }
      break;
    case Action::Kind::TypeText: {
      uint64_t handle = action.handle;
      if (handle == 0 && !s.textViews.empty()) {
        handle = s.textViews.begin()->first;
      }
      TextView *view = textView(handle);
      if (view != nullptr && view->editable) {
        view->text += action.text;
        view->selectionStart = view->selectionEnd = view->text.size();
        view->modified = true;
        setEvent(PS_UI_EVENT_TEXT_CHANGED, windowOfTextView(handle), handle);
        return true;
      }
      break;
    }
    case Action::Kind::TextFieldChange: {
      Control *field = control(action.handle);
      if (field != nullptr && (field->kind == Control::Kind::TextField || field->kind == Control::Kind::SearchField ||
                               field->kind == Control::Kind::TextArea)) {
        field->text = action.text;
        setEvent(PS_UI_EVENT_TEXT_FIELD_CHANGED, windowOfControl(action.handle), action.handle, 0, field->text);
        return true;
      }
      break;
    }
    case Action::Kind::TextFieldSubmit: {
      const Control *field = control(action.handle);
      if (field != nullptr &&
          (field->kind == Control::Kind::TextField || field->kind == Control::Kind::SearchField)) {
        setEvent(PS_UI_EVENT_TEXT_FIELD_SUBMITTED, windowOfControl(action.handle), action.handle, 0, field->text);
        return true;
      }
      break;
    }
    case Action::Kind::TableSelectRow: {
      Control *table = control(action.handle);
      if (table != nullptr && (table->kind == Control::Kind::Table || table->kind == Control::Kind::RichList)) {
        if (action.text.empty()) {
          table->selectedRowId.clear();
          setEvent(PS_UI_EVENT_TABLE_SELECTION_CHANGED, windowOfControl(action.handle), action.handle, 0, "");
          return true;
        }
        const bool exists =
            table->kind == Control::Kind::Table
                ? std::any_of(table->tableRows.begin(), table->tableRows.end(),
                              [&](const Control::TableRow &r) { return r.id == action.text; })
                : std::any_of(table->richListItems.begin(), table->richListItems.end(),
                              [&](const Control::RichListItem &r) { return r.id == action.text; });
        if (exists) {
          table->selectedRowId = action.text;
          setEvent(PS_UI_EVENT_TABLE_SELECTION_CHANGED, windowOfControl(action.handle), action.handle, 0,
                   table->selectedRowId);
          return true;
        }
      }
      break;
    }
    case Action::Kind::TableActivateRow: {
      const Control *table = control(action.handle);
      if (table != nullptr && (table->kind == Control::Kind::Table || table->kind == Control::Kind::RichList)) {
        const bool exists =
            table->kind == Control::Kind::Table
                ? std::any_of(table->tableRows.begin(), table->tableRows.end(),
                              [&](const Control::TableRow &r) { return r.id == action.text; })
                : std::any_of(table->richListItems.begin(), table->richListItems.end(),
                              [&](const Control::RichListItem &r) { return r.id == action.text; });
        if (exists) {
          setEvent(PS_UI_EVENT_TABLE_ROW_ACTIVATED, windowOfControl(action.handle), action.handle, 0, action.text);
          return true;
        }
      }
      break;
    }
    case Action::Kind::TableContextMenu: {
      const Control *table = control(action.handle);
      if (table != nullptr && (table->kind == Control::Kind::Table || table->kind == Control::Kind::RichList)) {
        const bool rowExists =
            table->kind == Control::Kind::Table
                ? std::any_of(table->tableRows.begin(), table->tableRows.end(),
                              [&](const Control::TableRow &r) { return r.id == action.text; })
                : std::any_of(table->richListItems.begin(), table->richListItems.end(),
                              [&](const Control::RichListItem &r) { return r.id == action.text; });
        const auto itemFound = std::find_if(
            table->contextMenu.begin(), table->contextMenu.end(),
            [&](const Control::ContextMenuItem &item) { return !item.separator && item.id == action.second; });
        if (rowExists && itemFound != table->contextMenu.end()) {
          setEvent(PS_UI_EVENT_TABLE_CONTEXT_MENU, windowOfControl(action.handle), action.handle, 0,
                   action.text + "\x1F" + action.second);
          return true;
        }
      }
      break;
    }
    case Action::Kind::Progress:
      setEvent(PS_UI_EVENT_PROGRESS, 0, action.handle, action.command, action.text);
      s.eventProgressPercent = action.progressPercent;
      s.eventProgressDone = action.progressDone;
      s.eventProgressOk = action.progressOk;
      return true;
    case Action::Kind::DatePickerChange: {
      Control *picker = control(action.handle);
      if (picker != nullptr && picker->kind == Control::Kind::DatePicker &&
          parseIsoDate(action.text.c_str())) {
        picker->text = action.text;
        setEvent(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(action.handle), action.handle);
        return true;
      }
      break;
    }
    case Action::Kind::TabSelect: {
      Control *bar = control(action.handle);
      if (bar != nullptr && bar->kind == Control::Kind::TabBar) {
        const bool exists = std::any_of(bar->tabs.begin(), bar->tabs.end(),
                                        [&](const Control::TabItem &t) { return t.id == action.text; });
        if (exists) {
          bar->selectedRowId = action.text;
          setEvent(PS_UI_EVENT_TAB_SELECTED, windowOfControl(action.handle), action.handle, 0, action.text);
          return true;
        }
      }
      break;
    }
    case Action::Kind::TabCloseRequest: {
      const Control *bar = control(action.handle);
      if (bar != nullptr && bar->kind == Control::Kind::TabBar) {
        const bool exists = std::any_of(bar->tabs.begin(), bar->tabs.end(),
                                        [&](const Control::TabItem &t) { return t.id == action.text; });
        if (exists) {
          setEvent(PS_UI_EVENT_TAB_CLOSE_REQUESTED, windowOfControl(action.handle), action.handle, 0, action.text);
          return true;
        }
      }
      break;
    }
    case Action::Kind::TabContextMenu: {
      const Control *bar = control(action.handle);
      if (bar != nullptr && bar->kind == Control::Kind::TabBar) {
        const bool tabExists = std::any_of(bar->tabs.begin(), bar->tabs.end(),
                                           [&](const Control::TabItem &t) { return t.id == action.text; });
        const bool itemExists = std::any_of(
            bar->contextMenu.begin(), bar->contextMenu.end(),
            [&](const Control::ContextMenuItem &item) { return !item.separator && item.id == action.second; });
        if (tabExists && itemExists) {
          setEvent(PS_UI_EVENT_TAB_CONTEXT_MENU, windowOfControl(action.handle), action.handle, 0,
                   action.text + "\x1F" + action.second);
          return true;
        }
      }
      break;
    }
    case Action::Kind::TerminalOutput:
    case Action::Kind::TerminalExit:
    case Action::Kind::TerminalLinkClick:
      if (deliverTerminalAction(action)) {
        return true;
      }
      break;
    case Action::Kind::TimerTick:
      if (deliverTimerTick()) {
        return true;
      }
      break;
    case Action::Kind::RichListDisclosure:
      if (deliverRichListDisclosure(action)) {
        return true;
      }
      break;
    }
  }
  return deliverScriptEvent();
}

} // namespace primec::ui::headless::detail
