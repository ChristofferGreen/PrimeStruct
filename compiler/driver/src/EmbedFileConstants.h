#pragma once

#include "primec/ast/Ast.h"
#include "primec/frontend/ExpandedSource.h"

#include <cstddef>
#include <string>
#include <vector>

namespace primec {

// The largest file `embed("path")` takes, in bytes.
inline constexpr std::size_t MaxEmbeddedFileBytes = 1u << 20;

// Replaces each `embed("path")` call of the program by a `string` literal holding the bytes of the file `path` names,
// relative to the directory of the source file the call is written in. A call whose namespace, or one around it,
// defines an `embed` of its own keeps it. Appends each file read (absolute, lexically normal) to `embeddedFiles`,
// once. A missing or unreadable file, a file over MaxEmbeddedFileBytes, or an argument that is not one plain string
// literal sets `error` (with the file and position of the call) and returns false.
bool embedFileConstants(Program &program,
                        const ExpandedSource &expandedSource,
                        std::vector<std::string> &embeddedFiles,
                        std::string &error);

} // namespace primec
