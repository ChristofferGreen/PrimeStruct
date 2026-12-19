/* The platform's share of a launch, for the image-count guard of PrimeStruct native UI apps (TODO-5603,
 * cmake/NativeUiStartupGuardTest.cmake): a plain AppKit program with one window and one text view, linked against
 * AppKit and Foundation only, that shows nothing on screen (transparent, parked like a snapshot run's window) and exits
 * once its window has been drawn and the images AppKit loads after that have loaded (the loop below says how that is
 * known without a time of the wall clock). The images dyld loads for it are what any AppKit app loads on this macOS; a
 * PrimeStruct app may load only a few more.
 *
 * Build: clang -fobjc-arc -framework AppKit -o reference_app reference_app.m
 */
#import <AppKit/AppKit.h>
#include <mach-o/dyld.h>
#include <string.h>
#include <time.h>

// The CPU time this process has used, in seconds (all threads): it advances with the work the process does, not with
// the time a loaded machine takes to schedule it.
static double cpuSeconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &now);
  return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static double wallSeconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

// Whether the AppKit closure of a text view's first event cycles is loaded: about 480 images (Cocoa, Carbon,
// AddressBook, ContactsUI, ...) that dyld loads in one burst a fraction of a second after the window is shown. Its
// framework Cocoa is the marker.
static BOOL burstLoaded(void) {
  for (uint32_t i = 0, count = _dyld_image_count(); i < count; ++i) {
    const char *name = _dyld_get_image_name(i);
    if (name != NULL && strstr(name, "/Cocoa.framework/") != NULL) {
      return YES;
    }
  }
  return NO;
}

int main(void) {
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    [NSApp finishLaunching];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 880, 480)
                                                   styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                             NSWindowStyleMaskMiniaturizable |
                                                             NSWindowStyleMaskResizable
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    window.releasedWhenClosed = NO;
    window.restorable = NO;
    window.alphaValue = 0;
    window.ignoresMouseEvents = YES;
    window.hasShadow = NO;
    NSScrollView *scroll = [NSTextView scrollableTextView];
    window.contentView = scroll;
    [window orderFrontRegardless];
    NSRect screens = NSZeroRect;
    for (NSScreen *screen in [NSScreen screens]) {
      screens = NSUnionRect(screens, screen.frame);
    }
    [window setFrameOrigin:NSMakePoint(NSMaxX(screens) + 2000, NSMinY(screens))];
    // The program does not end on a time of the wall clock: on a loaded machine the burst of images comes late, and a
    // reference that left at 0.3 s would list 694 images where an idle one lists 1175 (TODO-7962). It runs until the
    // burst has happened and the process has then run 150 ms of CPU without a new image. The CPU bound ends a run on an
    // OS that has no such burst; the wall bound ends one that is starved for good.
    const double startWall = wallSeconds();
    const double startCpu = cpuSeconds();
    uint32_t images = _dyld_image_count();
    double lastChangeCpu = startCpu;
    while (YES) {
      const double wall = wallSeconds() - startWall;
      const double cpu = cpuSeconds() - startCpu;
      const uint32_t now = _dyld_image_count();
      if (now != images) {
        images = now;
        lastChangeCpu = cpuSeconds();
      }
      const BOOL settled = burstLoaded() && cpuSeconds() - lastChangeCpu >= 0.15;
      if (wall >= 0.3 && (settled || cpu >= 3.0 || wall >= 120.0)) {
        break;
      }
      NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                          untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
                                             inMode:NSDefaultRunLoopMode
                                            dequeue:YES];
      if (event != nil) {
        [NSApp sendEvent:event];
      }
    }
  }
  return 0;
}
