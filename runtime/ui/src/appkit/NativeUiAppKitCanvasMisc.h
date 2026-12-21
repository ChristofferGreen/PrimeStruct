#pragma once

// The timers, images and accents the canvas section of the AppKit backend keeps (NativeUiAppKitCanvas.mm owns them,
// NativeUiAppKitCanvasMisc.mm has the calls that use them).

#import <AppKit/AppKit.h>

#include <cstdint>
#include <unordered_map>

namespace primec::ui::appkit::detail {

std::unordered_map<uint64_t, NSTimer *> &canvasTimers();
std::unordered_map<uint64_t, NSImage *> &canvasImages();
std::unordered_map<uint64_t, uint32_t> &canvasAccents();

} // namespace primec::ui::appkit::detail
