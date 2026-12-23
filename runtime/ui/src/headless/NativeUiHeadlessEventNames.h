#pragma once

// The name of a PS_UI_EVENT_* in the call log of the headless native UI backend (NativeUiHeadlessState.h includes it).

#include "primec/ui/NativeUi.h"

#include <cstdint>

namespace primec::ui::headless::detail {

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
  case PS_UI_EVENT_LSP_DIAGNOSTICS:
    return "lsp_diagnostics";
  case PS_UI_EVENT_LSP_DEFINITION:
    return "lsp_definition";
  case PS_UI_EVENT_LSP_HOVER:
    return "lsp_hover";
  case PS_UI_EVENT_WAKE:
    return "wake";
  default:
    return "none";
  }
}

} // namespace primec::ui::headless::detail
