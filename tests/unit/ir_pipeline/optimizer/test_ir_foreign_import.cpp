#include "primec/ir/IrCfg.h"
#include "primec/ir/IrModulePrinter.h"
#include "primec/ir/IrSerializer.h"
#include "primec/ir/IrValidation.h"

#include "test_ir_optimizer_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.foreign_import");

using optimizer_test::assemble;
using optimizer_test::moduleOf;

namespace {

primec::IrModule foreignCallModule() {
  primec::IrModule module =
      moduleOf(assemble({"PushI32 20", "PushI32 22", "CallForeign 0", "ReturnI32"}));
  primec::IrForeignImport import;
  import.abi = "c";
  import.symbol = "c_add";
  import.lib = "mathlib";
  import.header = "mathlib.h";
  import.parameters = {primec::IrForeignValueKind::I32, primec::IrForeignValueKind::I32};
  import.returnKind = primec::IrForeignValueKind::I32;
  module.foreignImports.push_back(import);
  return module;
}

} // namespace

TEST_CASE("foreign imports and calls round trip through the serializer at the current schema") {
  const primec::IrModule module = foreignCallModule();
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  primec::IrModule back;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == primec::IrSchemaVersion);
  CHECK(primec::IrSchemaVersion >= 44u);
  REQUIRE(back.foreignImports.size() == 1);
  const primec::IrForeignImport &import = back.foreignImports[0];
  CHECK(import.abi == "c");
  CHECK(import.symbol == "c_add");
  CHECK(import.lib == "mathlib");
  CHECK(import.header == "mathlib.h");
  CHECK(import.parameters == module.foreignImports[0].parameters);
  CHECK(import.returnKind == primec::IrForeignValueKind::I32);
  REQUIRE(back.functions[0].instructions.size() == 4);
  CHECK(back.functions[0].instructions[2].op == primec::IrOpcode::CallForeign);
}

TEST_CASE("an older module loads with no foreign imports and cannot hold CallForeign") {
  // A module without the opcode, written as v43 by hand: the v44 section is absent, so the bytes are the v44 bytes
  // without the trailing foreign import count, with the version field changed.
  primec::IrModule module = moduleOf(assemble({"PushI32 7", "ReturnI32"}));
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  REQUIRE(bytes.size() > 8);
  bytes.resize(bytes.size() - 4);
  bytes[4] = 43;
  primec::IrModule back;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == 43u);
  CHECK(back.foreignImports.empty());

  // The same bytes of a module that uses CallForeign are refused as v43: the opcode did not exist.
  primec::IrModule withCall = foreignCallModule();
  REQUIRE_MESSAGE(primec::serializeIr(withCall, bytes, error), error);
  bytes[4] = 43;
  CHECK_FALSE(primec::deserializeIr(bytes, back, error));
  CHECK(error.find("unsupported IR opcode") != std::string::npos);
}

TEST_CASE("the printer lists foreign imports and names the call") {
  const std::string text = primec::formatIrModule(foreignCallModule());
  CHECK(text.find(
            "foreign_imports: 1\n  0: c c_add(i32, i32) -> i32 lib=mathlib header=mathlib.h\n") !=
        std::string::npos);
  CHECK(text.find("CallForeign 0 c_add") != std::string::npos);
}

TEST_CASE("the stack effect of CallForeign follows the import signature") {
  const primec::IrModule module = foreignCallModule();
  primec::IrInstruction call;
  call.op = primec::IrOpcode::CallForeign;
  call.imm = 0;
  primec::IrStackEffect effect;
  REQUIRE(primec::computeIrStackEffect(call, module, effect));
  CHECK(effect.pops == 2);
  CHECK(effect.pushes == 1);
}

TEST_CASE("validation accepts a foreign call for any, serialized, optcpp and vm targets") {
  const primec::IrModule module = foreignCallModule();
  for (const primec::IrValidationTarget target : {primec::IrValidationTarget::Any,
                                                  primec::IrValidationTarget::Serialized,
                                                  primec::IrValidationTarget::OptCpp,
                                                  primec::IrValidationTarget::Vm}) {
    std::string error;
    CHECK_MESSAGE(primec::validateIrModule(module, target, error), error);
  }
}

TEST_CASE("validation names the backends that do not run CallForeign") {
  const primec::IrModule module = foreignCallModule();
  struct Case {
    primec::IrValidationTarget target;
    const char *message;
  };
  for (const Case &item :
       {Case{primec::IrValidationTarget::Cpp,
             "CallForeign is not supported on the simple C++ emitters yet"},
        Case{primec::IrValidationTarget::Wasm, "CallForeign"},
        Case{primec::IrValidationTarget::Glsl, "unsupported opcode for glsl target"}}) {
    std::string error;
    CHECK_FALSE(primec::validateIrModule(module, item.target, error));
    CHECK_MESSAGE(error.find(item.message) != std::string::npos, error);
  }
}

TEST_CASE("validation rejects a bad foreign index and a malformed import") {
  std::string error;
  primec::IrModule badIndex = foreignCallModule();
  badIndex.functions[0].instructions[2].imm = 3;
  CHECK_FALSE(primec::validateIrModule(badIndex, primec::IrValidationTarget::Any, error));
  CHECK(error.find("invalid foreign import index") != std::string::npos);

  primec::IrModule unknownAbi = foreignCallModule();
  unknownAbi.foreignImports[0].abi = "rust";
  CHECK_FALSE(primec::validateIrModule(unknownAbi, primec::IrValidationTarget::Any, error));
  CHECK(error.find("unknown abi") != std::string::npos);

  primec::IrModule voidParameter = foreignCallModule();
  voidParameter.foreignImports[0].parameters[0] = primec::IrForeignValueKind::Void;
  CHECK_FALSE(primec::validateIrModule(voidParameter, primec::IrValidationTarget::Any, error));
  CHECK(error.find("void parameter") != std::string::npos);

  // The stack must hold the parameters: one value is not enough for two.
  primec::IrModule underflow = moduleOf(assemble({"PushI32 20", "CallForeign 0", "ReturnI32"}));
  underflow.foreignImports = foreignCallModule().foreignImports;
  CHECK_FALSE(primec::validateIrModule(underflow, primec::IrValidationTarget::Any, error));
  CHECK(error.find("operand stack underflow") != std::string::npos);
}

TEST_CASE("the pointee of a pointer parameter survives serialization") {
  primec::IrModule module = foreignCallModule();
  module.foreignImports.front().parameters = {primec::IrForeignValueKind::Pointer,
                                              primec::IrForeignValueKind::I32};
  module.foreignImports.front().parameterPointees = {"/mylib/Point", ""};
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  primec::IrModule back;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  REQUIRE(back.foreignImports.size() == 1);
  CHECK(back.foreignImports.front().parameterPointees ==
        module.foreignImports.front().parameterPointees);
}

TEST_CASE("the threading of a foreign import survives serialization and older modules load as "
          "serialized") {
  for (const primec::IrForeignThreading threading : {primec::IrForeignThreading::Serialized,
                                                     primec::IrForeignThreading::ThreadSafe,
                                                     primec::IrForeignThreading::MainThreadOnly}) {
    primec::IrModule module = foreignCallModule();
    module.foreignImports.front().threading = threading;
    std::vector<uint8_t> bytes;
    std::string error;
    REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
    primec::IrModule back;
    REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
    REQUIRE(back.foreignImports.size() == 1);
    CHECK(back.foreignImports.front().threading == threading);
    // A v47 module has no threading byte after the result kind of an import: the same bytes without it load as the default.
    bytes.pop_back();
    bytes[4] = 47;
    primec::IrModule older;
    REQUIRE_MESSAGE(primec::deserializeIr(bytes, older, error), error);
    CHECK(older.foreignImports.front().threading == primec::IrForeignThreading::Serialized);
  }
}
