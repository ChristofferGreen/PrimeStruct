#include "primec/embed/ScriptEngine.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "third_party/doctest.h"

#include <atomic>
#include <cmath>
#include <limits>
#include <string>
#include <thread>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.ui.widgets");

TEST_CASE("headless text field and search field emit change and submit events") {
  headless::reset();
  REQUIRE(ps_ui_init("Widgets"));
  const uint64_t win = ps_ui_window_create("Main", 640, 480);
  const uint64_t tf = ps_ui_text_field_create(win, "Branch name", "main");
  const uint64_t sf = ps_ui_search_field_create(win, "Filter workspaces", "");
  REQUIRE(tf != 0);
  REQUIRE(sf != 0);

  CHECK(headless::textFieldPlaceholder(tf) == "Branch name");
  CHECK(headless::textFieldText(tf) == "main");
  CHECK(headless::textFieldPlaceholder(sf) == "Filter workspaces");
  CHECK(headless::textFieldText(sf).empty());

  CHECK(ps_ui_text_field_set_text(tf, "feature/a3"));
  CHECK(std::string(ps_ui_text_field_get_text(tf)) == "feature/a3");

  headless::pushTextFieldChange(tf, "feature/a4");
  headless::pushTextFieldSubmit(tf);
  headless::pushTextFieldChange(sf, "bragi");
  headless::pushTextFieldSubmit(sf);

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tf);
  CHECK(std::string(ps_ui_event_text()) == "feature/a4");
  CHECK(std::string(ps_ui_text_field_get_text(tf)) == "feature/a4");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_SUBMITTED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tf);
  CHECK(std::string(ps_ui_event_text()) == "feature/a4");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == sf);
  CHECK(std::string(ps_ui_event_text()) == "bragi");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_SUBMITTED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == sf);
  CHECK(std::string(ps_ui_event_text()) == "bragi");

  ps_ui_quit();
}

TEST_CASE("headless multi-column table supports rows, selection, activation and context menu") {
  headless::reset();
  REQUIRE(ps_ui_init("TableTest"));
  const uint64_t win = ps_ui_window_create("Workspaces", 800, 500);
  const uint64_t table = ps_ui_table_create(win, "Name\x1F" "Branch\x1F" "Status");
  REQUIRE(table != 0);

  CHECK(headless::tableColumns(table) == std::vector<std::string>{"Name", "Branch", "Status"});
  CHECK(headless::tableRowCount(table) == 0);

  CHECK(ps_ui_table_add_row(table, "ws-1", "pvs\x1F" "main\x1F" "clean"));
  CHECK(ps_ui_table_add_row(table, "ws-2", "primestruct\x1F" "master\x1F" "dirty"));
  CHECK(headless::tableRowCount(table) == 2);

  CHECK(ps_ui_table_set_selected_row(table, "ws-1"));
  CHECK(std::string(ps_ui_table_selected_row(table)) == "ws-1");
  CHECK(headless::tableSelectedRow(table) == "ws-1");

  CHECK(ps_ui_table_set_context_menu(table, "open\tOpen Terminal\x1F" "delete\tDelete Workspace"));

  headless::pushTableSelectRow(table, "ws-2");
  headless::pushTableActivateRow(table, "ws-2");
  headless::pushTableContextMenu(table, "ws-2", "delete");
  // Unknown row or unknown menu item should be skipped safely.
  headless::pushTableContextMenu(table, "ws-2", "unknown_item");
  headless::pushTableSelectRow(table, "");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_SELECTION_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == table);
  CHECK(std::string(ps_ui_event_text()) == "ws-2");
  CHECK(std::string(ps_ui_table_selected_row(table)) == "ws-2");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_ROW_ACTIVATED);
  CHECK(ps_ui_event_widget() == table);
  CHECK(std::string(ps_ui_event_text()) == "ws-2");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_CONTEXT_MENU);
  CHECK(ps_ui_event_widget() == table);
  CHECK(std::string(ps_ui_event_text()) == "ws-2\x1F" "delete");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_SELECTION_CHANGED);
  CHECK(std::string(ps_ui_event_text()).empty());
  CHECK(std::string(ps_ui_table_selected_row(table)).empty());

  CHECK(ps_ui_table_clear(table));
  CHECK(headless::tableRowCount(table) == 0);
  ps_ui_quit();
}

TEST_CASE("headless modal sheets and progress indicators track state") {
  headless::reset();
  REQUIRE(ps_ui_init("ModalProgress"));
  const uint64_t parent = ps_ui_window_create("Parent", 600, 400);
  const uint64_t sheet = ps_ui_window_create("Progress Sheet", 360, 140);
  const uint64_t bar = ps_ui_progress_create(sheet, false);
  REQUIRE(bar != 0);

  CHECK(headless::progressValue(bar) == doctest::Approx(0.0));
  CHECK_FALSE(headless::progressIndeterminate(bar));
  CHECK_FALSE(headless::progressAnimating(bar));

  CHECK(ps_ui_progress_set_value(bar, 55.5));
  CHECK(headless::progressValue(bar) == doctest::Approx(55.5));
  // Values outside 0..100 are clamped; NaN is rejected.
  CHECK(ps_ui_progress_set_value(bar, 150.0));
  CHECK(headless::progressValue(bar) == doctest::Approx(100.0));
  CHECK(ps_ui_progress_set_value(bar, -5.0));
  CHECK(headless::progressValue(bar) == doctest::Approx(0.0));
  CHECK_FALSE(ps_ui_progress_set_value(bar, std::numeric_limits<double>::quiet_NaN()));

  CHECK(ps_ui_progress_set_indeterminate(bar, true));
  CHECK(headless::progressIndeterminate(bar));
  CHECK(ps_ui_progress_start(bar));
  CHECK(headless::progressAnimating(bar));
  CHECK(ps_ui_progress_stop(bar));
  CHECK_FALSE(headless::progressAnimating(bar));

  CHECK(ps_ui_window_begin_sheet(parent, sheet));
  CHECK(headless::windowState(parent).activeSheet == sheet);
  CHECK(headless::windowState(sheet).sheetParent == parent);
  CHECK(headless::windowState(sheet).shown);

  CHECK(ps_ui_window_end_sheet(parent, sheet));
  CHECK(headless::windowState(parent).activeSheet == 0);
  CHECK(headless::windowState(sheet).sheetParent == 0);
  CHECK_FALSE(headless::windowState(sheet).shown);

  // Closing a sheet while presented clears the parent's activeSheet.
  CHECK(ps_ui_window_begin_sheet(parent, sheet));
  CHECK(ps_ui_window_close(sheet));
  CHECK(headless::windowState(parent).activeSheet == 0);
  ps_ui_quit();
}

TEST_CASE("stdlib wrappers and AppHandlers dispatch text field, table and sheet events") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_widgets_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[struct]
Tracker() {
  [Window] mainWin{Window{}}
  [Window] sheetWin{Window{}}
  [i32 mut] score{0i32}

  [mut effects(heap_alloc)]
  onTfChange([TextFieldEvent] ev) {
    if(ev.text.equalsText("hello")) {
      this.score = this.score + 1i32
    }
  }

  [mut effects(heap_alloc)]
  onTfSubmit([TextFieldEvent] ev) {
    if(ev.text.equalsText("hello")) {
      this.score = this.score + 10i32
    }
  }

  [mut effects(heap_alloc)]
  onTableSel([TableRowEvent] ev) {
    if(ev.rowId.equalsText("r1")) {
      this.score = this.score + 100i32
    }
  }

  [mut effects(heap_alloc)]
  onTableAct([TableRowEvent] ev) {
    if(ev.rowId.equalsText("r1")) {
      this.score = this.score + 1000i32
    }
  }

  [mut effects(heap_alloc)]
  onTableCtx([TableContextMenuEvent] ev) {
    if(ev.rowId.equalsText("r1") && ev.itemId.equalsText("clone")) {
      this.score = this.score + 10000i32
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibWidgets")}
  [Window] mainWin{app.window("Main", 700i32, 420i32)}
  [Window] sheetWin{app.window("Sheet", 320i32, 160i32)}
  [SearchField] search{app.searchField(mainWin.handle, stringFrom("Search"), stringFrom(""))}
  [/std/text/String mut] cols{stringFrom("Name")}
  cols.pushByte(31u8)
  cols.appendString(stringFrom("State"))
  [TableView] table{app.tableView(mainWin.handle, cols)}
  [/std/text/String mut] cells{stringFrom("Alpha")}
  cells.pushByte(31u8)
  cells.appendString(stringFrom("Active"))
  table.addRow(stringFrom("r1"), cells)
  table.setContextMenu(stringFrom("clone\tClone Row"))
  [ProgressIndicator] bar{app.progressIndicator(sheetWin.handle, false)}
  bar.setValue(75.0f64)
  bar.start()
  mainWin.beginSheet(sheetWin)
  mainWin.endSheet(sheetWin)
  bar.stop()

  [AppHandlers<Tracker> mut] handlers{AppHandlers<Tracker>{[state] Tracker{[mainWin] mainWin, [sheetWin] sheetWin}}}
  handlers.onTextFieldChange([]([Reference<Tracker>] t, [TextFieldEvent] ev) { t.onTfChange(ev) })
  handlers.onTextFieldSubmit([]([Reference<Tracker>] t, [TextFieldEvent] ev) { t.onTfSubmit(ev) })
  handlers.onTableSelectionChange([]([Reference<Tracker>] t, [TableRowEvent] ev) { t.onTableSel(ev) })
  handlers.onTableRowActivate([]([Reference<Tracker>] t, [TableRowEvent] ev) { t.onTableAct(ev) })
  handlers.onTableContextMenu([]([Reference<Tracker>] t, [TableContextMenuEvent] ev) { t.onTableCtx(ev) })
  app.run(handlers)
  return(handlers.state.score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=mainWin, 2=sheetWin, 3=search, 4=table, 5=bar
  headless::pushTextFieldChange(3, "hello");
  headless::pushTextFieldSubmit(3);
  headless::pushTableSelectRow(4, "r1");
  headless::pushTableActivateRow(4, "r1");
  headless::pushTableContextMenu(4, "r1", "clone");
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 11111);
  CHECK(headless::progressValue(5) == doctest::Approx(75.0));
  CHECK_FALSE(headless::progressAnimating(5));
}

TEST_CASE("headless layout containers, rich list, segmented bar, text area and control styling") {
  headless::reset();
  REQUIRE(ps_ui_init("LayoutWidgets"));
  const uint64_t win = ps_ui_window_create("Workspace Manager", 1100, 720);
  const uint64_t split = ps_ui_pane_split_create(win, true);
  REQUIRE(split != 0);
  const uint64_t sidebar = ps_ui_pane_split_add_pane(split, 180, 220, 260, true);
  const uint64_t center = ps_ui_pane_split_add_pane(split, 320, 500, 250, false);
  const uint64_t inspector = ps_ui_pane_split_add_pane(split, 240, 300, 260, false);
  REQUIRE(sidebar != 0);
  REQUIRE(center != 0);
  REQUIRE(inspector != 0);

  const uint64_t sideStack = ps_ui_vstack_create(sidebar, 8, 12);
  const uint64_t sideHeader = ps_ui_hstack_create(sideStack, 6, 0);
  const uint64_t title = ps_ui_label_create("Workspaces");
  const uint64_t spacer = ps_ui_spacer_create(sideHeader);
  const uint64_t addBtn = ps_ui_button_create("New");
  const uint64_t div = ps_ui_divider_create(sideStack, false);
  REQUIRE(ps_ui_container_add(sideHeader, title));
  REQUIRE(ps_ui_container_add(sideHeader, addBtn));
  REQUIRE(spacer != 0);
  REQUIRE(div != 0);

  CHECK(ps_ui_label_set_style(title, PS_UI_LABEL_SECTION_HEADER));
  CHECK(ps_ui_label_set_color(title, "#94A3B8"));
  CHECK(headless::labelStyle(title) == PS_UI_LABEL_SECTION_HEADER);
  CHECK(headless::labelColor(title) == "#94A3B8");

  CHECK(ps_ui_button_set_style(addBtn, PS_UI_BUTTON_PRIMARY_ACCENT));
  CHECK(ps_ui_widget_set_tooltip(addBtn, "Create workspace"));
  CHECK(ps_ui_widget_set_visible(addBtn, true));
  CHECK(ps_ui_widget_set_enabled(addBtn, false));
  CHECK(headless::buttonStyle(addBtn) == PS_UI_BUTTON_PRIMARY_ACCENT);
  CHECK(headless::widgetTooltip(addBtn) == "Create workspace");
  CHECK(headless::widgetVisible(addBtn));
  CHECK_FALSE(headless::widgetEnabled(addBtn));

  // RichList emits table selection, activation, and context menu events.
  const uint64_t list = ps_ui_rich_list_create(center, PS_UI_RICH_LIST_WORKSPACE_2LINE);
  REQUIRE(list != 0);
  CHECK(ps_ui_rich_list_add_item(list, "ws-a", "bragi-work", "main", "/src/bragi", "2.4 GB", "#22D3EE"));
  CHECK(ps_ui_rich_list_add_item(list, "ws-b", "aegir-dev", "dev", "/src/aegir", "5.1 GB", "#F59E0B"));
  CHECK(headless::richListItemCount(list) == 2);
  CHECK(ps_ui_rich_list_set_selected_id(list, "ws-a"));
  CHECK(headless::richListSelectedId(list) == "ws-a");
  CHECK(ps_ui_rich_list_set_context_menu(list, "open\tOpen Terminal\x1F" "del\tDelete"));

  // SegmentedBar + ScrollView + TextArea in inspector
  const uint64_t scroll = ps_ui_scroll_view_create(inspector);
  const uint64_t sbar = ps_ui_segmented_bar_create(scroll, 10);
  const uint64_t notes = ps_ui_text_area_create(scroll, "Workspace notes", "initial", 120);
  REQUIRE(scroll != 0);
  REQUIRE(sbar != 0);
  REQUIRE(notes != 0);

  CHECK(ps_ui_segmented_bar_set_segments(sbar, "2.4\t#22D3EE\tBragi\x1F" "5.1\t#F59E0B\tAegir"));
  CHECK(headless::segmentedBarSegmentCount(sbar) == 2);
  CHECK(headless::textAreaText(notes) == "initial");
  CHECK(ps_ui_text_area_set_text(notes, "updated notes"));
  CHECK(headless::textAreaText(notes) == "updated notes");

  headless::pushTableSelectRow(list, "ws-b");
  headless::pushTableActivateRow(list, "ws-b");
  headless::pushTableContextMenu(list, "ws-b", "open");
  headless::pushTextFieldChange(notes, "edited note");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_SELECTION_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == list);
  CHECK(std::string(ps_ui_event_text()) == "ws-b");
  CHECK(std::string(ps_ui_rich_list_selected_id(list)) == "ws-b");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_ROW_ACTIVATED);
  CHECK(ps_ui_event_widget() == list);
  CHECK(std::string(ps_ui_event_text()) == "ws-b");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_CONTEXT_MENU);
  CHECK(ps_ui_event_widget() == list);
  CHECK(std::string(ps_ui_event_text()) == "ws-b\x1F" "open");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_FIELD_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == notes);
  CHECK(std::string(ps_ui_event_text()) == "edited note");
  CHECK(std::string(ps_ui_text_area_get_text(notes)) == "edited note");

  ps_ui_quit();
}

TEST_CASE("stdlib wrappers exercise layout containers, rich list, segmented bar and text area") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_layout_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibLayout")}
  [Window] win{app.window("Main", 1000i32, 640i32)}
  [PaneSplit] split{app.paneSplit(win.handle, true)}
  [Pane] left{split.addPane(180i32, 220i32, 260i32, true)}
  [Pane] right{split.addPane(320i32, 500i32, 250i32, false)}
  [VStack] v{app.vStack(left.handle, 8i32, 12i32)}
  [HStack] h{app.hStack(v.handle, 6i32, 0i32)}
  [Label] title{app.label("Projects")}
  title.setStyle(2i32)
  title.setColor(stringFrom("#22D3EE"))
  h.add(title.widget())
  [Spacer] sp{app.spacer(h.handle)}
  [Button] btn{app.button("Add")}
  btn.setStyle(1i32)
  btn.widget().setTooltip(stringFrom("Add project"))
  btn.widget().setVisible(true)
  btn.widget().setEnabled(true)
  h.add(btn.widget())
  [Divider] d{app.divider(v.handle, false)}
  [RichList] list{app.richList(v.handle, 1i32)}
  list.addItem(stringFrom("p1"), stringFrom("Alpha"), stringFrom("main"), stringFrom("/a"), stringFrom("3"), stringFrom("#10B981"))
  list.setSelectedId(stringFrom("p1"))
  [ScrollView] sv{app.scrollView(right.handle)}
  [SegmentedBar] bar{app.segmentedBar(sv.handle, 10i32)}
  bar.setSegments(stringFrom("60\t#22D3EE\tUsed"))
  [TextArea] area{app.textArea(sv.handle, stringFrom("Notes"), stringFrom("ok"), 80i32)}
  [i32 mut] score{0i32}
  if(list.selectedId().equalsText("p1")) {
    score = score + 1i32
  }
  if(area.text().equalsText("ok")) {
    score = score + 10i32
  }
  app.quit()
  return(score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 11);
}

TEST_CASE("headless progress event bridge posts from background threads and tracks cancellation") {
  headless::reset();
  REQUIRE(ps_ui_init("ProgressBridge"));

  constexpr uint64_t OpA = 42;
  constexpr uint64_t OpB = 99;
  CHECK(ps_ui_progress_reset_cancel(OpA));
  CHECK_FALSE(ps_ui_progress_is_cancelled(OpA));

  std::atomic<bool> stepPosted{false};
  std::atomic<bool> sawCancel{false};

  std::thread worker([&]() {
    CHECK(ps_ui_post_progress(OpA, 0, 25, "Fetching", false, true));
    CHECK(ps_ui_post_progress(OpA, 1, 50, nullptr, false, true));
    stepPosted.store(true, std::memory_order_release);
    while (!ps_ui_progress_is_cancelled(OpA)) {
      std::this_thread::yield();
    }
    sawCancel.store(true, std::memory_order_release);
    CHECK(ps_ui_post_progress(OpA, 2, 50, "Cancelled", true, false));
    CHECK(ps_ui_post_progress(OpB, 0, 100, "Done", true, true));
  });

  while (!stepPosted.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
  CHECK(ps_ui_progress_request_cancel(OpA));
  CHECK(ps_ui_progress_is_cancelled(OpA));
  worker.join();
  CHECK(sawCancel.load(std::memory_order_acquire));

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_PROGRESS);
  CHECK(ps_ui_event_widget() == OpA);
  CHECK(ps_ui_event_command() == 0);
  CHECK(ps_ui_event_progress_percent() == 25);
  CHECK(std::string(ps_ui_event_text()) == "Fetching");
  CHECK_FALSE(ps_ui_event_progress_done());
  CHECK(ps_ui_event_progress_ok());

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_PROGRESS);
  CHECK(ps_ui_event_widget() == OpA);
  CHECK(ps_ui_event_command() == 1);
  CHECK(ps_ui_event_progress_percent() == 50);
  CHECK(std::string(ps_ui_event_text()).empty());
  CHECK_FALSE(ps_ui_event_progress_done());
  CHECK(ps_ui_event_progress_ok());

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_PROGRESS);
  CHECK(ps_ui_event_widget() == OpA);
  CHECK(ps_ui_event_command() == 2);
  CHECK(ps_ui_event_progress_percent() == 50);
  CHECK(std::string(ps_ui_event_text()) == "Cancelled");
  CHECK(ps_ui_event_progress_done());
  CHECK_FALSE(ps_ui_event_progress_ok());

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_PROGRESS);
  CHECK(ps_ui_event_widget() == OpB);
  CHECK(ps_ui_event_command() == 0);
  CHECK(ps_ui_event_progress_percent() == 100);
  CHECK(std::string(ps_ui_event_text()) == "Done");
  CHECK(ps_ui_event_progress_done());
  CHECK(ps_ui_event_progress_ok());

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(ps_ui_event_progress_percent() == 0);
  CHECK_FALSE(ps_ui_event_progress_done());
  CHECK_FALSE(ps_ui_event_progress_ok());

  CHECK(ps_ui_progress_reset_cancel(OpA));
  CHECK_FALSE(ps_ui_progress_is_cancelled(OpA));
  ps_ui_quit();
}

TEST_CASE("headless ps_ui_wake delivers PS_UI_EVENT_WAKE from worker threads") {
  headless::reset();
  // Safe no-op before init.
  ps_ui_wake();

  REQUIRE(ps_ui_init("WakeTest"));
  std::thread worker([] { ps_ui_wake(); });
  worker.join();

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_WAKE);
  CHECK(ps_ui_event_window() == 0);
  CHECK(ps_ui_event_widget() == 0);
  CHECK(ps_ui_event_command() == 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  ps_ui_quit();
  // Safe no-op after quit.
  ps_ui_wake();
}

TEST_CASE(
    "headless date picker validates ISO dates, tracks graphical mode, and emits control changed") {
  headless::reset();
  REQUIRE(ps_ui_init("DatePickerTest"));
  const uint64_t win = ps_ui_window_create("Calendar", 640, 480);
  const uint64_t stack = ps_ui_vstack_create(win, 8, 12);
  REQUIRE(win != 0);
  REQUIRE(stack != 0);

  // Valid initial leap-year date and graphical=true.
  const uint64_t graphical = ps_ui_date_picker_create(stack, "2024-02-29", true);
  REQUIRE(graphical != 0);
  CHECK(std::string(ps_ui_date_picker_get_date(graphical)) == "2024-02-29");
  CHECK(headless::datePickerDate(graphical) == "2024-02-29");
  CHECK(headless::datePickerGraphical(graphical));

  // Unparented compact picker with invalid/empty initial dates defaults to ps_ui_today() ("2000-01-01").
  const uint64_t compactEmpty = ps_ui_date_picker_create(0, "", false);
  const uint64_t compactInvalid = ps_ui_date_picker_create(0, "2025-02-29", false);
  REQUIRE(compactEmpty != 0);
  REQUIRE(compactInvalid != 0);
  CHECK(std::string(ps_ui_date_picker_get_date(compactEmpty)) == "2000-01-01");
  CHECK(std::string(ps_ui_date_picker_get_date(compactInvalid)) == "2000-01-01");
  CHECK_FALSE(headless::datePickerGraphical(compactEmpty));
  CHECK(ps_ui_container_add(stack, compactEmpty));
  CHECK(ps_ui_container_add(stack, compactInvalid));

  // Strict YYYY-MM-DD validation on set_date: invalid inputs fail and preserve prior date.
  CHECK(ps_ui_date_picker_set_date(graphical, "2000-02-29"));
  CHECK(std::string(ps_ui_date_picker_get_date(graphical)) == "2000-02-29");
  for (const char *badDate : {
           "",
           "2025-02-29",
           "1900-02-29",
           "2024-04-31",
           "2024-00-10",
           "2024-13-01",
           "2024-01-00",
           "0000-01-01",
           "2024-2-29",
           "2024/02/29",
           "2024-02-29T12:00",
       }) {
    CHECK_FALSE(ps_ui_date_picker_set_date(graphical, badDate));
    CHECK(std::string(ps_ui_date_picker_get_date(graphical)) == "2000-02-29");
  }
  CHECK_FALSE(ps_ui_date_picker_set_date(graphical, nullptr));
  CHECK(std::string(ps_ui_date_picker_get_date(graphical)) == "2000-02-29");

  // Widget enablement, visibility and tooltip work on date picker handles.
  CHECK(ps_ui_widget_set_enabled(graphical, false));
  CHECK_FALSE(headless::widgetEnabled(graphical));
  CHECK(ps_ui_widget_set_enabled(graphical, true));
  CHECK(headless::widgetEnabled(graphical));
  CHECK(ps_ui_widget_set_visible(graphical, false));
  CHECK_FALSE(headless::widgetVisible(graphical));
  CHECK(ps_ui_widget_set_tooltip(graphical, "Select due date"));
  CHECK(headless::widgetTooltip(graphical) == "Select due date");

  // Programmatic set_date produces NO event; user selection emits PS_UI_EVENT_CONTROL_CHANGED.
  headless::pushDatePickerChange(graphical, "2026-12-15");
  headless::pushDatePickerChange(graphical, "2025-02-29"); // invalid user action skipped safely
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_CONTROL_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == graphical);
  CHECK(std::string(ps_ui_date_picker_get_date(graphical)) == "2026-12-15");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  ps_ui_quit();
}

TEST_CASE("stdlib DatePicker wrapper and App.datePicker read, update and dispatch controlChanged") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_date_picker_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibDatePicker")}
  [Window] win{app.window("Calendar", 480i32, 360i32)}
  [VStack] stack{app.vStack(win.handle, 8i32, 12i32)}
  [DatePicker] picker{app.datePicker(stack.handle, stringFrom("2024-02-29"), true)}
  [i32 mut] score{0i32}
  if(picker.date().equalsText("2024-02-29")) {
    score = score + 1i32
  }
  if(picker.setDate(stringFrom("2025-03-10"))) {
    score = score + 10i32
  }
  if(!picker.setDate(stringFrom("2025-02-29"))) {
    score = score + 100i32
  }
  if(picker.widget().setEnabled(true) && picker.widget().setVisible(true)) {
    score = score + 1000i32
  }
  [mut bool] running{true}
  while(running) {
    pick(app.waitEvent()) {
      command(id) {
      }
      windowCloseRequested(w) {
        running = false
      }
      textChanged(w) {
      }
      controlChanged(widget) {
        if(widget.handle == picker.handle && picker.date().equalsText("2026-07-04")) {
          score = score + 10000i32
        }
      }
      openFile(request) {
      }
      quitRequested {
        running = false
      }
    }
  }
  app.quit()
  return(score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=win, 2=stack, 3=picker
  headless::pushDatePickerChange(3, "2026-07-04");
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 11111);
}

TEST_CASE("stdlib wrappers and AppHandlers dispatch PS_UI_EVENT_PROGRESS and cancellation") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_progress_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[struct]
ProgressState() {
  [i32 mut] score{0i32}

  [mut effects(heap_alloc)]
  onProgress([ProgressEvent] ev) {
    if(ev.opId == 77u64 && ev.stepIndex == 3i32 && ev.percent == 80i32 &&
       ev.detail.equalsText("Building") && ev.done && ev.ok) {
      this.score = this.score + 100i32
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibProgress")}
  [AppHandlers<ProgressState> mut] handlers{AppHandlers<ProgressState>{[state] ProgressState{}}}
  handlers.onProgress([]([Reference<ProgressState>] s, [ProgressEvent] ev) { s.onProgress(ev) })
  if(app.resetProgressCancel(77u64) && !app.isProgressCancelled(77u64)) {
    handlers.state.score = handlers.state.score + 1i32
  }
  if(app.requestProgressCancel(77u64) && app.isProgressCancelled(77u64)) {
    handlers.state.score = handlers.state.score + 10i32
  }
  if(app.resetProgressCancel(77u64) && !app.isProgressCancelled(77u64)) {
    handlers.state.score = handlers.state.score + 1000i32
  }
  app.postProgress(77u64, 3i32, 80i32, stringFrom("Building"), true, true)
  app.run(handlers)
  return(handlers.state.score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1111);
}

TEST_CASE("headless text view editable toggle, embedded text view and folder tree, and root/toolbar swapping") {
  headless::reset();
  REQUIRE(ps_ui_init("EmbedAndSwap"));
  const uint64_t win = ps_ui_window_create("IDE", 1100, 720);
  const uint64_t otherWin = ps_ui_window_create("Other", 640, 480);
  REQUIRE(win != 0);
  REQUIRE(otherWin != 0);

  // 1. Read-only / editable toggle on TextView.
  const uint64_t diffView = ps_ui_text_view_create();
  const uint64_t editView = ps_ui_text_view_create();
  REQUIRE(diffView != 0);
  REQUIRE(editView != 0);
  CHECK(ps_ui_text_view_is_editable(diffView));
  CHECK(ps_ui_text_view_set_text(diffView, "--- a/main.prime\n+++ b/main.prime\n+return(0i32)\n"));
  CHECK(ps_ui_text_view_set_editable(diffView, false));
  CHECK_FALSE(ps_ui_text_view_is_editable(diffView));
  CHECK_FALSE(ps_ui_text_view_is_modified(diffView));
  // Styling and programmatic updates still work on a read-only view without producing events.
  CHECK(ps_ui_text_view_add_style(diffView, 0, 3, 0x22D3EE, PS_UI_STYLE_BOLD));
  CHECK_FALSE(ps_ui_text_view_replace_range(diffView, 1, 1, 1, 2, "X"));
  CHECK_FALSE(ps_ui_text_view_markdown_edit(diffView, PS_UI_MARKDOWN_BOLD, 0, 0));

  // Re-enabling editability restores user editing.
  CHECK(ps_ui_text_view_set_editable(editView, false));
  CHECK_FALSE(ps_ui_text_view_is_editable(editView));
  CHECK(ps_ui_text_view_set_editable(editView, true));
  CHECK(ps_ui_text_view_is_editable(editView));
  CHECK(ps_ui_text_view_set_text(editView, "hello\n"));
  CHECK(ps_ui_text_view_highlight(editView, "main.prime"));

  // 2. Embed TextView and FolderTree inside PaneSplit / Pane / VStack via ps_ui_container_add.
  const uint64_t splitA = ps_ui_pane_split_create(0, true);
  const uint64_t paneA1 = ps_ui_pane_split_add_pane(splitA, 220, 260, 260, true);
  const uint64_t paneA2 = ps_ui_pane_split_add_pane(splitA, 320, 500, 250, false);
  const uint64_t vstackA = ps_ui_vstack_create(paneA2, 0, 0);
  const uint64_t headerA = ps_ui_hstack_create(vstackA, 8, 8);
  const uint64_t headerLbl = ps_ui_label_create("Diff");
  const uint64_t dividerA = ps_ui_divider_create(vstackA, false);
  REQUIRE(ps_ui_container_add(headerA, headerLbl));
  REQUIRE(dividerA != 0);
  CHECK(ps_ui_container_add(vstackA, diffView));
  CHECK_FALSE(ps_ui_container_add(paneA1, diffView));
  CHECK_FALSE(ps_ui_window_set_content(win, diffView));

  const uint64_t tree = ps_ui_tree_create();
  REQUIRE(tree != 0);
  CHECK(ps_ui_container_add(paneA1, tree));
  CHECK_FALSE(ps_ui_container_add(paneA2, tree));

  const std::vector<std::string> expectedOutlineA{
      "panesplit [vertical]",
      "  pane min=220 ideal=260 [vibrant]",
      "    foldertree",
      "  pane min=320 ideal=500",
      "    vstack spacing=0 padding=0",
      "      hstack spacing=8 padding=8",
      "        label \"Diff\"",
      "      divider [horizontal]",
      "      textview [readonly]",
  };
  CHECK(headless::controlOutline(splitA) == expectedOutlineA);

  const uint64_t splitB = ps_ui_pane_split_create(0, true);
  const uint64_t paneB = ps_ui_pane_split_add_pane(splitB, 300, 600, 250, false);
  const uint64_t editBtn = ps_ui_button_create("Save");
  const uint64_t vstackB = ps_ui_vstack_create(paneB, 4, 4);
  REQUIRE(ps_ui_container_add(vstackB, editBtn));
  CHECK(ps_ui_container_add(vstackB, editView));

  // 3. Swap root content splitA -> splitB -> splitA and toolbars tbA -> tbB -> tbA cleanly.
  const uint64_t tbA = ps_ui_toolbar_create();
  CHECK(ps_ui_toolbar_add_segments(tbA, "Dashboard|Changes|Files", 100));
  const uint64_t tbB = ps_ui_toolbar_create();
  CHECK(ps_ui_toolbar_add_button(tbB, "Stage All", "plus", 201));

  CHECK(ps_ui_window_set_content(win, splitA));
  CHECK(ps_ui_window_content(win) == splitA);
  CHECK_FALSE(ps_ui_window_set_content(otherWin, splitA));
  CHECK(ps_ui_window_set_toolbar(win, tbA));
  CHECK(ps_ui_window_toolbar_select(win, 101));
  CHECK(headless::toolbarOutline(win) == std::vector<std::string>{"segments Dashboard|Changes|Files #100 [selected 1]"});

  CHECK(ps_ui_window_set_content(win, splitB));
  CHECK(ps_ui_window_content(win) == splitB);
  CHECK(ps_ui_window_set_toolbar(win, tbB));
  CHECK(headless::toolbarOutline(win) == std::vector<std::string>{"button Stage All [plus] #201"});

  // While splitB is active, typing into editView emits PS_UI_EVENT_TEXT_CHANGED with win,
  // while typing into read-only diffView is ignored.
  headless::pushTypeText(diffView, "nope");
  headless::pushTypeText(editView, "world");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == editView);
  CHECK(std::string(ps_ui_text_view_get_text(editView)) == "hello\nworld");
  CHECK(std::string(ps_ui_text_view_get_text(diffView)) == "--- a/main.prime\n+++ b/main.prime\n+return(0i32)\n");

  // Swap back to splitA and tbA: lossless and accepted without "already held" errors.
  CHECK(ps_ui_window_set_content(win, splitA));
  CHECK(ps_ui_window_content(win) == splitA);
  CHECK(ps_ui_window_set_toolbar(win, tbA));
  CHECK(headless::controlOutline(splitA) == expectedOutlineA);
  CHECK(headless::toolbarOutline(win) == std::vector<std::string>{"segments Dashboard|Changes|Files #100"});

  ps_ui_quit();
}

TEST_CASE("stdlib wrappers exercise TextView.setEditable, embedded TextView/FolderTree, and root/toolbar swaps") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_embed_swap_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibEmbedSwap")}
  [Window] win{app.window("Workspace", 1000i32, 680i32)}

  [PaneSplit] splitA{app.paneSplit(0u64, true)}
  [Pane] leftA{splitA.addPane(200i32, 240i32, 260i32, true)}
  [Pane] rightA{splitA.addPane(320i32, 500i32, 250i32, false)}
  [FolderTree] tree{app.folderTree()}
  [TextView] diffTv{app.textView()}
  diffTv.setText(stringFrom("+added\n"))
  diffTv.setEditable(false)

  [PaneSplit] splitB{app.paneSplit(0u64, true)}
  [Pane] onlyB{splitB.addPane(320i32, 600i32, 250i32, false)}
  [VStack] stackB{app.vStack(onlyB.handle, 4i32, 4i32)}
  [TextView] codeTv{app.textView()}
  codeTv.setText(stringFrom("fn() {}\n"))

  [Toolbar] tbA{app.toolbar()}
  tbA.button("Diff", "doc.text", 1i32)
  [Toolbar] tbB{app.toolbar()}
  tbB.button("Edit", "pencil", 2i32)

  [i32 mut] score{0i32}
  if(!diffTv.isEditable() && codeTv.isEditable()) {
    score = score + 1i32
  }
  if(leftA.add(tree.widget()) && rightA.add(diffTv.widget()) && stackB.add(codeTv.widget())) {
    score = score + 10i32
  }
  if(win.setContentWidget(splitA.widget()) && win.setToolbar(tbA) &&
     win.setContentWidget(splitB.widget()) && win.setToolbar(tbB) &&
     win.setContentWidget(splitA.widget()) && win.setToolbar(tbA)) {
    score = score + 100i32
  }
  app.quit()
  return(score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 111);
}

TEST_CASE("headless tab bar, slot swapping, and text view destruction preserve per-tab editor state") {
  headless::reset();
  REQUIRE(ps_ui_init("MultiTabEditor"));
  const uint64_t win = ps_ui_window_create("PrimeCode", 1200, 800);
  const uint64_t editorStack = ps_ui_vstack_create(win, 0, 0);
  const uint64_t tabBar = ps_ui_tab_bar_create(editorStack);
  const uint64_t slot = ps_ui_slot_create(editorStack);
  REQUIRE(win != 0);
  REQUIRE(editorStack != 0);
  REQUIRE(tabBar != 0);
  REQUIRE(slot != 0);

  // Configure tabs and context menu.
  CHECK(ps_ui_tab_bar_set_context_menu(
      tabBar, "close\tClose\x1F" "close_others\tClose Others\x1F" "copy_path\tCopy Path"));
  CHECK(ps_ui_tab_bar_add_tab(tabBar, "src/main.prime", "main.prime", "src/main.prime", false));
  CHECK(ps_ui_tab_bar_add_tab(tabBar, "src/ui.prime", "ui.prime", "src/ui.prime", false));
  CHECK(headless::tabBarTabCount(tabBar) == 2);
  CHECK(ps_ui_tab_bar_set_selected_id(tabBar, "src/main.prime"));
  CHECK(std::string(ps_ui_tab_bar_selected_id(tabBar)) == "src/main.prime");
  CHECK(headless::tabBarSelectedId(tabBar) == "src/main.prime");
  CHECK_FALSE(headless::tabBarTabDirty(tabBar, "src/main.prime"));

  // Create two TextViews for the two tabs, plus an empty-state label.
  const uint64_t tvMain = ps_ui_text_view_create();
  const uint64_t tvUi = ps_ui_text_view_create();
  const uint64_t emptyLabel = ps_ui_label_create("Open a file from the sidebar");
  REQUIRE(tvMain != 0);
  REQUIRE(tvUi != 0);
  REQUIRE(emptyLabel != 0);

  CHECK(ps_ui_text_view_set_text(tvMain, "main() {\n  return(0i32)\n}\n"));
  CHECK(ps_ui_text_view_set_text(tvUi, "render() {\n}\n"));
  CHECK(ps_ui_text_view_set_first_line(tvMain, 2));
  CHECK_FALSE(ps_ui_text_view_is_modified(tvMain));
  CHECK_FALSE(ps_ui_text_view_is_modified(tvUi));

  // Mount tvMain in slot and simulate user editing tvMain.
  CHECK(ps_ui_slot_set_content(slot, tvMain));
  CHECK(headless::slotContent(slot) == tvMain);
  headless::pushTypeText(tvMain, "// edited\n");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tvMain);
  CHECK(ps_ui_text_view_is_modified(tvMain));
  CHECK_FALSE(ps_ui_text_view_is_modified(tvUi));
  CHECK(ps_ui_tab_bar_set_tab_dirty(tabBar, "src/main.prime", true));
  CHECK(headless::tabBarTabDirty(tabBar, "src/main.prime"));

  // User clicks second tab -> PS_UI_EVENT_TAB_SELECTED; program swaps slot to tvUi.
  headless::pushTabSelect(tabBar, "src/ui.prime");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TAB_SELECTED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tabBar);
  CHECK(std::string(ps_ui_event_text()) == "src/ui.prime");
  CHECK(std::string(ps_ui_tab_bar_selected_id(tabBar)) == "src/ui.prime");

  CHECK(ps_ui_slot_set_content(slot, tvUi));
  CHECK(headless::slotContent(slot) == tvUi);
  // Calling set_content again with the same child is a safe no-op.
  CHECK(ps_ui_slot_set_content(slot, tvUi));

  // Background tvMain preserves its edited text, modified flag, and scroll position!
  CHECK(std::string(ps_ui_text_view_get_text(tvMain)) == "main() {\n  return(0i32)\n}\n// edited\n");
  CHECK(ps_ui_text_view_is_modified(tvMain));
  CHECK(ps_ui_text_view_first_line(tvMain) == 2);
  CHECK(std::string(ps_ui_text_view_get_text(tvUi)) == "render() {\n}\n");
  CHECK_FALSE(ps_ui_text_view_is_modified(tvUi));

  const std::vector<std::string> expectedOutline{
      "vstack spacing=0 padding=0",
      "  tabbar tabs=2 selected=\"src/ui.prime\"",
      "  slot",
      "    textview",
  };
  CHECK(headless::controlOutline(editorStack) == expectedOutline);

  // User triggers context menu and close button on tabs.
  headless::pushTabContextMenu(tabBar, "src/main.prime", "copy_path");
  headless::pushTabContextMenu(tabBar, "src/main.prime", "unknown_action"); // skipped safely
  headless::pushTabCloseRequest(tabBar, "src/ui.prime");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TAB_CONTEXT_MENU);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tabBar);
  CHECK(std::string(ps_ui_event_text()) == "src/main.prime\x1F" "copy_path");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TAB_CLOSE_REQUESTED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tabBar);
  CHECK(std::string(ps_ui_event_text()) == "src/ui.prime");
  // Tab close request does NOT automatically remove the tab; program decides and updates bar + slot.
  CHECK(headless::tabBarTabCount(tabBar) == 2);

  // Program closes ui.prime: swaps slot back to tvMain, destroys tvUi, and rebuilds tab bar.
  CHECK(ps_ui_slot_set_content(slot, tvMain));
  CHECK(ps_ui_text_view_destroy(tvUi));
  CHECK_FALSE(ps_ui_text_view_destroy(tvUi));
  CHECK(std::string(ps_ui_text_view_get_text(tvUi)).empty());

  CHECK(ps_ui_tab_bar_clear(tabBar));
  CHECK(headless::tabBarTabCount(tabBar) == 0);
  CHECK(ps_ui_tab_bar_add_tab(tabBar, "src/main.prime", "main.prime", "src/main.prime", true));
  CHECK(ps_ui_tab_bar_set_selected_id(tabBar, "src/main.prime"));

  // tvMain is still intact and dirty; clearing modified and detaching slot works cleanly.
  CHECK(std::string(ps_ui_text_view_get_text(tvMain)) == "main() {\n  return(0i32)\n}\n// edited\n");
  CHECK(ps_ui_text_view_is_modified(tvMain));
  CHECK(ps_ui_text_view_clear_modified(tvMain));
  CHECK_FALSE(ps_ui_text_view_is_modified(tvMain));
  CHECK(ps_ui_tab_bar_set_tab_dirty(tabBar, "src/main.prime", false));
  CHECK_FALSE(headless::tabBarTabDirty(tabBar, "src/main.prime"));

  // Detach with 0, mount empty placeholder, then destroy tvMain.
  CHECK(ps_ui_slot_set_content(slot, 0));
  CHECK(headless::slotContent(slot) == 0);
  CHECK(ps_ui_slot_set_content(slot, emptyLabel));
  CHECK(headless::slotContent(slot) == emptyLabel);
  CHECK(ps_ui_text_view_destroy(tvMain));

  ps_ui_quit();
}

TEST_CASE("stdlib TabBar, Slot, TextView.destroy, and AppHandlers dispatch multi-tab IDE events") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_tabs_slot_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[struct]
IdeState() {
  [TabBar] bar{TabBar{}}
  [Slot] slot{Slot{}}
  [TextView] tvA{TextView{}}
  [TextView] tvB{TextView{}}
  [i32 mut] score{0i32}

  [mut effects(heap_alloc)]
  onSelect([TabEvent] ev) {
    if(ev.tabId.equalsText("b.prime")) {
      if(this.bar.setSelectedId(ev.tabId) && this.slot.setContent(this.tvB.widget())) {
        this.score = this.score + 10i32
      }
    }
  }

  [mut effects(heap_alloc)]
  onCtx([TabContextMenuEvent] ev) {
    if(ev.tabId.equalsText("a.prime") && ev.actionId.equalsText("save")) {
      if(this.tvA.clearModified() && this.bar.setTabDirty(stringFrom("a.prime"), false)) {
        this.score = this.score + 100i32
      }
    }
  }

  [mut effects(heap_alloc)]
  onClose([TabEvent] ev) {
    if(ev.tabId.equalsText("b.prime")) {
      if(this.slot.setContent(this.tvA.widget()) && this.tvB.destroy() && this.bar.clear() &&
         this.bar.addTab(stringFrom("a.prime"), stringFrom("a.prime"), stringFrom("src/a.prime"), false) &&
         this.bar.setSelectedId(stringFrom("a.prime"))) {
        this.score = this.score + 1000i32
      }
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibMultiTab")}
  [Window] win{app.window("IDE", 960i32, 640i32)}
  [VStack] root{app.vStack(win.handle, 0i32, 0i32)}
  [TabBar] bar{app.tabBar(root.handle)}
  [Slot] slot{app.slot(root.handle)}
  [TextView] tvA{app.textView()}
  [TextView] tvB{app.textView()}
  tvA.setText(stringFrom("alpha"))
  tvB.setText(stringFrom("beta"))

  bar.setContextMenu(stringFrom("save\tSave Tab"))
  bar.addTab(stringFrom("a.prime"), stringFrom("a.prime"), stringFrom("src/a.prime"), true)
  bar.addTab(stringFrom("b.prime"), stringFrom("b.prime"), stringFrom("src/b.prime"), false)
  bar.setSelectedId(stringFrom("a.prime"))
  slot.setContent(tvA.widget())

  [i32 mut] initScore{0i32}
  if(bar.selectedId().equalsText("a.prime")) {
    initScore = 1i32
  }

  [AppHandlers<IdeState> mut] handlers{AppHandlers<IdeState>{[state] IdeState{
    [bar] bar, [slot] slot, [tvA] tvA, [tvB] tvB, [score] initScore}}}
  handlers.onTabSelect([]([Reference<IdeState>] s, [TabEvent] ev) { s.onSelect(ev) })
  handlers.onTabContextMenu([]([Reference<IdeState>] s, [TabContextMenuEvent] ev) { s.onCtx(ev) })
  handlers.onTabCloseRequest([]([Reference<IdeState>] s, [TabEvent] ev) { s.onClose(ev) })
  app.run(handlers)
  return(handlers.state.score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=win, 2=root, 3=bar, 4=slot, 5=tvA, 6=tvB
  headless::pushTabSelect(3, "b.prime");
  headless::pushTabContextMenu(3, "a.prime", "save");
  headless::pushTabCloseRequest(3, "b.prime");
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1111);
}

TEST_CASE("headless integrated terminal, collapsible PaneSplit pane, and ps_ui_widget_focus") {
  headless::reset();
  REQUIRE(ps_ui_init("IntegratedTerminal"));
  const uint64_t win = ps_ui_window_create("PrimeCode", 1200, 800);
  const uint64_t vsplit = ps_ui_pane_split_create(win, false);
  const uint64_t editorPane = ps_ui_pane_split_add_pane(vsplit, 240, 560, 240, false);
  const uint64_t termPane = ps_ui_pane_split_add_pane(vsplit, 140, 220, 260, false);
  const uint64_t editorSlot = ps_ui_slot_create(editorPane);
  const uint64_t tv = ps_ui_text_view_create();
  const uint64_t term = ps_ui_terminal_create(termPane);
  REQUIRE(win != 0);
  REQUIRE(editorSlot != 0);
  REQUIRE(tv != 0);
  REQUIRE(term != 0);
  REQUIRE(ps_ui_slot_set_content(editorSlot, tv));

  // Terminal pane starts hidden; editor gets focus.
  CHECK(ps_ui_widget_set_visible(termPane, false));
  CHECK_FALSE(headless::widgetVisible(termPane));
  CHECK(ps_ui_widget_focus(editorSlot));
  CHECK(headless::focusedWidget() == tv);

  // Toggle terminal visible (Ctrl+`): show pane, start shell, focus terminal.
  CHECK(ps_ui_widget_set_visible(termPane, true));
  CHECK(headless::widgetVisible(termPane));
  CHECK(ps_ui_terminal_start(term, "/bin/zsh", "/workspace/demo", "BUILD_TYPE=Release\x1F" "CC=clang"));
  CHECK(ps_ui_terminal_is_running(term));
  CHECK(headless::terminalShell(term) == "/bin/zsh");
  CHECK(headless::terminalWorkingFolder(term) == "/workspace/demo");
  CHECK(headless::terminalEnvironment(term) == "BUILD_TYPE=Release\x1F" "CC=clang");
  CHECK(ps_ui_widget_focus(term));
  CHECK(headless::focusedWidget() == term);

  const std::vector<std::string> expectedOutline{
      "panesplit [horizontal]",
      "  pane min=240 ideal=560",
      "    slot",
      "      textview",
      "  pane min=140 ideal=220",
      "    terminal [running]",
  };
  CHECK(headless::controlOutline(vsplit) == expectedOutline);

  // Feed real zsh OSC 7 + ANSI color build output and verify VT100 parsing through ps_ui_terminal_get_text.
  headless::feedTerminalOutput(
      term,
      "\x1b]7;file://mac/workspace/demo\x07\x1b[1;32mdemo %\x1b[0m ninja\r\n"
      "[1/2] Building...\r[2/2] \x1b[38;2;56;189;248mLinking primec\x1b[0m\r\ndemo % ");
  CHECK(std::string(ps_ui_terminal_get_text(term)) == "demo % ninja\n[2/2] Linking primec\ndemo %");

  CHECK(ps_ui_terminal_write(term, "./primec --version\r"));
  CHECK(headless::terminalInput(term) == "./primec --version\r");

  // Clear while running preserves active prompt line at top of terminal.
  CHECK(ps_ui_terminal_clear(term));
  CHECK(std::string(ps_ui_terminal_get_text(term)) == "demo %");

  // Queue async output + exit code 0 -> PS_UI_EVENT_TERMINAL_EXIT (31).
  headless::pushTerminalOutput(term, "exit\r\nlogout\r\n");
  headless::pushTerminalExit(term, 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TERMINAL_EXIT);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == term);
  CHECK(ps_ui_event_command() == 0);
  CHECK_FALSE(ps_ui_terminal_is_running(term));
  CHECK(std::string(ps_ui_terminal_get_text(term)) == "demo % exit\nlogout");

  // Stopping a restarted terminal suppresses any queued exit event (matching ps_ui_process_stop semantics).
  CHECK(ps_ui_terminal_start(term, "", "", ""));
  CHECK(ps_ui_terminal_is_running(term));
  headless::pushTerminalExit(term, 130);
  CHECK(ps_ui_terminal_stop(term));
  CHECK_FALSE(ps_ui_terminal_is_running(term));
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  // Structured argv start via ps_ui_terminal_start_ex + automatic VT query replies.
  CHECK(ps_ui_terminal_start_ex(
      term,
      "/opt/homebrew/bin/bash",
      "-c\x1F" "exec codex resume \"$2\"\x1F" "_\x1F" "/workspace/demo\x1F" "sess-42",
      "/workspace/demo",
      "CODEX_ENV=1\x1F" "RUST_BACKTRACE=0"));
  CHECK(ps_ui_terminal_is_running(term));
  CHECK(headless::terminalShell(term) == "/opt/homebrew/bin/bash");
  CHECK(headless::terminalArguments(term) ==
        "-c\x1F" "exec codex resume \"$2\"\x1F" "_\x1F" "/workspace/demo\x1F" "sess-42");
  CHECK(headless::terminalWorkingFolder(term) == "/workspace/demo");
  CHECK(headless::terminalEnvironment(term) == "CODEX_ENV=1\x1F" "RUST_BACKTRACE=0");
  headless::feedTerminalOutput(term, "\x1b[3;7H\x1b[6n\x1b]11;?\x07");
  CHECK(headless::terminalInput(term) == "\x1b[3;7R\x1b]11;rgb:1414/1616/1b1b\x07");
  CHECK(ps_ui_terminal_stop(term));

  // Hide terminal pane and move focus back to editor TextView; destroy terminal cleanly.
  CHECK(ps_ui_widget_set_visible(termPane, false));
  CHECK(ps_ui_widget_focus(tv));
  CHECK(headless::focusedWidget() == tv);
  CHECK(ps_ui_terminal_destroy(term));
  ps_ui_quit();
}

TEST_CASE("stdlib Terminal, Widget.focus, Pane visibility, and AppHandlers.onTerminalExit") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_terminal_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[struct]
TermIdeState() {
  [Pane] termPane{Pane{}}
  [TextView] editor{TextView{}}
  [Terminal] term{Terminal{}}
  [i32 mut] score{0i32}

  [mut effects(heap_alloc)]
  onExit([TerminalExitEvent] ev) {
    if(ev.terminal == this.term.handle && ev.status == 42i32 && !this.term.isRunning()) {
      if(this.term.text().equalsText("$ make\nDone") &&
         this.termPane.widget().setVisible(false) &&
         this.editor.focus() &&
         this.term.destroy()) {
        this.score = this.score + 1000i32
      }
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibTerminal")}
  [Window] win{app.window("IDE", 1000i32, 700i32)}
  [PaneSplit] split{app.paneSplit(win.handle, false)}
  [Pane] topPane{split.addPane(200i32, 480i32, 240i32, false)}
  [Pane] bottomPane{split.addPane(120i32, 220i32, 260i32, false)}
  [Slot] slot{app.slot(topPane.handle)}
  [TextView] tv{app.textView()}
  slot.setContent(tv.widget())
  [Terminal] term{app.terminal(bottomPane.handle)}

  [i32 mut] score{0i32}
  if(bottomPane.widget().setVisible(false) && slot.widget().focus()) {
    score = score + 1i32
  }
  [String mut] codexArgs{stringFrom("resume")}
  codexArgs.pushByte(31u8)
  codexArgs.append("sess-1")
  if(bottomPane.widget().setVisible(true) &&
     term.start(stringFrom(""), stringFrom("/proj"), stringFrom("TERM_TEST=1")) &&
     term.startEx(stringFrom("codex"), codexArgs, stringFrom("/proj"), stringFrom("TERM_TEST=1")) &&
     term.isRunning() &&
     term.focus()) {
    score = score + 10i32
  }
  if(term.write(stringFrom("make\r"))) {
    score = score + 100i32
  }

  [AppHandlers<TermIdeState> mut] handlers{AppHandlers<TermIdeState>{[state] TermIdeState{
    [termPane] bottomPane, [editor] tv, [term] term, [score] score}}}
  handlers.onTerminalExit([]([Reference<TermIdeState>] s, [TerminalExitEvent] ev) { s.onExit(ev) })
  app.run(handlers)
  return(handlers.state.score)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=win, 2=split, 3=topPane, 4=bottomPane, 5=slot, 6=tv, 7=term
  headless::pushTerminalOutput(7, "\x1b]7;file://mac/proj\x07\x1b[32m$ \x1b[0mmake\r\nDone\r\n");
  headless::pushTerminalExit(7, 42);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1111);
  CHECK(headless::focusedWidget() == 6);
  CHECK_FALSE(headless::widgetVisible(4));
}

TEST_CASE("terminal link clicks, terminal idle telemetry, coalesced timer, and TextView find/replace/selection") {
  headless::reset();
  REQUIRE(ps_ui_init("StudioPrimitives"));

  const uint64_t win = ps_ui_window_create("Studio", 1100, 760);
  const uint64_t split = ps_ui_pane_split_create(win, false);
  const uint64_t editorPane = ps_ui_pane_split_add_pane(split, 240, 500, 240, false);
  const uint64_t termPane = ps_ui_pane_split_add_pane(split, 140, 240, 260, false);
  const uint64_t slot = ps_ui_slot_create(editorPane);
  const uint64_t tv = ps_ui_text_view_create();
  const uint64_t term = ps_ui_terminal_create(termPane);
  REQUIRE(ps_ui_slot_set_content(slot, tv));

  // 1. TextView selection inspection: empty caret, single-line, trailing '\n' (reports line K), and multi-line (K+1).
  const std::string doc = "alpha Foo\nbeta foo\ngamma FOO\ndelta";
  REQUIRE(ps_ui_text_view_set_text(tv, doc.c_str()));
  CHECK(std::string(ps_ui_text_view_selected_text(tv)).empty());
  CHECK(ps_ui_text_view_cursor_line(tv) == 1);
  CHECK(ps_ui_text_view_selection_end_line(tv) == 1);

  // Select "alpha Foo\n" (ends right after line 1's '\n' at byte 10) -> reports line 1 (K).
  headless::pushSelectText(tv, 0, 10);
  headless::pushQuit();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "alpha Foo\n");
  CHECK(ps_ui_text_view_cursor_line(tv) == 1);
  CHECK(ps_ui_text_view_selection_end_line(tv) == 1);

  // Select "alpha Foo\nb" (includes first char of line 2 at byte 11) -> reports line 2 (K+1).
  headless::pushSelectText(tv, 0, 11);
  headless::pushQuit();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "alpha Foo\nb");
  CHECK(ps_ui_text_view_cursor_line(tv) == 1);
  CHECK(ps_ui_text_view_selection_end_line(tv) == 2);

  // 2. Forward/backward case-sensitive & case-insensitive find with/without wrap.
  headless::pushSelectText(tv, 0, 0);
  headless::pushQuit();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);

  CHECK(ps_ui_text_view_find(tv, "foo", true, true, false) == 2);
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "foo");
  CHECK(ps_ui_text_view_find(tv, "foo", true, true, false) == 0); // only one lowercase "foo"
  CHECK(ps_ui_text_view_find(tv, "foo", true, false, false) == 3); // finds "FOO" on line 3
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "FOO");
  CHECK(ps_ui_text_view_find(tv, "foo", true, false, false) == 0); // no wrap -> 0
  CHECK(ps_ui_text_view_find(tv, "foo", true, false, true) == 1);  // wraps to "Foo" on line 1
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "Foo");
  CHECK(ps_ui_text_view_find(tv, "foo", false, false, true) == 3); // backward wraps to "FOO" on line 3
  CHECK(ps_ui_text_view_find(tv, "foo", false, false, false) == 2); // backward to "foo" on line 2
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));

  // 3. Single replace (non-matching selection selects first match & returns 0; matching replaces + selects next & returns 1).
  headless::pushSelectText(tv, 0, 5); // "alpha" does not match "foo"
  headless::pushQuit();
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(ps_ui_text_view_replace_text(tv, "foo", "BAR", false, false) == 0);
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "Foo");
  CHECK_FALSE(ps_ui_text_view_is_modified(tv));

  // Now selection matches "Foo" -> replaces with "BAR", emits TEXT_CHANGED, and selects next match "foo" on line 2.
  CHECK(ps_ui_text_view_replace_text(tv, "foo", "BAR", false, false) == 1);
  CHECK(ps_ui_text_view_is_modified(tv));
  CHECK(std::string(ps_ui_text_view_selected_text(tv)) == "foo");
  CHECK(ps_ui_text_view_cursor_line(tv) == 2);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == tv);

  // 4. Replace All replaces remaining 2 matches ("foo" and "FOO") as one edit and emits one TEXT_CHANGED.
  CHECK(ps_ui_text_view_replace_text(tv, "foo", "baz", false, true) == 2);
  CHECK(std::string(ps_ui_text_view_get_text(tv)) == "alpha BAR\nbeta baz\ngamma baz\ndelta");
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TEXT_CHANGED);
  CHECK(ps_ui_event_widget() == tv);
  CHECK(ps_ui_text_view_replace_text(tv, "nonexistent", "x", true, true) == 0);

  // 5. Terminal Command-click file:line:col link extraction from TerminalScreen cells + PS_UI_EVENT_TERMINAL_LINK_CLICKED (32).
  REQUIRE(ps_ui_terminal_start(term, "/bin/zsh", "", ""));
  headless::feedTerminalOutput(term, "error: data/graphs.py:88:12: invalid leaf\r\n");
  CHECK_FALSE(headless::pushTerminalLinkClickAt(term, 0, 2)); // "error:" is not a file link
  CHECK(headless::pushTerminalLinkClickAt(term, 0, 12));      // "data/graphs.py:88:12"
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TERMINAL_LINK_CLICKED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == term);
  CHECK(std::string(ps_ui_event_text()) == std::string("data/graphs.py\x1F" "88\x1F" "12"));

  ps_ui_quit();
}

TEST_CASE("stdlib AppHandlers.onTerminalLinkClick, Terminal.idleMs, App.setTimerCommand, and TextView find/replace") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_studio_primitives_stdlib.prime", R"(
import /std/text/*
import /std/ui/events/*
import /std/ui/native/*

[struct]
StudioState() {
  [App] app{App{}}
  [TextView] editor{TextView{}}
  [Terminal] term{Terminal{}}
  [i32 mut] ticks{0i32}
  [i32 mut] score{0i32}

  [mut effects(heap_alloc)]
  onTick() {
    this.ticks = this.ticks + 1i32
    if(this.term.idleMs() >= 0i32 && this.ticks >= 2i32) {
      this.app.cancelTimer()
      this.score = this.score + 100i32
    }
  }

  [mut effects(heap_alloc)]
  onLink([TerminalLinkEvent] ev) {
    if(ev.terminal == this.term.handle &&
       ev.path.equalsText("src/ffe_rast.cpp") &&
       ev.line == 3i32 &&
       ev.column == 9i32) {
      if(this.editor.gotoLine(ev.line) &&
         this.editor.selectedText().equalsText("gamma target") &&
         this.editor.selectionEndLine() == 3i32) {
        this.score = this.score + 1000i32
      }
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StudioStdlib")}
  [Window] win{app.window("Studio", 1024i32, 720i32)}
  [PaneSplit] split{app.paneSplit(win.handle, false)}
  [Pane] topPane{split.addPane(200i32, 480i32, 240i32, false)}
  [Pane] bottomPane{split.addPane(120i32, 220i32, 260i32, false)}
  [Slot] slot{app.slot(topPane.handle)}
  [TextView] tv{app.textView()}
  slot.setContent(tv.widget())
  tv.setLineNumbers(true)
  tv.setGutterMarks(stringFrom("1,3"))
  tv.setText(stringFrom("alpha target\nbeta\ngamma target"))

  [i32 mut] score{0i32}
  if(tv.find(stringFrom("TARGET"), true, false, true) == 1i32 &&
     tv.selectedText().equalsText("target") &&
     tv.replaceText(stringFrom("target"), stringFrom("hit"), true, false) == 1i32 &&
     tv.selectedText().equalsText("target") &&
     tv.cursorLine() == 3i32) {
    score = score + 10i32
  }

  [Terminal] term{app.terminal(bottomPane.handle)}
  term.start(stringFrom("/bin/sh"), stringFrom(""), stringFrom(""))

  [AppHandlers<StudioState> mut] handlers{AppHandlers<StudioState>{[state] StudioState{
    [app] app, [editor] tv, [term] term, [score] score}}}
  [Command] tickCmd{handlers.command([]([Reference<StudioState>] s, [PointerEvent] ev) { s.onTick() })}
  app.setTimerCommand(25i32, tickCmd)
  handlers.onTerminalLinkClick([]([Reference<StudioState>] s, [TerminalLinkEvent] ev) { s.onLink(ev) })
  app.run(handlers)
  return(handlers.state.score + handlers.state.ticks)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=win, 2=split, 3=topPane, 4=bottomPane, 5=slot, 6=tv, 7=term
  headless::pushTimerTick();
  headless::pushTimerTick();
  headless::pushTimerTick(); // ignored after cancelTimer() on tick 2!
  headless::pushTerminalLinkClick(7, "src/ffe_rast.cpp", 3, 9);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1112);
}

TEST_CASE("hierarchical RichList tree rows, disclosure toggles, and context menu separators") {
  headless::reset();
  REQUIRE(ps_ui_init("HierarchicalRichList"));

  const uint64_t win = ps_ui_window_create("Threads", 1000, 680);
  const uint64_t vstack = ps_ui_vstack_create(win, 6, 8);
  const uint64_t list = ps_ui_rich_list_create(vstack, PS_UI_RICH_LIST_WORKSPACE_2LINE);
  const uint64_t table = ps_ui_table_create(vstack, "Name\x1FState");
  const uint64_t bar = ps_ui_tab_bar_create(vstack);
  REQUIRE(win != 0);
  REQUIRE(list != 0);
  REQUIRE(table != 0);
  REQUIRE(bar != 0);

  // Plain add_item behaves identically to depth=0, hasChildren=false, expanded=false.
  CHECK(ps_ui_rich_list_add_item(list, "flat-0", "Standalone", "main", "/repo", "idle", "#64748B"));
  CHECK(headless::richListItemDepth(list, "flat-0") == 0);
  CHECK_FALSE(headless::richListItemHasChildren(list, "flat-0"));
  CHECK_FALSE(headless::richListItemExpanded(list, "flat-0"));

  // Parent / child / grandchild tree hierarchy + depth clamping to [0, 12].
  CHECK(ps_ui_rich_list_add_tree_item(
      list, "thr-root", -4, true, true, "Coordinator", "swarm", "/src/app", "2 active", "#22D3EE"));
  CHECK(ps_ui_rich_list_add_tree_item(
      list, "thr-child", 1, true, false, "Subagent A", "worker", "/src/app", "running", "#10B981"));
  CHECK(ps_ui_rich_list_add_tree_item(
      list, "thr-grand", 99, false, false, "Verifier", "check", "/src/app", "done", "#A855F7"));

  CHECK(headless::richListItemCount(list) == 4);
  CHECK(headless::richListItemDepth(list, "thr-root") == 0);
  CHECK(headless::richListItemHasChildren(list, "thr-root"));
  CHECK(headless::richListItemExpanded(list, "thr-root"));

  CHECK(headless::richListItemDepth(list, "thr-child") == 1);
  CHECK(headless::richListItemHasChildren(list, "thr-child"));
  CHECK_FALSE(headless::richListItemExpanded(list, "thr-child"));

  CHECK(headless::richListItemDepth(list, "thr-grand") == 12);
  CHECK_FALSE(headless::richListItemHasChildren(list, "thr-grand"));
  CHECK_FALSE(headless::richListItemExpanded(list, "thr-grand"));
  CHECK(headless::richListItemDepth(list, "unknown") == -1);
  CHECK(headless::richListItemDepth(0, "thr-root") == -1);

  // Context menu "-" and "-\t-" separators across RichList, Table, and TabBar.
  CHECK(ps_ui_rich_list_set_context_menu(
      list, "open\tOpen Thread\x1F-\x1F" "fork\tFork Subagent\x1F-\t-\x1F" "archive\tArchive"));
  CHECK(ps_ui_table_set_context_menu(table, "inspect\tInspect\x1F-\x1F" "kill\tTerminate"));
  CHECK(ps_ui_tab_bar_set_context_menu(bar, "pin\tPin Tab\x1F-\t-\x1F" "close\tClose Tab"));
  CHECK(ps_ui_table_add_row(table, "r1", "worker-1\x1Frunning"));
  CHECK(ps_ui_tab_bar_add_tab(bar, "tab-1", "main.prime", "src/main.prime", false));

  CHECK(headless::contextMenuItems(list) ==
        std::vector<std::string>{"open\tOpen Thread", "-", "fork\tFork Subagent", "-", "archive\tArchive"});
  CHECK(headless::contextMenuItems(table) == std::vector<std::string>{"inspect\tInspect", "-", "kill\tTerminate"});
  CHECK(headless::contextMenuItems(bar) == std::vector<std::string>{"pin\tPin Tab", "-", "close\tClose Tab"});

  // Disclosure toggles fire PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED (33) only for expandable rows;
  // separator "-" entries never fire as selectable context menu actions while items around them do.
  headless::pushRichListDisclosure(list, "flat-0");    // hasChildren == false -> skipped
  headless::pushRichListDisclosure(list, "thr-grand"); // hasChildren == false -> skipped
  headless::pushRichListDisclosure(list, "missing");   // unknown -> skipped
  headless::pushRichListDisclosure(list, "thr-root");  // emits 33
  headless::pushRichListDisclosure(list, "thr-child"); // emits 33
  headless::pushTableContextMenu(list, "thr-child", "-");       // separator -> skipped
  headless::pushTableContextMenu(list, "thr-child", "archive"); // after 2 separators -> emits 24
  headless::pushTableContextMenu(table, "r1", "-");             // separator -> skipped
  headless::pushTableContextMenu(table, "r1", "kill");          // after separator -> emits 24
  headless::pushTabContextMenu(bar, "tab-1", "-");              // separator -> skipped
  headless::pushTabContextMenu(bar, "tab-1", "close");          // after separator -> emits 30

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED);
  CHECK(PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED == 33);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == list);
  CHECK(std::string(ps_ui_event_text()) == "thr-root");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_LIST_DISCLOSURE_TOGGLED);
  CHECK(ps_ui_event_window() == win);
  CHECK(ps_ui_event_widget() == list);
  CHECK(std::string(ps_ui_event_text()) == "thr-child");

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_CONTEXT_MENU);
  CHECK(ps_ui_event_widget() == list);
  CHECK(std::string(ps_ui_event_text()) == std::string("thr-child\x1F" "archive"));

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TABLE_CONTEXT_MENU);
  CHECK(ps_ui_event_widget() == table);
  CHECK(std::string(ps_ui_event_text()) == std::string("r1\x1F" "kill"));

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_TAB_CONTEXT_MENU);
  CHECK(ps_ui_event_widget() == bar);
  CHECK(std::string(ps_ui_event_text()) == std::string("tab-1\x1F" "close"));

  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  ps_ui_quit();
}

TEST_CASE("stdlib RichList.addTreeItem, AppHandlers.onListDisclosureToggle, and context menu separators") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_tree_rich_list_stdlib.prime", R"(
import /std/text/*
import /std/ui/native/*

[struct]
TreeListState() {
  [Window] win{Window{}}
  [RichList] list{RichList{}}
  [bool mut] rootExpanded{true}
  [i32 mut] toggles{0i32}
  [i32 mut] menuHits{0i32}

  [mut effects(heap_alloc)]
  rebuild() {
    this.list.clear()
    this.list.addTreeItem(
      stringFrom("root"), 0i32, true, this.rootExpanded,
      stringFrom("Parent Thread"), stringFrom("main"), stringFrom("/src"), stringFrom("2"), stringFrom("#22D3EE"))
    if(this.rootExpanded) {
      this.list.addTreeItem(
        stringFrom("child-1"), 1i32, true, true,
        stringFrom("Child Worker"), stringFrom("sub"), stringFrom("/src"), stringFrom("1"), stringFrom("#10B981"))
      this.list.addTreeItem(
        stringFrom("grand-1"), 2i32, false, false,
        stringFrom("Grandchild Task"), stringFrom("leaf"), stringFrom("/src"), stringFrom("ok"), stringFrom("#A855F7"))
    }
  }

  [mut effects(heap_alloc)]
  onToggle([ListDisclosureEvent] ev) {
    if(ev.list == this.list.handle && ev.window == this.win.handle && ev.itemId.equalsText("root")) {
      this.rootExpanded = !this.rootExpanded
      this.toggles = this.toggles + 1i32
      this.rebuild()
    }
  }

  [mut effects(heap_alloc)]
  onCtx([TableContextMenuEvent] ev) {
    if(ev.table == this.list.handle && ev.rowId.equalsText("root") && ev.itemId.equalsText("delete")) {
      this.menuHits = this.menuHits + 1i32
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibTreeRichList")}
  [Window] win{app.window("Hierarchy", 900i32, 600i32)}
  [VStack] v{app.vStack(win.handle, 4i32, 8i32)}
  [RichList] list{app.richList(v.handle, 0i32)}
  [String mut] menu{stringFrom("open\tOpen")}
  menu.pushByte(31u8)
  menu.append("-")
  menu.pushByte(31u8)
  menu.append("-\t-")
  menu.pushByte(31u8)
  menu.append("delete\tDelete")
  list.setContextMenu(menu)

  [AppHandlers<TreeListState> mut] handlers{AppHandlers<TreeListState>{[state] TreeListState{
    [win] win, [list] list}}}
  handlers.state.rebuild()
  handlers.onListDisclosureToggle([]([Reference<TreeListState>] s, [ListDisclosureEvent] ev) { s.onToggle(ev) })
  handlers.onTableContextMenu([]([Reference<TreeListState>] s, [TableContextMenuEvent] ev) { s.onCtx(ev) })
  app.run(handlers)
  [i32 mut] expandedBit{0i32}
  if(handlers.state.rootExpanded) {
    expandedBit = 1i32
  }
  return(handlers.state.toggles * 100i32 + handlers.state.menuHits * 10i32 + expandedBit)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=win, 2=v, 3=list. Toggle "root" collapsed -> leaves 1 row; context menu "delete" -> menuHits=1.
  headless::pushRichListDisclosure(3, "root");
  headless::pushTableContextMenu(3, "root", "-");
  headless::pushTableContextMenu(3, "root", "delete");
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 110);
  CHECK(headless::richListItemCount(3) == 1);
  CHECK_FALSE(headless::richListItemExpanded(3, "root"));
}

TEST_CASE("stdlib embedded TextView.watchSelection and TextView.setLineAnnotation drive inline blame hints") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_inline_blame_stdlib.prime", R"(
import /std/text/*
import /std/ui/events/*
import /std/ui/native/*

[struct]
BlameState() {
  [TextView] editor{TextView{}}
  [i32 mut] moves{0i32}

  [mut effects(heap_alloc)]
  onMove([String] unused) {
    this.moves = this.moves + 1i32
    [i32] line{this.editor.cursorLine()}
    if(line == 2i32) {
      this.editor.setLineAnnotation(2i32, stringFrom("alice, 3h ago • Add shader core counter"))
    } else {
      if(line == 3i32) {
        this.editor.setLineAnnotation(3i32, stringFrom("bob, yesterday • Wire replay target"))
      } else {
        this.editor.setLineAnnotation(0i32, stringFrom(""))
      }
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("StdlibInlineBlame")}
  [Window] win{app.window("Studio", 960i32, 640i32)}
  [PaneSplit] split{app.paneSplit(win.handle, true)}
  [Pane] editorPane{split.addPane(240i32, 720i32, 240i32, false)}
  [Slot] slot{app.slot(editorPane.handle)}
  [TextView] tv{app.textView()}
  slot.setContent(tv.widget())
  tv.setLineNumbers(true)
  tv.setGutterMarks(stringFrom("2,10"))
  tv.setText(stringFrom("fn main() {\n  let x = 1\n  return x\n}\n"))
  tv.watchSelection(true)
  tv.setLineAnnotation(1i32, stringFrom("uncommitted • Initial draft"))
  tv.setLineAnnotation(1i32, stringFrom("uncommitted • Initial draft"))

  [AppHandlers<BlameState> mut] handlers{AppHandlers<BlameState>{[state] BlameState{[editor] tv}}}
  handlers.onSelectionChange([]([Reference<BlameState>] s, [String] payload) { s.onMove(payload) })
  [Command] clearCmd{handlers.command([]([Reference<BlameState>] s, [PointerEvent] ev) {
    s.editor.watchSelection(false)
    s.editor.setLineAnnotation(0i32, stringFrom(""))
  })}
  app.run(handlers)
  [i32 mut] cleanBit{0i32}
  if(!tv.isModified()) {
    cleanBit = 1i32
  }
  return(handlers.state.moves * 10i32 + cleanBit + clearCmd.id * 0i32)
}
)");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  // First run: move caret to line 2, then line 3, keeping line 3's blame annotation active at exit.
  headless::reset();
  // Handles: 1=win, 2=split, 3=editorPane, 4=slot, 5=tv
  headless::pushSelectText(5, 14, 14); // line 2
  headless::pushSelectText(5, 26, 26); // line 3
  const auto res1 = script.run();
  REQUIRE_MESSAGE(res1.ok, res1.diagnostics);
  CHECK(res1.exitCode == 21);
  CHECK(headless::textViewAnnotationLine(5) == 3);
  CHECK(headless::textViewAnnotationText(5) == "bob, yesterday • Wire replay target");

  // Second run: trigger clearCmd (id 1000000), then move caret after watchSelection(false) -> no extra move, annotation cleared.
  headless::reset();
  headless::pushSelectText(5, 14, 14); // line 2 -> moves = 1
  headless::pushCommand(1000000);      // disables watchSelection & clears annotation
  headless::pushSelectText(5, 26, 26); // ignored because watchSelection(false)
  const auto res2 = script.run();
  REQUIRE_MESSAGE(res2.ok, res2.diagnostics);
  CHECK(res2.exitCode == 11);
  CHECK(headless::textViewAnnotationLine(5) == 0);
  CHECK(headless::textViewAnnotationText(5).empty());
}

TEST_CASE("stdlib TextView cursorColumn/gotoPosition/setDiagnostics and AppHandlers LSP events") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_lsp_stdlib.prime", R"prime(
import /std/text/*
import /std/ui/events/*
import /std/ui/native/*

[struct]
LspState() {
  [TextView] tv{TextView{}}
  [LspClient] lsp{LspClient{}}
  [i32 mut] score{0i32}

  [mut effects(heap_alloc)]
  onDiag([LspEvent] ev) {
    [/std/text/String] row{stringFrom("2\t5\t11\t1\tboom")}
    [/std/text/String mut] expected{stringFrom("/tmp/a.cpp")}
    expected.pushByte(31u8)
    for([i32 mut] i{0i32}; i < row.count(); ++i) {
      expected.pushByte(row.byteAt(i))
    }
    if(ev.lsp == this.lsp.handle && ev.payload.view().equals(expected.view())) {
      if(this.tv.setDiagnostics(stringFrom("2\t5\t11\t1\tboom"))) {
        this.score = this.score + 10i32
      }
    }
  }

  [mut effects(heap_alloc)]
  onDef([LspEvent] ev) {
    if(ev.lsp == this.lsp.handle && ev.requestId == 1i32 &&
       ev.payload.equalsText("/tmp/a.cpp\t1\t5")) {
      this.score = this.score + 100i32
    }
  }

  [mut effects(heap_alloc)]
  onHov([LspEvent] ev) {
    if(ev.lsp == this.lsp.handle && ev.requestId == 2i32 &&
       ev.payload.equalsText("int helper()")) {
      this.score = this.score + 1000i32
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("LspStdlib")}
  [TextView] tv{app.textView()}
  tv.setText(stringFrom("int helper() {}\nint broken = oops;"))
  [i32 mut] score{0i32}
  if(tv.gotoPosition(2i32, 5i32) && tv.cursorLine() == 2i32 && tv.cursorColumn() == 5i32) {
    score = score + 1i32
  }
  [LspClient] lsp{app.startLsp(stringFrom(""), stringFrom(""), stringFrom("/tmp"), stringFrom(""))}
  if(lsp.isRunning() &&
     lsp.didOpen(stringFrom("/tmp/a.cpp"), stringFrom("cpp"), stringFrom("int helper() {}")) &&
     lsp.didChange(stringFrom("/tmp/a.cpp"), stringFrom("int helper() { return 0; }")) &&
     lsp.didSave(stringFrom("/tmp/a.cpp")) &&
     lsp.requestDefinition(stringFrom("/tmp/a.cpp"), 2i32, 5i32) == 1i32 &&
     lsp.requestHover(stringFrom("/tmp/a.cpp"), 2i32, 5i32) == 2i32) {
    score = score + 2i32
  }
  [AppHandlers<LspState> mut] handlers{AppHandlers<LspState>{[state] LspState{[tv] tv, [lsp] lsp, [score] score}}}
  handlers.onLspDiagnostics([]([Reference<LspState>] s, [LspEvent] ev) { s.onDiag(ev) })
  handlers.onLspDefinition([]([Reference<LspState>] s, [LspEvent] ev) { s.onDef(ev) })
  handlers.onLspHover([]([Reference<LspState>] s, [LspEvent] ev) { s.onHov(ev) })
  app.run(handlers)
  lsp.didClose(stringFrom("/tmp/a.cpp"))
  lsp.stop()
  return(handlers.state.score)
}
)prime");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  // Handles: 1=tv, 2=lsp
  headless::pushLspDiagnostics(2, "/tmp/a.cpp", "2\t5\t11\t1\tboom");
  headless::pushLspDefinition(2, 1, "/tmp/a.cpp\t1\t5");
  headless::pushLspHover(2, 2, "int helper()");
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1113);
}

TEST_CASE("stdlib Button setSymbol/setActive/setTint/setMenu") {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const Script script = engine.compileSource("/native_ui_button_ext_stdlib.prime", R"prime(
import /std/text/*
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("ButtonExtStdlib")}
  [Button] btn{app.button("Actions")}
  [Menu] menu{app.menu("Quick")}
  menu.item("Run", "", 77i32)
  [i32 mut] score{0i32}
  if(btn.setStyle(3i32)) {
    score = score + 1i32
  }
  if(btn.setSymbol(stringFrom("play.fill"))) {
    score = score + 2i32
  }
  if(btn.setActive(true)) {
    score = score + 4i32
  }
  if(btn.setTint(stringFrom("#EF4444"))) {
    score = score + 8i32
  }
  if(btn.setMenu(menu)) {
    score = score + 16i32
  }
  return(score)
}
)prime");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());

  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 31);
  // Handle 1 = button, handle 2 = menu.
  CHECK(headless::buttonSymbol(1) == "play.fill");
  CHECK(headless::buttonActive(1));
  CHECK(headless::buttonTint(1) == "#EF4444");
  CHECK(headless::buttonMenu(1) == 2);
}

TEST_SUITE_END();
