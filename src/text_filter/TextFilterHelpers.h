#pragma once

#include "TrackedText.h"
#include "primec/testing/TextFilterHelpers.h"

namespace primec::text_filter {

// Follows an `i32` suffix the `implicit-i32` filter wrote. It lets the pipeline tell that suffix from one the user
// wrote; `TextFilterPipeline` removes every marker before it returns the filtered text, so no output carries it.
constexpr char ImplicitSuffixMarker = '\x01';

// The same helpers over tracked text: the result keeps the origins of the bytes it copies from the operand.
Text stripOuterParens(const Text &text);
Text normalizeUnaryOperand(const Text &operand);
Text maybeAppendI32(const Text &token);
Text maybeAppendUtf8(const Text &token);

} // namespace primec::text_filter
