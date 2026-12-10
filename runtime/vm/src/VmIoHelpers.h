#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "primec/runtime/VmStringLookup.h"
#include "primec/runtime/Vm.h"

namespace primec::vm_detail {

bool handlePrintOpcode(const IrModule &module,
                       const IrInstruction &inst,
                       std::vector<uint64_t> &stack,
                       const std::vector<std::string_view> *args,
                       std::string &error,
                       const VmOutputSink *sink = nullptr);

bool handleFileOpcode(const IrModule &module,
                      const IrInstruction &inst,
                      std::vector<uint64_t> &stack,
                      std::vector<uint64_t> &locals,
                      std::string &error,
                      const VmOutputSink *sink = nullptr);

// Writes printed text (and a line feed for PrintFlagNewline) to the sink when one is set, else to stdout or stderr
// (PrintFlagStderr): the print instructions and `__pstext_print` share it, so their output keeps its order.
void writePrintedText(std::string_view text, uint64_t flags, const VmOutputSink *sink);

} // namespace primec::vm_detail
