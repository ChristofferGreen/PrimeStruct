// Custom flipped NSView (`PSTerminalView`) rendering `TerminalScreen` with Dark Mode palette,
// mouse drag/word/line selection, trackpad scrollback, clipboard, and VT100 keyboard translation.

#include "NativeUiAppKitTerminalView.h"

#include "NativeUiAppKitState.h"
#include "primec/ui/TerminalLink.h"

#import <dispatch/dispatch.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace primec::ui;
using namespace primec::ui::appkit::detail;

namespace {

constexpr CGFloat kTerminalPadX = 8.0;
constexpr CGFloat kTerminalPadY = 6.0;

NSColor *srgbByte(uint8_t r, uint8_t g, uint8_t b, CGFloat a = 1.0) {
  return [NSColor colorWithSRGBRed:r / 255.0 green:g / 255.0 blue:b / 255.0 alpha:a];
}

NSColor *ansiIndexedColor(uint8_t index) {
  static NSColor *palette[256] = {nil};
  static bool initialized = false;
  if (!initialized) {
    static constexpr uint8_t kAnsi16[16][3] = {
        {0x1E, 0x22, 0x2A}, {0xF7, 0x76, 0x8E}, {0x9E, 0xCE, 0x6A}, {0xE0, 0xAF, 0x68},
        {0x7A, 0xA2, 0xF7}, {0xBB, 0x9A, 0xF7}, {0x7D, 0xCF, 0xFF}, {0xCB, 0xD5, 0xE1},
        {0x47, 0x55, 0x69}, {0xFF, 0x89, 0x9D}, {0xB9, 0xF2, 0x7C}, {0xFF, 0xD0, 0x80},
        {0x8D, 0xB6, 0xFF}, {0xD0, 0xB3, 0xFF}, {0x97, 0xE5, 0xFF}, {0xF8, 0xFA, 0xFC},
    };
    for (int i = 0; i < 16; ++i) {
      palette[i] = srgbByte(kAnsi16[i][0], kAnsi16[i][1], kAnsi16[i][2]);
    }
    static constexpr uint8_t kCube[6] = {0, 95, 135, 175, 215, 255};
    for (int i = 0; i < 216; ++i) {
      palette[16 + i] = srgbByte(kCube[(i / 36) % 6], kCube[(i / 6) % 6], kCube[i % 6]);
    }
    for (int i = 0; i < 24; ++i) {
      const uint8_t gray = static_cast<uint8_t>(8 + i * 10);
      palette[232 + i] = srgbByte(gray, gray, gray);
    }
    initialized = true;
  }
  return palette[index];
}

NSColor *resolveTerminalColor(const TerminalColor &color, NSColor *fallback, bool brightenStandard) {
  switch (color.kind) {
  case TerminalColor::Kind::Default:
    return fallback;
  case TerminalColor::Kind::Indexed: {
    uint8_t idx = color.index;
    if (brightenStandard && idx < 8) {
      idx = static_cast<uint8_t>(idx + 8);
    }
    return ansiIndexedColor(idx);
  }
  case TerminalColor::Kind::TrueColor:
    return srgbByte(color.r, color.g, color.b);
  }
  return fallback;
}

} // namespace

@implementation PSTerminalView {
  NSFont *_regularFont;
  NSFont *_boldFont;
  NSFont *_italicFont;
  NSFont *_boldItalicFont;
  CGFloat _scrollRemainder;
  BOOL _draggingSelection;
  BOOL _forwardingMouseToPty;
  int _lastPtyMouseRow;
  int _lastPtyMouseCol;
  BOOL _syncTimerArmed;
  uint64_t _syncUpdateGeneration;
  NSTrackingArea *_hoverTrackingArea;
  BOOL _hasHoveredLink;
  int _hoverVisualRow;
  int _hoverStartCol;
  int _hoverEndCol;
  BOOL _mouseInside;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
  self = [super initWithFrame:frameRect];
  if (self != nil) {
    _regularFont = [NSFont monospacedSystemFontOfSize:12.0 weight:NSFontWeightRegular];
    _boldFont = [NSFont monospacedSystemFontOfSize:12.0 weight:NSFontWeightBold];
    NSFontManager *fm = NSFontManager.sharedFontManager;
    _italicFont = [fm convertFont:_regularFont toHaveTrait:NSItalicFontMask] ?: _regularFont;
    _boldItalicFont = [fm convertFont:_boldFont toHaveTrait:NSItalicFontMask] ?: _boldFont;

    const CGFloat sampleW =
        [@"MMMMMMMMMMMMMMMM" sizeWithAttributes:@{NSFontAttributeName : _regularFont}].width / 16.0;
    _cellWidth = std::max<CGFloat>(6.0, sampleW);
    _fontAscent = std::ceil(_regularFont.ascender);
    _cellHeight =
        std::max<CGFloat>(15.0, std::ceil(_regularFont.ascender - _regularFont.descender + _regularFont.leading) + 2.0);
    if (@available(macOS 14.0, *)) {
      self.clipsToBounds = YES;
    }
  }
  return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }

- (BOOL)canSendToPty {
  return _screen != nullptr && _inputSink && (!_isRunningQuery || _isRunningQuery());
}

- (BOOL)becomeFirstResponder {
  const BOOL ok = [super becomeFirstResponder];
  if (ok && [self canSendToPty] && _screen->focusReporting()) {
    _inputSink("\x1b[I");
  }
  self.needsDisplay = YES;
  return ok;
}

- (BOOL)resignFirstResponder {
  const BOOL ok = [super resignFirstResponder];
  if (ok && [self canSendToPty] && _screen->focusReporting()) {
    _inputSink("\x1b[O");
  }
  self.needsDisplay = YES;
  return ok;
}

- (void)resetCursorRects {
  [super resetCursorRects];
  [self addCursorRect:self.bounds
               cursor:(_hasHoveredLink ? NSCursor.pointingHandCursor : NSCursor.IBeamCursor)];
}

- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  if (_hoverTrackingArea != nil) {
    [self removeTrackingArea:_hoverTrackingArea];
  }
  _hoverTrackingArea = [[NSTrackingArea alloc]
      initWithRect:NSZeroRect
           options:(NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                    NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect)
             owner:self
          userInfo:nil];
  [self addTrackingArea:_hoverTrackingArea];
}

- (void)clearHoveredLink {
  if (_hasHoveredLink) {
    _hasHoveredLink = NO;
    [NSCursor.IBeamCursor set];
    [self.window invalidateCursorRectsForView:self];
    self.needsDisplay = YES;
  }
}

- (std::optional<TerminalFileLink>)fileLinkAtLocalPoint:(NSPoint)local visualRow:(int *)outVisualRow {
  if (_screen == nullptr || !NSPointInRect(local, self.bounds)) {
    return std::nullopt;
  }
  const int rows = _screen->rows();
  const int cols = _screen->cols();
  const int rawRow = static_cast<int>(std::floor((local.y - kTerminalPadY) / _cellHeight));
  const int rawCol = static_cast<int>(std::floor((local.x - kTerminalPadX) / _cellWidth));
  if (rawRow < 0 || rawRow >= rows || rawCol < 0 || rawCol >= cols) {
    return std::nullopt;
  }
  const int sbCount = static_cast<int>(_screen->scrollbackSize());
  const int offset = std::clamp(_scrollOffset, 0, sbCount);
  const int visualRow = (sbCount - offset) + rawRow;
  if (outVisualRow != nullptr) {
    *outVisualRow = visualRow;
  }
  return extractTerminalFileLink(_screen->visualLine(visualRow), rawCol);
}

- (void)updateHoveredLinkForLocalPoint:(NSPoint)local modifiers:(NSEventModifierFlags)flags {
  if (!_mouseInside || (flags & NSEventModifierFlagCommand) == 0) {
    [self clearHoveredLink];
    return;
  }
  int visualRow = 0;
  const auto link = [self fileLinkAtLocalPoint:local visualRow:&visualRow];
  if (!link.has_value()) {
    [self clearHoveredLink];
    return;
  }
  const BOOL changed = !_hasHoveredLink || _hoverVisualRow != visualRow ||
                       _hoverStartCol != link->startCol || _hoverEndCol != link->endCol;
  _hasHoveredLink = YES;
  _hoverVisualRow = visualRow;
  _hoverStartCol = link->startCol;
  _hoverEndCol = link->endCol;
  [NSCursor.pointingHandCursor set];
  if (changed) {
    [self.window invalidateCursorRectsForView:self];
    self.needsDisplay = YES;
  }
}

- (void)computeGridRows:(int *)outRows cols:(int *)outCols forSize:(NSSize)size {
  if (size.width <= 2.0 * kTerminalPadX || size.height <= 2.0 * kTerminalPadY) {
    *outRows = TerminalScreen::kDefaultRows;
    *outCols = TerminalScreen::kDefaultCols;
    return;
  }
  *outCols = std::max(2, static_cast<int>(std::floor((size.width - 2.0 * kTerminalPadX) / _cellWidth)));
  *outRows = std::max(1, static_cast<int>(std::floor((size.height - 2.0 * kTerminalPadY) / _cellHeight)));
}

- (void)setFrameSize:(NSSize)newSize {
  [super setFrameSize:newSize];
  if (_screen == nullptr || newSize.width <= 2.0 * kTerminalPadX || newSize.height <= 2.0 * kTerminalPadY) {
    return;
  }
  int rows = TerminalScreen::kDefaultRows;
  int cols = TerminalScreen::kDefaultCols;
  [self computeGridRows:&rows cols:&cols forSize:newSize];
  if (rows != _screen->rows() || cols != _screen->cols()) {
    _screen->resize(rows, cols);
    _scrollOffset = std::clamp(_scrollOffset, 0, static_cast<int>(_screen->scrollbackSize()));
    if (_resizeSink) {
      _resizeSink(rows, cols, newSize);
    }
    self.needsDisplay = YES;
  }
}

- (void)notifyOutputArrived:(int)previousScrollback {
  if (_screen != nullptr && _scrollOffset > 0) {
    const int nowSb = static_cast<int>(_screen->scrollbackSize());
    const int delta = std::max(0, nowSb - previousScrollback);
    _scrollOffset = std::clamp(_scrollOffset + delta, 0, nowSb);
  }
  if (_screen != nullptr && _screen->synchronizedOutput()) {
    if (!_syncTimerArmed) {
      _syncTimerArmed = YES;
      const uint64_t gen = ++_syncUpdateGeneration;
      __weak PSTerminalView *weakSelf = self;
      dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 40 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        PSTerminalView *strong = weakSelf;
        if (strong != nil && strong->_syncUpdateGeneration == gen) {
          strong->_syncTimerArmed = NO;
          strong.needsDisplay = YES;
        }
      });
    }
    return;
  }
  ++_syncUpdateGeneration;
  _syncTimerArmed = NO;
  self.needsDisplay = YES;
}

- (void)clearSelection {
  if (_hasActiveSelection) {
    _hasActiveSelection = NO;
    self.needsDisplay = YES;
  }
}

- (void)orderedSelectionStartRow:(int *)r0 startCol:(int *)c0 endRow:(int *)r1 endCol:(int *)c1 {
  int sr = _selAnchorRow, sc = _selAnchorCol, er = _selEndRow, ec = _selEndCol;
  if (sr > er || (sr == er && sc > ec)) {
    std::swap(sr, er);
    std::swap(sc, ec);
  }
  *r0 = sr;
  *c0 = sc;
  *r1 = er;
  *c1 = ec;
}

- (NSFont *)fontForFlags:(uint8_t)flags {
  const bool bold = (flags & kTerminalStyleBold) != 0;
  const bool italic = (flags & kTerminalStyleItalic) != 0;
  return (bold && italic) ? _boldItalicFont : (bold ? _boldFont : (italic ? _italicFont : _regularFont));
}

- (void)drawRect:(NSRect)dirtyRect {
  dirtyRect = NSIntersectionRect(dirtyRect, self.bounds);
  if (NSIsEmptyRect(dirtyRect)) {
    return;
  }
  [NSGraphicsContext saveGraphicsState];
  NSRectClip(dirtyRect);

  NSColor *defaultBg = srgbByte(0x14, 0x16, 0x1B);
  NSColor *defaultFg = srgbByte(0xE5, 0xE9, 0xF0);
  [defaultBg setFill];
  NSRectFill(dirtyRect);

  if (_screen == nullptr) {
    [NSGraphicsContext restoreGraphicsState];
    return;
  }

  const int rows = _screen->rows();
  const int cols = _screen->cols();
  const int sbCount = static_cast<int>(_screen->scrollbackSize());
  const int offset = std::clamp(_scrollOffset, 0, sbCount);
  const int topVisualRow = sbCount - offset;

  int selR0 = -1, selC0 = -1, selR1 = -1, selC1 = -1;
  if (_hasActiveSelection) {
    [self orderedSelectionStartRow:&selR0 startCol:&selC0 endRow:&selR1 endCol:&selC1];
  }
  NSColor *selectionFill = srgbByte(0x38, 0xBD, 0xF8, 0.28);
  const CGFloat textBaselineOffset =
      std::floor((_cellHeight - (_regularFont.ascender - _regularFont.descender)) * 0.5);

  for (int r = 0; r < rows; ++r) {
    const CGFloat rowY = kTerminalPadY + r * _cellHeight;
    if (rowY + _cellHeight < NSMinY(dirtyRect) || rowY > NSMaxY(dirtyRect)) {
      continue;
    }
    const int visualRow = topVisualRow + r;
    const TerminalLine &line = _screen->visualLine(visualRow);
    const int lineCols = std::min(cols, static_cast<int>(line.size()));

    int bgStart = 0;
    while (bgStart < lineCols) {
      const TerminalCell &c0 = line[static_cast<size_t>(bgStart)];
      const bool inv0 = (c0.flags & kTerminalStyleInverse) != 0;
      NSColor *bg0 = inv0 ? resolveTerminalColor(c0.fg, defaultFg, (c0.flags & kTerminalStyleBold) != 0)
                          : resolveTerminalColor(c0.bg, nil, false);
      int bgEnd = bgStart + 1;
      while (bgEnd < lineCols) {
        const TerminalCell &cn = line[static_cast<size_t>(bgEnd)];
        const bool invN = (cn.flags & kTerminalStyleInverse) != 0;
        if (invN != inv0 || (inv0 ? !(cn.fg == c0.fg) : !(cn.bg == c0.bg))) {
          break;
        }
        ++bgEnd;
      }
      if (bg0 != nil) {
        [bg0 setFill];
        NSRectFill(NSMakeRect(kTerminalPadX + bgStart * _cellWidth, rowY,
                              (bgEnd - bgStart) * _cellWidth, _cellHeight));
      }
      bgStart = bgEnd;
    }

    if (_hasActiveSelection && visualRow >= selR0 && visualRow <= selR1) {
      const int sc = (visualRow == selR0) ? std::clamp(selC0, 0, cols - 1) : 0;
      const int ec = (visualRow == selR1) ? std::clamp(selC1, 0, cols - 1) : (cols - 1);
      if (sc <= ec) {
        [selectionFill setFill];
        NSRectFillUsingOperation(
            NSMakeRect(kTerminalPadX + sc * _cellWidth, rowY, (ec - sc + 1) * _cellWidth, _cellHeight),
            NSCompositingOperationSourceOver);
      }
    }

    int col = 0;
    while (col < lineCols) {
      const TerminalCell &cell = line[static_cast<size_t>(col)];
      if (cell.width == 0 || cell.codepoint == 0 ||
          (cell.codepoint == U' ' && (cell.flags & kTerminalStyleUnderline) == 0)) {
        ++col;
        continue;
      }

      const bool inverse = (cell.flags & kTerminalStyleInverse) != 0;
      const bool bold = (cell.flags & kTerminalStyleBold) != 0;
      NSColor *fg = inverse ? resolveTerminalColor(cell.bg, defaultBg, false)
                            : resolveTerminalColor(cell.fg, defaultFg, bold);
      if ((cell.flags & kTerminalStyleDim) != 0) {
        fg = [fg colorWithAlphaComponent:0.65];
      }
      NSFont *font = [self fontForFlags:cell.flags];

      if (cell.codepoint < 0x80 && cell.width == 1) {
        std::string run;
        int endCol = col;
        while (endCol < lineCols) {
          const TerminalCell &next = line[static_cast<size_t>(endCol)];
          if (next.width != 1 || next.codepoint < 0x20 || next.codepoint >= 0x80 ||
              next.flags != cell.flags || !(next.fg == cell.fg) || !(next.bg == cell.bg)) {
            break;
          }
          run.push_back(static_cast<char>(next.codepoint));
          ++endCol;
        }
        NSString *nsRun = [[NSString alloc] initWithBytes:run.data()
                                                   length:run.size()
                                                 encoding:NSUTF8StringEncoding];
        if (nsRun != nil) {
          [nsRun drawAtPoint:NSMakePoint(kTerminalPadX + col * _cellWidth, rowY + textBaselineOffset)
              withAttributes:@{NSFontAttributeName : font, NSForegroundColorAttributeName : fg}];
        }
        if ((cell.flags & kTerminalStyleUnderline) != 0) {
          [fg setFill];
          NSRectFill(NSMakeRect(kTerminalPadX + col * _cellWidth,
                                rowY + textBaselineOffset + _fontAscent + 1.0,
                                (endCol - col) * _cellWidth, 1.0));
        }
        col = endCol;
      } else {
        std::string utf8;
        appendCodepointUtf8(cell.codepoint, utf8);
        NSString *nsGlyph = [[NSString alloc] initWithBytes:utf8.data()
                                                     length:utf8.size()
                                                   encoding:NSUTF8StringEncoding];
        if (nsGlyph != nil) {
          [nsGlyph drawAtPoint:NSMakePoint(kTerminalPadX + col * _cellWidth, rowY + textBaselineOffset)
                withAttributes:@{NSFontAttributeName : font, NSForegroundColorAttributeName : fg}];
        }
        if ((cell.flags & kTerminalStyleUnderline) != 0) {
          [fg setFill];
          NSRectFill(NSMakeRect(kTerminalPadX + col * _cellWidth,
                                rowY + textBaselineOffset + _fontAscent + 1.0,
                                std::max<int>(1, cell.width) * _cellWidth, 1.0));
        }
        col += std::max<int>(1, cell.width);
      }
    }

    if (_hasHoveredLink && visualRow == _hoverVisualRow) {
      const int ulStart = std::clamp(_hoverStartCol, 0, cols);
      const int ulEnd = std::clamp(_hoverEndCol, ulStart, cols);
      if (ulEnd > ulStart) {
        [srgbByte(0x38, 0xBD, 0xF8) setFill];
        NSRectFill(NSMakeRect(kTerminalPadX + ulStart * _cellWidth,
                              rowY + textBaselineOffset + _fontAscent + 1.0,
                              (ulEnd - ulStart) * _cellWidth, 1.5));
      }
    }
  }

  if (offset == 0 && _screen->cursorVisible()) {
    const int cr = std::clamp(_screen->cursorRow(), 0, rows - 1);
    const int cc = std::clamp(_screen->cursorCol(), 0, cols - 1);
    const TerminalCell &under = _screen->cellAt(cr, cc);
    const int cursorSpan = (under.width == 2 && cc + 1 < cols) ? 2 : 1;
    const NSRect cursorRect = NSMakeRect(kTerminalPadX + cc * _cellWidth,
                                         kTerminalPadY + cr * _cellHeight,
                                         cursorSpan * _cellWidth,
                                         _cellHeight);
    const bool focused = (self.window != nil && self.window.firstResponder == self);
    NSColor *cursorColor = focused ? srgbByte(0x38, 0xBD, 0xF8) : srgbByte(0x33, 0x41, 0x55);
    const TerminalCursorShape shape = _screen->cursorShape();
    if (shape == TerminalCursorShape::Underline) {
      [cursorColor setFill];
      NSRectFill(NSMakeRect(cursorRect.origin.x, NSMaxY(cursorRect) - 2.0, cursorRect.size.width, 2.0));
    } else if (shape == TerminalCursorShape::Bar) {
      [cursorColor setFill];
      NSRectFill(NSMakeRect(cursorRect.origin.x, cursorRect.origin.y, 2.0, cursorRect.size.height));
    } else if (focused) {
      [cursorColor setFill];
      NSRectFill(cursorRect);
      if (under.codepoint > U' ' && under.width != 0) {
        std::string utf8;
        appendCodepointUtf8(under.codepoint, utf8);
        NSString *glyph = [[NSString alloc] initWithBytes:utf8.data()
                                                   length:utf8.size()
                                                 encoding:NSUTF8StringEncoding];
        if (glyph != nil) {
          [glyph drawAtPoint:NSMakePoint(cursorRect.origin.x, cursorRect.origin.y + textBaselineOffset)
              withAttributes:@{
                NSFontAttributeName : [self fontForFlags:under.flags],
                NSForegroundColorAttributeName : defaultBg
              }];
        }
      }
    } else {
      [cursorColor setStroke];
      NSBezierPath *outline = [NSBezierPath bezierPathWithRect:NSInsetRect(cursorRect, 0.75, 0.75)];
      outline.lineWidth = 1.5;
      [outline stroke];
    }
  }

  if (sbCount > 0 && offset > 0) {
    const CGFloat viewH = self.bounds.size.height;
    const CGFloat totalLines = static_cast<CGFloat>(sbCount + rows);
    const CGFloat thumbH = std::max<CGFloat>(20.0, viewH * (static_cast<CGFloat>(rows) / totalLines));
    const CGFloat maxScrollY = std::max<CGFloat>(1.0, viewH - 8.0 - thumbH);
    const CGFloat fractionFromTop =
        static_cast<CGFloat>(sbCount - offset) / static_cast<CGFloat>(std::max(1, sbCount));
    const NSRect thumbRect =
        NSMakeRect(self.bounds.size.width - 7.0, 4.0 + fractionFromTop * maxScrollY, 4.0, thumbH);
    [srgbByte(0x94, 0xA3, 0xB8, 0.42) setFill];
    [[NSBezierPath bezierPathWithRoundedRect:thumbRect xRadius:2.0 yRadius:2.0] fill];
  }
  [NSGraphicsContext restoreGraphicsState];
}

- (void)pointToScreenRow:(int *)outRow col:(int *)outCol forEvent:(NSEvent *)event {
  if (_screen == nullptr) {
    *outRow = 0;
    *outCol = 0;
    return;
  }
  const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
  const int rows = _screen->rows();
  const int cols = _screen->cols();
  *outRow = std::clamp(static_cast<int>(std::floor((local.y - kTerminalPadY) / _cellHeight)), 0, rows - 1);
  *outCol = std::clamp(static_cast<int>(std::floor((local.x - kTerminalPadX) / _cellWidth)), 0, cols - 1);
}

- (void)pointToVisualRow:(int *)outRow col:(int *)outCol forEvent:(NSEvent *)event {
  if (_screen == nullptr) {
    *outRow = 0;
    *outCol = 0;
    return;
  }
  int relRow = 0, col = 0;
  [self pointToScreenRow:&relRow col:&col forEvent:event];
  const int sbCount = static_cast<int>(_screen->scrollbackSize());
  const int offset = std::clamp(_scrollOffset, 0, sbCount);
  *outRow = (sbCount - offset) + relRow;
  *outCol = col;
}

- (void)emitSgrMouseButton:(int)button row:(int)row col:(int)col flags:(NSEventModifierFlags)flags pressed:(BOOL)pressed {
  int cb = button;
  if ((flags & NSEventModifierFlagOption) != 0) {
    cb |= 8;
  }
  if ((flags & NSEventModifierFlagControl) != 0) {
    cb |= 16;
  }
  char buf[32];
  const int n = std::snprintf(buf, sizeof(buf), "\x1b[<%d;%d;%d%c", cb, col + 1, row + 1, pressed ? 'M' : 'm');
  if (n > 0) {
    _inputSink(std::string_view(buf, static_cast<size_t>(n)));
  }
}

- (BOOL)wantsSgrMouseForEvent:(NSEvent *)event {
  return [self canSendToPty] && _screen->mouseTrackingActive() && _screen->sgrMouseMode() &&
         (event.modifierFlags & NSEventModifierFlagShift) == 0;
}

- (void)mouseEntered:(NSEvent *)event {
  _mouseInside = YES;
  const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
  [self updateHoveredLinkForLocalPoint:local modifiers:event.modifierFlags];
}

- (void)mouseMoved:(NSEvent *)event {
  _mouseInside = YES;
  const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
  [self updateHoveredLinkForLocalPoint:local modifiers:event.modifierFlags];
}

- (void)mouseExited:(NSEvent *)event {
  _mouseInside = NO;
  [self clearHoveredLink];
}

- (void)flagsChanged:(NSEvent *)event {
  if (self.window != nil) {
    const NSPoint local =
        [self convertPoint:self.window.mouseLocationOutsideOfEventStream fromView:nil];
    _mouseInside = NSPointInRect(local, self.bounds);
    [self updateHoveredLinkForLocalPoint:local modifiers:event.modifierFlags];
  } else {
    [self clearHoveredLink];
  }
  [super flagsChanged:event];
}

- (void)mouseDown:(NSEvent *)event {
  if (self.window != nil) {
    [self.window makeFirstResponder:self];
  }
  if (_screen == nullptr) {
    return;
  }
  if ((event.modifierFlags & NSEventModifierFlagCommand) != 0) {
    const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
    if (const auto link = [self fileLinkAtLocalPoint:local visualRow:nullptr]; link.has_value()) {
      _draggingSelection = NO;
      _forwardingMouseToPty = NO;
      enqueue(PS_UI_EVENT_TERMINAL_LINK_CLICKED,
              windowOfControl(_handle),
              _handle,
              0,
              formatTerminalFileLinkPayload(*link));
      wakeEventLoop();
      return;
    }
  }
  if ([self wantsSgrMouseForEvent:event]) {
    [self clearSelection];
    _draggingSelection = NO;
    _forwardingMouseToPty = YES;
    int sRow = 0, sCol = 0;
    [self pointToScreenRow:&sRow col:&sCol forEvent:event];
    _lastPtyMouseRow = sRow;
    _lastPtyMouseCol = sCol;
    [self emitSgrMouseButton:0 row:sRow col:sCol flags:event.modifierFlags pressed:YES];
    return;
  }
  _forwardingMouseToPty = NO;
  int vRow = 0, col = 0;
  [self pointToVisualRow:&vRow col:&col forEvent:event];
  if (event.clickCount >= 3) {
    _selAnchorRow = vRow;
    _selAnchorCol = 0;
    _selEndRow = vRow;
    _selEndCol = std::max(0, _screen->cols() - 1);
    _hasActiveSelection = YES;
    _draggingSelection = NO;
    self.needsDisplay = YES;
    return;
  }
  if (event.clickCount == 2) {
    const TerminalLine &line = _screen->visualLine(vRow);
    const int maxC = static_cast<int>(line.size());
    auto isWordChar = [&](int c) {
      if (c < 0 || c >= maxC) {
        return false;
      }
      const char32_t cp = line[static_cast<size_t>(c)].codepoint;
      return cp > U' ' && cp != U'/' && cp != U':' && cp != U'"' && cp != U'\'' &&
             cp != U'(' && cp != U')' && cp != U'[' && cp != U']' && cp != U'{' && cp != U'}';
    };
    int left = col, right = col;
    if (isWordChar(col)) {
      while (left > 0 && isWordChar(left - 1)) {
        --left;
      }
      while (right + 1 < maxC && isWordChar(right + 1)) {
        ++right;
      }
    }
    _selAnchorRow = vRow;
    _selAnchorCol = left;
    _selEndRow = vRow;
    _selEndCol = right;
    _hasActiveSelection = YES;
    _draggingSelection = NO;
    self.needsDisplay = YES;
    return;
  }
  _selAnchorRow = vRow;
  _selAnchorCol = col;
  _selEndRow = vRow;
  _selEndCol = col;
  _hasActiveSelection = NO;
  _draggingSelection = YES;
  self.needsDisplay = YES;
}

- (void)mouseDragged:(NSEvent *)event {
  if (_forwardingMouseToPty) {
    if ([self canSendToPty] && _screen->sgrMouseMode() &&
        (_screen->mouseTrackingButton() || _screen->mouseTrackingAny())) {
      int sRow = 0, sCol = 0;
      [self pointToScreenRow:&sRow col:&sCol forEvent:event];
      if (sRow != _lastPtyMouseRow || sCol != _lastPtyMouseCol) {
        _lastPtyMouseRow = sRow;
        _lastPtyMouseCol = sCol;
        [self emitSgrMouseButton:32 row:sRow col:sCol flags:event.modifierFlags pressed:YES];
      }
    }
    return;
  }
  if (!_draggingSelection) {
    return;
  }
  int vRow = 0, col = 0;
  [self pointToVisualRow:&vRow col:&col forEvent:event];
  if (vRow != _selEndRow || col != _selEndCol || !_hasActiveSelection) {
    _selEndRow = vRow;
    _selEndCol = col;
    _hasActiveSelection = (_selAnchorRow != _selEndRow || _selAnchorCol != _selEndCol);
    self.needsDisplay = YES;
  }
}

- (void)mouseUp:(NSEvent *)event {
  if (_forwardingMouseToPty) {
    _forwardingMouseToPty = NO;
    if ([self canSendToPty] && _screen->sgrMouseMode() && _screen->mouseTrackingActive()) {
      int sRow = 0, sCol = 0;
      [self pointToScreenRow:&sRow col:&sCol forEvent:event];
      [self emitSgrMouseButton:0 row:sRow col:sCol flags:event.modifierFlags pressed:NO];
    }
    return;
  }
  _draggingSelection = NO;
}

- (void)rightMouseDown:(NSEvent *)event {
  if ([self wantsSgrMouseForEvent:event]) {
    int sRow = 0, sCol = 0;
    [self pointToScreenRow:&sRow col:&sCol forEvent:event];
    [self emitSgrMouseButton:2 row:sRow col:sCol flags:event.modifierFlags pressed:YES];
    return;
  }
  [super rightMouseDown:event];
}

- (void)rightMouseUp:(NSEvent *)event {
  if ([self wantsSgrMouseForEvent:event]) {
    int sRow = 0, sCol = 0;
    [self pointToScreenRow:&sRow col:&sCol forEvent:event];
    [self emitSgrMouseButton:2 row:sRow col:sCol flags:event.modifierFlags pressed:NO];
    return;
  }
  [super rightMouseUp:event];
}

- (void)otherMouseDown:(NSEvent *)event {
  if ([self wantsSgrMouseForEvent:event]) {
    int sRow = 0, sCol = 0;
    [self pointToScreenRow:&sRow col:&sCol forEvent:event];
    [self emitSgrMouseButton:1 row:sRow col:sCol flags:event.modifierFlags pressed:YES];
    return;
  }
  [super otherMouseDown:event];
}

- (void)otherMouseUp:(NSEvent *)event {
  if ([self wantsSgrMouseForEvent:event]) {
    int sRow = 0, sCol = 0;
    [self pointToScreenRow:&sRow col:&sCol forEvent:event];
    [self emitSgrMouseButton:1 row:sRow col:sCol flags:event.modifierFlags pressed:NO];
    return;
  }
  [super otherMouseUp:event];
}

- (void)scrollWheel:(NSEvent *)event {
  if (_screen == nullptr) {
    return;
  }
  const CGFloat deltaLines = event.hasPreciseScrollingDeltas ? (event.scrollingDeltaY / _cellHeight)
                                                             : (event.scrollingDeltaY * 3.0);
  _scrollRemainder += deltaLines;
  const int wholeLines = static_cast<int>(std::trunc(_scrollRemainder));
  if (wholeLines == 0) {
    return;
  }
  _scrollRemainder -= wholeLines;

  if ([self wantsSgrMouseForEvent:event]) {
    int sRow = 0, sCol = 0;
    [self pointToScreenRow:&sRow col:&sCol forEvent:event];
    const int btn = (wholeLines > 0) ? 64 : 65;
    const int steps = std::min(std::abs(wholeLines), 16);
    for (int i = 0; i < steps; ++i) {
      [self emitSgrMouseButton:btn row:sRow col:sCol flags:event.modifierFlags pressed:YES];
    }
    return;
  }

  if (_screen->alternateScreen() && _screen->alternateScrollMode() && [self canSendToPty]) {
    const std::string_view seq = (wholeLines > 0)
                                     ? (_screen->appCursorKeys() ? "\x1bOA" : "\x1b[A")
                                     : (_screen->appCursorKeys() ? "\x1bOB" : "\x1b[B");
    const int steps = std::min(std::abs(wholeLines), 16);
    std::string burst;
    burst.reserve(seq.size() * static_cast<size_t>(steps));
    for (int i = 0; i < steps; ++i) {
      burst.append(seq);
    }
    _inputSink(burst);
    return;
  }

  const int maxSb = static_cast<int>(_screen->scrollbackSize());
  if (maxSb <= 0) {
    return;
  }
  const int next = std::clamp(_scrollOffset + wholeLines, 0, maxSb);
  if (next != _scrollOffset) {
    _scrollOffset = next;
    self.needsDisplay = YES;
  }
}

- (BOOL)validateMenuItem:(NSMenuItem *)menuItem {
  const SEL action = menuItem.action;
  if (action == @selector(copy:)) {
    return _hasActiveSelection;
  }
  return (action == @selector(paste:) || action == @selector(selectAll:)) ? YES : NO;
}

- (IBAction)copy:(id)sender {
  if (_screen == nullptr || !_hasActiveSelection) {
    return;
  }
  int r0 = 0, c0 = 0, r1 = 0, c1 = 0;
  [self orderedSelectionStartRow:&r0 startCol:&c0 endRow:&r1 endCol:&c1];
  const std::string selected = _screen->getSelectionText(r0, c0, r1, c1);
  if (!selected.empty()) {
    NSPasteboard *pb = NSPasteboard.generalPasteboard;
    [pb clearContents];
    [pb setString:toNSString(selected.c_str()) forType:NSPasteboardTypeString];
  }
}

- (IBAction)paste:(id)sender {
  if (_screen == nullptr || !_inputSink || (_isRunningQuery && !_isRunningQuery())) {
    return;
  }
  NSString *str = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
  const char *utf8 = str.length > 0 ? str.UTF8String : nullptr;
  if (utf8 == nullptr || *utf8 == '\0') {
    return;
  }
  _scrollOffset = 0;
  [self clearSelection];
  if (_screen->bracketedPaste()) {
    std::string wrapped = "\x1b[200~";
    wrapped += utf8;
    wrapped += "\x1b[201~";
    _inputSink(wrapped);
  } else {
    _inputSink(utf8);
  }
  self.needsDisplay = YES;
}

- (IBAction)selectAll:(id)sender {
  if (_screen == nullptr || _screen->totalLines() <= 0) {
    return;
  }
  _selAnchorRow = 0;
  _selAnchorCol = 0;
  _selEndRow = _screen->totalLines() - 1;
  _selEndCol = std::max(0, _screen->cols() - 1);
  _hasActiveSelection = YES;
  self.needsDisplay = YES;
}

- (void)keyDown:(NSEvent *)event {
  if (_screen == nullptr) {
    return;
  }

  const NSEventModifierFlags flags = event.modifierFlags;
  const bool cmd = (flags & NSEventModifierFlagCommand) != 0;
  const bool ctrl = (flags & NSEventModifierFlagControl) != 0;
  const bool alt = (flags & NSEventModifierFlagOption) != 0;
  const bool shift = (flags & NSEventModifierFlagShift) != 0;
  NSString *ign = event.charactersIgnoringModifiers ?: @"";

  if (cmd && !ctrl && !alt && ign.length == 1) {
    const unichar key = static_cast<unichar>(std::tolower([ign characterAtIndex:0]));
    if (key == 'c') {
      if (_hasActiveSelection) {
        [self copy:nil];
        return;
      }
      [super keyDown:event];
      return;
    }
    if (key == 'v') {
      [self paste:nil];
      return;
    }
    if (key == 'a') {
      [self selectAll:nil];
      return;
    }
    if (key == 'k') {
      ps_ui_terminal_clear(_handle);
      return;
    }
  }
  if (cmd) {
    [super keyDown:event];
    return;
  }

  if (ign.length == 1) {
    const unichar ch = [ign characterAtIndex:0];
    if ((ch == NSPageUpFunctionKey || ch == NSPageDownFunctionKey) &&
        (shift || !_screen->alternateScreen())) {
      const int maxSb = static_cast<int>(_screen->scrollbackSize());
      const int step = std::max(1, _screen->rows() - 2);
      _scrollOffset = std::clamp(_scrollOffset + (ch == NSPageUpFunctionKey ? step : -step), 0, maxSb);
      self.needsDisplay = YES;
      return;
    }
  }

  if (!_inputSink || (_isRunningQuery && !_isRunningQuery())) {
    return;
  }

  auto sendSeq = [&](std::string_view seq) {
    if (_scrollOffset != 0) {
      _scrollOffset = 0;
      self.needsDisplay = YES;
    }
    [self clearSelection];
    _inputSink(seq);
  };

  if (ctrl && ign.length == 1) {
    const unichar raw = [ign characterAtIndex:0];
    if (raw >= 'a' && raw <= 'z') {
      const char c = static_cast<char>(raw - 'a' + 1);
      sendSeq(std::string_view(&c, 1));
      return;
    }
    if (raw >= 'A' && raw <= 'Z') {
      const char c = static_cast<char>(raw - 'A' + 1);
      sendSeq(std::string_view(&c, 1));
      return;
    }
    char ctrlByte = -1;
    switch (raw) {
    case ' ':
    case '@':
    case '2':
      ctrlByte = 0x00;
      break;
    case '[':
    case '3':
      ctrlByte = 0x1B;
      break;
    case '\\':
    case '4':
      ctrlByte = 0x1C;
      break;
    case ']':
    case '5':
      ctrlByte = 0x1D;
      break;
    case '^':
    case '6':
      ctrlByte = 0x1E;
      break;
    case '_':
    case '/':
    case '7':
      ctrlByte = 0x1F;
      break;
    default:
      break;
    }
    if (ctrlByte >= 0) {
      sendSeq(std::string_view(&ctrlByte, 1));
      return;
    }
  }

  if (ign.length == 1) {
    const unichar ch = [ign characterAtIndex:0];
    const bool appCur = _screen->appCursorKeys();
    const int modParam = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
    auto sendArrow = [&](char letter) {
      if (alt && !shift && !ctrl && (letter == 'D' || letter == 'C')) {
        sendSeq(letter == 'D' ? "\x1b" "b" : "\x1b" "f");
        return;
      }
      if (modParam > 1) {
        char buf[16];
        const int n = std::snprintf(buf, sizeof(buf), "\x1b[1;%d%c", modParam, letter);
        sendSeq(std::string_view(buf, static_cast<size_t>(std::max(0, n))));
        return;
      }
      char seq[3] = {'\x1b', appCur ? 'O' : '[', letter};
      sendSeq(std::string_view(seq, 3));
    };

    switch (ch) {
    case NSUpArrowFunctionKey:
      sendArrow('A');
      return;
    case NSDownArrowFunctionKey:
      sendArrow('B');
      return;
    case NSRightArrowFunctionKey:
      sendArrow('C');
      return;
    case NSLeftArrowFunctionKey:
      sendArrow('D');
      return;
    case NSHomeFunctionKey:
      sendSeq(appCur ? "\x1bOH" : "\x1b[H");
      return;
    case NSEndFunctionKey:
      sendSeq(appCur ? "\x1bOF" : "\x1b[F");
      return;
    case NSPageUpFunctionKey:
      sendSeq("\x1b[5~");
      return;
    case NSPageDownFunctionKey:
      sendSeq("\x1b[6~");
      return;
    case NSDeleteFunctionKey:
      sendSeq("\x1b[3~");
      return;
    case NSF1FunctionKey:
      sendSeq("\x1bOP");
      return;
    case NSF2FunctionKey:
      sendSeq("\x1bOQ");
      return;
    case NSF3FunctionKey:
      sendSeq("\x1bOR");
      return;
    case NSF4FunctionKey:
      sendSeq("\x1bOS");
      return;
    case '\r':
    case 0x03:
      sendSeq(alt ? "\x1b\r" : (shift ? "\n" : "\r"));
      return;
    case 0x7F:
    case 0x08:
      sendSeq(alt ? "\x1b\x7f" : "\x7f");
      return;
    case '\t':
    case 0x19:
      sendSeq((shift || ch == 0x19) ? "\x1b[Z" : "\t");
      return;
    case 0x1B:
      sendSeq("\x1b");
      return;
    default:
      break;
    }
  }

  NSString *chars = event.characters;
  if (chars.length == 0) {
    return;
  }
  const unichar first = [chars characterAtIndex:0];
  if (first >= 0xF700 && first <= 0xF8FF) {
    return;
  }
  const char *utf8 = chars.UTF8String;
  if (utf8 != nullptr && *utf8 != '\0') {
    sendSeq(utf8);
  }
}

@end
