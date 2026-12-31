// Timers, images, the data folders and the window size calls of the AppKit backend (the rest of the canvas section of
// NativeUi.h: PS_UI_FEATURE_CANVAS), apart from NativeUiAppKitCanvas.mm so that file stays under the source size limit.

#include "NativeUiAppKitCanvasMisc.h"
#include "NativeUiAppKitState.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <vector>

using namespace primec::ui::appkit::detail;

namespace {

struct ImageReadBuffer {
  int32_t width = 0;
  int32_t height = 0;
  std::vector<uint8_t> bytes;
};

ImageReadBuffer &imageReadBuffer() {
  static ImageReadBuffer instance;
  return instance;
}

} // namespace

extern "C" {

bool ps_ui_open_url(const char *url) {
  requireOwnerThread("ps_ui_open_url");
  NSURL *target = usable() && url != nullptr ? [NSURL URLWithString:toNSString(url)] : nil;
  if (target == nil || !([target.scheme isEqualToString:@"http"] || [target.scheme isEqualToString:@"https"])) {
    return false;
  }
  return [NSWorkspace.sharedWorkspace openURL:target];
}

double ps_ui_event_scroll_x(void) {
  requireOwnerThread("ps_ui_event_scroll_x");
  const State &s = state();
  return usable() && s.current.kind == PS_UI_EVENT_SCROLL ? s.current.scrollX : 0;
}

double ps_ui_event_scroll_y(void) {
  requireOwnerThread("ps_ui_event_scroll_y");
  const State &s = state();
  return usable() && s.current.kind == PS_UI_EVENT_SCROLL ? s.current.scrollY : 0;
}

bool ps_ui_canvas_draw_rgba(uint64_t canvas,
                            double x,
                            double y,
                            double width,
                            double height,
                            int32_t pixelWidth,
                            int32_t pixelHeight,
                            const uint8_t *rgbaBytes,
                            uint32_t byteCount) {
  requireOwnerThread("ps_ui_canvas_draw_rgba");
  (void)canvas;
  (void)x;
  (void)y;
  (void)width;
  (void)height;
  (void)pixelWidth;
  (void)pixelHeight;
  (void)rgbaBytes;
  (void)byteCount;
  return false;
}

bool ps_ui_window_set_content_size(uint64_t window, int32_t width, int32_t height) {
  requireOwnerThread("ps_ui_window_set_content_size");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || width < 0 || height < 0) {
    return false;
  }
  const NSRect frame = w.frame;
  NSRect content = [w contentRectForFrameRect:frame];
  content.size = NSMakeSize(width, height);
  NSRect next = [w frameRectForContentRect:content];
  next.origin.x = frame.origin.x;
  next.origin.y = NSMaxY(frame) - next.size.height;
  [w setFrame:next display:YES animate:w.visible];
  return true;
}

bool ps_ui_window_set_size_limits(uint64_t window, int32_t minWidth, int32_t minHeight, int32_t maxWidth,
                                  int32_t maxHeight) {
  requireOwnerThread("ps_ui_window_set_size_limits");
  NSWindow *w = usable() ? liveWindow(window) : nil;
  if (w == nil || minWidth < 0 || minHeight < 0 || maxWidth < minWidth || maxHeight < minHeight) {
    return false;
  }
  w.contentMinSize = NSMakeSize(minWidth, minHeight);
  w.contentMaxSize = NSMakeSize(maxWidth, maxHeight);
  return true;
}

uint64_t ps_ui_timer_start(int32_t intervalMs) {
  requireOwnerThread("ps_ui_timer_start");
  if (!usable() || intervalMs < 1) {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  NSTimer *timer = [NSTimer timerWithTimeInterval:intervalMs / 1000.0
                                          repeats:YES
                                            block:^(NSTimer *) {
                                              State &s = state();
                                              for (const PendingEvent &event : s.pending) {
                                                if (event.kind == PS_UI_EVENT_TIMER && event.widget == handle) {
                                                  return;
                                                }
                                              }
                                              PendingEvent event;
                                              event.kind = PS_UI_EVENT_TIMER;
                                              event.widget = handle;
                                              s.pending.push_back(event);
                                              wakeEventLoop();
                                            }];
  timer.tolerance = intervalMs / 10000.0;
  [NSRunLoop.mainRunLoop addTimer:timer forMode:NSDefaultRunLoopMode];
  canvasTimers()[handle] = timer;
  return handle;
}

bool ps_ui_timer_stop(uint64_t timer) {
  requireOwnerThread("ps_ui_timer_stop");
  auto it = canvasTimers().find(timer);
  if (!usable() || it == canvasTimers().end()) {
    return false;
  }
  [it->second invalidate];
  canvasTimers().erase(it);
  return true;
}

double ps_ui_clock_ms(void) { return CACurrentMediaTime() * 1000.0; }

double ps_ui_unix_time(void) {
  return NSDate.date.timeIntervalSince1970;
}

uint64_t ps_ui_image_load(const char *path) {
  const State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) ||
      s.quitting.load(std::memory_order_acquire) || path == nullptr || *path == '\0') {
    return 0;
  }
  @autoreleasepool {
    NSImage *image = [[NSImage alloc] initWithContentsOfFile:toNSString(path)];
    if (image == nil || !image.valid) {
      return 0;
    }
    const uint64_t handle = state().nextHandle.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(canvasImageMutex());
    canvasImages()[handle] = image;
    return handle;
  }
}

bool ps_ui_image_free(uint64_t image) {
  const State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) ||
      s.quitting.load(std::memory_order_acquire)) {
    return false;
  }
  std::lock_guard<std::mutex> lock(canvasImageMutex());
  canvasAccents().erase(image);
  return canvasImages().erase(image) > 0;
}

uint64_t ps_ui_image_accent(uint64_t image) {
  const State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) ||
      s.quitting.load(std::memory_order_acquire)) {
    return 0;
  }
  NSImage *target = nil;
  {
    std::lock_guard<std::mutex> lock(canvasImageMutex());
    auto it = canvasImages().find(image);
    if (it == canvasImages().end()) {
      return 0;
    }
    auto known = canvasAccents().find(image);
    if (known != canvasAccents().end()) {
      return known->second;
    }
    target = it->second;
  }
  // Draw the image small with Core Graphics (thread-safe, avoids AppKit NSGraphicsContext) and keep the hue most of
  // its saturated, bright pixels share; the accent is their average.
  uint32_t accent = 0;
  @autoreleasepool {
    constexpr int Side = 24;
    std::vector<unsigned char> pixels(Side * Side * 4, 0);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(pixels.data(),
                                                 Side,
                                                 Side,
                                                 8,
                                                 Side * 4,
                                                 colorSpace,
                                                 kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(colorSpace);
    if (context == nullptr) {
      return 0;
    }
    CGImageRef cgImage = [target CGImageForProposedRect:nil context:nil hints:nil];
    if (cgImage != nullptr) {
      CGContextDrawImage(context, CGRectMake(0, 0, Side, Side), cgImage);
    }
    CGContextRelease(context);
    double weight[12] = {0};
    double sum[12][3] = {{0}};
    double allWeight = 0;
    double all[3] = {0, 0, 0};
    for (int i = 0; i < Side * Side; ++i) {
      const double r = pixels[i * 4] / 255.0, g = pixels[i * 4 + 1] / 255.0, b = pixels[i * 4 + 2] / 255.0;
      const double maxC = std::max({r, g, b}), minC = std::min({r, g, b});
      const double saturation = maxC > 0 ? (maxC - minC) / maxC : 0;
      double hue = 0;
      if (maxC > minC) {
        if (maxC == r) {
          hue = std::fmod((g - b) / (maxC - minC), 6.0);
        } else if (maxC == g) {
          hue = (b - r) / (maxC - minC) + 2;
        } else {
          hue = (r - g) / (maxC - minC) + 4;
        }
        if (hue < 0) {
          hue += 6;
        }
      }
      const int bucket = std::clamp(static_cast<int>(hue * 2), 0, 11);
      const double w = saturation * saturation * maxC + 0.001;
      weight[bucket] += w;
      sum[bucket][0] += r * w, sum[bucket][1] += g * w, sum[bucket][2] += b * w;
      allWeight += 1;
      all[0] += r, all[1] += g, all[2] += b;
    }
    int best = 0;
    for (int i = 1; i < 12; ++i) {
      if (weight[i] > weight[best]) {
        best = i;
      }
    }
    double r = 0.5, g = 0.5, b = 0.5;
    if (weight[best] > 0.05 * Side * Side * 0.1) {
      r = sum[best][0] / weight[best], g = sum[best][1] / weight[best], b = sum[best][2] / weight[best];
    } else if (allWeight > 0) {
      r = all[0] / allWeight, g = all[1] / allWeight, b = all[2] / allWeight;
    }
    auto channel = [](double v) { return static_cast<uint32_t>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5); };
    accent = (channel(r) << 24) | (channel(g) << 16) | (channel(b) << 8) | 0xff;
  }
  std::lock_guard<std::mutex> lock(canvasImageMutex());
  if (canvasImages().find(image) != canvasImages().end()) {
    canvasAccents()[image] = accent;
  }
  return accent;
}

bool ps_ui_image_read_begin(const char *path) {
  requireOwnerThread("ps_ui_image_read_begin");
  ImageReadBuffer &buf = imageReadBuffer();
  buf.width = 0;
  buf.height = 0;
  buf.bytes.clear();
  if (!usable() || path == nullptr || *path == '\0') {
    return false;
  }
  @autoreleasepool {
    NSImage *image = [[NSImage alloc] initWithContentsOfFile:toNSString(path)];
    if (image == nil || !image.valid) {
      return false;
    }
    CGImageRef cgImage = [image CGImageForProposedRect:nil context:nil hints:nil];
    if (cgImage == nullptr) {
      return false;
    }
    const size_t w = CGImageGetWidth(cgImage);
    const size_t h = CGImageGetHeight(cgImage);
    constexpr size_t kMaxDim = 16384;
    if (w == 0 || h == 0 || w > kMaxDim || h > kMaxDim ||
        w * h > static_cast<size_t>(INT32_MAX / 4)) {
      return false;
    }
    std::vector<uint8_t> pixels(w * h * 4, 0);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(
        pixels.data(),
        w,
        h,
        8,
        w * 4,
        colorSpace,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(colorSpace);
    if (context == nullptr) {
      return false;
    }
    CGContextDrawImage(context, CGRectMake(0, 0, w, h), cgImage);
    CGContextRelease(context);
    for (size_t i = 0; i < w * h; ++i) {
      const uint8_t a = pixels[i * 4 + 3];
      if (a > 0 && a < 255) {
        const uint32_t half = a / 2;
        pixels[i * 4 + 0] =
            static_cast<uint8_t>(std::min<uint32_t>(255, (pixels[i * 4 + 0] * 255u + half) / a));
        pixels[i * 4 + 1] =
            static_cast<uint8_t>(std::min<uint32_t>(255, (pixels[i * 4 + 1] * 255u + half) / a));
        pixels[i * 4 + 2] =
            static_cast<uint8_t>(std::min<uint32_t>(255, (pixels[i * 4 + 2] * 255u + half) / a));
      }
    }
    buf.width = static_cast<int32_t>(w);
    buf.height = static_cast<int32_t>(h);
    buf.bytes = std::move(pixels);
    return true;
  }
}

int32_t ps_ui_image_read_width(void) {
  requireOwnerThread("ps_ui_image_read_width");
  if (!usable()) {
    return 0;
  }
  return imageReadBuffer().width;
}

int32_t ps_ui_image_read_height(void) {
  requireOwnerThread("ps_ui_image_read_height");
  if (!usable()) {
    return 0;
  }
  return imageReadBuffer().height;
}

int32_t ps_ui_image_read_byte(int32_t index) {
  requireOwnerThread("ps_ui_image_read_byte");
  if (!usable() || index < 0) {
    return -1;
  }
  const ImageReadBuffer &buf = imageReadBuffer();
  if (static_cast<size_t>(index) >= buf.bytes.size()) {
    return -1;
  }
  return static_cast<int32_t>(buf.bytes[static_cast<size_t>(index)]);
}

void ps_ui_image_read_end(void) {
  requireOwnerThread("ps_ui_image_read_end");
  ImageReadBuffer &buf = imageReadBuffer();
  buf.width = 0;
  buf.height = 0;
  buf.bytes.clear();
  buf.bytes.shrink_to_fit();
}

const char *ps_ui_data_folder(void) {
  requireOwnerThread("ps_ui_data_folder");
  State &s = state();
  s.returnedText.clear();
  if (!usable()) {
    return s.returnedText.c_str();
  }
  // PS_UI_DATA_DIR names the folder instead, as on the headless backend, so a test run leaves the user's data alone.
  if (const char *folder = std::getenv("PS_UI_DATA_DIR"); folder != nullptr && *folder != '\0') {
    [NSFileManager.defaultManager createDirectoryAtPath:toNSString(folder)
                            withIntermediateDirectories:YES
                                             attributes:nil
                                                  error:nil];
    s.returnedText = folder;
    return s.returnedText.c_str();
  }
  NSString *name = NSBundle.mainBundle.infoDictionary[@"CFBundleName"];
  if (name.length == 0) {
    name = NSProcessInfo.processInfo.processName;
  }
  NSURL *support = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                        inDomains:NSUserDomainMask].firstObject;
  if (support == nil) {
    return s.returnedText.c_str();
  }
  NSURL *folder = [support URLByAppendingPathComponent:name isDirectory:YES];
  [NSFileManager.defaultManager createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:nil];
  s.returnedText = folder.path.UTF8String;
  return s.returnedText.c_str();
}

const char *ps_ui_music_folder(void) {
  requireOwnerThread("ps_ui_music_folder");
  State &s = state();
  if (const char *folder = std::getenv("PS_UI_MUSIC_DIR"); usable() && folder != nullptr && *folder != '\0') {
    s.returnedText = folder;
    return s.returnedText.c_str();
  }
  NSURL *music = [NSFileManager.defaultManager URLsForDirectory:NSMusicDirectory inDomains:NSUserDomainMask].firstObject;
  s.returnedText = usable() && music != nil ? music.path.UTF8String : "";
  return s.returnedText.c_str();
}

} // extern "C"
