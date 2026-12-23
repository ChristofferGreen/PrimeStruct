#include "IrToOptCppSsaFunction.h"

#include "IrToOptCppPureExpressions.h"
#include "primec/support/CStringLiteral.h"

#include <algorithm>

namespace primec::optcpp {

namespace {

// A longer expression is written to its variable: the C++ compiler's time grows with the depth of an expression.
constexpr size_t MaxFoldedExpressionBytes = 2048;

void mergeRefs(std::vector<SsaValueId> &into, const std::vector<SsaValueId> &from) {
  for (const SsaValueId id : from) {
    const auto at = std::lower_bound(into.begin(), into.end(), id);
    if (at == into.end() || *at != id) {
      into.insert(at, id);
    }
  }
}

} // namespace

std::string SsaFunctionEmitter::variable(SsaValueId id) const {
  return "v" + std::to_string(id);
}

void SsaFunctionEmitter::emitLineDirectiveIfNeeded() {
  if (sourceMap_ == nullptr || activeDebugId_ == 0) {
    return;
  }
  const auto it = sourceMap_->find(activeDebugId_);
  if (it == sourceMap_->end()) {
    return;
  }
  const IrInstructionSourceMapEntry *entry = it->second;
  if (entry == nullptr || entry->line == 0 || entry->sourceUnit.empty()) {
    return;
  }
  if (entry->line == lastSourceLine_ && entry->sourceUnit == lastSourceFile_) {
    return;
  }
  lastSourceLine_ = entry->line;
  lastSourceFile_ = entry->sourceUnit;
  current_ += "#line ";
  current_ += std::to_string(entry->line);
  current_ += " ";
  current_ += cStringLiteral(entry->sourceUnit);
  current_ += "\n";
}

void SsaFunctionEmitter::line(const std::string &text) {
  emitLineDirectiveIfNeeded();
  current_ += indent_;
  current_ += text;
  current_ += "\n";
}

void SsaFunctionEmitter::bindLiteral(SsaValueId id, uint64_t value) {
  EmittedValue &entry = values_[id];
  entry = {};
  entry.kind = EmittedValue::Kind::Literal;
  entry.literal = value;
  entry.text = literalText(value);
}

void SsaFunctionEmitter::bindNamed(SsaValueId id, std::string text) {
  EmittedValue &entry = values_[id];
  entry = {};
  entry.kind = EmittedValue::Kind::Named;
  entry.text = std::move(text);
  entry.refs.push_back(id);
}

void SsaFunctionEmitter::assignVariable(SsaValueId id, const std::string &expression) {
  declared_.insert(id);
  line(variable(id) + " = " + expression + ";");
  bindNamed(id, variable(id));
}

void SsaFunctionEmitter::flush(SsaValueId id) {
  const auto at = std::find(pending_.begin(), pending_.end(), id);
  if (at != pending_.end()) {
    pending_.erase(at);
  }
  const std::string expression = values_[id].text;
  assignVariable(id, expression);
}

void SsaFunctionEmitter::settle(const std::vector<SsaValueId> &operands,
                                bool effect,
                                bool expressionMayFault) {
  size_t lastFault = pending_.size();
  for (size_t at = 0; at < pending_.size(); ++at) {
    if (values_[pending_[at]].mayFault) {
      lastFault = at;
    }
  }
  std::vector<SsaValueId> toWrite;
  for (size_t at = 0; at < pending_.size(); ++at) {
    const SsaValueId id = pending_[at];
    const EmittedValue &entry = values_[id];
    const bool isOperand = std::find(operands.begin(), operands.end(), id) != operands.end();
    bool write = false;
    if (entry.mayFault) {
      // Only the last value that can fault stays an expression, and only into the operation that uses it.
      if (effect || expressionMayFault) {
        write = !(at == lastFault && isOperand);
      }
    } else if (entry.readsMemory) {
      write = effect && !isOperand;
    }
    if (write) {
      toWrite.push_back(id);
    }
  }
  for (const SsaValueId id : toWrite) {
    flush(id);
  }
}

bool SsaFunctionEmitter::isLiteral(SsaValueId id, uint64_t &value) const {
  const EmittedValue &entry = values_[id];
  if (entry.kind != EmittedValue::Kind::Literal) {
    return false;
  }
  value = entry.literal;
  return true;
}

std::string SsaFunctionEmitter::takeOne(SsaValueId id, bool wide) {
  EmittedValue &entry = values_[id];
  switch (entry.kind) {
  case EmittedValue::Kind::Literal:
    return wide ? wideLiteral(entry.literal) : entry.text;
  case EmittedValue::Kind::Named:
    return entry.text;
  case EmittedValue::Kind::Pending: {
    const auto at = std::find(pending_.begin(), pending_.end(), id);
    if (at != pending_.end()) {
      pending_.erase(at);
    }
    std::string text = std::move(entry.text);
    entry.kind = EmittedValue::Kind::Unset;
    entry.text.clear();
    return text;
  }
  case EmittedValue::Kind::Unset:
    break;
  }
  // Defined where the emission order has not reached (or by an instruction that did not produce it): its variable.
  declared_.insert(id);
  return variable(id);
}

OperandText SsaFunctionEmitter::take(const std::vector<SsaValueId> &operands, bool wideFirst) {
  OperandText out;
  for (size_t at = 0; at < operands.size(); ++at) {
    const EmittedValue &entry = values_[operands[at]];
    out.readsMemory = out.readsMemory || entry.readsMemory;
    out.mayFault = out.mayFault || entry.mayFault;
    mergeRefs(out.refs, entry.refs);
    out.text.push_back(takeOne(operands[at], wideFirst && at == 0));
  }
  return out;
}

void SsaFunctionEmitter::defineLiteral(SsaValueId result, uint64_t value) {
  if (result != SsaNoValue) {
    bindLiteral(result, value);
  }
}

void SsaFunctionEmitter::defineExpression(SsaValueId result,
                                          std::string expression,
                                          bool readsMemory,
                                          bool mayFault,
                                          const std::vector<SsaValueId> &refs) {
  if (result == SsaNoValue || useCount_[result] == 0) {
    // Nothing reads it; an operation that can fault still happens.
    if (mayFault) {
      line("(void)" + expression + ";");
    }
    return;
  }
  const bool usedOnceHere =
      useCount_[result] == 1 && useBlock_[result] == function_.values[result].block;
  if (!usedOnceHere || expression.size() > MaxFoldedExpressionBytes) {
    assignVariable(result, expression);
    return;
  }
  EmittedValue &entry = values_[result];
  entry = {};
  entry.kind = EmittedValue::Kind::Pending;
  entry.text = std::move(expression);
  entry.readsMemory = readsMemory;
  entry.mayFault = mayFault;
  entry.refs = refs;
  if (readsMemory || mayFault) {
    pending_.push_back(result);
  }
}

void SsaFunctionEmitter::defineStatement(const SsaInstruction &instruction,
                                         const std::string &valueExpression) {
  if (instruction.result == SsaNoValue) {
    line(valueExpression + ";");
    return;
  }
  if (useCount_[instruction.result] == 0) {
    line("(void)(" + valueExpression + ");");
    return;
  }
  assignVariable(instruction.result, valueExpression);
}

} // namespace primec::optcpp
