// AppKit implementation of button extensions: SF Symbol icons, active toggle tint, semantic hex
// tint, and standalone dropdown menu attachment.

#include "NativeUiAppKitState.h"

#import <objc/runtime.h>

#include <string>
#include <unordered_map>

using namespace primec::ui::appkit::detail;

@interface PSButtonMenuTarget : NSObject
@property(nonatomic, assign) uint64_t menuHandle;
- (void)showMenu:(id)sender;
@end

@implementation PSButtonMenuTarget
- (void)showMenu:(id)sender {
  if (![sender isKindOfClass:[NSButton class]]) {
    return;
  }
  NSButton *btn = (NSButton *)sender;
  NSMenu *menu = usable() ? menuFor(self.menuHandle) : nil;
  if (menu == nil) {
    return;
  }
  const CGFloat y = btn.isFlipped ? (btn.bounds.size.height + 4.0) : -4.0;
  [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0.0, y) inView:btn];
}
@end

namespace {

const void *kButtonMenuTargetKey = &kButtonMenuTargetKey;

struct ButtonExtState {
  std::string symbolName;
  bool hasSymbol = false;
  bool active = false;
  std::string tintHex;
  NSColor *tintColor = nil;
  bool styledAttributedTitle = false;
  uint64_t menuHandle = 0;
  NSLayoutConstraint *minWidthConstraint = nil;
  NSLayoutConstraint *minHeightConstraint = nil;
};

std::unordered_map<uint64_t, ButtonExtState> &buttonExtMap() {
  static std::unordered_map<uint64_t, ButtonExtState> map;
  return map;
}

CGColorRef resolveCGColor(NSView *view, NSColor *color) {
  if (color == nil) {
    return NULL;
  }
  __block CGColorRef resolved = NULL;
  NSAppearance *appearance = view.effectiveAppearance ?: NSApp.effectiveAppearance;
  if (appearance != nil) {
    [appearance performAsCurrentDrawingAppearance:^{
      resolved = CGColorRetain(color.CGColor);
    }];
  } else {
    resolved = CGColorRetain(color.CGColor);
  }
  return resolved;
}

void setMinHitTarget(NSButton *btn, ButtonExtState &ext, bool enabled) {
  if (enabled) {
    if (ext.minWidthConstraint == nil) {
      ext.minWidthConstraint = [btn.widthAnchor constraintGreaterThanOrEqualToConstant:26.0];
    }
    if (ext.minHeightConstraint == nil) {
      ext.minHeightConstraint = [btn.heightAnchor constraintGreaterThanOrEqualToConstant:24.0];
    }
    ext.minWidthConstraint.active = YES;
    ext.minHeightConstraint.active = YES;
  } else {
    if (ext.minWidthConstraint != nil) {
      ext.minWidthConstraint.active = NO;
    }
    if (ext.minHeightConstraint != nil) {
      ext.minHeightConstraint.active = NO;
    }
  }
}

void applyButtonExt(NSButton *btn, ButtonExtState &ext) {
  const bool hasTitle = btn.title.length > 0;
  if (ext.hasSymbol) {
    if (!hasTitle) {
      btn.imagePosition = NSImageOnly;
      setMinHitTarget(btn, ext, true);
    } else {
      btn.imagePosition = NSImageLeading;
      btn.imageHugsTitle = YES;
      setMinHitTarget(btn, ext, false);
      if (!btn.bordered) {
        btn.font = [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium];
      }
    }
  } else {
    btn.image = nil;
    btn.imagePosition = NSNoImage;
    setMinHitTarget(btn, ext, false);
  }

  NSColor *effectiveTint = nil;
  if (ext.active) {
    effectiveTint = NSColor.controlAccentColor;
  } else if (ext.tintColor != nil) {
    effectiveTint = ext.tintColor;
  } else if (!btn.bordered) {
    effectiveTint = NSColor.secondaryLabelColor;
  }

  btn.contentTintColor = effectiveTint;

  if (ext.active) {
    btn.wantsLayer = YES;
    btn.layer.cornerRadius = 5.0;
    CGColorRef bg = resolveCGColor(btn, [NSColor.controlAccentColor colorWithAlphaComponent:0.16]);
    btn.layer.backgroundColor = bg;
    if (bg != NULL) {
      CGColorRelease(bg);
    }
  } else if (btn.layer != nil) {
    btn.layer.backgroundColor = NSColor.clearColor.CGColor;
  }

  if (hasTitle) {
    const bool applyTextTint =
        (ext.tintColor != nil) || (ext.active) || (!btn.bordered && effectiveTint != nil);
    if (applyTextTint) {
      NSFont *font = btn.font ?: [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium];
      NSMutableParagraphStyle *para = [[NSMutableParagraphStyle alloc] init];
      para.alignment = btn.alignment;
      btn.attributedTitle = [[NSAttributedString alloc]
          initWithString:btn.title
              attributes:@{
                NSFontAttributeName : font,
                NSForegroundColorAttributeName : effectiveTint,
                NSParagraphStyleAttributeName : para,
              }];
      ext.styledAttributedTitle = true;
    } else if (ext.styledAttributedTitle) {
      btn.title = btn.title;
      ext.styledAttributedTitle = false;
    }
  }

  [btn invalidateIntrinsicContentSize];
}

} // namespace

namespace primec::ui::appkit::detail {

void refreshButtonExt(uint64_t button) {
  auto it = buttonExtMap().find(button);
  if (it == buttonExtMap().end()) {
    return;
  }
  ControlInfo *info = controlOfKind(button, ControlInfo::Kind::Button);
  if (info == nullptr) {
    return;
  }
  applyButtonExt((NSButton *)info->view, it->second);
}

void resetButtonExtState() { buttonExtMap().clear(); }

} // namespace primec::ui::appkit::detail

extern "C" {

bool ps_ui_button_set_symbol(uint64_t button, const char *symbolName) {
  requireOwnerThread("ps_ui_button_set_symbol");
  ControlInfo *info = usable() ? controlOfKind(button, ControlInfo::Kind::Button) : nullptr;
  if (info == nullptr) {
    return false;
  }
  NSButton *btn = (NSButton *)info->view;
  if (symbolName == nullptr || *symbolName == '\0') {
    ButtonExtState &ext = buttonExtMap()[button];
    ext.symbolName.clear();
    ext.hasSymbol = false;
    applyButtonExt(btn, ext);
    return true;
  }

  NSString *name = toNSString(symbolName);
  NSImage *base = [NSImage imageWithSystemSymbolName:name
                           accessibilityDescription:(btn.title.length > 0 ? btn.title : name)];
  if (base == nil) {
    return false;
  }
  NSImageSymbolConfiguration *cfg =
      [NSImageSymbolConfiguration configurationWithPointSize:13.0
                                                    weight:NSFontWeightRegular
                                                     scale:NSImageSymbolScaleMedium];
  btn.image = [base imageWithSymbolConfiguration:cfg];

  ButtonExtState &ext = buttonExtMap()[button];
  ext.symbolName = symbolName;
  ext.hasSymbol = true;
  applyButtonExt(btn, ext);
  return true;
}

bool ps_ui_button_set_active(uint64_t button, bool active) {
  requireOwnerThread("ps_ui_button_set_active");
  ControlInfo *info = usable() ? controlOfKind(button, ControlInfo::Kind::Button) : nullptr;
  if (info == nullptr) {
    return false;
  }
  ButtonExtState &ext = buttonExtMap()[button];
  ext.active = active;
  applyButtonExt((NSButton *)info->view, ext);
  return true;
}

bool ps_ui_button_set_tint(uint64_t button, const char *colorHex) {
  requireOwnerThread("ps_ui_button_set_tint");
  ControlInfo *info = usable() ? controlOfKind(button, ControlInfo::Kind::Button) : nullptr;
  if (info == nullptr) {
    return false;
  }
  NSColor *parsed = nil;
  if (colorHex != nullptr && *colorHex != '\0') {
    if (!parseHexColor(colorHex, &parsed)) {
      return false;
    }
  }
  ButtonExtState &ext = buttonExtMap()[button];
  ext.tintHex = (colorHex != nullptr) ? colorHex : "";
  ext.tintColor = parsed;
  applyButtonExt((NSButton *)info->view, ext);
  return true;
}

bool ps_ui_button_set_menu(uint64_t button, uint64_t menu) {
  requireOwnerThread("ps_ui_button_set_menu");
  ControlInfo *info = usable() ? controlOfKind(button, ControlInfo::Kind::Button) : nullptr;
  if (info == nullptr) {
    return false;
  }
  NSButton *btn = (NSButton *)info->view;
  if (menu == 0) {
    ButtonExtState &ext = buttonExtMap()[button];
    ext.menuHandle = 0;
    objc_setAssociatedObject(btn, kButtonMenuTargetKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    btn.target = controller();
    btn.action = @selector(controlChanged:);
    return true;
  }

  NSMenu *nsMenu = menuFor(menu);
  if (nsMenu == nil || nsMenu.supermenu != nil) {
    return false;
  }
  PSButtonMenuTarget *target = [[PSButtonMenuTarget alloc] init];
  target.menuHandle = menu;
  objc_setAssociatedObject(btn, kButtonMenuTargetKey, target, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
  btn.target = target;
  btn.action = @selector(showMenu:);
  buttonExtMap()[button].menuHandle = menu;
  return true;
}

} // extern "C"
