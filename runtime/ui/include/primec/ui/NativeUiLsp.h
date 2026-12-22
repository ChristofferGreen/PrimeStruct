#pragma once

/* Native UI LSP client and TextView diagnostic / cursor-position C ABI additions.
 * Included from primec/ui/NativeUi.h.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* TextView cursor column, goto position, and diagnostic squiggly underlines ----------------- */

/* 1-based UTF-8 byte column of the caret / selection start on ps_ui_text_view_cursor_line().
 * Returns 0 for an invalid handle or before ps_ui_init(). */
int32_t ps_ui_text_view_cursor_column(uint64_t view);

/* Moves the caret to 1-based UTF-8 byte (line, column) and scrolls it into view without
 * marking the view modified or emitting PS_UI_EVENT_SELECTION_CHANGED.
 * Returns false for an invalid handle, line < 1, column < 1, or a column inside a UTF-8 code point. */
bool ps_ui_text_view_goto_position(uint64_t view, int32_t line, int32_t column);

/* Replaces the diagnostic squiggly underlines on `view`. `diagnosticsUs` is ASCII Unit Separator
 * (0x1F) delimited rows of `line\tstartCol\tendCol\tseverity\tmessage` (1-based line and UTF-8
 * byte columns; severity 1=Error red #EF4444, 2=Warning amber #F59E0B, 3=Info blue #38BDF8).
 * "" (or NULL) clears all diagnostics. Presentation only: survives ps_ui_text_view_highlight()
 * and never modifies NSTextStorage, NSUndoManager, or the modified flag. */
bool ps_ui_text_view_set_diagnostics(uint64_t view, const char *diagnosticsUs);

/* clangd / LSP JSON-RPC stdio client -------------------------------------------------------- */

/* Starts a stdio JSON-RPC LSP server process (`serverProgram` defaults to "/usr/bin/clangd" when
 * NULL or ""). `argumentsUs` is 0x1F-delimited arguments; `environmentUs` is 0x1F-delimited
 * "KEY=VALUE" overrides merged over the caller's environment. Automatically sends `initialize`
 * and queues early notifications/requests until the server responds.
 * Returns a non-zero LSP client handle, or 0 on failure. */
uint64_t ps_ui_lsp_start(const char *serverProgram,
                         const char *argumentsUs,
                         const char *rootPath,
                         const char *environmentUs);

/* Cleanly sends shutdown/exit, closes pipes, kills the server process group if still running,
 * and invalidates `lsp`. Returns false for an invalid handle. */
bool ps_ui_lsp_stop(uint64_t lsp);

/* True while `lsp` is a valid, running LSP client session. */
bool ps_ui_lsp_is_running(uint64_t lsp);

/* Sends textDocument/didOpen, didChange (full-document sync with monotonically increasing version),
 * didSave, and didClose notifications for `filePath`. */
bool ps_ui_lsp_did_open(uint64_t lsp, const char *filePath, const char *languageId, const char *text);
bool ps_ui_lsp_did_change(uint64_t lsp, const char *filePath, const char *text);
bool ps_ui_lsp_did_save(uint64_t lsp, const char *filePath);
bool ps_ui_lsp_did_close(uint64_t lsp, const char *filePath);

/* Sends textDocument/definition or textDocument/hover at 1-based UTF-8 byte (line, column).
 * Returns a positive monotonically increasing requestId delivered in ps_ui_event_command() with
 * PS_UI_EVENT_LSP_DEFINITION / PS_UI_EVENT_LSP_HOVER; returns 0 on error or if not running. */
int32_t ps_ui_lsp_request_definition(uint64_t lsp, const char *filePath, int32_t line, int32_t column);
int32_t ps_ui_lsp_request_hover(uint64_t lsp, const char *filePath, int32_t line, int32_t column);

#ifdef __cplusplus
}
#endif
