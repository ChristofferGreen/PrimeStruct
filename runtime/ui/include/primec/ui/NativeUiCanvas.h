#pragma once

/* The canvas, timer, image and folder calls of the PrimeStruct native UI C ABI (NativeUi.h): include <primec/ui/NativeUi.h>, which includes this file inside its
 * extern "C" block, and see the lifetime note and the versioning rules there. */

#include <stdbool.h>
#include <stdint.h>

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
  PS_UI_CURSOR_TEXT = 4,
  PS_UI_CURSOR_CROSSHAIR = 5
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
/* Opens `menu` (a menu made with ps_ui_menu_create that is not in the menu bar) as a context menu with its top left
 * corner at (x, y) of the canvas, in units, and returns when it has closed; the menu may reach past the window. An
 * item that was chosen produces PS_UI_EVENT_COMMAND with its command id. False for a bad canvas or menu. */
bool ps_ui_canvas_popup_menu(uint64_t canvas, uint64_t menu, double x, double y);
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
/* Returns the platform native content view for `window` (NSView* on AppKit via
 * __bridge void*), or nullptr on headless / invalid handle. Zero Metal dependency. */
void *ps_ui_window_native_content_view(uint64_t window);
/* Draws an RGBA8 pixel buffer (pixelWidth x pixelHeight, tightly packed row-major)
 * as a canvas underlay at (x, y, width, height) in canvas units. On headless, encodes
 * a stored-DEFLATE PNG data URI in memory for SVG snapshots (zero temp files). On
 * AppKit, returns false because a CAMetalLayer underlay renders underneath the canvas. */
bool ps_ui_canvas_draw_rgba(uint64_t canvas,
                            double x,
                            double y,
                            double width,
                            double height,
                            int32_t pixelWidth,
                            int32_t pixelHeight,
                            const uint8_t *rgbaBytes,
                            uint32_t byteCount);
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
/* Seconds since 1970-01-01 00:00:00 UTC on the computer's clock, which jumps when the clock is set: for a time to
 * tell a service or to store, not for measuring (ps_ui_clock_ms). The headless backend starts at 946684800
 * (2000-01-01) and counts the timer events it delivered, so a scenario's times are the same on every run. */
double ps_ui_unix_time(void);

/* Images (with PS_UI_FEATURE_CANVAS) ---------------------------------------- */

/* Loads the image file at `path` (PNG, JPEG, ...). Returns the image, or 0 when it cannot be read. */
uint64_t ps_ui_image_load(const char *path);
bool ps_ui_image_free(uint64_t image);
/* A color typical of the image (its most saturated common hue), 0xRRGGBBFF; 0 for a bad image. */
uint64_t ps_ui_image_accent(uint64_t image);
/* Decodes the image file at `path` (PNG, JPEG, TIFF, WebP, HEIC, ...) into an RGBA8 pixel buffer (straight
 * unpremultiplied alpha, row-major top-to-bottom). Returns true on success; call ps_ui_image_read_end when done. */
bool ps_ui_image_read_begin(const char *path);
/* Pixel width of the currently decoded image buffer; 0 when none is loaded. */
int32_t ps_ui_image_read_width(void);
/* Pixel height of the currently decoded image buffer; 0 when none is loaded. */
int32_t ps_ui_image_read_height(void);
/* Byte value (0..255) at `index` in the decoded RGBA8 buffer; -1 if out of range or no buffer is loaded. */
int32_t ps_ui_image_read_byte(int32_t index);
/* Releases the decoded image buffer from ps_ui_image_read_begin. */
void ps_ui_image_read_end(void);

/* The folder where the app keeps its own files (~/Library/Application Support/<appName> on macOS), made when it is
 * missing; "" before ps_ui_init. See the lifetime note above. */
const char *ps_ui_data_folder(void);
/* The user's music folder (~/Music on macOS); "" when unknown. See the lifetime note above. */
const char *ps_ui_music_folder(void);
/* A new random identifier, as a lower-case UUID ("3f2b0c9e-..."), for a program to name itself or a thing of its own
 * by; "" before ps_ui_init. The headless backend counts instead, so its runs repeat. See the lifetime note above. */
const char *ps_ui_new_uuid(void);
