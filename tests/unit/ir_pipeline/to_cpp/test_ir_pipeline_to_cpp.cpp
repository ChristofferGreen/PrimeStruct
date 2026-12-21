#include <cstdint>
#include <limits>
#include <string>

#include "third_party/doctest.h"

#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/ir/Ir.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.to_cpp");

namespace {

primec::IrModule makeSimpleI32AddModuleForCpp() {
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 2});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 3});
  fn.instructions.push_back({primec::IrOpcode::AddI32, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);
  return module;
}

} // namespace

TEST_CASE("ir to cpp emitter writes numeric stack program") {
  primec::IrToOptCppEmitter emitter;
  const primec::IrModule module = makeSimpleI32AddModuleForCpp();
  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("uint64_t ps_f0(Rt &rt) {") != std::string::npos);
  // The emitter evaluates an integer operation of two constants itself: the return reads the constant 5.
  CHECK(cpp.find("return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(5u)));") !=
        std::string::npos);
  CHECK(cpp.find("int main(int argc, char **argv)") != std::string::npos);
  CHECK(cpp.find("return static_cast<int>(static_cast<int32_t>(ps_f0(rt)));") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes i64 arithmetic and comparisons") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(11)});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(5)});
  fn.instructions.push_back({primec::IrOpcode::SubI64, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(6)});
  fn.instructions.push_back({primec::IrOpcode::CmpEqI64, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  // The operations of a straight-line run are one expression.
  CHECK(cpp.find("const uint64_t psResult = static_cast<uint64_t>((l0 - 5u) == 6u);") !=
        std::string::npos);
}

TEST_CASE("ir to cpp emitter writes u64 comparisons with canonical bool literals") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  // The operands come from locals: the emitter would evaluate a comparison of constants itself.
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(5)});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(7)});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(9)});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 3});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::CmpLtU64, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 2});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::CmpLeU64, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 2});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 3});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::CmpGtU64, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 2});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 3});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::CmpGeU64, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("l2 = static_cast<uint64_t>(l0 < l1);") != std::string::npos);
  CHECK(cpp.find("l2 = static_cast<uint64_t>(l0 <= l1);") != std::string::npos);
  CHECK(cpp.find("l2 = static_cast<uint64_t>(l3 > l1);") != std::string::npos);
  CHECK(cpp.find("static_cast<int32_t>(static_cast<uint64_t>(l3 >= l1))") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes f64 to i32 conversion") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushF64, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertF64ToI32, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("#include <cmath>") != std::string::npos);
  CHECK(cpp.find("#include <limits>") != std::string::npos);
  CHECK(cpp.find(
            "template <typename Int, typename Float>\ninline Int ps_float_to_int(Float value)") !=
        std::string::npos);
  CHECK(cpp.find("static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>("
                 "ps_float_to_int<int32_t>(ps_f64(0u)))))") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes f32 to i32 conversion clamp helper") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushF32, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertF32ToI32, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_float_to_int<int32_t>(ps_f32(0u))") != std::string::npos);
}

TEST_CASE("ir to cpp emitter omits i32 float conversion clamp helpers when unused") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 7});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  const size_t bodyPos = cpp.find("uint64_t ps_f0(Rt &rt)");
  REQUIRE(bodyPos != std::string::npos);
  CHECK(cpp.find("ps_float_to_int<int32_t>", bodyPos) == std::string::npos);
}

TEST_CASE("ir to cpp emitter writes i64 float conversion clamp helpers") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushF32, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertF32ToI64, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::PushF64, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertF64ToI64, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("l0 = static_cast<uint64_t>(ps_float_to_int<int64_t>(ps_f32(0u)));") !=
        std::string::npos);
  CHECK(cpp.find("const uint64_t psResult = "
                 "static_cast<uint64_t>(ps_float_to_int<int64_t>(ps_f64(0u)));") !=
        std::string::npos);
}

TEST_CASE("ir to cpp emitter omits i64 float conversion clamp helpers when unused") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 7});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  const size_t bodyPos = cpp.find("uint64_t ps_f0(Rt &rt)");
  REQUIRE(bodyPos != std::string::npos);
  CHECK(cpp.find("ps_float_to_int<int64_t>", bodyPos) == std::string::npos);
}

TEST_CASE("ir to cpp emitter writes u64 float conversion clamp helpers") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushF32, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertF32ToU64, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::PushF64, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertF64ToU64, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("l0 = ps_float_to_int<uint64_t>(ps_f32(0u));") != std::string::npos);
  CHECK(cpp.find("const uint64_t psResult = ps_float_to_int<uint64_t>(ps_f64(0u));") !=
        std::string::npos);
}

#include "test_ir_pipeline_to_cpp_file_io.h"

TEST_CASE("ir to cpp emitter writes jump and conditional jump control flow") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 0});
  fn.instructions.push_back({primec::IrOpcode::JumpIfZero, 4});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 99});
  fn.instructions.push_back({primec::IrOpcode::Jump, 5});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 7});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  // The condition is the constant 0, so the program takes the jump without testing anything: the block of the
  // constant 7 is entered by a goto and hands 7 to the join block, and no `if` tests the constant.
  CHECK(cpp.find("if (0u") == std::string::npos);
  CHECK(cpp.find("goto L") != std::string::npos);
  CHECK(cpp.find(" = 7u;") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes call and callvoid dispatch") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions.push_back({primec::IrOpcode::CallVoid, 1});
  mainFn.instructions.push_back({primec::IrOpcode::Call, 2});
  mainFn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(mainFn);

  primec::IrFunction voidFn;
  voidFn.name = "/log";
  voidFn.instructions.push_back({primec::IrOpcode::PushI32, 7});
  voidFn.instructions.push_back({primec::IrOpcode::PrintI32, primec::PrintFlagNewline});
  voidFn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(voidFn);

  primec::IrFunction valueFn;
  valueFn.name = "/value";
  valueFn.instructions.push_back({primec::IrOpcode::PushI32, 42});
  valueFn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(valueFn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("uint64_t ps_f0(Rt &rt);") != std::string::npos);
  CHECK(cpp.find("ps_f1(rt);") != std::string::npos);
  CHECK(cpp.find(" = ps_f2(rt);") != std::string::npos);
  CHECK(cpp.find("return static_cast<int>(static_cast<int32_t>(ps_f0(rt)));") != std::string::npos);
}

TEST_CASE("ir to cpp emitter rejects unsupported opcodes") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({static_cast<primec::IrOpcode>(0), 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  CHECK_FALSE(emitter.emitSource(module, cpp, error));
  CHECK(error.find("unsupported opcode") != std::string::npos);
}

TEST_CASE("ir to cpp emitter rejects invalid entry index") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 1;
  module.functions.push_back({});

  std::string cpp;
  std::string error;
  CHECK_FALSE(emitter.emitSource(module, cpp, error));
  CHECK(error == "invalid IR entry index");
}

TEST_CASE("ir to cpp emitter traps on empty non-entry function bodies") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;

  primec::IrFunction entry;
  entry.name = "/main";
  entry.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(entry);

  primec::IrFunction helper;
  helper.name = "/helper";
  module.functions.push_back(helper);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_fault(\"missing return in IR function /helper\")") != std::string::npos);
}

TEST_CASE("ir to cpp emitter supports large local indices") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 1});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 2048});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 2048});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  CHECK(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("l2048 = 0") != std::string::npos);
  CHECK(cpp.find("l2048 = 1u;") != std::string::npos);
  CHECK(cpp.find("static_cast<int32_t>(l2048)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter supports large address-of-local index") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::AddressOfLocal, 4096});
  fn.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  CHECK(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("uint64_t frame[4097] = {};") != std::string::npos);
  CHECK(cpp.find("const uint64_t psResult = PS_L(4097);") != std::string::npos);
}

TEST_CASE("ir to cpp emitter supports large file-read local index") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 2048});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 0});
  fn.instructions.push_back({primec::IrOpcode::FileReadByte, 2048});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  CHECK(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("l2048 = 0") != std::string::npos);
  CHECK(cpp.find(" = ps_file_read_byte(0u, l2048);") != std::string::npos);
}

TEST_CASE("ir to cpp emitter rejects out-of-range call targets") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::Call, 2});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  CHECK_FALSE(emitter.emitSource(module, cpp, error));
  CHECK(error.find("call target") != std::string::npos);
}

TEST_CASE("ir to cpp emitter rejects out-of-range jump targets") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::Jump, 99});
  fn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  CHECK_FALSE(emitter.emitSource(module, cpp, error));
  CHECK(error.find("jump target out of range") != std::string::npos);
}

TEST_CASE("ir to cpp emitter guards out-of-range print string indices at runtime") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PrintString, primec::encodePrintStringImm(3, 0)});
  fn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_fault(\"invalid string index in IR\")") != std::string::npos);
}

TEST_CASE("ir to cpp emitter guards out-of-range string byte load indices at runtime") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 0});
  fn.instructions.push_back({primec::IrOpcode::LoadStringByte, 2});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_string(ps_strings, PsStringCount, 2)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter guards out-of-range file write string indices at runtime") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::FileWriteString, 5});
  fn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_string(ps_strings, PsStringCount, 5)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter guards out-of-range file open string indices at runtime") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 5});
  fn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_string(ps_strings, PsStringCount, 5)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter uses safe INT_MIN negation and wrapping ops") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  // The operands come from locals: the emitter would evaluate an operation of constants itself.
  fn.instructions.push_back(
      {primec::IrOpcode::PushI32, static_cast<uint64_t>(std::numeric_limits<int32_t>::min())});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::NegI32, 0});
  fn.instructions.push_back({primec::IrOpcode::ConvertI64ToI32, 0});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 2});
  fn.instructions.push_back(
      {primec::IrOpcode::PushI64, static_cast<uint64_t>(std::numeric_limits<int64_t>::min())});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::LoadLocal, 1});
  fn.instructions.push_back({primec::IrOpcode::NegI64, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 1});
  fn.instructions.push_back({primec::IrOpcode::AddI32, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  const size_t bodyPos = cpp.find("uint64_t ps_f0(Rt &rt)");
  REQUIRE(bodyPos != std::string::npos);
  CHECK(cpp.find(
            "l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((uint64_t{0} - "
            "l0))));",
            bodyPos) != std::string::npos);
  CHECK(cpp.find("const uint64_t psResult = ((uint64_t{0} - l1) + 1u);", bodyPos) !=
        std::string::npos);
  CHECK(cpp.find("-static_cast<int32_t>", bodyPos) == std::string::npos);
  CHECK(cpp.find("-static_cast<int64_t>", bodyPos) == std::string::npos);
}

TEST_CASE("ir to cpp emitter rejects host C++ keyword and libc collisions") {
  primec::IrToOptCppEmitter emitter;
  for (const char *name : {"class",
                           "new",
                           "template",
                           "operator",
                           "open",
                           "read",
                           "write",
                           "close",
                           "exit",
                           "free",
                           "main",
                           "errno",
                           "stdout"}) {
    CAPTURE(name);
    primec::IrModule module;
    module.entryIndex = 0;
    module.hostImports.push_back({name, {}, primec::IrHostValueKind::I32});
    primec::IrFunction fn;
    fn.name = "/main";
    fn.instructions.push_back({primec::IrOpcode::CallHost, 0});
    fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
    module.functions.push_back(fn);

    std::string cpp;
    std::string error;
    CHECK_FALSE(emitter.emitSource(module, cpp, error));
    CHECK(error.find(name) != std::string::npos);
  }
}

TEST_SUITE_END();
