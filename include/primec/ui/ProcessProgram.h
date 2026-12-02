#pragma once

// Where the programs a UI backend starts live (ps_ui_process_start): beside the running program or library (a bundle's
// Contents/MacOS), then in the development build directory; PATH is never searched.

#include <string>
#include <string_view>

namespace primec::ui {

// `program` itself when it holds a "/"; otherwise the executable of that name found beside the running program or
// library, or in the build directory of a development tree. Empty when there is none.
std::string locateProgram(std::string_view program);

// The stdlib folder a bundle carries (Contents/Resources/stdlib beside Contents/MacOS), for the child's
// PRIMESTRUCT_STDLIB; empty when there is none.
std::string bundledStdlibFolder();

} // namespace primec::ui
