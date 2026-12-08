#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.type_resolution_return_solver");

TEST_CASE("graph type resolver infers acyclic helper return kinds") {
  const std::string source = R"(
[return<auto>]
leaf() {
  return(1i32)
}

[return<auto>]
wrap() {
  return(leaf())
}

[return<i32>]
main() {
  return(wrap())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver reports self-recursive return inference cycles explicitly") {
  const std::string source = R"(
[return<auto>]
main() {
  return(main())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error == "return type inference cycle requires explicit annotation on /main");
}

TEST_CASE("graph type resolver reports mutual recursion cycle members in deterministic order") {
  const std::string source = R"(
[return<auto>]
alpha() {
  return(beta())
}

[return<auto>]
beta() {
  return(alpha())
}

[return<i32>]
main() {
  return(alpha())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error == "return type inference cycle requires explicit annotations on /alpha, /beta");
}

TEST_CASE("graph type resolver preserves unresolved acyclic diagnostic") {
  const std::string source = R"(
[return<auto>]
main() {
  [i32] value{1i32}
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("unable to infer return type on /main") != std::string::npos);
}

TEST_CASE("graph type resolver preserves conflicting return diagnostic") {
  const std::string source = R"(
[return<auto>]
main() {
  if(true,
    then(){ return(1i32) },
    else(){ return(1.5f) })
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("conflicting return types on /main") != std::string::npos);
}

TEST_CASE("graph type resolver preserves conflicting collection template return diagnostic") {
  const std::string source = R"(
[return<auto>]
pick([bool] cond) {
  if(cond,
    then(){ return(map<i32, i32>(1i32, 2i32)) },
    else(){ return(map<i32, bool>(1i32, true)) })
}

[return<i32>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("conflicting return types on /pick") != std::string::npos);
}

TEST_CASE("graph type resolver infers direct-call auto binding from struct-return helper") {
  const std::string source = R"(
[struct]
Pair() {
  [i32] value{7i32}
}

[return<Pair>]
makePair() {
  return(Pair{})
}

[return<i32>]
main() {
  [auto] pair{makePair()}
  return(pair.value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers direct-call auto binding from auto map-return helper") {
  const std::string source = R"(
[return<auto>]
makeValues() {
  return(map<i32, i32>(1i32, 7i32, 2i32, 11i32))
}

[return<i32>]
main() {
  [auto] values{makeValues()}
  return(at_unsafe(values, 2i32))
}
  )";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers direct-call auto binding from imported map-return helper") {
  const std::string source = R"(
import /std/collections/*

[return<auto>]
makeValues() {
  return(map<i32, i32>(1i32, 7i32, 2i32, 11i32))
}

[return<i32>]
main() {
  [auto] values{makeValues()}
  return(at_unsafe(values, 2i32))
}
  )";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers direct-call auto binding from collection-return helper") {
  const std::string source = R"(
[return<array<i32>>]
makeValues() {
  return(array<i32>(1i32, 2i32, 3i32))
}

[return<i32>]
main() {
  [auto] values{makeValues()}
  return(count(values))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers block-valued auto binding from helper-returned struct") {
  const std::string source = R"(
[struct]
Pair() {
  [i32] value{7i32}
}

[return<Pair>]
makePair() {
  return(Pair{})
}

[return<i32>]
main() {
  [auto] pair{
    block {
      return(makePair())
    }
  }
  return(pair.value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers control-flow auto binding from helper-returned collection") {
  const std::string source = R"(
[return<array<i32>>]
valuesA() {
  return(array<i32>(1i32, 2i32))
}

[return<array<i32>>]
valuesB() {
  return(array<i32>(3i32, 4i32, 5i32))
}

[return<i32>]
main() {
  [auto] values{
    if(true,
      then(){ return(valuesA()) },
      else(){ return(valuesB()) })
  }
  return(count(values))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers if-join return from branch-local auto collection values") {
  const std::string source = R"(
[return<array<i32>>]
valuesA() {
  return(array<i32>(1i32, 2i32))
}

[return<array<i32>>]
valuesB() {
  return(array<i32>(3i32, 4i32))
}

[return<auto>]
wrapValues() {
  return(if(true,
    then(){
      [auto] left{valuesA()}
      return(left)
    },
    else(){
      [auto] right{valuesB()}
      return(right)
    }))
}

[return<i32>]
main() {
  return(count(wrapValues()))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers omitted struct field envelope from block-valued helper") {
  const std::string source = R"(
[struct]
Vec3() {
  [i32] x{7i32}

  [return<i32>]
  getX() {
    return(this.x)
  }
}

[return<Vec3>]
makeCenter() {
  return(Vec3{})
}

[struct]
Sphere() {
  center{
    block {
      return(makeCenter())
    }
  }
}

[return<i32>]
main() {
  [Sphere] shape{Sphere{}}
  return(shape.center.getX())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers omitted struct field envelope from control-flow helper") {
  const std::string source = R"(
[struct]
Vec3() {
  [i32] x{7i32}

  [return<i32>]
  getX() {
    return(this.x)
  }
}

[return<Vec3>]
leftCenter() {
  return(Vec3{})
}

[return<Vec3>]
rightCenter() {
  return(Vec3{})
}

[struct]
Sphere() {
  center{
    if(true,
      then(){ return(leftCenter()) },
      else(){ return(rightCenter()) })
  }
}

[return<i32>]
main() {
  [Sphere] shape{Sphere{}}
  return(shape.center.getX())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver preserves ambiguous omitted struct field envelope diagnostic") {
  const std::string source = R"(
[struct]
Vec2() {
  [i32] x{1i32}
}

[struct]
Vec3() {
  [i32] x{2i32}
}

[struct]
Shape() {
  center{
    if(true,
      then(){ return(Vec2{}) },
      else(){ return(Vec3{}) })
  }
}

[return<i32>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("unresolved or ambiguous omitted struct field envelope: /Shape/center") !=
        std::string::npos);
}

TEST_CASE("graph type resolver answers collection receiver queries through shared return-binding inference") {
  const std::string source = R"(
[return<array<i32>>]
valuesA() {
  return(array<i32>(1i32, 2i32))
}

[return<array<i32>>]
valuesB() {
  return(array<i32>(3i32, 4i32))
}

[return<auto>]
wrapValues() {
  [auto] values{
    if(true,
      then(){ return(valuesA()) },
      else(){ return(valuesB()) })
  }
  return(values)
}

[return<i32>]
main() {
  return(count(wrapValues()))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver answers map receiver queries through shared type-text helper") {
  const std::string source = R"(
import /std/collections/*

[return<auto> effects(heap_alloc)]
selectValues() {
  if(true,
    then(){ return(/std/collections/map/map("left"raw_utf8, 4i32, "right"raw_utf8, 7i32)) },
    else(){ return(/std/collections/map/map<string, i32>("left"raw_utf8, 4i32, "right"raw_utf8, 7i32)) })
}

[return<i32> effects(heap_alloc)]
main() {
  return(plus(selectValues().count(), selectValues().at("left"raw_utf8)))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver infers map value return kinds through shared infer helper") {
  const std::string source = R"(
import /std/collections/*

[return<auto> effects(heap_alloc)]
selectValues() {
  if(true,
    then(){ return(/std/collections/map/map("left"raw_utf8, 4i32, "right"raw_utf8, 7i32)) },
    else(){ return(/std/collections/map/map<string, i32>("left"raw_utf8, 4i32, "right"raw_utf8, 7i32)) })
}

[return<auto> effects(heap_alloc)]
pickLeft() {
  return(selectValues().at("left"raw_utf8))
}

[return<i32> effects(heap_alloc)]
main() {
  return(pickLeft())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("graph type resolver shares borrowed indexed collection plumbing for soa auto returns") {
  const std::string source = R"(
import /std/collections/*

Particle() {
  [i32] x{1i32}
}

[return<auto>]
scoreRefs([args<Reference<soa<Particle>>>] values) {
  return(count(to_aos(dereference(values[0i32]))))
}

[return<i32>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("default semantics path carries grounded mutual recursion") {
  const std::string source = R"(
[return<auto>]
alpha([bool] done{false}) {
  if(done,
    then(){ return(1i32) },
    else(){ return(beta(true)) })
}

[return<auto>]
beta([bool] done{false}) {
  if(done,
    then(){ return(1i32) },
    else(){ return(alpha(true)) })
}

[return<i32>]
main() {
  return(alpha())
}
)";

  std::string defaultError;
  CHECK(validateProgram(source, "/main", defaultError));
  CHECK(defaultError.empty());
}

// A method that leaves its result type out and ends in a void call on a field reads the field through its implicit
// `this`: `this.jobs.close()` is the Channel's void `close`, not the file helper of that name, so the method's result
// is void in the semantic product (the lowerer stopped with an internal error on `Result<FileError>`).
TEST_CASE("an omitted result of a method ending in a void field method call is void") {
  const std::string source = R"(
import /std/sync/*

[struct]
Queue() {
  [Channel<i32>] jobs{Channel<i32>{[capacity] 4}}
  [i32 mut] closes{0}

  [mut effects(channel)]
  close() {
    this.jobs.close()
    this.closes = this.closes + 1
  }

  [effects(channel)]
  shut() {
    this.jobs.close()
  }
}

[int effects(heap_alloc, channel)]
main() {
  [Queue mut] queue{Queue{}}
  queue.shut()
  queue.close()
  return(3)
}
)";
  const std::filesystem::path path = makeTempSemanticSourcePath();
  {
    std::ofstream file(path);
    file << source;
  }
  primec::Options options;
  options.inputPath = path.string();
  options.entryPath = "/main";
  options.emitKind = "vm";
  options.dumpStage = "semantic_product";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);
  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  std::string error;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error, nullptr);
  std::error_code ec;
  std::filesystem::remove(path, ec);
  REQUIRE_MESSAGE(ok, error);
  CHECK(output.dumpOutput.find(
            "definition_path=\"/Queue/shut\" return_kind=\"void\" struct_path=\"\" "
            "binding_type_text=\"void\"") != std::string::npos);
  // A void method that ends in an assignment through `this` stays void, not the assigned type.
  CHECK(output.dumpOutput.find(
            "definition_path=\"/Queue/close\" return_kind=\"void\" struct_path=\"\" "
            "binding_type_text=\"void\"") != std::string::npos);
  CHECK(output.dumpOutput.find("Result<FileError>") == std::string::npos);
}

// A method whose omitted result cannot be inferred is a diagnostic, not an internal error.
TEST_CASE("an omitted method result that cannot be inferred is a diagnostic") {
  const std::string source = R"(
[struct]
Counter() {
  [i32 mut] value{0i32}

  spin() {
    return(this.spin())
  }
}

[return<int>]
main() {
  [Counter] counter{Counter{}}
  counter.spin()
  return(3i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error == "return type inference cycle requires explicit annotation on /Counter/spin");
}

namespace {

// A program whose `measure` reads `top.items[i7].items[i6]...items[i0].words` through `depth` nested vector fields, the
// receiver shape that made each extra level cost several times the previous one. `leafUse` is the statement that uses the
// innermost element.
std::string nestedItemChainSource(int depth, const std::string &leafUse) {
  std::string source = "import /std/collections/*\n\n[struct]\nLeaf() {\n  [i32] words{0}\n}\n";
  std::string inner = "Leaf";
  for (int level = 0; level < depth; ++level) {
    const std::string name = "Level" + std::to_string(level);
    source += "\n[struct]\n" + name + "() {\n  [vector<" + inner + ">] items{vector<" + inner +
              ">{}}\n}\n";
    inner = name;
  }
  source += "\n[i32 effects(heap_alloc)]\nmeasure([" + inner + "] top) {\n  [i32 mut] total{0}\n";
  std::string receiver = "top";
  std::string indent = "  ";
  for (int level = depth - 1; level >= 0; --level) {
    const std::string index = "i" + std::to_string(level);
    source += indent + "for([i32 mut] " + index + "{0}; " + index + " < " + receiver +
              ".items.count(); ++" + index + ") {\n";
    receiver += ".items[" + index + "]";
    indent += "  ";
  }
  std::string use = leafUse;
  for (size_t at = use.find("LEAF"); at != std::string::npos; at = use.find("LEAF")) {
    use.replace(at, 4, receiver);
  }
  source += indent + use + "\n";
  for (int level = 0; level < depth; ++level) {
    indent.resize(indent.size() - 2);
    source += indent + "}\n";
  }
  source += "  return(total)\n}\n\n[int effects(heap_alloc)]\nmain() {\n  [" + inner + "] top{" +
            inner + "{}}\n  return(measure(top))\n}\n";
  return source;
}

} // namespace

// Eight nested element accesses validate; the binding of each receiver prefix is inferred once per scope, not once per
// resolver that asks for it.
TEST_CASE("a deep chain of nested element accesses validates") {
  std::string error;
  CHECK_MESSAGE(
      validateProgram(nestedItemChainSource(8, "total = total + LEAF.words"), "/main", error),
      error);
}

TEST_CASE("a deep chain of nested element accesses keeps its element type") {
  std::string error;
  CHECK_FALSE(
      validateProgram(nestedItemChainSource(8, "[bool] wrong{LEAF.words}"), "/main", error));
  CHECK(error.find("binding initializer type mismatch") != std::string::npos);
}

TEST_SUITE_END();
