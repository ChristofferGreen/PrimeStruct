#include "primec/ir/ssa/SsaVerifier.h"

#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/ssa/SsaDominators.h"
#include "primec/ir/ssa/SsaOpSignature.h"

#include <algorithm>

namespace primec {
namespace {

// What a rule reads and where it reports.
struct RuleContext {
  const SsaModule &module;
  const SsaFunction &function;
  size_t functionIndex;
  const SsaDominators &dominators;
  std::vector<SsaVerifierDiagnostic> &diagnostics;

  void report(const char *rule, SsaBlockId block, SsaValueId value, std::string message) const {
    SsaVerifierDiagnostic diagnostic;
    diagnostic.rule = rule;
    diagnostic.function = functionIndex;
    diagnostic.block = block;
    diagnostic.value = value;
    diagnostic.message = std::move(message);
    diagnostics.push_back(std::move(diagnostic));
  }

  bool validValue(SsaValueId id) const {
    return id < function.values.size();
  }
  SsaType typeOf(SsaValueId id) const {
    return function.values[id].type;
  }
};

std::string opcodeName(const SsaInstruction &instruction) {
  if (instruction.kind == SsaInstructionKind::Cast) {
    return "cast";
  }
  const IrOpcodeInfo *info = irOpcodeInfo(instruction.op);
  return info != nullptr ? info->name
                         : "opcode " + std::to_string(static_cast<unsigned>(instruction.op));
}

bool isPsirReturnType(SsaType type) {
  return type == SsaType::Void || type == SsaType::I32 || type == SsaType::I64 ||
         type == SsaType::F32 || type == SsaType::F64;
}

// The branch targets of a terminator, with the label the diagnostics use.
struct LabeledTarget {
  const SsaBranchTarget *target;
  const char *label;
};

std::vector<LabeledTarget> terminatorTargets(const SsaTerminator &terminator) {
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    return {{&terminator.onTrue, "target"}};
  case SsaTerminatorKind::CondBr:
    return {{&terminator.onTrue, "true target"}, {&terminator.onFalse, "false target"}};
  case SsaTerminatorKind::None:
  case SsaTerminatorKind::Ret:
  case SsaTerminatorKind::RetVoid:
  case SsaTerminatorKind::Trap:
  case SsaTerminatorKind::End:
    return {};
  }
  return {};
}

// ---- function-shape ----------------------------------------------------------------------------------------------

void ruleFunctionShape(const RuleContext &context) {
  const SsaFunction &function = context.function;
  if (function.isImport) {
    if (!function.blocks.empty()) {
      context.report("function-shape", SsaNoBlock, SsaNoValue, "a declaration has blocks");
    }
  } else if (function.blocks.empty()) {
    context.report("function-shape", SsaNoBlock, SsaNoValue, "a function with a body has no block");
  }
  if (!isPsirReturnType(function.returnType)) {
    context.report("function-shape",
                   SsaNoBlock,
                   SsaNoValue,
                   std::string("return type ") + ssaTypeName(function.returnType) +
                       " is not void, i32, i64, f32 or f64");
  }
  for (const SsaType type : function.parameterTypes) {
    if (type == SsaType::Void) {
      context.report("function-shape", SsaNoBlock, SsaNoValue, "a parameter has type void");
    }
  }
}

// ---- value-definition ---------------------------------------------------------------------------------------------

void ruleValueDefinition(const RuleContext &context) {
  const SsaFunction &function = context.function;
  std::vector<uint32_t> definitions(function.values.size(), 0);
  const auto define = [&](SsaValueId id, SsaBlockId block, bool isParam, uint32_t index) {
    if (!context.validValue(id)) {
      context.report(
          "value-definition", block, id, "defines a value id that is not in the value table");
      return;
    }
    ++definitions[id];
    const SsaValue &value = function.values[id];
    if (value.isBlockParam != isParam || value.block != block || value.index != index) {
      context.report(
          "value-definition", block, id, "the value table places the value at another definition");
    }
  };
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlock &block = function.blocks[blockIndex];
    for (size_t index = 0; index < block.params.size(); ++index) {
      define(block.params[index],
             static_cast<SsaBlockId>(blockIndex),
             true,
             static_cast<uint32_t>(index));
    }
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      const SsaValueId result = block.instructions[index].result;
      if (result != SsaNoValue) {
        define(result, static_cast<SsaBlockId>(blockIndex), false, static_cast<uint32_t>(index));
      }
    }
  }
  for (size_t id = 0; id < function.values.size(); ++id) {
    if (definitions[id] == 0) {
      context.report("value-definition",
                     SsaNoBlock,
                     static_cast<SsaValueId>(id),
                     "the value is never defined");
    } else if (definitions[id] > 1) {
      context.report("value-definition",
                     SsaNoBlock,
                     static_cast<SsaValueId>(id),
                     "the value is defined more than once");
    }
    if (function.values[id].type == SsaType::Void) {
      context.report(
          "value-definition", SsaNoBlock, static_cast<SsaValueId>(id), "the value has type void");
    }
  }
}

// ---- entry-block --------------------------------------------------------------------------------------------------

void ruleEntryBlock(const RuleContext &context) {
  const SsaFunction &function = context.function;
  if (function.blocks.empty()) {
    return;
  }
  const SsaBlock &entry = function.blocks[0];
  bool typesMatch = entry.params.size() == function.parameterTypes.size();
  for (size_t index = 0; typesMatch && index < entry.params.size(); ++index) {
    typesMatch = context.validValue(entry.params[index]) &&
                 context.typeOf(entry.params[index]) == function.parameterTypes[index];
  }
  if (!typesMatch) {
    context.report("entry-block",
                   0,
                   SsaNoValue,
                   "the entry block parameters are not the function's parameter types");
  }
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    for (const SsaBlockId successor : ssaSuccessors(function.blocks[blockIndex])) {
      if (successor == 0) {
        context.report("entry-block",
                       static_cast<SsaBlockId>(blockIndex),
                       SsaNoValue,
                       "the entry block has a predecessor");
      }
    }
  }
}

// ---- terminator ---------------------------------------------------------------------------------------------------

void ruleTerminator(const RuleContext &context) {
  const SsaFunction &function = context.function;
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlockId id = static_cast<SsaBlockId>(blockIndex);
    const SsaTerminator &terminator = function.blocks[blockIndex].terminator;
    if (terminator.kind == SsaTerminatorKind::None) {
      context.report("terminator", id, SsaNoValue, "the block has no terminator");
      continue;
    }
    for (const LabeledTarget &labeled : terminatorTargets(terminator)) {
      if (labeled.target->block >= function.blocks.size()) {
        context.report(
            "terminator", id, SsaNoValue, std::string("the ") + labeled.label + " is not a block");
      }
    }
    const bool needsValue =
        terminator.kind == SsaTerminatorKind::CondBr || terminator.kind == SsaTerminatorKind::Ret;
    if (needsValue && !context.validValue(terminator.value)) {
      context.report("terminator",
                     id,
                     terminator.value,
                     "the terminator reads a value that is not in the function");
    }
  }
}

// ---- branch-arguments ---------------------------------------------------------------------------------------------

void ruleBranchArguments(const RuleContext &context) {
  const SsaFunction &function = context.function;
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlockId id = static_cast<SsaBlockId>(blockIndex);
    for (const LabeledTarget &labeled : terminatorTargets(function.blocks[blockIndex].terminator)) {
      if (labeled.target->block >= function.blocks.size()) {
        continue;
      }
      const SsaBlock &destination = function.blocks[labeled.target->block];
      const std::vector<SsaValueId> &args = labeled.target->args;
      if (args.size() != destination.params.size()) {
        context.report("branch-arguments",
                       id,
                       SsaNoValue,
                       std::string("the ") + labeled.label + " b" +
                           std::to_string(labeled.target->block) + " takes " +
                           std::to_string(destination.params.size()) +
                           " arguments, the branch passes " + std::to_string(args.size()));
        continue;
      }
      for (size_t index = 0; index < args.size(); ++index) {
        if (!context.validValue(args[index]) || !context.validValue(destination.params[index])) {
          continue;
        }
        if (context.typeOf(args[index]) != context.typeOf(destination.params[index])) {
          context.report("branch-arguments",
                         id,
                         args[index],
                         std::string("argument ") + std::to_string(index) + " of the " +
                             labeled.label + " has type " +
                             ssaTypeName(context.typeOf(args[index])) +
                             ", the parameter has type " +
                             ssaTypeName(context.typeOf(destination.params[index])));
        }
      }
    }
  }
}

// ---- dominance ----------------------------------------------------------------------------------------------------

// Checks one use at `position` in `block` (instruction index; the terminator is one past the last instruction).
void checkUse(const RuleContext &context, SsaBlockId block, size_t position, SsaValueId used) {
  if (!context.validValue(used)) {
    context.report("dominance", block, used, "the value is not in the function");
    return;
  }
  const SsaValue &definition = context.function.values[used];
  if (definition.block >= context.function.blocks.size()) {
    return; // value-definition reports a definition in a block that does not exist
  }
  if (!context.dominators.isReachable(block)) {
    return; // a block that cannot run reads nothing
  }
  if (definition.block == block) {
    // A parameter is defined before the first instruction; a result before the instructions after it.
    if (!definition.isBlockParam && definition.index >= position) {
      context.report(
          "dominance", block, used, "the value is used before the instruction that defines it");
    }
    return;
  }
  if (!context.dominators.dominates(definition.block, block)) {
    context.report("dominance",
                   block,
                   used,
                   "the definition in b" + std::to_string(definition.block) +
                       " does not dominate the use");
  }
}

void ruleDominance(const RuleContext &context) {
  const SsaFunction &function = context.function;
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlockId id = static_cast<SsaBlockId>(blockIndex);
    const SsaBlock &block = function.blocks[blockIndex];
    for (size_t position = 0; position < block.instructions.size(); ++position) {
      for (const SsaValueId operand : block.instructions[position].operands) {
        checkUse(context, id, position, operand);
      }
    }
    const SsaTerminator &terminator = block.terminator;
    const size_t end = block.instructions.size();
    if (terminator.kind == SsaTerminatorKind::CondBr || terminator.kind == SsaTerminatorKind::Ret) {
      checkUse(context, id, end, terminator.value);
    }
    for (const LabeledTarget &labeled : terminatorTargets(terminator)) {
      for (const SsaValueId arg : labeled.target->args) {
        checkUse(context, id, end, arg);
      }
    }
  }
}

// ---- operand-types, result-types, immediates ----------------------------------------------------------------------

bool operandsInRange(const RuleContext &context, const SsaInstruction &instruction) {
  return std::all_of(instruction.operands.begin(), instruction.operands.end(), [&](SsaValueId id) {
    return context.validValue(id);
  });
}

void checkOperandTypes(const RuleContext &context,
                       SsaBlockId block,
                       const SsaInstruction &instruction,
                       const SsaOpSignature &signature) {
  if (instruction.operands.size() != signature.operands.size()) {
    context.report("operand-types",
                   block,
                   instruction.result,
                   opcodeName(instruction) + " takes " + std::to_string(signature.operands.size()) +
                       " operands, it has " + std::to_string(instruction.operands.size()));
    return;
  }
  for (size_t index = 0; index < signature.operands.size(); ++index) {
    const SsaValueId operand = instruction.operands[index];
    if (!ssaMaskHas(signature.operands[index], context.typeOf(operand))) {
      context.report("operand-types",
                     block,
                     operand,
                     opcodeName(instruction) + " operand " + std::to_string(index) + " has type " +
                         ssaTypeName(context.typeOf(operand)) +
                         ", which the opcode does not accept");
    }
  }
}

void checkResultType(const RuleContext &context,
                     SsaBlockId block,
                     const SsaInstruction &instruction,
                     const SsaOpSignature &signature) {
  const bool hasResult = instruction.result != SsaNoValue && context.validValue(instruction.result);
  if (instruction.result != SsaNoValue && !context.validValue(instruction.result)) {
    return; // value-definition reports it
  }
  if (signature.resultKind == SsaResultKind::None) {
    if (hasResult) {
      context.report(
          "result-types", block, instruction.result, opcodeName(instruction) + " has no result");
    }
    return;
  }
  if (!hasResult) {
    context.report("result-types",
                   block,
                   SsaNoValue,
                   opcodeName(instruction) + " has a result and none is defined");
    return;
  }
  const SsaType type = context.typeOf(instruction.result);
  SsaType expected = SsaType::Void;
  if (signature.resultKind == SsaResultKind::Fixed) {
    expected = signature.result;
  } else if (signature.resultKind == SsaResultKind::SameAsOperand &&
             signature.resultOperand < instruction.operands.size() &&
             context.validValue(instruction.operands[signature.resultOperand])) {
    expected = context.typeOf(instruction.operands[signature.resultOperand]);
  } else {
    return; // Free: any type but void, which value-definition checks
  }
  if (type != expected) {
    context.report("result-types",
                   block,
                   instruction.result,
                   opcodeName(instruction) + " gives " + ssaTypeName(expected) +
                       ", the result has type " + ssaTypeName(type));
  }
}

void checkInstruction(const RuleContext &context,
                      SsaBlockId block,
                      const SsaInstruction &instruction) {
  if (instruction.kind == SsaInstructionKind::Cast) {
    if (instruction.operands.size() != 1) {
      context.report("operand-types", block, instruction.result, "cast takes one operand");
    }
    if (instruction.result == SsaNoValue) {
      context.report("result-types", block, SsaNoValue, "cast has no result");
    }
    return;
  }
  SsaOpSignature signature;
  switch (ssaOpSignature(context.module, instruction.op, instruction.imm, signature)) {
  case SsaSignatureStatus::NoInstructionForm:
    context.report("immediates",
                   block,
                   instruction.result,
                   opcodeName(instruction) + " has no instruction form");
    return;
  case SsaSignatureStatus::BadImmediate:
    context.report("immediates",
                   block,
                   instruction.result,
                   opcodeName(instruction) + " immediate " + std::to_string(instruction.imm) +
                       " names no function or host import, or a function with no result");
    return;
  case SsaSignatureStatus::Ok:
    break;
  }
  if (instruction.isStringLiteral && instruction.imm >= context.module.stringTable.size()) {
    context.report("immediates",
                   block,
                   instruction.result,
                   "string literal " + std::to_string(instruction.imm) +
                       " is not in the string table");
  }
  if (!operandsInRange(context, instruction)) {
    return; // dominance reports the operand
  }
  checkOperandTypes(context, block, instruction, signature);
  checkResultType(context, block, instruction, signature);
}

// One pass over the instructions serves the three rules, which differ in what they report.
void ruleInstructions(const RuleContext &context) {
  for (size_t blockIndex = 0; blockIndex < context.function.blocks.size(); ++blockIndex) {
    for (const SsaInstruction &instruction : context.function.blocks[blockIndex].instructions) {
      checkInstruction(context, static_cast<SsaBlockId>(blockIndex), instruction);
    }
  }
}

// ---- return-type, condition-type ----------------------------------------------------------------------------------

void ruleReturnType(const RuleContext &context) {
  const SsaFunction &function = context.function;
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlockId id = static_cast<SsaBlockId>(blockIndex);
    const SsaTerminator &terminator = function.blocks[blockIndex].terminator;
    if (terminator.kind == SsaTerminatorKind::Ret) {
      if (function.returnType == SsaType::Void) {
        context.report("return-type", id, terminator.value, "ret in a function that returns void");
      } else if (context.validValue(terminator.value) &&
                 context.typeOf(terminator.value) != function.returnType) {
        context.report("return-type",
                       id,
                       terminator.value,
                       std::string("ret returns ") + ssaTypeName(context.typeOf(terminator.value)) +
                           ", the function returns " + ssaTypeName(function.returnType));
      }
    } else if (terminator.kind == SsaTerminatorKind::RetVoid &&
               function.returnType != SsaType::Void) {
      context.report("return-type",
                     id,
                     SsaNoValue,
                     std::string("ret_void in a function that returns ") +
                         ssaTypeName(function.returnType));
    }
  }
}

void ruleConditionType(const RuleContext &context) {
  const SsaFunction &function = context.function;
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaTerminator &terminator = function.blocks[blockIndex].terminator;
    if (terminator.kind == SsaTerminatorKind::CondBr && context.validValue(terminator.value) &&
        !ssaMaskHas(SsaMaskIntLike, context.typeOf(terminator.value))) {
      context.report("condition-type",
                     static_cast<SsaBlockId>(blockIndex),
                     terminator.value,
                     std::string("the condition has type ") +
                         ssaTypeName(context.typeOf(terminator.value)) + ", not an integer");
    }
  }
}

using Rule = void (*)(const RuleContext &);

// The per-function rules in the order the header lists them; operand-types, result-types and immediates share one pass.
constexpr Rule FunctionRules[] = {
    ruleFunctionShape,
    ruleValueDefinition,
    ruleEntryBlock,
    ruleTerminator,
    ruleBranchArguments,
    ruleDominance,
    ruleInstructions,
    ruleReturnType,
    ruleConditionType,
};

void ruleModuleEntry(const SsaModule &module, std::vector<SsaVerifierDiagnostic> &diagnostics) {
  if (module.entryIndex < -1 || (module.entryIndex >= 0 && static_cast<size_t>(module.entryIndex) >=
                                                               module.functions.size())) {
    SsaVerifierDiagnostic diagnostic;
    diagnostic.rule = "module-entry";
    diagnostic.message =
        "the entry index " + std::to_string(module.entryIndex) + " is not a function";
    diagnostics.push_back(std::move(diagnostic));
    return;
  }
  if (module.entryIndex >= 0 && module.functions[static_cast<size_t>(module.entryIndex)].isImport) {
    SsaVerifierDiagnostic diagnostic;
    diagnostic.rule = "module-entry";
    diagnostic.function = static_cast<size_t>(module.entryIndex);
    diagnostic.message = "the entry function is a declaration";
    diagnostics.push_back(std::move(diagnostic));
  }
}

} // namespace

bool verifySsaModule(const SsaModule &module, std::vector<SsaVerifierDiagnostic> &diagnostics) {
  diagnostics.clear();
  ruleModuleEntry(module, diagnostics);
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const SsaFunction &function = module.functions[index];
    const SsaDominators dominators = computeSsaDominators(function);
    const RuleContext context{module, function, index, dominators, diagnostics};
    for (const Rule rule : FunctionRules) {
      rule(context);
    }
  }
  return diagnostics.empty();
}

std::string formatSsaVerifierDiagnostic(const SsaModule &module,
                                        const SsaVerifierDiagnostic &diagnostic) {
  std::string text = "[" + diagnostic.rule + "]";
  if (diagnostic.function != SsaNoFunction && diagnostic.function < module.functions.size()) {
    text += " function " + module.functions[diagnostic.function].name;
  }
  if (diagnostic.block != SsaNoBlock) {
    text += " block b" + std::to_string(diagnostic.block);
  }
  if (diagnostic.value != SsaNoValue) {
    text += " value %" + std::to_string(diagnostic.value);
  }
  return text + ": " + diagnostic.message;
}

bool verifySsaModule(const SsaModule &module, std::string &error) {
  std::vector<SsaVerifierDiagnostic> diagnostics;
  if (verifySsaModule(module, diagnostics)) {
    error.clear();
    return true;
  }
  error = formatSsaVerifierDiagnostic(module, diagnostics.front());
  return false;
}

} // namespace primec
