#include "third_party/doctest.h"

#include "primec/frontend/SemanticProduct.h"

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.struct_methods");

// Method calls inside the methods of a generic struct run in the specialization's own namespace; the receiver's type
// is still found where it is declared (docs/spec/language-core.md, Helper overloading).

TEST_CASE("a method named like a collection helper resolves on a receiver in a generic struct's method") {
  const std::string source = R"(
import /std/collections/*

[struct]
Cell() {
  [i32 mut] n{5i32}

  [mut effects(none)]
  clear() {
    this.n = 0i32
  }
}

[struct]
Holder<T>() {
  [vector<i32> mut] items{vector<i32>()}
  [Cell mut] own{Cell{}}

  [mut effects(none)]
  wipeParam([Reference<Cell>] cell) {
    cell.clear()
  }

  [mut effects(none)]
  wipeValue([Cell mut] cell) {
    cell.clear()
  }

  [mut effects(none)]
  wipeLocal() {
    [Cell mut] mine{Cell{}}
    mine.clear()
  }

  [mut effects(heap_alloc)]
  wipeField() {
    this.items.clear()
    this.own.clear()
  }
}

[return<int> effects(heap_alloc)]
main() {
  [Holder<i32> mut] holder{Holder<i32>{}}
  [Cell mut] cell{Cell{}}
  holder.wipeParam(cell)
  holder.wipeValue(cell)
  holder.wipeLocal()
  holder.wipeField()
  return(cell.n)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a method named like a collection helper resolves in a generic struct of an imported namespace") {
  const std::string source = R"(
import /std/collections/*

namespace lib {
  [public struct]
  Cell() {
    [public i32 mut] n{5i32}

    [public mut]
    clear() {
      this.n = 0i32
    }
  }

  [public struct]
  Holder<T>() {
    [public mut]
    wipeParam([Reference<Cell>] cell) {
      cell.clear()
    }
  }
}

import /lib/*

[return<int>]
main() {
  [Holder<i32> mut] holder{Holder<i32>{}}
  [Cell mut] cell{Cell{}}
  holder.wipeParam(cell)
  return(cell.n)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("an unknown method on a reference parameter of a generic struct's method is still rejected") {
  const std::string source = R"(
import /std/collections/*

[struct]
Cell() {
  [i32 mut] n{5i32}

  [mut]
  wipe() {
    this.n = 0i32
  }
}

[struct]
Holder<T>() {
  [mut]
  wipeParam([Reference<Cell>] cell) {
    cell.clear()
  }
}

[return<int>]
main() {
  [Holder<i32> mut] holder{Holder<i32>{}}
  [Cell mut] cell{Cell{}}
  holder.wipeParam(cell)
  return(cell.n)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("clear") != std::string::npos, error);
}

TEST_CASE("same-arity struct method overloads resolve by a literal, a local, a parameter and a call") {
  const std::string source = R"(
import /std/collections/*

[struct]
Tag() {
  [i32] n{0i32}
}

[struct]
Box() {
  [return<int>]
  add([string] label, [Tag] tag) {
    return(1i32)
  }

  [return<int>]
  add([string] label, [i32] count) {
    return(2i32)
  }
}

[struct]
Holder<T>() {
  [T mut] total{}

  [mut]
  on([Tag] tag, [i32] weight) {
  }

  [mut]
  on([Box] box, [i32] weight) {
  }
}

[return<Tag>]
make_tag() {
  return(Tag{})
}

[return<int>]
add_tag([Box] box, [Tag] tag) {
  return(box.add("a", tag))
}

[return<int>]
main() {
  [Box] box{Box{}}
  [Tag] tag{Tag{}}
  [Holder<i32> mut] holder{Holder<i32>{}}
  holder.on(tag, 1i32)
  holder.on(box, 2i32)
  return(box.add("a", 3i32) + box.add("a", tag) + box.add("a", make_tag()) + add_tag(box, tag))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a struct method call that fits no overload, or more than one, is rejected") {
  const std::string common = R"(
import /std/collections/*

[struct]
Tag() {
  [i32] n{0i32}
}

[struct]
Box() {
  [return<int>]
  add([string] label, [Tag] tag) {
    return(1i32)
  }

  [return<int>]
  add([string] label, [i32] count) {
    return(2i32)
  }
}

[return<auto>]
unknown_type() {
  return(3i32)
}
)";
  std::string error;
  const std::string noViable = common + R"(
[return<int>]
main() {
  [Box] box{Box{}}
  return(box.add("a", 2.5f32))
}
)";
  CHECK_FALSE(validateProgram(noViable, "/main", error));
  CHECK_MESSAGE(error.find("no viable overload for /Box/add") != std::string::npos, error);
  CHECK_MESSAGE(error.find("expected Tag got f32") != std::string::npos, error);
  const std::string ambiguous = common + R"(
[return<int>]
main() {
  [Box] box{Box{}}
  return(box.add("a", unknown_type()))
}
)";
  CHECK_FALSE(validateProgram(ambiguous, "/main", error));
  CHECK_MESSAGE(error.find("ambiguous call to /Box/add") != std::string::npos, error);
}

TEST_CASE("an argument that is not the generic struct of a parameter infers no template argument") {
  const std::string source = R"(
import /std/collections/*

[struct]
Holder<S>() {
  [S mut] state{}
}

[struct]
Other() {
  [i32] n{0i32}
}

[return<int>]
size_of_holder<S>([Holder<S>] holder) {
  return(1i32)
}

[return<int>]
main() {
  [Other] other{Other{}}
  return(size_of_holder(other))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("unable to infer implicit template arguments for /size_of_holder") != std::string::npos,
                error);
}

TEST_CASE("a generic struct parameter infers its template arguments from a specialization") {
  const std::string source = R"(
import /std/collections/*

[struct]
Holder<S>() {
  [S mut] state{}
}

[return<S>]
state_of<S>([Holder<S>] holder) {
  return(holder.state)
}

[return<int>]
main() {
  [Holder<i32>] holder{Holder<i32>{}}
  return(state_of(holder))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a struct method is not found for a call on a vector field that has no such method") {
  // `size` is a method of `Bag`, not of the `vector` in its field: the call is on the field's type.
  const std::string source = R"(
import /std/collections/vector/*

[struct]
Bag() {
  [vector<i32> mut] nodes{vector<i32>{}}

  [return<i32>]
  size() {
    return(7i32)
  }

  [return<i32>]
  total() {
    return(this.nodes.size())
  }
}

[return<int>]
main() {
  [Bag mut] bag{Bag{}}
  return(bag.total())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("unknown method") != std::string::npos);
}

TEST_CASE("a dereferenced Vector struct pointer passes to the typed vector helper") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [Vector<i32> mut] values{vector<i32>()}
  [Pointer<Vector<i32>>] p{location(values)}
  return(/std/collections/vector/vectorCount<i32>(dereference(p)))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a dereferenced pointer to another struct is rejected by the typed vector helper") {
  const std::string source = R"(
import /std/collections/*

[struct]
Other() {
  [i32] size{0i32}
}

[effects(heap_alloc), return<int>]
main() {
  [Other mut] other{Other{}}
  [Pointer<Other>] p{location(other)}
  return(/std/collections/vector/vectorCount<i32>(dereference(p)))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("argument type mismatch for") != std::string::npos, error);
}

// An overload on a template instance with an unbound argument beats a bare template parameter in the same position,
// whichever is declared first (docs/spec/language-core.md, Helper overloading). The two return different types so a
// wrong pick fails to bind.

TEST_CASE("an overload on a generic struct beats a bare template parameter declared after it") {
  const std::string source = R"(
[struct]
App<S>() {
  [S mut] state{}
}

[return<i32>]
mode<S>([App<S>] h) {
  return(1i32)
}

[return<bool>]
mode<H>([H] h) {
  return(false)
}

[return<int>]
main() {
  [App<i32>] app{App<i32>{3i32}}
  [i32] picked{mode(app)}
  [bool] other{mode(5i32)}
  return(picked)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("an overload on a generic struct beats a bare template parameter declared before it") {
  const std::string source = R"(
[struct]
App<S>() {
  [S mut] state{}
}

[return<bool>]
mode<H>([H] h) {
  return(false)
}

[return<i32>]
mode<S>([App<S>] h) {
  return(1i32)
}

[return<int>]
main() {
  [App<i32>] app{App<i32>{3i32}}
  [i32] picked{mode(app)}
  [bool] other{mode(5i32)}
  return(picked)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("overloads that are each more specific in a different position are ambiguous") {
  const std::string source = R"(
[struct]
App<S>() {
  [S mut] state{}
}

[return<i32>]
pick<S>([App<S>] h, [S] value) {
  return(1i32)
}

[return<i32>]
pick<H>([H] h, [i32] value) {
  return(2i32)
}

[return<int>]
main() {
  [App<i32>] app{App<i32>{3i32}}
  return(pick(app, 4i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("ambiguous call to /pick") != std::string::npos, error);
}

// A `Reference` argument fits an overload parameter declared as the same `Reference<T>` (a path and a bare name of one
// struct match inside the arguments) and one declared as its referent `T` (docs/spec/language-core.md, Helper
// overloading).

TEST_CASE("a Reference parameter passed to a generic overload matches a Reference parameter") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

namespace lib {
  [struct]
  Response() {
    [public i32 mut] status{200i32}
  }

  [return<i32>]
  mode<H>([H] h, [Reference<Response> mut] out) {
    return(0i32)
  }

  [return<i32>]
  mode<S>([Box<S>] h, [Reference<Response> mut] out) {
    return(1i32)
  }

  [return<i32>]
  run<H>([H] h, [Reference<Response> mut] out) {
    return(/lib/mode(h, out))
  }
}

[return<int>]
main() {
  [/lib/Response mut] v{/lib/Response{}}
  [Box<i32>] b{Box<i32>{3i32}}
  return(/lib/run(b, location(v)))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a ref-captured variable passed to a generic overload matches a value parameter") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h, [i32] n) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h, [i32] n) {
  return(1i32)
}

[return<int>]
main() {
  [i32 mut] n{5i32}
  [Box<i32>] b{Box<i32>{3i32}}
  [auto] f{[ref n]([Box<i32>] h) { return(/mode(h, n)) }}
  return(f(b))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a Reference argument does not match a parameter of another type") {
  const std::string source = R"(
[return<i32>]
pick([bool] flag) {
  return(1i32)
}

[return<i32>]
pick([string] text) {
  return(2i32)
}

[return<int>]
main() {
  [i32 mut] n{5i32}
  [Reference<i32>] r{location(n)}
  return(pick(r))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("no viable overload for /pick") != std::string::npos, error);
}

// An unqualified call of an overloaded generic helper resolves from a method of a generic struct, from a namespace and
// from a lambda, as the qualified call does (docs/spec/language-core.md, Helper overloading).

TEST_CASE("an unqualified generic overload call resolves in a struct method") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

[struct]
Wrap<N>() {
  [public N mut] next

  [return<i32>]
  ask() {
    return(mode(this.next))
  }
}

[return<int>]
main() {
  [Wrap<Box<i32>> mut] w{Wrap<Box<i32>>{Box<i32>{3i32}}}
  return(w.ask())
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("an unqualified generic overload call resolves in a namespace") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

namespace lib {
  [return<i32>]
  ask([Box<i32>] b) {
    return(mode(b))
  }
}

[return<int>]
main() {
  return(/lib/ask(Box<i32>{3i32}))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("an unqualified generic overload call resolves in a lambda") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

[return<int>]
main() {
  [Box<i32>] b{Box<i32>{3i32}}
  f{[b]([i32] k) { return(mode(b)) }}
  return(f(1i32))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a generic struct parameter infers its template arguments through a Reference argument") {
  const std::string source = R"(
import /std/collections/*

[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(h.state + 1i32)
}

[return<i32>]
mode([i32] n) {
  return(n + 100i32)
}

[return<i32>]
via_param([Reference<Box<i32>>] r) {
  return(mode(r))
}

[return<int>]
main() {
  [Box<i32> mut] b{Box<i32>{3i32}}
  [Reference<Box<i32>>] r{location(b)}
  f{[ref b]([i32] k) { return(k + mode(b)) }}
  return(mode(r) + via_param(location(b)) + f(10i32) + mode(7i32))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a Reference to a struct that is not the generic struct of a parameter infers nothing") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[struct]
Other() {
  [i32 mut] n{0i32}
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

[return<int>]
main() {
  [Other mut] other{Other{}}
  [Reference<Other>] r{location(other)}
  return(mode(r))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("unable to infer implicit template arguments for /mode") !=
                    std::string::npos,
                error);
}

TEST_CASE("a private method of Vector resolves on a Vector parameter inside the vector module") {
  const std::string source = R"(
import /std/collections/*

namespace std {
  namespace collections {
    namespace vector {
      [public return<bool> effects(none)]
      ownsStorageProbe([Vector<i32>] values) {
        return(values.owns_storage())
      }
    }
  }
}

[effects(io_out heap_alloc), return<int>]
main() {
  [Vector<i32> mut] items{vector<i32>()}
  print_line(/std/collections/vector/ownsStorageProbe(items))
  return(0i32)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a private method of Vector is refused outside the vector module") {
  const std::string source = R"(
import /std/collections/*

[effects(io_out heap_alloc), return<int>]
main() {
  [Vector<i32> mut] items{vector<i32>()}
  print_line(items.owns_storage())
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("private") != std::string::npos, error);
}

TEST_CASE("a struct method named ok resolves to the struct, not to Result.ok") {
  const std::string source = R"(
[struct]
Probe() {
  [i32 mut] code{0}

  [bool effects(none)]
  ok() {
    return(this.code == 0)
  }
}

[struct]
Holder() {
  [Probe mut] probe{Probe{}}
  [i64] padding{7}
  [string] label{"holder"}
}

[Probe effects(none)]
make_probe([i32] code) {
  [Probe mut] probe{Probe{}}
  probe.code = code
  return(probe)
}

[int effects(none)]
main() {
  [Probe] failed{make_probe(1)}
  if(failed.ok()) { return(1) }
  [Probe] passed{make_probe(0)}
  if(!passed.ok()) { return(2) }
  [Probe mut] local{Probe{}}
  local.code = 3
  if(local.ok()) { return(3) }
  [Holder mut] holder{Holder{}}
  holder.probe.code = 4
  if(holder.probe.ok()) { return(4) }
  if(make_probe(5).ok()) { return(5) }
  return(0)
}
)";
  const std::filesystem::path tempPath = makeTempSemanticSourcePath();
  {
    std::ofstream file(tempPath);
    REQUIRE(file.good());
    file << source;
  }
  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  options.emitKind = "vm";
  options.defaultEffects = {"io_out", "io_err"};
  options.entryDefaultEffects = {"io_out", "io_err"};
  options.dumpStage = "semantic_product";
  applySemanticsCompilePipelineSemanticProductIntentForTesting(
      options, SemanticsCompilePipelineSemanticProductIntentForTesting::Require);
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);
  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  std::string error;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error, nullptr);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  REQUIRE_MESSAGE(ok, error);
  REQUIRE(output.hasSemanticProgram);
  // The receivers: two locals initialized from a call, a local, a field and a call.
  int okCalls = 0;
  for (const auto *entry : primec::semanticProgramMethodCallTargetView(output.semanticProgram)) {
    if (entry == nullptr || entry->scopePath != "/main" || entry->methodName != "ok") {
      continue;
    }
    ++okCalls;
    CHECK(primec::semanticProgramMethodCallTargetResolvedPath(output.semanticProgram, *entry) ==
          "/Probe/ok");
  }
  CHECK(okCalls == 5);
}

TEST_SUITE_END();
