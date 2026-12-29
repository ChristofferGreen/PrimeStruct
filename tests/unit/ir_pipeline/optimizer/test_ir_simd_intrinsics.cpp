#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/semantics/Semantics.h"
#include "primec/support/TextFilterPipeline.h"
#include "primec/hir/HirLowerer.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrLowerer.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "primec/runtime/Vm.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.simd_intrinsics");

namespace {

using primec::IrModule;
using primec::IrOpcode;
using primec::SsaBlock;
using primec::SsaFunction;
using primec::SsaInstruction;
using primec::SsaInstructionKind;
using primec::SsaModule;

struct CapturedOutput {
  std::string out;
  std::string err;
};

void collectOutput(int fd, std::string_view chunk, void *userData) {
  auto *captured = static_cast<CapturedOutput *>(userData);
  (fd == 2 ? captured->err : captured->out).append(chunk);
}

std::string readText(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("simd_intrinsics/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

bool validateSource(const std::string &source,
                    primec::Program &programOut,
                    primec::SemanticProgram &semanticOut,
                    std::string &errorOut) {
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions filterOptions;
  filterOptions.enabledFilters = {"collections", "operators", "implicit-utf8", "implicit-i32"};
  std::string filtered;
  if (!pipeline.apply(source, filtered, errorOut, filterOptions)) {
    return false;
  }
  primec::Lexer lexer(filtered);
  const auto tokens = lexer.tokenize();
  primec::Parser parser(tokens);
  if (!parser.parse(programOut, errorOut)) {
    return false;
  }
  primec::Semantics semantics;
  const std::vector<std::string> defaultEffects{"io_out"};
  return semantics.validate(programOut, "/main", errorOut, defaultEffects, defaultEffects,
                            /*semanticTransforms*/ {}, /*diagnosticInfo*/ nullptr,
                            /*collectDiagnostics*/ false, /*semanticProgramOut*/ &semanticOut);
}

bool compileToSsa(const std::string &source,
                  IrModule &psirOut,
                  SsaModule &ssaOut,
                  std::string &errorOut) {
  primec::Program program;
  primec::SemanticProgram semantic;
  if (!validateSource(source, program, semantic, errorOut)) {
    return false;
  }
  primec::HirModule hir;
  if (!primec::lowerAstToHir(program, semantic, hir, errorOut)) {
    return false;
  }
  primec::IrLowerer lowerer;
  const std::vector<std::string> defaultEffects{"io_out"};
  if (!lowerer.lower(hir, "/main", defaultEffects, defaultEffects, psirOut, errorOut, nullptr,
                     primec::IrValidationTarget::Vm)) {
    return false;
  }
  if (!primec::convertPsirToSsa(psirOut, ssaOut, errorOut)) {
    return false;
  }
  return primec::verifySsaModule(ssaOut, errorOut);
}

std::set<IrOpcode> collectSimdOpcodes(const SsaModule &ssa) {
  std::set<IrOpcode> found;
  for (const SsaFunction &fn : ssa.functions) {
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Op && primec::isSimdOpcode(inst.op)) {
          found.insert(inst.op);
        }
      }
    }
  }
  return found;
}

void checkVmAndOptCppParity(const std::string &name,
                            const IrModule &psir,
                            const SsaModule &ssa) {
  CapturedOutput vmCap;
  primec::Vm vm;
  vm.setOutputSink({&collectOutput, &vmCap});
  uint64_t vmResult = 0;
  std::string vmError;
  const bool vmOk = vm.executeSsa(ssa, psir, vmResult, vmError, {}, {});
  REQUIRE_MESSAGE(vmOk, "VM failed: " << vmError);

  std::string cppSource;
  std::string emitError;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSsaSource(ssa, cppSource, emitError), emitError);
  const std::filesystem::path cppPath = scratch(name + ".cpp");
  const std::filesystem::path binary = scratch(name + ".bin");
  std::ofstream(cppPath) << cppSource;
  REQUIRE_MESSAGE(
      primec::compileCppExecutableOptimized(primec::systemProcessRunner(), cppPath, binary, 1),
      "optcpp build failed for " << cppPath.string());

  const std::filesystem::path outPath = scratch(name + ".stdout");
  const std::filesystem::path errPath = scratch(name + ".stderr");
  const std::string cmd =
      "'" + binary.string() + "' >'" + outPath.string() + "' 2>'" + errPath.string() + "'";
  const int status = std::system(cmd.c_str());
#if defined(__unix__) || defined(__APPLE__)
  const int exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  const int exitCode = status;
#endif
  CHECK(exitCode == static_cast<int>(vmResult));
  CHECK(readText(outPath) == vmCap.out);
  CHECK(readText(errPath) == vmCap.err);
}

void expectSemaError(const std::string &source, const std::string &expectedSubstring) {
  primec::Program program;
  primec::SemanticProgram semantic;
  std::string error;
  const bool ok = validateSource(source, program, semantic, error);
  CHECK_FALSE(ok);
  CHECK_MESSAGE(error.find(expectedSubstring) != std::string::npos,
                "Expected substring '" << expectedSubstring << "' in error: " << error);
}

} // namespace

TEST_CASE("simd register f32x4 intrinsics lower verify and match vm and optcpp") {
  const std::string source = R"(
[return<f32> effects(none)]
dot_via_simd([f32] ax, [f32] ay, [f32] az, [f32] aw, [f32] bx, [f32] by, [f32] bz, [f32] bw) {
  return(/std/intrinsics/simd/simd_f32x4_dot(ax, ay, az, aw, bx, by, bz, bw))
}

[return<f32> effects(none)]
unary_via_simd([f32] x, [f32] y, [f32] z, [f32] w) {
  return(simd_f32x4_unary_lane("sqrt", x, y, z, w, 2))
}

[return<f32> effects(none)]
binary_via_simd([f32] ax, [f32] ay, [f32] az, [f32] aw, [f32] bx, [f32] by, [f32] bz, [f32] bw) {
  return(simd_f32x4_binary_lane("max", ax, ay, az, aw, bx, by, bz, bw, 1))
}

[return<f32> effects(none)]
ternary_via_simd([f32] ax, [f32] ay, [f32] az, [f32] aw, [f32] bx, [f32] by, [f32] bz, [f32] bw,
                 [f32] cx, [f32] cy, [f32] cz, [f32] cw) {
  return(simd_f32x4_ternary_lane("fma", ax, ay, az, aw, bx, by, bz, bw, cx, cy, cz, cw, 3))
}

[return<int>]
main() {
  [f32] d{dot_via_simd(1.0f32, 2.0f32, 3.0f32, 4.0f32, 5.0f32, 6.0f32, 7.0f32, 8.0f32)}
  [f32] u{unary_via_simd(1.0f32, 4.0f32, 9.0f32, 16.0f32)}
  [f32] b{binary_via_simd(1.0f32, 12.0f32, 3.0f32, 4.0f32, 9.0f32, 5.0f32, 8.0f32, 1.0f32)}
  [f32] t{ternary_via_simd(1.0f32, 2.0f32, 3.0f32, 4.0f32, 2.0f32, 2.0f32, 2.0f32, 5.0f32,
                           10.0f32, 10.0f32, 10.0f32, 7.0f32)}
  [f32] total{plus(plus(d, u), plus(b, t))}
  print_line(convert<i32>(total))
  return(convert<i32>(total))
}
)";
  IrModule psir;
  SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(compileToSsa(source, psir, ssa, error), error);

  const auto opcodes = collectSimdOpcodes(ssa);
  CHECK(opcodes.count(IrOpcode::SimdSplat) == 1);
  CHECK(opcodes.count(IrOpcode::SimdReplaceLane) == 1);
  CHECK(opcodes.count(IrOpcode::SimdUnary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdBinary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdTernary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdExtractLane) == 1);

  checkVmAndOptCppParity("reg_f32x4", psir, ssa);
}

TEST_CASE("simd register i32x4 intrinsics lower verify and match vm and optcpp") {
  const std::string source = R"(
[return<i32> effects(none)]
run_i32([i32] a, [i32] b, [i32] c, [i32] d) {
  [i32] u{simd_i32x4_unary_lane("abs", a, b, c, d, 0)}
  [i32] m{simd_i32x4_binary_lane("add", a, b, c, d, 10, 20, 30, 40, 2)}
  [i32] s{simd_i32x4_binary_lane("shr_u", 16, 32, 64, 128, 1, 2, 3, 4, 3)}
  return(plus(plus(u, m), s))
}

[return<int>]
main() {
  [i32] r{run_i32(-5, 2, 7, 9)}
  print_line(r)
  return(r)
}
)";
  IrModule psir;
  SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(compileToSsa(source, psir, ssa, error), error);

  const auto opcodes = collectSimdOpcodes(ssa);
  CHECK(opcodes.count(IrOpcode::SimdSplat) == 1);
  CHECK(opcodes.count(IrOpcode::SimdReplaceLane) == 1);
  CHECK(opcodes.count(IrOpcode::SimdUnary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdBinary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdExtractLane) == 1);

  checkVmAndOptCppParity("reg_i32x4", psir, ssa);
}

TEST_CASE("simd contiguous buffer intrinsics emit all 11 opcodes and match vm and optcpp") {
  const std::string source = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] a{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] c{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] dst{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] mask{/std/intrinsics/memory/alloc<u8>(16)}

  simd_buf_splat_store("f32x4", a, 2.0f32, 4)
  simd_buf_replace_lane("f32x4", a, a, 1, 5.0f32, 4)
  simd_buf_splat_store("f32x4", b, 3.0f32, 4)
  simd_buf_splat_store("f32x4", c, 1.0f32, 4)

  simd_buf_unary("f32x4", "neg", dst, a, 4)
  simd_buf_binary("f32x4", "add", dst, a, b, 4)
  simd_buf_ternary("f32x4", "fma", dst, a, b, c, 4)
  [f32] f1{simd_buf_extract_f32x4(dst, 1, 4)}

  simd_buf_cmp("f32x4", "gt", mask, a, b, 4)
  simd_buf_select("f32x4", dst, a, b, mask, 4)
  [f32] sel1{simd_buf_extract_f32x4(dst, 1, 4)}

  simd_buf_shuffle(dst, a, 0, 4)
  [f32] shuf0{simd_buf_extract_f32x4(dst, 0, 4)}

  simd_buf_splat_store("i32x4", a, 7, 4)
  [i32] iv{simd_buf_extract_i32x4(a, 2, 4)}

  simd_buf_splat_store("i16x8", a, 9, 4)
  [i32] i16v{simd_buf_extract_i16x8(a, 7, 4)}

  simd_buf_splat_store("u8x16", a, 11u8, 4)
  [u8] u8v{simd_buf_extract_u8x16(a, 15, 4)}

  [i32] total{plus(plus(convert<i32>(f1), convert<i32>(sel1)),
                   plus(plus(convert<i32>(shuf0), iv), plus(i16v, convert<i32>(u8v))))}
  print_line(total)
  /std/intrinsics/memory/free(a)
  /std/intrinsics/memory/free(b)
  /std/intrinsics/memory/free(c)
  /std/intrinsics/memory/free(dst)
  /std/intrinsics/memory/free(mask)
  return(total)
}
)";
  IrModule psir;
  SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(compileToSsa(source, psir, ssa, error), error);

  const auto opcodes = collectSimdOpcodes(ssa);
  CHECK(opcodes.size() == 11);
  CHECK(opcodes.count(IrOpcode::SimdSplat) == 1);
  CHECK(opcodes.count(IrOpcode::SimdExtractLane) == 1);
  CHECK(opcodes.count(IrOpcode::SimdReplaceLane) == 1);
  CHECK(opcodes.count(IrOpcode::SimdLoad) == 1);
  CHECK(opcodes.count(IrOpcode::SimdStore) == 1);
  CHECK(opcodes.count(IrOpcode::SimdUnary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdBinary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdTernary) == 1);
  CHECK(opcodes.count(IrOpcode::SimdCmp) == 1);
  CHECK(opcodes.count(IrOpcode::SimdShuffle) == 1);
  CHECK(opcodes.count(IrOpcode::SimdSelect) == 1);

  checkVmAndOptCppParity("buf_all_ops", psir, ssa);
}

TEST_CASE("simd intrinsics reject invalid immediates ops types and safe buffer access") {
  expectSemaError(R"(
[return<f32> effects(none)]
main() {
  return(simd_f32x4_unary_lane("neg", 1.0f32, 2.0f32, 3.0f32, 4.0f32, 4))
}
)",
                  "lane index out of range");

  expectSemaError(R"(
[return<i32> effects(none)]
main() {
  return(simd_i32x4_binary_lane("div", 1, 2, 3, 4, 1, 2, 3, 4, 0))
}
)",
                  "invalid SIMD binary op");

  expectSemaError(R"(
[return<f32> effects(none)]
main([i32] lane) {
  return(simd_f32x4_unary_lane("neg", 1.0f32, 2.0f32, 3.0f32, 4.0f32, lane))
}
)",
                  "constant integer lane index");

  expectSemaError(R"(
[return<f32> effects(none)]
main() {
  return(simd_f32x4_dot(1, 2.0f32, 3.0f32, 4.0f32, 1.0f32, 2.0f32, 3.0f32, 4.0f32))
}
)",
                  "requires f32 argument");

  expectSemaError(R"(
[return<int> effects(heap_alloc)]
main() {
  [Pointer<u8>] a{/std/intrinsics/memory/alloc<u8>(16)}
  simd_buf_splat_store("f32x4", a, 1.0f32, 4)
  /std/intrinsics/memory/free(a)
  return(0)
}
)",
                  "requires an unsafe definition");

  expectSemaError(R"(
[return<int> unsafe effects(heap_alloc)]
main() {
  [Pointer<u8>] a{/std/intrinsics/memory/alloc<u8>(16)}
  simd_buf_splat_store("f32x4", a, 1.0f32, 5)
  /std/intrinsics/memory/free(a)
  return(0)
}
)",
                  "alignment exponent must be in 0..4");

  expectSemaError(R"(
[return<int> unsafe effects(heap_alloc)]
main() {
  [Pointer<f32>] a{/std/intrinsics/memory/alloc<f32>(4)}
  simd_buf_splat_store("f32x4", a, 1.0f32, 4)
  /std/intrinsics/memory/free(a)
  return(0)
}
)",
                  "requires Pointer<u8>");

  expectSemaError(R"(
[return<int> unsafe effects(heap_alloc)]
main() {
  [Pointer<u8>] a{/std/intrinsics/memory/alloc<u8>(16)}
  simd_buf_unary("i32x4", "sqrt", a, a, 4)
  /std/intrinsics/memory/free(a)
  return(0)
}
)",
                  "invalid SIMD unary op");

  expectSemaError(R"(
[return<f32> effects(none)]
main() {
  return(simd_f32x4_dot(1.0f32, 2.0f32))
}
)",
                  "argument count mismatch");
}
