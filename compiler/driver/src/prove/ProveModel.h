#pragma once

// What `primec --prove` reads back from a solver about a check that did not come out `unsat`: the model of a `sat`
// answer (`(get-model)`) and the reason of an `unknown` one (`(get-info :reason-unknown)`), and the small script that asks.
// The model is read in the form z3 and cvc5 print it: `define-fun` constants whose values are bit-vector literals
// (`#x1f`, `#b01`, `(_ bv31 8)`), `true`/`false`, and arrays as `(store ...)`, `((as const T) v)`, `(lambda ...)`,
// `(_ as-array k!0)` with a `define-fun` of that name, or a `define-fun` that takes the index. A form it does not
// understand is not guessed: the constant is left out and `Model::problem` says which form it was.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace primec::prove {

struct ModelValue {
  enum class Kind { Scalar, Array };
  Kind kind = Kind::Scalar;
  // A bit-vector (`width` bits) or a `Bool` (`isBool`, `bits` 0 or 1).
  uint64_t bits = 0;
  int width = 0;
  bool isBool = false;
  // An array: the stores, and the value everywhere else.
  std::map<uint64_t, uint64_t> entries;
  uint64_t fallback = 0;
  // The width of the elements (0 for `Bool`), as far as the model shows it.
  int elemWidth = 0;
};

struct Model {
  std::map<std::string, ModelValue> values;
  // The first constant whose value could not be read, with the form that was in the way (empty when all were read).
  std::string problem;
  // Every constant whose value could not be read, keyed by symbol name.
  std::map<std::string, std::string> problems;
  // True when the output held a model at all.
  bool found = false;
};

// The model in a solver's output (the text after a `sat` answer).
Model parseModel(const std::string &output);

// The text of `(:reason-unknown "...")` in the output, without the quotes; empty when there is none.
std::string parseReasonUnknown(const std::string &output);

// The script of `script` that asks about check number `obligationNumber` only: the declarations and definitions before
// it, that check, and then `(get-model)` (`wantModel`) or `(get-info :reason-unknown)` inside its scope. The other
// checks are left out, and `:produce-models` is set before the logic (cvc5 takes it only there).
std::string buildDiagnosisScript(const std::string &script, int obligationNumber, bool wantModel);

// A part of a verification condition that makes it hard for a solver: a quantifier or a product or quotient of two
// values that are not constants.
struct Hotspot {
  // `quantifier` or `nonlinear`.
  std::string kind;
  // The term, cut to 120 characters.
  std::string term;
  // How many times the term occurs in the script.
  int count = 0;
  // Set by the caller: the term is written in the failed check itself, not in a definition before it.
  bool inCheck = false;
};

// The hotspots of `script` (a script as `buildDiagnosisScript` makes it): quantifiers first, larger terms first, then
// the non-linear operations, at most `limit` of them; the order depends on the script only.
std::vector<Hotspot> findHotspots(const std::string &script, size_t limit);

// A value as the signed or unsigned integer of `bits` (a `width`-bit pattern).
int64_t signedValue(uint64_t bits, int width);

} // namespace primec::prove
