#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

#include "third_party/doctest.h"

#include <bit>
#include <cstdint>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.optexe");

namespace {

using primec::IrForeignValueKind;
using primec::IrOpcode;
using primec::IrShaderInfo;
using primec::IrShaderStage;
using primec::SsaBlock;
using primec::SsaBranchTarget;
using primec::SsaFunction;
using primec::SsaInstruction;
using primec::SsaInstructionKind;
using primec::SsaModule;
using primec::SsaNoValue;
using primec::SsaTerminatorKind;
using primec::SsaType;
using primec::SsaValueId;

std::string unescapeCStringLiteral(const std::string &escaped) {
  std::string out;
  out.reserve(escaped.size());
  for (size_t i = 0; i < escaped.size(); ++i) {
    if (escaped[i] == '\\' && i + 1 < escaped.size()) {
      const char next = escaped[++i];
      switch (next) {
      case 'n':
        out.push_back('\n');
        break;
      case 't':
        out.push_back('\t');
        break;
      case 'r':
        out.push_back('\r');
        break;
      case '\\':
        out.push_back('\\');
        break;
      case '"':
        out.push_back('"');
        break;
      default:
        out.push_back(next);
        break;
      }
    } else {
      out.push_back(escaped[i]);
    }
  }
  return out;
}

// Extracts the MSL string literal from the generated C++ descriptor for shader function `fnIdx`.
std::string extractMslForFunction(const std::string &cppSource, size_t fnIdx) {
  const std::string marker = "ps_shader_desc_" + std::to_string(fnIdx) + " = {";
  const size_t start = cppSource.find(marker);
  REQUIRE(start != std::string::npos);
  const size_t quoteStart = cppSource.find('"', start);
  REQUIRE(quoteStart != std::string::npos);
  size_t i = quoteStart + 1;
  while (i < cppSource.size()) {
    if (cppSource[i] == '\\') {
      i += 2;
      continue;
    }
    if (cppSource[i] == '"') {
      return unescapeCStringLiteral(cppSource.substr(quoteStart + 1, i - quoteStart - 1));
    }
    ++i;
  }
  FAIL("unterminated MSL string literal in generated C++");
  return {};
}

SsaValueId emitInst(SsaFunction &fn,
                    uint32_t blockIdx,
                    IrOpcode op,
                    uint64_t imm,
                    std::vector<SsaValueId> operands,
                    SsaType resultType) {
  SsaBlock &b = fn.blocks[blockIdx];
  const uint32_t instIdx = static_cast<uint32_t>(b.instructions.size());
  SsaValueId dst = SsaNoValue;
  if (resultType != SsaType::Void) {
    dst = fn.addValue(resultType, false, blockIdx, instIdx);
  }
  SsaInstruction inst;
  inst.kind = SsaInstructionKind::Op;
  inst.op = op;
  inst.imm = imm;
  inst.operands = std::move(operands);
  inst.result = dst;
  b.instructions.push_back(std::move(inst));
  return dst;
}

SsaValueId emitPtrOffset(SsaFunction &fn,
                         uint32_t blockIdx,
                         SsaValueId basePtr,
                         uint64_t byteOffset) {
  if (byteOffset == 0) {
    return basePtr;
  }
  const SsaValueId offVal = emitInst(fn, blockIdx, IrOpcode::PushI64, byteOffset, {}, SsaType::I64);
  return emitInst(fn, blockIdx, IrOpcode::AddI64, 0, {basePtr, offVal}, SsaType::Ptr);
}

SsaValueId emitLoadF32(SsaFunction &fn,
                       uint32_t blockIdx,
                       SsaValueId basePtr,
                       uint64_t byteOffset) {
  const SsaValueId addr = emitPtrOffset(fn, blockIdx, basePtr, byteOffset);
  return emitInst(fn, blockIdx, IrOpcode::LoadWidth,
                  static_cast<uint64_t>(IrForeignValueKind::F32), {addr}, SsaType::F32);
}

void emitStoreF32(SsaFunction &fn,
                  uint32_t blockIdx,
                  SsaValueId basePtr,
                  uint64_t byteOffset,
                  SsaValueId val) {
  const SsaValueId addr = emitPtrOffset(fn, blockIdx, basePtr, byteOffset);
  emitInst(fn, blockIdx, IrOpcode::StoreWidth, static_cast<uint64_t>(IrForeignValueKind::F32),
           {addr, val}, SsaType::F32);
}

// Adds a pure scalar helper: `scale_coord(f32 p, f32 s) -> f32 { return p * s; }`.
size_t addScaleCoordHelper(SsaModule &module) {
  const size_t idx = module.functions.size();
  SsaFunction fn;
  fn.name = "/scale_coord";
  fn.parameterTypes = {SsaType::F32, SsaType::F32};
  fn.returnType = SsaType::F32;
  fn.blocks.emplace_back();
  const SsaValueId p = fn.addValue(SsaType::F32, true, 0, 0);
  const SsaValueId s = fn.addValue(SsaType::F32, true, 0, 1);
  fn.blocks[0].params = {p, s};
  const SsaValueId prod = emitInst(fn, 0, IrOpcode::MulF32, 0, {p, s}, SsaType::F32);
  fn.blocks[0].terminator.kind = SsaTerminatorKind::Ret;
  fn.blocks[0].terminator.value = prod;
  module.functions.push_back(std::move(fn));
  return idx;
}

// Adds a branching scalar helper: `clamp_max(f32 a, f32 b) -> f32 { return a > b ? a : b; }`.
size_t addBranchingMaxHelper(SsaModule &module) {
  const size_t idx = module.functions.size();
  SsaFunction fn;
  fn.name = "/clamp_max";
  fn.parameterTypes = {SsaType::F32, SsaType::F32};
  fn.returnType = SsaType::F32;
  fn.blocks.resize(4);
  const SsaValueId a = fn.addValue(SsaType::F32, true, 0, 0);
  const SsaValueId b = fn.addValue(SsaType::F32, true, 0, 1);
  fn.blocks[0].params = {a, b};
  const SsaValueId cmp = emitInst(fn, 0, IrOpcode::CmpGtF32, 0, {a, b}, SsaType::Bool);
  fn.blocks[0].terminator.kind = SsaTerminatorKind::CondBr;
  fn.blocks[0].terminator.value = cmp;
  fn.blocks[0].terminator.onTrue = SsaBranchTarget{1, {}};
  fn.blocks[0].terminator.onFalse = SsaBranchTarget{2, {}};

  fn.blocks[1].terminator.kind = SsaTerminatorKind::Br;
  fn.blocks[1].terminator.onTrue = SsaBranchTarget{3, {a}};

  fn.blocks[2].terminator.kind = SsaTerminatorKind::Br;
  fn.blocks[2].terminator.onTrue = SsaBranchTarget{3, {b}};

  const SsaValueId res = fn.addValue(SsaType::F32, true, 3, 0);
  fn.blocks[3].params = {res};
  fn.blocks[3].terminator.kind = SsaTerminatorKind::Ret;
  fn.blocks[3].terminator.value = res;
  module.functions.push_back(std::move(fn));
  return idx;
}

size_t addTextureSampleDecl(SsaModule &module) {
  const size_t idx = module.functions.size();
  SsaFunction fn;
  fn.name = "/std/gfx/Texture/sample";
  fn.parameterTypes = {SsaType::Ptr, SsaType::Ptr, SsaType::Ptr};
  fn.returnType = SsaType::Ptr;
  module.functions.push_back(std::move(fn));
  return idx;
}

void addDummyMain(SsaModule &module) {
  const int32_t idx = static_cast<int32_t>(module.functions.size());
  SsaFunction fn;
  fn.name = "/main";
  fn.returnType = SsaType::I32;
  fn.blocks.emplace_back();
  const SsaValueId z = emitInst(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
  fn.blocks[0].terminator.kind = SsaTerminatorKind::Ret;
  fn.blocks[0].terminator.value = z;
  module.functions.push_back(std::move(fn));
  module.entryIndex = idx;
}

} // namespace

TEST_CASE("direct-register MSL lowering emits native registers for vertex and fragment shaders") {
  SsaModule module;
  const size_t scaleIdx = addScaleCoordHelper(module);
  const size_t maxIdx = addBranchingMaxHelper(module);
  const size_t texSampleIdx = addTextureSampleDecl(module);

  // Vertex shader: (vert: Ptr, uni: Ptr, outVary: Ptr)
  const size_t vertIdx = module.functions.size();
  {
    SsaFunction fn;
    fn.name = "/demo_vert";
    fn.parameterTypes = {SsaType::Ptr, SsaType::Ptr, SsaType::Ptr};
    fn.returnType = SsaType::Void;
    fn.shaderInfo.stage = IrShaderStage::Vertex;
    fn.shaderInfo.vertexBytes = 20u;    // px, py, pz, u, v
    fn.shaderInfo.uniformBytes = 16u;   // tintR, tintG, tintB, scale
    fn.shaderInfo.varyingFloats = 6u;   // cx, cy, cz, cw, u, v
    fn.blocks.emplace_back();
    const SsaValueId vertPtr = fn.addValue(SsaType::Ptr, true, 0, 0);
    const SsaValueId uniPtr = fn.addValue(SsaType::Ptr, true, 0, 1);
    const SsaValueId outPtr = fn.addValue(SsaType::Ptr, true, 0, 2);
    fn.blocks[0].params = {vertPtr, uniPtr, outPtr};

    const SsaValueId px = emitLoadF32(fn, 0, vertPtr, 0);
    const SsaValueId py = emitLoadF32(fn, 0, vertPtr, 4);
    const SsaValueId pz = emitLoadF32(fn, 0, vertPtr, 8);
    const SsaValueId u = emitLoadF32(fn, 0, vertPtr, 12);
    const SsaValueId v = emitLoadF32(fn, 0, vertPtr, 16);
    const SsaValueId scale = emitLoadF32(fn, 0, uniPtr, 12);

    const SsaValueId cx =
        emitInst(fn, 0, IrOpcode::Call, scaleIdx, {px, scale}, SsaType::F32);
    const SsaValueId cy =
        emitInst(fn, 0, IrOpcode::Call, scaleIdx, {py, scale}, SsaType::F32);
    const SsaValueId one =
        emitInst(fn, 0, IrOpcode::PushF32, std::bit_cast<uint32_t>(1.0f), {}, SsaType::F32);

    emitStoreF32(fn, 0, outPtr, 0, cx);
    emitStoreF32(fn, 0, outPtr, 4, cy);
    emitStoreF32(fn, 0, outPtr, 8, pz);
    emitStoreF32(fn, 0, outPtr, 12, one);
    emitStoreF32(fn, 0, outPtr, 16, u);
    emitStoreF32(fn, 0, outPtr, 20, v);
    fn.blocks[0].terminator.kind = SsaTerminatorKind::RetVoid;
    module.functions.push_back(std::move(fn));
  }

  // Fragment shader: (vary: Ptr, uni: Ptr, tex: Ptr, outColor: Ptr)
  const size_t fragIdx = module.functions.size();
  {
    SsaFunction fn;
    fn.name = "/demo_frag";
    fn.parameterTypes = {SsaType::Ptr, SsaType::Ptr, SsaType::Ptr, SsaType::Ptr};
    fn.returnType = SsaType::Void;
    fn.shaderInfo.stage = IrShaderStage::Fragment;
    fn.shaderInfo.uniformBytes = 16u;
    fn.shaderInfo.varyingFloats = 6u;
    fn.shaderInfo.hasTextureArg = true;
    fn.blocks.emplace_back();
    const SsaValueId varyPtr = fn.addValue(SsaType::Ptr, true, 0, 0);
    const SsaValueId uniPtr = fn.addValue(SsaType::Ptr, true, 0, 1);
    const SsaValueId texPtr = fn.addValue(SsaType::Ptr, true, 0, 2);
    const SsaValueId outPtr = fn.addValue(SsaType::Ptr, true, 0, 3);
    fn.blocks[0].params = {varyPtr, uniPtr, texPtr, outPtr};

    const SsaValueId u = emitLoadF32(fn, 0, varyPtr, 16);
    const SsaValueId v = emitLoadF32(fn, 0, varyPtr, 20);
    const SsaValueId uvSlot =
        emitInst(fn, 0, IrOpcode::AddressOfLocalBytes, 0, {}, SsaType::Ptr);
    emitStoreF32(fn, 0, uvSlot, 0, u);
    emitStoreF32(fn, 0, uvSlot, 4, v);

    const SsaValueId colSlot =
        emitInst(fn, 0, IrOpcode::AddressOfLocalBytes, 1, {}, SsaType::Ptr);
    emitInst(fn, 0, IrOpcode::Call, texSampleIdx, {texPtr, uvSlot, colSlot}, SsaType::Ptr);

    const SsaValueId cr = emitLoadF32(fn, 0, colSlot, 0);
    const SsaValueId cg = emitLoadF32(fn, 0, colSlot, 4);
    const SsaValueId cb = emitLoadF32(fn, 0, colSlot, 8);
    const SsaValueId tr = emitLoadF32(fn, 0, uniPtr, 0);
    const SsaValueId tg = emitLoadF32(fn, 0, uniPtr, 4);
    const SsaValueId tb = emitLoadF32(fn, 0, uniPtr, 8);

    const SsaValueId half =
        emitInst(fn, 0, IrOpcode::PushF32, std::bit_cast<uint32_t>(0.5f), {}, SsaType::F32);
    const SsaValueId zero =
        emitInst(fn, 0, IrOpcode::PushF32, std::bit_cast<uint32_t>(0.0f), {}, SsaType::F32);
    const SsaValueId ndotl =
        emitInst(fn, 0, IrOpcode::Call, maxIdx, {half, zero}, SsaType::F32);
    const SsaValueId one =
        emitInst(fn, 0, IrOpcode::PushF32, std::bit_cast<uint32_t>(1.0f), {}, SsaType::F32);

    const SsaValueId outR = emitInst(
        fn, 0, IrOpcode::MulF32, 0,
        {emitInst(fn, 0, IrOpcode::MulF32, 0, {cr, tr}, SsaType::F32), ndotl}, SsaType::F32);
    const SsaValueId outG = emitInst(
        fn, 0, IrOpcode::MulF32, 0,
        {emitInst(fn, 0, IrOpcode::MulF32, 0, {cg, tg}, SsaType::F32), ndotl}, SsaType::F32);
    const SsaValueId outB = emitInst(
        fn, 0, IrOpcode::MulF32, 0,
        {emitInst(fn, 0, IrOpcode::MulF32, 0, {cb, tb}, SsaType::F32), ndotl}, SsaType::F32);

    emitStoreF32(fn, 0, outPtr, 0, outR);
    emitStoreF32(fn, 0, outPtr, 4, outG);
    emitStoreF32(fn, 0, outPtr, 8, outB);
    emitStoreF32(fn, 0, outPtr, 12, one);
    fn.blocks[0].terminator.kind = SsaTerminatorKind::RetVoid;
    module.functions.push_back(std::move(fn));
  }

  addDummyMain(module);

  std::string cppSource;
  std::string error;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSsaSource(module, cppSource, error), error);

  const std::string vertMsl = extractMslForFunction(cppSource, vertIdx);
  CHECK(vertMsl.find("PsMslByteArena") == std::string::npos);
  CHECK(vertMsl.find("uchar bytes[") == std::string::npos);
  CHECK(vertMsl.find("ulong mem[") == std::string::npos);
  CHECK(vertMsl.find("ps_load_width") == std::string::npos);
  CHECK(vertMsl.find("ps_store_width") == std::string::npos);
  CHECK(vertMsl.find("ps_f32(") == std::string::npos);
  CHECK(vertMsl.find("ps_slot_f32(") == std::string::npos);
  CHECK(vertMsl.find("switch (__bb)") == std::string::npos);
  CHECK(vertMsl.find("constant uint *rawUniforms [[buffer(1)]]") != std::string::npos);
  CHECK(vertMsl.find("static float ps_msl_fn_" + std::to_string(scaleIdx)) != std::string::npos);

  const std::string fragMsl = extractMslForFunction(cppSource, fragIdx);
  CHECK(fragMsl.find("PsMslByteArena") == std::string::npos);
  CHECK(fragMsl.find("uchar bytes[") == std::string::npos);
  CHECK(fragMsl.find("ulong mem[") == std::string::npos);
  CHECK(fragMsl.find("ps_load_width") == std::string::npos);
  CHECK(fragMsl.find("ps_store_width") == std::string::npos);
  CHECK(fragMsl.find("constant uint *rawUniforms [[buffer(1)]]") != std::string::npos);
  CHECK(fragMsl.find("ps_tex0.sample(ps_samp0, float2(") != std::string::npos);
  CHECK(fragMsl.find("float lb_") != std::string::npos);
  CHECK(fragMsl.find("static float ps_msl_fn_" + std::to_string(maxIdx)) != std::string::npos);
}

TEST_CASE("direct-register MSL lowering handles branching fragment shaders and falls back on dynamic offsets") {
  // Part 1: branching entry fragment shader (two-sided lighting pattern)
  {
    SsaModule module;
    const size_t maxIdx = addBranchingMaxHelper(module);
    const size_t fragIdx = module.functions.size();
    SsaFunction fn;
    fn.name = "/two_sided_frag";
    fn.parameterTypes = {SsaType::Ptr, SsaType::Ptr, SsaType::Ptr};
    fn.returnType = SsaType::Void;
    fn.shaderInfo.stage = IrShaderStage::Fragment;
    fn.shaderInfo.uniformBytes = 16u;
    fn.shaderInfo.varyingFloats = 6u;
    fn.shaderInfo.hasTextureArg = false;
    fn.blocks.resize(4);

    const SsaValueId varyPtr = fn.addValue(SsaType::Ptr, true, 0, 0);
    const SsaValueId uniPtr = fn.addValue(SsaType::Ptr, true, 0, 1);
    const SsaValueId outPtr = fn.addValue(SsaType::Ptr, true, 0, 2);
    fn.blocks[0].params = {varyPtr, uniPtr, outPtr};
    const SsaValueId nz = emitLoadF32(fn, 0, varyPtr, 16);
    const SsaValueId zero =
        emitInst(fn, 0, IrOpcode::PushF32, std::bit_cast<uint32_t>(0.0f), {}, SsaType::F32);
    const SsaValueId isFront = emitInst(fn, 0, IrOpcode::CmpGeF32, 0, {nz, zero}, SsaType::Bool);
    fn.blocks[0].terminator.kind = SsaTerminatorKind::CondBr;
    fn.blocks[0].terminator.value = isFront;
    fn.blocks[0].terminator.onTrue = SsaBranchTarget{1, {}};
    fn.blocks[0].terminator.onFalse = SsaBranchTarget{2, {}};

    const SsaValueId litFront = emitInst(fn, 1, IrOpcode::Call, maxIdx, {nz, zero}, SsaType::F32);
    fn.blocks[1].terminator.kind = SsaTerminatorKind::Br;
    fn.blocks[1].terminator.onTrue = SsaBranchTarget{3, {litFront}};

    const SsaValueId negNz = emitInst(fn, 2, IrOpcode::NegF32, 0, {nz}, SsaType::F32);
    const SsaValueId litBack = emitInst(fn, 2, IrOpcode::Call, maxIdx, {negNz, zero}, SsaType::F32);
    fn.blocks[2].terminator.kind = SsaTerminatorKind::Br;
    fn.blocks[2].terminator.onTrue = SsaBranchTarget{3, {litBack}};

    const SsaValueId lit = fn.addValue(SsaType::F32, true, 3, 0);
    fn.blocks[3].params = {lit};
    const SsaValueId one =
        emitInst(fn, 3, IrOpcode::PushF32, std::bit_cast<uint32_t>(1.0f), {}, SsaType::F32);
    emitStoreF32(fn, 3, outPtr, 0, lit);
    emitStoreF32(fn, 3, outPtr, 4, lit);
    emitStoreF32(fn, 3, outPtr, 8, lit);
    emitStoreF32(fn, 3, outPtr, 12, one);
    fn.blocks[3].terminator.kind = SsaTerminatorKind::RetVoid;
    module.functions.push_back(std::move(fn));

    addDummyMain(module);

    std::string cppSource;
    std::string error;
    REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSsaSource(module, cppSource, error), error);

    const std::string msl = extractMslForFunction(cppSource, fragIdx);
    CHECK(msl.find("uchar bytes[") == std::string::npos);
    CHECK(msl.find("ulong mem[") == std::string::npos);
    CHECK(msl.find("switch (__bb)") != std::string::npos);
    CHECK(msl.find("constant uint *rawUniforms [[buffer(1)]]") != std::string::npos);
  }

  // Part 2: dynamic pointer offset falls back cleanly to arena emitter
  {
    SsaModule module;
    const size_t vertIdx = module.functions.size();
    SsaFunction fn;
    fn.name = "/dynamic_vert";
    fn.parameterTypes = {SsaType::Ptr, SsaType::Ptr, SsaType::Ptr};
    fn.returnType = SsaType::Void;
    fn.shaderInfo.stage = IrShaderStage::Vertex;
    fn.shaderInfo.vertexBytes = 16u;
    fn.shaderInfo.uniformBytes = 16u;
    fn.shaderInfo.varyingFloats = 4u;
    fn.blocks.emplace_back();
    const SsaValueId vertPtr = fn.addValue(SsaType::Ptr, true, 0, 0);
    const SsaValueId uniPtr = fn.addValue(SsaType::Ptr, true, 0, 1);
    const SsaValueId outPtr = fn.addValue(SsaType::Ptr, true, 0, 2);
    fn.blocks[0].params = {vertPtr, uniPtr, outPtr};

    const SsaValueId dynF = emitLoadF32(fn, 0, uniPtr, 0);
    const SsaValueId dynI = emitInst(fn, 0, IrOpcode::ConvertF32ToI64, 0, {dynF}, SsaType::I64);
    const SsaValueId dynPtr =
        emitInst(fn, 0, IrOpcode::AddI64, 0, {vertPtr, dynI}, SsaType::Ptr);
    const SsaValueId val = emitInst(
        fn, 0, IrOpcode::LoadWidth, static_cast<uint64_t>(IrForeignValueKind::F32), {dynPtr},
        SsaType::F32);
    emitStoreF32(fn, 0, outPtr, 0, val);
    fn.blocks[0].terminator.kind = SsaTerminatorKind::RetVoid;
    module.functions.push_back(std::move(fn));

    addDummyMain(module);

    std::string cppSource;
    std::string error;
    REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSsaSource(module, cppSource, error), error);

    const std::string msl = extractMslForFunction(cppSource, vertIdx);
    CHECK(msl.find("uchar bytes[") != std::string::npos);
  }
}

TEST_SUITE_END();
