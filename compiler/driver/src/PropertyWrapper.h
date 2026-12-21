#pragma once

// The generated entry function of a property test (docs/spec/integration-and-tooling.md, Property tests). A
// parameterized `[test]` is not called by anything, so the runner appends one function to the text of the program that
// builds every parameter from `i64` slots (each initialized to a sentinel literal) and calls the test with them. The
// program is compiled once; the runner then patches the sentinel pushes of the compiled module to run other inputs.

#include "PropertyValue.h"

#include "primec/ast/Ast.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace primec::property {

struct PropertyParameter {
  std::string name;
  PropertyType type;
};

// The parameters of `test` with their value types. False with `error` set when a parameter has a type that cannot be
// generated (a reference, a generic type, an `array<T>` anywhere but a parameter of its own, ...), or the test returns
// something other than `void` or an integer.
// `ignoreReturn`: any return type is accepted and the call's value dropped (the replay of `primec --prove` calls a
// function that returns whatever it likes and only asks whether it faults).
bool resolveProperty(const Program &program,
                     const Definition &test,
                     std::vector<PropertyParameter> &parameters,
                     bool &returnsVoid,
                     std::string &error,
                     bool ignoreReturn = false);

// Narrows the integer parameters to the ranges a plain `require(...)` of the test states (`require(n > 0)`,
// `require(n >= 0 && n < 10)`), so the generator draws values the precondition admits.
void narrowByRequirements(const Definition &test, std::vector<PropertyParameter> &parameters);

// The path of the generated entry function of `test`: a sibling of the test, so the type names the parameters spell
// resolve the same way.
std::string entryPathFor(const Definition &test);

// The slot `index` holds the literal `sentinelValue(index)` in the generated source.
int64_t sentinelValue(size_t index);

// The function appended to the program: it reads the slots, builds the arguments and calls the test.
std::string generateEntrySource(const Definition &test,
                                const std::vector<PropertyParameter> &parameters,
                                bool returnsVoid);

// The total number of slots of `parameters`.
size_t totalSlots(const std::vector<PropertyParameter> &parameters);

} // namespace primec::property
