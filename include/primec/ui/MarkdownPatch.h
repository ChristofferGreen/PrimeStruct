#pragma once

// What an edit changes in a markdown preview page that is already showing the body of the text before it: the
// blocks at the front and at the back that stay, and the blocks in between that are replaced. Blocks that only moved
// to other source lines stay too, with their data-line numbers shifted. Plain text in and text out, shared by every
// UI backend that patches a page in place.

#include <cstddef>
#include <string>
#include <vector>

namespace primec::ui {

struct BodyPatch {
  size_t keepFront = 0;            // blocks at the front that are identical
  size_t removeCount = 0;          // blocks after them that go
  std::vector<std::string> insert; // the blocks that take their place
  size_t keepBack = 0; // blocks at the back that stay (only their data-line numbers may differ)
  long lineShift = 0;  // added to every data-line of the kept back blocks
  bool empty() const {
    return removeCount == 0 && insert.empty() && lineShift == 0;
  }
};

// The patch that turns the page showing `before` (markdownToHtmlBlocks of the old text) into `after`.
BodyPatch planBodyPatch(const std::vector<std::string> &before,
                        const std::vector<std::string> &after);

} // namespace primec::ui
