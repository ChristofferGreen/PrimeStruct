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
} // namespace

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
  NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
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
  state().controls[handle].model = delegate;
  attachWidgetToParent(handle, parent);
  return handle;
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
