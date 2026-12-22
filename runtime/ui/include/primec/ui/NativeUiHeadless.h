#pragma once

// Control surface of the headless native UI backend (runtime/ui/src/headless/). The
// backend implements the whole C ABI in memory: it keeps the widget tree,
// replays a scripted list of user actions through ps_ui_wait_event, answers
// dialogs from scripted answers, and records every ABI call.
//
// One backend instance exists per process and, like the ABI, belongs to a
// single thread. Call `reset` before each scenario.

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace primec::ui::headless {

// Forgets all state (widgets, queued actions, the call log) and lets
// ps_ui_init run again. Handles start again from 1.
void reset();
// Every ABI call from another thread than the one that called ps_ui_init faults with
// "ui call off the main thread: <function>". The fault is reported to `hook` when one is set (the call then returns
// its failure value, and `reset` keeps the hook); without one it prints the message to stderr and exits with code 3,
// as the program's fault path does. An empty function removes the hook.
void setFaultHook(std::function<void(const std::string &)> hook);
// How long a script run may show no sign of life (ps_script_progress: output, runner beats, compile CPU) before the
// backend stops it; the default is 20 s. A test that needs a silent run stopped soon sets a short one and restores it.
void setScriptSilenceLimit(std::chrono::milliseconds limit);
// Every push since the last reset, as the text form `applyHeadlessScenario` replays
// (tests/fixtures/host_calls/scenario.h): lets a test run the same scenario in a compiled program.
std::string pushedScenario();

// User actions, replayed in order by ps_ui_wait_event. When none is left,
// ps_ui_wait_event returns PS_UI_EVENT_QUIT_REQUESTED so scripted programs end.
void pushCommand(int32_t commandId);
// Types `text` at the end of a text view: the view becomes modified and a
// PS_UI_EVENT_TEXT_CHANGED event is delivered. widget 0 means the first live
// text view; an action whose target is gone by replay time is skipped.
void pushTypeText(uint64_t widget, std::string text);
void pushCloseWindow(uint64_t window);
// Waits for the running script of the first window that has one (ps_ui_script_run) and delivers its output and end
// command, then goes on (`wait` in pushedScenario). Without it the output arrives only when no action is left.
void pushWaitScript();
// Places the first frame (PS_UI_EVENT_FIRST_FRAME, `frame` in pushedScenario) among the actions: it is delivered there
// when the program asked for it and a window was shown, and skipped otherwise. Without it the first frame comes at the
// first wait after the first window was shown, ahead of the actions.
void pushFirstFrame();
void pushQuit();
// Makes `window` the active (key) window when replayed; no event is delivered.
void pushActivateWindow(uint64_t window);
// The user clicks a check box (it flips) or chooses item `index` of a pop-up; either delivers
// PS_UI_EVENT_CONTROL_CHANGED (recorded in pushedScenario as `check:H` and `popup:H:I`). An action whose control
// is gone or of another kind by replay time is skipped.
void pushToggleCheckBox(uint64_t checkBox);
void pushSelectPopupItem(uint64_t popup, int32_t index);
// The user clicks a button (PS_UI_EVENT_CONTROL_CHANGED, `click:H`), or the system asks the app to open a file
// (PS_UI_EVENT_OPEN_FILE, `openfile:PATH`). The application the headless "system" opens a file extension with after ps_ui_set_default_app ("" when none).
void pushClickButton(uint64_t button);
// The user selects exactly these rows of a list (PS_UI_EVENT_CONTROL_CHANGED, `rows:H:1,3`; an empty list clears the
// selection), and the rows that are selected, ascending.
void pushSelectListRows(uint64_t list, std::vector<int32_t> rows);
std::vector<int32_t> listSelection(uint64_t list);
void pushOpenFile(std::string path);
// A change under a watched folder (PS_UI_FEATURE_FOLDER_WATCH): `kind` (PS_UI_FOLDER_*) happens to `path`, which
// reaches the program as PS_UI_EVENT_FOLDER_CHANGED of `watch`, as ps_ui_folder_watch returned it (`fchange:H:K:PATH`
// in pushedScenario). An action whose watch is gone by replay time is skipped. The folders being watched, by watch.
void pushFolderChange(uint64_t watch, int32_t kind, std::string path);
std::vector<std::pair<uint64_t, std::string>> watchedFolders();
// Processes (PS_UI_FEATURE_PROCESS). The headless backend starts no process: ps_ui_process_start answers a non-empty
// program with a handle and takes the next scripted answer, which becomes the process's events. The answer's output
// (stdout) and errors (stderr) arrive as PS_UI_EVENT_PROCESS_OUTPUT events, then the exit event with `status` (and
// `timedOut`), unless `hangs` is set (the process never ends, as a hung child). `after` is how many actions that are
// queued already come first, so a test places the child's answer among the user's actions; 0 answers at once. A start
// with no answer left hangs, silently. `procanswer:A:S:F:OUT:ERR` in pushedScenario (F: 1 timed out, 2 hangs; the
// texts have ':' as %3A). Events of a process that was stopped, or has ended, are skipped at replay.
struct ProcessAnswer {
  std::string output;
  std::string errors;
  int32_t status = 0;
  bool timedOut = false;
  bool hangs = false;
  int32_t after = 0;
  // More pieces of standard output, each placed `first` actions from the front of the queue as it is when the process
  // starts (like `after`; the exit event follows the last piece): the replies of a dialogue that answer what the program
  // does in between, such as a debug session that stops again after a click (`:P:OUT` pairs after the errors of `procanswer` in pushedScenario).
  std::vector<std::pair<int32_t, std::string>> later;
};
void pushProcessAnswer(ProcessAnswer answer);
// The text the program wrote to a process's input so far, and whether it closed the input.
std::string processInput(uint64_t process);
bool processInputClosed(uint64_t process);
// The processes that run now (started, not ended, not stopped), ascending.
std::vector<uint64_t> runningProcesses();
// Folder trees (PS_UI_FEATURE_FOLDER_TREE). The user chooses the file `path` in `tree` (PS_UI_EVENT_TREE_FILE, delivered
// when the tree shows that file; `treefile:H:PATH` in pushedScenario), and opens or closes the folder `path` of it (no
// event; `treeopen:H:PATH`, `treeclose:H:PATH`). The tree reads the real disk, so a test builds its folders in a scratch
// directory; to change them while the scenario runs it pushes `pushDiskWrite` (the file gets the text; an existing
// file's modification time moves two seconds on, so the change shows whatever the clock's resolution), `pushDiskRemove`
// (a file, or a folder with all it holds) and `pushDiskMakeFolder` (`diskwrite:PATH:TEXT`, `diskremove:PATH`,
// `diskfolder:PATH`). `treeRows` is what the user sees of the tree, one line per row, top down: the item's name
// indented two spaces for each folder above it, with "/" after a folder's name.
void pushTreeFile(uint64_t tree, std::string path);
void pushTreeExpand(uint64_t tree, std::string path, bool expanded);
void pushDiskWrite(std::string path, std::string text);
void pushDiskRemove(std::string path);
void pushDiskMakeFolder(std::string path);
std::vector<std::string> treeRows(uint64_t tree);
// Displays (PS_UI_FEATURE_DISPLAY). The user clicks the box with `id` of `display` (PS_UI_EVENT_DISPLAY_CLICK, delivered
// when the display has a clickable box with that id; `dclick:H:ID` in pushedScenario). `windowDisplay` is the last display
// of a window's development area (0 for none; it may be closed). `displayNodes` is what the user sees of it, one line per node, children indented
// two spaces under their box, in the order they were added (the last picture of a display whose area went or whose window
// closed stays readable, though its calls fail): `box X,Y WxH color id=ID` (no id for a box that cannot be
// clicked), `label X,Y WxH color "text"` and `badge X,Y WxH color "text"`; `displaySize` is the content size.
void pushDisplayClick(uint64_t display, std::string id);
// The area of `display` becomes `width` wide (PS_UI_EVENT_DISPLAY_RESIZE; `dresize:H:W` in pushedScenario). A display's
// area starts 480 wide. Resizes still waiting for delivery merge into one event with the last width, as a drag does.
void pushDisplayResize(uint64_t display, int32_t width);
uint64_t windowDisplay(uint64_t window);
std::vector<std::string> displayNodes(uint64_t display);
std::pair<int32_t, int32_t> displaySize(uint64_t display);
// The user's pointer and keys (PS_UI_FEATURE_INPUT_EVENTS): the pointer moves onto or off `widget` (`enter:H:X:Y:M`,
// `leave:H:X:Y:M`), presses or releases `button` on it (`down:H:B:X:Y:M:C`, `up:H:B:X:Y:M:C`; a whole click is a
// down, an up and, for a button, `click:H`), or presses or releases `key` (a code of PS_UI_KEY_* or a code point)
// while it has focus (`keydown:H:K:M:R`, `keyup:H:K:M`). An action is delivered only when the program watches that
// event of the widget (ps_ui_widget_watch) at replay time, and skipped otherwise. A text view keeps the keys it uses,
// as a platform's does: a character, Enter or Tab without Command is typed (the text changes and
// PS_UI_EVENT_TEXT_CHANGED is delivered); the other named keys without Command are kept too (the caret is not
// modelled); only Escape and keys with Command reach the program, and a key up only after its key down did.
void pushPointerEnter(uint64_t widget, int32_t x, int32_t y, int32_t modifiers = 0);
void pushPointerLeave(uint64_t widget, int32_t x, int32_t y, int32_t modifiers = 0);
void pushMouseDown(uint64_t widget, int32_t button, int32_t x, int32_t y, int32_t modifiers = 0, int32_t clickCount = 1);
void pushMouseUp(uint64_t widget, int32_t button, int32_t x, int32_t y, int32_t modifiers = 0, int32_t clickCount = 1);
void pushKeyDown(uint64_t widget, int32_t key, int32_t modifiers = 0, bool repeat = false);
void pushKeyUp(uint64_t widget, int32_t key, int32_t modifiers = 0);
// The PS_UI_WATCH_* bits the program asked for on `widget` (0 for none or a bad handle).
int32_t watchedEvents(uint64_t widget);
std::string defaultApp(const std::string &extension);
// The open windows of the tab group `window` belongs to, in tab order; empty when it is in none.
std::vector<uint64_t> tabGroup(uint64_t window);
// The document path stored with a window ("" when none or the handle is bad).
std::string windowPath(uint64_t window);

// Answers for the next dialogs of each kind, consumed in order. With none left
// the panels answer "" (cancelled) and alerts answer 0 (the default button).
void pushOpenPanelAnswer(std::string path);
void pushSavePanelAnswer(std::string path);
// The answer of the next ps_ui_open_folder_panel (`openfolder:PATH` in pushedScenario).
void pushOpenFolderPanelAnswer(std::string path);
void pushAlertAnswer(int32_t button);

// One line per ABI call, in order, such as
//   ps_ui_window_create("Untitled", 720, 480) -> 2
// Strings are quoted with \" \\ \n escapes; booleans print true/false.
const std::vector<std::string> &callLog();

// Inspection of the in-memory widget tree (false / "" / 0 for a bad handle).
struct WindowState {
  bool exists = false;
  std::string title;
  int32_t width = 0;
  int32_t height = 0;
  uint64_t content = 0;
  bool edited = false;
  bool shown = false;
  bool closed = false;
  std::string autosaveName; // set with ps_ui_window_set_autosave_name
  bool preview = false;     // the preview pane is on (ps_ui_window_set_preview)
  int32_t previewRenders = 0; // how many times the preview page was built
  int32_t previewMode = 0;    // PS_UI_PREVIEW_TEXT, _SPLIT or _ONLY
  uint64_t toolbar = 0;       // the toolbar shown on the window (0 for none)
  int32_t toolbarSelected = -1; // the command of the selected segment of the toolbar (-1 for none)
  int32_t style = 0;          // the PS_UI_WINDOW_* style (ps_ui_window_set_style)
  bool outputVisible = false; // the output pane under the content (ps_ui_window_set_output_visible, a script run)
  bool scriptRunning = false; // ps_ui_script_run until its end command is delivered
  std::string output;         // what the output pane shows
  uint64_t sidebar = 0; // the folder tree shown at the left (ps_ui_window_set_sidebar), 0 for none
  // The development area beside the sidebar (ps_ui_window_set_development_area).
  bool developmentArea = false;
  uint64_t activeSheet = 0; // the sheet window currently presented on this window (0 for none)
  uint64_t sheetParent = 0; // the parent window this window is presented as a sheet on (0 for none)
};
WindowState windowState(uint64_t window);
// Every window the last run created, closed ones included (their last picture stays readable), by ascending handle.
std::vector<uint64_t> windowHandles();
// The page the window's preview shows (primec::ui::markdownPreviewPage of the text view's text when it
// was last rendered); "" when the window has no preview.
std::string previewPage(uint64_t window);
// The user selects bytes [start, end) of a text view (no event; `select:H:S:E` in pushedScenario), and the selection
// as {start, end}. Typing moves the caret to the end of the text.
void pushSelectText(uint64_t textView, int32_t start, int32_t end);
// The user clicks line `line` (from 1) in the gutter of a text view that shows line numbers (PS_UI_EVENT_GUTTER_CLICKED;
// `gutter:H:L` in pushedScenario). A selection that moves in a view that asked for it (ps_ui_text_view_watch_selection)
// raises PS_UI_EVENT_SELECTION_CHANGED.
void pushGutterClick(uint64_t textView, int32_t line);
std::pair<int32_t, int32_t> selection(uint64_t textView);
// The user scrolls a text view so that line `line` (from 1) is at the top (no event; `scroll:H:L` in pushedScenario).
void pushScrollTo(uint64_t textView, int32_t line);
// The toolbar shown on the window, one line per item: "button Bold [bold] #20", "segments Editor|Split|Preview #1
// [selected 2]", "menu Heading [textformat]" followed by its items indented ("  Heading 1 #31"), "-" for a separator.
// Empty when the window has none.
std::vector<std::string> toolbarOutline(uint64_t window);
bool isMonospace(uint64_t textView);
// True when the line number bar of the text view is shown.
bool lineNumbersVisible(uint64_t textView);
std::string gutterMarks(uint64_t textView);
int32_t textViewAnnotationLine(uint64_t view);
std::string textViewAnnotationText(uint64_t view);
// True when the text view wraps long lines (the default).
bool lineWrapping(uint64_t textView);
// The point size set with ps_ui_text_view_set_font_size (0 when never set).
int32_t fontSize(uint64_t textView);
// How the preview's source and page scroll together (PS_UI_SCROLL_*; blocks by default).
int32_t previewScrollMode();
bool checkBoxChecked(uint64_t checkBox);
// The chosen item of a pop-up (-1 for none or a bad handle).
int32_t popupSelected(uint64_t popup);
// The controls under `root` as indented lines, such as
//   tabs selected=0
//     page "General":
//       form
//         heading "Startup"
//         row "Font size": popup [12|14] selected=1
//         control: checkbox "Wrap" [checked]
std::vector<std::string> controlOutline(uint64_t root);
// Notes a recent file the way the program does (recorded in pushedScenario as `recent:path`); the
// list, most recent first.
void pushRecentFile(const std::string &path);
std::vector<std::string> recentFiles();
// True when some menu item added with `commandId` carries a check mark.
bool menuItemChecked(int32_t commandId);
// False when every menu item added with `commandId` was disabled with ps_ui_menu_set_enabled (true for none).
bool menuItemEnabled(int32_t commandId);
// The boolean preferences: the program reads and writes them through ps_ui_pref_*; a test sets a
// starting value before the run (recorded in pushedScenario as `pref:key=0|1`) and reads it back.
void setBoolPref(const std::string &key, bool value);
bool boolPref(const std::string &key, bool fallback);
// The integer and list preferences the same way (`pint:key=3` and `plist:key=a,b` in pushedScenario).
void setIntPref(const std::string &key, int32_t value);
int32_t intPref(const std::string &key, int32_t fallback);
void setPrefList(const std::string &key, const std::vector<std::string> &items);
std::vector<std::string> prefList(const std::string &key);
// One styled byte range of a text view, in call order (see ps_ui_text_view_add_style).
struct StyleRun {
  int32_t start = 0;
  int32_t end = 0;
  int32_t rgb = 0;
  int32_t flags = 0;
  bool operator==(const StyleRun &other) const = default;
};
std::vector<StyleRun> styleRuns(uint64_t textView);
// "File>Save (cmd+s) #3", "File>-" for a separator, "File>standard 4" for a
// standard item, "File>Open Recent>" for a submenu followed by its items
// ("File>Open Recent>a.txt #200"); only menus added to the menu bar are listed, in bar order.
std::vector<std::string> menuBarItems();
// The menu bar as the user would read it, in bar order (an application-role menu
// first): "File>Save As... (cmd+shift+s)", "File>-" for a separator. Standard
// items show the title and shortcut the platform backends give them
// (runtime/ui/include/primec/ui/NativeUiStandardItems.h).
std::vector<std::string> menuBarOutline();

// Editable text fields and search fields: simulate user typing or pressing Enter, and inspect state.
void pushTextFieldChange(uint64_t field, std::string text);
void pushTextFieldSubmit(uint64_t field);
std::string textFieldText(uint64_t field);
std::string textFieldPlaceholder(uint64_t field);

// Multi-column tables: simulate row selection, double-click activation, and context menu actions, and inspect state.
void pushTableSelectRow(uint64_t table, std::string rowId);
void pushTableActivateRow(uint64_t table, std::string rowId);
void pushTableContextMenu(uint64_t table, std::string rowId, std::string itemId);
std::vector<std::string> tableColumns(uint64_t table);
int32_t tableRowCount(uint64_t table);
std::string tableSelectedRow(uint64_t table);

// Progress indicators: inspect state.
double progressValue(uint64_t progress);
bool progressIndeterminate(uint64_t progress);
bool progressAnimating(uint64_t progress);

// Rich lists, segmented bars, text areas, context menus, and control styling/visibility inspection.
void pushRichListDisclosure(uint64_t list, std::string itemId);
int32_t richListItemCount(uint64_t list);
std::string richListSelectedId(uint64_t list);
int32_t richListItemDepth(uint64_t list, const std::string &itemId);
bool richListItemHasChildren(uint64_t list, const std::string &itemId);
bool richListItemExpanded(uint64_t list, const std::string &itemId);
std::vector<std::string> contextMenuItems(uint64_t widget);
int32_t segmentedBarSegmentCount(uint64_t bar);
int32_t labelStyle(uint64_t label);
std::string labelColor(uint64_t label);
int32_t buttonStyle(uint64_t button);
std::string buttonSymbol(uint64_t button);
bool buttonActive(uint64_t button);
std::string buttonTint(uint64_t button);
uint64_t buttonMenu(uint64_t button);
std::string widgetTooltip(uint64_t widget);
bool widgetVisible(uint64_t widget);
bool widgetEnabled(uint64_t widget);
std::string textAreaText(uint64_t area);

// Date pickers: simulate user date selection and inspect state.
void pushDatePickerChange(uint64_t picker, std::string isoDate);
std::string datePickerDate(uint64_t picker);
bool datePickerGraphical(uint64_t picker);

// Slots and document tab bars: simulate tab clicks, close requests, and context menu actions, and inspect state.
void pushTabSelect(uint64_t bar, std::string tabId);
void pushTabCloseRequest(uint64_t bar, std::string tabId);
void pushTabContextMenu(uint64_t bar, std::string tabId, std::string actionId);
int32_t tabBarTabCount(uint64_t bar);
std::string tabBarSelectedId(uint64_t bar);
bool tabBarTabDirty(uint64_t bar, const std::string &tabId);
uint64_t slotContent(uint64_t slot);

// Focus and interactive terminals: simulate terminal output and child exit, and inspect state.
uint64_t focusedWidget();
void feedTerminalOutput(uint64_t terminal, const std::string &bytes);
void pushTerminalOutput(uint64_t terminal, std::string bytes);
void pushTerminalExit(uint64_t terminal, int32_t exitStatus);
void pushTerminalLinkClick(uint64_t terminal, std::string path, int32_t line = 0, int32_t col = 0);
bool pushTerminalLinkClickAt(uint64_t terminal, int visualRow, int cellCol);
void advanceTerminalIdleMs(uint64_t terminal, int32_t deltaMs);
std::string terminalInput(uint64_t terminal);
std::string terminalShell(uint64_t terminal);
std::string terminalArguments(uint64_t terminal);
std::string terminalWorkingFolder(uint64_t terminal);
std::string terminalEnvironment(uint64_t terminal);

// Periodic main-loop timer (ps_ui_timer_set): inspect state and trigger coalesced ticks.
int32_t timerIntervalMs();
int32_t timerCommandId();
bool fireTimerTick();
void pushTimerTick();

// LSP client & TextView diagnostics / cursor column (NativeUiHeadlessLsp.cpp).
void pushLspDiagnostics(uint64_t lsp, const std::string &filePath, const std::string &diagnosticsUs);
void pushLspDefinition(uint64_t lsp, int32_t requestId, const std::string &locationsUs);
void pushLspHover(uint64_t lsp, int32_t requestId, const std::string &hoverText);
int32_t textViewCursorColumn(uint64_t view);
int32_t textViewDiagnosticCount(uint64_t view);
std::string textViewDiagnosticsUs(uint64_t view);
int32_t lspDocumentVersion(uint64_t lsp, const std::string &filePath);

} // namespace primec::ui::headless
