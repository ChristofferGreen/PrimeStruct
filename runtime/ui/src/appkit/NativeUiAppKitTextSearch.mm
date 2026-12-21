// Selection inspection (`ps_ui_text_view_selected_text`, `ps_ui_text_view_selection_end_line`) and
// undoable find/replace (`ps_ui_text_view_find`, `ps_ui_text_view_replace_text`) for AppKit `NSTextView`.

#include "NativeUiAppKitState.h"

#include <algorithm>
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

} // namespace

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

} // extern "C"
