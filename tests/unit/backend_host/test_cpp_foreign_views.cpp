#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.cpp_foreign_views");

// Views of C++-owned memory (docs/architecture/FfiPlan.md, Phase 4): a method of a `layout(cpp_opaque)` class that
// returns a `std::string_view` or a `std::span<const unsigned char>` returns a `StringView` or a `ReadSlice<u8>` over the
// object's own bytes. The borrow rules tie the view to the handle at compile time, and the handle's destroy releases the
// regions of its views, so a view that escaped the rules faults by name.

namespace {
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("cpp_foreign_views");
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

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

std::string fixture(const std::string &name) {
  return SourceDir + "/tests/fixtures/foreign_calls/" + name;
}

// Writes a program next to a copy of the C++ header, and returns its path.
std::string writeProgram(const std::string &name, const std::string &text) {
  const std::string path = scratch(name + ".prime");
  std::ofstream(path) << text;
  std::filesystem::copy_file(fixture("cpp_lib.h"),
                             std::filesystem::path(path).parent_path() / "cpp_lib.h",
                             std::filesystem::copy_options::overwrite_existing);
  return path;
}

// The class declaration of cpp_views.prime: everything before the first function.
std::string declaration() {
  const std::string text = readFile(fixture("cpp_views.prime"));
  const size_t end = text.find("// The bytes of");
  REQUIRE(end != std::string::npos);
  return text.substr(0, end);
}

struct Outcome {
  int status = 0;
  std::string output;
};

// Compiles (and, for optexe and native, runs) `source`; the VM runs it through its bridge.
Outcome execute(const std::string &kind, const std::string &source, const std::string &name) {
  const std::string out = scratch(name + "." + kind + ".out");
  Outcome outcome;
  if (kind == "vm") {
    outcome.status = run("PRIMEC_VM_BRIDGE_DIR=" + quoted(scratch("vm_bridge_cache")) + " " + quoted(Primec) +
                         " --emit=vm " + quoted(source) + " > " + quoted(out) + " 2>&1");
  } else {
    const std::string program = scratch(name + "." + kind);
    const int built = run(quoted(Primec) + " --emit=" + kind + " " + quoted(source) + " -o " + quoted(program) +
                          " > " + quoted(out) + " 2>&1");
    if (built != 0) {
      outcome.status = built;
      outcome.output = readFile(out);
      return outcome;
    }
    outcome.status = run(quoted(program) + " > " + quoted(out) + " 2>&1");
  }
  outcome.output = readFile(out);
  return outcome;
}

bool nativeRuns() {
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  return true;
#else
  return false;
#endif
}
} // namespace

TEST_CASE("a method returns a StringView and a ReadSlice<u8> over the C++ object's memory on every backend") {
  for (const char *kind : {"vm", "optexe", "native"}) {
    CAPTURE(std::string(kind));
    if (std::string(kind) == "native" && !nativeRuns()) {
      continue;
    }
    const Outcome outcome = execute(kind, fixture("cpp_views.prime"), "views");
    CHECK_MESSAGE(outcome.status == 0, outcome.output);
  }
}

TEST_CASE("optcpp reads a returned view straight from the C++ object through one ps_cpp_view helper") {
  const std::string source = scratch("cpp_views_optcpp.cpp");
  const std::string log = scratch("cpp_views_optcpp.log");
  REQUIRE(run(quoted(Primec) + " --emit=optcpp " + quoted(fixture("cpp_views.prime")) + " -o " + quoted(source) +
              " > " + quoted(log) + " 2>&1") == 0);
  const std::string text = readFile(source);
  const size_t helper = text.find("void *ps_cpp_view(");
  REQUIRE(helper != std::string::npos);
  CHECK(text.find("void *ps_cpp_view(", helper + 1) == std::string::npos);
  CHECK(text.find("ps_cpp_view(static_cast<const cpplib::Counter *>(") != std::string::npos);
  CHECK(text.find("->name()") != std::string::npos);
  CHECK(text.find("->nameBytes()") != std::string::npos);
  // A call that cannot throw is a direct call: no try helper for a program of views only.
  CHECK(text.find("ps_cpp_text") == std::string::npos);
}

TEST_CASE("a view cannot be used after its handle is moved or passed on") {
  const std::string source = writeProgram("views_moved", declaration() + R"(
[unsafe, effects(ffi, heap_alloc), return<int>]
use([/cpplib/Counter mut] counter) {
  [StringView] name{counter.name()}
  [/cpplib/Counter mut] other{move(counter)}
  return(name.count())
}

[unsafe, effects(ffi, heap_alloc), return<int>]
main() {
  return(0)
}
)");
  const Outcome outcome = execute("vm", source, "views_moved");
  CHECK(outcome.status != 0);
  CHECK_MESSAGE(outcome.output.find("borrowed binding: counter (root: counter, sink: name)") != std::string::npos,
                outcome.output);
}

TEST_CASE("a view cannot be stored in an outer binding that outlives its handle") {
  const std::string source = writeProgram("views_outer", declaration() + R"(
[unsafe, effects(ffi, heap_alloc), return<int>]
main() {
  [StringView mut] outer{"x"}
  [auto] made{/cpplib/Counter/create(10)}
  pick(made) {
    ok(counter) {
      [/cpplib/Counter mut] owned{move(counter)}
      assign(outer, owned.name())
    }
    error(err) { return(8) }
  }
  return(outer.count())
}
)");
  const Outcome outcome = execute("vm", source, "views_outer");
  CHECK(outcome.status != 0);
  CHECK_MESSAGE(outcome.output.find("slice escapes via outer binding outer (root: owned)") != std::string::npos,
                outcome.output);
}

TEST_CASE("a view of a pick-bound handle cannot reach an outer binding or be returned") {
  const std::string outer = writeProgram("views_pick_outer", declaration() + R"(
[unsafe, effects(ffi, heap_alloc), return<int>]
main() {
  [StringView mut] outer{"x"}
  [auto] made{/cpplib/Counter/create(10)}
  pick(made) {
    ok(counter) { assign(outer, counter.name()) }
    error(err) { return(8) }
  }
  return(outer.count())
}
)");
  const Outcome escaped = execute("vm", outer, "views_pick_outer");
  CHECK(escaped.status != 0);
  CHECK_MESSAGE(escaped.output.find("slice escapes via outer binding outer (root: counter)") != std::string::npos,
                escaped.output);

  const std::string returned = writeProgram("views_pick_return", declaration() + R"(
[unsafe, effects(ffi, heap_alloc), return<StringView>]
leak() {
  [auto] made{/cpplib/Counter/create(10)}
  pick(made) {
    ok(counter) { return(counter.name()) }
    error(err) { return("") }
  }
  return("")
}

[unsafe, effects(ffi, heap_alloc), return<int>]
main() {
  return(leak().count())
}
)");
  const Outcome leaked = execute("vm", returned, "views_pick_return");
  CHECK(leaked.status != 0);
  CHECK_MESSAGE(leaked.output.find("slice escapes via return (root: counter)") != std::string::npos, leaked.output);
}

TEST_CASE("a view of a local handle cannot be returned") {
  const std::string source = writeProgram("views_return", declaration() + R"(
[unsafe, effects(ffi, heap_alloc), return<StringView>]
leak() {
  [auto] made{/cpplib/Counter/create(10)}
  pick(made) {
    ok(counter) {
      [/cpplib/Counter mut] owned{move(counter)}
      return(owned.name())
    }
    error(err) { return("") }
  }
  return("")
}

[unsafe, effects(ffi, heap_alloc), return<int>]
main() {
  return(leak().count())
}
)");
  const Outcome outcome = execute("vm", source, "views_return");
  CHECK(outcome.status != 0);
  CHECK_MESSAGE(outcome.output.find("slice escapes via return (root: owned)") != std::string::npos, outcome.output);
}

TEST_CASE("a view of a handle that is passed on is the borrow of the argument") {
  // A function that returns the view of its parameter lends the caller's handle: the view dies with it.
  const std::string source = writeProgram("views_lend", declaration() + R"(
[unsafe, effects(ffi, heap_alloc), return<StringView>]
name_of([/cpplib/Counter] counter) {
  return(counter.name())
}

[unsafe, effects(ffi, heap_alloc), return<int>]
main() {
  [auto] made{/cpplib/Counter/create(10)}
  pick(made) {
    ok(counter) {
      [/cpplib/Counter mut] owned{move(counter)}
      [StringView] name{name_of(owned)}
      [/cpplib/Counter mut] other{move(owned)}
      return(name.count())
    }
    error(err) { return(8) }
  }
  return(0)
}
)");
  const Outcome outcome = execute("vm", source, "views_lend");
  CHECK(outcome.status != 0);
  CHECK_MESSAGE(outcome.output.find("borrowed binding: owned (root: owned, sink: name)") != std::string::npos,
                outcome.output);
}

TEST_CASE("a view that got past the borrow rules faults by name once its handle is destroyed") {
  // The address is kept in a Pointer<u8>, which the checker does not follow; the destroy of the handle released the region.
  const std::string source = writeProgram("views_released", declaration() + R"(
[unsafe, effects(ffi, heap_alloc, io_out), return<int>]
main() {
  [StringView mut] outer{"x"}
  [auto] made{/cpplib/Counter/create(10)}
  pick(made) {
    ok(counter) {
      [/cpplib/Counter mut] owned{move(counter)}
      [Pointer<u8> mut] kept{owned.name().data}
      assign(outer, StringView{[data] kept, [fieldLength] 12i32})
      print_line(outer.byteAt(0i32))
    }
    error(err) { return(8) }
  }
  print_line(outer.byteAt(0i32))
  return(0)
}
)");
  for (const char *kind : {"vm", "optexe", "native"}) {
    CAPTURE(std::string(kind));
    if (std::string(kind) == "native" && !nativeRuns()) {
      continue;
    }
    const Outcome outcome = execute(kind, source, "views_released");
    CHECK(outcome.status == 3);
    CHECK_MESSAGE(outcome.output == "99\nVM error: foreign byte region was released\n", outcome.output);
  }
}

TEST_CASE("a view of a C++ object is read-only and its length counts in i32") {
  // The registration host: more than 2^31 - 1 bytes is a fault by name on every backend.
  const std::string source = writeProgram("views_too_large", R"(
import /std/ffi/*

[unsafe, effects(ffi, io_out), return<int>]
main() {
  [RawPointer<c_void>] owner{RawPointer<c_void>{[address] 4096u64}}
  [RawPointer<c_void>] base{RawPointer<c_void>{[address] 8192u64}}
  [StringView] view{foreignStringView(owner, base, 4294967296u64)}
  print_line(view.count())
  return(0)
}
)");
  for (const char *kind : {"vm", "optexe", "native"}) {
    CAPTURE(std::string(kind));
    if (std::string(kind) == "native" && !nativeRuns()) {
      continue;
    }
    const Outcome outcome = execute(kind, source, "views_too_large");
    CHECK(outcome.status == 3);
    CHECK_MESSAGE(outcome.output.find("VM error: foreign byte region is too large") != std::string::npos,
                  outcome.output);
  }
}
