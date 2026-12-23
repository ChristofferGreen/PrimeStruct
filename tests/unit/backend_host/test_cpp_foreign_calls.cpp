#include "tests/support/TestScratch.h"

#include "primec/ir/ForeignCppThunks.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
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

TEST_CASE(
    "optcpp reads layout(c) fields through LoadWidth and StoreWidth, with or without the flag") {
  for (const char *flag : {"", " --c-layout-structs"}) {
    CAPTURE(std::string(flag));
    const std::string source = scratch("c_layout_flat_optcpp.cpp");
    const CompileResult compiled = compile("optcpp", fixture("c_layout_flat.prime"), source, flag);
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(readFile(source).find("reinterpret_cast<const void *>(static_cast<uintptr_t>(") !=
          std::string::npos);
  }
}

TEST_CASE("--c-layout-structs names the targets that cannot run it and the uses not built yet") {
  const CompileResult vm =
      compile("vm", fixture("c_layout_flat.prime"), scratch("c_layout_vm"), " --c-layout-structs");
  CHECK(vm.status != 0);
  CHECK(vm.diagnostics.find(
            "--c-layout-structs needs --emit=optcpp, --emit=optexe or --emit=native") !=
        std::string::npos);
}

// A flat layout(c) local in C layout holds a machine address, so code that reads its slots as a struct value must never
// run on it. Every whole-value use is either a compile diagnostic that names the C layout, or (for a use through a
// pointer, which the lowering cannot see) a deterministic run-time fault, and never a wrong answer.
namespace {
const char *const CLayoutPrelude =
    "[struct layout(c)]\nSample {\n  [i32] x{0}\n  [i32] y{0}\n}\n"
    "[struct layout(c)]\nWrapper {\n  [Sample] inner{Sample{}}\n  [i32] last{0}\n}\n"
    "[struct]\nHolder {\n  [Sample] inner{Sample{}}\n}\n"
    "[effects(none), return<int>]\nread_x([Sample] s) {\n  return(s.x)\n}\n"
    "[effects(none), return<int>]\nread_deep([Sample] s, [int] n) {\n"
    "  if(n > 0) {\n    return(read_deep(s, n - 1))\n  }\n  return(s.x)\n}\n"
    "[effects(none), return<Sample>]\nmake_sample() {\n"
    "  [Sample mut] made{Sample{[x] 3, [y] 4}}\n  return(made)\n}\n"
    "[effects(none), return<int>]\nread_ref([Reference<Sample>] r) {\n"
    "  return(r.x)\n}\n";

std::string cLayoutProgram(const std::string &body) {
  return std::string(CLayoutPrelude) +
         "[effects(none), return<int>]\nmain() {\n"
         "  [Sample mut] a{Sample{[x] 3, [y] 4}}\n" +
         body + "}\n";
}

std::string writeSource(const std::string &name, const std::string &text) {
  const std::string path = scratch(name + ".prime");
  std::ofstream(path) << text;
  return path;
}
} // namespace

TEST_CASE(
    "a whole-value use of a layout(c) struct in C layout is a diagnostic naming the C layout") {
  struct Use {
    const char *name;
    const char *body;
  };
  const Use uses[] = {
      {"assign_value", "  assign(a, Sample{[x] 5, [y] 6})\n  return(a.x)\n"},
      {"field_initializer", "  [Holder] h{Holder{[inner] a}}\n  return(h.inner.x)\n"},
      {"conditional_value", "  [Sample] b{if(true) { a } else { a }}\n  return(b.x)\n"},
  };
  for (const Use &use : uses) {
    CAPTURE(std::string(use.name));
    const std::string source =
        writeSource(std::string("c_layout_use_") + use.name, cLayoutProgram(use.body));
    const CompileResult compiled =
        compile("optcpp",
                source,
                scratch(std::string("c_layout_use_") + use.name + ".cpp"),
                " --c-layout-structs");
    CHECK_MESSAGE(compiled.status != 0, "compiled");
    CHECK_MESSAGE(compiled.diagnostics.find("C layout") != std::string::npos, compiled.diagnostics);
  }
}

TEST_CASE(
    "copies, moves and assigns of layout(c) structs in C layout are independent byte copies") {
  const char *const bodies[] = {
      // a copy is equal to its source and independent of it
      "  [Sample mut] b{a}\n  b.x = 9\n  return(a.x * 16 + b.x)\n",
      "  [Sample mut] b{a}\n  a.y = 1\n  return(b.y * 16 + a.y)\n",
      "  [Sample] b{move(a)}\n  return(b.x * 16 + b.y)\n",
      "  [Sample mut] b{Sample{}}\n  assign(b, a)\n  a.x = 1\n  return(b.x * 16 + b.y)\n",
      // into, out of and between nested fields
      "  [Wrapper mut] w{Wrapper{[inner] a, [last] 5}}\n  a.x = 1\n  return(w.inner.x * 16 + "
      "w.last)\n",
      "  [Wrapper mut] w{Wrapper{[inner] Sample{[x] 7}}}\n  [Sample mut] b{w.inner}\n  w.inner.x = "
      "1\n"
      "  assign(w.inner, a)\n  return(b.x * 16 + w.inner.x)\n",
      "  [Wrapper mut] w{Wrapper{[inner] Sample{[x] 7, [y] 2}, [last] 4}}\n  [Wrapper mut] v{w}\n"
      "  v.inner.y = 6\n  v.last = 1\n  return(w.inner.y * 16 + v.inner.y + w.last + v.last)\n",
  };
  int index = 0;
  for (const char *body : bodies) {
    const std::string name = "c_layout_copy_" + std::to_string(index);
    CAPTURE(body);
    const std::string source = writeSource(name, cLayoutProgram(body));
    ++index;
    const int expected = run(quoted(Primec) + " --emit=vm " + quoted(source));
    const std::string program = scratch(name);
    const CompileResult compiled = compile("optexe", source, program, " --c-layout-structs");
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(expected > 0);
    CHECK(run(quoted(program)) == expected);
  }
}

namespace {
// Compiles `body` to an optexe and runs it: a fault of the slot resolver exits 3 and names the address.
void checkCLayoutFault(const std::string &name, const std::string &body) {
  const std::string source = writeSource(name, cLayoutProgram(body));
  const std::string program = scratch(name);
  const CompileResult compiled = compile("optexe", source, program, " --c-layout-structs");
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string output = program + ".out";
  CHECK(run(quoted(program) + " > " + quoted(output) + " 2>&1") == 3);
  CHECK(readFile(output).find("indirect address in IR") != std::string::npos);
}
} // namespace

TEST_CASE("a field of a dereferenced Pointer to a layout(c) struct reads the bytes in C layout") {
  const std::string source = writeSource(
      "c_layout_ptr_struct",
      cLayoutProgram("  [Pointer<Sample>] p{location(a)}\n  return(dereference(p).x)\n"));
  const int expected = run(quoted(Primec) + " --emit=vm " + quoted(source));
  const std::string program = scratch("c_layout_ptr_struct");
  const CompileResult compiled = compile("optexe", source, program, " --c-layout-structs");
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(expected == 3);
  CHECK(run(quoted(program)) == expected);
}

TEST_CASE("a typed pointer to a field in C layout faults when read as a slot") {
  checkCLayoutFault("c_layout_ptr_field",
                    "  [Pointer<i32>] p{location(a.y)}\n  return(dereference(p))\n");
}

TEST_CASE("a Reference parameter of a layout(c) struct reads the bytes through its address") {
  const std::string source =
      writeSource("c_layout_ref", cLayoutProgram("  return(read_ref(location(a)))\n"));
  const int expected = run(quoted(Primec) + " --emit=vm " + quoted(source));
  const std::string program = scratch("c_layout_ref");
  const CompileResult compiled = compile("optexe", source, program, " --c-layout-structs");
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(expected == 3);
  CHECK(run(quoted(program)) == expected);
}

TEST_CASE(
    "an array of layout(c) structs gives the VM's answers: elements convert at the boundary") {
  const int expected =
      run(quoted(Primec) + " --emit=vm " + quoted(fixture("c_layout_array.prime")));
  CHECK(expected == 69);
  for (const char *flag : {"", " --c-layout-structs"}) {
    CAPTURE(std::string(flag));
    const std::string program = scratch("c_layout_array");
    const CompileResult compiled =
        compile("optexe", fixture("c_layout_array.prime"), program, flag);
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(run(quoted(program)) == expected);
  }
}

TEST_CASE(
    "location of an array element of a layout(c) struct is a diagnostic, not a wrong pointer") {
  const std::string source = writeSource(
      "c_layout_element_location",
      cLayoutProgram(
          "  [array<Sample>] items{array<Sample>{a, a}}\n"
          "  [Pointer<Sample>] p{location(at(items, 1))}\n  return(dereference(p).y)\n"));
  const CompileResult compiled = compile("optexe", source, scratch("c_layout_element_location"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find("points at its C bytes") != std::string::npos);
}

TEST_CASE("assign of a whole struct element of an array writes it, for slot and C-layout structs") {
  const struct {
    const char *name;
    int expected;
  } cases[] = {{"struct_array_element_assign.prime", 7}, {"c_layout_array_assign.prime", 11}};
  for (const auto &entry : cases) {
    CAPTURE(std::string(entry.name));
    CHECK(run(quoted(Primec) + " --emit=vm " + quoted(fixture(entry.name))) == entry.expected);
    const std::string program = scratch(std::string("array_assign_") + entry.name);
    const CompileResult compiled = compile("optexe", fixture(entry.name), program);
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(run(quoted(program)) == entry.expected);
  }
}

TEST_CASE("Reference and Pointer of a layout(c) struct write and read the bytes like the VM") {
  const int expected =
      run(quoted(Primec) + " --emit=vm " + quoted(fixture("c_layout_reference.prime")));
  CHECK(expected == 253);
  const std::string program = scratch("c_layout_reference");
  const CompileResult compiled =
      compile("optexe", fixture("c_layout_reference.prime"), program, " --c-layout-structs");
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program)) == expected);
}

TEST_CASE("foreign calls pass layout(c) structs in C layout with no marshalling code") {
  const char *const names[] = {"pointers.prime",
                               "by_value.prime",
                               "nested.prime",
                               "c_layout_read_write.prime",
                               "typed_result.prime"};
  for (const char *name : names) {
    CAPTURE(std::string(name));
    const std::string program = scratch(std::string("c_layout_foreign_") + name);
    const CompileResult compiled =
        compile("optexe",
                fixture(name),
                program,
                " --c-layout-structs --link-arg " + quoted(fixture("mylib.cpp")));
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(run(quoted(program)) == 0);
    const std::string source = scratch(std::string("c_layout_foreign_") + name + ".cpp");
    REQUIRE(compile("optcpp", fixture(name), source, " --c-layout-structs").status == 0);
    const std::string text = readFile(source);
    CHECK(text.find("static_cast<decltype(") == std::string::npos);
  }
}

TEST_CASE("nested layout(c) structs give the same answers on the VM and in C layout on optexe") {
  CHECK(run(quoted(Primec) + " --emit=vm " + quoted(fixture("c_layout_nested_flat.prime"))) == 0);
  const std::string on = scratch("c_layout_nested_bytes");
  const CompileResult bytes =
      compile("optexe", fixture("c_layout_nested_flat.prime"), on, " --c-layout-structs");
  REQUIRE_MESSAGE(bytes.status == 0, bytes.diagnostics);
  CHECK(run(quoted(on)) == 0);
}

TEST_CASE(
    "layout(c) structs are returned from and passed to calls with the VM's answers in C layout") {
  for (const char *name : {"c_layout_calls.prime", "c_layout_real_calls.prime"}) {
    CAPTURE(name);
    const int expected = run(quoted(Primec) + " --emit=vm " + quoted(fixture(name)));
    const std::string program = scratch(std::string(name) + ".out");
    const CompileResult compiled = compile("optexe", fixture(name), program, " --c-layout-structs");
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(expected > 0);
    CHECK(run(quoted(program)) == expected);
  }
}

TEST_CASE("C reads and writes the inner struct of a nested layout(c) struct in C layout") {
  const std::string program = scratch("c_layout_nested_foreign_optexe");
  const CompileResult compiled =
      compile("optexe",
              fixture("c_layout_nested_foreign.prime"),
              program,
              " --c-layout-structs --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program)) == 0);
}

TEST_CASE("optcpp passes a by-value layout(c) struct as its C bytes and stores the struct result "
          "in place") {
  const std::string source = scratch("by_value_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("by_value.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  CHECK(text.find("(*reinterpret_cast<Point *>(static_cast<uintptr_t>(") != std::string::npos);
  CHECK(text.find(") = ::c_make_point(") != std::string::npos);
  CHECK(text.find("::c_point_total((*reinterpret_cast<Point *>(") != std::string::npos);
}

TEST_CASE("optcpp passes a layout(c) pointee by its address and keeps slot copies for scalars") {
  const std::string source = scratch("pointers_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("pointers.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  CHECK(text.find("struct PsForeignPointer") != std::string::npos);
  CHECK(text.find("Point pst0{};") == std::string::npos);
  CHECK(text.find("::c_fill(PsForeignPointer{reinterpret_cast<void *>(") != std::string::npos);
  // A scalar pointee still lives in a slot: it is copied to C storage around the call.
  CHECK(text.find("int32_t pst") != std::string::npos);
  // The header declares the pointer types, so no `void *` prototype is emitted for them.
  CHECK(text.find("c_fill(void *)") == std::string::npos);
}

TEST_CASE("a foreign function cannot return a typed RawPointer of a scalar, which would be read as "
          "a slot") {
  const std::string source =
      writeSource("typed_scalar_result",
                  "import /std/ffi/*\n[namespace extern(abi=\"c\", header=\"mylib.h\")]\nmylib {\n"
                  "  [return<RawPointer<i32>>]\n  c_scalar_pointer() {}\n}\n"
                  "[unsafe, effects(ffi), return<int>]\nmain() {\n  [RawPointer<i32>] "
                  "p{/mylib/c_scalar_pointer()}\n"
                  "  return(0)\n}\n");
  const CompileResult compiled = compile("optexe", source, scratch("typed_scalar_result"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find(
            "would be read as a VM value: declare it RawPointer<c_void> and read it with "
            "readC<T>: /mylib/c_scalar_pointer") != std::string::npos);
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
  // The wording is the host C++ compiler's: GCC says "conflicting declaration" or "conflicting types", Clang says
  // that functions differing only in their return type cannot be overloaded. Each names the one declaration.
  const std::string &text = compiled.diagnostics;
  const bool named = text.find("c_add") != std::string::npos;
  const bool conflict = text.find("conflicting") != std::string::npos ||
                        text.find("differ only in their return type") != std::string::npos;
  CHECK(named);
  CHECK(conflict);
}

#ifdef PRIMESTRUCT_FOREIGN_MYLIB_DYLIB
TEST_CASE("native on arm64 calls the C library with the C ABI, structs by value included") {
  const char *const names[] = {"scalars.prime",
                               "pointers.prime",
                               "by_value.prime",
                               "by_value_classes.prime",
                               "nested.prime",
                               "typed_result.prime",
                               "c_layout_foreign.prime",
                               "c_layout_nested_foreign.prime"};
  for (const char *name : names) {
    CAPTURE(std::string(name));
    const std::string program = scratch(std::string("native_foreign_") + name);
    const CompileResult compiled = compile(
        "native", fixture(name), program, " --link-arg " + quoted(PRIMESTRUCT_FOREIGN_MYLIB_DYLIB));
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(run(quoted(program) + " > /dev/null") == 0);
  }
}

TEST_CASE("native on arm64 keeps C layout structs as C bytes, like optexe") {
  const char *const names[] = {"c_layout_flat.prime",
                               "c_layout_nested_flat.prime",
                               "c_layout_array.prime",
                               "c_layout_array_assign.prime",
                               "c_layout_reference.prime",
                               "c_layout_calls.prime",
                               "c_layout_real_calls.prime"};
  for (const char *name : names) {
    CAPTURE(std::string(name));
    const std::string expected = scratch(std::string("native_c_layout_expected_") + name);
    const CompileResult optexe =
        compile("optexe", fixture(name), expected, " --link-arg " + quoted(fixture("mylib.cpp")));
    REQUIRE_MESSAGE(optexe.status == 0, optexe.diagnostics);
    const int expectedStatus = run(quoted(expected) + " > /dev/null");
    const std::string program = scratch(std::string("native_c_layout_") + name);
    const CompileResult native = compile(
        "native", fixture(name), program, " --link-arg " + quoted(PRIMESTRUCT_FOREIGN_MYLIB_DYLIB));
    REQUIRE_MESSAGE(native.status == 0, native.diagnostics);
    CHECK(run(quoted(program) + " > /dev/null") == expectedStatus);
  }
}
TEST_CASE("native on arm64 marshals c_str, byte slices and takeCStr like optexe") {
  const char *const names[] = {"c_strings.prime",
                               "c_slices.prime",
                               "c_owned.prime",
                               "opaque_handle.prime",
                               "c_callbacks.prime",
                               "c_callback_lambda.prime",
                               "c_callbacks_float.prime"};
  for (const char *name : names) {
    CAPTURE(std::string(name));
    const std::string program = scratch(std::string("native_c_boundary_") + name);
    const CompileResult compiled = compile(
        "native", fixture(name), program, " --link-arg " + quoted(PRIMESTRUCT_FOREIGN_MYLIB_DYLIB));
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(run(quoted(program) + " > /dev/null") == 0);
  }
  const std::string program = scratch("native_c_str_nul");
  const CompileResult compiled = compile("native",
                                         fixture("c_str_nul.prime"),
                                         program,
                                         " --link-arg " + quoted(PRIMESTRUCT_FOREIGN_MYLIB_DYLIB));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null 2>&1") != 0);
}
#endif

TEST_CASE("c_str, c_str_opt, byte slices and takeCStr cross to C on optexe") {
  const char *const names[] = {"c_strings.prime", "c_slices.prime", "c_owned.prime"};
  for (const char *name : names) {
    CAPTURE(std::string(name));
    const std::string program = scratch(std::string("c_boundary_") + name);
    const CompileResult compiled =
        compile("optexe", fixture(name), program, " --link-arg " + quoted(fixture("mylib.cpp")));
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(run(quoted(program) + " > /dev/null") == 0);
  }
}

TEST_CASE("an opaque handle frees its foreign resource once: scope exit, early return and move") {
  const std::string program = scratch("opaque_handle_optexe");
  const CompileResult compiled = compile("optexe",
                                         fixture("opaque_handle.prime"),
                                         program,
                                         " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE("a lambda becomes a C callback only for a call of an extern function, not of a "
          "same-named one") {
  const std::string program = scratch("c_callback_same_leaf_optexe");
  const CompileResult compiled = compile("optexe",
                                         fixture("c_callback_same_leaf.prime"),
                                         program,
                                         " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE("an opaque handle declared inside a namespace frees its resource once") {
  const std::string program = scratch("opaque_handle_namespace_optexe");
  const CompileResult compiled = compile("optexe",
                                         fixture("opaque_handle_namespace.prime"),
                                         program,
                                         " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE("an opaque handle cannot be copied and needs a destroy function") {
  const CompileResult copied =
      compile("optexe", fixture("opaque_handle_copy.prime"), scratch("opaque_handle_copy"));
  CHECK(copied.status != 0);
  CHECK(copied.diagnostics.find("move-only type /Text cannot be copied") != std::string::npos);
  const CompileResult bare = compile(
      "optexe", fixture("opaque_handle_no_destroy.prime"), scratch("opaque_handle_no_destroy"));
  CHECK(bare.status != 0);
  CHECK(bare.diagnostics.find("opaque handle needs exactly one destroy(fn): /Text") !=
        std::string::npos);
}

TEST_CASE("a C library calls back a named PrimeStruct function through a CFn parameter on optexe") {
  const std::string program = scratch("c_callbacks_optexe");
  const CompileResult compiled = compile("optexe",
                                         fixture("c_callbacks.prime"),
                                         program,
                                         " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE(
    "a lambda that captures nothing is a C callback on optexe, one that captures is rejected") {
  const std::string program = scratch("c_callback_lambda_optexe");
  const CompileResult compiled = compile("optexe",
                                         fixture("c_callback_lambda.prime"),
                                         program,
                                         " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
  const CompileResult rejected =
      compile("optexe", fixture("c_callback_capture.prime"), scratch("rejected_capture"));
  CHECK(rejected.status != 0);
  CHECK(rejected.diagnostics.find("a C callback cannot be a lambda or closure") !=
        std::string::npos);
}

TEST_CASE("a C callback takes and returns f32 and f64 on optexe") {
  const std::string program = scratch("c_callbacks_float_optexe");
  const CompileResult compiled = compile("optexe",
                                         fixture("c_callbacks_float.prime"),
                                         program,
                                         " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE("a c_str argument that holds a NUL byte stops the program before C reads it") {
  const std::string program = scratch("c_str_nul_optexe");
  const CompileResult compiled = compile(
      "optexe", fixture("c_str_nul.prime"), program, " --link-arg " + quoted(fixture("mylib.cpp")));
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null 2>&1") != 0);
}

TEST_CASE("the simple C++ emitters name CallForeign as unsupported and the VM accepts it") {
  const CompileResult simple =
      compile("cpp", fixture("scalars.prime"), scratch("scalars_simple.cpp"));
  CHECK(simple.status != 0);
  CHECK(simple.diagnostics.find("CallForeign is not supported on the simple C++ emitters yet") !=
        std::string::npos);
  const CompileResult vm = compile("ir", fixture("scalars.prime"), scratch("scalars_vm.psir"));
  CHECK_MESSAGE(vm.status == 0, vm.diagnostics);
}

namespace {
// Runs a fixture on the VM through its foreign bridge (--emit=vm builds the bridge library from mylib.cpp and loads it);
// the bridges are cached in the test scratch directory. Returns the exit status, with the output in `out`.
int runOnVm(const std::string &name, const std::string &out, const std::string &flags = "") {
  const std::string cache = scratch("vm_bridge_cache");
  return run("PRIMEC_VM_BRIDGE_DIR=" + quoted(cache) + " " + quoted(Primec) + " --emit=vm " +
             quoted(fixture(name)) + flags + " --link-arg " + quoted(fixture("mylib.cpp")) + " > " +
             quoted(out) + " 2>&1");
}
} // namespace

TEST_CASE("the VM calls scalar and text C functions through a generated bridge library") {
  const std::string out = scratch("vm_scalars.out");
  CHECK(runOnVm("scalars.prime", out) == 0);
  CHECK(readFile(out) == "note 7\n");
  for (const char *name :
       {"c_strings.prime", "c_slices.prime", "c_owned.prime", "c_str_nul.prime"}) {
    CAPTURE(name);
    const int expected = std::string(name) == "c_str_nul.prime" ? 3 : 0;
    CHECK(runOnVm(name, out) == expected);
  }
}

TEST_CASE("the VM passes pointers, out parameters and opaque handles to C") {
  const std::string out = scratch("vm_pointers.out");
  for (const char *name : {"pointers.prime", "opaque_handle.prime", "typed_result.prime"}) {
    CAPTURE(name);
    CHECK_MESSAGE(runOnVm(name, out) == 0, readFile(out));
  }
}

TEST_CASE("the VM passes layout(c) structs by value, by pointer and nested") {
  const std::string out = scratch("vm_structs.out");
  for (const char *name : {"by_value.prime",
                           "by_value_classes.prime",
                           "nested.prime",
                           "c_layout_flat.prime",
                           "c_layout_foreign.prime",
                           "c_layout_nested_flat.prime",
                           "c_layout_nested_foreign.prime",
                           "c_layout_read_write.prime"}) {
    CAPTURE(name);
    CHECK_MESSAGE(runOnVm(name, out) == 0, readFile(out));
  }
}

TEST_CASE("the VM gives the exit codes optexe gives for the layout(c) call fixtures") {
  const std::string out = scratch("vm_layout_codes.out");
  CHECK(runOnVm("c_layout_calls.prime", out) == 21);
  CHECK(runOnVm("c_layout_real_calls.prime", out) == 98);
  CHECK(runOnVm("c_layout_array.prime", out) == 69);
}

TEST_CASE("the VM passes named functions to C as callbacks") {
  const std::string out = scratch("vm_callbacks.out");
  CHECK_MESSAGE(runOnVm("c_callbacks.prime", out) == 0, readFile(out));
}

TEST_CASE("the VM passes lambdas and float callbacks to C") {
  const std::string out = scratch("vm_callbacks_lambda_float.out");
  CHECK_MESSAGE(runOnVm("c_callback_lambda.prime", out) == 0, readFile(out));
  CHECK_MESSAGE(runOnVm("c_callbacks_float.prime", out) == 0, readFile(out));
}

TEST_CASE("a fault inside a C callback ends the VM run without entering the VM again") {
  const std::string out = scratch("vm_callback_fault.out");
  CHECK(runOnVm("c_callback_fault.prime", out) == 3);
  const std::string text = readFile(out);
  CHECK(text.find("array index out of bounds") != std::string::npos);
  CHECK(text.find("inside a C callback") != std::string::npos);
}

TEST_CASE("primec --test gives the program's --link-arg libraries to the VM bridge") {
  const std::string out = scratch("vm_test_runner.out");
  const int status =
      run("PRIMEC_VM_BRIDGE_DIR=" + quoted(scratch("vm_test_bridge_cache")) + " " + quoted(Primec) +
          " --test " + quoted(fixture("c_test_link_arg.prime")) + " --link-arg " +
          quoted(fixture("mylib.cpp")) + " > " + quoted(out) + " 2>&1");
  CHECK_MESSAGE(status == 0, readFile(out));
  CHECK(readFile(out).find("1 passed, 0 failed") != std::string::npos);
}

namespace {
// Builds `hybrid_raw` (foreign declarations) and `hybrid_db` (PrimeStruct code that calls them) into .psa archives.
void buildHybridLibraries(const std::string &raw, const std::string &db) {
  const std::string link = " --link-arg " + quoted(fixture("mylib.cpp"));
  REQUIRE(run(quoted(Primec) + " --emit=lib " + quoted(fixture("hybrid_raw.prime")) + " -o " +
              quoted(raw) + link + " > /dev/null 2>&1") == 0);
  REQUIRE(run(quoted(Primec) + " --emit=lib " + quoted(fixture("hybrid_db.prime")) + " -o " +
              quoted(db) + " --library " + quoted(raw) + link + " > /dev/null 2>&1") == 0);
}
} // namespace

TEST_CASE("an app links a hybrid .psa library chain without any --link-arg of its own") {
  const std::string raw = scratch("hybrid_raw.psa");
  const std::string db = scratch("hybrid_db.psa");
  buildHybridLibraries(raw, db);
  const std::string libraries = " --library " + quoted(db) + " --library " + quoted(raw);
  const std::string out = scratch("hybrid_vm.out");
  CHECK_MESSAGE(run("PRIMEC_VM_BRIDGE_DIR=" + quoted(scratch("hybrid_bridge_cache")) + " " +
                    quoted(Primec) + " --emit=vm " + quoted(fixture("hybrid_app.prime")) +
                    libraries + " > " + quoted(out) + " 2>&1") == 0,
                readFile(out));
  const std::string program = scratch("hybrid_optexe");
  const CompileResult compiled = compile("optexe", fixture("hybrid_app.prime"), program, libraries);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE("a foreign .psa library records its target and a pure one stays any") {
  const std::string raw = scratch("hybrid_target_raw.psa");
  const std::string db = scratch("hybrid_target_db.psa");
  buildHybridLibraries(raw, db);
  const std::string pure = scratch("hybrid_pure.psa");
  const std::string pureSource = scratch("hybrid_pure.prime");
  {
    std::ofstream file(pureSource);
    file << "namespace pure {\n  [public return<i32>]\n  one() { return(1) }\n}\n";
  }
  REQUIRE(run(quoted(Primec) + " --emit=lib " + quoted(pureSource) + " -o " + quoted(pure) +
              " > /dev/null 2>&1") == 0);
  const auto manifestOf = [](const std::string &path) {
    const std::string bytes = readFile(path);
    const size_t at = bytes.find("\ntarget ");
    REQUIRE(at != std::string::npos);
    return bytes.substr(at + 8, bytes.find('\n', at + 1) - at - 8);
  };
  CHECK(manifestOf(pure) == "any");
  CHECK(manifestOf(raw) != "any");
  CHECK(manifestOf(db) == manifestOf(raw));
}

TEST_CASE("the VM reports a bridge that cannot be built before it runs anything") {
  const std::string out = scratch("vm_no_library.out");
  // No --link-arg: mylib.h is found next to the source but c_add is defined nowhere.
  const int status =
      run("PRIMEC_VM_BRIDGE_DIR=" + quoted(scratch("vm_bridge_cache")) + " " + quoted(Primec) +
          " --emit=vm " + quoted(fixture("scalars.prime")) + " > " + quoted(out) + " 2>&1");
  CHECK(status != 0);
  CHECK(readFile(out).find("foreign bridge library") != std::string::npos);
}

TEST_CASE("a main_thread_only C function faults in a spawned task and runs on the main thread") {
  const std::string out = scratch("vm_main_only.out");
  CHECK(runOnVm("threads_main_thread_only.prime", out, " --vm-threads") != 0);
  CHECK(readFile(out).find("c_add called off the main thread") != std::string::npos);
  CHECK(runOnVm("threads_main_thread_only.prime", out) == 0);
  CHECK(runOnVm("threads_serialized.prime", out, " --vm-threads") == 0);
  CHECK(runOnVm("threads_thread_safe.prime", out, " --vm-threads") == 0);
}

TEST_CASE("a thread_safe C function is entered by two tasks at once and a serialized one is not") {
  const std::string out = scratch("vm_rendezvous.out");
  // The exit code is the number of tasks that met the other inside the C function.
  CHECK(runOnVm("rendezvous_thread_safe.prime", out, " --vm-threads") == 2);
  CHECK(runOnVm("rendezvous_serialized.prime", out, " --vm-threads") == 0);
}

TEST_CASE("a function cannot be both thread_safe and main_thread_only") {
  const std::string source = scratch("both_threading.prime");
  {
    std::ofstream file(source);
    file << "[namespace extern(abi=\"c\", header=\"mylib.h\")]\nmylib {\n  [thread_safe "
            "main_thread_only return<i32>]\n"
            "  c_add([i32] a, [i32] b) {}\n}\n\n[unsafe, effects(ffi), return<int>]\nmain() {\n"
            "  return(/mylib/c_add(1, 2))\n}\n";
  }
  const CompileResult compiled = compile("vm", source, scratch("both_threading.out"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find("cannot be both thread_safe and main_thread_only") !=
        std::string::npos);
}

TEST_CASE("the VM debugger steps through foreign calls and the C function runs") {
  const std::string image = scratch("debug_scalars.psir");
  const CompileResult built = compile("ir", fixture("scalars.prime"), image);
  REQUIRE_MESSAGE(built.status == 0, built.diagnostics);
  const std::string out = scratch("debug_scalars.out");
  const std::string cache = scratch("vm_bridge_cache");
  const int status =
      run("PRIMEC_VM_BRIDGE_DIR=" + quoted(cache) + " " + quoted(PRIMESTRUCT_PRIMEVM_PATH) + " " +
          quoted(image) + " --debug-json --link-arg " + quoted(fixture("mylib.cpp")) +
          " --link-arg -I" + quoted(SourceDir + "/tests/fixtures/foreign_calls") + " > " +
          quoted(out) + " 2>&1");
  const std::string text = readFile(out);
  CHECK_MESSAGE(status == 0, text);
  CHECK(text.find("CallForeign is not supported") == std::string::npos);
  CHECK(text.find("note 7") != std::string::npos);
  CHECK(text.find("\"event\":\"stop\",\"reason\":\"Exit\"") != std::string::npos);
  CHECK(text.find("\"result\":0") != std::string::npos);
}

TEST_CASE(
    "optexe calls a C++20 library: RAII class, overloads, template, views and a throwing method") {
  const std::string program = scratch("cpp_lib_optexe");
  const CompileResult compiled = compile("optexe", fixture("cpp_lib.prime"), program);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE(
    "optcpp calls a C++ library directly and defines one shared ps_cpp_try, with no C prototype") {
  const std::string source = scratch("cpp_lib_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("cpp_lib.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  CHECK(text.find("#include \"cpp_lib.h\"\n") != std::string::npos);
  CHECK(text.find("new cpplib::Counter(") != std::string::npos);
  CHECK(text.find("->add(") != std::string::npos);
  CHECK(text.find("cpplib::twice<int>(") != std::string::npos);
  CHECK(text.find("std::string_view(static_cast<const char *>(") != std::string::npos);
  // Exactly one helper definition, used only by the call that can throw; no `extern "C"` prototype for a C++ call.
  const size_t helper = text.find("int32_t ps_cpp_try(");
  REQUIRE(helper != std::string::npos);
  CHECK(text.find("int32_t ps_cpp_try(", helper + 1) == std::string::npos);
  CHECK(text.find("ps_cpp_try([&]") != std::string::npos);
  CHECK(text.find("counter_new") == std::string::npos);
}

TEST_CASE("the VM runs the C++ fixtures through a bridge thunk, like optexe") {
  const std::string out = scratch("cpp_vm.out");
  for (const char *name : {"cpp_lib.prime", "cpp_class.prime"}) {
    CAPTURE(std::string(name));
    CHECK_MESSAGE(runOnVm(name, out) == 0, readFile(out));
  }
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
TEST_CASE("arm64 native runs the C++ fixtures through a thunk library next to the executable") {
  for (const char *name : {"cpp_lib.prime", "cpp_class.prime"}) {
    CAPTURE(std::string(name));
    const std::string program = scratch(std::string("cpp_native_") + name);
    const CompileResult compiled = compile("native", fixture(name), program);
    REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
    CHECK(std::filesystem::exists(program + ".cppbridge.dylib"));
    CHECK(run(quoted(program) + " > /dev/null") == 0);
  }
}
#endif

TEST_CASE("a failing C++ check fails the same way on the VM and optexe") {
  // The same program with a wrong expectation: both backends must report the failing check, not pass or crash.
  const std::string source = scratch("cpp_wrong.prime");
  std::string text = readFile(fixture("cpp_lib.prime"));
  const size_t check = text.find("!= 21)");
  REQUIRE(check != std::string::npos);
  text.replace(check, 6, "!= 22)");
  std::ofstream(source) << text;
  std::filesystem::copy_file(fixture("cpp_lib.h"),
                             std::filesystem::path(source).parent_path() / "cpp_lib.h",
                             std::filesystem::copy_options::overwrite_existing);
  const std::string program = scratch("cpp_wrong_optexe");
  const CompileResult wrong = compile("optexe", source, program);
  REQUIRE_MESSAGE(wrong.status == 0, wrong.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 2);
  const std::string out = scratch("cpp_wrong_vm.out");
  const std::string cache = scratch("vm_bridge_cache");
  CHECK(run("PRIMEC_VM_BRIDGE_DIR=" + quoted(cache) + " " + quoted(Primec) + " --emit=vm " +
            quoted(source) + " > " + quoted(out) + " 2>&1") == 2);
}

TEST_CASE("a bridge holds a thunk only for each C++ import the code reaches") {
  primec::IrModule module;
  for (const char *symbol :
       {"cpplib::liveCount", "try> cpplib::twice<int>($0)", "cpplib::unusedFunction"}) {
    primec::IrForeignImport import;
    import.abi = "cpp";
    import.symbol = symbol;
    import.header = "cpp_lib.h";
    import.returnKind = primec::IrForeignValueKind::I32;
    if (std::string(symbol).rfind("try>", 0) == 0) {
      import.parameters = {primec::IrForeignValueKind::I32, primec::IrForeignValueKind::Pointer};
      import.parameterPointees = {"", "i32"};
    }
    module.foreignImports.push_back(import);
  }
  const std::set<size_t> reachable = {0, 1};
  std::string source;
  std::string error;
  REQUIRE_MESSAGE(primec::lowerCppImportsToThunks(module, &reachable, source, error), error);
  CHECK(source.find("psx_cpp_0(") != std::string::npos);
  CHECK(source.find("psx_cpp_1(") != std::string::npos);
  CHECK(source.find("unusedFunction") == std::string::npos);
  CHECK(source.find("psx_cpp_2") == std::string::npos);
  // One shared helper, used by the one thunk that can throw, and a single include of the header.
  const size_t helper = source.find("ps_cpp_try(F &&body)");
  REQUIRE(helper != std::string::npos);
  CHECK(source.find("ps_cpp_try(F &&body)", helper + 1) == std::string::npos);
  CHECK(source.find("#include \"cpp_lib.h\"") == source.rfind("#include \"cpp_lib.h\""));
  // The imports it did not reach stay C++ (nothing calls them); the reached ones are C imports of the thunks.
  CHECK(module.foreignImports[0].abi == "c");
  CHECK(module.foreignImports[1].symbol == "psx_cpp_1");
  CHECK(module.foreignImports[2].abi == "cpp");
}

TEST_CASE("a layout(cpp_opaque) class runs on optexe: RAII, mut methods, Result, views") {
  const std::string program = scratch("cpp_class_optexe");
  const CompileResult compiled = compile("optexe", fixture("cpp_class.prime"), program);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE(
    "a layout(cpp_opaque) class emits direct calls and one ps_cpp_try, only for a Result member") {
  const std::string source = scratch("cpp_class_optcpp.cpp");
  const CompileResult compiled = compile("optcpp", fixture("cpp_class.prime"), source);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(source);
  CHECK(text.find("#include \"cpp_lib.h\"\n") != std::string::npos);
  CHECK(text.find("new cpplib::Counter(") != std::string::npos);
  CHECK(text.find("delete static_cast<cpplib::Counter *>(") != std::string::npos);
  CHECK(text.find("std::string_view(static_cast<const char *>(") != std::string::npos);
  CHECK(text.find("std::span<const unsigned char>(") != std::string::npos);
  CHECK(text.find("->value()") != std::string::npos);
  // std::optional parameters and results, a std::span of floats, a text result and a free function.
  CHECK(text.find("std::optional<int32_t>(") != std::string::npos);
  CHECK(text.find("std::span<const float>(*static_cast<std::vector<float> *>(") !=
        std::string::npos);
  CHECK(text.find("ps_cpp_text(") != std::string::npos);
  CHECK(text.find("cpplib::clampTo(") != std::string::npos);
  CHECK(text.find("std::move(*static_cast<cpplib::Counter *>(") != std::string::npos);
  const size_t helper = text.find("int32_t ps_cpp_try(");
  REQUIRE(helper != std::string::npos);
  CHECK(text.find("int32_t ps_cpp_try(", helper + 1) == std::string::npos);
  // The constructors, `divide`, `checked_label`, `take` and `duplicate` return a Result, so exactly six calls sit in the
  // helper; the others are direct.
  size_t tries = 0;
  for (size_t at = text.find("ps_cpp_try([&]"); at != std::string::npos;
       at = text.find("ps_cpp_try([&]", at + 1)) {
    ++tries;
  }
  CHECK(tries == 6);
}

TEST_CASE(
    "a layout(cpp_opaque) class with a member of no kind or an unsupported parameter is rejected") {
  const std::string head =
      "import /std/ffi/*\nimport /std/result/*\n[namespace extern(abi=\"cpp\", "
      "header=\"cpp_lib.h\")]\ncpplib {\n"
      "  [extern(cpp_type=\"cpplib::Counter\") struct layout(cpp_opaque)]\n  Counter() {\n";
  const std::string tail =
      "  }\n}\n[unsafe, effects(ffi), return<int>]\nmain() {\n  return(0)\n}\n";
  const struct {
    const char *name;
    const char *member;
    const char *message;
  } cases[] = {
      {"no_kind", "    [extern(symbol=\"f\") i32]\n    value() {}\n", "needs extern(cpp_ctor)"},
      {"bad_parameter",
       "    [extern(cpp_method=\"m\") i32]\n    value([f64x] v) {}\n",
       "Maybe<scalar>, or a ReadSlice or WriteSlice of a scalar"},
      {"bool_slice",
       "    [extern(cpp_method=\"m\") i32]\n    value([ReadSlice<bool>] v) {}\n",
       "Maybe<scalar>, or a ReadSlice or WriteSlice of a scalar"},
      {"bad_return",
       "    [extern(cpp_method=\"m\") string]\n    value() {}\n",
       "returns a scalar, void, String (a copy of the text), StringView or ReadSlice<u8> (a view of "
       "the object's memory), Maybe<scalar> or Result<T, CppError>"},
      {"static_view_result",
       "    [extern(cpp_static=\"cpplib::f\") StringView]\n    value() {}\n",
       "returns a view of C++ memory is a method of the class that owns it"},
      {"bad_payload",
       "    [extern(cpp_method=\"m\") Result<StringView, CppError>]\n    value() {}\n",
       "Result<scalar, CppError>, Result<String, CppError> or Result<CppError>"},
  };
  for (const auto &entry : cases) {
    CAPTURE(std::string(entry.name));
    const std::string source = scratch(std::string("cpp_class_") + entry.name + ".prime");
    std::ofstream(source) << head << entry.member << tail;
    const CompileResult compiled =
        compile("optexe", source, scratch(std::string("cpp_class_") + entry.name));
    CHECK(compiled.status != 0);
    CHECK_MESSAGE(compiled.diagnostics.find(entry.message) != std::string::npos,
                  compiled.diagnostics);
  }
}

TEST_CASE("a try> C++ call with a bad address faults instead of reporting a status") {
  const std::string program = scratch("cpp_fault_optexe");
  const CompileResult compiled = compile("optexe", fixture("cpp_fault.prime"), program);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string out = scratch("cpp_fault_optexe.out");
  CHECK(run(quoted(program) + " > " + quoted(out) + " 2>&1") == 3);
  CHECK(readFile(out).find("invalid byte pointer") != std::string::npos);
  const std::string vmOut = scratch("cpp_fault_vm.out");
  CHECK(runOnVm("cpp_fault.prime", vmOut) == 3);
  CHECK(readFile(vmOut).find("invalid byte pointer") != std::string::npos);
}

TEST_CASE("a member the program does not call brings no wrapper or helper into the C++ output") {
  const std::string source = scratch("cpp_class_unused.prime");
  std::ofstream(source)
      << "import /std/ffi/*\nimport /std/maybe/*\nimport /std/result/*\n"
         "[namespace extern(abi=\"cpp\", header=\"cpp_lib.h\", std=\"c++20\")]\ncpplib {\n"
         "  [extern(cpp_function=\"cpplib::clampTo\") i32]\n  clamp_to([i32] v, [i32] low, [i32] "
         "high) {}\n"
         "  [extern(cpp_function=\"cpplib::liveCount\") i32]\n  live() {}\n}\n"
         "[unsafe, effects(ffi), return<int>]\nmain() {\n"
         "  if(/cpplib/clamp_to(9, 0, 4) != 4) { return(1) }\n  return(/cpplib/live())\n}\n";
  const std::string output = scratch("cpp_class_unused.cpp");
  const CompileResult compiled = compile("optcpp", source, output);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  const std::string text = readFile(output);
  CHECK(text.find("cpplib::clampTo(") != std::string::npos);
  CHECK(text.find("ps_cpp_try") == std::string::npos);
  CHECK(text.find("ps_cpp_text") == std::string::npos);
  CHECK(text.find("__cpp_vec") == std::string::npos);
  std::filesystem::copy_file(fixture("cpp_lib.h"),
                             std::filesystem::path(source).parent_path() / "cpp_lib.h",
                             std::filesystem::copy_options::overwrite_existing);
  const std::string program = scratch("cpp_class_unused");
  REQUIRE(compile("optexe", source, program).status == 0);
  CHECK(run(quoted(program) + " > /dev/null") == 0);
}

TEST_CASE("an extern std argument names a C++ standard") {
  const std::string source = scratch("cpp_std_bad.prime");
  std::ofstream(source)
      << "[namespace extern(abi=\"cpp\", header=\"cpp_lib.h\", std=\"c++99\")]\ncpplib {\n}\n"
         "[effects(none), return<int>]\nmain() {\n  return(0)\n}\n";
  const CompileResult compiled = compile("optexe", source, scratch("cpp_std_bad"));
  CHECK(compiled.status != 0);
  CHECK(compiled.diagnostics.find("extern std must be one of c++11, c++14, c++17, c++20, c++23") !=
        std::string::npos);
}

TEST_CASE("layout(cpp) uses inline aligned stack storage with zero bridge heap allocations on "
          "optexe, native and VM") {
  // optexe
  const std::string program = scratch("cpp_value_optexe");
  const CompileResult compiled = compile("optexe", fixture("cpp_value.prime"), program);
  REQUIRE_MESSAGE(compiled.status == 0, compiled.diagnostics);
  CHECK(run(quoted(program) + " > /dev/null") == 0);

  // optcpp contains static_assert and placement new, no heap `new cppval::Vec4`
  const std::string cppOut = scratch("cpp_value_optcpp.cpp");
  const CompileResult cppCompiled = compile("optcpp", fixture("cpp_value.prime"), cppOut);
  REQUIRE_MESSAGE(cppCompiled.status == 0, cppCompiled.diagnostics);
  const std::string text = readFile(cppOut);
  CHECK(text.find("static_assert(sizeof(PsCppT) == 16 && alignof(PsCppT) == 16") !=
        std::string::npos);
  CHECK(text.find("static_assert(sizeof(PsCppT) == 32 && alignof(PsCppT) == 32") !=
        std::string::npos);
  CHECK(text.find("::new (ps_p) PsCppT(") != std::string::npos);
  CHECK(text.find("->~PsCppT()") != std::string::npos);
  CHECK(text.find("new cppval::Vec4(") == std::string::npos);
  CHECK(text.find("delete static_cast<cppval::Vec4 *>") == std::string::npos);

  // VM
  const std::string vmOut = scratch("cpp_value_vm.out");
  CHECK_MESSAGE(runOnVm("cpp_value.prime", vmOut) == 0, readFile(vmOut));

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  // arm64 native
  const std::string nativeBin = scratch("cpp_value_native");
  const CompileResult nativeCompiled = compile("native", fixture("cpp_value.prime"), nativeBin);
  REQUIRE_MESSAGE(nativeCompiled.status == 0, nativeCompiled.diagnostics);
  CHECK(run(quoted(nativeBin) + " > /dev/null") == 0);
#endif
}

TEST_CASE("layout(cpp) static_assert catches sizeof and alignof drift at compile time") {
  const std::string dir = scratch("cpp_value_drift");
  std::filesystem::create_directories(dir);
  std::filesystem::copy_file(fixture("cpp_value.h"),
                             dir + "/cpp_value.h",
                             std::filesystem::copy_options::overwrite_existing);

  const struct {
    const char *name;
    const char *size;
    const char *align;
  } cases[] = {
      {"bad_size", "24", "16"},
      {"bad_align", "16", "8"},
  };
  for (const auto &entry : cases) {
    CAPTURE(std::string(entry.name));
    const std::string source = dir + "/" + entry.name + ".prime";
    std::ofstream(source)
        << "import /std/ffi/*\nimport /std/result/*\n"
           "[namespace extern(abi=\"cpp\", header=\"cpp_value.h\")]\ncppval {\n"
           "  [public extern(cpp_type=\"cppval::Vec4\", cpp_size=\""
        << entry.size << "\", cpp_align=\"" << entry.align
        << "\") struct layout(cpp)]\n  Vec4() {\n"
           "    [extern(cpp_ctor) Result<Vec4, CppError>]\n"
           "    create([f32] x, [f32] y, [f32] z, [f32] w) {}\n"
           "    [extern(cpp_dtor) void]\n    Destroy() {}\n"
           "  }\n}\n"
           "[unsafe, effects(ffi), return<int>]\nmain() {\n"
           "  [auto] made{/cppval/Vec4/create(1.0f32, 2.0f32, 3.0f32, 4.0f32)}\n"
           "  [i32 mut] code{1}\n"
           "  pick(made) { ok(v) { assign(code, 0) } error(err) { assign(code, 1) } }\n"
           "  return(code)\n}\n";
    const CompileResult optCompiled = compile("optexe", source, dir + "/" + entry.name);
    CHECK(optCompiled.status != 0);
    CHECK_MESSAGE((optCompiled.diagnostics.find("static_assert") != std::string::npos ||
                   optCompiled.diagnostics.find("sizeof/alignof mismatch") != std::string::npos),
                  optCompiled.diagnostics);
  }
}

TEST_CASE("layout(cpp) rejects missing or invalid cpp_size and cpp_align") {
  const struct {
    const char *name;
    const char *attrs;
    const char *message;
  } cases[] = {
      {"missing_size", "cpp_type=\"cppval::Vec4\", cpp_align=\"16\"", "cpp_size"},
      {"zero_size", "cpp_type=\"cppval::Vec4\", cpp_size=\"0\", cpp_align=\"16\"", "cpp_size"},
      {"missing_align", "cpp_type=\"cppval::Vec4\", cpp_size=\"16\"", "cpp_align"},
      {"non_pow2_align",
       "cpp_type=\"cppval::Vec4\", cpp_size=\"16\", cpp_align=\"12\"",
       "power-of-two"},
  };
  for (const auto &entry : cases) {
    CAPTURE(std::string(entry.name));
    const std::string source = scratch(std::string("cpp_value_") + entry.name + ".prime");
    std::ofstream(source)
        << "import /std/ffi/*\nimport /std/result/*\n"
           "[namespace extern(abi=\"cpp\", header=\"cpp_value.h\")]\ncppval {\n"
           "  [extern("
        << entry.attrs
        << ") struct layout(cpp)]\n  Vec4() {\n"
           "    [extern(cpp_ctor) Result<Vec4, CppError>]\n    create([f32] x) {}\n"
           "    [extern(cpp_dtor) void]\n    Destroy() {}\n"
           "  }\n}\n"
           "[unsafe, effects(ffi), return<int>]\nmain() { return(0) }\n";
    const CompileResult compiled =
        compile("optexe", source, scratch(std::string("cpp_value_") + entry.name));
    CHECK(compiled.status != 0);
    CHECK_MESSAGE(compiled.diagnostics.find(entry.message) != std::string::npos,
                  compiled.diagnostics);
  }
}
