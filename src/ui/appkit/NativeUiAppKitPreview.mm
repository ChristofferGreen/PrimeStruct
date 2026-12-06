// WebKit markdown preview, scroll locking, incremental DOM patching, and drop-on-preview handling.
// WebKit is not linked: the first preview loads the framework and its classes are used by name, so a
// program that never previews neither loads WebKit nor pays for it at launch.

#include "NativeUiAppKitState.h"

#include "NativeUiAppKitMemoryReport.h"
#include "NativeUiAppKitPreviewPage.h"
#include "NativeUiAppKitTree.h"
#include "primec/ui/Markdown.h"
#include "primec/ui/MarkdownPatch.h"
#include "primec/ui/PendingScriptCount.h"

#import <objc/message.h>
#import <objc/runtime.h>

#include <algorithm>
#include <cmath>
#include <dlfcn.h>
#include <string>
#include <vector>

using namespace primec::ui::appkit::detail;

// A stand-in for the dragging information of a drop (the snapshot harness drops a file on the preview with it): the
// drop code only reads the pasteboard.
@interface PSFakeDrop : NSObject
@property(nonatomic, strong) NSPasteboard *draggingPasteboard;
@end

@implementation PSFakeDrop
@end

namespace primec::ui::appkit::detail {

namespace {

Class webKitClass(NSString *name) {
  static const bool loaded = dlopen("/System/Library/Frameworks/WebKit.framework/WebKit", RTLD_LAZY) != nullptr;
  return loaded ? NSClassFromString(name) : Nil;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"

// Loads a page and remembers its navigation: a load that supersedes one still in flight must not be mistaken for the
// end of the newer one (the older navigation's callbacks arrive after the new load began).
void loadPage(uint64_t window, NSView *web, NSString *page) {
  state().previewShellLoaded[window] = false;
  id navigation = [web performSelector:NSSelectorFromString(@"loadHTMLString:baseURL:") withObject:page withObject:nil];
  state().previewNavigation[window] = navigation;
}

// False for the callback of a navigation that a later load superseded.
bool isCurrentNavigation(uint64_t window, id navigation) {
  const auto found = state().previewNavigation.find(window);
  return found == state().previewNavigation.end() || found->second == nil || navigation == nil ||
         found->second == navigation;
}

// The page's blocks: [source line, top] in document order, and the page's height.
NSString *const WebBlocksScript =
    @"var a=[],n=document.querySelectorAll('[data-line]'),y0=window.scrollY;"
    @"for(var i=0;i<n.length;i++){a.push([+n[i].getAttribute('data-line'),n[i].getBoundingClientRect().top+y0]);}"
    @"var H=document.documentElement.scrollHeight,max=H-window.innerHeight;";

// Scrolls the page so that the place `line` is `above` of the page's height below its top.
NSString *webScrollToLineScript(double line, double total, double above) {
  return [NSString
      stringWithFormat:@"(function(L,N,U){%@if(L>=N&&U==0){window.scrollTo(0,max>0?max:0);return;}"
                       @"if(!a.length){window.scrollTo(0,max>0?max*L/N:0);return;}"
                       @"var i=-1;for(var k=0;k<a.length;k++){if(a[k][0]<=L)i=k;else break;}var y;"
                       @"if(i<0){y=a[0][0]>0?a[0][1]*L/a[0][0]:0;}"
                       @"else{var el=N,ey=H;for(var k=i+1;k<a.length;k++){if(a[k][0]>a[i][0]){el=a[k][0];ey=a[k][1];break;}}"
                       @"y=el>a[i][0]?a[i][1]+(ey-a[i][1])*(L-a[i][0])/(el-a[i][0]):a[i][1];}"
                       @"window.scrollTo(0,Math.max(0,y-U*window.innerHeight));})(%f,%f,%f)",
                       WebBlocksScript, line, total, above];
}

NSString *const WebFractionScript =
    @"(function(){var h=document.documentElement.scrollHeight-window.innerHeight;return h>0?window.scrollY/h:0;})()";

bool scrollsTogether(const State &s) {
  return s.previewScrollMode == PS_UI_SCROLL_LINEAR || s.previewScrollMode == PS_UI_SCROLL_BLOCKS;
}

// The page follows the text view.
void syncWebFromText(uint64_t window, bool force) {
  State &s = state();
  if (!scrollsTogether(s)) {
    return;
  }
  NSScrollView *scroll = previewTextScroll(window);
  const auto web = s.previewWebs.find(window);
  if (scroll == nil || web == s.previewWebs.end()) {
    return;
  }
  const bool linear = s.previewScrollMode == PS_UI_SCROLL_LINEAR;
  if (!linear) {
    ensureTextLayout(scroll.documentView);
  }
  const double place = linear ? textScrollFraction(scroll) : textScrollLine(scroll);
  const auto last = s.previewFraction.find(window);
  if (!force && last != s.previewFraction.end() && std::fabs(last->second - place) < (linear ? 0.0005 : 0.01)) {
    return;
  }
  s.previewFraction[window] = place;
  s.previewScriptsPending[window] += 1;
  NSString *script =
      linear ? webScrollScript(place) : webScrollToLineScript(place, textLineCount(scroll.documentView), 0);
  evaluateScript(web->second, script, ^(id) {
    primec::ui::finishPendingScript(state().previewScriptsPending, window);
  });
}

// A freshly loaded page starts at the top: put it where the scroll mode says. Scrolled together it goes to
// where the text view is, with the cursor to the cursor's line, and an independent page to where it was.
void restorePreviewPosition(uint64_t window) {
  State &s = state();
  const auto web = s.previewWebs.find(window);
  if (web == s.previewWebs.end()) {
    return;
  }
  if (s.previewScrollMode == PS_UI_SCROLL_LINEAR || s.previewScrollMode == PS_UI_SCROLL_BLOCKS) {
    syncWebFromText(window, true);
  } else if (s.previewScrollMode == PS_UI_SCROLL_CURSOR) {
    const auto content = s.windowContent.find(window);
    if (NSTextView *view = content != s.windowContent.end() ? textView(content->second) : nil) {
      syncWebToCursor(view);
    }
  } else if (const auto keep = s.previewKeepY.find(window); keep != s.previewKeepY.end()) {
    const double y = keep->second;
    s.previewKeepY.erase(keep);
    if (y > 0) {
      s.previewScriptsPending[window] += 1;
      evaluateScript(web->second, [NSString stringWithFormat:@"window.scrollTo(0,%f)", y], ^(id) {
        primec::ui::finishPendingScript(state().previewScriptsPending, window);
      });
    }
  }
}

// A full load ended (it finished, failed or its process ended): an edit that arrived while it ran is applied now, to
// the page that has loaded, instead of starting a second load that would supersede the first.
void finishFullLoad(uint64_t window) {
  State &s = state();
  s.previewLoadInFlight[window] = false;
  const auto queued = s.previewRerender.find(window);
  if (queued != s.previewRerender.end() && queued->second) {
    queued->second = false;
    renderPreview(window);
  }
}

// Navigation is the program's to refuse: the page the preview loads is allowed, a click on a link opens
// the address in the default browser, and nothing else may navigate the preview.
Class previewDelegateClass() {
  static Class created = [] {
    Class made = objc_allocateClassPair([NSObject class], "PSPreviewDelegate", 0);
    class_addMethod(made, NSSelectorFromString(@"webView:decidePolicyForNavigationAction:decisionHandler:"),
                    imp_implementationWithBlock(^(id, id web, id action, void (^decide)(NSInteger)) {
                      const NSInteger type = [[action valueForKey:@"navigationType"] integerValue];
                      NSURL *url = [[action valueForKey:@"request"] URL];
                      if (type == -1 || [url.absoluteString hasPrefix:@"about:blank"]) {
                        state().previewNavigations[handleOf(web)] += 1;
                        decide(1);
                        return;
                      }
                      decide(0);
                      NSString *scheme = url.scheme.lowercaseString;
                      if ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"] ||
                          [scheme isEqualToString:@"mailto"]) {
                        [[NSWorkspace sharedWorkspace] openURL:url];
                      }
                    }),
                    "v@:@@@?");
    // A page that has loaded goes to where the text view is.
    class_addMethod(made, NSSelectorFromString(@"webView:didFinishNavigation:"),
                    imp_implementationWithBlock(^(id, id web, id navigation) {
                      const uint64_t window = handleOf(web);
                      if (!isCurrentNavigation(window, navigation)) {
                        return;
                      }
                      state().previewLoading[window] = false;
                      state().previewShellLoaded[window] = true;
                      restorePreviewPosition(window);
                      finishFullLoad(window);
                    }),
                    "v@:@@");
    for (NSString *failed in @[ @"webView:didFailNavigation:withError:",
                                @"webView:didFailProvisionalNavigation:withError:" ]) {
      class_addMethod(made, NSSelectorFromString(failed),
                      imp_implementationWithBlock(^(id, id web, id navigation, id) {
                        const uint64_t window = handleOf(web);
                        if (isCurrentNavigation(window, navigation)) {
                          state().previewLoading[window] = false;
                          state().previewShellLoaded[window] = false;
                          finishFullLoad(window);
                        }
                      }),
                      "v@:@@@");
    }
    // A web content process that ends (a crash, or the system reclaiming it) finishes no navigation: the page is not
    // loading any more, so a snapshot does not wait for it.
    class_addMethod(made, NSSelectorFromString(@"webViewWebContentProcessDidTerminate:"),
                    imp_implementationWithBlock(^(id, id web) {
                      std::fprintf(stderr, "native ui: the markdown preview's web content process ended\n");
                      state().previewLoading[handleOf(web)] = false;
                      state().previewShellLoaded[handleOf(web)] = false;
                      finishFullLoad(handleOf(web));
                    }),
                    "v@:@");
    objc_registerClassPair(made);
    return made;
  }();
  return created;
}

// One monitor for every preview: a wheel turn, a key or a drag over a page may have scrolled it, so the text
// view is brought to where the page is (again after the page's own scrolling animation, for keys).
void ensurePreviewEventMonitor() {
  State &s = state();
  if (s.previewEventMonitor != nil) {
    return;
  }
  const NSEventMask mask =
      NSEventMaskScrollWheel | NSEventMaskKeyDown | NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp;
  s.previewEventMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:mask
                                                                handler:^NSEvent *(NSEvent *event) {
                                                                  State &now = state();
                                                                  const uint64_t window = handleOf(event.window);
                                                                  const auto web = now.previewWebs.find(window);
                                                                  if (web == now.previewWebs.end()) {
                                                                    return event;
                                                                  }
                                                                  NSView *view = web->second;
                                                                  bool relevant = false;
                                                                  if (event.type == NSEventTypeKeyDown) {
                                                                    NSResponder *responder = event.window.firstResponder;
                                                                    relevant = [responder isKindOfClass:[NSView class]] &&
                                                                               [(NSView *)responder isDescendantOf:view];
                                                                  } else {
                                                                    const NSPoint point =
                                                                        [view.superview convertPoint:event.locationInWindow
                                                                                            fromView:nil];
                                                                    relevant = [view hitTest:point] != nil;
                                                                  }
                                                                  if (relevant) {
                                                                    for (const int64_t delay : {30, 250}) {
                                                                      dispatch_after(
                                                                          dispatch_time(DISPATCH_TIME_NOW,
                                                                                        delay * NSEC_PER_MSEC),
                                                                          dispatch_get_main_queue(), ^{
                                                                            if (previewOn(window)) {
                                                                              syncTextFromWeb(window);
                                                                            }
                                                                          });
                                                                    }
                                                                  }
                                                                  return event;
                                                                }];
}

// The markdown preview takes dropped files too (a web view would otherwise try to navigate to them, which the
// preview refuses, so nothing happened). The web view's class is made at run time, a subclass of WKWebView (WebKit
// is loaded only when a preview is first shown): a drag that carries files is an open request, any other drag is
// WebKit's own.
Class dropWebViewClass() {
  static Class made = []() -> Class {
    Class base = webKitClass(@"WKWebView");
    if (base == Nil) {
      return Nil;
    }
    Class sub = objc_allocateClassPair(base, "PSDropWebView", 0);
    if (sub == Nil) {
      return Nil;
    }
    for (NSString *name in @[ @"draggingEntered:", @"draggingUpdated:" ]) {
      const SEL selector = NSSelectorFromString(name);
      const IMP original = class_getMethodImplementation(base, selector);
      class_addMethod(sub, selector,
                      imp_implementationWithBlock(^NSDragOperation(id receiver, id sender) {
                        if (droppedFileURLs(sender).count > 0) {
                          return NSDragOperationCopy;
                        }
                        return original != nullptr
                                   ? ((NSDragOperation(*)(id, SEL, id))original)(receiver, selector, sender)
                                   : NSDragOperationNone;
                      }),
                      "Q@:@");
    }
    const std::string boolMethod = std::string(@encode(BOOL)) + "@:@";
    const SEL prepare = NSSelectorFromString(@"prepareForDragOperation:");
    const IMP originalPrepare = class_getMethodImplementation(base, prepare);
    class_addMethod(sub, prepare,
                    imp_implementationWithBlock(^BOOL(id receiver, id sender) {
                      if (droppedFileURLs(sender).count > 0) {
                        return YES;
                      }
                      return originalPrepare != nullptr
                                 ? ((BOOL(*)(id, SEL, id))originalPrepare)(receiver, prepare, sender)
                                 : NO;
                    }),
                    boolMethod.c_str());
    const SEL perform = NSSelectorFromString(@"performDragOperation:");
    const IMP originalPerform = class_getMethodImplementation(base, perform);
    class_addMethod(sub, perform,
                    imp_implementationWithBlock(^BOOL(id receiver, id sender) {
                      NSArray<NSURL *> *urls = droppedFileURLs(sender);
                      if (urls.count > 0) {
                        handleDroppedFiles(urls);
                        return YES;
                      }
                      return originalPerform != nullptr
                                 ? ((BOOL(*)(id, SEL, id))originalPerform)(receiver, perform, sender)
                                 : NO;
                    }),
                    boolMethod.c_str());
    objc_registerClassPair(sub);
    return sub;
  }();
  return made;
}

} // namespace

void evaluateScript(NSView *web, NSString *script, void (^done)(id)) {
  [web performSelector:NSSelectorFromString(@"evaluateJavaScript:completionHandler:")
            withObject:script
            withObject:^(id result, NSError *error) {
              if (done != nil) {
                done(result);
              }
            }];
}

bool previewOn(uint64_t window) {
  const auto it = state().previews.find(window);
  return it != state().previews.end() && it->second;
}

NSScrollView *previewTextScroll(uint64_t window) {
  State &s = state();
  const auto content = s.windowContent.find(window);
  if (content == s.windowContent.end()) {
    return nil;
  }
  const auto scroll = s.scrollViews.find(content->second);
  return scroll != s.scrollViews.end() ? scroll->second : nil;
}

NSString *webLineScript(double total) {
  return [NSString
      stringWithFormat:@"(function(N){%@var y=window.scrollY;if(max>0&&y>=max-1)return N;"
                       @"if(!a.length)return max>0?N*y/max:0;"
                       @"var i=-1;for(var k=0;k<a.length;k++){if(a[k][1]<=y+0.5)i=k;}"
                       @"if(i<0)return a[0][1]>0?y/a[0][1]*a[0][0]:0;"
                       @"var el=N,ey=H;for(var k=i+1;k<a.length;k++){if(a[k][0]>a[i][0]&&a[k][1]>a[i][1]){el=a[k][0];ey=a[k][1];break;}}"
                       @"return ey>a[i][1]?a[i][0]+(y-a[i][1])/(ey-a[i][1])*(el-a[i][0]):a[i][0];})(%f)",
                       WebBlocksScript, total];
}

// A fraction of what the page can scroll (linear scrolling, and snapshot runs scrolling the page).
NSString *webScrollScript(double fraction) {
  return [NSString stringWithFormat:@"(function(){var h=document.documentElement.scrollHeight-window.innerHeight;"
                                    @"window.scrollTo(0,h>0?%f*h:0);})()",
                                    fraction];
}

// The text view follows the page: read where the page is, then move the text view there.
void syncTextFromWeb(uint64_t window) {
  State &s = state();
  if (!scrollsTogether(s)) {
    return;
  }
  const auto web = s.previewWebs.find(window);
  NSScrollView *textScroll = previewTextScroll(window);
  if (web == s.previewWebs.end() || textScroll == nil) {
    return;
  }
  const bool linear = s.previewScrollMode == PS_UI_SCROLL_LINEAR;
  s.previewScriptsPending[window] += 1;
  NSString *script = linear ? WebFractionScript : webLineScript(textLineCount(textScroll.documentView));
  evaluateScript(web->second, script, ^(id result) {
    State &now = state();
    primec::ui::finishPendingScript(now.previewScriptsPending, window);
    NSScrollView *scroll = previewTextScroll(window);
    if (scroll == nil || ![result respondsToSelector:@selector(doubleValue)]) {
      return;
    }
    const double place = [result doubleValue];
    now.previewFraction[window] = place;
    now.previewSyncing[window] = true;
    if (linear) {
      setTextScrollFraction(scroll, std::clamp(place, 0.0, 1.0));
    } else {
      setTextScrollLine(scroll, place);
    }
    now.previewSyncing[window] = false;
  });
}

// The page follows the text cursor: the line it is on is put a third of the page's height below the top.
void syncWebToCursor(NSTextView *view) {
  State &s = state();
  const uint64_t window = handleOf(view.window);
  const auto web = s.previewWebs.find(window);
  if (s.previewScrollMode != PS_UI_SCROLL_CURSOR || web == s.previewWebs.end() || !previewOn(window)) {
    return;
  }
  const NSUInteger index = view.selectedRange.location;
  const LineSpot spot = lineSpotAtIndex(view.string, index);
  const double through =
      spot.length > 0 ? static_cast<double>(std::min(index, spot.start + spot.length) - spot.start) / spot.length : 0;
  s.previewScriptsPending[window] += 1;
  evaluateScript(web->second,
                 webScrollToLineScript(static_cast<double>(spot.line) + through, textLineCount(view), 0.33),
                 ^(id) {
                   primec::ui::finishPendingScript(state().previewScriptsPending, window);
                 });
}

// Every preview goes to the place its (new) scroll mode gives.
void applyScrollModeToPreviews() {
  State &s = state();
  std::vector<uint64_t> windows;
  for (const auto &entry : s.previews) {
    if (entry.second) {
      windows.push_back(entry.first);
    }
  }
  for (const uint64_t window : windows) {
    restorePreviewPosition(window);
  }
}

// True while a page loads or a script runs: a snapshot waits for both (a run's output arrives as it goes).
bool anyPreviewLoading() {
  State &s = state();
  if (!s.scripts.empty()) {
    return true;
  }
  for (const auto &entry : s.previewLoading) {
    if (entry.second) {
      return true;
    }
  }
  for (const auto &entry : s.previewScriptsPending) {
    if (entry.second > 0) {
      return true;
    }
  }
  return false;
}

// Builds the page of the window's text and loads it into its web view.
void renderPreview(uint64_t window) {
  State &s = state();
  const auto web = s.previewWebs.find(window);
  const auto content = s.windowContent.find(window);
  NSTextView *view = content != s.windowContent.end() ? textView(content->second) : nil;
  if (web == s.previewWebs.end() || view == nil) {
    // No page to load (a preview not attached yet renders when it is): nothing for a snapshot to wait for.
    s.previewLoading[window] = false;
    return;
  }
  s.previewLoading[window] = true;
  if (s.previewLoadInFlight[window]) {
    // A load is under way (its first callbacks have not come): this edit waits for it and patches the loaded page.
    s.previewRerender[window] = true;
    return;
  }
  const char *text = view.string.UTF8String;
  NSView *pageView = web->second;
  std::vector<std::string> blocks = primec::ui::markdownToHtmlBlocks(text != nullptr ? text : "");
  const auto shell = s.previewShellLoaded.find(window);
  if (shell != s.previewShellLoaded.end() && shell->second) {
    // The document is loaded: an edit replaces the blocks it changed (the scroll position stays), then the mode puts
    // the position. A page that does not look as planned gets its whole body replaced.
    const std::vector<std::string> &shown = s.previewBlocks[window];
    const primec::ui::BodyPatch patch = primec::ui::planBodyPatch(shown, blocks);
    if (patch.empty()) {
      s.previewBlocks[window] = std::move(blocks);
      s.previewLoading[window] = false;
      return;
    }
    NSString *script = primec::ui::appkit::previewPatchScript(patch, shown.size());
    std::string body;
    for (const std::string &block : blocks) {
      body += block;
    }
    s.previewBlocks[window] = std::move(blocks);
    s.previewScriptsPending[window] += 1;
    evaluateScript(pageView, script, ^(id applied) {
      const auto finish = ^{
        State &after = state();
        primec::ui::finishPendingScript(after.previewScriptsPending, window);
        after.previewLoading[window] = false;
        restorePreviewPosition(window);
      };
      if ([applied respondsToSelector:@selector(intValue)] && [applied intValue] == 1) {
        finish();
        return;
      }
      evaluateScript(pageView, primec::ui::appkit::previewBodyScript(body), ^(id) {
        finish();
      });
    });
    return;
  }
  s.previewBlocks[window] = std::move(blocks);
  s.previewLoadInFlight[window] = true;
  NSString *page = toNSString(primec::ui::markdownPreviewPage(text != nullptr ? text : "").c_str());
  if (s.previewScrollMode == PS_UI_SCROLL_OFF) {
    // A new page starts at the top; an independent page goes back to where it was once it has loaded.
    s.previewScriptsPending[window] += 1;
    evaluateScript(pageView, @"window.scrollY", ^(id y) {
      State &now = state();
      primec::ui::finishPendingScript(now.previewScriptsPending, window);
      now.previewKeepY[window] = [y respondsToSelector:@selector(doubleValue)] ? [y doubleValue] : 0;
      loadPage(window, pageView, page);
    });
    openSnapshotFileOnLoad();
    return;
  }
  loadPage(window, pageView, page);
  openSnapshotFileOnLoad();
}

void dropPreviewState(uint64_t window) {
  State &s = state();
  const auto web = s.previewWebs.find(window);
  if (web != s.previewWebs.end()) {
    [web->second setValue:nil forKey:@"navigationDelegate"];
  }
  const auto observer = s.previewObservers.find(window);
  if (observer != s.previewObservers.end()) {
    [NSNotificationCenter.defaultCenter removeObserver:observer->second];
  }
  s.previews.erase(window);
  s.previewModes.erase(window);
  s.previewPlaceholders.erase(window);
  s.previewSplits.erase(window);
  s.previewWebs.erase(window);
  s.previewLoading.erase(window);
  s.previewNavigation.erase(window);
  s.previewShellLoaded.erase(window);
  s.previewLoadInFlight.erase(window);
  s.previewRerender.erase(window);
  s.previewBlocks.erase(window);
  s.previewNavigations.erase(window);
  s.previewScriptsPending.erase(window);
  s.previewFraction.erase(window);
  s.previewKeepY.erase(window);
  s.previewSyncing.erase(window);
  s.previewObservers.erase(window);
  s.previewRefreshPending.erase(window);
  if (s.previews.empty() && s.previewEventMonitor != nil) {
    [NSEvent removeMonitor:s.previewEventMonitor];
    s.previewEventMonitor = nil;
  }
}

// A web view does not draw itself into an offscreen bitmap: ask it for a snapshot of its own and put that
// where the web view sits in the window's picture.
void drawPreviewWeb(uint64_t window, NSView *view, NSBitmapImageRep *rep) {
  State &s = state();
  const auto found = s.previewWebs.find(window);
  Class configurationClass = webKitClass(@"WKSnapshotConfiguration");
  if (found == s.previewWebs.end() || configurationClass == Nil) {
    return;
  }
  NSView *web = found->second;
  __block NSImage *image = nil;
  __block BOOL done = NO;
  id configuration = [[configurationClass alloc] init];
  [web performSelector:NSSelectorFromString(@"takeSnapshotWithConfiguration:completionHandler:")
            withObject:configuration
            withObject:^(NSImage *taken, NSError *error) {
              image = taken;
              done = YES;
            }];
  NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5];
  while (!done && deadline.timeIntervalSinceNow > 0) {
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
  }
  if (image == nil) {
    std::fprintf(stderr, "native ui: the preview could not be drawn into the snapshot\n");
    return;
  }
  const NSRect place = [web convertRect:web.bounds toView:view];
  NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext.currentContext = context;
  [image drawInRect:place];
  [NSGraphicsContext restoreGraphicsState];
}

void dropOnPreviewWeb(NSView *web, NSString *path) {
  NSPasteboard *board = [NSPasteboard pasteboardWithUniqueName];
  [board clearContents];
  [board writeObjects:@[ [NSURL fileURLWithPath:path] ]];
  PSFakeDrop *drop = [[PSFakeDrop alloc] init];
  drop.draggingPasteboard = board;
  ((NSDragOperation(*)(id, SEL, id))objc_msgSend)(web, NSSelectorFromString(@"draggingEntered:"), drop);
  ((BOOL(*)(id, SEL, id))objc_msgSend)(web, NSSelectorFromString(@"performDragOperation:"), drop);
}

// The web view of a preview whose split view holds a placeholder: made, put in the placeholder's place, and given the
// page. False when WebKit is missing.
bool attachPreviewWeb(uint64_t window) {
  State &s = state();
  const auto placeholder = s.previewPlaceholders.find(window);
  if (placeholder == s.previewPlaceholders.end()) {
    return true;
  }
  Class configurationClass = webKitClass(@"WKWebViewConfiguration");
  Class webClass = dropWebViewClass();
  if (webClass == Nil) {
    webClass = webKitClass(@"WKWebView");
  }
  NSScrollView *scroll = previewTextScroll(window);
  if (configurationClass == Nil || webClass == Nil || scroll == nil) {
    return false;
  }
  @autoreleasepool {
    NSView *spot = placeholder->second;
    id configuration = [[configurationClass alloc] init];
    // The page is fixed text: nothing in it runs.
    [[configuration valueForKey:@"defaultWebpagePreferences"] setValue:@NO forKey:@"allowsContentJavaScript"];
    NSView *web = ((id(*)(id, SEL, NSRect, id))objc_msgSend)([webClass alloc],
                                                             NSSelectorFromString(@"initWithFrame:configuration:"),
                                                             spot.frame, configuration);
    static id delegate = [[previewDelegateClass() alloc] init];
    [web setValue:delegate forKey:@"navigationDelegate"];
    tag(web, window);
    [web registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    [spot.superview replaceSubview:spot with:web];
    s.previewPlaceholders.erase(window);
    s.previewWebs[window] = web;
    // The page follows the text view when it scrolls (the text view follows the page through the monitor).
    scroll.contentView.postsBoundsChangedNotifications = YES;
    s.previewObservers[window] =
        [NSNotificationCenter.defaultCenter addObserverForName:NSViewBoundsDidChangeNotification
                                                        object:scroll.contentView
                                                         queue:nil
                                                    usingBlock:^(NSNotification *) {
                                                      if (!state().previewSyncing[window]) {
                                                        syncWebFromText(window, false);
                                                      }
                                                    }];
    ensurePreviewEventMonitor();
    renderPreview(window);
  }
  return true;
}

#pragma clang diagnostic pop

} // namespace primec::ui::appkit::detail

using namespace primec::ui::appkit::detail;

extern "C" {

// The text view's scroll view is hidden in the preview-only mode (the split view gives the page the whole window).
bool ps_ui_window_set_preview_mode(uint64_t window, int32_t mode) {
  requireOwnerThread("ps_ui_window_set_preview_mode");
  primec::ui::appkit::MemoryPhase memoryPhase("preview");
  if (!usable() || liveWindow(window) == nil || mode < PS_UI_PREVIEW_TEXT || mode > PS_UI_PREVIEW_ONLY) {
    return false;
  }
  if (mode == PS_UI_PREVIEW_TEXT) {
    return ps_ui_window_set_preview(window, false);
  }
  State &s = state();
  if (!previewOn(window) && !ps_ui_window_set_preview(window, true)) {
    return false;
  }
  NSScrollView *scroll = previewTextScroll(window);
  NSSplitView *split = s.previewSplits[window];
  if (scroll == nil || split == nil) {
    return false;
  }
  if (mode == PS_UI_PREVIEW_ONLY) {
    scroll.hidden = YES;
    [split adjustSubviews];
  } else if (scroll.hidden) {
    scroll.hidden = NO;
    [split setPosition:split.bounds.size.width / 2 ofDividerAtIndex:0];
    [liveWindow(window) makeFirstResponder:textView(s.windowContent[window])];
  }
  s.previewModes[window] = mode;
  return true;
}

int32_t ps_ui_window_preview_mode(uint64_t window) {
  requireOwnerThread("ps_ui_window_preview_mode");
  if (!usable() || liveWindow(window) == nil || !previewOn(window)) {
    return PS_UI_PREVIEW_TEXT;
  }
  const auto mode = state().previewModes.find(window);
  return mode != state().previewModes.end() ? mode->second : PS_UI_PREVIEW_SPLIT;
}

bool ps_ui_window_set_preview(uint64_t window, bool on) {
  requireOwnerThread("ps_ui_window_set_preview");
  primec::ui::appkit::MemoryPhase memoryPhase("preview");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil) {
    return false;
  }
  State &s = state();
  const auto content = s.windowContent.find(window);
  NSTextView *view = content != s.windowContent.end() ? textView(content->second) : nil;
  NSScrollView *scroll = previewTextScroll(window);
  if (on == previewOn(window)) {
    return true; // already as asked
  }
  hideOutputPane(window); // the preview lays the window's content out itself
  const NSRect contentRect = primec::ui::appkit::windowBodyRect(window, w);
  if (!on) {
    // The text view alone again.
    if (const auto web = s.previewWebs.find(window); web != s.previewWebs.end()) {
      [web->second removeFromSuperview];
    }
    if (const auto placeholder = s.previewPlaceholders.find(window); placeholder != s.previewPlaceholders.end()) {
      [placeholder->second removeFromSuperview];
    }
    if (scroll != nil) {
      scroll.hidden = NO;
      [scroll removeFromSuperview];
      scroll.frame = contentRect;
      scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
      primec::ui::appkit::setWindowBody(window, w, scroll);
      [w makeFirstResponder:view];
    }
    dropPreviewState(window);
    return true;
  }
  if (view == nil || scroll == nil) {
    return false;
  }
  if (webKitClass(@"WKWebViewConfiguration") == Nil || (dropWebViewClass() == Nil && webKitClass(@"WKWebView") == Nil)) {
    return false;
  }
  @autoreleasepool {
    NSSplitView *split = [[NSSplitView alloc] initWithFrame:contentRect];
    split.vertical = YES;
    split.dividerStyle = NSSplitViewDividerStyleThin;
    split.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    primec::ui::appkit::setWindowBody(window, w, split);
    [split addSubview:scroll];
    // A tab behind the selected one shows no page yet: a plain view holds its place until the tab is first shown,
    // so restoring a session with previews loads no web view for the tabs nobody looks at.
    NSView *placeholder = [[NSView alloc] initWithFrame:contentRect];
    [split addSubview:placeholder];
    [split setPosition:contentRect.size.width / 2 ofDividerAtIndex:0];
    [w makeFirstResponder:view];
    s.previews[window] = true;
    s.previewModes[window] = PS_UI_PREVIEW_SPLIT;
    s.previewSplits[window] = split;
    s.previewPlaceholders[window] = placeholder;
    if (!isBackgroundTab(w)) {
      attachPreviewWeb(window);
    }
  }
  return true;
}

bool ps_ui_window_has_preview(uint64_t window) {
  requireOwnerThread("ps_ui_window_has_preview");
  return usable() && liveWindow(window) != nil && previewOn(window);
}

// Refreshes that follow each other closely (every keystroke) become one page load per run-loop turn.
bool ps_ui_window_refresh_preview(uint64_t window) {
  requireOwnerThread("ps_ui_window_refresh_preview");
  if (!ps_ui_window_has_preview(window)) {
    return false;
  }
  State &s = state();
  if (!s.previewRefreshPending[window]) {
    s.previewRefreshPending[window] = true;
    s.previewLoading[window] = true; // a snapshot waits for the page
    dispatch_async(dispatch_get_main_queue(), ^{
      state().previewRefreshPending[window] = false;
      if (previewOn(window)) {
        renderPreview(window);
      } else {
        state().previewLoading[window] = false;
      }
    });
  }
  return true;
}

bool ps_ui_preview_set_scroll_mode(int32_t mode) {
  requireOwnerThread("ps_ui_preview_set_scroll_mode");
  if (!usable() || mode < PS_UI_SCROLL_OFF || mode > PS_UI_SCROLL_CURSOR) {
    return false;
  }
  state().previewScrollMode = mode;
  applyScrollModeToPreviews();
  return true;
}

} // extern "C"
