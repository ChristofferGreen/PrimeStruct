// Selection inspection (`ps_ui_text_view_selected_text`, `ps_ui_text_view_selection_end_line`),
// undoable find/replace (`ps_ui_text_view_find`, `ps_ui_text_view_replace_text`), and virtual
// end-of-line ghost annotations (`ps_ui_text_view_set_line_annotation`) for AppKit `NSTextView`.

#include "NativeUiAppKitState.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using namespace primec::ui::appkit::detail;

namespace {

struct ProgramSelectionGuard {
  ProgramSelectionGuard() { ++state().programSelecting; }
  ~ProgramSelectionGuard() { --state().programSelecting; }
};

int32_t countNewlinesBefore(NSString *text, NSUInteger limit) {
  const NSUInteger end = std::min<NSUInteger>(limit, text.length);
  unichar buffer[2048];
  NSUInteger from = 0;
  int32_t line = 1;
  while (from < end) {
    const NSUInteger chunk = std::min<NSUInteger>(2048, end - from);
    [text getCharacters:buffer range:NSMakeRange(from, chunk)];
    for (NSUInteger i = 0; i < chunk; ++i) {
      if (buffer[i] == '\n') {
        ++line;
      }
    }
    from += chunk;
  }
  return line;
}

NSRange clampedSelectedRange(NSTextView *v) {
  const NSUInteger len = v.string.length;
  const NSRange raw = v.selectedRange;
  if (raw.location == NSNotFound || raw.location > len) {
    return NSMakeRange(0, 0);
  }
  return NSMakeRange(raw.location, std::min<NSUInteger>(raw.length, len - raw.location));
}

NSRange findMatchRange(NSString *text,
                       NSString *query,
                       NSRange currentSel,
                       bool forward,
                       bool caseSensitive,
                       bool wrap) {
  const NSUInteger totalLen = text.length;
  if (query.length == 0 || totalLen == 0) {
    return NSMakeRange(NSNotFound, 0);
  }
  const NSStringCompareOptions baseOpts =
      caseSensitive ? NSLiteralSearch : NSCaseInsensitiveSearch;

  if (forward) {
    const NSUInteger from = std::min<NSUInteger>(NSMaxRange(currentSel), totalLen);
    if (from < totalLen) {
      const NSRange found =
          [text rangeOfString:query options:baseOpts range:NSMakeRange(from, totalLen - from)];
      if (found.location != NSNotFound && found.length > 0) {
        return found;
      }
    }
    if (wrap && from > 0) {
      const NSRange wrapped =
          [text rangeOfString:query options:baseOpts range:NSMakeRange(0, totalLen)];
      if (wrapped.location != NSNotFound && wrapped.length > 0) {
        return wrapped;
      }
    }
    return NSMakeRange(NSNotFound, 0);
  }

  const NSUInteger before = std::min<NSUInteger>(currentSel.location, totalLen);
  if (before > 0) {
    const NSRange found = [text rangeOfString:query
                                      options:(baseOpts | NSBackwardsSearch)
                                        range:NSMakeRange(0, before)];
    if (found.location != NSNotFound && found.length > 0) {
      return found;
    }
  }
  if (wrap) {
    const NSRange wrapped = [text rangeOfString:query
                                        options:(baseOpts | NSBackwardsSearch)
                                          range:NSMakeRange(0, totalLen)];
    if (wrapped.location != NSNotFound && wrapped.length > 0) {
      return wrapped;
    }
  }
  return NSMakeRange(NSNotFound, 0);
}

int32_t selectFoundMatch(NSTextView *v, NSRange match) {
  if (match.location == NSNotFound || match.length == 0) {
    return 0;
  }
  {
    const ProgramSelectionGuard guard;
    [v setSelectedRange:match];
  }
  [v scrollRangeToVisible:match];
  return countNewlinesBefore(v.string, match.location);
}

std::string sanitizeAnnotationText(const char *text) {
  std::string out(text);
  for (char &ch : out) {
    if (ch == '\n' || ch == '\r') {
      ch = ' ';
    }
  }
  return out;
}

bool findUtf16LineRange(NSString *string,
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

bool computeTextKit2LineGeometry(NSTextLayoutManager *tlm,
                                 NSString *string,
                                 NSUInteger lineStart,
                                 NSUInteger lineContentEnd,
                                 CGFloat fallbackHeight,
                                 NSRect &outLineRect,
                                 CGFloat &outUsedMaxX) {
  NSTextContentManager *content = tlm.textContentManager;
  NSTextRange *docRange = content != nil ? content.documentRange : nil;
  if (content == nil || docRange == nil) {
    return false;
  }
  id<NSTextLocation> docStart = docRange.location;
  const NSUInteger totalLen = string.length;

  if (totalLen == 0) {
    NSTextLayoutFragment *fragment = [tlm textLayoutFragmentForLocation:docStart];
    NSTextLineFragment *first = fragment != nil ? fragment.textLineFragments.firstObject : nil;
    if (fragment != nil && first != nil) {
      const CGRect fragFrame = fragment.layoutFragmentFrame;
      const CGRect typo = first.typographicBounds;
      outLineRect = NSMakeRect(fragFrame.origin.x + typo.origin.x,
                               fragFrame.origin.y + typo.origin.y,
                               0.0,
                               typo.size.height > 0.0 ? typo.size.height : fallbackHeight);
    } else {
      outLineRect = NSMakeRect(0.0, 0.0, 0.0, fallbackHeight);
    }
    outUsedMaxX = 0.0;
    return true;
  }

  if (lineContentEnd > lineStart) {
    id<NSTextLocation> locStart =
        [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(lineStart)];
    id<NSTextLocation> locEnd =
        [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(lineContentEnd)];
    if (locStart == nil || locEnd == nil) {
      return false;
    }
    NSTextLayoutFragment *fragment = [tlm textLayoutFragmentForLocation:locStart];
    if (fragment == nil || fragment.state < NSTextLayoutFragmentStateLayoutAvailable ||
        fragment.textLineFragments.count == 0) {
      NSTextRange *range = [[NSTextRange alloc] initWithLocation:locStart endLocation:locEnd];
      if (range != nil) {
        [tlm ensureLayoutForRange:range];
      }
      fragment = [tlm textLayoutFragmentForLocation:locStart];
    }
    if (fragment == nil || fragment.textLineFragments.count == 0) {
      return false;
    }
    const NSInteger fragOffset =
        [content offsetFromLocation:docStart toLocation:fragment.rangeInElement.location];
    const NSUInteger fragStart = static_cast<NSUInteger>(std::max<NSInteger>(fragOffset, 0));
    const NSUInteger relLast =
        (lineContentEnd - 1) >= fragStart ? (lineContentEnd - 1 - fragStart) : 0;
    NSTextLineFragment *targetLf = nil;
    for (NSTextLineFragment *lf in fragment.textLineFragments) {
      if (lf.characterRange.length > 0 && NSLocationInRange(relLast, lf.characterRange)) {
        targetLf = lf;
        break;
      }
    }
    if (targetLf == nil) {
      for (NSTextLineFragment *lf in [fragment.textLineFragments reverseObjectEnumerator]) {
        if (lf.characterRange.length > 0) {
          targetLf = lf;
          break;
        }
      }
    }
    if (targetLf == nil) {
      targetLf = fragment.textLineFragments.firstObject;
    }
    const CGRect fragFrame = fragment.layoutFragmentFrame;
    const CGRect typo = targetLf.typographicBounds;
    outLineRect = NSMakeRect(fragFrame.origin.x + typo.origin.x,
                             fragFrame.origin.y + typo.origin.y,
                             typo.size.width,
                             typo.size.height > 0.0 ? typo.size.height : fallbackHeight);
    const NSUInteger relEnd = lineContentEnd >= fragStart ? (lineContentEnd - fragStart) : 0;
    CGFloat contentWidth = typo.size.width;
    if (relEnd >= targetLf.characterRange.location && relEnd <= NSMaxRange(targetLf.characterRange)) {
      const CGFloat endX = [targetLf locationForCharacterAtIndex:static_cast<NSInteger>(relEnd)].x;
      if (std::isfinite(endX) && endX > 0.0) {
        contentWidth = std::max<CGFloat>(contentWidth, endX);
      }
    }
    outUsedMaxX = fragFrame.origin.x + typo.origin.x + std::max<CGFloat>(0.0, contentWidth);
    return true;
  }

  outUsedMaxX = 0.0;
  if (lineStart < totalLen) {
    id<NSTextLocation> locStart =
        [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(lineStart)];
    id<NSTextLocation> locNext =
        [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(lineStart + 1)];
    if (locStart == nil) {
      return false;
    }
    NSTextLayoutFragment *fragment = [tlm textLayoutFragmentForLocation:locStart];
    if ((fragment == nil || fragment.state < NSTextLayoutFragmentStateLayoutAvailable) &&
        locNext != nil) {
      NSTextRange *range = [[NSTextRange alloc] initWithLocation:locStart endLocation:locNext];
      if (range != nil) {
        [tlm ensureLayoutForRange:range];
      }
      fragment = [tlm textLayoutFragmentForLocation:locStart];
    }
    if (fragment == nil) {
      return false;
    }
    const CGRect fragFrame = fragment.layoutFragmentFrame;
    NSTextLineFragment *first = fragment.textLineFragments.firstObject;
    const CGFloat yOff = first != nil ? first.typographicBounds.origin.y : 0.0;
    const CGFloat h = (first != nil && first.typographicBounds.size.height > 0.0)
                          ? first.typographicBounds.size.height
                          : (fragFrame.size.height > 0.0 ? fragFrame.size.height : fallbackHeight);
    outLineRect = NSMakeRect(fragFrame.origin.x, fragFrame.origin.y + yOff, 0.0, h);
    return true;
  }

  id<NSTextLocation> prevLoc =
      [content locationFromLocation:docStart withOffset:static_cast<NSInteger>(totalLen - 1)];
  if (prevLoc == nil) {
    return false;
  }
  NSTextLayoutFragment *prevFrag = [tlm textLayoutFragmentForLocation:prevLoc];
  if (prevFrag == nil || prevFrag.state < NSTextLayoutFragmentStateLayoutAvailable ||
      prevFrag.textLineFragments.count == 0) {
    NSTextRange *range = [[NSTextRange alloc] initWithLocation:prevLoc
                                                   endLocation:docRange.endLocation];
    if (range != nil) {
      [tlm ensureLayoutForRange:range];
    }
    prevFrag = [tlm textLayoutFragmentForLocation:prevLoc];
  }
  if (prevFrag == nil) {
    return false;
  }
  const CGRect prevFrame = prevFrag.layoutFragmentFrame;
  NSTextLineFragment *lastLf = prevFrag.textLineFragments.lastObject;
  if (lastLf != nil && lastLf.characterRange.length == 0) {
    const CGRect typo = lastLf.typographicBounds;
    outLineRect = NSMakeRect(prevFrame.origin.x + typo.origin.x,
                             prevFrame.origin.y + typo.origin.y,
                             0.0,
                             typo.size.height > 0.0 ? typo.size.height : fallbackHeight);
  } else {
    const CGFloat h = (lastLf != nil && lastLf.typographicBounds.size.height > 0.0)
                          ? lastLf.typographicBounds.size.height
                          : fallbackHeight;
    outLineRect = NSMakeRect(prevFrame.origin.x, CGRectGetMaxY(prevFrame), 0.0, h);
  }
  return true;
}

bool computeTextKit1LineGeometry(NSTextView *view,
                                 NSString *string,
                                 NSUInteger lineStart,
                                 NSUInteger lineContentEnd,
                                 CGFloat fallbackHeight,
                                 NSRect &outLineRect,
                                 CGFloat &outUsedMaxX) {
  NSLayoutManager *lm = view.layoutManager;
  NSTextContainer *tc = view.textContainer;
  if (lm == nil || tc == nil) {
    return false;
  }
  if (lineContentEnd > lineStart) {
    const NSRange charRange = NSMakeRange(lineStart, lineContentEnd - lineStart);
    [lm ensureLayoutForCharacterRange:charRange];
    const NSRange glyphRange =
        [lm glyphRangeForCharacterRange:charRange actualCharacterRange:nullptr];
    if (glyphRange.location == NSNotFound || glyphRange.length == 0) {
      return false;
    }
    const NSUInteger lastGlyph = NSMaxRange(glyphRange) - 1;
    outLineRect = [lm lineFragmentRectForGlyphAtIndex:lastGlyph effectiveRange:nullptr];
    const NSRect usedRect =
        [lm lineFragmentUsedRectForGlyphAtIndex:lastGlyph effectiveRange:nullptr];
    outUsedMaxX = NSMaxX(usedRect);
    return true;
  }

  outUsedMaxX = 0.0;
  if (lineStart < string.length) {
    [lm ensureLayoutForCharacterRange:NSMakeRange(lineStart, 1)];
    const NSUInteger glyphIndex = [lm glyphIndexForCharacterAtIndex:lineStart];
    if (glyphIndex >= lm.numberOfGlyphs) {
      return false;
    }
    outLineRect = [lm lineFragmentRectForGlyphAtIndex:glyphIndex effectiveRange:nullptr];
    return true;
  }

  [lm ensureLayoutForTextContainer:tc];
  outLineRect = lm.extraLineFragmentRect;
  if (NSIsEmptyRect(outLineRect)) {
    if (lm.numberOfGlyphs > 0) {
      const NSRect prev =
          [lm lineFragmentRectForGlyphAtIndex:(lm.numberOfGlyphs - 1) effectiveRange:nullptr];
      outLineRect = NSMakeRect(prev.origin.x,
                               NSMaxY(prev),
                               prev.size.width,
                               prev.size.height > 0.0 ? prev.size.height : fallbackHeight);
    } else {
      outLineRect = NSMakeRect(0.0, 0.0, 0.0, fallbackHeight);
    }
  }
  return true;
}

} // namespace

namespace primec::ui::appkit::detail {

void drawTextViewLineAnnotation(NSTextView *view, NSRect dirtyRect) {
  if (view == nil) {
    return;
  }
  const uint64_t handle = handleOf(view);
  if (handle == 0) {
    return;
  }
  State &s = state();
  const auto it = s.lineAnnotations.find(handle);
  if (it == s.lineAnnotations.end() || it->second.line < 1 || it->second.displayText.empty()) {
    return;
  }

  NSString *string = view.string;
  NSUInteger lineStart = 0;
  NSUInteger lineContentEnd = 0;
  if (!findUtf16LineRange(string, it->second.line, lineStart, lineContentEnd)) {
    return;
  }

  NSFont *baseFont = view.font;
  if (baseFont == nil) {
    const auto fontIt = s.baseFonts.find(handle);
    if (fontIt != s.baseFonts.end()) {
      baseFont = fontIt->second;
    }
  }
  if (baseFont == nil) {
    baseFont = [NSFont monospacedSystemFontOfSize:13.0 weight:NSFontWeightRegular];
  }
  const CGFloat fallbackHeight = std::max<CGFloat>(
      15.0,
      std::ceil(baseFont.ascender - baseFont.descender + std::max<CGFloat>(0.0, baseFont.leading)));

  NSRect lineRect = NSZeroRect;
  CGFloat usedMaxX = 0.0;
  NSTextLayoutManager *tlm = view.textLayoutManager;
  const bool ok = tlm != nil
                      ? computeTextKit2LineGeometry(
                            tlm, string, lineStart, lineContentEnd, fallbackHeight, lineRect, usedMaxX)
                      : computeTextKit1LineGeometry(
                            view, string, lineStart, lineContentEnd, fallbackHeight, lineRect, usedMaxX);
  if (!ok) {
    return;
  }

  const NSPoint origin = view.textContainerOrigin;
  const CGFloat lineTop = origin.y + lineRect.origin.y;
  const CGFloat lineHeight = lineRect.size.height > 0.0 ? lineRect.size.height : fallbackHeight;
  const NSRect clipRect = NSIntersectionRect(dirtyRect, view.visibleRect);
  if (NSIsEmptyRect(clipRect) || lineTop + lineHeight < NSMinY(clipRect) ||
      lineTop > NSMaxY(clipRect)) {
    return;
  }

  const CGFloat drawX = origin.x + usedMaxX + 26.0;
  if (drawX >= NSMaxX(clipRect)) {
    return;
  }

  const CGFloat hintSize = std::max<CGFloat>(11.0, baseFont.pointSize - 1.0);
  NSFont *monoHint = [NSFont monospacedSystemFontOfSize:hintSize weight:NSFontWeightRegular];
  NSFont *hintFont =
      [[NSFontManager sharedFontManager] convertFont:monoHint toHaveTrait:NSItalicFontMask];
  if (hintFont == nil) {
    hintFont = monoHint;
  }

  NSAppearanceName matched = [view.effectiveAppearance
      bestMatchFromAppearancesWithNames:@[ NSAppearanceNameDarkAqua, NSAppearanceNameAqua ]];
  const bool isDark = [matched isEqualToString:NSAppearanceNameDarkAqua];
  NSColor *ghostColor = isDark ? [NSColor colorWithSRGBRed:(0x7C / 255.0)
                                                     green:(0x8A / 255.0)
                                                      blue:(0xA0 / 255.0)
                                                     alpha:0.88]
                               : [NSColor colorWithSRGBRed:(0x64 / 255.0)
                                                     green:(0x74 / 255.0)
                                                      blue:(0x8B / 255.0)
                                                     alpha:0.88];

  NSDictionary *attrs = @{
    NSFontAttributeName : hintFont,
    NSForegroundColorAttributeName : ghostColor,
  };
  NSString *nsHint = toNSString(it->second.displayText.c_str());
  const NSSize hintBounds = [nsHint sizeWithAttributes:attrs];
  const CGFloat drawY = lineTop + std::round((lineHeight - hintBounds.height) * 0.5);

  [NSGraphicsContext saveGraphicsState];
  [NSBezierPath clipRect:clipRect];
  [nsHint drawAtPoint:NSMakePoint(drawX, drawY) withAttributes:attrs];
  [NSGraphicsContext restoreGraphicsState];
}

} // namespace primec::ui::appkit::detail

extern "C" {

const char *ps_ui_text_view_selected_text(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_selected_text");
  State &s = state();
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  @autoreleasepool {
    const NSRange sel = clampedSelectedRange(v);
    if (sel.length == 0) {
      s.returnedText.clear();
    } else {
      const char *utf8 = [v.string substringWithRange:sel].UTF8String;
      s.returnedText = utf8 != nullptr ? utf8 : "";
    }
  }
  return s.returnedText.c_str();
}

int32_t ps_ui_text_view_selection_end_line(uint64_t view) {
  requireOwnerThread("ps_ui_text_view_selection_end_line");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return 0;
  }
  NSString *text = v.string;
  const NSRange sel = clampedSelectedRange(v);
  // For a non-empty selection [start, end), inspect the last selected character (end - 1), so a
  // selection ending immediately after line K's trailing '\n' (column 0 of line K+1) reports line K.
  const NSUInteger effectiveEnd = sel.length > 0 ? (NSMaxRange(sel) - 1) : sel.location;
  return countNewlinesBefore(text, effectiveEnd);
}

int32_t ps_ui_text_view_find(uint64_t view,
                             const char *query,
                             bool forward,
                             bool caseSensitive,
                             bool wrap) {
  requireOwnerThread("ps_ui_text_view_find");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || query == nullptr || *query == '\0') {
    return 0;
  }
  @autoreleasepool {
    NSString *nsQuery = toNSString(query);
    if (nsQuery.length == 0) {
      return 0;
    }
    const NSRange match =
        findMatchRange(v.string, nsQuery, clampedSelectedRange(v), forward, caseSensitive, wrap);
    return selectFoundMatch(v, match);
  }
}

int32_t ps_ui_text_view_replace_text(uint64_t view,
                                     const char *query,
                                     const char *replacement,
                                     bool caseSensitive,
                                     bool replaceAll) {
  requireOwnerThread("ps_ui_text_view_replace_text");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil || !v.isEditable || query == nullptr || *query == '\0' || replacement == nullptr) {
    return 0;
  }
  @autoreleasepool {
    NSString *nsQuery = toNSString(query);
    if (nsQuery.length == 0) {
      return 0;
    }
    NSString *nsRep = toNSString(replacement);
    const NSStringCompareOptions baseOpts =
        caseSensitive ? NSLiteralSearch : NSCaseInsensitiveSearch;

    if (!replaceAll) {
      NSString *text = v.string;
      const NSRange sel = clampedSelectedRange(v);
      const NSRange anchored =
          sel.length > 0
              ? [text rangeOfString:nsQuery options:(baseOpts | NSAnchoredSearch) range:sel]
              : NSMakeRange(NSNotFound, 0);
      const bool selMatches = (anchored.location == sel.location && anchored.length == sel.length);
      if (!selMatches) {
        const NSRange next = findMatchRange(text, nsQuery, sel, true, caseSensitive, true);
        (void)selectFoundMatch(v, next);
        return 0;
      }
      if (![v shouldChangeTextInRange:sel replacementString:nsRep]) {
        return 0;
      }
      [v replaceCharactersInRange:sel withString:nsRep];
      [v didChangeText];
      const NSRange caretAfter = NSMakeRange(sel.location + nsRep.length, 0);
      {
        const ProgramSelectionGuard guard;
        [v setSelectedRange:caretAfter];
      }
      const NSRange next = findMatchRange(v.string, nsQuery, caretAfter, true, caseSensitive, true);
      if (next.location != NSNotFound && next.length > 0) {
        (void)selectFoundMatch(v, next);
      } else {
        [v scrollRangeToVisible:caretAfter];
      }
      return 1;
    }

    NSString *text = v.string;
    const NSUInteger totalLen = text.length;
    std::vector<NSRange> matches;
    NSUInteger searchFrom = 0;
    while (searchFrom < totalLen) {
      const NSRange found = [text rangeOfString:nsQuery
                                        options:baseOpts
                                          range:NSMakeRange(searchFrom, totalLen - searchFrom)];
      if (found.location == NSNotFound || found.length == 0) {
        break;
      }
      matches.push_back(found);
      searchFrom = NSMaxRange(found);
    }
    if (matches.empty()) {
      return 0;
    }

    const NSUInteger spanStart = matches.front().location;
    const NSUInteger spanEnd = NSMaxRange(matches.back());
    const NSRange spanRange = NSMakeRange(spanStart, spanEnd - spanStart);
    NSMutableString *rebuilt =
        [NSMutableString stringWithCapacity:(spanRange.length + matches.size() * nsRep.length)];
    NSUInteger cursor = spanStart;
    for (const NSRange &m : matches) {
      if (m.location > cursor) {
        [rebuilt appendString:[text substringWithRange:NSMakeRange(cursor, m.location - cursor)]];
      }
      [rebuilt appendString:nsRep];
      cursor = NSMaxRange(m);
    }

    if (![v shouldChangeTextInRange:spanRange replacementString:rebuilt]) {
      return 0;
    }
    [v replaceCharactersInRange:spanRange withString:rebuilt];
    [v didChangeText];
    return static_cast<int32_t>(
        std::min<size_t>(matches.size(), static_cast<size_t>(std::numeric_limits<int32_t>::max())));
  }
}

bool ps_ui_text_view_set_line_annotation(uint64_t view, int32_t line, const char *text) {
  requireOwnerThread("ps_ui_text_view_set_line_annotation");
  NSTextView *v = usable() ? textView(view) : nil;
  if (v == nil) {
    return false;
  }
  State &s = state();
  if (line <= 0 || text == nullptr || *text == '\0') {
    if (s.lineAnnotations.erase(view) > 0) {
      v.needsDisplay = YES;
    }
    return true;
  }
  const auto it = s.lineAnnotations.find(view);
  if (it != s.lineAnnotations.end() && it->second.line == line && it->second.rawText == text) {
    return true;
  }
  State::LineAnnotation entry;
  entry.line = line;
  entry.rawText = text;
  entry.displayText = sanitizeAnnotationText(text);
  s.lineAnnotations[view] = std::move(entry);
  v.needsDisplay = YES;
  return true;
}

} // extern "C"
