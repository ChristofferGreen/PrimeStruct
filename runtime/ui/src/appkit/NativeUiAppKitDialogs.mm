// Modal open/save/folder panels, alerts, document type queries, and default application handling.

#include "NativeUiAppKitState.h"

#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

using namespace primec::ui::appkit::detail;

namespace {

struct DocumentTypeInfo {
  std::string name;
  std::string extensions;
};

// The kinds of file the bundle's Info.plist declares (CFBundleDocumentTypes), read once.
const std::vector<DocumentTypeInfo> &bundleDocumentTypes() {
  static const std::vector<DocumentTypeInfo> types = [] {
    std::vector<DocumentTypeInfo> found;
    NSArray *declared = NSBundle.mainBundle.infoDictionary[@"CFBundleDocumentTypes"];
    if ([declared isKindOfClass:[NSArray class]]) {
      for (NSDictionary *entry in declared) {
        NSString *name = entry[@"CFBundleTypeName"];
        NSArray *extensions = entry[@"CFBundleTypeExtensions"];
        if (![name isKindOfClass:[NSString class]] || ![extensions isKindOfClass:[NSArray class]]) {
          continue;
        }
        found.push_back({name.UTF8String, [extensions componentsJoinedByString:@","].UTF8String});
      }
    }
    return found;
  }();
  return types;
}

// The content type of an extension ("md" or ".md"); nil when the system does not know it.
UTType *typeOfExtension(NSString *extension) {
  NSString *name = [extension hasPrefix:@"."] ? [extension substringFromIndex:1] : extension;
  return name.length > 0 ? [UTType typeWithFilenameExtension:name] : nil;
}

} // namespace

extern "C" {

int32_t ps_ui_document_type_count(void) {
  requireOwnerThread("ps_ui_document_type_count");
  return static_cast<int32_t>(bundleDocumentTypes().size());
}

const char *ps_ui_document_type_name(int32_t index) {
  requireOwnerThread("ps_ui_document_type_name");
  State &s = state();
  const auto &types = bundleDocumentTypes();
  s.returnedText =
      index >= 0 && static_cast<size_t>(index) < types.size() ? types[static_cast<size_t>(index)].name : "";
  return s.returnedText.c_str();
}

const char *ps_ui_document_type_extensions(int32_t index) {
  requireOwnerThread("ps_ui_document_type_extensions");
  State &s = state();
  const auto &types = bundleDocumentTypes();
  s.returnedText =
      index >= 0 && static_cast<size_t>(index) < types.size() ? types[static_cast<size_t>(index)].extensions : "";
  return s.returnedText.c_str();
}

const char *ps_ui_app_path(void) {
  requireOwnerThread("ps_ui_app_path");
  State &s = state();
  NSString *path = NSBundle.mainBundle.bundlePath;
  s.returnedText = [path hasSuffix:@".app"] ? path.UTF8String : "";
  return s.returnedText.c_str();
}

const char *ps_ui_default_app(const char *extension) {
  requireOwnerThread("ps_ui_default_app");
  State &s = state();
  s.returnedText.clear();
  @autoreleasepool {
    UTType *type = typeOfExtension(toNSString(extension));
    NSURL *url = type != nil ? [NSWorkspace.sharedWorkspace URLForApplicationToOpenContentType:type] : nil;
    if (url != nil && url.path != nil) {
      s.returnedText = url.path.UTF8String;
    }
  }
  return s.returnedText.c_str();
}

// The system asks the user to confirm every content type it is asked to change, one question each (the older
// Launch Services call does not change anything any more, it only reports success). So the request is cut down to
// what the system must be asked: extensions that share a content type (txt and text) count once, and the types the
// application already is the default of are left out. The answers are awaited with the run loop running.
// PRIMESTRUCT_UI_DEFAULT_APP_PLAN=file only writes the content types of the request to the file (tests): nothing is
// changed. The file lists every content type of the request, also the ones the application is already the default of
// (which a real run skips), so the plan does not depend on which app Launch Services currently prefers.
bool ps_ui_set_default_app(const char *extensions, const char *appPath) {
  requireOwnerThread("ps_ui_set_default_app");
  if (!usable() || extensions == nullptr) {
    return false;
  }
  @autoreleasepool {
    NSString *application =
        appPath != nullptr && *appPath != '\0' ? toNSString(appPath) : NSBundle.mainBundle.bundlePath;
    NSURL *applicationURL = [NSURL fileURLWithPath:application];
    NSMutableArray<UTType *> *types = [NSMutableArray array];
    NSMutableSet<NSString *> *seen = [NSMutableSet set];
    bool failed = false;
    for (NSString *extension in [toNSString(extensions) componentsSeparatedByString:@","]) {
      NSString *trimmed = [extension stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
      if (trimmed.length == 0) {
        continue;
      }
      UTType *type = typeOfExtension(trimmed);
      if (type == nil) {
        failed = true; // the system does not know the extension (the app is not registered yet)
        continue;
      }
      if (![seen containsObject:type.identifier]) {
        [seen addObject:type.identifier];
        [types addObject:type];
      }
    }
    NSMutableArray<UTType *> *changes = [NSMutableArray array];
    for (UTType *type in types) {
      NSURL *current = [NSWorkspace.sharedWorkspace URLForApplicationToOpenContentType:type];
      if (current == nil || ![current.path isEqualToString:applicationURL.path]) {
        [changes addObject:type];
      }
    }
    if (const char *plan = std::getenv("PRIMESTRUCT_UI_DEFAULT_APP_PLAN"); plan != nullptr && *plan != '\0') {
      NSMutableString *text = [NSMutableString string];
      for (UTType *type in types) {
        [text appendFormat:@"%@\n", type.identifier];
      }
      [text writeToFile:toNSString(plan) atomically:YES encoding:NSUTF8StringEncoding error:nil];
      return !failed && types.count > 0;
    }
    for (UTType *type in changes) {
      __block BOOL done = NO;
      __block BOOL succeeded = NO;
      [NSWorkspace.sharedWorkspace setDefaultApplicationAtURL:applicationURL
                                           toOpenContentType:type
                                           completionHandler:^(NSError *error) {
                                             succeeded = error == nil;
                                             done = YES;
                                           }];
      NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:60];
      while (!done && limit.timeIntervalSinceNow > 0) {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
      }
      failed = failed || !succeeded;
    }
    return !failed && types.count > 0;
  }
}

const char *ps_ui_open_panel(const char *title) {
  requireOwnerThread("ps_ui_open_panel");
  State &s = state();
  s.returnedText.clear();
  s.panelChosen = false;
  if (!usable()) {
    return s.returnedText.c_str();
  }
  if (const char *answer = std::getenv("PRIMESTRUCT_UI_OPEN_PANEL"); answer != nullptr && *answer != '\0') {
    // Snapshot runs have nobody to click: the Open panel answers with this path.
    s.returnedText = answer;
    s.panelChosen = true;
    return s.returnedText.c_str();
  }
  if (!s.snapshotPath.empty()) {
    return s.returnedText.c_str(); // a snapshot run shows no panel: it is cancelled
  }
  @autoreleasepool {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.title = toNSString(title);
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
      s.returnedText = panel.URL.path.UTF8String;
      s.panelChosen = !s.returnedText.empty();
    }
  }
  return s.returnedText.c_str();
}

const char *ps_ui_open_folder_panel(const char *title) {
  requireOwnerThread("ps_ui_open_folder_panel");
  State &s = state();
  s.returnedText.clear();
  s.panelChosen = false;
  if (!usable()) {
    return s.returnedText.c_str();
  }
  if (const char *answer = std::getenv("PRIMESTRUCT_UI_OPEN_FOLDER_PANEL");
      answer != nullptr && *answer != '\0') {
    // Snapshot runs have nobody to click: the panel answers with this path.
    s.returnedText = answer;
    s.panelChosen = true;
    return s.returnedText.c_str();
  }
  if (!s.snapshotPath.empty()) {
    return s.returnedText.c_str(); // a snapshot run shows no panel: it is cancelled
  }
  @autoreleasepool {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.title = toNSString(title);
    panel.canChooseDirectories = YES;
    panel.canChooseFiles = NO;
    panel.canCreateDirectories = YES;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
      s.returnedText = panel.URL.path.UTF8String;
      s.panelChosen = !s.returnedText.empty();
    }
  }
  return s.returnedText.c_str();
}

const char *ps_ui_save_panel(const char *title, const char *suggestedName) {
  requireOwnerThread("ps_ui_save_panel");
  State &s = state();
  s.returnedText.clear();
  s.panelChosen = false;
  if (!usable()) {
    return s.returnedText.c_str();
  }
  if (!s.snapshotPath.empty()) {
    // Snapshot runs have nobody to click and must not show a panel: answer with PRIMESTRUCT_UI_SAVE_PANEL, or cancel.
    if (const char *answer = std::getenv("PRIMESTRUCT_UI_SAVE_PANEL"); answer != nullptr && *answer != '\0') {
      s.returnedText = answer;
      s.panelChosen = true;
    }
    return s.returnedText.c_str();
  }
  @autoreleasepool {
    NSSavePanel *panel = [NSSavePanel savePanel];
    panel.title = toNSString(title);
    panel.nameFieldStringValue = toNSString(suggestedName);
    if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
      s.returnedText = panel.URL.path.UTF8String;
      s.panelChosen = !s.returnedText.empty();
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_panel_chosen(void) {
  requireOwnerThread("ps_ui_panel_chosen");
  return state().panelChosen;
}

int32_t ps_ui_alert(const char *message, const char *detail, const char *buttons) {
  requireOwnerThread("ps_ui_alert");
  if (!usable()) {
    return -1;
  }
  if (!state().snapshotPath.empty()) {
    // Snapshot runs show no dialog. The answer is button PRIMESTRUCT_UI_ALERT_BUTTON (default 1: "Don't Save" in
    // the editor's Save / Don't Save / Cancel prompt), kept inside the buttons that exist.
    int32_t count = 1;
    for (const char *c = buttons; c != nullptr && *c != '\0'; ++c) {
      count += *c == '\n' ? 1 : 0;
    }
    int32_t answer = 1;
    if (const char *text = std::getenv("PRIMESTRUCT_UI_ALERT_BUTTON"); text != nullptr && *text != '\0') {
      answer = std::atoi(text);
    }
    return std::max<int32_t>(0, std::min<int32_t>(answer, count - 1));
  }
  @autoreleasepool {
    NSAlert *alert = [[NSAlert alloc] init];
    alert.messageText = toNSString(message);
    alert.informativeText = toNSString(detail);
    NSArray<NSString *> *titles = [toNSString(buttons) componentsSeparatedByString:@"\n"];
    for (NSString *title in titles) {
      [alert addButtonWithTitle:title.length > 0 ? title : @"OK"];
    }
    const NSModalResponse response = [alert runModal];
    return static_cast<int32_t>(response - NSAlertFirstButtonReturn);
  }
}

} // extern "C"
