#include "IrToGlslEmitterInternal.h"

#include <bit>
#include <cstdint>
#include <limits>

namespace primec::ir_to_glsl_internal {
namespace {

bool emitInstruction(const IrInstruction &instruction,
                     size_t index,
                     size_t nextIndex,
                     size_t instructionCount,
                     size_t functionCount,
                     const std::vector<std::string> &stringTable,
                     std::ostringstream &out,
                     std::string &error) {
  constexpr uint64_t MaxLocalIndex = 1023;
  const auto emitBinary = [&](const char *op) {
    out << "        int right = stack[--sp];\n";
    out << "        int left = stack[--sp];\n";
    out << "        stack[sp++] = left " << op << " right;\n";
    out << "        pc = " << nextIndex << ";\n";
    out << "        break;\n";
  };
  const auto emitShift = [&](const char *op) {
    out << "        int right = stack[--sp];\n";
    out << "        int left = stack[--sp];\n";
    out << "        stack[sp++] = left " << op << " (right & 31);\n";
    out << "        pc = " << nextIndex << ";\n";
    out << "        break;\n";
  };
  const auto emitCompare = [&](const char *op) {
    out << "        int right = stack[--sp];\n";
    out << "        int left = stack[--sp];\n";
    out << "        stack[sp++] = (left " << op << " right) ? 1 : 0;\n";
    out << "        pc = " << nextIndex << ";\n";
    out << "        break;\n";
  };
  const auto emitBinaryF32 = [&](const char *op) {
    out << "        float right = intBitsToFloat(stack[--sp]);\n";
    out << "        float left = intBitsToFloat(stack[--sp]);\n";
    out << "        stack[sp++] = floatBitsToInt(left " << op << " right);\n";
    out << "        pc = " << nextIndex << ";\n";
    out << "        break;\n";
  };
  const auto emitCompareF32 = [&](const char *op) {
    out << "        float right = intBitsToFloat(stack[--sp]);\n";
    out << "        float left = intBitsToFloat(stack[--sp]);\n";
    out << "        stack[sp++] = (left " << op << " right) ? 1 : 0;\n";
    out << "        pc = " << nextIndex << ";\n";
    out << "        break;\n";
  };
  const auto emitCompareU64 = [&](const char *op) {
    out << "        uint right = uint(stack[--sp]);\n";
    out << "        uint left = uint(stack[--sp]);\n";
    out << "        stack[sp++] = (left " << op << " right) ? 1 : 0;\n";
    out << "        pc = " << nextIndex << ";\n";
    out << "        break;\n";
  };

  switch (instruction.op) {
    case IrOpcode::PushI32: {
      const int32_t value = static_cast<int32_t>(instruction.imm);
      out << "        stack[sp++] = " << value << ";\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    }
    case IrOpcode::PushI64: {
      const int64_t value = static_cast<int64_t>(instruction.imm);
      if (value < std::numeric_limits<int32_t>::min() || value > std::numeric_limits<int32_t>::max()) {
        error = "IrToGlslEmitter i64 literal out of i32 range at instruction " + std::to_string(index);
        return false;
      }
      out << "        stack[sp++] = " << static_cast<int32_t>(value) << ";\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    }
    case IrOpcode::PushF32: {
      const uint32_t bits = static_cast<uint32_t>(instruction.imm);
      out << "        stack[sp++] = int(uint(" << bits << "u));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    }
    case IrOpcode::PushF64: {
      const double value = std::bit_cast<double>(instruction.imm);
      const float narrowed = static_cast<float>(value);
      const uint32_t bits = std::bit_cast<uint32_t>(narrowed);
      out << "        // Narrowed GLSL path lowers f64 literals through f32 payloads.\n";
      out << "        stack[sp++] = int(uint(" << bits << "u));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    }
    case IrOpcode::LoadLocal:
      if (instruction.imm > MaxLocalIndex) {
        error = "IrToGlslEmitter local index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        stack[sp++] = locals[" << instruction.imm << "];\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::StoreLocal:
      if (instruction.imm > MaxLocalIndex) {
        error = "IrToGlslEmitter local index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        locals[" << instruction.imm << "] = stack[--sp];\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::AddressOfLocal:
      if (instruction.imm > MaxLocalIndex) {
        error = "IrToGlslEmitter local index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        // GLSL backend lowers local addresses to deterministic slot-byte offsets.\n";
      out << "        stack[sp++] = " << (instruction.imm * 8) << ";\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::LoadIndirect:
      out << "        // GLSL backend loads locals through deterministic aligned byte-slot addressing.\n";
      out << "        uint loadIndirectAddress = uint(stack[--sp]);\n";
      out << "        int loadIndirectValue = 0;\n";
      out << "        if ((loadIndirectAddress & 7u) == 0u) {\n";
      out << "          uint loadIndirectIndex = loadIndirectAddress >> 3u;\n";
      out << "          if (loadIndirectIndex <= " << MaxLocalIndex << "u) {\n";
      out << "            loadIndirectValue = locals[loadIndirectIndex];\n";
      out << "          }\n";
      out << "        }\n";
      out << "        stack[sp++] = loadIndirectValue;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::StoreIndirect:
      out << "        // GLSL backend stores locals through deterministic aligned byte-slot addressing.\n";
      out << "        int storeIndirectValue = stack[--sp];\n";
      out << "        uint storeIndirectAddress = uint(stack[--sp]);\n";
      out << "        if ((storeIndirectAddress & 7u) == 0u) {\n";
      out << "          uint storeIndirectIndex = storeIndirectAddress >> 3u;\n";
      out << "          if (storeIndirectIndex <= " << MaxLocalIndex << "u) {\n";
      out << "            locals[storeIndirectIndex] = storeIndirectValue;\n";
      out << "          }\n";
      out << "        }\n";
      out << "        stack[sp++] = storeIndirectValue;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::Dup:
      out << "        stack[sp] = stack[sp - 1];\n";
      out << "        ++sp;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::Pop:
      out << "        --sp;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::AddI32:
      emitBinary("+");
      return true;
    case IrOpcode::SubI32:
      emitBinary("-");
      return true;
    case IrOpcode::MulI32:
      emitBinary("*");
      return true;
    case IrOpcode::DivI32:
      emitBinary("/");
      return true;
    case IrOpcode::NegI32:
      out << "        stack[sp - 1] = -stack[sp - 1];\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertI64ToI32:
      // GLSL ints are already 32-bit and wrap.
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::AddI64:
      emitBinary("+");
      return true;
    case IrOpcode::SubI64:
      emitBinary("-");
      return true;
    case IrOpcode::MulI64:
      emitBinary("*");
      return true;
    case IrOpcode::DivI64:
      emitBinary("/");
      return true;
    case IrOpcode::DivU64:
      out << "        uint right = uint(stack[--sp]);\n";
      out << "        uint left = uint(stack[--sp]);\n";
      out << "        stack[sp++] = int(left / right);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::NegI64:
      out << "        stack[sp - 1] = -stack[sp - 1];\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::AndI32:
    case IrOpcode::AndI64:
      emitBinary("&");
      return true;
    case IrOpcode::OrI32:
    case IrOpcode::OrI64:
      emitBinary("|");
      return true;
    case IrOpcode::XorI32:
    case IrOpcode::XorI64:
      emitBinary("^");
      return true;
    case IrOpcode::ShlI32:
    case IrOpcode::ShlI64:
      // GLSL ints are 32-bit, and a count of 32 or more is undefined there: the count is masked as the VM's I32 form.
      emitShift("<<");
      return true;
    case IrOpcode::ShrI32:
    case IrOpcode::ShrI64:
      emitShift(">>");
      return true;
    case IrOpcode::ShrU64:
      out << "        uint right = uint(stack[--sp]);\n";
      out << "        uint left = uint(stack[--sp]);\n";
      out << "        stack[sp++] = int(left >> (right & 31u));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FmaF32:
    case IrOpcode::FmaF64:
      // GLSL's built-in fma(a, b, c) is a fused multiply-add. The narrowed f64 path computes it on f32 payloads, like
      // the other f64 operations here.
      if (instruction.op == IrOpcode::FmaF64) {
        out << "        // Narrowed GLSL path lowers f64 fma through f32 payloads.\n";
      }
      out << "        float addend = intBitsToFloat(stack[--sp]);\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = floatBitsToInt(fma(left, right, addend));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::AddF32:
      emitBinaryF32("+");
      return true;
    case IrOpcode::SubF32:
      emitBinaryF32("-");
      return true;
    case IrOpcode::MulF32:
      emitBinaryF32("*");
      return true;
    case IrOpcode::DivF32:
      emitBinaryF32("/");
      return true;
    case IrOpcode::NegF32:
      out << "        float value = intBitsToFloat(stack[sp - 1]);\n";
      out << "        stack[sp - 1] = floatBitsToInt(-value);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::AddF64:
      out << "        // Narrowed GLSL path lowers f64 add through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = floatBitsToInt(left + right);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::SubF64:
      out << "        // Narrowed GLSL path lowers f64 sub through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = floatBitsToInt(left - right);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::MulF64:
      out << "        // Narrowed GLSL path lowers f64 mul through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = floatBitsToInt(left * right);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::DivF64:
      out << "        // Narrowed GLSL path lowers f64 div through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = floatBitsToInt(left / right);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::NegF64:
      out << "        // Narrowed GLSL path lowers f64 neg through f32 payloads.\n";
      out << "        float value = intBitsToFloat(stack[sp - 1]);\n";
      out << "        stack[sp - 1] = floatBitsToInt(-value);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CmpEqI32:
      emitCompare("==");
      return true;
    case IrOpcode::CmpNeI32:
      emitCompare("!=");
      return true;
    case IrOpcode::CmpLtI32:
      emitCompare("<");
      return true;
    case IrOpcode::CmpLeI32:
      emitCompare("<=");
      return true;
    case IrOpcode::CmpGtI32:
      emitCompare(">");
      return true;
    case IrOpcode::CmpGeI32:
      emitCompare(">=");
      return true;
    case IrOpcode::CmpEqI64:
      emitCompare("==");
      return true;
    case IrOpcode::CmpNeI64:
      emitCompare("!=");
      return true;
    case IrOpcode::CmpLtI64:
      emitCompare("<");
      return true;
    case IrOpcode::CmpLeI64:
      emitCompare("<=");
      return true;
    case IrOpcode::CmpGtI64:
      emitCompare(">");
      return true;
    case IrOpcode::CmpGeI64:
      emitCompare(">=");
      return true;
    case IrOpcode::CmpLtU64:
      emitCompareU64("<");
      return true;
    case IrOpcode::CmpLeU64:
      emitCompareU64("<=");
      return true;
    case IrOpcode::CmpGtU64:
      emitCompareU64(">");
      return true;
    case IrOpcode::CmpGeU64:
      emitCompareU64(">=");
      return true;
    case IrOpcode::CmpEqF32:
      emitCompareF32("==");
      return true;
    case IrOpcode::CmpNeF32:
      emitCompareF32("!=");
      return true;
    case IrOpcode::CmpLtF32:
      emitCompareF32("<");
      return true;
    case IrOpcode::CmpLeF32:
      emitCompareF32("<=");
      return true;
    case IrOpcode::CmpGtF32:
      emitCompareF32(">");
      return true;
    case IrOpcode::CmpGeF32:
      emitCompareF32(">=");
      return true;
    case IrOpcode::CmpEqF64:
      out << "        // Narrowed GLSL path lowers f64 equality compare through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = (left == right) ? 1 : 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CmpNeF64:
      out << "        // Narrowed GLSL path lowers f64 inequality compare through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = (left != right) ? 1 : 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CmpLtF64:
      out << "        // Narrowed GLSL path lowers f64 less-than compare through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = (left < right) ? 1 : 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CmpLeF64:
      out << "        // Narrowed GLSL path lowers f64 less-or-equal compare through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = (left <= right) ? 1 : 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CmpGtF64:
      out << "        // Narrowed GLSL path lowers f64 greater-than compare through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = (left > right) ? 1 : 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CmpGeF64:
      out << "        // Narrowed GLSL path lowers f64 greater-or-equal compare through f32 payloads.\n";
      out << "        float right = intBitsToFloat(stack[--sp]);\n";
      out << "        float left = intBitsToFloat(stack[--sp]);\n";
      out << "        stack[sp++] = (left >= right) ? 1 : 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF32ToI32:
      out << "        float value = intBitsToFloat(stack[--sp]);\n";
      out << "        int converted = 0;\n";
      out << "        if (isnan(value)) {\n";
      out << "          converted = 0;\n";
      out << "        } else if (value >= 2147483647.0) {\n";
      out << "          converted = 2147483647;\n";
      out << "        } else if (value <= -2147483648.0) {\n";
      out << "          converted = -2147483647 - 1;\n";
      out << "        } else {\n";
      out << "          converted = int(value);\n";
      out << "        }\n";
      out << "        stack[sp++] = converted;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF32ToI64:
      out << "        float value = intBitsToFloat(stack[--sp]);\n";
      out << "        int converted = 0;\n";
      out << "        if (isnan(value)) {\n";
      out << "          converted = 0;\n";
      out << "        } else if (value >= 2147483647.0) {\n";
      out << "          converted = 2147483647;\n";
      out << "        } else if (value <= -2147483648.0) {\n";
      out << "          converted = -2147483647 - 1;\n";
      out << "        } else {\n";
      out << "          converted = int(value);\n";
      out << "        }\n";
      out << "        stack[sp++] = converted;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF32ToU64:
      out << "        float value = intBitsToFloat(stack[--sp]);\n";
      out << "        uint converted = 0u;\n";
      out << "        if (isnan(value) || value <= 0.0) {\n";
      out << "          converted = 0u;\n";
      out << "        } else if (value >= 2147483647.0) {\n";
      out << "          converted = 2147483647u;\n";
      out << "        } else {\n";
      out << "          converted = uint(int(value));\n";
      out << "        }\n";
      out << "        stack[sp++] = int(converted);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertI32ToF32:
      out << "        stack[sp++] = floatBitsToInt(float(stack[--sp]));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertI64ToF32:
      out << "        stack[sp++] = floatBitsToInt(float(stack[--sp]));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertU64ToF32:
      out << "        stack[sp++] = floatBitsToInt(float(uint(stack[--sp])));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertI64ToF64:
      out << "        // Narrowed GLSL path lowers i64/f64 conversion through f32 payloads.\n";
      out << "        stack[sp++] = floatBitsToInt(float(stack[--sp]));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertU64ToF64:
      out << "        // Narrowed GLSL path lowers u64/f64 conversion through f32 payloads.\n";
      out << "        stack[sp++] = floatBitsToInt(float(uint(stack[--sp])));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertI32ToF64:
      out << "        // Narrowed GLSL path lowers i32/f64 conversion through f32 payloads.\n";
      out << "        stack[sp++] = floatBitsToInt(float(stack[--sp]));\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF64ToI32:
      out << "        // Narrowed GLSL path lowers f64/i32 conversion through f32 payloads.\n";
      out << "        float value = intBitsToFloat(stack[--sp]);\n";
      out << "        int converted = 0;\n";
      out << "        if (isnan(value)) {\n";
      out << "          converted = 0;\n";
      out << "        } else if (value >= 2147483647.0) {\n";
      out << "          converted = 2147483647;\n";
      out << "        } else if (value <= -2147483648.0) {\n";
      out << "          converted = -2147483647 - 1;\n";
      out << "        } else {\n";
      out << "          converted = int(value);\n";
      out << "        }\n";
      out << "        stack[sp++] = converted;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF64ToI64:
      out << "        // Narrowed GLSL path lowers f64/i64 conversion through f32 payloads.\n";
      out << "        float value = intBitsToFloat(stack[--sp]);\n";
      out << "        int converted = 0;\n";
      out << "        if (isnan(value)) {\n";
      out << "          converted = 0;\n";
      out << "        } else if (value >= 2147483647.0) {\n";
      out << "          converted = 2147483647;\n";
      out << "        } else if (value <= -2147483648.0) {\n";
      out << "          converted = -2147483647 - 1;\n";
      out << "        } else {\n";
      out << "          converted = int(value);\n";
      out << "        }\n";
      out << "        stack[sp++] = converted;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF64ToU64:
      out << "        // Narrowed GLSL path lowers f64/u64 conversion through f32 payloads.\n";
      out << "        float value = intBitsToFloat(stack[--sp]);\n";
      out << "        uint converted = 0u;\n";
      out << "        if (isnan(value) || value <= 0.0) {\n";
      out << "          converted = 0u;\n";
      out << "        } else if (value >= 2147483647.0) {\n";
      out << "          converted = 2147483647u;\n";
      out << "        } else {\n";
      out << "          converted = uint(int(value));\n";
      out << "        }\n";
      out << "        stack[sp++] = int(converted);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF32ToF64:
      out << "        // Narrowed GLSL path keeps f32/f64 conversion as bit-preserving passthrough.\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ConvertF64ToF32:
      out << "        // Narrowed GLSL path keeps f64/f32 conversion as bit-preserving passthrough.\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::PrintString: {
      const uint64_t stringIndex = decodePrintStringIndex(instruction.imm);
      if (stringIndex >= stringTable.size()) {
        error = "IrToGlslEmitter string index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        // GLSL backend ignores print-string side effects.\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    }
    case IrOpcode::PrintI32:
    case IrOpcode::PrintI64:
    case IrOpcode::PrintU64:
    case IrOpcode::PrintStringDynamic:
    case IrOpcode::PrintArgv:
    case IrOpcode::PrintArgvUnsafe:
      out << "        --sp; // GLSL backend ignores print side effects.\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileOpenRead:
      if (instruction.imm >= stringTable.size()) {
        error = "IrToGlslEmitter string index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        // GLSL backend cannot open files; push deterministic invalid file handle.\n";
      out << "        stack[sp++] = -1;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileOpenWrite:
      if (instruction.imm >= stringTable.size()) {
        error = "IrToGlslEmitter string index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        // GLSL backend cannot open files; push deterministic invalid file handle.\n";
      out << "        stack[sp++] = -1;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileOpenAppend:
      if (instruction.imm >= stringTable.size()) {
        error = "IrToGlslEmitter string index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        // GLSL backend cannot open files; push deterministic invalid file handle.\n";
      out << "        stack[sp++] = -1;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileOpenReadDynamic:
    case IrOpcode::FileOpenWriteDynamic:
    case IrOpcode::FileOpenAppendDynamic:
      out << "        --sp; // GLSL backend cannot open files; discard dynamic path index.\n";
      out << "        stack[sp++] = -1;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileClose:
      out << "        // GLSL backend cannot close files; replace handle with deterministic success code.\n";
      out << "        stack[sp - 1] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileFlush:
      out << "        // GLSL backend cannot flush files; replace handle with deterministic success code.\n";
      out << "        stack[sp - 1] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteI32:
      out << "        // GLSL backend cannot write files; consume value/handle and push deterministic success code.\n";
      out << "        sp -= 2;\n";
      out << "        stack[sp++] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteI64:
      out << "        // GLSL backend cannot write files; consume value/handle and push deterministic success code.\n";
      out << "        sp -= 2;\n";
      out << "        stack[sp++] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteU64:
      out << "        // GLSL backend cannot write files; consume value/handle and push deterministic success code.\n";
      out << "        sp -= 2;\n";
      out << "        stack[sp++] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteStringDynamic:
      out << "        // GLSL backend cannot write files; consume string index/handle and push deterministic success code.\n";
      out << "        sp -= 2;\n";
      out << "        stack[sp++] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteByte:
      out << "        // GLSL backend cannot write files; consume byte/handle and push deterministic success code.\n";
      out << "        sp -= 2;\n";
      out << "        stack[sp++] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteNewline:
      out << "        // GLSL backend cannot write files; replace handle with deterministic success code.\n";
      out << "        stack[sp - 1] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::FileWriteString:
      if (instruction.imm >= stringTable.size()) {
        error = "IrToGlslEmitter string index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        // GLSL backend cannot write files; replace handle with deterministic success code.\n";
      out << "        stack[sp - 1] = 0;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::LoadStringByte:
      if (instruction.imm >= stringTable.size()) {
        error = "IrToGlslEmitter string index out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        uint stringByteIndex = uint(stack[--sp]);\n";
      out << "        int stringByte = 0;\n";
      out << "        switch (stringByteIndex) {\n";
      for (size_t byteIndex = 0; byteIndex < stringTable[static_cast<size_t>(instruction.imm)].size(); ++byteIndex) {
        const uint32_t byteValue =
            static_cast<uint32_t>(static_cast<unsigned char>(stringTable[static_cast<size_t>(instruction.imm)][byteIndex]));
        out << "          case " << byteIndex << "u: stringByte = " << byteValue << "; break;\n";
      }
      out << "          default: stringByte = 0; break;\n";
      out << "        }\n";
      out << "        stack[sp++] = stringByte;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::LoadStringLength:
      out << "        uint stringLengthIndex = uint(stack[--sp]);\n";
      out << "        int stringLength = 0;\n";
      out << "        switch (stringLengthIndex) {\n";
      for (size_t stringIndex = 0; stringIndex < stringTable.size(); ++stringIndex) {
        out << "          case " << stringIndex << "u: stringLength = "
            << stringTable[stringIndex].size() << "; break;\n";
      }
      out << "          default: stringLength = 0; break;\n";
      out << "        }\n";
      out << "        stack[sp++] = stringLength;\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::Jump:
      if (instruction.imm > instructionCount) {
        error = "IrToGlslEmitter jump target out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        pc = " << instruction.imm << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::JumpIfZero:
      if (instruction.imm > instructionCount) {
        error = "IrToGlslEmitter jump target out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        int cond = stack[--sp];\n";
      out << "        pc = (cond == 0) ? " << instruction.imm << " : " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::Call:
      if (instruction.imm >= functionCount) {
        error = "IrToGlslEmitter call target out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        stack[sp++] = ps_entry_" << instruction.imm << "(stack, sp);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::CallVoid:
      if (instruction.imm >= functionCount) {
        error = "IrToGlslEmitter call target out of range at instruction " + std::to_string(index);
        return false;
      }
      out << "        ps_entry_" << instruction.imm << "(stack, sp);\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::PushArgc:
      out << "        stack[sp++] = 0; // GLSL backend has no argv\n";
      out << "        pc = " << nextIndex << ";\n";
      out << "        break;\n";
      return true;
    case IrOpcode::ReturnF32:
      out << "        return stack[--sp];\n";
      return true;
    case IrOpcode::ReturnI32:
      out << "        return stack[--sp];\n";
      return true;
    case IrOpcode::ReturnI64:
      out << "        return stack[--sp];\n";
      return true;
    case IrOpcode::ReturnF64:
      out << "        // Narrowed GLSL path returns f64 values through f32 payloads.\n";
      out << "        return stack[--sp];\n";
      return true;
    case IrOpcode::ReturnVoid:
      out << "        return 0;\n";
      return true;
    default:
      error = "IrToGlslEmitter unsupported opcode in /" + std::to_string(index) + ": " +
              std::to_string(static_cast<int>(instruction.op));
      return false;
  }
}

} // namespace

bool emitFunction(const IrFunction &function,
                  size_t functionIndex,
                  size_t functionCount,
                  const std::vector<std::string> &stringTable,
                  std::ostringstream &out,
                  std::string &error) {
  if (function.instructions.empty()) {
    error = "IrToGlslEmitter function has no instructions at index " + std::to_string(functionIndex);
    return false;
  }

  out << "int ps_entry_" << functionIndex << "(inout int stack[1024], inout int sp) {\n";
  out << "  int locals[1024];\n";
  out << "  for (int i = 0; i < 1024; ++i) {\n";
  out << "    locals[i] = 0;\n";
  out << "  }\n";
  out << "  int pc = 0;\n";
  out << "  while (true) {\n";
  out << "    switch (pc) {\n";

  const size_t instructionCount = function.instructions.size();
  for (size_t i = 0; i < instructionCount; ++i) {
    const size_t next = i + 1;
    out << "      case " << i << ": {\n";
    if (!emitInstruction(function.instructions[i], i, next, instructionCount, functionCount, stringTable, out,
                         error)) {
      return false;
    }
    out << "      }\n";
  }

  out << "      default: {\n";
  out << "        return 0;\n";
  out << "      }\n";
  out << "    }\n";
  out << "  }\n";
  out << "}\n";
  return true;
}

} // namespace primec::ir_to_glsl_internal
