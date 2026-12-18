#pragma once

#include <string>

#include "primec/semantics/Semantics.h"

namespace primec::semantics {

// `[extern(cpp_type="ns::T") struct layout(cpp_opaque)]` declares a C++ class held by an RAII handle (docs/spec/
// transforms.md, C++ classes). Its members are bodyless declarations: `extern(cpp_ctor)`, `extern(cpp_dtor)`,
// `extern(cpp_method="name")` (`mut` for a non-const method) and `extern(cpp_static="ns::f")`. The rewrite turns the
// class into the `[opaque handle]` it stands for, one `abi="cpp"` function per member whose symbol is the C++ call
// expression, and a PrimeStruct wrapper that bridges `StringView`, `ReadSlice<u8>` and `WriteSlice<u8>` parameters to
// `std::string_view` and `std::span` and a `Result<T, CppError>` result to the one shared `ps_cpp_try` status call.
bool rewriteCppClasses(Program &program, std::string &error);

} // namespace primec::semantics
