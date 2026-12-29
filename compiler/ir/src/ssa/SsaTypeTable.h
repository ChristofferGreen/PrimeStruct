#pragma once

#include <cstdint>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// What the PSIR to SSA conversion knows about the types of values PSIR does not type: the parameters of each function
// and the local slots. A slot holds 64 bits; the table records the type of every value that was passed in a parameter
// position or stored in a slot, and a read of that parameter or slot gets the type when all values agree. Where they do
// not (or where nothing was seen), a read gets i64 and every use that wants another type reads it through a Cast. The
// answer is a choice of type, never of meaning: the conversion is correct with any table, and a better table only means
// fewer casts.
class SsaTypeTable {
public:
  // A table for `module` with every parameter and slot unobserved.
  explicit SsaTypeTable(const IrModule &module);

  // Seeds parameter and slot types from functions carrying `hasTypedSignature`.
  void seedFromTypedIr(const IrModule &module);

  void observeParam(size_t function, size_t index, SsaType type);
  void observeSlot(size_t function, uint64_t slot, SsaType type);
  // Marks the parameters of `function` as holding any type (an entry point, or a function reached through its address).
  void pinParams(size_t function);
  // Marks a slot as written in a way the conversion does not follow (FileReadByte names its slot in its immediate).
  void pinSlot(size_t function, uint64_t slot);

  // The type a read of the parameter or slot gets: the observed type, or i64 when none or several were seen.
  SsaType paramType(size_t function, size_t index) const;
  SsaType slotType(size_t function, uint64_t slot) const;

  // True when both tables give every parameter and slot the same type.
  bool sameAnswers(const SsaTypeTable &other) const;

private:
  // Void: nothing observed. Conflict: two types observed.
  static constexpr uint8_t Conflict = 0xFF;
  static void merge(uint8_t &state, SsaType type);
  static SsaType resolve(uint8_t state);

  std::vector<std::vector<uint8_t>> params_;
  std::vector<std::vector<uint8_t>> slots_;
};

} // namespace primec
