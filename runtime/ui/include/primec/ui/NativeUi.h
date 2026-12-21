#pragma once

/* PrimeStruct native UI C ABI, version 0 (docs/architecture/NativeUiPlan.md section 4).
 *
 * Plain C types only. Handles are opaque non-zero uint64_t values; 0 means
 * "none" or failure. Text in and out is UTF-8. Every function must be called on
 * the thread that called ps_ui_init (the main thread on macOS); once the app
 * runs, a call from another thread faults ("ui call off the main thread:
 * <function>", exit code 3). Otherwise functions never abort: a bad
 * handle, a call before ps_ui_init, or a call after the window closed returns
 * 0 / false / "" and changes nothing.
 *
 * Text returned as `const char *` is owned by the library and valid until the
 * next call that returns text (ps_ui_text_view_get_text, ps_ui_open_panel,
 * ps_ui_open_folder_panel, ps_ui_save_panel, ps_ui_last_error, ps_ui_recent_path, ps_ui_pref_list_get). Copy it before then.
 *
 * Versioning: additions append functions; changing an existing signature bumps
 * ps_ui_abi_version(). An addition that a version-0 program could notice comes
 * behind a feature (ps_ui_supports): the pointer and key events of
 * PS_UI_FEATURE_INPUT_EVENTS reach a program only for the widgets it asked for
 * with ps_ui_widget_watch, so a program that never calls it sees version 0
 * exactly; PS_UI_EVENT_FIRST_FRAME of PS_UI_FEATURE_FIRST_FRAME arrives only
 * after ps_ui_watch_first_frame; PS_UI_EVENT_FOLDER_CHANGED of PS_UI_FEATURE_FOLDER_WATCH arrives only for a folder the
 * program asked to watch with ps_ui_folder_watch; PS_UI_EVENT_TREE_FILE of PS_UI_FEATURE_FOLDER_TREE arrives only
 * for a tree the program made with ps_ui_tree_create; PS_UI_EVENT_PROCESS_OUTPUT and PS_UI_EVENT_PROCESS_EXIT of
 * PS_UI_FEATURE_PROCESS arrive only for a process the program started with ps_ui_process_start;
 * PS_UI_EVENT_DISPLAY_CLICK and PS_UI_EVENT_DISPLAY_RESIZE of PS_UI_FEATURE_DISPLAY arrive only for a display the program made
 * with ps_ui_display_create.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS_UI_ABI_VERSION 0

/* ps_ui_platform() results. */
enum {
  PS_UI_PLATFORM_MACOS = 1,
  PS_UI_PLATFORM_WINDOWS = 2,
  PS_UI_PLATFORM_LINUX = 3,
  PS_UI_PLATFORM_IOS = 4,
  PS_UI_PLATFORM_HEADLESS = 5
};

/* ps_ui_wait_event() results. */
enum {
  PS_UI_EVENT_NONE = 0,
  /* A menu item or shortcut fired; ps_ui_event_command() is its command id. */
  PS_UI_EVENT_COMMAND = 1,
  /* The user asked to close ps_ui_event_window(); the program decides whether
   * to call ps_ui_window_close. */
  PS_UI_EVENT_WINDOW_CLOSE_REQUESTED = 2,
  /* The text of ps_ui_event_widget() (inside ps_ui_event_window()) changed. */
  PS_UI_EVENT_TEXT_CHANGED = 3,
  /* The platform asked the app to quit (Cmd+Q, last window gone, ...). */
  PS_UI_EVENT_QUIT_REQUESTED = 4,
  /* The user changed a control, ps_ui_event_widget() (inside ps_ui_event_window()): toggled a check box
   * or chose another item of a pop-up. Read the new state with the control's accessor. */
  PS_UI_EVENT_CONTROL_CHANGED = 5,
  /* The system asks the app to open a file (a double click in the Finder, Open With, a file dropped on the app's
   * icon): its path is ps_ui_event_text(). */
  PS_UI_EVENT_OPEN_FILE = 6,
  /* The pointer and key events of PS_UI_FEATURE_INPUT_EVENTS. Each arrives only for a widget the program watches
   * for it (ps_ui_widget_watch), as ps_ui_event_widget() (inside ps_ui_event_window()); the fields are read with
   * ps_ui_event_button() and the accessors after it. */
  /* The pointer moved onto the widget, or off it (PS_UI_WATCH_HOVER): a position, the modifiers, no button. */
  PS_UI_EVENT_POINTER_ENTER = 7,
  PS_UI_EVENT_POINTER_LEAVE = 8,
  /* A pointer button was pressed on the widget, or the press released (PS_UI_WATCH_MOUSE_DOWN, _MOUSE_UP): the
   * button, the position, the modifiers and the click count (2 for the second press of a double click). The release
   * goes to the widget the press went to. */
  PS_UI_EVENT_MOUSE_DOWN = 9,
  PS_UI_EVENT_MOUSE_UP = 10,
  /* A key was pressed or released while the widget had focus (PS_UI_WATCH_KEY_DOWN, _KEY_UP): the key, the
   * modifiers and, for a key down, whether it repeats. A text view keeps the keys it uses (typing, editing and
   * moving keys, its shortcuts): it reports only the others (Escape, Command combinations it has no use for), and
   * the release of a key only when it reported the press. */
  PS_UI_EVENT_KEY_DOWN = 11,
  PS_UI_EVENT_KEY_UP = 12,
  /* The first frame (PS_UI_FEATURE_FIRST_FRAME, after ps_ui_watch_first_frame): the first window the program showed,
   * ps_ui_event_window(), has been drawn and handed to the screen. It arrives once, so a program can show its window
   * first and do the work the first frame does not need (restoring a session) when it comes. */
  PS_UI_EVENT_FIRST_FRAME = 13,
  /* A file or folder under a folder the program watches (PS_UI_FEATURE_FOLDER_WATCH, ps_ui_folder_watch) was created,
   * changed or deleted: ps_ui_event_widget() is the watch, ps_ui_event_text() the path of the item, and
   * ps_ui_event_folder_change() what happened to it. */
  PS_UI_EVENT_FOLDER_CHANGED = 14,
  /* The user chose a file in a folder tree (PS_UI_FEATURE_FOLDER_TREE, ps_ui_tree_create): ps_ui_event_widget() is the
   * tree and ps_ui_event_text() the file's path. */
  PS_UI_EVENT_TREE_FILE = 15,
  /* A process the program started (PS_UI_FEATURE_PROCESS, ps_ui_process_start) wrote to its standard output or error:
   * ps_ui_event_widget() is the process, ps_ui_event_text() what it wrote (a piece of the stream, which may end in the
   * middle of a line or of a UTF-8 character) and ps_ui_event_process_stream() which stream it was. */
  PS_UI_EVENT_PROCESS_OUTPUT = 16,
  /* A process ended (after all its output events): ps_ui_event_widget() is the process, ps_ui_event_process_status()
   * how it ended and ps_ui_event_process_timed_out() whether the timeout of ps_ui_process_start ended it. The handle is
   * invalid after this event. A process the program stopped with ps_ui_process_stop sends no event. */
  PS_UI_EVENT_PROCESS_EXIT = 17,
  /* The user clicked a box of a display (PS_UI_FEATURE_DISPLAY, ps_ui_display_create): ps_ui_event_widget() is the
   * display and ps_ui_event_text() the id the box was added with. */
  PS_UI_EVENT_DISPLAY_CLICK = 18,
  /* The width of the area of a display changed (PS_UI_FEATURE_DISPLAY): ps_ui_event_widget() is the display; the new
   * width is ps_ui_display_area_width(). Resizes that come before the program reads that width, as while the user drags
   * a divider, make one event. */
  PS_UI_EVENT_DISPLAY_RESIZE = 19,
  /* The text of an editable text field or search field changed by user input: ps_ui_event_widget() is the field,
   * ps_ui_event_window() its window, and ps_ui_event_text() its current text. */
  PS_UI_EVENT_TEXT_FIELD_CHANGED = 20,
  /* The user pressed Enter/Return in an editable text field or search field: ps_ui_event_widget() is the field,
   * ps_ui_event_window() its window, and ps_ui_event_text() its current text. */
  PS_UI_EVENT_TEXT_FIELD_SUBMITTED = 21,
  /* The user changed the selected row of a multi-column table: ps_ui_event_widget() is the table,
   * ps_ui_event_window() its window, and ps_ui_event_text() the selected row id ("" when none). */
  PS_UI_EVENT_TABLE_SELECTION_CHANGED = 22,
  /* The user double-clicked (activated) a row of a multi-column table: ps_ui_event_widget() is the table,
   * ps_ui_event_window() its window, and ps_ui_event_text() the activated row id. */
  PS_UI_EVENT_TABLE_ROW_ACTIVATED = 23,
  /* The user chose a context menu item on a row of a multi-column table: ps_ui_event_widget() is the table,
   * ps_ui_event_window() its window, and ps_ui_event_text() is "<rowId>\x1F<itemId>". */
  PS_UI_EVENT_TABLE_CONTEXT_MENU = 24,
  /* A background operation posted progress via ps_ui_post_progress(): ps_ui_event_widget() is opId,
   * ps_ui_event_command() is stepIndex, ps_ui_event_text() is detail, and
   * ps_ui_event_progress_percent() / ps_ui_event_progress_done() / ps_ui_event_progress_ok() read
   * percent, done and ok. */
  PS_UI_EVENT_PROGRESS = 25,
  /* The selection of a text view moved without a change of its characters (an arrow key, a click in the text), after the
   * program asked for it with ps_ui_text_view_watch_selection (PS_UI_FEATURE_TEXT_MARKS): ps_ui_event_widget() is the
   * view and ps_ui_event_window() its window. Moves that come before the program reads the first make one event. A
   * selection the program sets itself (ps_ui_text_view_goto_line, a replaced range) raises none, and neither does an
   * edit: that is PS_UI_EVENT_TEXT_CHANGED. */
  PS_UI_EVENT_SELECTION_CHANGED = 26,
  /* The user clicked the line-number gutter of a text view (PS_UI_FEATURE_TEXT_MARKS): ps_ui_event_widget() is the view,
   * ps_ui_event_window() its window and ps_ui_event_command() the line (from 1) that was clicked. The gutter exists
   * while the line numbers are shown (ps_ui_text_view_set_line_numbers). */
  PS_UI_EVENT_GUTTER_CLICKED = 27,
  /* The user clicked a tab body in a document tab bar (ps_ui_tab_bar_create): ps_ui_event_widget() is the tab bar,
   * ps_ui_event_window() its window, and ps_ui_event_text() the clicked tabId. */
  PS_UI_EVENT_TAB_SELECTED = 28,
  /* The user clicked a tab's close button or middle-clicked a tab in a document tab bar: ps_ui_event_widget() is the
   * tab bar, ps_ui_event_window() its window, and ps_ui_event_text() the tabId. Does not remove the tab automatically. */
  PS_UI_EVENT_TAB_CLOSE_REQUESTED = 29,
  /* The user chose a right-click context menu action on a tab in a document tab bar: ps_ui_event_widget() is the tab
   * bar, ps_ui_event_window() its window, and ps_ui_event_text() is "<tabId>\x1F<actionId>". */
  PS_UI_EVENT_TAB_CONTEXT_MENU = 30,
  /* The shell or process inside an interactive terminal exited: ps_ui_event_widget() is the terminal,
   * ps_ui_event_window() its window, and ps_ui_event_command() its exit code (0 or more) or minus the signal number. */
  PS_UI_EVENT_TERMINAL_EXIT = 31,
  /* The user held Command and clicked a file[:line[:col]] token in an interactive terminal: ps_ui_event_widget() is
   * the terminal, ps_ui_event_window() its window, and ps_ui_event_text() is "<path>\x1F<line>\x1F<col>" ("0" when
   * unspecified). */
  PS_UI_EVENT_TERMINAL_LINK_CLICKED = 32,
  /* The user clicked the disclosure chevron (▸ / ▾) or pressed Left/Right on a hierarchical RichList row:
   * ps_ui_event_widget() is the list, ps_ui_event_window() its window, and ps_ui_event_text() the itemId. */
  PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED = 33
};

/* ps_ui_supports() features. */
enum {
  /* ps_ui_widget_watch and the PS_UI_EVENT_POINTER_ENTER ... PS_UI_EVENT_KEY_UP events. */
  PS_UI_FEATURE_INPUT_EVENTS = 1,
  /* ps_ui_watch_first_frame and the PS_UI_EVENT_FIRST_FRAME event. */
  PS_UI_FEATURE_FIRST_FRAME = 2,
  /* ps_ui_open_folder_panel's folder choice, ps_ui_folder_watch, ps_ui_folder_unwatch and the
   * PS_UI_EVENT_FOLDER_CHANGED event. */
  PS_UI_FEATURE_FOLDER_WATCH = 3,
  /* ps_ui_tree_create and the other ps_ui_tree_* calls, ps_ui_window_set_sidebar and the PS_UI_EVENT_TREE_FILE event. */
  PS_UI_FEATURE_FOLDER_TREE = 4,
  /* ps_ui_process_start and the other ps_ui_process_* calls, and the PS_UI_EVENT_PROCESS_OUTPUT and
   * PS_UI_EVENT_PROCESS_EXIT events. */
  PS_UI_FEATURE_PROCESS = 5,
  /* ps_ui_display_create and the other ps_ui_display_* calls, and the PS_UI_EVENT_DISPLAY_CLICK and
   * PS_UI_EVENT_DISPLAY_RESIZE events. */
  PS_UI_FEATURE_DISPLAY = 6,
  /* ps_ui_text_view_set_gutter_marks, ps_ui_text_view_watch_selection and the PS_UI_EVENT_SELECTION_CHANGED and
   * PS_UI_EVENT_GUTTER_CLICKED events. */
  PS_UI_FEATURE_TEXT_MARKS = 7
};

/* ps_ui_event_process_stream() results. */
enum { PS_UI_PROCESS_NONE = 0, PS_UI_PROCESS_STDOUT = 1, PS_UI_PROCESS_STDERR = 2 };

/* ps_ui_event_folder_change() results. */
enum {
  PS_UI_FOLDER_NONE = 0,
  /* The item appeared: it is new, or was moved in, or replaced a file by a rename (as far as the watch has seen it). */
  PS_UI_FOLDER_CREATED = 1,
  /* The item's contents changed. */
  PS_UI_FOLDER_CHANGED = 2,
  /* The item is gone (deleted, or moved away). */
  PS_UI_FOLDER_DELETED = 3
};

/* The events ps_ui_widget_watch asks for, as bits (the bits of a /std/web control's events). */
enum {
  PS_UI_WATCH_HOVER = 1,
  PS_UI_WATCH_MOUSE_DOWN = 2,
  PS_UI_WATCH_MOUSE_UP = 4,
  PS_UI_WATCH_KEY_DOWN = 8,
  PS_UI_WATCH_KEY_UP = 16
};

/* ps_ui_event_button() results. */
enum {
  PS_UI_BUTTON_NONE = -1,
  PS_UI_BUTTON_PRIMARY = 0,
  PS_UI_BUTTON_SECONDARY = 1,
  PS_UI_BUTTON_MIDDLE = 2
};

/* ps_ui_event_modifiers() bits. */
enum { PS_UI_MOD_SHIFT = 1, PS_UI_MOD_CONTROL = 2, PS_UI_MOD_ALT = 4, PS_UI_MOD_META = 8 };

/* ps_ui_event_key() results: a character key is its Unicode code point (0 or more, as typed with Shift but without
 * the other modifiers); a named key is below 0, as /std/ui/events Key. Keys outside this list (function keys) are
 * not reported. */
enum {
  PS_UI_KEY_ENTER = -1,
  PS_UI_KEY_TAB = -2,
  PS_UI_KEY_ESCAPE = -3,
  PS_UI_KEY_BACKSPACE = -4,
  PS_UI_KEY_DELETE = -5,
  PS_UI_KEY_LEFT = -6,
  PS_UI_KEY_RIGHT = -7,
  PS_UI_KEY_UP = -8,
  PS_UI_KEY_DOWN = -9,
  PS_UI_KEY_HOME = -10,
  PS_UI_KEY_END = -11,
  PS_UI_KEY_PAGE_UP = -12,
  PS_UI_KEY_PAGE_DOWN = -13
};

/* Standard menu items for ps_ui_menu_add_standard. They map to the platform's
 * own actions, so they work in the focused native widget without program code. */
enum {
  PS_UI_STANDARD_UNDO = 1,
  PS_UI_STANDARD_REDO = 2,
  PS_UI_STANDARD_CUT = 3,
  PS_UI_STANDARD_COPY = 4,
  PS_UI_STANDARD_PASTE = 5,
  PS_UI_STANDARD_SELECT_ALL = 6,
  PS_UI_STANDARD_FIND = 7,
  PS_UI_STANDARD_QUIT = 8,
  PS_UI_STANDARD_ABOUT = 9,
  PS_UI_STANDARD_HIDE = 10,
  PS_UI_STANDARD_HIDE_OTHERS = 11,
  PS_UI_STANDARD_MINIMIZE = 12,
  PS_UI_STANDARD_ZOOM = 13,
  PS_UI_STANDARD_BRING_ALL_TO_FRONT = 14,
  PS_UI_STANDARD_FULL_SCREEN = 15,
  PS_UI_STANDARD_HELP = 16,
  PS_UI_STANDARD_SHOW_TAB_BAR = 17,
  PS_UI_STANDARD_MERGE_ALL_WINDOWS = 18,
  PS_UI_STANDARD_MOVE_TAB_TO_NEW_WINDOW = 19,
  PS_UI_STANDARD_NEXT_TAB = 20,
  PS_UI_STANDARD_PREVIOUS_TAB = 21
};

/* Roles of a menu in the menu bar for ps_ui_menu_bar_add_role. */
enum {
  /* Takes the place of the platform's default application menu (first). */
  PS_UI_MENU_ROLE_APP = 1,
  /* The platform lists the open windows in it. */
  PS_UI_MENU_ROLE_WINDOW = 2,
  /* The platform adds its help search to it. */
  PS_UI_MENU_ROLE_HELP = 3
};

/* Styles of a window for ps_ui_window_set_style. */
enum {
  /* A document window: it can join a tab group and be resized (the default). */
  PS_UI_WINDOW_DOCUMENT = 0,
  /* A settings window: never a tab, sized to fit its content, no minimize or zoom. */
  PS_UI_WINDOW_SETTINGS = 1
};

/* App ------------------------------------------------------------------ */

/* The ABI version this build implements (PS_UI_ABI_VERSION). */
int32_t ps_ui_abi_version(void);
/* Starts the app on the calling thread. False if already started or the
 * backend cannot start. */
bool ps_ui_init(const char *appName);
/* Ends the app: later waits return PS_UI_EVENT_QUIT_REQUESTED. */
void ps_ui_quit(void);
int32_t ps_ui_platform(void);
/* Whether this backend has a PS_UI_FEATURE_*. */
bool ps_ui_supports(int32_t feature);
/* Sets or cancels the periodic main-thread timer: `intervalMs <= 0` cancels any active timer (returning true);
 * `intervalMs > 0` clamps to >= 50 ms and repeatedly enqueues PS_UI_EVENT_COMMAND with `commandId`, coalescing ticks
 * whenever an unconsumed PS_UI_EVENT_COMMAND with `commandId` is already waiting. Cancelled cleanly on ps_ui_quit(). */
bool ps_ui_timer_set(int32_t intervalMs, int32_t commandId);

/* Events ---------------------------------------------------------------- */

/* Blocks until something the program should handle happens and returns its
 * kind. The ps_ui_event_* accessors read that event until the next wait; fields
 * that do not apply to the kind read as 0. Typing, selection, scrolling, copy,
 * paste and undo are handled by the native widget and never reach the program. */
int32_t ps_ui_wait_event(void);
uint64_t ps_ui_event_window(void);
uint64_t ps_ui_event_widget(void);
int32_t ps_ui_event_command(void);
/* The text of the event: the path of a PS_UI_EVENT_OPEN_FILE; "" for the other kinds. See the lifetime note
 * above. */
const char *ps_ui_event_text(void);
/* The fields of PS_UI_EVENT_PROGRESS; 0 / false for the other kinds. */
int32_t ps_ui_event_progress_percent(void);
bool ps_ui_event_progress_done(void);
bool ps_ui_event_progress_ok(void);

/* Thread-safe background progress posting & cancellation (safe from any thread) ----------------- */

/* Posts a PS_UI_EVENT_PROGRESS event from any thread (including worker threads) to the main event loop. */
bool ps_ui_post_progress(uint64_t opId, int32_t stepIndex, int32_t percent, const char *detail, bool done, bool ok);
bool ps_ui_progress_reset_cancel(uint64_t opId);
bool ps_ui_progress_request_cancel(uint64_t opId);
bool ps_ui_progress_is_cancelled(uint64_t opId);

/* Pointer and key events (PS_UI_FEATURE_INPUT_EVENTS) --------------------- */

/* Asks for the PS_UI_WATCH_* events of `widget`, a control or a text view; the mask replaces the earlier one and 0
 * stops them. A backend installs what it needs for them (tracking areas, key handling) only here, so a program that
 * watches nothing pays nothing for this. False for a bad handle, a widget of another kind, bits outside the
 * PS_UI_WATCH_* ones, or a backend without the feature. */
bool ps_ui_widget_watch(uint64_t widget, int32_t mask);
/* The fields of the pointer and key events; for the other kinds the button reads PS_UI_BUTTON_NONE and the rest 0.
 * The position is in the widget's own points from its top left corner (a text view's: the visible part). */
int32_t ps_ui_event_button(void);
int32_t ps_ui_event_x(void);
int32_t ps_ui_event_y(void);
int32_t ps_ui_event_modifiers(void);
int32_t ps_ui_event_click_count(void);
int32_t ps_ui_event_key(void);
bool ps_ui_event_repeat(void);

/* The first frame (PS_UI_FEATURE_FIRST_FRAME) ------------------------------ */

/* Asks for PS_UI_EVENT_FIRST_FRAME: it arrives once, after the first window the program showed has been drawn (at
 * the next wait when that has happened already); events that came before the drawing, such as a file the system
 * asks the app to open at launch, are delivered first. Without a shown window it does not arrive. True when the event will come; false when it came already or the backend lacks
 * the feature (a program then does that work at once). */
bool ps_ui_watch_first_frame(void);

/* Folders (PS_UI_FEATURE_FOLDER_WATCH) ------------------------------------- */

/* Starts watching `path`, a folder, and everything under it: a file or folder created, changed or deleted there
 * (by anyone, such as an AI editing files on disk) arrives as PS_UI_EVENT_FOLDER_CHANGED with the item's path, which
 * starts with `path` as it was given. Events come in the order they happened for one item; a burst may be reported as
 * fewer events than changes. Nothing is watched until this is called, so a program that never calls it pays nothing.
 * Returns the watch (non-zero), or 0 for a path that is not a folder, an empty path, or a backend without the
 * feature. */
uint64_t ps_ui_folder_watch(const char *path);
/* Stops a watch; events of it that were queued are dropped. False for a bad handle. */
bool ps_ui_folder_unwatch(uint64_t watch);
/* What happened to the item of the current PS_UI_EVENT_FOLDER_CHANGED (a PS_UI_FOLDER_* value); 0 for the other
 * kinds. */
int32_t ps_ui_event_folder_change(void);

/* Processes (PS_UI_FEATURE_PROCESS) ------------------------------------------ */

/* Starts a program as a child process without waiting for it: its standard output and error arrive as
 * PS_UI_EVENT_PROCESS_OUTPUT events and its end as PS_UI_EVENT_PROCESS_EXIT, so the event loop never blocks on the
 * child, and a child that dies, hangs or prints without end cannot take the program with it. Input can be written to it
 * later (ps_ui_process_write), so the call serves a program that runs once and a long-lived one that is talked to (a
 * debug adapter).
 *
 * `program` is a path (it holds a "/"), or a bare name that is looked up beside the running program (a bundle's
 * Contents/MacOS) and, in a development tree, in the build directory; PATH is not searched. `arguments` is the
 * argument list, one argument per line ("" for none; an argument cannot hold a line break). `workingFolder` is the
 * child's working folder ("" keeps the program's). `timeoutMs` ends a child that is still running after that many
 * milliseconds (it is terminated, and the exit event says so); 0 means no limit. The child's standard input is a pipe
 * the program writes to; its environment is the program's, plus PRIMESTRUCT_STDLIB when the bundle holds the stdlib.
 *
 * Output is delivered in order within a stream, and an exit event comes after the last output event of both streams.
 * At most a few megabytes of output wait for the program at a time: a child that prints faster than the program
 * reads is made to wait. Nothing of this exists until the first call, so a program that never starts a process pays
 * nothing. Returns the process (non-zero), or 0 for an empty program, a program that is not found or cannot be
 * started, or a backend without the feature. */
uint64_t ps_ui_process_start(const char *program,
                             const char *arguments,
                             const char *workingFolder,
                             int32_t timeoutMs);
/* Starts a child process with structured arguments and environment overrides.
 * `program` is a path (contains '/') or a bare name (looked up beside the app/build directory, falling back to $PATH
 * via posix_spawnp). `arguments` is a list of arguments separated by ASCII Unit Separator (0x1F; "" for none), so
 * arguments may contain newlines and spaces without ambiguity. `environment` is a list of "KEY=VALUE" overrides
 * separated by ASCII Unit Separator (0x1F; "" for none), merged over the caller's environment. `workingFolder` is the
 * child's working folder ("" keeps the caller's). `timeoutMs` ends the process group after that many milliseconds
 * (0 means no limit). Returns the process handle (non-zero), or 0 on failure. */
uint64_t ps_ui_process_start_ex(const char *program,
                                const char *arguments,
                                const char *environment,
                                const char *workingFolder,
                                int32_t timeoutMs);
/* The OS process id (PID) of a running process, or 0 for a bad or ended handle. */
int32_t ps_ui_process_pid(uint64_t process);
/* Queues `text` for the child's standard input and returns at once (the child may read it later). False for a bad or
 * ended process, a closed input, or more than a few megabytes waiting. */
bool ps_ui_process_write(uint64_t process, const char *text);
/* Closes the child's standard input after what was written; many programs end when it closes. False for a bad process
 * or an input that is closed. */
bool ps_ui_process_close_input(uint64_t process);
/* Ends the process (a termination request, and a kill when it does not end soon) and invalidates the handle: events of
 * it that were queued are dropped and it sends no exit event. False for a bad handle. */
bool ps_ui_process_stop(uint64_t process);
/* Which stream wrote the current PS_UI_EVENT_PROCESS_OUTPUT (a PS_UI_PROCESS_* value); 0 for the other kinds. */
int32_t ps_ui_event_process_stream(void);
/* How the process of the current PS_UI_EVENT_PROCESS_EXIT ended: its exit code (0 or more), or minus the number of the
 * signal that ended it; 0 for the other kinds. */
int32_t ps_ui_event_process_status(void);
/* True when the current PS_UI_EVENT_PROCESS_EXIT is the end of a process that ran out of time. */
bool ps_ui_event_process_timed_out(void);

/* Folder trees (PS_UI_FEATURE_FOLDER_TREE) --------------------------------- */

/* A tree shows a folder and what it holds as rows with a disclosure triangle for each folder, the platform's own icon
 * for each item (the icon of the file or folder as the Finder shows it, loaded only for the rows on screen), folders
 * first and then by name. The backend lists a folder when the user opens it, never before, so a big folder costs
 * nothing until it is opened; the program only says which folder is the root and when something in it changed. A
 * tree is shown in the sidebar of any number of windows (ps_ui_window_set_sidebar), which share what is open. A backend
 * without the feature fails every call of this section like a bad handle. */
uint64_t ps_ui_tree_create(void);
/* Shows the folder `path` as the root of the tree, open, replacing the root it had. "" removes the root. False for a
 * bad tree, or a path that is not a folder that can be read (the tree is then as it was). */
bool ps_ui_tree_set_root(uint64_t tree, const char *path);
/* Something at `path` (an item of the tree) was created, changed or deleted, such as a path of a
 * PS_UI_EVENT_FOLDER_CHANGED event of a watch of the root: the folder that holds it is listed again if it was ever
 * opened, and the rows follow. True when a folder was listed again, false for a bad tree, a path outside it, or a
 * folder nobody opened. */
bool ps_ui_tree_item_changed(uint64_t tree, const char *path);
/* Opens or closes the folder at `path`. False for a bad tree, or a path that is not a folder of it. */
bool ps_ui_tree_set_expanded(uint64_t tree, const char *path, bool expanded);
/* Shows `tree` in a sidebar at the left of the window, beside what the window holds (its text view, its preview and
 * its output pane keep their place), or takes the sidebar away with 0. The same tree may be in any number of windows.
 * Choosing a file in it produces PS_UI_EVENT_TREE_FILE; choosing a folder opens or closes it. False for a bad window
 * or tree. */
bool ps_ui_window_set_sidebar(uint64_t window, uint64_t tree);
/* Shows an empty development area between the sidebar and the body of the window, or takes it away with false. It needs
 * the window to have a sidebar (ps_ui_window_set_sidebar); taking the sidebar away takes the area away too. The area is
 * a placeholder for the development views of the editor. False for a bad window or a window with no sidebar. */
bool ps_ui_window_set_development_area(uint64_t window, bool shown);
/* Displays (PS_UI_FEATURE_DISPLAY) ------------------------------------------ */

/* A display draws a description made of boxes, labels and badges with the platform's own components, in a scroll area
 * that fills the development area of a window (ps_ui_window_set_development_area); the program lays the description out
 * and the display only draws it, so a view costs nothing until the first ps_ui_display_create. Positions and sizes are
 * in layout units (points), absolute from the top left of the display's content. A node is added to the display
 * itself (`parent` 0) or inside a box, in drawing order. A `color` is a token (`background`, `header`, `namespace`,
 * `struct`, `enum`, `sum`, `function`, `method`, `title`, `text`, `muted`, `link`, `public`, `private`, `network`,
 * `files`, `state`, `error`) that the backend maps to its theme, never a color value; an unknown token draws as
 * `text`. A backend without the feature fails every call of this section like a bad handle. */
/* The display in the development area of `window`: made on the first call, the same handle after it, and gone when the
 * area is taken away or the window closes. 0 for a bad window or a window with no development area. */
uint64_t ps_ui_display_create(uint64_t window);
/* The width of the area the display fills (what the scroll area shows without scrolling sideways), in layout units; 0
 * for a bad display. Reading it makes the next change of the width produce a PS_UI_EVENT_DISPLAY_RESIZE again. */
int32_t ps_ui_display_area_width(uint64_t display);
/* Removes every node. False for a bad display. */
bool ps_ui_display_clear(uint64_t display);
/* The size of the content the scroll area scrolls, in layout units. False for a bad display or a negative size. */
bool ps_ui_display_set_size(uint64_t display, int32_t width, int32_t height);
/* Adds a rectangle that may hold other nodes. A box with a non-empty `id` can be clicked: a click on it, or on a node it
 * holds that is not a clickable box itself, produces PS_UI_EVENT_DISPLAY_CLICK with that id. Returns the node (non-zero),
 * or 0 for a bad display or parent. */
uint64_t ps_ui_display_add_box(uint64_t display,
                               uint64_t parent,
                               int32_t x,
                               int32_t y,
                               int32_t width,
                               int32_t height,
                               const char *color,
                               const char *id);
/* Adds one line of text, clipped to its rectangle; `color` is the color of the text. Returns the node, or 0. */
uint64_t ps_ui_display_add_label(uint64_t display,
                                 uint64_t parent,
                                 int32_t x,
                                 int32_t y,
                                 int32_t width,
                                 int32_t height,
                                 const char *color,
                                 const char *text);
/* Sets the hover text of the node (a box, label or badge) the display holds; "" removes it. False for a bad display or
 * node. */
bool ps_ui_display_set_tooltip(uint64_t display, uint64_t node, const char *text);
/* Adds a short text on a plate of `color`. Returns the node, or 0. */
uint64_t ps_ui_display_add_badge(uint64_t display,
                                 uint64_t parent,
                                 int32_t x,
                                 int32_t y,
                                 int32_t width,
                                 int32_t height,
                                 const char *color,
                                 const char *text);
/* Names a step the program has taken (the editor notes each description it builds for the box view). The headless
 * backend writes it to the call log so a test can count the steps; AppKit ignores it. Always true. */
bool ps_ui_note_step(const char *step);
/* True when `path` is a folder (a link to one too); available whether or not a backend has trees. */
bool ps_ui_path_is_folder(const char *path);
/* True when `path` is a file that is not a folder (a link to one too); available whether or not a backend has trees. */
bool ps_ui_path_is_file(const char *path);
/* The source file a project folder is compiled from, relative to the folder: main.prime, else the first `.prime` file
 * make.prime names (its text is read, never run), else the first `.prime` file at the top in sorted order; "" for none.
 * Valid until the next call; available whether or not a backend has trees. */
const char *ps_ui_project_entry(const char *folder);
/* Today's date on the computer's clock as "YYYY-MM-DD" (local time). Valid until the next call. The headless backend
 * answers "2000-01-01", so a scenario that stores a date is the same on every day. */
const char *ps_ui_today(void);
/* The bytes of the file `path` as text, "" for a file that is missing or unreadable (test it with ps_ui_path_is_file).
 * Valid until the next call. Available whether or not a backend has trees. */
const char *ps_ui_read_text(const char *path);
/* Writes `text` to the file `path`, making its folder when that is missing. False when it cannot. */
bool ps_ui_write_text(const char *path, const char *text);

/* Window ---------------------------------------------------------------- */

uint64_t ps_ui_window_create(const char *title, int32_t width, int32_t height);
bool ps_ui_window_set_title(uint64_t window, const char *title);
/* Makes `widget` the window's content view: a text view, or a control that nothing holds yet (usually a
 * form or tabs, see Controls and forms). */
bool ps_ui_window_set_content(uint64_t window, uint64_t widget);
/* Shows the platform's unsaved-changes marker. */
bool ps_ui_window_set_edited(uint64_t window, bool edited);
bool ps_ui_window_show(uint64_t window);
/* Remembers the window's position and size between runs under `name` and restores a saved frame
 * now (NSWindow frame autosave on macOS). Use one name per window that should come back where the
 * user left it; false for a bad window, an empty name or a name another window already uses. */
bool ps_ui_window_set_autosave_name(uint64_t window, const char *name);
/* Sets a PS_UI_WINDOW_* style. False for a bad window or style, or for a settings style on a window that is
 * already in a tab group. */
bool ps_ui_window_set_style(uint64_t window, int32_t style);
/* Closes the window and invalidates its handle. */
bool ps_ui_window_close(uint64_t window);
/* Presents `sheetWindow` as a modal sheet attached to `parentWindow`. False for bad handles,
 * identical handles, or if `parentWindow` already has a sheet or `sheetWindow` is already shown as one. */
bool ps_ui_window_begin_sheet(uint64_t parentWindow, uint64_t sheetWindow);
/* Dismisses `sheetWindow` from `parentWindow`. False for bad handles or if `sheetWindow` is not
 * currently attached to `parentWindow`. */
bool ps_ui_window_end_sheet(uint64_t parentWindow, uint64_t sheetWindow);

/* Tabs and documents ------------------------------------------------------ */

/* Joins `tab` to the native tab group of `host` (the tabs of one window on
 * macOS) and makes it the active tab. False when either window is bad, they are
 * the same, or `tab` is already in a group. */
bool ps_ui_window_add_tab(uint64_t host, uint64_t tab);
/* Joins `tab` to the tab group of `host`, right after `host`, behind the
 * selected tab: it is neither shown nor selected (the active window stays), so
 * a backend need not lay it out, nor build its toolbar or preview page, until
 * it is selected (by the user, or ps_ui_window_select). For opening many
 * documents at once, such as a restored session. False as for
 * ps_ui_window_add_tab. */
bool ps_ui_window_add_background_tab(uint64_t host, uint64_t tab);
/* The window the user is working in (the key window, or the selected tab of its
 * group); 0 when no window is open. Menu commands act on it. */
uint64_t ps_ui_active_window(void);
/* The tabs of the group `window` belongs to, in the order the tab bar shows them
 * (dragging reorders them): their number (1 for a window in no group, 0 for a bad
 * handle) and the index-th of them (0 when out of range). */
int32_t ps_ui_window_tab_count(uint64_t window);
uint64_t ps_ui_window_tab_at(uint64_t window, int32_t index);
/* Selects the window's tab and makes it the active window. */
bool ps_ui_window_select(uint64_t window);
/* The text view set with ps_ui_window_set_content; 0 for none or a bad handle. */
uint64_t ps_ui_window_content(uint64_t window);
/* Open windows (tabs count separately), and the index-th of them in creation
 * order; 0 for an index out of range. Closing a window removes it. */
int32_t ps_ui_window_count(void);
uint64_t ps_ui_window_at(int32_t index);
/* The file a window's document is saved to; "" when it has none. The backend
 * only stores it, so programs keep per-document state without string handling. */
bool ps_ui_window_set_path(uint64_t window, const char *path);
const char *ps_ui_window_path(uint64_t window);
bool ps_ui_window_has_path(uint64_t window);

/* Controls and forms ------------------------------------------------------ */

/* The pieces of a settings window. Every function returns a handle (0 for a failed create) or a flag like the
 * rest of the ABI. A control is held by one form or tabs, or is the content of a window; putting one where
 * another already holds it fails. When the user changes a check box or a pop-up the program gets
 * PS_UI_EVENT_CONTROL_CHANGED; changes the program makes itself produce no event. A backend without controls
 * fails every call in this section like a bad handle. */

uint64_t ps_ui_label_create(const char *text);
bool ps_ui_label_set_text(uint64_t label, const char *text);

uint64_t ps_ui_checkbox_create(const char *title, bool checked);
bool ps_ui_checkbox_set_checked(uint64_t checkbox, bool checked);
bool ps_ui_checkbox_checked(uint64_t checkbox);

/* A pop-up button: add its items in order, the first one is chosen at first. */
uint64_t ps_ui_popup_create(void);
bool ps_ui_popup_add_item(uint64_t popup, const char *title);
bool ps_ui_popup_select(uint64_t popup, int32_t index);
/* The chosen item's index, -1 for a pop-up without items or a bad handle. */
int32_t ps_ui_popup_selected(uint64_t popup);

/* A form lays its rows out in a column: a bold heading, a row with a label to the left of a control (the
 * labels line up, the controls line up), or a control alone in the controls' column (a check box). */
uint64_t ps_ui_form_create(void);
bool ps_ui_form_add_heading(uint64_t form, const char *title);
bool ps_ui_form_add_row(uint64_t form, const char *label, uint64_t control);
bool ps_ui_form_add_control(uint64_t form, uint64_t control);

/* Tabs show one page at a time under a row of tab titles; the first page added is shown. */
uint64_t ps_ui_tabs_create(void);
bool ps_ui_tabs_add(uint64_t tabs, const char *title, uint64_t content);
bool ps_ui_tabs_select(uint64_t tabs, int32_t index);

/* Markdown preview -------------------------------------------------------- */

/* Turns the window's preview pane on or off. With it on the window shows its text view and, beside it,
 * the markdown of that text rendered as a page (primec::ui::markdownPreviewPage); turning it off puts
 * the text view back alone. The backend builds the preview only when it is turned on. False for a bad
 * handle, or for turning it on in a window with no text view as its content; turning it on while it is
 * on succeeds and changes nothing. */
bool ps_ui_window_set_preview(uint64_t window, bool on);
bool ps_ui_window_has_preview(uint64_t window);
/* Renders the preview again from the text view's current text. False when the window has no preview.
 * A backend may coalesce refreshes that follow each other closely. */
bool ps_ui_window_refresh_preview(uint64_t window);
/* Makes the check mark of the items of `menu` with `commandId` show whether the active window has a
 * preview, instead of the state ps_ui_menu_set_checked gave them. False for a bad menu or an unknown
 * command id. */
bool ps_ui_menu_follow_preview(uint64_t menu, int32_t commandId);
/* How the source and the page of a preview scroll together: PS_UI_SCROLL_OFF (independently),
 * PS_UI_SCROLL_LINEAR (the same fraction of what each can scroll), PS_UI_SCROLL_BLOCKS (the same source line,
 * by the page's blocks; the default) or PS_UI_SCROLL_CURSOR (the page follows the text cursor). False for any
 * other value. */
enum {
  PS_UI_SCROLL_OFF = 0,
  PS_UI_SCROLL_LINEAR = 1,
  PS_UI_SCROLL_BLOCKS = 2,
  PS_UI_SCROLL_CURSOR = 3,
};
bool ps_ui_preview_set_scroll_mode(int32_t mode);

/* How much of the window the preview takes: PS_UI_PREVIEW_TEXT (the text view alone), PS_UI_PREVIEW_SPLIT (the text view and
 * the page, what ps_ui_window_set_preview(window, true) gives) or PS_UI_PREVIEW_ONLY (the page alone; the text view stays
 * alive and keeps its text and selection). False for a bad handle, another value, or a mode other than TEXT in a window
 * with no text view as its content. ps_ui_window_has_preview is true in SPLIT and ONLY; turning the preview off with
 * ps_ui_window_set_preview(window, false) is TEXT. */
enum {
  PS_UI_PREVIEW_TEXT = 0,
  PS_UI_PREVIEW_SPLIT = 1,
  PS_UI_PREVIEW_ONLY = 2,
};
bool ps_ui_window_set_preview_mode(uint64_t window, int32_t mode);
/* The window's mode (PS_UI_PREVIEW_*); 0 for a bad handle. */
int32_t ps_ui_window_preview_mode(uint64_t window);

/* Toolbar ------------------------------------------------------------------ */

/* A toolbar is a row of items above a window's content. Every item is a command: choosing it produces
 * PS_UI_EVENT_COMMAND with its command id, like a menu item, so a program handles one command from the toolbar, the
 * menu and a shortcut alike. A toolbar belongs to the window it is set on; it is built once and may be set on, and
 * hidden from, any number of windows. `symbol` names a platform icon (SF Symbols on macOS, such as "bold" or
 * "list.bullet"); the title is the tooltip and the fallback when the platform has no such icon. */
uint64_t ps_ui_toolbar_create(void);
bool ps_ui_toolbar_add_button(uint64_t toolbar, const char *title, const char *symbol, int32_t commandId);
/* A segmented control: `titles` is a list separated by '|', and the segments produce the commands `firstCommandId`,
 * `firstCommandId + 1`, ... One segment is selected at a time (see ps_ui_window_toolbar_select). */
bool ps_ui_toolbar_add_segments(uint64_t toolbar, const char *titles, int32_t firstCommandId);
/* A button that opens `menu` (a menu made with ps_ui_menu_create that is not in the menu bar); its items produce their
 * command ids. */
bool ps_ui_toolbar_add_menu(uint64_t toolbar, const char *title, const char *symbol, uint64_t menu);
bool ps_ui_toolbar_add_separator(uint64_t toolbar);
/* Shows `toolbar` on the window, or hides the window's toolbar with 0. False for a bad window or toolbar. */
bool ps_ui_window_set_toolbar(uint64_t window, uint64_t toolbar);
/* Selects the segment with `commandId` in the window's toolbar (it shows selected; no event). False when the window has
 * no toolbar or no segment has that command. */
bool ps_ui_window_toolbar_select(uint64_t window, int32_t commandId);

/* Running scripts ------------------------------------------------------------ */

/* Compiles and runs PrimeScript `text` (named `name` in diagnostics and as the base of its imports) on the embedded
 * interpreter, on a worker thread, and shows what it prints in the window's output pane: the pane is cleared and shown
 * when the run starts, the output (stdout and stderr in program order) is appended as it arrives, and the run ends with
 * a line saying how ("[exit code N]", the compile or runtime diagnostic, or "[stopped]"). The script takes no
 * arguments and has no host functions. When the run ends PS_UI_EVENT_COMMAND arrives with `endCommand` and the
 * window's handle, so a program can re-enable its Run button. False for a bad window, a run already going on the
 * window, or when the interpreter cannot be loaded (the pane then says why). The interpreter library is loaded on the
 * first run, never at launch. */
bool ps_ui_script_run(uint64_t window, const char *name, const char *text, int32_t endCommand);
/* Asks the window's run to stop; it ends soon after with "[stopped]". False when none is running. */
bool ps_ui_script_stop(uint64_t window);
/* True from ps_ui_script_run until the end command has been delivered. */
bool ps_ui_script_running(uint64_t window);
/* Shows or hides the output pane under the window's content (the text kept); a run shows it. False for a bad window. */
bool ps_ui_window_set_output_visible(uint64_t window, bool visible);
bool ps_ui_window_output_visible(uint64_t window);

/* Text view -------------------------------------------------------------- */

uint64_t ps_ui_text_view_create(void);
/* Detaches `view` from its superview/slot/window if mounted and frees its backend state and handle.
 * False for a bad or non-text-view handle. */
bool ps_ui_text_view_destroy(uint64_t view);
/* The view's text; "" for a bad handle. See the lifetime note above. */
const char *ps_ui_text_view_get_text(uint64_t view);
/* Replaces the text. Programmatic changes do not mark the view modified and do
 * not produce PS_UI_EVENT_TEXT_CHANGED. */
bool ps_ui_text_view_set_text(uint64_t view, const char *text);
bool ps_ui_text_view_set_monospace(uint64_t view, bool monospace);
/* The size of the view's text in points (6 to 96); false outside that. */
bool ps_ui_text_view_set_font_size(uint64_t view, int32_t points);
/* Markdown editing (primec/ui/MarkdownEdit.h): applies `operation` (PS_UI_MARKDOWN_*) to the text and the selection of
 * the view as one undoable edit, the way a markdown editor's buttons do. `a` and `b` are the operation's arguments (the
 * heading level, the table's columns and rows, the alignment). The change is the user's: the view is modified and
 * PS_UI_EVENT_TEXT_CHANGED is produced. False for a bad handle or operation, or when the operation does not apply
 * (a table operation with the cursor outside a table). */
enum {
  PS_UI_MARKDOWN_BOLD = 0,
  PS_UI_MARKDOWN_ITALIC = 1,
  PS_UI_MARKDOWN_STRIKE = 2,
  PS_UI_MARKDOWN_CODE = 3,
  PS_UI_MARKDOWN_LINK = 4,
  PS_UI_MARKDOWN_IMAGE = 5,
  PS_UI_MARKDOWN_HEADING = 6,
  PS_UI_MARKDOWN_BULLETS = 7,
  PS_UI_MARKDOWN_NUMBERS = 8,
  PS_UI_MARKDOWN_TASKS = 9,
  PS_UI_MARKDOWN_QUOTE = 10,
  PS_UI_MARKDOWN_CODE_BLOCK = 11,
  PS_UI_MARKDOWN_RULE = 12,
  PS_UI_MARKDOWN_TABLE_INSERT = 13,
  PS_UI_MARKDOWN_TABLE_FORMAT = 14,
  PS_UI_MARKDOWN_TABLE_ADD_ROW = 15,
  PS_UI_MARKDOWN_TABLE_ADD_COLUMN = 16,
  PS_UI_MARKDOWN_TABLE_DELETE_ROW = 17,
  PS_UI_MARKDOWN_TABLE_DELETE_COLUMN = 18,
  PS_UI_MARKDOWN_TABLE_ALIGN = 19,
  PS_UI_MARKDOWN_TABLE_NEXT_CELL = 20,
  PS_UI_MARKDOWN_TABLE_PREVIOUS_CELL = 21,
};
bool ps_ui_text_view_markdown_edit(uint64_t view, int32_t operation, int32_t a, int32_t b);
/* With it on, Tab and Shift-Tab in the view move between the cells of a markdown table when the cursor is in one (and
 * are ordinary otherwise). Off by default. */
bool ps_ui_text_view_set_markdown_editing(uint64_t view, bool on);
/* True once the user changed the text since creation or the last clear. */
bool ps_ui_text_view_is_modified(uint64_t view);
/* True when the file at `path` is no longer what the view last read from it with ps_ui_text_view_load_file or wrote to
 * it with ps_ui_text_view_save_file (its size or modification time differ), such as after another program saved it.
 * False when it is as the view left it, for a file that is gone, and for a view that never read or wrote a file. The
 * view keeps no copy of the file, only what it takes to tell. */
bool ps_ui_text_view_changed_on_disk(uint64_t view, const char *path);
bool ps_ui_text_view_clear_modified(uint64_t view);
/* Selects line `line` (counted from 1, a line ends at a line break) and scrolls it into view, as a go-to-line command
 * does. A line past the last one selects the last. Moving the selection is not a change: the view stays unmodified and
 * no event is produced. False for a bad view or a line below 1. */
bool ps_ui_text_view_goto_line(uint64_t view, int32_t line);
/* The line (counted from 1, as ps_ui_text_view_goto_line counts) that holds the text cursor: the start of the selection,
 * which is the caret when nothing is selected. 0 for a bad view. */
int32_t ps_ui_text_view_cursor_line(uint64_t view);
/* The line (counted from 1, as ps_ui_text_view_goto_line counts) at the top of the visible text: the line a view
 * scrolled to its start shows is 1, and a line only partly visible at the top is the one that counts. 0 for a bad view.
 * A view that is not shown, or whose text fits, reports 1. */
int32_t ps_ui_text_view_first_line(uint64_t view);
/* Scrolls the view so that line `line` is at the top of the visible text, or as near as the text allows (the end of the
 * text stops the scroll). A line past the last is the last. The selection, the text and the modified flag stay as they
 * are and no event is produced. False for a bad view or a line below 1. */
bool ps_ui_text_view_set_first_line(uint64_t view, int32_t line);
/* Replaces the text between two positions with `text` as one undoable edit, the way typing over a selection would: the
 * line counts from 1 and the column from 1 in UTF-8 bytes (a diagnostic's span, primec/ui/TextPosition.h), the end is
 * exclusive. A line past the last is the end of the text and a column past the end of its line the end of the line. The
 * change is the user's: the view is modified and PS_UI_EVENT_TEXT_CHANGED is produced; the text outside the range, the
 * scroll position and a selection outside the range stay (one after the range moves with the text). False for a bad
 * view, a position below 1 or inside a code point, or a range that ends before it starts; the text is unchanged
 * then. */
bool ps_ui_text_view_replace_range(uint64_t view,
                                   int32_t startLine,
                                   int32_t startColumn,
                                   int32_t endLine,
                                   int32_t endColumn,
                                   const char *text);
/* Shows or hides a bar of line numbers to the left of the text (one number per
 * paragraph; wrapped lines are not numbered). Presentation only: it never marks the
 * view modified or produces events. Views start without the bar. */
bool ps_ui_text_view_set_line_numbers(uint64_t view, bool visible);
/* Marks lines in the gutter of line numbers (PS_UI_FEATURE_TEXT_MARKS): `lines` is a comma separated list of line numbers
 * from 1 ("24,30"; "" for none), each drawn with a dot beside its number. Replaces the marks before. Presentation only:
 * it never marks the view modified or produces events. False for a bad view or a list that is not numbers. */
bool ps_ui_text_view_set_gutter_marks(uint64_t view, const char *lines);
/* Asks for PS_UI_EVENT_SELECTION_CHANGED of the view (PS_UI_FEATURE_TEXT_MARKS) while `enabled`; views start without. */
bool ps_ui_text_view_watch_selection(uint64_t view, bool enabled);
/* Draws `text` as a virtual end-of-line ghost hint after 1-based paragraph `line` without modifying the text buffer,
 * selection, undo history, or modified flag; `line <= 0` or null/empty `text` clears it. False for a bad view. */
bool ps_ui_text_view_set_line_annotation(uint64_t view, int32_t line, const char *text);
/* Wraps long lines at the view's width (the default) or lets them run to the right with a
 * horizontal scroll bar. Presentation only. */
bool ps_ui_text_view_set_wrapping(uint64_t view, bool wrap);
/* Sets whether the user can edit the text view (views start editable). A read-only view still
 * allows text selection, scrolling and copying. Presentation/mode only: produces no event. */
bool ps_ui_text_view_set_editable(uint64_t view, bool editable);
bool ps_ui_text_view_is_editable(uint64_t view);
/* The UTF-8 substring currently selected in `view` ("" when empty or invalid). See lifetime note above. */
const char *ps_ui_text_view_selected_text(uint64_t view);
/* The 1-based line number holding the end of `view`'s selection (equals ps_ui_text_view_cursor_line when empty; a
 * non-empty selection ending right after line K's '\n' at column 0 of line K+1 reports line K). 0 for a bad view. */
int32_t ps_ui_text_view_selection_end_line(uint64_t view);
/* Searches `view` for `query` ("" returns 0) forward from selection end or backward before selection start, optionally
 * wrapping; selects and scrolls the match into view without marking modified or emitting events, returning its 1-based
 * start line (0 when not found). */
int32_t ps_ui_text_view_find(uint64_t view, const char *query, bool forward, bool caseSensitive, bool wrap);
/* Requires `view` to be valid and editable (0 if read-only, empty `query`, or null `replacement`). When `!replaceAll`,
 * replaces the current selection as an undoable user edit if it matches `query` (returning 1) and selects the next
 * forward match (wrapping), or just selects the next match and returns 0. When `replaceAll`, replaces all
 * non-overlapping matches as one undoable user edit and returns the count replaced. */
int32_t ps_ui_text_view_replace_text(
    uint64_t view, const char *query, const char *replacement, bool caseSensitive, bool replaceAll);

/* Styled text ------------------------------------------------------------ */

/* Style flags for ps_ui_text_view_add_style. */
enum { PS_UI_STYLE_BOLD = 1, PS_UI_STYLE_ITALIC = 2 };

/* Removes every style run, restoring the view's base font and text colour. */
bool ps_ui_text_view_clear_styles(uint64_t view);
/* Styles the UTF-8 byte range [startByte, endByte) of the view's text with the
 * colour 0xRRGGBB and PS_UI_STYLE_* flags. Both ends must lie on code point
 * boundaries inside the text, and the range must not be empty; otherwise nothing
 * changes and the call returns false. Where runs overlap, the later call wins.
 * Styling is presentation only: it never marks the view modified, produces
 * PS_UI_EVENT_TEXT_CHANGED or enters the undo stack. Replacing the text
 * (set_text, load_file) drops all runs; typing keeps the runs of the text around
 * it, so programs restyle after PS_UI_EVENT_TEXT_CHANGED. */
bool ps_ui_text_view_add_style(uint64_t view, int32_t startByte, int32_t endByte, int32_t rgb, int32_t flags);
/* Replaces the view's style runs with syntax highlighting for the language of
 * the file name `path` (by extension: PrimeStruct .prime, C/C++/Objective-C
 * .c .h .cc .cpp .hpp .m .mm ..., Python .py, JSON .json, Markdown .md,
 * JavaScript/TypeScript, Rust, Go, Java, Kotlin, Swift, shell, SQL and CMake;
 * the full table is in primec/ui/SyntaxHighlight.h); an
 * unknown extension or "" just clears the styles, as does text over 2 MiB.
 * Programs call it after loading or saving and on PS_UI_EVENT_TEXT_CHANGED. */
bool ps_ui_text_view_highlight(uint64_t view, const char *path);

/* Menus ------------------------------------------------------------------ */

uint64_t ps_ui_menu_create(const char *title);
/* `shortcut` is portable text such as "cmd+s" or "cmd+shift+s" ("" for none);
 * `cmd` is Command on macOS and Ctrl elsewhere. Choosing the item produces
 * PS_UI_EVENT_COMMAND with `commandId`. */
bool ps_ui_menu_add_item(uint64_t menu, const char *title, const char *shortcut, int32_t commandId);
bool ps_ui_menu_add_separator(uint64_t menu);
bool ps_ui_menu_add_standard(uint64_t menu, int32_t standardId);
/* Puts or removes a check mark on the items of `menu` added with `commandId`
 * (ps_ui_menu_add_item). False for a bad menu or when no item has that id. */
bool ps_ui_menu_set_checked(uint64_t menu, int32_t commandId, bool checked);
/* Enables or disables (greys out, and its shortcut does nothing) the items of `menu` added with `commandId`
 * (ps_ui_menu_add_item); items start enabled. False for a bad menu or when no item has that id. */
bool ps_ui_menu_set_enabled(uint64_t menu, int32_t commandId, bool enabled);
/* Adds an item titled `title` that opens `submenu` (a menu made with ps_ui_menu_create that is not
 * in the menu bar and not a submenu already). False for bad handles. */
bool ps_ui_menu_add_submenu(uint64_t menu, const char *title, uint64_t submenu);
/* Removes every item of the menu (to rebuild a dynamic submenu such as the recent files). */
bool ps_ui_menu_clear(uint64_t menu);
/* Appends one item per recent file (see ps_ui_recent_add), most recent first, at most `maxItems`,
 * titled with the file name (the folder name is added when two files share a name). The items
 * produce PS_UI_EVENT_COMMAND with `firstCommandId + index`; the program opens
 * ps_ui_recent_path(index). Returns how many items it added. */
int32_t ps_ui_menu_add_recent_files(uint64_t menu, int32_t firstCommandId, int32_t maxItems);

/* Recent files --------------------------------------------------------------- */

/* Notes `path` as the most recently used file (the platform's recent documents list, which also
 * survives between runs). */
bool ps_ui_recent_add(const char *path);
/* The index-th recent file, most recent first; "" when there are fewer. See the lifetime note
 * above (valid until the next text-returning call). */
const char *ps_ui_recent_path(int32_t index);
bool ps_ui_recent_clear(void);
/* Appends the menu to the app's menu bar. */
bool ps_ui_menu_bar_add(uint64_t menu);
/* Appends the menu to the menu bar with a platform role (PS_UI_MENU_ROLE_*).
 * The application menu replaces the default one and comes first. False for a
 * bad menu or role, or a menu that is already in the bar. */
bool ps_ui_menu_bar_add_role(uint64_t menu, int32_t role);

/* Text files -------------------------------------------------------------- */

/* Replaces the view's text with the UTF-8 file at `path`, the way a native
 * editor opens a document: the backend reads the file itself (no program-side
 * string is built), the view is not modified afterwards, and large files do not
 * pass through the program. False when the file cannot be read or is not valid
 * UTF-8; the view is left unchanged and ps_ui_last_error() says why. */
bool ps_ui_text_view_load_file(uint64_t view, const char *path);
/* Writes the view's text to `path` as UTF-8 (replacing the file). It does not
 * clear the modified flag; the program does that with ps_ui_text_view_clear_modified
 * once it considers the text saved. False on failure, see ps_ui_last_error(). */
bool ps_ui_text_view_save_file(uint64_t view, const char *path);
/* Describes the last failed call of the file functions; "" when none has
 * failed. See the lifetime note above (valid until the next text-returning call
 * or file function). */
const char *ps_ui_last_error(void);

/* Preferences ---------------------------------------------------------------- */

/* A boolean the app keeps between runs under `key` (NSUserDefaults on macOS):
 * its stored value, or `fallback` when none was stored. */
bool ps_ui_pref_get_bool(const char *key, bool fallback);
/* Stores the boolean under `key`. False for an empty key or before ps_ui_init. */
bool ps_ui_pref_set_bool(const char *key, bool value);
/* The same for an integer. */
int32_t ps_ui_pref_get_int(const char *key, int32_t fallback);
bool ps_ui_pref_set_int(const char *key, int32_t value);
/* A list of texts kept under `key`: empty it, append to it, its length and its index-th item ("" when
 * out of range; see the lifetime note above). Programs keep what they had open this way. */
bool ps_ui_pref_list_clear(const char *key);
bool ps_ui_pref_list_add(const char *key, const char *text);
int32_t ps_ui_pref_list_count(const char *key);
const char *ps_ui_pref_list_get(const char *key, int32_t index);

/* Buttons ---------------------------------------------------------------- */

/* A push button for a settings window; held by a form (or the content of a window) like the other controls.
 * The user's click produces PS_UI_EVENT_CONTROL_CHANGED with the button as ps_ui_event_widget(). */
uint64_t ps_ui_button_create(const char *title);
bool ps_ui_button_set_title(uint64_t button, const char *title);

/* Lists ------------------------------------------------------------------ */

/* A list of text rows of which any number can be selected (the user's click, shift and command click, select
 * all), for a settings window; held by a form (or the content of a window) like the other controls. The user's
 * change of the selection produces PS_UI_EVENT_CONTROL_CHANGED with the list as ps_ui_event_widget(); the
 * program's own changes produce none. Rows are numbered from 0 in the order they were added. */
uint64_t ps_ui_list_create(void);
bool ps_ui_list_add_item(uint64_t list, const char *text);
bool ps_ui_list_set_item(uint64_t list, int32_t index, const char *text);
int32_t ps_ui_list_item_count(uint64_t list);
bool ps_ui_list_set_selected(uint64_t list, int32_t index, bool selected);
bool ps_ui_list_is_selected(uint64_t list, int32_t index);

/* File types and the default application ------------------------------------ */

/* The kinds of file the app declares it can open (the document types of its Info.plist on macOS): a name for
 * the group ("Markdown") and its extensions without dots, separated by commas ("md,markdown"). Index out of
 * range reads as "". See the lifetime note above. */
int32_t ps_ui_document_type_count(void);
const char *ps_ui_document_type_name(int32_t index);
const char *ps_ui_document_type_extensions(int32_t index);
/* The path of the app (its bundle on macOS); "" when the program does not run from one. */
const char *ps_ui_app_path(void);
/* The path of the application the system opens files with `extension` with ("md" or ".md"); "" when none or
 * unknown. */
const char *ps_ui_default_app(const char *extension);
/* Makes the application at `appPath` ("" or NULL: this app) the system's default for every extension of the
 * comma separated list. False when the list is empty or the system refuses (the user may be asked to confirm). */
bool ps_ui_set_default_app(const char *extensions, const char *appPath);

/* Dialogs ---------------------------------------------------------------- */

/* The chosen path, or "" when cancelled. See the lifetime note above. */
const char *ps_ui_open_panel(const char *title);
const char *ps_ui_save_panel(const char *title, const char *suggestedName);
/* Lets the user choose a folder (PS_UI_FEATURE_FOLDER_WATCH): its path, or "" when cancelled or the backend lacks the
 * feature. ps_ui_panel_chosen() tells which, as for the other panels. See the lifetime note above. */
const char *ps_ui_open_folder_panel(const char *title);
/* True when the last open/save/folder panel returned a path, false when it was
 * cancelled. Programs use it instead of testing the returned text for
 * emptiness. */
bool ps_ui_panel_chosen(void);
/* Shows an alert with the given buttons (titles separated by '\n'; the first
 * is the default) and returns the zero-based index of the button pressed, or
 * -1 for a bad call. */
int32_t ps_ui_alert(const char *message, const char *detail, const char *buttons);

/* Editable text fields and search fields ---------------------------------- */

/* An editable single-line text field (`NSTextField`) or search field (`NSSearchField`). `parent` is 0
 * (a free control to place in a form, tabs or window), a form handle, or a live window handle. User edits
 * produce PS_UI_EVENT_TEXT_FIELD_CHANGED and pressing Enter produces PS_UI_EVENT_TEXT_FIELD_SUBMITTED,
 * both carrying the current text in ps_ui_event_text(). Programmatic set_text produces no event. */
uint64_t ps_ui_text_field_create(uint64_t parent, const char *placeholder, const char *initialText);
uint64_t ps_ui_search_field_create(uint64_t parent, const char *placeholder, const char *initialText);
/* The field's text (works for both text fields and search fields); "" for a bad handle. See lifetime note above. */
const char *ps_ui_text_field_get_text(uint64_t field);
bool ps_ui_text_field_set_text(uint64_t field, const char *text);

/* Multi-column tables ----------------------------------------------------- */

/* A multi-column table (`NSTableView` inside `NSScrollView`). `parent` is 0, a form, or a live window.
 * `columnsUs` is a list of column header titles separated by ASCII Unit Separator (0x1F; must be non-empty).
 * User selection changes produce PS_UI_EVENT_TABLE_SELECTION_CHANGED (rowId in ps_ui_event_text()),
 * double-clicks produce PS_UI_EVENT_TABLE_ROW_ACTIVATED (rowId in ps_ui_event_text()), and right-click
 * context menu actions produce PS_UI_EVENT_TABLE_CONTEXT_MENU ("<rowId>\x1F<itemId>" in ps_ui_event_text()). */
uint64_t ps_ui_table_create(uint64_t parent, const char *columnsUs);
bool ps_ui_table_clear(uint64_t table);
/* Appends a row identified by `rowId` with 0x1F-delimited cell strings in `cellsUs`. */
bool ps_ui_table_add_row(uint64_t table, const char *rowId, const char *cellsUs);
/* The currently selected row's id, or "" when none or for a bad handle. See lifetime note above. */
const char *ps_ui_table_selected_row(uint64_t table);
/* Selects the row with `rowId` ("" clears selection); produces no event. False for a bad handle or unknown id. */
bool ps_ui_table_set_selected_row(uint64_t table, const char *rowId);
/* Configures the right-click context menu on rows: `itemsUs` is 0x1F-delimited `id\tlabel` pairs ("-" or "-\t-" inserts a separator; "" clears). */
bool ps_ui_table_set_context_menu(uint64_t table, const char *itemsUs);

/* Progress indicators ----------------------------------------------------- */

/* A progress bar (`NSProgressIndicator`). `parent` is 0, a form, a layout container, or a live window. */
uint64_t ps_ui_progress_create(uint64_t parent, bool indeterminate);
/* Sets the progress percentage in [0.0, 100.0] (clamped; false for NaN or bad handle). */
bool ps_ui_progress_set_value(uint64_t progress, double percent);
bool ps_ui_progress_set_indeterminate(uint64_t progress, bool indeterminate);
bool ps_ui_progress_start(uint64_t progress);
bool ps_ui_progress_stop(uint64_t progress);

/* Fluid Auto Layout containers -------------------------------------------- */

/* Multi-pane split view (`NSSplitView`). `vertical` true arranges panes side-by-side in columns. */
uint64_t ps_ui_pane_split_create(uint64_t parent, bool vertical);
/* Adds a pane to `split` and returns the pane widget handle. When `vibrantSidebar` is true, the pane
 * uses a sidebar visual-effect material. `minSize` and `idealSize` are in points; `holdingPriority`
 * controls resize resistance (higher holds its size while lower stretches). */
uint64_t ps_ui_pane_split_add_pane(uint64_t split,
                                   int32_t minSize,
                                   int32_t idealSize,
                                   int32_t holdingPriority,
                                   bool vibrantSidebar);
/* Vertical and horizontal Auto Layout stacks (`NSStackView`). */
uint64_t ps_ui_vstack_create(uint64_t parent, int32_t spacing, int32_t padding);
uint64_t ps_ui_hstack_create(uint64_t parent, int32_t spacing, int32_t padding);
/* Flexible spacer view that expands to push siblings apart inside an HStack/VStack. */
uint64_t ps_ui_spacer_create(uint64_t parent);
/* Native separator line (`NSBoxSeparator`). `vertical` true draws a vertical divider. */
uint64_t ps_ui_divider_create(uint64_t parent, bool vertical);
/* Vertically scrolling container (`NSScrollView`) with a top-anchored width-matched vertical stack. */
uint64_t ps_ui_scroll_view_create(uint64_t parent);
/* Attaches an existing unparented widget (such as a label, button, text view, or folder tree) to a
 * VStack, HStack, ScrollView, Pane, or Form. */
bool ps_ui_container_add(uint64_t container, uint64_t child);

/* Rich native list -------------------------------------------------------- */

/* Styles for ps_ui_rich_list_create. */
enum {
  PS_UI_RICH_LIST_WORKSPACE_2LINE = 0,
  PS_UI_RICH_LIST_SIDEBAR_COMPACT = 1,
  PS_UI_RICH_LIST_REPO_COMPACT = 2
};

/* View-based native list emitting PS_UI_EVENT_TABLE_SELECTION_CHANGED (22),
 * PS_UI_EVENT_TABLE_ROW_ACTIVATED (23), PS_UI_EVENT_TABLE_CONTEXT_MENU (24), and
 * PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED (33) with rowId = itemId. */
uint64_t ps_ui_rich_list_create(uint64_t parent, int32_t style);
bool ps_ui_rich_list_clear(uint64_t list);
bool ps_ui_rich_list_add_item(uint64_t list,
                              const char *itemId,
                              const char *title,
                              const char *subtitle,
                              const char *meta,
                              const char *badge,
                              const char *colorHex);
/* Appends a hierarchical row (`depth` clamped to [0, 12]; `hasChildren` shows an `expanded` ▾ / collapsed ▸ chevron). */
bool ps_ui_rich_list_add_tree_item(uint64_t list,
                                   const char *itemId,
                                   int32_t depth,
                                   bool hasChildren,
                                   bool expanded,
                                   const char *title,
                                   const char *subtitle,
                                   const char *meta,
                                   const char *badge,
                                   const char *colorHex);
const char *ps_ui_rich_list_selected_id(uint64_t list);
bool ps_ui_rich_list_set_selected_id(uint64_t list, const char *itemId);
/* `itemsUs` is 0x1F-delimited `actionId\tlabel` pairs ("-" or "-\t-" inserts a separator; "" clears). */
bool ps_ui_rich_list_set_context_menu(uint64_t list, const char *itemsUs);

/* Segmented storage bar --------------------------------------------------- */

/* Rounded-pill segmented bar of fixed `height` points. */
uint64_t ps_ui_segmented_bar_create(uint64_t parent, int32_t height);
/* `segmentsUs` is 0x1F-delimited `weight\tcolorHex\ttooltip` entries. */
bool ps_ui_segmented_bar_set_segments(uint64_t bar, const char *segmentsUs);

/* Control styling, visibility & text areas -------------------------------- */

/* Styles for ps_ui_label_set_style. */
enum {
  PS_UI_LABEL_BODY = 0,
  PS_UI_LABEL_TITLE = 1,
  PS_UI_LABEL_SECTION_HEADER = 2,
  PS_UI_LABEL_MUTED_CAPTION = 3,
  PS_UI_LABEL_MONO_SMALL = 4,
  PS_UI_LABEL_BADGE_PILL = 5
};

/* Styles for ps_ui_button_set_style. */
enum {
  PS_UI_BUTTON_STANDARD = 0,
  PS_UI_BUTTON_PRIMARY_ACCENT = 1,
  PS_UI_BUTTON_DESTRUCTIVE = 2,
  PS_UI_BUTTON_SUBTLE_BORDERLESS = 3
};

bool ps_ui_label_set_style(uint64_t label, int32_t style);
/* `#RRGGBB` (or `#RRGGBBAA`); empty string resets to default label color. */
bool ps_ui_label_set_color(uint64_t label, const char *colorHex);
bool ps_ui_button_set_style(uint64_t button, int32_t style);
bool ps_ui_widget_set_tooltip(uint64_t widget, const char *tooltip);
bool ps_ui_widget_set_visible(uint64_t widget, bool visible);
bool ps_ui_widget_set_enabled(uint64_t widget, bool enabled);
/* Moves keyboard first-responder focus to `widget` when mounted in a live window; returns true for a valid widget. */
bool ps_ui_widget_focus(uint64_t widget);

/* Bordered scrollable editable multi-line text area of fixed `height` points; edits emit
 * PS_UI_EVENT_TEXT_FIELD_CHANGED. */
uint64_t ps_ui_text_area_create(uint64_t parent,
                                const char *placeholder,
                                const char *initialText,
                                int32_t height);
const char *ps_ui_text_area_get_text(uint64_t area);
bool ps_ui_text_area_set_text(uint64_t area, const char *text);

/* Calendar date picker ("YYYY-MM-DD"). When `graphicalCalendar` is true, renders a clickable
 * monthly calendar grid (`NSDatePickerStyleClockAndCalendar` with year-month-day elements on macOS);
 * when false, renders a compact text-and-stepper date field (`NSDatePickerStyleTextFieldAndStepper`).
 * An empty or invalid `initialIsoDate` defaults to today's local date (`ps_ui_today()`).
 * User date selection emits `PS_UI_EVENT_CONTROL_CHANGED` with `ps_ui_event_widget() == picker`. */
uint64_t
ps_ui_date_picker_create(uint64_t parent, const char *initialIsoDate, bool graphicalCalendar);
const char *ps_ui_date_picker_get_date(uint64_t picker);
bool ps_ui_date_picker_set_date(uint64_t picker, const char *isoDate);

/* Single-child host slots & IDE document tab bars ------------------------- */

/* Stretchable single-child host container that swaps active child widgets (such as per-tab TextViews)
 * in O(1) while keeping unmounted widgets and their state alive. `parent` is 0, a layout container,
 * a form, or a live window. */
uint64_t ps_ui_slot_create(uint64_t parent);
/* Mounts `child` pinned to all four edges of `slot`, detaching any previous child without destroying it;
 * `child == 0` detaches any current child. Calling again with the currently mounted child is a no-op. */
bool ps_ui_slot_set_content(uint64_t slot, uint64_t child);

/* Scrollable IDE-style document tab strip (fixed 32pt height) with dirty indicator, close button,
 * middle-click close, hover tooltips, and right-click context menu. Emits PS_UI_EVENT_TAB_SELECTED (28),
 * PS_UI_EVENT_TAB_CLOSE_REQUESTED (29), and PS_UI_EVENT_TAB_CONTEXT_MENU (30). */
uint64_t ps_ui_tab_bar_create(uint64_t parent);
bool ps_ui_tab_bar_clear(uint64_t bar);
bool ps_ui_tab_bar_add_tab(uint64_t bar, const char *tabId, const char *title, const char *tooltip, bool dirty);
bool ps_ui_tab_bar_set_tab_dirty(uint64_t bar, const char *tabId, bool dirty);
bool ps_ui_tab_bar_set_selected_id(uint64_t bar, const char *tabId);
const char *ps_ui_tab_bar_selected_id(uint64_t bar);
/* `itemsUs` is 0x1F-delimited `actionId\tlabel` pairs ("-" or "-\t-" inserts a separator; "" clears). */
bool ps_ui_tab_bar_set_context_menu(uint64_t bar, const char *itemsUs);

/* Interactive PTY terminal ------------------------------------------------ */

/* Stretchable interactive PTY + ANSI/VT100 terminal widget (`parent` is 0, a layout container, form, or window). */
uint64_t ps_ui_terminal_create(uint64_t parent);
bool ps_ui_terminal_destroy(uint64_t terminal);
/* Starts an interactive login shell (`shellProgram` "" uses $SHELL or /bin/zsh) in a PTY; `environmentUs` is 0x1F-delimited KEY=VALUE. */
bool ps_ui_terminal_start(uint64_t terminal,
                          const char *shellProgram,
                          const char *workingFolder,
                          const char *environmentUs);
/* Starts `program` (path or bare name on merged $PATH; "" uses $SHELL or /bin/zsh) in a PTY with exact 0x1F-delimited `argumentsUs` (no auto "-l" when `program` is non-empty). */
bool ps_ui_terminal_start_ex(uint64_t terminal,
                             const char *program,
                             const char *argumentsUs,
                             const char *workingFolder,
                             const char *environmentUs);
bool ps_ui_terminal_write(uint64_t terminal, const char *data);
bool ps_ui_terminal_clear(uint64_t terminal);
bool ps_ui_terminal_stop(uint64_t terminal);
bool ps_ui_terminal_is_running(uint64_t terminal);
/* Visible + scrollback plain text (newline-joined, trailing blank columns trimmed). See lifetime note above. */
const char *ps_ui_terminal_get_text(uint64_t terminal);
/* Milliseconds elapsed since the last PTY output bytes arrived (or since ps_ui_terminal_start* if none yet), clamped to
 * [0, INT32_MAX]; -1 if `terminal` is invalid or not running. */
int32_t ps_ui_terminal_idle_ms(uint64_t terminal);

/* Canvases (PS_UI_FEATURE_CANVAS) ------------------------------------------ */

/* A canvas is a view the program draws itself, frame by frame, for an app whose whole window is its own design (a
 * media player, a game board). The program describes a frame between ps_ui_canvas_begin and ps_ui_canvas_end as a list
 * of shapes, text and images; the backend draws the list and keeps it until the next frame, so redrawing the screen
 * (a resize, a window coming forward) never asks the program. Positions and sizes are in points from the top left of
 * the canvas, as doubles; a color is 0xRRGGBBAA in the low 32 bits of a uint64_t. A canvas gets its pointer, wheel and key events without
 * ps_ui_widget_watch: PS_UI_EVENT_MOUSE_DOWN, _MOUSE_UP, _POINTER_MOVE (with the pressed button while a press lasts),
 * _POINTER_LEAVE, _SCROLL, _KEY_DOWN and _CANVAS_RESIZE, each with the canvas as ps_ui_event_widget() and its window as
 * ps_ui_event_window(). A backend without the feature fails every call of this section like a bad handle. */

enum { PS_UI_FEATURE_CANVAS = 8, PS_UI_FEATURE_AUDIO = 9, PS_UI_FEATURE_HTTP = 10 };

enum {
  /* A timer (ps_ui_timer_start) fired: ps_ui_event_widget() is the timer. A timer whose events the program has not
   * taken yet does not queue more: it fires once when the program gets to it. */
  PS_UI_EVENT_TIMER = 34,
  /* The pointer moved over a canvas, or anywhere while a press that began on it lasts: the position, the modifiers
   * and the pressed button (PS_UI_BUTTON_NONE when none). Moves that come before the program takes the first make one
   * event. */
  PS_UI_EVENT_POINTER_MOVE = 35,
  /* The wheel or the trackpad scrolled over a canvas: the position, the modifiers, and the distance in points
   * (ps_ui_event_scroll_x, ps_ui_event_scroll_y; a positive y scrolls the content up, towards its end). */
  PS_UI_EVENT_SCROLL = 36,
  /* A canvas changed size (its window was resized): read the new size with ps_ui_canvas_width and _height. */
  PS_UI_EVENT_CANVAS_RESIZE = 37,
  /* A player (ps_ui_audio_create) changed state: ps_ui_event_widget() is the player, ps_ui_event_command() the new
   * PS_UI_AUDIO_* state. */
  PS_UI_EVENT_AUDIO = 38,
  /* A waveform (ps_ui_waveform_create) is ready: ps_ui_event_widget() is the waveform and ps_ui_event_command() 1 when
   * it was read, 0 when the file could not be read. */
  PS_UI_EVENT_WAVEFORM = 39,
  /* A media scan (ps_ui_media_scan) found a playable file: ps_ui_event_widget() is the scan and ps_ui_event_text() the
   * file's record (ps_ui_media_tags). */
  PS_UI_EVENT_MEDIA_FOUND = 40,
  /* A media scan ended: ps_ui_event_widget() is the scan and ps_ui_event_command() how many files it found. The handle
   * is invalid after this event. */
  PS_UI_EVENT_MEDIA_DONE = 41,
  /* An HTTP request (ps_ui_http_get, ps_ui_http_download) ended: ps_ui_event_widget() is the request,
   * ps_ui_event_command() the HTTP status (0 when no answer came), and ps_ui_event_text() the body of a get (the path
   * of a download). The handle is invalid after this event. */
  PS_UI_EVENT_HTTP = 42,
  /* A plain text field (ps_ui_text_field_set_plain) got or lost the keyboard: ps_ui_event_widget() is the field and
   * ps_ui_event_command() 1 when it has the keyboard now, 0 when it lost it. A program that draws the field's frame
   * itself shows its focus from this. */
  PS_UI_EVENT_TEXT_FIELD_FOCUS = 43
};

/* Text alignment for ps_ui_canvas_text. */
enum { PS_UI_ALIGN_LEFT = 0, PS_UI_ALIGN_CENTER = 1, PS_UI_ALIGN_RIGHT = 2 };

/* Pointer shapes for ps_ui_canvas_set_cursor. */
enum {
  PS_UI_CURSOR_ARROW = 0,
  PS_UI_CURSOR_HAND = 1,
  PS_UI_CURSOR_RESIZE_UP_DOWN = 2,
  PS_UI_CURSOR_RESIZE_LEFT_RIGHT = 3,
  PS_UI_CURSOR_TEXT = 4
};

/* Makes a canvas the content of `window`, filling it. With `underTitlebar` the canvas also fills the window's title
 * bar, which becomes transparent (the platform keeps its window buttons on top) and whose title is hidden, so the
 * program draws its own. Returns the canvas, or 0 for a bad window. */
uint64_t ps_ui_canvas_create(uint64_t window, bool underTitlebar);
/* The canvas's size in points (in units once it has a design size, see ps_ui_canvas_set_design); 0 for a bad
 * canvas. */
double ps_ui_canvas_width(uint64_t canvas);
double ps_ui_canvas_height(uint64_t canvas);
/* Gives the canvas a design size, so that its window scales. From then on the canvas is `width` units wide whatever
 * the width of its window: what the program draws, the positions and scroll distances of its events and the sizes
 * ps_ui_canvas_width and _height report are in units, which the backend scales to the window (text and lines are
 * drawn at the scaled size, not stretched). The call makes the canvas `height` units high at the scale the window
 * has. The user scales the window by dragging a corner or a side, between `minScale` and `maxScale` points per unit
 * and with the height in units kept, and changes the height in units between `minHeight` and `maxHeight` by dragging
 * the top or bottom edge (equal values fix it). A scaling drag does not grow the window past the edge of the screen:
 * the canvas gets lower in units first, down to `minHeight` (the height asked for here is the one a smaller scale
 * comes back to), and at that height the scale stops. Call it again to change the height or its limits. It replaces
 * ps_ui_window_set_content_size and ps_ui_window_set_size_limits for that window. False for a bad canvas, a width or
 * minimum height below 1, or limits out of order. */
bool ps_ui_canvas_set_design(uint64_t canvas,
                             double width,
                             double height,
                             double minHeight,
                             double maxHeight,
                             double minScale,
                             double maxScale);
/* Starts the description of a new frame. The frame shown stays until ps_ui_canvas_end. */
bool ps_ui_canvas_begin(uint64_t canvas);
/* Shows the frame described since ps_ui_canvas_begin. */
bool ps_ui_canvas_end(uint64_t canvas);
/* A rectangle with corners rounded by `radius` (0 for square), filled with `color`. */
bool ps_ui_canvas_fill_rect(uint64_t canvas,
                            double x,
                            double y,
                            double width,
                            double height,
                            double radius,
                            uint64_t color);
/* The outline of the same rectangle, `lineWidth` wide, centered on its edge. */
bool ps_ui_canvas_stroke_rect(uint64_t canvas,
                              double x,
                              double y,
                              double width,
                              double height,
                              double radius,
                              double lineWidth,
                              uint64_t color);
/* The rectangle filled with a gradient from `from` to `to`: top to bottom when `vertical`, else left to right. */
bool ps_ui_canvas_fill_gradient(uint64_t canvas,
                                double x,
                                double y,
                                double width,
                                double height,
                                double radius,
                                uint64_t from,
                                uint64_t to,
                                bool vertical);
/* A soft shadow of the rectangle: `blur` points wide, moved down by `offsetY`. */
bool ps_ui_canvas_shadow(uint64_t canvas,
                         double x,
                         double y,
                         double width,
                         double height,
                         double radius,
                         double blur,
                         double offsetY,
                         uint64_t color);
/* A disc, or a ring `lineWidth` wide, around (`cx`, `cy`). */
bool ps_ui_canvas_fill_circle(uint64_t canvas, double cx, double cy, double radius, uint64_t color);
bool ps_ui_canvas_stroke_circle(
    uint64_t canvas, double cx, double cy, double radius, double lineWidth, uint64_t color);
/* A straight line with round ends. */
bool ps_ui_canvas_line(
    uint64_t canvas, double x1, double y1, double x2, double y2, double lineWidth, uint64_t color);
/* A filled triangle (play symbols, carets). */
bool ps_ui_canvas_fill_triangle(uint64_t canvas,
                                double x1,
                                double y1,
                                double x2,
                                double y2,
                                double x3,
                                double y3,
                                uint64_t color);
/* One line of text in the system font, `size` points, `weight` 100 to 900 (400 regular, 600 semibold), its baseline
 * at `y`; `x` is its left edge, its center or its right edge as `align` says. Digits are tabular. `tracking` adds that
 * many points between letters (0 for the font's own spacing; small capitals labels use about 0.06 em). */
bool ps_ui_canvas_text(uint64_t canvas,
                       double x,
                       double y,
                       double size,
                       int32_t weight,
                       uint64_t color,
                       int32_t align,
                       double tracking,
                       const char *text);
/* The width of that text in points (the same font and tracking, none after the last letter); 0 for a bad canvas. */
double ps_ui_canvas_text_width(
    uint64_t canvas, double size, int32_t weight, double tracking, const char *text);
/* An image (ps_ui_image_load) scaled to fill the rectangle (cropped to its middle when the shapes differ), with
 * rounded corners and `opacity` 0 to 1. */
bool ps_ui_canvas_image(uint64_t canvas,
                        uint64_t image,
                        double x,
                        double y,
                        double width,
                        double height,
                        double radius,
                        double opacity);
/* Limits what is drawn after it to the rounded rectangle, until the matching ps_ui_canvas_pop. */
bool ps_ui_canvas_push_clip(
    uint64_t canvas, double x, double y, double width, double height, double radius);
/* Moves what is drawn after it by (`dx`, `dy`), then turns it by `angle` radians clockwise around that point, until
 * the matching ps_ui_canvas_pop. */
bool ps_ui_canvas_push_transform(uint64_t canvas, double dx, double dy, double angle);
/* Ends the newest push_clip or push_transform. False when none is open. */
bool ps_ui_canvas_pop(uint64_t canvas);
/* The pointer shape over the canvas (PS_UI_CURSOR_*). */
bool ps_ui_canvas_set_cursor(uint64_t canvas, int32_t cursor);
/* Gives the canvas the keyboard. */
bool ps_ui_canvas_focus(uint64_t canvas);
/* The points a unit of the canvas takes: 1 without a design size, else the scale the window has. A second window
 * made `scale` times its design's width opens at the same scale. 0 for a bad handle. */
double ps_ui_canvas_scale(uint64_t canvas);
/* Puts a control that nothing holds yet (a text field) on the canvas, above what the canvas draws: its frame is the
 * rectangle in units, so it moves and scales with the canvas, and the text of a plain field is drawn at its size times
 * the scale. One line of text is centred in the height. Call it again to move the control; a width or height of 0
 * takes it off the canvas (it keeps its text and can be put back), and so does closing the canvas's window. False for a
 * bad canvas or control, or a control that a form, a stack, a window or another canvas holds. */
bool ps_ui_canvas_place(
    uint64_t canvas, uint64_t widget, double x, double y, double width, double height);
/* Makes a text field plain: no bezel, background or focus ring, its text `size` points high in `color` (0xRRGGBBAA)
 * and its placeholder in the same colour, fainter. For a field on a canvas (ps_ui_canvas_place) whose program draws
 * the field's frame itself; such a field reports its focus with PS_UI_EVENT_TEXT_FIELD_FOCUS. False for a handle that
 * is not a text field, or a size below 1. */
bool ps_ui_text_field_set_plain(uint64_t field, double size, uint64_t color);
/* An editable text field that shows a dot for each character (a password, a token). In every other way it is the
 * field of ps_ui_text_field_create without a parent: the same events, and ps_ui_text_field_get_text and _set_text
 * read and set what was typed. */
uint64_t ps_ui_secure_field_create(const char *placeholder, const char *initialText);
/* Opens an http or https address in the user's browser. False for another kind of address. */
bool ps_ui_open_url(const char *url);
/* The distance of a PS_UI_EVENT_SCROLL in points; 0 for the other kinds. */
double ps_ui_event_scroll_x(void);
double ps_ui_event_scroll_y(void);

/* Changes the size of the content of `window` to `width` by `height` points, keeping its top edge where it is. The
 * content is the part below the title bar, or the whole window when a canvas fills the title bar too. False for a bad
 * window. */
bool ps_ui_window_set_content_size(uint64_t window, int32_t width, int32_t height);
/* The smallest and largest content sizes the user can resize `window` to (equal values fix that side). */
bool ps_ui_window_set_size_limits(
    uint64_t window, int32_t minWidth, int32_t minHeight, int32_t maxWidth, int32_t maxHeight);

/* Timers (with PS_UI_FEATURE_CANVAS) ---------------------------------------- */

/* Produces PS_UI_EVENT_TIMER every `intervalMs` milliseconds until ps_ui_timer_stop. Returns the timer, or 0 for an
 * interval below 1. */
uint64_t ps_ui_timer_start(int32_t intervalMs);
bool ps_ui_timer_stop(uint64_t timer);
/* Milliseconds from an arbitrary start, for animation; it never goes back. The headless backend counts the
 * intervals of the timer events it delivered. */
double ps_ui_clock_ms(void);

/* Images (with PS_UI_FEATURE_CANVAS) ---------------------------------------- */

/* Loads the image file at `path` (PNG, JPEG, ...). Returns the image, or 0 when it cannot be read. */
uint64_t ps_ui_image_load(const char *path);
bool ps_ui_image_free(uint64_t image);
/* A color typical of the image (its most saturated common hue), 0xRRGGBBFF; 0 for a bad image. */
uint64_t ps_ui_image_accent(uint64_t image);

/* The folder where the app keeps its own files (~/Library/Application Support/<appName> on macOS), made when it is
 * missing; "" before ps_ui_init. See the lifetime note above. */
const char *ps_ui_data_folder(void);
/* The user's music folder (~/Music on macOS); "" when unknown. See the lifetime note above. */
const char *ps_ui_music_folder(void);
/* A new random identifier, as a lower-case UUID ("3f2b0c9e-..."), for a program to name itself or a thing of its own
 * by; "" before ps_ui_init. The headless backend counts instead, so its runs repeat. See the lifetime note above. */
const char *ps_ui_new_uuid(void);

/* Audio (PS_UI_FEATURE_AUDIO) ------------------------------------------------- */

/* The states of a player. */
enum {
  PS_UI_AUDIO_IDLE = 0,
  PS_UI_AUDIO_LOADING = 1,
  PS_UI_AUDIO_PLAYING = 2,
  PS_UI_AUDIO_PAUSED = 3,
  PS_UI_AUDIO_ENDED = 4,
  PS_UI_AUDIO_FAILED = 5
};

/* A player of one track at a time. */
uint64_t ps_ui_audio_create(void);
/* Loads a file path or an http(s) URL and starts playing it when it is ready. */
bool ps_ui_audio_open(uint64_t player, const char *location);
bool ps_ui_audio_play(uint64_t player);
bool ps_ui_audio_pause(uint64_t player);
/* Stops and goes back to the start of the track. */
bool ps_ui_audio_stop(uint64_t player);
bool ps_ui_audio_seek(uint64_t player, double seconds);
/* 0 to 1. */
bool ps_ui_audio_set_volume(uint64_t player, double volume);
int32_t ps_ui_audio_state(uint64_t player);
double ps_ui_audio_position(uint64_t player);
/* The length of the track in seconds; 0 while unknown. */
double ps_ui_audio_duration(uint64_t player);
/* The loudness of band `band` of `bands` (log-spaced, low to high) in what plays now, 0 to 1. */
double ps_ui_audio_level(uint64_t player, int32_t band, int32_t bands);
/* Sample `index` of the last `count` samples that played (mono), -1 to 1, for an oscilloscope. */
double ps_ui_audio_sample(uint64_t player, int32_t index, int32_t count);

/* Starts reading the loudness of a whole file (path or URL) in `buckets` parts, in the background; the program gets
 * PS_UI_EVENT_WAVEFORM. Returns the waveform. */
uint64_t ps_ui_waveform_create(const char *location, int32_t buckets);
/* The peak of part `index`, 0 to 1 (0 before the event or after a failure). */
double ps_ui_waveform_value(uint64_t waveform, int32_t index);
bool ps_ui_waveform_free(uint64_t waveform);

/* A file's tags as one record of fields separated by 0x1F: path, title, artist, album, album artist, year, genre,
 * track number, track count, disc number, duration in seconds, format ("FLAC"), sample rate in Hz, bitrate in
 * kbit/s. A missing tag is "". "" for a file that is not playable audio. See the lifetime note above. */
const char *ps_ui_media_tags(const char *path);
/* Writes the picture embedded in the file `path` to `imagePath`. False when it has none. */
bool ps_ui_media_artwork(const char *path, const char *imagePath);
/* Walks `folder` and its subfolders for playable files in the background, sending PS_UI_EVENT_MEDIA_FOUND for each
 * (with its record) and PS_UI_EVENT_MEDIA_DONE at the end. Returns the scan, or 0 for a folder that is missing. */
uint64_t ps_ui_media_scan(const char *folder);

/* HTTP (PS_UI_FEATURE_HTTP) ---------------------------------------------------- */

/* Starts a GET of `url` with `headers` ("Name: value" lines separated by '\n', "" for none); the program gets
 * PS_UI_EVENT_HTTP with the body. Returns the request, or 0 for a URL that is not http or https. */
uint64_t ps_ui_http_get(const char *url, const char *headers);
/* The same, writing the body to the file `path` (made with its folder), for images. */
uint64_t ps_ui_http_download(const char *url, const char *headers, const char *path);
/* Starts a POST of `body` ("" for none) to `url` with `headers`, as ps_ui_http_get: the answer's body comes with
 * PS_UI_EVENT_HTTP. A body's type is the program's to name with a Content-Type header. */
uint64_t ps_ui_http_post(const char *url, const char *headers, const char *body);
/* The same as a PUT, for a service that takes a change that way. */
uint64_t ps_ui_http_put(const char *url, const char *headers, const char *body);
/* How long the requests started after this call wait for the server before they end with status 0: `seconds`,
 * between 1 and 300 (30 until it is called). False for a value outside that range. */
bool ps_ui_http_set_timeout(double seconds);

#ifdef __cplusplus
}
#endif
