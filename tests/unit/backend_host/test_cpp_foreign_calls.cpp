#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.cpp_foreign_calls");

namespace {
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("cpp_foreign_calls");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string quoted(const std::string &text) {
  return "'" + text + "'";
}

// Runs a shell command; returns its exit status (or -1).
int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

struct CompileResult {
  int status = 0;
  std::string diagnostics;
};

CompileResult compile(const std::string &kind,
                      const std::string &source,
                      const std::string &output,
                      const std::string &extra = "") {
  const std::string log = output + ".log";
  CompileResult result;
  result.status = run(quoted(Primec) + " --emit=" + kind + " " + quoted(source) + " -o " +
                      quoted(output) + extra + " > " + quoted(log) + " 2>&1");
  result.diagnostics = readFile(log);
  return result;
}

std::string fixture(const std::string &name) {
  return SourceDir + "/tests/fixtures/foreign_calls/" + name;
}
} // namespace

TEST_CASE("optexe calls a linked C library with every scalar kind") {
  const std::string program = scratch("scalars_optexe");
  const CompileResult compiled = compile(
      "optexe", fixture("scalars.prime"), program, " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string output = program + ".out";
  // The program returns the number of the first wrong answer, and 0 when every call answered correctly.
  CHECK(run(quoted(program) + " > " + quoted(output)) == 0);
  CHECK(readFile(output) == "note 7\n");
}

TEST_CASE("optcpp declares the header and one C prototype per function and calls it directly") {
  const std::string source = scratch("scalars_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("scalars.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  const size_t include = text.find("#include \"mylib.h\"\n");
  const size_t prototype =
      text.find("extern \"C\" {\nvoid c_note(int32_t);\nint32_t c_add(int32_t, int32_t);\n");
  REQUIRE(include != std::string::npos);
  REQUIRE(prototype != std::string::npos);
  CHECK(include < prototype);
  CHECK(text.find("uint8_t c_low(uint32_t);\n") != std::string::npos);
  CHECK(text.find("bool c_not(bool);\n") != std::string::npos);
  CHECK(text.find("::c_add(static_cast<int32_t>(") != std::string::npos);
  CHECK(text.find("::c_neg8(static_cast<int8_t>(") != std::string::npos);
  CHECK(text.find("::c_widen(ps_s64(") != std::string::npos);
  CHECK(text.find("::c_not((") != std::string::npos);
}

TEST_CASE("optexe passes pointers to a C library: a filled struct, a handle, an out parameter and "
          "a counter") {
  const std::string program = scratch("pointers_optexe");
  const CompileResult compiled = compile(
      "optexe", fixture("pointers.prime"), program, " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  // The program returns the number of the first wrong answer, and 0 when every call answered correctly.
  CHECK(run(quoted(program)) == 0);
}

TEST_CASE("optexe passes a layout(c) struct to a C function by value and receives one back") {
  const std::string program = scratch("by_value_optexe");
  const CompileResult compiled = compile(
      "optexe", fixture("by_value.prime"), program, " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program)) == 0);
}

TEST_CASE("optexe passes a struct with nested layout(c) structs by value, by pointer and back") {
  const std::string program = scratch("nested_optexe");
  const CompileResult compiled = compile(
      "optexe", fixture("nested.prime"), program, " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program)) == 0);
}

TEST_CASE("a flat layout(c) struct gives the same answers on the VM and in C layout on optexe") {
  CHECK(run(quoted(Primec) + " --emit=vm " + quoted(fixture("c_layout_flat.prime"))) == 0);
  const std::string off = scratch("c_layout_flat_slots");
  const CompileResult slots = compile("optexe", fixture("c_layout_flat.prime"), off);
  REQUIRE_MESSAGE(slots.status == 0, slots.diagnostics);
  CHECK(run(quoted(off)) == 0);
  const std::string on = scratch("c_layout_flat_bytes");
  const CompileResult bytes =
      compile("optexe", fixture("c_layout_flat.prime"), on, " --c-layout-structs");
  REQUIRE_MESSAGE(bytes.status == 0, bytes.diagnostics);
  CHECK(run(quoted(on)) == 0);
}

TEST_CASE("a layout(c) struct in C layout is read and written by C through its address") {
  const std::string program = scratch("c_layout_foreign_optexe");
  const CompileResult compiled =
      compile("optexe",
              fixture("c_layout_foreign.prime"),
              program,
              " --c-layout-structs --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program)) == 0);
}

TEST_CASE("--c-layout-structs reads the fields through LoadWidth and StoreWidth in the C++") {
  const std::string source = scratch("c_layout_flat_optcpp.cpp");
  const CompileResult compiled =
      compile("optcpp", fixture("c_layout_flat.prime"), source, " --c-layout-structs");
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(readFile(source).find("reinterpret_cast<const void *>(static_cast<uintptr_t>(") !=
        std::string::npos);
  const std::string slots = scratch("c_layout_flat_slots.cpp");
  REQUIRE(compile("optcpp", fixture("c_layout_flat.prime"), slots).status == 0);
  CHECK(readFile(slots).find("reinterpret_cast<const void *>(static_cast<uintptr_t>(") ==
        std::string::npos);
}

TEST_CASE("--c-layout-structs names the targets that cannot run it and the uses not built yet") {
  const CompileResult vm =
      compile("vm", fixture("c_layout_flat.prime"), scratch("c_layout_vm"), " --c-layout-structs");
  CHECK(vm.status != 0);
  CHECK(vm.diagnostics.find("--c-layout-structs needs --emit=optcpp or --emit=optexe") !=
        std::string::npos);
  const std::string copyPath = scratch("c_layout_copy.prime");
  std::ofstream(copyPath) << "[struct layout(c)]\nSample {\n  [i32] x{0}\n}\n"
                             "[effects(none), return<int>]\nmain() {\n"
                             "  [Sample mut] a{Sample{[x] 1}}\n  [Sample] b{a}\n  return(b.x)\n}\n";
  const CompileResult copy =
      compile("optexe", copyPath, scratch("c_layout_copy"), " --c-layout-structs");
  CHECK(copy.status != 0);
  CHECK(copy.diagnostics.find("TODO-7912") != std::string::npos);
}

TEST_CASE("optcpp copies a by-value struct into C storage and assigns the struct result") {
  const std::string source = scratch("by_value_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("by_value.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  CHECK(text.find("::c_make_point(") != std::string::npos);
  CHECK(text.find("::c_point_total(pst0, ") != std::string::npos);
}

TEST_CASE("optcpp copies a pointee out of VM slots into C storage around the call") {
  const std::string source = scratch("pointers_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("pointers.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  CHECK(text.find("struct PsForeignPointer") != std::string::npos);
  CHECK(text.find("Point pst0{};") != std::string::npos);
  CHECK(text.find("::c_fill(PsForeignPointer{") != std::string::npos);
  // The header declares the pointer types, so no `void *` prototype is emitted for them.
  CHECK(text.find("c_fill(void *)") == std::string::npos);
}

TEST_CASE(
    "a foreign function cannot return a typed RawPointer, which would be read as a VM value") {
  const CompileResult compiled =
      compile("optexe", fixture("typed_result.prime"), scratch("typed_result"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find(
            "would be read as a VM value: declare it RawPointer<c_void> and read it with "
            "readC<T>: /mylib/c_static_point") != std::string::npos);
}

TEST_CASE("a typed RawPointer cannot be built from an address") {
  const CompileResult compiled =
      compile("optexe", fixture("typed_address.prime"), scratch("typed_address"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find(
            "RawPointer<i32> cannot be built from an address: make it with rawFrom") !=
        std::string::npos);
}

TEST_CASE("a header that disagrees with the declaration fails at C++ compile time") {
  const CompileResult compiled = compile("optexe", fixture("bad.prime"), scratch("bad_header"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find("conflicting types for 'c_add'") != std::string::npos);
}

TEST_CASE("the simple C++ emitters and the VM name CallForeign as unsupported") {
  const CompileResult simple =
      compile("cpp", fixture("scalars.prime"), scratch("scalars_simple.cpp"));
  CHECK(simple.status != 0);
  CHECK(simple.diagnostics.find("CallForeign is not supported on the simple C++ emitters yet") !=
        std::string::npos);
  const CompileResult vm = compile("ir", fixture("scalars.prime"), scratch("scalars_vm.psir"));
  CHECK(vm.status != 0);
  CHECK(vm.diagnostics.find("CallForeign is not supported on the vm yet") != std::string::npos);
}
