// Editable single-line text fields, search fields, and multi-line text areas for the AppKit backend.

#include "NativeUiAppKitState.h"

#include <cfloat>
#include <string>

using namespace primec::ui::appkit::detail;

// Delegate and target for editable NSTextField and NSSearchField widgets.
@interface PSTextFieldDelegate : NSObject <NSTextFieldDelegate, NSSearchFieldDelegate>
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet;
- (void)textFieldSubmitted:(id)sender;
@end

@implementation PSTextFieldDelegate
- (void)controlTextDidChange:(NSNotification *)notification {
  if (self.quiet) {
    return;
  }
  NSTextField *field = notification.object;
  const char *utf8 = field.stringValue.UTF8String;
  enqueue(PS_UI_EVENT_TEXT_FIELD_CHANGED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}

- (void)textFieldSubmitted:(id)sender {
  if (self.quiet) {
    return;
  }
  NSTextField *field = sender;
  const char *utf8 = field.stringValue.UTF8String;
  enqueue(PS_UI_EVENT_TEXT_FIELD_SUBMITTED, windowOfControl(self.handle), self.handle, 0,
          utf8 != nullptr ? utf8 : "");
}
@end

// What a plain text field (ps_ui_text_field_set_plain) keeps: its size and colour, and whether it has the keyboard.
@protocol PSPlainField
@property(nonatomic) uint64_t handle;
@property(nonatomic) double plainSize; // 0 until the field is made plain
@property(nonatomic, strong) NSColor *plainColor;
@property(nonatomic) BOOL hasKeyboard;
@end

namespace {
// Reports a change of focus of a plain field once the window has settled on its first responder: pressing Return
// ends an edit and starts the next one in the same field, which is no change.
void reportFocusSoon(NSTextField<PSPlainField> *field) {
  if (field.plainSize <= 0) {
    return;
  }
  dispatch_async(dispatch_get_main_queue(), ^{
    const BOOL focused = field.currentEditor != nil;
    if (focused == field.hasKeyboard || !usable()) {
      return;
    }
    field.hasKeyboard = focused;
    if (focused && [field.currentEditor isKindOfClass:[NSTextView class]]) {
      ((NSTextView *)field.currentEditor).insertionPointColor = field.plainColor;
    }
    enqueue(PS_UI_EVENT_TEXT_FIELD_FOCUS, windowOfControl(field.handle), field.handle, focused ? 1 : 0, "");
    // No event of the system's follows this one, so the wait has to be told.
    wakeEventLoop();
  });
}
} // namespace

@interface PSTextField : NSTextField <PSPlainField>
@end

@implementation PSTextField
@synthesize handle = _handle;
@synthesize plainSize = _plainSize;
@synthesize plainColor = _plainColor;
@synthesize hasKeyboard = _hasKeyboard;
- (BOOL)becomeFirstResponder {
  const BOOL became = [super becomeFirstResponder];
  reportFocusSoon(self);
  return became;
}
- (void)textDidEndEditing:(NSNotification *)notification {
  [super textDidEndEditing:notification];
  reportFocusSoon(self);
}
@end

@interface PSSecureTextField : NSSecureTextField <PSPlainField>
@end

@implementation PSSecureTextField
@synthesize handle = _handle;
@synthesize plainSize = _plainSize;
@synthesize plainColor = _plainColor;
@synthesize hasKeyboard = _hasKeyboard;
- (BOOL)becomeFirstResponder {
  const BOOL became = [super becomeFirstResponder];
  reportFocusSoon(self);
  return became;
}
- (void)textDidEndEditing:(NSNotification *)notification {
  [super textDidEndEditing:notification];
  reportFocusSoon(self);
}
@end

// Delegate for scrollable multi-line NSTextView text areas.
@interface PSTextAreaDelegate : NSObject <NSTextViewDelegate>
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet;
@property(nonatomic, weak) NSTextView *textView;
@end

@implementation PSTextAreaDelegate
- (void)textDidChange:(NSNotification *)notification {
  if (self.quiet || self.textView == nil) {
    return;
  }
  const char *utf8 = self.textView.string.UTF8String;
  enqueue(PS_UI_EVENT_TEXT_FIELD_CHANGED, windowOfControl(self.handle), self.handle, 0, utf8 != nullptr ? utf8 : "");
}
@end

namespace primec::ui::appkit::detail {

namespace {
ControlInfo *textFieldControl(uint64_t field) {
  if (!usable()) {
    return nullptr;
  }
  ControlInfo *info = controlInfo(field);
  if (info == nullptr ||
      (info->kind != ControlInfo::Kind::TextField && info->kind != ControlInfo::Kind::SearchField)) {
    return nullptr;
  }
  return info;
}

// What ps_ui_text_field_create and ps_ui_secure_field_create share: one line that scrolls, and the delegate.
uint64_t finishTextField(NSTextField<PSPlainField> *field, const char *placeholder, const char *initialText) {
  field.editable = YES;
  field.selectable = YES;
  field.bezeled = YES;
  field.drawsBackground = YES;
  field.bezelStyle = NSTextFieldRoundedBezel;
  field.placeholderString = toNSString(placeholder);
  field.stringValue = toNSString(initialText);
  // One line: a text longer than the field scrolls in it instead of wrapping out of sight below its first words.
  field.usesSingleLineMode = YES;
  field.lineBreakMode = NSLineBreakByClipping;
  field.cell.wraps = NO;
  field.cell.scrollable = YES;
  if ([field.cell isKindOfClass:[NSTextFieldCell class]]) {
    ((NSTextFieldCell *)field.cell).sendsActionOnEndEditing = NO;
  }
  PSTextFieldDelegate *delegate = [[PSTextFieldDelegate alloc] init];
  field.delegate = delegate;
  field.target = delegate;
  field.action = @selector(textFieldSubmitted:);
  const uint64_t handle = createControl(ControlInfo::Kind::TextField, field);
  delegate.handle = handle;
  field.handle = handle;
  state().controls[handle].model = delegate;
  return handle;
}

// The font and the placeholder of a plain field at `scale` points per unit. The placeholder is the text's colour
// taken most of the way to the ground it is read on (dark under light text); an opaque colour, since a field draws
// a translucent placeholder brighter than it is.
void applyPlain(NSTextField<PSPlainField> *field, double scale) {
  NSFont *font = [NSFont systemFontOfSize:field.plainSize * scale];
  field.font = font;
  field.textColor = field.plainColor;
  NSString *placeholder = field.placeholderString != nil ? field.placeholderString
                                                         : field.placeholderAttributedString.string;
  if (placeholder != nil) {
    NSColor *ink = [field.plainColor colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    const CGFloat luma = 0.2126 * ink.redComponent + 0.7152 * ink.greenComponent + 0.0722 * ink.blueComponent;
    NSColor *ground = luma > 0.5 ? NSColor.blackColor : NSColor.whiteColor;
    field.placeholderAttributedString = [[NSAttributedString alloc]
        initWithString:placeholder
            attributes:@{
              NSFontAttributeName : font,
              NSForegroundColorAttributeName : [ink blendedColorWithFraction:0.62 ofColor:ground]
            }];
  }
}
} // namespace

bool scalePlainTextField(uint64_t widget, double scale) {
  ControlInfo *info = textFieldControl(widget);
  if (info == nullptr || ![info->view conformsToProtocol:@protocol(PSPlainField)]) {
    return false;
  }
  NSTextField<PSPlainField> *field = (NSTextField<PSPlainField> *)info->view;
  if (field.plainSize <= 0) {
    return false;
  }
  applyPlain(field, scale);
  return true;
}

void setTextAreaEditable(ControlInfo *info, bool editable) {
  if (info != nullptr && info->model != nil) {
    PSTextAreaDelegate *delegate = (PSTextAreaDelegate *)info->model;
    delegate.textView.editable = editable ? YES : NO;
  }
}

} // namespace primec::ui::appkit::detail

extern "C" {

uint64_t ps_ui_text_field_create(uint64_t parent, const char *placeholder, const char *initialText) {
  requireOwnerThread("ps_ui_text_field_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  PSTextField *field = [[PSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
  const uint64_t handle = finishTextField(field, placeholder, initialText);
  attachWidgetToParent(handle, parent);
  return handle;
}

uint64_t ps_ui_secure_field_create(const char *placeholder, const char *initialText) {
  requireOwnerThread("ps_ui_secure_field_create");
  if (!usable()) {
    return 0;
  }
  PSSecureTextField *field = [[PSSecureTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
  return finishTextField(field, placeholder, initialText);
}

bool ps_ui_text_field_set_plain(uint64_t field, double size, uint64_t color) {
  requireOwnerThread("ps_ui_text_field_set_plain");
  ControlInfo *info = textFieldControl(field);
  if (info == nullptr || !(size >= 1) || ![info->view conformsToProtocol:@protocol(PSPlainField)]) {
    return false;
  }
  NSTextField<PSPlainField> *view = (NSTextField<PSPlainField> *)info->view;
  const CGFloat red = ((color >> 24) & 0xff) / 255.0;
  const CGFloat green = ((color >> 16) & 0xff) / 255.0;
  const CGFloat blue = ((color >> 8) & 0xff) / 255.0;
  view.plainSize = size;
  view.plainColor = [NSColor colorWithSRGBRed:red green:green blue:blue alpha:(color & 0xff) / 255.0];
  view.bezeled = NO;
  view.bordered = NO;
  view.drawsBackground = NO;
  view.focusRingType = NSFocusRingTypeNone;
  // The selection and the menus of the field follow the ground the program draws it on: light text means a dark one.
  const bool lightText = 0.2126 * red + 0.7152 * green + 0.0722 * blue > 0.5;
  view.appearance = [NSAppearance appearanceNamed:lightText ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
  applyPlain(view, 1);
  return true;
}

uint64_t ps_ui_search_field_create(uint64_t parent, const char *placeholder, const char *initialText) {
  requireOwnerThread("ps_ui_search_field_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  NSSearchField *field = [[NSSearchField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
  field.placeholderString = toNSString(placeholder);
  field.stringValue = toNSString(initialText);
  if ([field.cell isKindOfClass:[NSTextFieldCell class]]) {
    ((NSTextFieldCell *)field.cell).sendsActionOnEndEditing = NO;
  }
  field.sendsSearchStringImmediately = NO;
  field.sendsWholeSearchString = YES;
  PSTextFieldDelegate *delegate = [[PSTextFieldDelegate alloc] init];
  field.delegate = delegate;
  field.target = delegate;
  field.action = @selector(textFieldSubmitted:);
  const uint64_t handle = createControl(ControlInfo::Kind::SearchField, field);
  delegate.handle = handle;
  state().controls[handle].model = delegate;
  attachWidgetToParent(handle, parent);
  return handle;
}

const char *ps_ui_text_field_get_text(uint64_t field) {
  requireOwnerThread("ps_ui_text_field_get_text");
  State &s = state();
  ControlInfo *info = textFieldControl(field);
  if (info == nullptr) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  const char *utf8 = ((NSTextField *)info->view).stringValue.UTF8String;
  s.returnedText = utf8 != nullptr ? utf8 : "";
  return s.returnedText.c_str();
}

bool ps_ui_text_field_set_text(uint64_t field, const char *text) {
  requireOwnerThread("ps_ui_text_field_set_text");
  ControlInfo *info = textFieldControl(field);
  if (info == nullptr || text == nullptr) {
    return false;
  }
  PSTextFieldDelegate *delegate = (PSTextFieldDelegate *)info->model;
  delegate.quiet = YES;
  ((NSTextField *)info->view).stringValue = toNSString(text);
  delegate.quiet = NO;
  return true;
}

uint64_t ps_ui_text_area_create(uint64_t parent, const char *placeholder, const char *initialText, int32_t height) {
  requireOwnerThread("ps_ui_text_area_create");
  if (!usable() || !validWidgetParent(parent) || height <= 0) {
    return 0;
  }
  NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 260, height)];
  scroll.hasVerticalScroller = YES;
  scroll.hasHorizontalScroller = NO;
  scroll.autohidesScrollers = YES;
  scroll.borderType = NSBezelBorder;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll.heightAnchor constraintEqualToConstant:height].active = YES;

  NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 260, height)];
  tv.editable = YES;
  tv.selectable = YES;
  tv.richText = NO;
  tv.automaticQuoteSubstitutionEnabled = NO;
  tv.automaticDashSubstitutionEnabled = NO;
  tv.font = [NSFont systemFontOfSize:13 weight:NSFontWeightRegular];
  tv.textColor = NSColor.labelColor;
  tv.minSize = NSMakeSize(0, height);
  tv.maxSize = NSMakeSize(FLT_MAX, FLT_MAX);
  tv.verticallyResizable = YES;
  tv.horizontallyResizable = NO;
  tv.autoresizingMask = NSViewWidthSizable;
  tv.textContainer.widthTracksTextView = YES;
  tv.textContainer.containerSize = NSMakeSize(260, FLT_MAX);
  tv.string = toNSString(initialText);
  if (placeholder != nullptr && *placeholder != '\0') {
    scroll.toolTip = toNSString(placeholder);
  }
  scroll.documentView = tv;

  PSTextAreaDelegate *delegate = [[PSTextAreaDelegate alloc] init];
  delegate.textView = tv;
  tv.delegate = delegate;

  const uint64_t handle = createControl(ControlInfo::Kind::TextArea, scroll);
  delegate.handle = handle;
  state().controls[handle].model = delegate;
  attachWidgetToParent(handle, parent);
  return handle;
}

const char *ps_ui_text_area_get_text(uint64_t area) {
  requireOwnerThread("ps_ui_text_area_get_text");
  State &s = state();
  ControlInfo *info = controlOfKind(area, ControlInfo::Kind::TextArea);
  if (info == nullptr || info->model == nil) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  PSTextAreaDelegate *delegate = (PSTextAreaDelegate *)info->model;
  const char *utf8 = delegate.textView.string.UTF8String;
  s.returnedText = utf8 != nullptr ? utf8 : "";
  return s.returnedText.c_str();
}

bool ps_ui_text_area_set_text(uint64_t area, const char *text) {
  requireOwnerThread("ps_ui_text_area_set_text");
  ControlInfo *info = controlOfKind(area, ControlInfo::Kind::TextArea);
  if (info == nullptr || info->model == nil || text == nullptr) {
    return false;
  }
  PSTextAreaDelegate *delegate = (PSTextAreaDelegate *)info->model;
  delegate.quiet = YES;
  delegate.textView.string = toNSString(text);
  delegate.quiet = NO;
  return true;
}

} // extern "C"
