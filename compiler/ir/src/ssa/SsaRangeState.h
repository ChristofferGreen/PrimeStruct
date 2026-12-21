#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

// The abstract state of the Tier 1 range analysis (SsaRangeAnalysis.h): a sparse difference-bound matrix over "atoms",
// plus the few memory facts the analysis tracks. Internal to the analysis; nothing outside compiler/ir/src/ssa/ uses it.
namespace primec::ssa_range {

// Wide enough for the sum of two int64 values, so a bound is never computed with a wrapping add.
__extension__ typedef __int128 Wide;

constexpr Wide WideInt64Min = static_cast<Wide>(INT64_MIN);
constexpr Wide WideInt64Max = static_cast<Wide>(INT64_MAX);

// An atom is a quantity the state talks about: ZeroAtom is the constant zero, SSA value v is atom v + 1, and the merge
// atoms the analysis allocates for a local at a join come after the values.
using Atom = uint32_t;
constexpr Atom ZeroAtom = 0;

// The most constraints a state keeps. A constraint that does not fit is dropped, which only loses precision.
constexpr size_t MaxConstraints = 256;

// The atoms that are constants (an SSA value defined by a push), shared by every state of one function.
struct ConstTable {
  std::vector<std::optional<int64_t>> byAtom;

  std::optional<int64_t> get(Atom atom) const {
    return atom < byAtom.size() ? byAtom[atom] : std::nullopt;
  }
};

// Facts that hold at one program point, read as values of the 64-bit slot taken as a signed integer:
//   diff      x - y <= c for each entry ((x, y), c), kept closed under transitivity (a bound on x is an entry against
//             ZeroAtom), so the interval of a value and its relations to other values are one set of facts
//   notEqual  x != c
//   locals    the atom a local slot holds, for the slots the analysis tracks
//   cells     the atom the memory word at (base atom + constant offset) holds
// A state is `bottom` when the facts contradict each other: the point is never reached.
class State {
public:
  explicit State(const ConstTable *consts = nullptr) : consts_(consts) {
  }

  bool bottom = false;
  std::map<std::pair<Atom, Atom>, Wide> diff;
  std::set<std::pair<Atom, int64_t>> notEqual;
  std::map<uint32_t, Atom> locals;
  std::map<std::pair<Atom, int64_t>, Atom> cells;

  // Each returns false when the state became bottom.
  bool addDiff(Atom x, Atom y, Wide c); // x - y <= c
  bool addUpper(Atom x, Wide hi);       // x <= hi
  bool addLower(Atom x, Wide lo);       // x >= lo
  bool addEqual(Atom x, Atom y);
  bool addNotEqual(Atom x, Wide c);

  // Drops everything the state says about `atom`: the value is about to be defined again.
  void forgetAtom(Atom atom);
  // Bounds of `atom` from the stored facts, one step of transitivity beyond the closure and the type limits.
  Wide upper(Atom atom) const;
  Wide lower(Atom atom) const;
  std::optional<int64_t> constant(Atom atom) const;
  bool isNonZero(Atom atom) const;
  // True when the state proves x - y <= c.
  bool provesDiff(Atom x, Atom y, Wide c) const;

  bool operator==(const State &other) const;

private:
  std::pair<Atom, Wide> normalize(Atom atom) const;
  bool insert(Atom x, Atom y, Wide c);
  bool store(Atom x, Atom y, Wide c);
  Wide storedUpper(Atom atom) const;
  Wide storedLower(Atom atom) const;

  const ConstTable *consts_;
};

// Bounds of x - y that hold in `state`: the stored fact, or the difference of the two intervals.
Wide impliedDiff(const State &state, Atom x, Atom y);

// The facts both states have: for every pair a bound either state implies, the weaker of the two; a local, cell or
// disequality only when both have it. Locals are merged by the analysis, which owns the merge atoms, so `locals` of the
// result is empty.
State joinStates(const State &first, const State &second);

// Keeps the facts of `previous` that `joined` still has with the same bound (widening at a loop head).
State widenStates(const State &previous, const State &joined);

} // namespace primec::ssa_range
