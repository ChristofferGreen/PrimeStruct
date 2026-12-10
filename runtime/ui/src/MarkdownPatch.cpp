#include "primec/ui/MarkdownPatch.h"

#include <algorithm>
#include <cstdlib>

namespace primec::ui {

namespace {

constexpr const char *LineAttribute = " data-line=\"";

// A block with its data-line numbers taken out: what is left must match for a block to be the same block, and the
// numbers say how far it moved.
struct Shape {
  std::string text;
  std::vector<long> lines;
};

Shape shapeOf(const std::string &block) {
  Shape shape;
  const std::string marker = LineAttribute;
  size_t at = 0;
  while (true) {
    const size_t found = block.find(marker, at);
    if (found == std::string::npos) {
      shape.text.append(block, at, std::string::npos);
      return shape;
    }
    shape.text.append(block, at, found - at);
    const size_t digits = found + marker.size();
    const size_t close = block.find('"', digits);
    if (close == std::string::npos) {
      shape.text.append(block, found, std::string::npos);
      return shape;
    }
    shape.lines.push_back(std::strtol(block.c_str() + digits, nullptr, 10));
    at = close + 1;
  }
}

} // namespace

BodyPatch planBodyPatch(const std::vector<std::string> &before,
                        const std::vector<std::string> &after) {
  BodyPatch patch;
  const size_t limit = std::min(before.size(), after.size());
  while (patch.keepFront < limit && before[patch.keepFront] == after[patch.keepFront]) {
    ++patch.keepFront;
  }
  // The back: the same blocks, all moved by the same number of lines.
  bool shiftKnown = false;
  while (patch.keepBack < limit - patch.keepFront) {
    const Shape oldShape = shapeOf(before[before.size() - 1 - patch.keepBack]);
    const Shape newShape = shapeOf(after[after.size() - 1 - patch.keepBack]);
    if (oldShape.text != newShape.text || oldShape.lines.size() != newShape.lines.size() ||
        newShape.lines.empty()) {
      break;
    }
    const long shift = newShape.lines[0] - oldShape.lines[0];
    bool uniform = !shiftKnown || shift == patch.lineShift;
    for (size_t k = 1; uniform && k < newShape.lines.size(); ++k) {
      uniform = newShape.lines[k] - oldShape.lines[k] == shift;
    }
    if (!uniform) {
      break;
    }
    shiftKnown = true;
    patch.lineShift = shift;
    ++patch.keepBack;
  }
  patch.removeCount = before.size() - patch.keepFront - patch.keepBack;
  patch.insert.assign(after.begin() + static_cast<std::ptrdiff_t>(patch.keepFront),
                      after.end() - static_cast<std::ptrdiff_t>(patch.keepBack));
  return patch;
}

} // namespace primec::ui
