#pragma once

/* Native UI button extension C ABI additions (SF Symbol icons, active toggle tint, semantic hex
 * tint, and dropdown menu attachment).
 * Included from primec/ui/NativeUi.h.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sets an SF Symbol image on `button` (13pt regular, medium scale). Passing "" or NULL clears the
 * image and sets imagePosition = NSNoImage. When `symbolName` is non-empty and the button title is
 * empty, the button switches to image-only with an idempotent 26x24pt minimum hit target; when the
 * title is non-empty, the image leads the title (`NSImageLeading`, `imageHugsTitle = YES`). */
bool ps_ui_button_set_symbol(uint64_t button, const char *symbolName);

/* Sets a visual active toggle highlight on `button` (accent tint + subtle rounded accent background
 * layer when true; restores semantic tint or default tint and clears the background when false). */
bool ps_ui_button_set_active(uint64_t button, bool active);

/* Sets a semantic tint color (`#RRGGBB` or `#RRGGBBAA`) on `button`. Passing "" or NULL resets to
 * the default tint (secondary label color on subtle borderless buttons, nil on bordered buttons). */
bool ps_ui_button_set_tint(uint64_t button, const char *colorHex);

/* Associates a standalone `menu` (created with ps_ui_menu_create, not in the menu bar or attached
 * as a submenu) with `button`. Clicking the button pops up `menu` below the button without emitting
 * PS_UI_EVENT_CONTROL_CHANGED; picking an item emits its normal PS_UI_EVENT_COMMAND. Passing
 * `menu == 0` detaches the menu and restores the button's default click action. */
bool ps_ui_button_set_menu(uint64_t button, uint64_t menu);

#ifdef __cplusplus
}
#endif
