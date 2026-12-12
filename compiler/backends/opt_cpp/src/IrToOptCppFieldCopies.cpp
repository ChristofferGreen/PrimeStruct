#include "IrToOptCppFieldCopies.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace primec::optcpp {

// A run of field copies is one call: written as a loop, every copy inlined two resolves of its own and the -O2
// compile of a large program spent its time in them. The frame is named by PS_FRAME_ARGS, which the emitter defines
// beside PS_R for the function.
const char *const FieldCopyMacro =
    "#define PS_COPY_FIELDS(dst, src, dstFirst, srcFirst, step, count) \\\n"
    "  ps_copy_fields(rt, PS_FRAME_ARGS, (dst), (src), (dstFirst), (srcFirst), (step), (count))\n";

namespace {

struct FieldCopy {
  std::string_view dst;
  std::string_view src;
  uint64_t dstOffset = 0;
  uint64_t srcOffset = 0;
};

// The length of the address variable at the start of `text`: `frame[N]` or a value variable (`v12`, `a0`); 0 if none.
size_t frameSlotLength(std::string_view text) {
  constexpr std::string_view prefix = "frame[";
  if (text.substr(0, prefix.size()) != prefix) {
    if (text.empty() || (text[0] != 'v' && text[0] != 'a')) {
      return 0;
    }
    size_t at = 1;
    while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
      ++at;
    }
    return at > 1 ? at : 0;
  }
  size_t at = prefix.size();
  const size_t digits = at;
  while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
    ++at;
  }
  if (at == digits || at >= text.size() || text[at] != ']') {
    return 0;
  }
  return at + 1;
}

// `*PS_R(frame[N])` or `*PS_R((frame[N] + Mu))` at the start of `text`; consumes it.
bool parseAddress(std::string_view &text, std::string_view &slot, uint64_t &offset) {
  constexpr std::string_view prefix = "*PS_R(";
  if (text.substr(0, prefix.size()) != prefix) {
    return false;
  }
  text.remove_prefix(prefix.size());
  const bool offsetForm = !text.empty() && text[0] == '(';
  if (offsetForm) {
    text.remove_prefix(1);
  }
  const size_t length = frameSlotLength(text);
  if (length == 0) {
    return false;
  }
  slot = text.substr(0, length);
  text.remove_prefix(length);
  offset = 0;
  if (offsetForm) {
    constexpr std::string_view plus = " + ";
    if (text.substr(0, plus.size()) != plus) {
      return false;
    }
    text.remove_prefix(plus.size());
    size_t at = 0;
    while (at < text.size() && text[at] >= '0' && text[at] <= '9' && at < 15) {
      offset = offset * 10 + static_cast<uint64_t>(text[at] - '0');
      ++at;
    }
    if (at == 0 || at >= text.size() || text[at] != 'u') {
      return false;
    }
    text.remove_prefix(at + 1);
    if (text.empty() || text[0] != ')') {
      return false;
    }
    text.remove_prefix(1);
  }
  if (text.empty() || text[0] != ')') {
    return false;
  }
  text.remove_prefix(1);
  return true;
}

// One line `  *PS_R(..) = *PS_R(..);` (without its newline).
bool parseFieldCopy(std::string_view line, FieldCopy &copy) {
  if (line.substr(0, 2) != "  ") {
    return false;
  }
  line.remove_prefix(2);
  if (!parseAddress(line, copy.dst, copy.dstOffset)) {
    return false;
  }
  constexpr std::string_view assign = " = ";
  if (line.substr(0, assign.size()) != assign) {
    return false;
  }
  line.remove_prefix(assign.size());
  return parseAddress(line, copy.src, copy.srcOffset) && line == ";";
}

} // namespace

std::string compactFieldCopies(const std::string &functionText, bool &used) {
  std::vector<std::string_view> lines;
  std::string_view rest = functionText;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    if (end == std::string_view::npos) {
      lines.push_back(rest);
      break;
    }
    lines.push_back(rest.substr(0, end));
    rest.remove_prefix(end + 1);
  }
  const bool endsWithNewline = !functionText.empty() && functionText.back() == '\n';
  std::string out;
  out.reserve(functionText.size());
  for (size_t i = 0; i < lines.size();) {
    FieldCopy first;
    size_t count = 1;
    uint64_t step = 0;
    if (parseFieldCopy(lines[i], first)) {
      FieldCopy previous = first;
      while (i + count < lines.size()) {
        FieldCopy next;
        if (!parseFieldCopy(lines[i + count], next) || next.dst != first.dst ||
            next.src != first.src || next.dstOffset <= previous.dstOffset) {
          break;
        }
        // One step for both sides, constant along the run.
        const uint64_t nextStep = next.dstOffset - previous.dstOffset;
        if (next.srcOffset < previous.srcOffset ||
            next.srcOffset - previous.srcOffset != nextStep || (count > 1 && nextStep != step)) {
          break;
        }
        step = nextStep;
        previous = next;
        ++count;
      }
    }
    if (count < 2) {
      out.append(lines[i]);
      if (i + 1 < lines.size() || endsWithNewline) {
        out.push_back('\n');
      }
      ++i;
      continue;
    }
    used = true;
    out += "  PS_COPY_FIELDS(" + std::string(first.dst) + ", " + std::string(first.src) + ", " +
           std::to_string(first.dstOffset) + "u, " + std::to_string(first.srcOffset) + "u, " +
           std::to_string(step) + "u, " + std::to_string(count) + "u);\n";
    i += count;
  }
  return out;
}

} // namespace primec::optcpp
