#include "NativeUiHeadlessState.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Selection inspection, undoable find/replace, and periodic main-loop timer (`ps_ui_timer_set`)
// for the headless backend.

namespace primec::ui::headless {
void recordScenario(const std::string &entry);
} // namespace primec::ui::headless

using namespace primec::ui::headless;
using namespace primec::ui::headless::detail;

namespace {

int32_t countNewlinesBefore(std::string_view text, size_t limit) {
  const size_t end = std::min(limit, text.size());
  int32_t line = 1;
  for (size_t i = 0; i < end; ++i) {
    if (text[i] == '\n') {
      ++line;
    }
  }
  return line;
}

bool matchAt(std::string_view haystack, size_t offset, std::string_view needle, bool caseSensitive) {
  if (needle.empty() || offset + needle.size() > haystack.size()) {
    return false;
  }
  if (caseSensitive) {
    return haystack.substr(offset, needle.size()) == needle;
  }
  for (size_t i = 0; i < needle.size(); ++i) {
    const unsigned char a = static_cast<unsigned char>(haystack[offset + i]);
    const unsigned char b = static_cast<unsigned char>(needle[i]);
    if (std::tolower(a) != std::tolower(b)) {
      return false;
    }
  }
  return true;
}

size_t findForwardInRange(std::string_view text,
                          std::string_view query,
                          size_t from,
                          size_t to,
                          bool caseSensitive) {
  if (query.empty() || to > text.size() || from + query.size() > to) {
    return std::string_view::npos;
  }
  const size_t lastStart = to - query.size();
  for (size_t pos = from; pos <= lastStart; ++pos) {
    if (matchAt(text, pos, query, caseSensitive)) {
      return pos;
    }
  }
  return std::string_view::npos;
}

size_t findBackwardInRange(std::string_view text,
                           std::string_view query,
                           size_t limit,
                           bool caseSensitive) {
  const size_t capped = std::min(limit, text.size());
  if (query.empty() || query.size() > capped) {
    return std::string_view::npos;
  }
  for (size_t pos = capped - query.size() + 1; pos-- > 0;) {
    if (matchAt(text, pos, query, caseSensitive)) {
      return pos;
    }
  }
  return std::string_view::npos;
}

int32_t findAndSelectInView(TextView &v,
                            std::string_view query,
                            bool forward,
                            bool caseSensitive,
                            bool wrap) {
  if (query.empty() || v.text.empty()) {
    return 0;
  }
  const size_t lo = std::min(std::min(v.selectionStart, v.selectionEnd), v.text.size());
  const size_t hi = std::min(std::max(v.selectionStart, v.selectionEnd), v.text.size());
  size_t found = std::string_view::npos;

  if (forward) {
    found = findForwardInRange(v.text, query, hi, v.text.size(), caseSensitive);
    if (found == std::string_view::npos && wrap && hi > 0) {
      found = findForwardInRange(v.text, query, 0, v.text.size(), caseSensitive);
    }
  } else {
    found = findBackwardInRange(v.text, query, lo, caseSensitive);
    if (found == std::string_view::npos && wrap) {
      found = findBackwardInRange(v.text, query, v.text.size(), caseSensitive);
    }
  }

  if (found == std::string_view::npos) {
    return 0;
  }
  v.selectionStart = found;
  v.selectionEnd = found + query.size();
  return countNewlinesBefore(v.text, found);
}

void pushFrontTextChanged(uint64_t viewHandle) {
  Action changed;
  changed.kind = Action::Kind::TextChanged;
  changed.handle = viewHandle;
  std::lock_guard<std::mutex> lock(progressBridge().mutex);
  state().actions.push_front(std::move(changed));
}

bool hasQueuedCommandLocked(const State &s, int32_t commandId) {
  return std::any_of(s.actions.begin(), s.actions.end(), [commandId](const Action &a) {
    return a.kind == Action::Kind::Command && a.command == commandId;
  });
}

} // namespace

namespace primec::ui::headless::detail {

bool deliverTimerTick() {
  State &s = state();
  if (s.quitting || s.timerIntervalMs <= 0) {
    return false;
  }
  const int32_t cmd = s.timerCommandId;
  {
    std::lock_guard<std::mutex> lock(progressBridge().mutex);
    if (hasQueuedCommandLocked(s, cmd)) {
      return false;
    }
  }
  setEvent(PS_UI_EVENT_COMMAND, 0, 0, cmd);
  return true;
}

} // namespace primec::ui::headless::detail

namespace primec::ui::headless {

int32_t timerIntervalMs() { return state().timerIntervalMs; }

int32_t timerCommandId() { return state().timerCommandId; }

bool fireTimerTick() {
  State &s = state();
  if (!s.initialized || s.quitting || s.timerIntervalMs <= 0) {
    return false;
  }
  std::lock_guard<std::mutex> lock(progressBridge().mutex);
  if (hasQueuedCommandLocked(s, s.timerCommandId)) {
    return false;
  }
  Action a;
  a.kind = Action::Kind::Command;
  a.command = s.timerCommandId;
  s.actions.push_back(std::move(a));
  return true;
}

void pushTimerTick() {
  recordScenario("timertick");
  Action a;
  a.kind = Action::Kind::TimerTick;
  enqueueAction(std::move(a));
}

int32_t textViewAnnotationLine(uint64_t view) {
  const TextView *v = state().initialized ? textView(view) : nullptr;
  return v != nullptr ? v->annotationLine : 0;
}

std::string textViewAnnotationText(uint64_t view) {
  const TextView *v = state().initialized ? textView(view) : nullptr;
  return v != nullptr ? v->annotationText : std::string();
}

} // namespace primec::ui::headless

extern "C" {

bool ps_ui_timer_set(int32_t intervalMs, int32_t commandId) {
  const std::string call =
      "ps_ui_timer_set(" + std::to_string(intervalMs) + ", " + std::to_string(commandId) + ")";
  if (!usable()) {
    return loggedFlag(call, false);
  }
  State &s = state();
  if (intervalMs <= 0) {
    s.timerIntervalMs = 0;
    s.timerCommandId = 0;
    return loggedFlag(call, true);
  }
  if (s.quitting) {
    return loggedFlag(call, false);
  }
  s.timerIntervalMs = std::max<int32_t>(50, intervalMs);
  s.timerCommandId = commandId;
  return loggedFlag(call, true);
}

const char *ps_ui_text_view_selected_text(uint64_t view) {
  State &s = state();
  const TextView *v = usable() ? textView(view) : nullptr;
  if (v == nullptr) {
    s.returnedText.clear();
  } else {
    const size_t lo = std::min(std::min(v->selectionStart, v->selectionEnd), v->text.size());
    const size_t hi = std::min(std::max(v->selectionStart, v->selectionEnd), v->text.size());
    s.returnedText = hi > lo ? v->text.substr(lo, hi - lo) : std::string();
  }
  return logged("ps_ui_text_view_selected_text(" + std::to_string(view) + ")",
                s.returnedText.c_str(),
                quote(s.returnedText));
}

int32_t ps_ui_text_view_selection_end_line(uint64_t view) {
  const TextView *v = usable() ? textView(view) : nullptr;
  int32_t line = 0;
  if (v != nullptr) {
    const size_t lo = std::min(std::min(v->selectionStart, v->selectionEnd), v->text.size());
    const size_t hi = std::min(std::max(v->selectionStart, v->selectionEnd), v->text.size());
    const size_t effectiveEnd = hi > lo ? (hi - 1) : lo;
    line = countNewlinesBefore(v->text, effectiveEnd);
  }
  return logged("ps_ui_text_view_selection_end_line(" + std::to_string(view) + ")",
                line,
                std::to_string(line));
}

int32_t ps_ui_text_view_find(uint64_t view,
                             const char *query,
                             bool forward,
                             bool caseSensitive,
                             bool wrap) {
  const std::string call = "ps_ui_text_view_find(" + std::to_string(view) + ", " + quote(query) +
                           ", " + flag(forward) + ", " + flag(caseSensitive) + ", " + flag(wrap) +
                           ")";
  TextView *v = usable() ? textView(view) : nullptr;
  if (v == nullptr || query == nullptr || *query == '\0') {
    return logged(call, 0, "0");
  }
  const int32_t line = findAndSelectInView(*v, query, forward, caseSensitive, wrap);
  return logged(call, line, std::to_string(line));
}

int32_t ps_ui_text_view_replace_text(uint64_t view,
                                     const char *query,
                                     const char *replacement,
                                     bool caseSensitive,
                                     bool replaceAll) {
  const std::string call = "ps_ui_text_view_replace_text(" + std::to_string(view) + ", " +
                           quote(query) + ", " + quote(replacement) + ", " + flag(caseSensitive) +
                           ", " + flag(replaceAll) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  if (v == nullptr || !v->editable || query == nullptr || *query == '\0' ||
      replacement == nullptr) {
    return logged(call, 0, "0");
  }
  const std::string_view q(query);
  const std::string_view rep(replacement);

  if (!replaceAll) {
    const size_t lo = std::min(std::min(v->selectionStart, v->selectionEnd), v->text.size());
    const size_t hi = std::min(std::max(v->selectionStart, v->selectionEnd), v->text.size());
    const bool selMatches =
        (hi - lo == q.size()) && matchAt(v->text, lo, q, caseSensitive);
    if (!selMatches) {
      (void)findAndSelectInView(*v, q, true, caseSensitive, true);
      return logged(call, 0, "0");
    }
    v->text.replace(lo, hi - lo, rep);
    v->selectionStart = v->selectionEnd = lo + rep.size();
    v->modified = true;
    v->styles.clear();
    pushFrontTextChanged(view);
    (void)findAndSelectInView(*v, q, true, caseSensitive, true);
    return logged(call, 1, "1");
  }

  std::vector<size_t> matches;
  size_t pos = 0;
  while (pos + q.size() <= v->text.size()) {
    const size_t found = findForwardInRange(v->text, q, pos, v->text.size(), caseSensitive);
    if (found == std::string_view::npos) {
      break;
    }
    matches.push_back(found);
    pos = found + q.size();
  }
  if (matches.empty()) {
    return logged(call, 0, "0");
  }

  const size_t spanStart = matches.front();
  const size_t spanEnd = matches.back() + q.size();
  std::string rebuilt;
  rebuilt.reserve((spanEnd - spanStart) + matches.size() * rep.size());
  size_t cursor = spanStart;
  for (size_t m : matches) {
    if (m > cursor) {
      rebuilt.append(v->text, cursor, m - cursor);
    }
    rebuilt.append(rep);
    cursor = m + q.size();
  }
  v->text.replace(spanStart, spanEnd - spanStart, rebuilt);
  const auto adjustOffset = [&](size_t at) -> size_t {
    if (at <= spanStart) {
      return at;
    }
    if (at >= spanEnd) {
      return at - (spanEnd - spanStart) + rebuilt.size();
    }
    return spanStart + rebuilt.size();
  };
  v->selectionStart = adjustOffset(v->selectionStart);
  v->selectionEnd = adjustOffset(v->selectionEnd);
  v->modified = true;
  v->styles.clear();
  pushFrontTextChanged(view);
  const int32_t replacedCount = static_cast<int32_t>(
      std::min<size_t>(matches.size(), static_cast<size_t>(std::numeric_limits<int32_t>::max())));
  return logged(call, replacedCount, std::to_string(replacedCount));
}

bool ps_ui_text_view_set_line_annotation(uint64_t view, int32_t line, const char *text) {
  const std::string call = "ps_ui_text_view_set_line_annotation(" + std::to_string(view) + ", " +
                           std::to_string(line) + ", " + quote(text) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  if (v == nullptr) {
    return loggedFlag(call, false);
  }
  if (line <= 0 || text == nullptr || *text == '\0') {
    v->annotationLine = 0;
    v->annotationText.clear();
    return loggedFlag(call, true);
  }
  if (v->annotationLine == line && v->annotationText == text) {
    return loggedFlag(call, true);
  }
  v->annotationLine = line;
  v->annotationText = text;
  return loggedFlag(call, true);
}

} // extern "C"
