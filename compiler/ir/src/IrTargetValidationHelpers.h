#pragma once

#include "primec/ir/Ir.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrValidation.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace primec {

constexpr uint8_t TargetMinOpcode = IrOpcodeMin;
constexpr uint8_t TargetMaxOpcode = IrOpcodeMax;
constexpr uint64_t TargetMaxGlslLocalIndex = 1023;
constexpr uint32_t TargetMaxCallParameterCount = 4096;
constexpr size_t TargetMaxForeignParameterCount = 4096;

constexpr uint64_t TargetKnownEffectMask =
    EffectIoOut | EffectIoErr | EffectHeapAlloc | EffectPathSpaceNotify | EffectPathSpaceInsert |
    EffectPathSpaceTake | EffectFileWrite | EffectGpuDispatch | EffectPathSpaceBind |
    EffectPathSpaceSchedule | EffectFileRead | EffectTask | EffectNetIo | EffectAtomic |
    EffectLock | EffectChannel | EffectBuildRun | EffectFfi;
constexpr uint64_t TargetKnownWasmWasiEffectMask = EffectIoOut | EffectIoErr | EffectHeapAlloc |
                                                   EffectFileWrite | EffectFileRead | EffectTask |
                                                   EffectAtomic | EffectLock | EffectChannel;
constexpr uint64_t TargetKnownWasmBrowserEffectMask = 0ull;
constexpr uint64_t TargetGlslRejectedEffectMask = EffectNetIo;

bool isWasmTarget(IrValidationTarget target);
bool isGlslTarget(IrValidationTarget target);
const char *wasmTargetName(IrValidationTarget target);

bool isAtomicOpcode(IrOpcode op);
bool isMutexOpcode(IrOpcode op);
bool isConditionOpcode(IrOpcode op);
const char *atomicRejectingBackendName(IrValidationTarget target);

bool isByteOpcode(IrOpcode op);
bool byteOpcodeRefusedFor(IrOpcode op, IrValidationTarget target);
bool nativeEmitsByteMemory();

bool isGlslOpcodeAllowed(IrOpcode op);
bool isWasmOpcodeAllowedForTarget(IrOpcode op, IrValidationTarget target);

const char *wasmOpcodeFeature(IrOpcode op);
std::string wasmUnsupportedOpcodeMessage(IrOpcode op, IrValidationTarget target);
std::string refusedOpcodeSuffix(IrOpcode op,
                                IrValidationTarget target,
                                const std::string &hostName = "");

bool failTargetFunction(size_t functionIndex,
                        const std::string &functionName,
                        const std::string &detail,
                        std::string &error);

bool failTargetInstruction(size_t functionIndex,
                           const std::string &functionName,
                           size_t instructionIndex,
                           const std::string &detail,
                           std::string &error);

bool validateTargetPrintFlags(size_t functionIndex,
                              const std::string &functionName,
                              size_t instructionIndex,
                              uint64_t imm,
                              std::string &error);

bool validateTargetStringIndex(size_t functionIndex,
                               const std::string &functionName,
                               size_t instructionIndex,
                               uint64_t stringIndex,
                               size_t stringCount,
                               IrValidationTarget target,
                               std::string &error);

bool validateTargetFunctionMetadata(size_t functionIndex,
                                    const std::string &functionName,
                                    const IrExecutionMetadata &metadata,
                                    IrValidationTarget target,
                                    std::string &error);

bool validateTargetTrapAllowed(size_t functionIndex,
                               const std::string &functionName,
                               size_t instructionIndex,
                               IrValidationTarget target,
                               std::string &error);

bool validateTargetConcurrencyOpcode(size_t functionIndex,
                                     const std::string &functionName,
                                     size_t instructionIndex,
                                     IrOpcode op,
                                     IrValidationTarget target,
                                     const char *backendName,
                                     std::string &error);

bool validateTargetImportTables(const std::vector<IrHostImport> &hostImports,
                                const std::vector<IrForeignImport> &foreignImports,
                                std::string &error);

std::string validateTargetForeignOpcode(const std::vector<IrForeignImport> &foreignImports,
                                        IrOpcode op,
                                        uint64_t imm,
                                        IrValidationTarget target);

bool validateTargetSimdOpcode(size_t functionIndex,
                              const std::string &functionName,
                              size_t instructionIndex,
                              IrOpcode op,
                              uint64_t imm,
                              IrValidationTarget target,
                              std::string &error);

// Validates opcode- and target-level rules shared by PSIR and SSA validation.
// Does not check function-table jump/call bounds (callers handle their own
// function table container and jump representation).
bool validateTargetInstructionCommon(size_t functionIndex,
                                     const std::string &functionName,
                                     size_t instructionIndex,
                                     IrOpcode op,
                                     uint64_t imm,
                                     bool isStringLiteral,
                                     size_t stringCount,
                                     const std::vector<IrHostImport> &hostImports,
                                     const std::vector<IrForeignImport> &foreignImports,
                                     IrValidationTarget target,
                                     std::string &error);

} // namespace primec
