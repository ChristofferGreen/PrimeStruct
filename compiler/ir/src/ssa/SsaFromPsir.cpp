#include "primec/ir/ssa/SsaFromPsir.h"

#include "SsaFunctionConverter.h"
#include "SsaTypeTable.h"
#include "primec/ir/IrOpcodeTable.h"

namespace primec {
namespace {

constexpr size_t MaxInferenceRounds = 6;

static_assert(static_cast<uint8_t>(IrValueType::Void) == static_cast<uint8_t>(SsaType::Void));
static_assert(static_cast<uint8_t>(IrValueType::I32) == static_cast<uint8_t>(SsaType::I32));
static_assert(static_cast<uint8_t>(IrValueType::I64) == static_cast<uint8_t>(SsaType::I64));
static_assert(static_cast<uint8_t>(IrValueType::U64) == static_cast<uint8_t>(SsaType::U64));
static_assert(static_cast<uint8_t>(IrValueType::U8) == static_cast<uint8_t>(SsaType::U8));
static_assert(static_cast<uint8_t>(IrValueType::F32) == static_cast<uint8_t>(SsaType::F32));
static_assert(static_cast<uint8_t>(IrValueType::F64) == static_cast<uint8_t>(SsaType::F64));
static_assert(static_cast<uint8_t>(IrValueType::Bool) == static_cast<uint8_t>(SsaType::Bool));
static_assert(static_cast<uint8_t>(IrValueType::Ptr) == static_cast<uint8_t>(SsaType::Ptr));
static_assert(static_cast<uint8_t>(IrValueType::F32x4) == static_cast<uint8_t>(SsaType::F32x4));
static_assert(static_cast<uint8_t>(IrValueType::I32x4) == static_cast<uint8_t>(SsaType::I32x4));
static_assert(static_cast<uint8_t>(IrValueType::I16x8) == static_cast<uint8_t>(SsaType::I16x8));
static_assert(static_cast<uint8_t>(IrValueType::U8x16) == static_cast<uint8_t>(SsaType::U8x16));

SsaType toSsaType(IrValueType type) {
  return static_cast<SsaType>(type);
}

bool allFunctionsHaveTypedSignatures(const IrModule &module) {
  for (const IrFunction &function : module.functions) {
    if (!function.hasTypedSignature) {
      return false;
    }
    if (function.parameterTypes.size() < function.parameterCount) {
      return false;
    }
  }
  return true;
}

// The return type of each function from the return opcodes in its body: a PSIR function says what it returns only by
// returning it. Fails for a function that returns two kinds of value (a 32-bit and a 64-bit integer are one kind).
// A problem found is reported in `deferred`: the bodies are converted first, so a function whose operand stack
// is broken says so before its return kinds do.
void collectReturnTypes(const IrModule &module,
                        std::vector<SsaType> &returnTypes,
                        std::string &deferred) {
  returnTypes.assign(module.functions.size(), SsaType::Void);
  std::vector<bool> returnsVoid(module.functions.size(), false);
  std::vector<bool> returnsValue(module.functions.size(), false);
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const IrFunction &function = module.functions[index];
    if (function.isImport) {
      returnTypes[index] = SsaType::I64;
      continue;
    }
    for (const IrInstruction &instruction : function.instructions) {
      SsaType type = SsaType::Void;
      switch (instruction.op) {
      case IrOpcode::ReturnVoid:
        returnsVoid[index] = true;
        continue;
      case IrOpcode::ReturnI32:
        type = SsaType::I32;
        break;
      case IrOpcode::ReturnI64:
        type = SsaType::I64;
        break;
      case IrOpcode::ReturnF32:
        type = SsaType::F32;
        break;
      case IrOpcode::ReturnF64:
        type = SsaType::F64;
        break;
      default:
        continue;
      }
      const bool integers =
          (type == SsaType::I32 || type == SsaType::I64) &&
          (returnTypes[index] == SsaType::I32 || returnTypes[index] == SsaType::I64);
      if (returnsValue[index] && integers && returnTypes[index] != type) {
        // A 32-bit and a 64-bit integer return in one function: it returns a 64-bit integer, and a slot already
        // holds an i32 sign-extended.
        returnTypes[index] = SsaType::I64;
        continue;
      }
      if (returnsValue[index] && returnTypes[index] != type) {
        if (deferred.empty()) {
          deferred = "function " + function.name + " returns two kinds of value";
        }
        continue;
      }
      returnsValue[index] = true;
      returnTypes[index] = type;
    }
    if (returnsValue[index] && returnsVoid[index]) {
      if (deferred.empty()) {
        deferred = "function " + function.name + " returns a value on one path and nothing on another";
      }
    }
  }
  // A function that never returns can be called as one that returns a value: its result is never read.
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op != IrOpcode::Call || instruction.imm >= module.functions.size()) {
        continue;
      }
      const size_t callee = static_cast<size_t>(instruction.imm);
      if (returnTypes[callee] != SsaType::Void) {
        continue;
      }
      if (returnsVoid[callee]) {
        if (deferred.empty()) {
          deferred = "Call of function " + module.functions[callee].name + ", which returns nothing";
        }
        continue;
      }
      returnTypes[callee] = SsaType::I64;
    }
  }
}

// What the type inference may not conclude: parameters that callers the module does not show also fill, and slots
// written by an instruction that does not name its value.
SsaTypeTable pinnedTable(const IrModule &module) {
  SsaTypeTable table(module);
  if (module.entryIndex >= 0) {
    table.pinParams(static_cast<size_t>(module.entryIndex));
  }
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const IrFunction &function = module.functions[index];
    if (function.isImport) {
      table.pinParams(index);
    }
    for (const IrInstruction &instruction : function.instructions) {
      if (instruction.op == IrOpcode::FunctionAddress) {
        table.pinParams(static_cast<size_t>(instruction.imm));
      } else if (instruction.op == IrOpcode::FileReadByte) {
        table.pinSlot(index, instruction.imm);
      }
    }
  }
  return table;
}

// The module with every signature set from `table` and `returnTypes`, and no blocks yet.
SsaModule skeleton(const IrModule &module,
                   const SsaTypeTable &table,
                   const std::vector<SsaType> &returnTypes) {
  SsaModule out;
  out.schemaVersion = module.schemaVersion;
  out.entryIndex = module.entryIndex;
  out.stringTable = module.stringTable;
  out.structLayouts = module.structLayouts;
  out.instructionSourceMap = module.instructionSourceMap;
  out.hostImports = module.hostImports;
  out.foreignImports = module.foreignImports;
  out.stringPushesMarked = module.stringPushesMarked;
  out.functions.resize(module.functions.size());
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const IrFunction &function = module.functions[index];
    SsaFunction &target = out.functions[index];
    target.name = function.name;
    target.metadata = function.metadata;
    target.localDebugSlots = function.localDebugSlots;
    target.isImport = function.isImport;
    target.importLibrary = function.importLibrary;
    target.shaderInfo = function.shaderInfo;
    target.computeInfo = function.computeInfo;
    target.computeDispatchInfo = function.computeDispatchInfo;
    target.returnType = returnTypes[index];
    for (size_t parameter = 0; parameter < function.parameterCount; ++parameter) {
      target.parameterTypes.push_back(table.paramType(index, parameter));
    }
  }
  return out;
}

} // namespace

bool convertPsirToSsa(const IrModule &module,
                      SsaModule &out,
                      std::string &error,
                      SsaConversionStats *stats,
                      const SsaConversionOptions &options) {
  const bool preTyped = allFunctionsHaveTypedSignatures(module);
  std::vector<SsaType> returnTypes;
  std::string returnTypeError;
  if (preTyped) {
    returnTypes.reserve(module.functions.size());
    for (const IrFunction &function : module.functions) {
      returnTypes.push_back(toSsaType(function.returnType));
    }
    // A function that never returns can still be called as one that returns a value.
    for (const IrFunction &function : module.functions) {
      for (const IrInstruction &instruction : function.instructions) {
        if (instruction.op != IrOpcode::Call || instruction.imm >= module.functions.size()) {
          continue;
        }
        const size_t callee = static_cast<size_t>(instruction.imm);
        if (returnTypes[callee] != SsaType::Void) {
          continue;
        }
        bool returnsVoid = false;
        for (const IrInstruction &calleeInst : module.functions[callee].instructions) {
          if (calleeInst.op == IrOpcode::ReturnVoid) {
            returnsVoid = true;
            break;
          }
        }
        if (returnsVoid) {
          if (returnTypeError.empty()) {
            returnTypeError =
                "Call of function " + module.functions[callee].name + ", which returns nothing";
          }
          continue;
        }
        returnTypes[callee] = SsaType::I64;
      }
    }
  } else {
    collectReturnTypes(module, returnTypes, returnTypeError);
  }
  const SsaTypeTable pinned = pinnedTable(module);

  SsaTypeTable current = pinned;
  if (preTyped) {
    current.seedFromTypedIr(module);
  }
  size_t rounds = 0;
  size_t casts = 0;
  SsaModule candidate;
  while (true) {
    ++rounds;
    casts = 0;
    SsaTypeTable observed = pinned;
    candidate = skeleton(module, current, returnTypes);
    for (size_t index = 0; index < module.functions.size(); ++index) {
      if (module.functions[index].isImport) {
        continue;
      }
      const SsaFunctionConversion conversion{
          module, index, current, observed, candidate, casts, options.foldConstantBranches};
      if (!convertPsirFunctionBody(conversion, error)) {
        return false;
      }
    }
    // When every function carries typed metadata from lowering, consume it directly in a single round.
    // Otherwise iterate until observed types match the table used (or the round cap is reached).
    if (preTyped || observed.sameAnswers(current) || rounds >= MaxInferenceRounds) {
      break;
    }
    current = std::move(observed);
  }

  if (stats != nullptr) {
    *stats = {};
    stats->functions = candidate.functions.size();
    stats->casts = casts;
    stats->rounds = rounds;
    for (const SsaFunction &function : candidate.functions) {
      stats->blocks += function.blocks.size();
      stats->values += function.values.size();
      for (const SsaBlock &block : function.blocks) {
        stats->instructions += block.instructions.size();
      }
    }
  }
  if (!returnTypeError.empty()) {
    error = returnTypeError;
    return false;
  }
  out = std::move(candidate);
  return true;
}

} // namespace primec
