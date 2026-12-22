// TextView cursor column, goto position, diagnostic squiggly underlines, and hover tooltips for AppKit.

#include "NativeUiAppKitState.h"

#include "primec/ui/LspClient.h"
#include "primec/ui/TextPosition.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace primec::ui;
using namespace primec::ui::appkit::detail;

namespace {

struct ProgramSelectionGuard {
  ProgramSelectionGuard() { ++state().programSelecting; }
  ~ProgramSelectionGuard() { --state().programSelecting; }
};

struct DiagnosticState {
  std::unordered_map<uint64_t, std::vector<LspDiagnostic>> byView;
  std::unordered_map<uint64_t, NSTrackingArea *> trackingAreas;
  std::unordered_set<uint64_t> activeToolTips;
};

DiagnosticState &diagnosticState() {
  static DiagnosticState instance;
  return instance;
}

NSColor *colorForSeverity(int32_t severity) {
  switch (severity) {
  case 1: // Error: #EF4444
    return [NSColor colorWithSRGBRed:(0xEF / 255.0) green:(0x44 / 255.0) blue:(0x44 / 255.0) alpha:0.95];
  case 2: // Warning: #F59E0B
    return [NSColor colorWithSRGBRed:(0xF5 / 255.0) green:(0x9E / 255.0) blue:(0x0B / 255.0) alpha:0.95];
  default: // Info: #38BDF8
    return [NSColor colorWithSRGBRed:(0x38 / 255.0) green:(0xBD / 255.0) blue:(0xF8 / 255.0) alpha:0.95];
  }
}

bool findUtf16Line(NSString *string,
                   int32_t targetLine,
                   NSUInteger &outStart,
                   NSUInteger &outContentEnd) {
  if (string == nil || targetLine < 1) {
    return false;
  }
  const NSUInteger totalLen = string.length;
  NSUInteger start = 0;
  int32_t currentLine = 1;
  unichar buffer[2048];
  NSUInteger pos = 0;
  while (currentLine < targetLine) {
    if (pos >= totalLen) {
      return false;
    }
    const NSUInteger chunk = std::min<NSUInteger>(2048, totalLen - pos);
    [string getCharacters:buffer range:NSMakeRange(pos, chunk)];
    bool advanced = false;
    for (NSUInteger i = 0; i < chunk; ++i) {
      if (buffer[i] == '\n') {
        ++currentLine;
        start = pos + i + 1;
        if (currentLine == targetLine) {
          pos = start;
          advanced = true;
          break;
        }
      }
    }
    if (!advanced) {
      pos += chunk;
    }
  }
  NSUInteger end = totalLen;
  pos = start;
  while (pos < totalLen) {
    const NSUInteger chunk = std::min<NSUInteger>(2048, totalLen - pos);
    [string getCharacters:buffer range:NSMakeRange(pos, chunk)];
    bool foundNl = false;
    for (NSUInteger i = 0; i < chunk; ++i) {
      if (buffer[i] == '\n') {
        end = pos + i;
        foundNl = true;
        break;
      }
    }
    if (foundNl) {
      break;
    }
    pos += chunk;
  }
  while (end > start && [string characterAtIndex:(end - 1)] == '\r') {
    --end;
  }
  outStart = start;
  outContentEnd = end;
  return true;
}

bool isIdentChar(char c) {
  const unsigned char u = static_cast<unsigned char>(c);
  return std::isalnum(u) || u == '_';
}

NSUInteger utf8ByteToUtf16(const std::string &utf8, size_t bytes) {
  const size_t capped = std::min(bytes, utf8.size());
  if (capped == 0) {
    return 0;
  }
  NSString *head = [[NSString alloc] initWithBytes:utf8.data()
                                            length:capped
                                          encoding:NSUTF8StringEncoding];
  return head != nil ? head.length : 0;
}

bool computeDiagnosticUtf16Range(NSString *string,
                                 const LspDiagnostic &diag,
                                 NSRange &outRange,
                                 bool &outEmptyStub) {
  outEmptyStub = false;
  NSUInteger lineStart = 0;
  NSUInteger lineEnd = 0;
  if (!findUtf16Line(string, diag.line, lineStart, lineEnd)) {
    return false;
  }
  NSString *lineStr = [string substringWithRange:NSMakeRange(lineStart, lineEnd - lineStart)];
  const char *lineCStr = lineStr.UTF8String;
  const std::string lineUtf8 = lineCStr != nullptr ? lineCStr : "";
  const size_t maxBytes = lineUtf8.size();
  const size_t startByte = std::min(static_cast<size_t>(std::max<int32_t>(0, diag.startCol - 1)), maxBytes);
  size_t endByte = (diag.endCol > diag.startCol)
                       ? std::min(static_cast<size_t>(diag.endCol - 1), maxBytes)
                       : startByte;

  if (endByte <= startByte) {
    if (startByte < maxBytes) {
      if (isIdentChar(lineUtf8[startByte])) {
        endByte = startByte;
        while (endByte < maxBytes && isIdentChar(lineUtf8[endByte])) {
          ++endByte;
        }
      } else {
        const unsigned char lead = static_cast<unsigned char>(lineUtf8[startByte]);
        const size_t len = lead < 0x80u ? 1 : lead < 0xE0u ? 2 : lead < 0xF0u ? 3 : 4;
        endByte = std::min(maxBytes, startByte + len);
      }
    } else {
      outRange = NSMakeRange(lineEnd, 0);
      outEmptyStub = true;
      return true;
    }
  }

  const NSUInteger relStart = utf8ByteToUtf16(lineUtf8, startByte);
  const NSUInteger relEnd = utf8ByteToUtf16(lineUtf8, endByte);
  const NSUInteger lineLen = lineEnd - lineStart;
  const NSUInteger clampedStart = std::min(relStart, lineLen);
  const NSUInteger clampedEnd = std::min(std::max(relEnd, clampedStart), lineLen);
  outRange = NSMakeRange(lineStart + clampedStart, clampedEnd - clampedStart);
  outEmptyStub = (outRange.length == 0);
  return true;
}

std::vector<NSRect> diagnosticSpanRects(NSTextView *view,
                                        NSRange charRange,
                                        bool emptyStub,
                                        CGFloat fallbackCharWidth) {
  std::vector<NSRect> rects;
  const NSPoint origin = view.textContainerOrigin;
  const NSUInteger totalLen = view.string.length;
  const CGFloat minWidth = std::max<CGFloat>(6.0, fallbackCharWidth);

  if (NSTextLayoutManager *tlm = view.textLayoutManager) {
    NSTextContentManager *content = tlm.textContentManager;
    NSTextRange *docRange = content != nil ? content.documentRange : nil;
    if (content != nil && docRange != nil) {
      id<NSTextLocation> docStart = docRange.location;
      if (totalLen == 0) {
        NSTextLayoutFragment *frag = [tlm textLayoutFragmentForLocation:docStart];
        NSTextLineFragment *lf = frag != nil ? frag.textLineFragments.firstObject : nil;
        const CGFloat y = (frag != nil && lf != nil)
                              ? (origin.y + frag.layoutFragmentFrame.origin.y + lf.typographicBounds.origin.y)
                              : origin.y;
        const CGFloat h = (lf != nil && lf.typographicBounds.size.height > 0.0)
                              ? lf.typographicBounds.size.height
                              : 16.0;
        rects.push_back(NSMakeRect(origin.x, y, minWidth, h));
        return rects;
      }

      const NSUInteger anchor = std::min<NSUInteger>(charRange.location, totalLen);
      const NSUInteger queryEnd = emptyStub ? anchor : std::min<NSUInteger>(NSMaxRange(charRange), totalLen);
      id<NSTextLocation> locStart =
          [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(anchor)];
      id<NSTextLocation> locEnd =
          [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(queryEnd)];
      if (locStart != nil && locEnd != nil) {
        NSTextRange *searchRange = [[NSTextRange alloc] initWithLocation:locStart endLocation:locEnd];
        NSTextLayoutFragment *frag = [tlm textLayoutFragmentForLocation:locStart];
        if ((frag == nil || frag.state < NSTextLayoutFragmentStateLayoutAvailable) && searchRange != nil) {
          [tlm ensureLayoutForRange:searchRange];
        }

        if (emptyStub) {
          const NSUInteger prev = anchor > 0 ? anchor - 1 : 0;
          id<NSTextLocation> prevLoc =
              [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(prev)];
          NSTextLayoutFragment *ef = prevLoc != nil ? [tlm textLayoutFragmentForLocation:prevLoc] : nil;
          if (ef != nil && ef.textLineFragments.count > 0) {
            const NSInteger fragOff =
                [content offsetFromLocation:docStart toLocation:ef.rangeInElement.location];
            const NSUInteger fragStart = static_cast<NSUInteger>(std::max<NSInteger>(fragOff, 0));
            NSTextLineFragment *lastLf = ef.textLineFragments.lastObject;
            const CGRect ff = ef.layoutFragmentFrame;
            const CGRect typo = lastLf.typographicBounds;
            const NSUInteger rel = anchor >= fragStart ? (anchor - fragStart) : 0;
            CGFloat x = ff.origin.x + typo.origin.x;
            if (rel >= lastLf.characterRange.location && rel <= NSMaxRange(lastLf.characterRange)) {
              const CGFloat lx = [lastLf locationForCharacterAtIndex:static_cast<NSInteger>(rel)].x;
              if (std::isfinite(lx)) {
                x = ff.origin.x + lx;
              }
            } else {
              x += typo.size.width;
            }
            const CGFloat h = typo.size.height > 0.0 ? typo.size.height : 16.0;
            rects.push_back(NSMakeRect(origin.x + x, origin.y + ff.origin.y + typo.origin.y, minWidth, h));
            return rects;
          }
        } else if (searchRange != nil) {
          std::vector<NSRect> *rectsPtr = &rects;
          [tlm enumerateTextLayoutFragmentsFromLocation:locStart
                                                options:NSTextLayoutFragmentEnumerationOptionsNone
                                             usingBlock:^BOOL(NSTextLayoutFragment *fragment) {
            const NSInteger fragOff =
                [content offsetFromLocation:docStart toLocation:fragment.rangeInElement.location];
            const NSUInteger fragStart = static_cast<NSUInteger>(std::max<NSInteger>(fragOff, 0));
            if (fragStart >= queryEnd) {
              return NO;
            }
            const CGRect ff = fragment.layoutFragmentFrame;
            for (NSTextLineFragment *lf in fragment.textLineFragments) {
              const NSRange lr = lf.characterRange;
              const NSUInteger lineAbsStart = fragStart + lr.location;
              const NSUInteger lineAbsEnd = fragStart + NSMaxRange(lr);
              const NSUInteger ovStart = std::max(anchor, lineAbsStart);
              const NSUInteger ovEnd = std::min(queryEnd, lineAbsEnd);
              if (ovEnd <= ovStart) {
                continue;
              }
              const CGFloat x0 =
                  [lf locationForCharacterAtIndex:static_cast<NSInteger>(ovStart - fragStart)].x;
              const CGFloat x1 =
                  [lf locationForCharacterAtIndex:static_cast<NSInteger>(ovEnd - fragStart)].x;
              const CGFloat loX = std::min(x0, x1);
              const CGFloat hiX = std::max(x0, x1);
              const CGFloat w = std::max(minWidth, hiX - loX);
              const CGRect typo = lf.typographicBounds;
              const CGFloat h = typo.size.height > 0.0 ? typo.size.height : 16.0;
              rectsPtr->push_back(
                  NSMakeRect(origin.x + ff.origin.x + loX, origin.y + ff.origin.y + typo.origin.y, w, h));
            }
            return YES;
          }];
          if (!rects.empty()) {
            return rects;
          }
        }
      }
    }
  }

  // TextKit 1 fallback.
  NSLayoutManager *lm = view.layoutManager;
  NSTextContainer *tc = view.textContainer;
  if (lm != nil && tc != nil) {
    if (emptyStub) {
      [lm ensureLayoutForTextContainer:tc];
      if (charRange.location < totalLen) {
        const NSUInteger g = [lm glyphIndexForCharacterAtIndex:charRange.location];
        if (g < lm.numberOfGlyphs) {
          NSRect r = [lm boundingRectForGlyphRange:NSMakeRange(g, 1) inTextContainer:tc];
          rects.push_back(NSMakeRect(origin.x + r.origin.x, origin.y + r.origin.y, minWidth, r.size.height));
          return rects;
        }
      }
      const NSRect extra = lm.extraLineFragmentRect;
      if (!NSIsEmptyRect(extra)) {
        rects.push_back(NSMakeRect(origin.x + extra.origin.x, origin.y + extra.origin.y, minWidth, extra.size.height));
      }
    } else {
      [lm ensureLayoutForCharacterRange:charRange];
      const NSRange glyphs = [lm glyphRangeForCharacterRange:charRange actualCharacterRange:nullptr];
      if (glyphs.location != NSNotFound && glyphs.length > 0) {
        NSRect r = [lm boundingRectForGlyphRange:glyphs inTextContainer:tc];
        rects.push_back(NSMakeRect(origin.x + r.origin.x,
                                   origin.y + r.origin.y,
                                   std::max(minWidth, r.size.width),
                                   r.size.height));
      }
    }
  }
  return rects;
}

void strokeSquiggle(const NSRect &spanRect, NSColor *color) {
  const CGFloat startX = spanRect.origin.x;
  const CGFloat endX = NSMaxX(spanRect);
  if (endX <= startX) {
    return;
  }
  const CGFloat centerY = NSMaxY(spanRect) - 2.0;
  constexpr CGFloat kHalfWave = 2.5;
  constexpr CGFloat kAmp = 1.0; // 2pt peak-to-peak amplitude

  NSBezierPath *path = [NSBezierPath bezierPath];
  path.lineWidth = 1.25;
  path.lineCapStyle = NSLineCapStyleRound;
  path.lineJoinStyle = NSLineJoinStyleRound;

  [path moveToPoint:NSMakePoint(startX, centerY + kAmp)];
  bool up = false;
  for (CGFloat x = startX + kHalfWave; x < endX; x += kHalfWave) {
    [path lineToPoint:NSMakePoint(x, centerY + (up ? kAmp : -kAmp))];
    up = !up;
  }
  [path lineToPoint:NSMakePoint(endX, centerY + (up ? kAmp : -kAmp))];
  [color setStroke];
  [path stroke];
}

CGFloat fallbackCharWidthForView(NSTextView *view) {
  NSFont *font = view.font != nil ? view.font : [NSFont monospacedSystemFontOfSize:13.0 weight:NSFontWeightRegular];
  return std::max<CGFloat>(6.0, std::ceil(font.pointSize * 0.55));
}

} // namespace

namespace primec::ui::appkit::detail {

void drawTextViewDiagnostics(NSTextView *view, NSRect dirtyRect) {
  if (view == nil) {
    return;
  }
  const uint64_t handle = handleOf(view);
  if (handle == 0) {
    return;
  }
  const auto it = diagnosticState().byView.find(handle);
  if (it == diagnosticState().byView.end() || it->second.empty()) {
    return;
  }
  const NSRect clipRect = NSIntersectionRect(dirtyRect, view.visibleRect);
  if (NSIsEmptyRect(clipRect)) {
    return;
  }
  NSString *text = view.string;
  const CGFloat charWidth = fallbackCharWidthForView(view);

  [NSGraphicsContext saveGraphicsState];
  [NSBezierPath clipRect:clipRect];
  for (const LspDiagnostic &diag : it->second) {
    NSRange range = NSMakeRange(0, 0);
    bool emptyStub = false;
    if (!computeDiagnosticUtf16Range(text, diag, range, emptyStub)) {
      continue;
    }
    NSColor *color = colorForSeverity(diag.severity);
    for (const NSRect &rect : diagnosticSpanRects(view, range, emptyStub, charWidth)) {
      if (NSIntersectsRect(rect, clipRect)) {
        strokeSquiggle(rect, color);
      }
    }
  }
  [NSGraphicsContext restoreGraphicsState];
}

void installTextViewDiagnosticTracking(NSTextView *view) {
  if (view == nil) {
    return;
  }
  const uint64_t handle = handleOf(view);
  if (handle == 0) {
    return;
  }
  DiagnosticState &ds = diagnosticState();
  if (const auto oldIt = ds.trackingAreas.find(handle); oldIt != ds.trackingAreas.end()) {
    [view removeTrackingArea:oldIt->second];
    ds.trackingAreas.erase(oldIt);
  }
  const NSTrackingAreaOptions opts = NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                     NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect;
  NSTrackingArea *area = [[NSTrackingArea alloc] initWithRect:NSZeroRect options:opts owner:view userInfo:nil];
  [view addTrackingArea:area];
  ds.trackingAreas[handle] = area;
}

void updateTextViewDiagnosticToolTip(NSTextView *view, NSPoint localPoint) {
  if (view == nil) {
    return;
  }
  const uint64_t handle = handleOf(view);
  if (handle == 0) {
    return;
  }
  DiagnosticState &ds = diagnosticState();
  const auto it = ds.byView.find(handle);
  if (it == ds.byView.end() || it->second.empty()) {
    if (ds.activeToolTips.erase(handle) > 0) {
      view.toolTip = nil;
    }
    return;
  }
  NSString *text = view.string;
  const CGFloat charWidth = fallbackCharWidthForView(view);
  std::string combined;
  for (const LspDiagnostic &diag : it->second) {
    NSRange range = NSMakeRange(0, 0);
    bool emptyStub = false;
    if (!computeDiagnosticUtf16Range(text, diag, range, emptyStub)) {
      continue;
    }
    bool hit = false;
    for (const NSRect &rect : diagnosticSpanRects(view, range, emptyStub, charWidth)) {
      const NSRect hitRect = NSInsetRect(rect, -2.0, -3.0);
      if (NSPointInRect(localPoint, hitRect)) {
        hit = true;
        break;
      }
    }
    if (hit && !diag.message.empty()) {
      if (!combined.empty()) {
        combined += "\n";
      }
      combined += diag.message;
    }
  }
  if (!combined.empty()) {
    view.toolTip = toNSString(combined.c_str());
    ds.activeToolTips.insert(handle);
  } else if (ds.activeToolTips.erase(handle) > 0) {
    view.toolTip = nil;
  }
}

void clearTextViewDiagnosticToolTip(NSTextView *view) {
  if (view == nil) {
    return;
  }
  const uint64_t handle = handleOf(view);
  if (handle != 0 && diagnosticState().activeToolTips.erase(handle) > 0) {
    view.toolTip = nil;
  }
}

void clearTextViewDiagnostics(uint64_t view) {
  DiagnosticState &ds = diagnosticState();
  ds.byView.erase(view);
  ds.trackingAreas.erase(view);
  ds.activeToolTips.erase(view);
}

} // namespace primec::ui::appkit::detail

extern "C" {

int32_t ps_ui_text_view_cursor_column(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_cursor_column");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return 0;
  }
  @autoreleasepool {
    NSString *text = v.string;
    const NSUInteger selStart = std::min<NSUInteger>(v.selectedRange.location, text.length);
    NSUInteger lineStart = 0;
    for (NSUInteger i = selStart; i-- > 0;) {
      if ([text characterAtIndex:i] == '\n') {
        lineStart = i + 1;
        break;
      }
    }
    const NSUInteger colLen = selStart >= lineStart ? (selStart - lineStart) : 0;
    const size_t bytes =
        [[text substringWithRange:NSMakeRange(lineStart, colLen)] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    return static_cast<int32_t>(bytes) + 1;
  }
}

bool ps_ui_text_view_goto_position(uint64_t view, int32_t line, int32_t column) {
  requireOwnerThread("ps_ui_text_view_goto_position");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || line < 1 || column < 1) {
    return false;
  }
  @autoreleasepool {
    const char *raw = v.string.UTF8String;
    const std::string utf8 = raw != nullptr ? raw : "";
    size_t byteOffset = 0;
    if (!primec::ui::textPositionOffset(utf8, line, column, byteOffset)) {
      return false;
    }
    const NSUInteger utf16Pos = utf8ByteToUtf16(utf8, byteOffset);
    const NSRange caret = NSMakeRange(std::min<NSUInteger>(utf16Pos, v.string.length), 0);
    {
      const ProgramSelectionGuard guard;
      [v setSelectedRange:caret];
    }
    [v scrollRangeToVisible:caret];
    return true;
  }
}

bool ps_ui_text_view_set_diagnostics(uint64_t view, const char *diagnosticsUs) {
  requireOwnerThread("ps_ui_text_view_set_diagnostics");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  DiagnosticState &ds = diagnosticState();
  auto parsed = parseDiagnosticsUs(diagnosticsUs);
  if (parsed.empty()) {
    ds.byView.erase(view);
    if (ds.activeToolTips.erase(view) > 0) {
      v.toolTip = nil;
    }
  } else {
    ds.byView[view] = std::move(parsed);
  }
  v.needsDisplay = YES;
  return true;
}

} // extern "C"
