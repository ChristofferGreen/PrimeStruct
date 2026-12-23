#pragma once

#include "primec/ir/ssa/SsaModule.h"

#include <cstddef>
#include <cstdint>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace primec::optcpp {

// How the C++ text of one SSA value is held while its block is written.
struct EmittedValue {
  enum class Kind : uint8_t {
    // Not defined yet (or consumed).
    Unset,
    // A constant: `text` is its literal.
    Literal,
    // A variable (`v12`, or `a0` for a parameter of the function) or another name of one.
    Named,
    // A C++ expression that the single use of the value in its block puts where it is read.
    Pending,
  };
  Kind kind = Kind::Unset;
  std::string text;
  uint64_t literal = 0;
  // What a pending expression reads or can do, which decides where it may be written (see SsaFunctionEmitter).
  bool readsMemory = false;
  bool mayFault = false;
  // The variables the text names, sorted: the values a parallel assignment of block parameters must not overwrite first.
  std::vector<SsaValueId> refs;
};

// The operands of an instruction as the text of an expression, with what they read.
struct OperandText {
  std::vector<std::string> text;
  bool readsMemory = false;
  bool mayFault = false;
  std::vector<SsaValueId> refs;
};

// Writes one SsaFunction as an ordinary C++ function (the contract is in primec/backend/IrToOptCppEmitter.h):
//   * every SSA value is a C++ variable `v<id>`, assigned once; a block's parameters are assigned on the edges that
//     enter it; a constant, or a value whose only use is in its own block, is written into the expression that uses it;
//   * every block is a label `L<id>`, written where a `goto` names it, and a branch to the block that follows falls
//     through;
//   * each local is a variable `l<n>`, or an element of `frame` when the function takes the address of its frame.
//
// A value that stays an expression until its use keeps the order the PSIR had: a value that reads memory is written
// to its variable before a statement that writes memory or does anything else with an effect; of the values that can
// fault (an indirect load, a division) only the last may stay an expression, and only into the statement that uses it,
// so a fault comes from the operation the IR faults on first (C++ leaves the order of operands unspecified).
// The slot value of the memory kind `kind` read at the machine address expression `address` (LoadWidth), and the
// statement that writes the slot `value` cut to that width there (StoreWidth); IrToOptCppSsaForeignCalls.cpp.
std::string widthLoadExpression(IrForeignValueKind kind, const std::string &address);
std::string
widthStoreStatement(IrForeignValueKind kind, const std::string &address, const std::string &value);

class SsaFunctionEmitter {
public:
  SsaFunctionEmitter(
      const SsaModule &module,
      size_t index,
      bool usesTasks,
      std::ostringstream &out,
      const std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> *sourceMap = nullptr);

  bool emit(std::string &error);

private:
  // Function and blocks (IrToOptCppSsaFunction.cpp).
  void scanLocals();
  void countUses();
  bool emitTerminator(const SsaBlock &block, std::string &error);
  void emitBranch(const SsaBranchTarget &target, bool forceGoto);
  void emitEdgeArguments(const SsaBranchTarget &target);
  void emitReturn(const std::string &value);
  void emitReturnValue(SsaValueId value);
  std::string frameArgs() const;
  std::string local(uint64_t index) const;
  std::string stringRef(const std::string &index) const;
  std::string label(SsaBlockId block);

  // Values (IrToOptCppSsaValues.cpp).
  std::string variable(SsaValueId id) const;
  void emitLineDirectiveIfNeeded();
  void line(const std::string &text);
  void bindLiteral(SsaValueId id, uint64_t value);
  void bindNamed(SsaValueId id, std::string text);
  // Writes `variable = expression;` for `id` and binds the variable.
  void assignVariable(SsaValueId id, const std::string &expression);
  // Writes the pending value `id` to its variable.
  void flush(SsaValueId id);
  // Before a statement (`effect`) or an expression that can fault over `operands`: writes out the pending values
  // that would otherwise change the order of reads, writes and faults.
  void settle(const std::vector<SsaValueId> &operands, bool effect, bool expressionMayFault);
  // The text of each operand, consumed, with what they read; `wideFirst` writes a constant first operand as 64 bits.
  OperandText take(const std::vector<SsaValueId> &operands, bool wideFirst = false);
  std::string takeOne(SsaValueId id, bool wide = false);
  bool isLiteral(SsaValueId id, uint64_t &value) const;
  // Gives the result of an instruction the value of an expression over its operands.
  void defineExpression(SsaValueId result,
                        std::string expression,
                        bool readsMemory,
                        bool mayFault,
                        const std::vector<SsaValueId> &refs);
  void defineLiteral(SsaValueId result, uint64_t value);
  // A statement whose value, when something reads the instruction's result, is `valueExpression`.
  void defineStatement(const SsaInstruction &instruction, const std::string &valueExpression);
  // The variable of the instruction's result, bound; empty when nothing reads it.
  std::string resultVariable(const SsaInstruction &instruction);

  // Instructions (IrToOptCppSsaOps.cpp, IrToOptCppSsaHostCalls.cpp).
  bool emitInstruction(const SsaInstruction &instruction, std::string &error);
  void emitCast(const SsaInstruction &instruction);
  bool emitExpression(const SsaInstruction &instruction, bool &handled, std::string &error);
  bool emitEffect(const SsaInstruction &instruction, std::string &error);
  bool emitFile(const SsaInstruction &instruction,
                const std::vector<std::string> &args,
                std::string &error);
  bool emitHostCall(const SsaInstruction &instruction,
                    const std::vector<std::string> &args,
                    std::string &error);
  bool emitForeignCall(const SsaInstruction &instruction,
                       const std::vector<std::string> &args,
                       std::string &error);
  bool emitTextHostCall(const SsaInstruction &instruction,
                        const IrHostImport &import,
                        std::string_view textName,
                        const std::vector<std::string> &args);

  const SsaModule &module_;
  const SsaFunction &function_;
  size_t index_;
  bool usesTasks_ = false;
  std::ostringstream &out_;
  const std::unordered_map<uint32_t, const IrInstructionSourceMapEntry *> *sourceMap_ = nullptr;
  uint32_t activeDebugId_ = 0;
  std::string lastSourceFile_;
  uint32_t lastSourceLine_ = 0;

  // The text of the block being written and its indentation, the block written after it and the labels named so far.
  std::string current_;
  std::string indent_ = "  ";
  SsaBlockId nextBlock_ = SsaNoBlock;
  std::set<SsaBlockId> labels_;
  std::set<SsaValueId> declared_;

  std::vector<EmittedValue> values_;
  // The pending values that read memory or can fault, in the order they were defined.
  std::vector<SsaValueId> pending_;
  std::vector<uint32_t> useCount_;
  std::vector<SsaBlockId> useBlock_;

  uint32_t localCount_ = 0;
  bool frameMode_ = false;
  bool addressable_ = false;
};

} // namespace primec::optcpp
