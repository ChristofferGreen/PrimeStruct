#include "ir_link_test_support.h"

#include "primec/ir/Ir.h"
#include "primec/ir/IrSerializer.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/wait.h>
#include <vector>

using namespace primec;
using namespace ir_link_test;

// `primevm <program> --link <module>` and the schema version 38 of the serialized IR (TODO-5922).
TEST_SUITE_BEGIN("primestruct.runtime.ir_link_cli");

namespace {

void setVersion(std::vector<uint8_t> &data, uint32_t version) {
  for (size_t i = 0; i < 4; ++i) {
    data[4 + i] = static_cast<uint8_t>((version >> (8 * i)) & 0xFF);
  }
}

std::vector<uint8_t> bytesOf(const IrModule &module) {
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(serializeIr(module, bytes, error), error);
  return bytes;
}

std::filesystem::path writeModule(const std::filesystem::path &path, const IrModule &module) {
  const std::vector<uint8_t> bytes = bytesOf(module);
  std::filesystem::create_directories(path.parent_path());
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char *>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  return path;
}

struct CliRun {
  int exitCode = -1;
  std::string output;
};

CliRun runPrimevm(const std::filesystem::path &dir, const std::string &arguments) {
  const std::filesystem::path out = dir / "out.txt";
  const std::string command =
      "\"" PRIMESTRUCT_TEST_PRIMEVM_PATH "\" " + arguments + " > \"" + out.string() + "\" 2>&1";
  const int status = std::system(command.c_str());
  CliRun result;
  result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  std::ifstream in(out);
  result.output.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return result;
}

std::string quoted(const std::filesystem::path &path) {
  return "\"" + path.string() + "\"";
}

} // namespace

TEST_CASE("primevm --link runs a serialized program with a serialized library") {
  const auto dir = primec::testing::testScratchDir("ir_link_cli_run");
  const auto program = writeModule(dir / "program.psir", consumerModule());
  const auto library = writeModule(dir / "library.psir", libraryModule());
  const CliRun linked = runPrimevm(dir, quoted(program) + " --link " + quoted(library));
  CHECK(linked.exitCode == 21);
  CHECK(linked.output.empty());
  // `--link=<path>` is the same flag.
  CHECK(runPrimevm(dir, quoted(program) + " --link=" + quoted(library)).exitCode == 21);
}

TEST_CASE("primevm --link reports an import no module defines") {
  const auto dir = primec::testing::testScratchDir("ir_link_cli_undefined");
  const auto program = writeModule(dir / "program.psir", consumerModule());
  const auto other = writeModule(
      dir / "other.psir", moduleOf({functionOf("/lib/other", 0, {{IrOpcode::ReturnVoid, 0}})}, -1));
  const CliRun linked = runPrimevm(dir, quoted(program) + " --link " + quoted(other));
  CHECK(linked.exitCode == 3);
  CHECK(linked.output.find("undefined symbol /lib/add_one (library lib)") != std::string::npos);
  // The program alone is not runnable either.
  const CliRun alone = runPrimevm(dir, quoted(program));
  CHECK(alone.exitCode == 3);
  CHECK(alone.output.find("/lib/add_one") != std::string::npos);
}

TEST_CASE("primevm --link reports a duplicate definition and a missing file") {
  const auto dir = primec::testing::testScratchDir("ir_link_cli_errors");
  const auto program = writeModule(dir / "program.psir", libraryModule());
  // libraryModule has no entry; give the program one that defines /lib/twice as well.
  IrModule twice =
      moduleOf({functionOf("/main", 0, {{IrOpcode::PushI32, 3}, {IrOpcode::ReturnI32, 0}}),
                functionOf("/lib/twice", 1, {{IrOpcode::ReturnI32, 0}})});
  const auto both = writeModule(dir / "both.psir", twice);
  const CliRun duplicate = runPrimevm(dir, quoted(both) + " --link " + quoted(program));
  CHECK(duplicate.exitCode == 3);
  CHECK(duplicate.output.find("duplicate definition of /lib/twice") != std::string::npos);
  const CliRun missing = runPrimevm(dir, quoted(both) + " --link " + quoted(dir / "absent.psir"));
  CHECK(missing.exitCode == 3);
  CHECK(missing.output.find("failed to read IR module") != std::string::npos);
}

TEST_CASE("primevm --link prints strings of both modules") {
  const auto dir = primec::testing::testScratchDir("ir_link_cli_strings");
  IrModule program =
      moduleOf({functionOf("/main",
                           0,
                           {{IrOpcode::PrintString, encodePrintStringImm(1, PrintFlagNewline)},
                            {IrOpcode::CallVoid, 1},
                            {IrOpcode::PushI32, 0},
                            {IrOpcode::ReturnI32, 0}}),
                importOf("/lib/greet", 0, "lib")});
  program.stringTable = {"unused", "from the program"};
  IrModule library =
      moduleOf({functionOf("/lib/greet",
                           0,
                           {{IrOpcode::PrintString, encodePrintStringImm(1, PrintFlagNewline)},
                            {IrOpcode::ReturnVoid, 0}})},
               -1);
  library.stringTable = {"unused too", "from the library"};
  const CliRun linked = runPrimevm(dir,
                                   quoted(writeModule(dir / "program.psir", program)) + " --link " +
                                       quoted(writeModule(dir / "library.psir", library)));
  CHECK(linked.exitCode == 0);
  CHECK(linked.output == "from the program\nfrom the library\n");
}

TEST_CASE("schema 38: a module with imports and no entry round trips") {
  const IrModule library = libraryModule();
  IrModule withImport = consumerModule();
  withImport.entryIndex = -1;
  std::string error;
  IrModule back;
  REQUIRE_MESSAGE(deserializeIr(bytesOf(withImport), back, error), error);
  CHECK(back.schemaVersion == IrSchemaVersion);
  CHECK(IrSchemaVersion >= 38u);
  CHECK(back.entryIndex == -1);
  REQUIRE(back.functions.size() == 2);
  CHECK_FALSE(back.functions[0].isImport);
  CHECK(back.functions[1].isImport);
  CHECK(back.functions[1].importLibrary == "lib");
  CHECK(back.functions[1].parameterCount == 1);
  CHECK(back.functions[1].instructions.empty());
  REQUIRE_MESSAGE(deserializeIr(bytesOf(library), back, error), error);
  CHECK(back.entryIndex == -1);
}

TEST_CASE(
    "schema 38: the writer rejects an import with a body and the loader a bad import record") {
  IrModule broken = consumerModule();
  broken.functions[1].instructions.push_back({IrOpcode::ReturnVoid, 0});
  std::vector<uint8_t> bytes;
  std::string error;
  CHECK_FALSE(serializeIr(broken, bytes, error));
  CHECK(error == "IR import /lib/add_one has instructions");
  IrModule outOfRange = consumerModule();
  outOfRange.entryIndex = 5;
  CHECK_FALSE(serializeIr(outOfRange, bytes, error));
  CHECK(error == "invalid IR entry index");

  // The import record names function 1; pointing it at function 7 is refused.
  std::vector<uint8_t> good = bytesOf(consumerModule());
  const std::string library = "lib";
  // A version 44 module ends with the string mark byte and the foreign import count after the import records.
  const size_t recordOffset = good.size() - (4 + 1 + 4 + 4 + library.size());
  good[recordOffset] = 7;
  IrModule loaded;
  CHECK_FALSE(deserializeIr(good, loaded, error));
  CHECK(error == "invalid IR import function index");
  good.resize(good.size() - 2);
  CHECK_FALSE(deserializeIr(good, loaded, error));
}

TEST_CASE(
    "schema 38: a version 37 module loads, has no imports and is written back as version 38") {
  const IrModule plain =
      moduleOf({functionOf("/main", 0, {{IrOpcode::PushI32, 12}, {IrOpcode::ReturnI32, 0}})});
  std::vector<uint8_t> old = bytesOf(plain);
  // A version 37 file ends after the host imports, where version 38 adds the import count (zero here), version 39
  // the string mark byte (one: the module has no strings) and version 44 the foreign import count (zero).
  REQUIRE(old.size() > 9);
  for (size_t i = old.size() - 9; i < old.size() - 5; ++i) {
    CHECK(old[i] == 0);
  }
  CHECK(old[old.size() - 5] == 1);
  for (size_t i = old.size() - 4; i < old.size(); ++i) {
    CHECK(old[i] == 0);
  }
  old.resize(old.size() - 9);
  setVersion(old, 37u);
  IrModule loaded;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(old, loaded, error), error);
  CHECK(loaded.schemaVersion == 37u);
  CHECK_FALSE(loaded.functions[0].isImport);
  CHECK(loaded.entryIndex == 0);
  CHECK(run(loaded).value == 12);
  std::vector<uint8_t> rewritten;
  REQUIRE_MESSAGE(serializeIr(loaded, rewritten, error), error);
  CHECK(rewritten[4] == static_cast<uint8_t>(IrSchemaVersion));
  CHECK(rewritten == bytesOf(plain));
  // A version 37 module has no way to say "no entry": the same bytes as an entry index of -1 are out of range.
  std::vector<uint8_t> noEntry = old;
  for (size_t i = 0; i < 4; ++i) {
    noEntry[12 + i] = 0xFF;
  }
  CHECK_FALSE(deserializeIr(noEntry, loaded, error));
  CHECK(error == "invalid IR entry index");
}

namespace {

// The bytes of `module` as a version 38 file: no mark byte and no foreign import count at the end, and the module must have no marked pushes
// (a version 38 loader would not know the opcode bit).
std::vector<uint8_t> version38Bytes(const IrModule &module) {
  std::vector<uint8_t> bytes = bytesOf(module);
  bytes.resize(bytes.size() - 4);
  REQUIRE(bytes.back() == 1);
  bytes.pop_back();
  setVersion(bytes, 38u);
  return bytes;
}

IrModule moduleWithMarkedString() {
  IrModule module = moduleOf({functionOf("/main",
                                         0,
                                         {stringPush(IrOpcode::PushI64, 0),
                                          {IrOpcode::PrintStringDynamic, Newline},
                                          {IrOpcode::PushI32, 0},
                                          {IrOpcode::ReturnI32, 0}})});
  module.stringTable = {"marked"};
  return module;
}

} // namespace

TEST_CASE("schema 39: a string literal mark and the module flag round trip") {
  const IrModule module = moduleWithMarkedString();
  const std::vector<uint8_t> bytes = bytesOf(module);
  CHECK(bytes[bytes.size() - 5] == 1);
  IrModule back;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == IrSchemaVersion);
  CHECK(back.stringPushesMarked);
  CHECK(back.functions[0].instructions[0].isStringLiteral);
  CHECK(back.functions[0].instructions[0].op == IrOpcode::PushI64);
  CHECK_FALSE(back.functions[0].instructions[2].isStringLiteral);
  CHECK(bytesOf(back) == bytes);
  const Run result = run(back);
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.out == "marked\n");
}

TEST_CASE("schema 39: a mark on an instruction that is not a push is rejected") {
  IrModule module = moduleWithMarkedString();
  module.functions[0].instructions[1].isStringLiteral = true;
  std::vector<uint8_t> bytes;
  std::string error;
  CHECK_FALSE(serializeIr(module, bytes, error));
  CHECK(error == "IR string literal mark on an instruction that is not a push in /main");

  // The same through the loader: the high bit on a PrintStringDynamic is not an opcode.
  std::vector<uint8_t> good = bytesOf(moduleWithMarkedString());
  const uint8_t printDynamic = static_cast<uint8_t>(IrOpcode::PrintStringDynamic);
  bool patched = false;
  for (size_t i = 0; i < good.size() && !patched; ++i) {
    // The instruction record is the opcode byte, the 8-byte immediate and the 4-byte debug id; the print's
    // immediate is the newline flag.
    if (good[i] == printDynamic && i + 13 < good.size() && good[i + 1] == Newline) {
      good[i] = static_cast<uint8_t>(printDynamic | 0x80u);
      patched = true;
    }
  }
  REQUIRE(patched);
  IrModule loaded;
  CHECK_FALSE(deserializeIr(good, loaded, error));
  CHECK(error == "unsupported IR opcode");
}

TEST_CASE("schema 39: a version 38 module with strings loads unmarked and runs") {
  IrModule plain = moduleWithMarkedString();
  plain.functions[0].instructions[0].isStringLiteral = false;
  const std::vector<uint8_t> old = version38Bytes(plain);
  IrModule loaded;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(old, loaded, error), error);
  CHECK(loaded.schemaVersion == 38u);
  CHECK_FALSE(loaded.stringPushesMarked);
  CHECK_FALSE(loaded.functions[0].instructions[0].isStringLiteral);
  const Run result = run(loaded);
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.out == "marked\n");
  // Written back it is a version 39 file that still says the module is unmarked.
  const std::vector<uint8_t> rewritten = bytesOf(loaded);
  CHECK(rewritten[4] == static_cast<uint8_t>(IrSchemaVersion));
  CHECK(rewritten[rewritten.size() - 5] == 0);
  IrModule again;
  REQUIRE_MESSAGE(deserializeIr(rewritten, again, error), error);
  CHECK_FALSE(again.stringPushesMarked);
}

TEST_CASE("schema 39: a version 38 module without strings loads marked") {
  const IrModule plain =
      moduleOf({functionOf("/main", 0, {{IrOpcode::PushI32, 5}, {IrOpcode::ReturnI32, 0}})});
  IrModule loaded;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(version38Bytes(plain), loaded, error), error);
  CHECK(loaded.schemaVersion == 38u);
  CHECK(loaded.stringPushesMarked);
  CHECK(run(loaded).value == 5);
}

TEST_CASE("primevm --link refuses a version 38 library with strings and links one without") {
  const auto dir = primec::testing::testScratchDir("ir_link_cli_v38_library");
  IrModule program = moduleOf(
      {functionOf(
           "/main", 0, {{IrOpcode::CallVoid, 1}, {IrOpcode::PushI32, 0}, {IrOpcode::ReturnI32, 0}}),
       importOf("/lib/greet", 0, "lib")});
  IrModule library =
      moduleOf({functionOf("/lib/greet",
                           0,
                           {{IrOpcode::PrintString, encodePrintStringImm(0, PrintFlagNewline)},
                            {IrOpcode::ReturnVoid, 0}})},
               -1);
  library.stringTable = {"from the library"};
  const auto oldLibrary = dir / "old_library.psir";
  {
    const std::vector<uint8_t> bytes = version38Bytes(library);
    std::ofstream file(oldLibrary, std::ios::binary);
    file.write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  }
  const auto programPath = writeModule(dir / "program.psir", program);
  const CliRun refused = runPrimevm(dir, quoted(programPath) + " --link " + quoted(oldLibrary));
  CHECK(refused.exitCode == 3);
  CHECK(refused.output.find("old_library.psir: the library was written before IR schema v39 and "
                            "does not mark its string literals; rebuild it") != std::string::npos);

  // A library without strings has nothing to move and links.
  library.stringTable.clear();
  library.functions[0].instructions = {{IrOpcode::ReturnVoid, 0}};
  const CliRun quiet = runPrimevm(
      dir, quoted(programPath) + " --link " + quoted(writeModule(dir / "quiet.psir", library)));
  CHECK(quiet.exitCode == 0);
}

// 1.5 * 2.0 + 0.5 = 3.5, converted to the i32 3.
static IrModule fusedMultiplyAddModule() {
  return moduleOf({functionOf("/main",
                              0,
                              {{IrOpcode::PushF64, 0x3ff8000000000000ull},
                               {IrOpcode::PushF64, 0x4000000000000000ull},
                               {IrOpcode::PushF64, 0x3fe0000000000000ull},
                               {IrOpcode::FmaF64, 0},
                               {IrOpcode::ConvertF64ToI32, 0},
                               {IrOpcode::ReturnI32, 0}})});
}

TEST_CASE("schema 40: a module with a fused multiply-add round trips and runs") {
  const IrModule module = fusedMultiplyAddModule();
  std::string error;
  IrModule back;
  REQUIRE_MESSAGE(deserializeIr(bytesOf(module), back, error), error);
  CHECK(back.schemaVersion == IrSchemaVersion);
  CHECK(IrSchemaVersion >= 40u);
  REQUIRE(back.functions[0].instructions.size() == 6);
  CHECK(back.functions[0].instructions[3].op == IrOpcode::FmaF64);
  const Run result = run(back);
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.value == 3);
}

TEST_CASE("schema 40: a version 39 module loads unchanged and cannot hold a fused multiply-add") {
  const IrModule plain =
      moduleOf({functionOf("/main", 0, {{IrOpcode::PushI32, 9}, {IrOpcode::ReturnI32, 0}})});
  std::vector<uint8_t> old = bytesOf(plain);
  setVersion(old, 39u);
  IrModule loaded;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(old, loaded, error), error);
  CHECK(loaded.schemaVersion == 39u);
  CHECK(run(loaded).value == 9);
  std::vector<uint8_t> rewritten;
  REQUIRE_MESSAGE(serializeIr(loaded, rewritten, error), error);
  CHECK(rewritten == bytesOf(plain));

  // The opcode byte of a FmaF64 did not exist in version 39.
  std::vector<uint8_t> withFma = bytesOf(fusedMultiplyAddModule());
  setVersion(withFma, 39u);
  CHECK_FALSE(deserializeIr(withFma, loaded, error));
  CHECK(error == "unsupported IR opcode");
}

namespace {
IrInstructionSourceMapEntry mapEntry(uint32_t debugId,
                                     uint32_t line,
                                     uint32_t column,
                                     IrSourceMapProvenance provenance,
                                     const std::string &unit) {
  IrInstructionSourceMapEntry entry;
  entry.debugId = debugId;
  entry.line = line;
  entry.column = column;
  entry.provenance = provenance;
  entry.sourceUnit = unit;
  return entry;
}

std::vector<uint8_t> readFixture(const std::string &name) {
  std::ifstream file(std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/ir/" + name,
                     std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>());
}
} // namespace

TEST_CASE("schema 41: the source map names each unit once and round trips") {
  IrModule module =
      moduleOf({functionOf("/main", 0, {{IrOpcode::PushI32, 9}, {IrOpcode::ReturnI32, 0}})});
  const std::string longUnit = "/" + std::string(70000, 'p') + "/long.prime";
  module.instructionSourceMap = {
      mapEntry(1, 3, 5, IrSourceMapProvenance::CanonicalAst, "/a/main.prime"),
      mapEntry(2, 4, 1, IrSourceMapProvenance::CanonicalAst, ""),
      mapEntry(7, 300000, 70000, IrSourceMapProvenance::SyntheticIr, longUnit),
      mapEntry(3, 0, 0, IrSourceMapProvenance::CanonicalAst, "/a/main.prime"),
      mapEntry(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, IrSourceMapProvenance::CanonicalAst, ""),
  };
  const std::vector<uint8_t> bytes = bytesOf(module);
  size_t occurrences = 0;
  for (size_t at = 0; at + 13 <= bytes.size(); ++at) {
    if (std::equal(bytes.begin() + static_cast<std::ptrdiff_t>(at),
                   bytes.begin() + static_cast<std::ptrdiff_t>(at) + 13,
                   "/a/main.prime")) {
      ++occurrences;
    }
  }
  CHECK(occurrences == 1);
  IrModule back;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == IrSchemaVersion);
  REQUIRE(back.instructionSourceMap.size() == module.instructionSourceMap.size());
  for (size_t index = 0; index < module.instructionSourceMap.size(); ++index) {
    const IrInstructionSourceMapEntry &want = module.instructionSourceMap[index];
    const IrInstructionSourceMapEntry &got = back.instructionSourceMap[index];
    CHECK(got.debugId == want.debugId);
    CHECK(got.line == want.line);
    CHECK(got.column == want.column);
    CHECK(got.provenance == want.provenance);
    CHECK(got.sourceUnit == want.sourceUnit);
  }
  CHECK(bytesOf(back) == bytes);
}

TEST_CASE("schema 41: a unit index outside the table is refused") {
  IrModule module =
      moduleOf({functionOf("/main", 0, {{IrOpcode::PushI32, 9}, {IrOpcode::ReturnI32, 0}})});
  module.instructionSourceMap = {
      mapEntry(1, 1, 1, IrSourceMapProvenance::CanonicalAst, "/a.prime")};
  std::vector<uint8_t> bytes = bytesOf(module);
  // The entry ends with its unit index, a single byte 0 here, followed by the host import count (4 bytes), the
  // section of the imported functions and the entry fields.
  size_t at = 0;
  for (; at + 8 < bytes.size(); ++at) {
    if (bytes[at] == '/' && bytes[at + 1] == 'a' && bytes[at + 2] == '.') {
      break;
    }
  }
  REQUIRE(at + 8 < bytes.size());
  // after "/a.prime" (8 bytes): delta, line, column, provenance, unit index
  const size_t unitIndexAt = at + 8 + 4;
  REQUIRE(bytes[unitIndexAt] == 0);
  bytes[unitIndexAt] = 5;
  IrModule back;
  std::string error;
  CHECK_FALSE(deserializeIr(bytes, back, error));
  CHECK(error == "invalid IR instruction source map source unit index");
}

TEST_CASE(
    "schema 41: a version 40 module with source units loads, runs and is rewritten as version 41") {
  const std::vector<uint8_t> old = readFixture("schema40_two_units.bytecode");
  REQUIRE(!old.empty());
  IrModule loaded;
  std::string error;
  REQUIRE_MESSAGE(deserializeIr(old, loaded, error), error);
  CHECK(loaded.schemaVersion == 40u);
  REQUIRE(!loaded.instructionSourceMap.empty());
  std::vector<std::string> units;
  for (const IrInstructionSourceMapEntry &entry : loaded.instructionSourceMap) {
    if (std::find(units.begin(), units.end(), entry.sourceUnit) == units.end()) {
      units.push_back(entry.sourceUnit);
    }
  }
  CHECK(units == std::vector<std::string>{"/fixture/main.prime", "/fixture/math.prime"});
  CHECK(run(loaded).value == 0);
  std::vector<uint8_t> rewritten;
  REQUIRE_MESSAGE(serializeIr(loaded, rewritten, error), error);
  CHECK(rewritten[4] == static_cast<uint8_t>(IrSchemaVersion));
  CHECK(rewritten.size() < old.size());
  IrModule again;
  REQUIRE_MESSAGE(deserializeIr(rewritten, again, error), error);
  REQUIRE(again.instructionSourceMap.size() == loaded.instructionSourceMap.size());
  for (size_t index = 0; index < again.instructionSourceMap.size(); ++index) {
    CHECK(again.instructionSourceMap[index].sourceUnit ==
          loaded.instructionSourceMap[index].sourceUnit);
    CHECK(again.instructionSourceMap[index].debugId == loaded.instructionSourceMap[index].debugId);
    CHECK(again.instructionSourceMap[index].line == loaded.instructionSourceMap[index].line);
  }
}

TEST_SUITE_END();
