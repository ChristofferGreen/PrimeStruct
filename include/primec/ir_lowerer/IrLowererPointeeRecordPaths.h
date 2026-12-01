#pragma once

#include <string>

namespace primec::ir_lowerer {

// The struct path of the whole value a builtin collection pointee holds, for `alloc<uninitialized<T>>` and the
// slot it hands out (`Pointer<uninitialized<vector<i64>>>`, `Pointer<uninitialized<map<i32, i32>>>`): the specialized
// record of a `vector<T>`, the stdlib record of a `map<K, V>` and the one of a `soa<T>`. The result is
// empty for any other type.
std::string builtinCollectionRecordPathOfPointee(const std::string &pointeeTypeText);

// The same for a `vector<T>` pointee only (empty for any other type): the record a pointer to a vector steps by.
std::string builtinVectorRecordPathOfPointee(const std::string &pointeeTypeText);

} // namespace primec::ir_lowerer
