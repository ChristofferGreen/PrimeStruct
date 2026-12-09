#pragma once

#include <string>

namespace primec::optcpp {

// The macro the compacted runs expand through; the emitter writes it once before the first function that uses it.
extern const char *const FieldCopyMacro;

// Rewrites runs of statements `*PS_R(D + o) = *PS_R(S + p);` over the same two slot variables whose offsets both
// grow by one constant step (the field-wise copy of a struct) as one `PS_COPY_FIELDS(D, S, o, p, step, count)`
// statement. It reads an emitted function line by line, so a label or any other statement ends a run, and a run of
// one statement stays as it is. Sets `used` when it wrote the macro. The result does the same loads and stores in
// the same order as the lines it replaces.
std::string compactFieldCopies(const std::string &functionText, bool &used);

} // namespace primec::optcpp
