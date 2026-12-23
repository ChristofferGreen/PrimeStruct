// `primec bind` and the header-driven foreign library (docs/architecture/FfiPlan.md, sections 5 and 6): primec-bindgen
// reads a C header with libclang and prints the `[extern]` declarations. The golden files hold the output for
// tests/fixtures/bindgen/zlib (crc32 over a byte slice) and tests/fixtures/bindgen/sqlite3 (an opaque handle, out
// parameters, text, a layout(c) struct); the end-to-end cases build the archive from the generated declarations, link
// an app against it on the VM and with optexe, and run `primec build` on the two projects. The tool is optional: a build
// without libclang has no primec-bindgen and every case here returns without checking anything.
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.bindgen");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string FixtureDir = std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/bindgen/";

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("bindgen");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string quoted(const std::string &text) {
  std::string out = "'";
  for (char c : text) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out.push_back(c);
    }
  }
  out.push_back('\'');
  return out;
}

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool bindgenBuilt() {
  const bool built =
      std::filesystem::exists(std::filesystem::path(Primec).parent_path() / "primec-bindgen");
  if (!built) {
    MESSAGE("primec-bindgen was not built (no libclang): nothing checked");
  }
  return built;
}

// The flags a project's `Foreign` settings pass for the two fixtures (the make.prime files name the same policies).
const std::string ZlibFlags = " --namespace zlib --lib z";
const std::string ThingFlags = " --namespace thing --prefix-strip thing_ --handle thing:thing_free";
const std::string CppCounterFlags =
    " --namespace counter --c++ --std c++20 --instantiate 'cpplib::twice<int>'";
const std::string SqliteFlags = " --namespace sqlite --lib sqlite3 --prefix-strip sqlite3_ "
                                "--handle sqlite3:sqlite3_close --pure sqlite3_libversion_number";

int bind(const std::string &dir,
         const std::string &header,
         const std::string &flags,
         const std::string &out) {
  return run("cd " + quoted(dir) + " && " + quoted(Primec) + " bind " + header + flags + " -o " +
             quoted(out) + " 2> " + quoted(out + ".err"));
}

// Builds `<name>.psa` from the generated declarations, then compiles and runs `app.prime` of the fixture against it.
void buildAndRun(const std::string &name,
                 const std::string &flags,
                 const std::string &header,
                 const std::string &linkArg) {
  const std::string dir = FixtureDir + name;
  const std::string bindings = scratch(name + "_bindings.prime");
  REQUIRE_MESSAGE(bind(dir, header, flags, bindings) == 0, readFile(bindings + ".err"));
  const std::string archive = scratch(name + ".psa");
  const std::string log = scratch(name + "_lib.log");
  REQUIRE_MESSAGE(run(quoted(Primec) + " --emit=lib " + quoted(bindings) + " -o " +
                      quoted(archive) + " --link-arg -I" + dir + " --link-arg " + linkArg + " > " +
                      quoted(log) + " 2>&1") == 0,
                  readFile(log));
  const std::string vmLog = scratch(name + "_vm.log");
  CHECK_MESSAGE(run("PRIMEC_VM_BRIDGE_DIR=" + quoted(scratch(name + "_bridge")) + " " +
                    quoted(Primec) + " --emit=vm " + quoted(dir + "/app.prime") + " --library " +
                    quoted(archive) + " > " + quoted(vmLog) + " 2>&1") == 0,
                readFile(vmLog));
  const std::string program = scratch(name + "_optexe");
  const std::string optLog = scratch(name + "_optexe.log");
  REQUIRE_MESSAGE(run(quoted(Primec) + " --emit=optexe " + quoted(dir + "/app.prime") +
                      " --library " + quoted(archive) + " -o " + quoted(program) + " > " +
                      quoted(optLog) + " 2>&1") == 0,
                  readFile(optLog));
  CHECK(run(quoted(program)) == 0);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  // A C++ library also runs natively (through its thunk library); the C ones link their dylib by hand elsewhere.
  if (name == "cpp_counter") {
    const std::string native = scratch(name + "_native");
    const std::string nativeLog = scratch(name + "_native.log");
    REQUIRE_MESSAGE(run(quoted(Primec) + " --emit=native " + quoted(dir + "/app.prime") +
                        " --library " + quoted(archive) + " -o " + quoted(native) + " > " +
                        quoted(nativeLog) + " 2>&1") == 0,
                    readFile(nativeLog));
    CHECK(run(quoted(native)) == 0);
  }
#endif
}
} // namespace

TEST_CASE("bindgen: the zlib header gives the golden declarations, the same bytes on every run") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string first = scratch("zlib_first.prime");
  const std::string second = scratch("zlib_second.prime");
  REQUIRE_MESSAGE(bind(FixtureDir + "zlib", "zlib_subset.h", ZlibFlags, first) == 0,
                  readFile(first + ".err"));
  REQUIRE(bind(FixtureDir + "zlib", "zlib_subset.h", ZlibFlags, second) == 0);
  CHECK(readFile(first) == readFile(FixtureDir + "zlib/expected.prime"));
  CHECK(readFile(first) == readFile(second));
}

TEST_CASE("bindgen: the sqlite3 header gives handles, text, out parameters, constants and structs, "
          "deterministically") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string first = scratch("sqlite_first.prime");
  const std::string second = scratch("sqlite_second.prime");
  REQUIRE_MESSAGE(bind(FixtureDir + "sqlite3", "sqlite3_subset.h", SqliteFlags, first) == 0,
                  readFile(first + ".err"));
  REQUIRE(bind(FixtureDir + "sqlite3", "sqlite3_subset.h", SqliteFlags, second) == 0);
  const std::string text = readFile(first);
  CHECK(text == readFile(FixtureDir + "sqlite3/expected.prime"));
  CHECK(text == readFile(second));
  // A policy shows in the text: the handle, the pure function and the stripped prefix.
  CHECK(text.find("[public opaque handle destroy(/sqlite/close)]") != std::string::npos);
  CHECK(text.find("trusted pure return<c_int>]\n  libversion_number()") != std::string::npos);
  // A declaration the surface cannot spell is named and skipped instead of dropped.
  CHECK(text.find("// skipped sqlite3_exec: parameter callback: function pointer") !=
        std::string::npos);
  CHECK(text.find("// skipped sqlite3_trace: variadic function") != std::string::npos);
}

TEST_CASE(
    "bindgen: --only keeps the named functions and a header that does not parse is a diagnostic") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string only = scratch("zlib_only.prime");
  REQUIRE(bind(FixtureDir + "zlib", "zlib_subset.h", ZlibFlags + " --only crc32", only) == 0);
  const std::string text = readFile(only);
  CHECK(text.find("crc32([c_ulong] crc, [c_ptr_len_int] buf)") != std::string::npos);
  CHECK(text.find("adler32") == std::string::npos);
  CHECK(text.find("Z_OK") == std::string::npos);

  const std::string broken = scratch("broken.h");
  {
    std::ofstream file(broken);
    file << "#include <not_a_real_header.h>\nint f(int);\n";
  }
  const std::string out = scratch("broken.prime");
  CHECK(run(quoted(Primec) + " bind " + quoted(broken) + " -o " + quoted(out) + " 2> " +
            quoted(out + ".err")) != 0);
  CHECK(readFile(out + ".err").find("not_a_real_header.h") != std::string::npos);
}

TEST_CASE("bindgen: an app calls zlib crc32 on a slice through the generated archive, on the VM "
          "and with optexe") {
  if (!bindgenBuilt()) {
    return;
  }
  buildAndRun("zlib", ZlibFlags, "zlib_subset.h", "-lz");
}

TEST_CASE("bindgen: an app opens and closes a sqlite3 database through the generated archive, on "
          "the VM and with optexe") {
  if (!bindgenBuilt()) {
    return;
  }
  buildAndRun("sqlite3", SqliteFlags, "sqlite3_subset.h", "-lsqlite3");
}

TEST_CASE("bindgen: a handle result and a pointer result cross a generated archive; the handle "
          "frees once") {
  if (!bindgenBuilt()) {
    return;
  }
  buildAndRun("thing", ThingFlags, "thing.h", quoted(FixtureDir + "thing/thing.cpp"));
}

TEST_CASE("bindgen: a C++ header becomes a layout(cpp_opaque) class that runs on the VM, optexe "
          "and native") {
  if (!bindgenBuilt()) {
    return;
  }
  buildAndRun("cpp_counter", CppCounterFlags, "counter.h", "-I" + FixtureDir + "cpp_counter");
}

TEST_CASE("bindgen: a POD aligned C++ value type is emitted as layout(cpp) with cpp_size and "
          "cpp_align") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string dir = scratch("bindgen_cpp_value");
  std::filesystem::create_directories(dir);
  std::ofstream(dir + "/vec4.h")
      << "#pragma once\nnamespace math {\n"
         "struct alignas(16) Vec4 {\n"
         "  float x, y, z, w;\n"
         "  float dot(float ox, float oy, float oz, float ow) const noexcept {\n"
         "    return x * ox + y * oy + z * oz + w * ow;\n"
         "  }\n"
         "};\n"
         "} // namespace math\n";
  const std::string out = dir + "/vec4.bindings.prime";
  REQUIRE_MESSAGE(bind(dir, "vec4.h", " --c++ --std c++20 --namespace math", out) == 0,
                  readFile(out + ".err"));
  const std::string text = readFile(out);
  CHECK_MESSAGE(
      text.find("[public extern(cpp_type=\"math::Vec4\", cpp_size=\"16\", cpp_align=\"16\") "
                "struct layout(cpp)]") != std::string::npos,
      text);
  CHECK(text.find("effects(heap_alloc)") == std::string::npos);
}

TEST_CASE("bindgen: primec build declares a foreign library from its header and links an app "
          "against it") {
  if (!bindgenBuilt()) {
    return;
  }
  for (const char *name : {"zlib", "sqlite3", "thing", "cpp_counter"}) {
    CAPTURE(std::string(name));
    const std::string project = scratch(std::string("project_") + name);
    std::filesystem::remove_all(project);
    std::filesystem::copy(FixtureDir + name, project, std::filesystem::copy_options::recursive);
    const std::string outDir = scratch(std::string("out_") + name);
    std::filesystem::remove_all(outDir);
    const std::string log = scratch(std::string("build_") + name + ".txt");
    REQUIRE_MESSAGE(run(quoted(Primec) + " build " + quoted(project) + " --jobs 2 --out-dir " +
                        quoted(outDir) + " > " + quoted(log) + " 2>&1") == 0,
                    readFile(log));
    CHECK(run(quoted(outDir + "/app")) == 0);
    // The declarations the step generated are the golden ones (the library is named like its namespace).
    const std::string generated =
        readFile(outDir + "/" +
                 std::string(std::string(name) == "sqlite3"       ? "sqlite"
                             : std::string(name) == "cpp_counter" ? "counter"
                                                                  : name) +
                 ".bindings.prime");
    CHECK(generated == readFile(FixtureDir + name + "/expected.prime"));
  }
}

TEST_CASE("bindgen: --infer-effects infers pure, heap_alloc, global_write, io, file, net and ffi "
          "from Clang-emitted LLVM IR") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string out = scratch("effects_inferred.prime");
  REQUIRE_MESSAGE(bind(FixtureDir + "effects",
                       "effects.h",
                       " --namespace fx --source effects.c --infer-effects",
                       out) == 0,
                  readFile(out + ".err"));
  const std::string text = readFile(out);
  CHECK(text.find("[public extern(symbol=\"pure_add\") trusted pure return<c_int>]") !=
        std::string::npos);
  CHECK(text.find("[public extern(symbol=\"pure_crc32\") trusted pure return<c_uint>]") !=
        std::string::npos);
  CHECK(text.find("[public extern(symbol=\"alloc_buf\") effects(heap_alloc)") != std::string::npos);
  CHECK(text.find("[public extern(symbol=\"trans_alloc\") effects(heap_alloc)") !=
        std::string::npos);
  CHECK(text.find("[public extern(symbol=\"global_bump\") effects(global_write)") !=
        std::string::npos);
  CHECK(text.find("[public extern(symbol=\"trans_global\") effects(global_write)") !=
        std::string::npos);
  CHECK(text.find("[public extern(symbol=\"print_msg\") effects(io_out)") != std::string::npos);
  CHECK(text.find("[public extern(symbol=\"err_msg\") effects(io_err)") != std::string::npos);
  CHECK(text.find("[public extern(symbol=\"write_file_byte\") effects(file_read, file_write)") !=
        std::string::npos);
  CHECK(text.find("[public extern(symbol=\"net_open_sock\") effects(net_io)") != std::string::npos);
  CHECK(text.find("[public extern(symbol=\"indirect_call\") effects(ffi)") != std::string::npos);
  CHECK(text.find("[public extern(symbol=\"inline_asm_op\") effects(ffi)") != std::string::npos);
  CHECK(text.find("[public extern(symbol=\"opaque_ext\") effects(ffi)") != std::string::npos);
}

TEST_CASE("bindgen: --verify-effects accepts sound policies and rejects false pure or narrow "
          "effect claims") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string okOut = scratch("effects_verify_ok.prime");
  REQUIRE_MESSAGE(
      bind(FixtureDir + "effects",
           "effects.h",
           " --namespace fx --source effects.c --verify-effects --pure pure_add --pure pure_crc32 "
           "--effects alloc_buf:heap_alloc --effects trans_alloc:heap_alloc",
           okOut) == 0,
      readFile(okOut + ".err"));

  const std::string badAlloc = scratch("effects_verify_bad_alloc.prime");
  CHECK(bind(FixtureDir + "effects",
             "effects.h",
             " --namespace fx --source effects.c --verify-effects --pure trans_alloc",
             badAlloc) != 0);
  CHECK(readFile(badAlloc + ".err").find("heap_alloc") != std::string::npos);

  const std::string badGlobal = scratch("effects_verify_bad_global.prime");
  CHECK(bind(FixtureDir + "effects",
             "effects.h",
             " --namespace fx --source effects.c --verify-effects --pure trans_global",
             badGlobal) != 0);
  CHECK(readFile(badGlobal + ".err").find("global_write") != std::string::npos);

  const std::string badOpaque = scratch("effects_verify_bad_opaque.prime");
  CHECK(bind(FixtureDir + "effects",
             "effects.h",
             " --namespace fx --source effects.c --verify-effects --pure opaque_ext",
             badOpaque) != 0);
  CHECK(readFile(badOpaque + ".err").find("ffi") != std::string::npos);

  const std::string badNarrow = scratch("effects_verify_bad_narrow.prime");
  CHECK(bind(FixtureDir + "effects",
             "effects.h",
             " --namespace fx --source effects.c --verify-effects --effects trans_alloc:io_out",
             badNarrow) != 0);
  CHECK(readFile(badNarrow + ".err").find("heap_alloc") != std::string::npos);
}

TEST_CASE("bindgen: header extraction and --infer-effects handle paths with spaces, quotes, and "
          "shell metacharacters") {
  if (!bindgenBuilt()) {
    return;
  }
  const std::string trickyName = "fx dir 'q' \"dq\" $HOME;true";
  const std::string dir = scratch(trickyName);
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::string header = dir + "/sample.h";
  const std::string source = dir + "/sample.c";
  std::ofstream(header) << "int add_vals(int a, int b);\n";
  std::ofstream(source) << "#include \"sample.h\"\nint add_vals(int a, int b) { return a + b; }\n";
  const std::string out = dir + "/out.prime";
  REQUIRE_MESSAGE(run("cd " + quoted(dir) + " && " + quoted(Primec) + " bind sample.h" +
                      " --namespace fx --source sample.c --infer-effects -o " + quoted(out) +
                      " 2> " + quoted(out + ".err")) == 0,
                  readFile(out + ".err"));
  const std::string text = readFile(out);
  CHECK_MESSAGE(text.find("[public extern(symbol=\"add_vals\") trusted pure return<c_int>]") !=
                    std::string::npos,
                text);
}

TEST_SUITE_END();
