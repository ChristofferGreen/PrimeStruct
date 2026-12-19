#include "tests/support/HirForLowering.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "primec/hir/Hir.h"
#include "primec/support/Hash.h"
#include "tests/support/ir_lowerer/IrLowererHelpers.h"
#include "test_ir_pipeline_validation_helpers.h"
#include "primec/ir/IrLowerer.h"
#include "tests/support/ir_lowerer/IrLowererBindingAdapters.h"
#include "tests/support/ir_lowerer/IrLowererHirAstFacts.h"
#include "tests/support/ir_lowerer/IrLowererHirBindingFacts.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

#include <optional>
#include <sstream>
#include <string>

namespace {

using primec::ir_lowerer::LocalInfo;
using Kind = LocalInfo::Kind;
using ValueKind = LocalInfo::ValueKind;

struct BindingFactsFixture {
  primec::HirModule module;

  primec::TypeId type(const std::string &text) {
    return module.types.internFromText(text, module.symbols);
  }

  Kind kind(const std::string &text) {
    return primec::ir_lowerer::bindingKindOfHirType(module, type(text));
  }

  ValueKind valueKind(const std::string &text) {
    const primec::TypeId id = type(text);
    return primec::ir_lowerer::bindingValueKindOfHirType(
        module, id, primec::ir_lowerer::bindingKindOfHirType(module, id));
  }

  LocalInfo target(const std::string &text) {
    LocalInfo info;
    const primec::TypeId id = type(text);
    info.kind = primec::ir_lowerer::bindingKindOfHirType(module, id);
    info.valueKind = primec::ir_lowerer::bindingValueKindOfHirType(module, id, info.kind);
    primec::ir_lowerer::setReferenceTargetInfoOfHirType(module, id, info);
    return info;
  }
};

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir binding facts: the storage kind follows the outer type") {
  BindingFactsFixture fixture;
  CHECK(fixture.kind("i32") == Kind::Value);
  CHECK(fixture.kind("Reference<i32>") == Kind::Reference);
  CHECK(fixture.kind("Pointer<i32>") == Kind::Pointer);
  CHECK(fixture.kind("array<i32>") == Kind::Array);
  CHECK(fixture.kind("vector<i32>") == Kind::Vector);
  CHECK(fixture.kind("soa<i32>") == Kind::Vector);
  CHECK(fixture.kind("Buffer<f32>") == Kind::Buffer);
  CHECK(fixture.kind("map<string, i32>") == Kind::Value);
  CHECK(fixture.kind("/pkg/Point") == Kind::Value);
}

TEST_CASE("hir binding facts: the scalar kind is the element, target or value kind") {
  BindingFactsFixture fixture;
  CHECK(fixture.valueKind("i32") == ValueKind::Int32);
  CHECK(fixture.valueKind("f64") == ValueKind::Float64);
  CHECK(fixture.valueKind("Reference<i64>") == ValueKind::Int64);
  CHECK(fixture.valueKind("Pointer<uninitialized<u8>>") == ValueKind::UInt8);
  CHECK(fixture.valueKind("array<f32>") == ValueKind::Float32);
  CHECK(fixture.valueKind("vector<bool>") == ValueKind::Bool);
  CHECK(fixture.valueKind("map<i32, string>") == ValueKind::String);
  CHECK(fixture.valueKind("Result<FileError>") == ValueKind::Int32);
  CHECK(fixture.valueKind("Result<i32, FileError>") == ValueKind::Int64);
  CHECK(fixture.valueKind("File<Read>") == ValueKind::Int64);
}

TEST_CASE("hir binding facts: a struct binding or an unnamed type has no scalar kind") {
  BindingFactsFixture fixture;
  CHECK(fixture.valueKind("/pkg/Point") == ValueKind::Unknown);
  CHECK(fixture.valueKind("vector</pkg/Point>") == ValueKind::Unknown);
  const primec::HirModule empty;
  CHECK(primec::ir_lowerer::bindingValueKindOfHirType(empty, primec::InvalidTypeId, Kind::Value) ==
        ValueKind::Int32);
  CHECK(primec::ir_lowerer::bindingValueKindOfHirType(empty, primec::InvalidTypeId, Kind::Array) ==
        ValueKind::Unknown);
}

TEST_CASE("hir binding facts: string and FileError bindings, also through a reference or pointer") {
  BindingFactsFixture fixture;
  const auto isString = [&](const std::string &text) {
    return primec::ir_lowerer::isStringHirType(fixture.module, fixture.type(text));
  };
  const auto isFileError = [&](const std::string &text) {
    return primec::ir_lowerer::isFileErrorHirType(fixture.module, fixture.type(text));
  };
  CHECK(isString("string"));
  CHECK(isString("Reference<string>"));
  CHECK(isString("Pointer<string>"));
  CHECK_FALSE(isString("i32"));
  CHECK_FALSE(isString("vector<string>"));
  CHECK(isFileError("FileError"));
  CHECK(isFileError("Reference<FileError>"));
  CHECK(isFileError("Pointer<uninitialized<FileError>>"));
  CHECK_FALSE(isFileError("Result<FileError>"));
}

TEST_CASE("hir binding facts: a reference to an array, a buffer or a file marks its target") {
  BindingFactsFixture fixture;
  const LocalInfo arrayRef = fixture.target("Reference<array<i64>>");
  CHECK(arrayRef.referenceToArray);
  CHECK_FALSE(arrayRef.pointerToArray);
  CHECK(arrayRef.valueKind == ValueKind::Int64);

  const LocalInfo bufferPtr = fixture.target("Pointer<Buffer<f32>>");
  CHECK(bufferPtr.pointerToBuffer);
  CHECK_FALSE(bufferPtr.referenceToBuffer);
  CHECK(bufferPtr.valueKind == ValueKind::Float32);

  const LocalInfo fileRef = fixture.target("Reference<File<Read>>");
  CHECK(fileRef.isFileHandle);
  CHECK(fileRef.valueKind == ValueKind::Int64);
}

TEST_CASE(
    "hir binding facts: a reference to a vector or a map marks its element kinds and struct path") {
  BindingFactsFixture fixture;
  const LocalInfo scalarVector = fixture.target("Reference<vector<i32>>");
  CHECK(scalarVector.referenceToVector);
  CHECK_FALSE(scalarVector.isSoaVector);
  CHECK(scalarVector.valueKind == ValueKind::Int32);
  CHECK(scalarVector.structTypeName.empty());

  const LocalInfo structVector = fixture.target("Pointer<vector<Point>>");
  CHECK(structVector.pointerToVector);
  CHECK(structVector.valueKind == ValueKind::Unknown);
  CHECK_FALSE(structVector.structTypeName.empty());

  const LocalInfo soa = fixture.target("Reference<soa<Point>>");
  CHECK(soa.referenceToVector);
  CHECK(soa.isSoaVector);
  CHECK_FALSE(soa.structTypeName.empty());

  const LocalInfo map = fixture.target("Reference<map<string, f64>>");
  CHECK(map.keyValueKeyKind == ValueKind::String);
  CHECK(map.keyValueValueKind == ValueKind::Float64);
  CHECK(map.valueKind == ValueKind::Float64);
}

TEST_CASE(
    "hir binding facts: a value binding or a reference to a scalar leaves the target flags alone") {
  BindingFactsFixture fixture;
  const LocalInfo plain = fixture.target("vector<i32>");
  CHECK_FALSE(plain.referenceToVector);
  CHECK_FALSE(plain.pointerToVector);

  const LocalInfo scalarRef = fixture.target("Reference<i32>");
  CHECK_FALSE(scalarRef.referenceToArray);
  CHECK_FALSE(scalarRef.referenceToVector);
  CHECK_FALSE(scalarRef.referenceToBuffer);
  CHECK_FALSE(scalarRef.isFileHandle);
}

TEST_CASE("hir binding facts: a reference or pointer to a collection carries the element kind") {
  BindingFactsFixture fixture;
  CHECK(fixture.valueKind("Reference<vector<i64>>") == ValueKind::Int64);
  CHECK(fixture.valueKind("Pointer<uninitialized<vector<i32>>>") == ValueKind::Int32);
  CHECK(fixture.valueKind("Reference<map<i32, string>>") == ValueKind::String);
  CHECK(fixture.valueKind("uninitialized<vector<i64>>") == ValueKind::Int64);
  CHECK(fixture.kind("uninitialized<vector<i64>>") == Kind::Vector);
  CHECK(fixture.valueKind("Reference<vector<Point>>") == ValueKind::Unknown);
}

TEST_CASE("hir binding facts: a user struct named Buffer is a value, not the builtin Buffer") {
  BindingFactsFixture fixture;
  // The HIR spells a user struct by its path (`/Buffer`); only the bare name `Buffer<T>` is the builtin.
  CHECK(fixture.kind("/Buffer") == Kind::Value);
  CHECK(fixture.valueKind("/Buffer") == ValueKind::Unknown);
  CHECK(fixture.kind("Buffer<i32>") == Kind::Buffer);
  const LocalInfo ref = fixture.target("Reference</Buffer>");
  CHECK_FALSE(ref.referenceToBuffer);
  CHECK_FALSE(ref.pointerToBuffer);
  const LocalInfo builtinRef = fixture.target("Reference<Buffer<i32>>");
  CHECK(builtinRef.referenceToBuffer);
}

TEST_CASE("hir binding facts: a pointer to an uninitialized soa slot names the published "
          "specialization") {
  BindingFactsFixture fixture;
  // With no instance of `soa<T>` in the program, the specialization is named as the semantic analysis publishes it: the
  // hash of the element as a `type:` template argument.
  std::ostringstream expected;
  expected << "/std/collections/soa/SoaVector__t" << std::hex << primec::nameHash("type:Particle");
  const LocalInfo slot = fixture.target("Pointer<uninitialized<soa</Particle>>>");
  CHECK(slot.pointerToVector);
  CHECK(slot.isSoaVector);
  CHECK(slot.structTypeName == expected.str());
  CHECK(fixture.target("Reference<soa<Particle>>").structTypeName == expected.str());
}

TEST_CASE("hir binding facts: a specialized vector path ignores the element's leading slash and "
          "spacing") {
  using primec::ir_lowerer::specializedCollectionVectorRecordPathForElementType;
  const std::string path = specializedCollectionVectorRecordPathForElementType("/pkg/Item");
  CHECK(path == specializedCollectionVectorRecordPathForElementType("pkg/Item"));
  CHECK(path == specializedCollectionVectorRecordPathForElementType(" /pkg/Item "));
  CHECK(path.rfind("/std/collections/vector/Vector__t", 0) == 0);
  // A nested vector hashes its whole element spelling, so it names another specialization than its element.
  const std::string nested =
      specializedCollectionVectorRecordPathForElementType("vector</pkg/Item>");
  CHECK(nested != path);
  CHECK(nested == specializedCollectionVectorRecordPathForElementType("vector< /pkg/Item >"));
  BindingFactsFixture fixture;
  CHECK(fixture.target("Reference<vector</pkg/Item>>").structTypeName == path);
  CHECK(fixture.target("Reference<vector<vector</pkg/Item>>>").structTypeName ==
        specializedCollectionVectorRecordPathForElementType("vector</pkg/Item>"));
}

TEST_CASE("hir binding facts: a vector path spells its element as the resolved struct path") {
  using primec::ir_lowerer::ScopedVectorElementResolver;
  using primec::ir_lowerer::setVectorElementStructResolver;
  using primec::ir_lowerer::specializedCollectionVectorRecordPathForElementType;
  const std::string unresolved = specializedCollectionVectorRecordPathForElementType("String");
  {
    const ScopedVectorElementResolver scope;
    setVectorElementStructResolver(
        [](const std::string &name, const std::string &, std::string &resolvedOut) {
          if (name == "String" || name == "/std/text/String") {
            resolvedOut = "/std/text/String";
            return true;
          }
          return false;
        });
    const std::string resolved = specializedCollectionVectorRecordPathForElementType("String");
    CHECK(resolved == specializedCollectionVectorRecordPathForElementType("/std/text/String"));
    CHECK(resolved != unresolved);
    // The arguments of a template element are resolved too, a builtin base and a plain scalar are kept.
    CHECK(specializedCollectionVectorRecordPathForElementType("vector<String>") ==
          specializedCollectionVectorRecordPathForElementType("vector</std/text/String>"));
    CHECK(specializedCollectionVectorRecordPathForElementType("i32") ==
          specializedCollectionVectorRecordPathForElementType(" i32 "));
  }
  // Leaving the scope drops the resolver: an element is hashed as written again.
  CHECK(specializedCollectionVectorRecordPathForElementType("String") == unresolved);
}

TEST_CASE("hir binding facts: the record a call of the stdlib vector returns is a value") {
  BindingFactsFixture fixture;
  const std::string record =
      primec::ir_lowerer::specializedCollectionVectorRecordPathForElementType("/pkg/Item");
  CHECK(fixture.kind(record) == Kind::Value);
  CHECK(fixture.kind("vector</pkg/Item>") == Kind::Vector);
}

TEST_CASE("hir binding facts: a binding the lowerer builds for an expression has the type of that "
          "expression") {
  primec::HirModule module;
  primec::HirExpr value;
  value.semanticNodeId = 41;
  value.typeId = module.types.internFromText("array<i32>", module.symbols);
  module.exprs.push_back(value);
  const primec::ir_lowerer::HirLoweringScope scope(&module);

  // A hidden binding names the expression it holds, as a rewrite names the node it replaces.
  primec::Expr hidden;
  hidden.isBinding = true;
  hidden.rewrittenFromNodeId = 41;
  const std::optional<primec::TypeId> typeId = primec::ir_lowerer::hirTypeIdOfBinding(hidden);
  REQUIRE(typeId.has_value());
  CHECK(*typeId == value.typeId);

  primec::Expr unnamed;
  unnamed.isBinding = true;
  CHECK_FALSE(primec::ir_lowerer::hirTypeIdOfBinding(unnamed).has_value());
  primec::Expr unknown;
  unknown.isBinding = true;
  unknown.rewrittenFromNodeId = 99;
  CHECK_FALSE(primec::ir_lowerer::hirTypeIdOfBinding(unknown).has_value());
}

TEST_CASE("hir binding facts: the this of a struct helper is a reference to its struct") {
  const primec::Expr thisParam = primec::ir_lowerer::makeStructHelperThisParam("/pkg/Point", true);
  CHECK(primec::ir_lowerer::isStructHelperThisParam(thisParam));
  const primec::ir_lowerer::BindingTypeAdapters adapters =
      primec::ir_lowerer::makeBindingTypeAdapters();
  CHECK(adapters.bindingKind(thisParam) == Kind::Reference);
  CHECK(adapters.bindingValueKind(thisParam, Kind::Reference) == ValueKind::Unknown);
  CHECK_FALSE(adapters.isStringBinding(thisParam));
  CHECK_FALSE(adapters.isFileErrorBinding(thisParam));
  primec::Expr userThis = thisParam;
  userThis.semanticNodeId = 5;
  CHECK_FALSE(primec::ir_lowerer::isStructHelperThisParam(userThis));
}

TEST_CASE("hir binding facts: a copy of a binding that spells the semantic type keeps the HIR "
          "local of the original") {
  primec::HirModule module;
  primec::HirFunction function;
  function.id = 1;
  primec::HirLocalDecl local;
  local.localId = 1;
  local.typeId = module.types.internFromText("vector<i32>", module.symbols);
  local.semanticNodeId = 77;
  function.locals.push_back(local);
  module.functions.push_back(std::move(function));
  const primec::ir_lowerer::HirLoweringScope scope(&module);

  // The lowerer spells the type of a local declared `auto` on a copy of the statement: `markRewritten` zeroes the node
  // id and keeps the id of the original, which names the HIR local.
  primec::Expr original;
  original.isBinding = true;
  original.semanticNodeId = 77;
  primec::Expr copy = original;
  copy.markRewritten();
  const std::optional<primec::TypeId> typeId = primec::ir_lowerer::hirTypeIdOfBinding(copy);
  REQUIRE(typeId.has_value());
  CHECK(*typeId == local.typeId);
  CHECK(primec::ir_lowerer::bindingKindOfHirType(module, *typeId) == Kind::Vector);
}

namespace {

// How many times a binding adapter answered from the semantic product or the transforms while `source` was lowered.
uint64_t fallbackReadsOfLowering(const std::string &source) {
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  const uint64_t before = primec::ir_lowerer::bindingFallbackReadCount();
  primec::IrLowerer lowerer;
  primec::IrModule module;
  const bool lowered = lowerer.lower(program,
                                     primec::testing::hirForLowering(program, semanticProgram),
                                     "/main",
                                     {},
                                     {},
                                     module,
                                     error);
  INFO(error);
  REQUIRE(lowered);
  return primec::ir_lowerer::bindingFallbackReadCount() - before;
}

} // namespace

TEST_CASE("hir binding facts: the hidden binding of a vector read is typed from the HIR") {
  CHECK(fallbackReadsOfLowering(R"(
import /std/collections/*

[struct]
Item() {
  [i32 mut] n{0i32}
}

[effects(heap_alloc) return<Vector<Item>>]
make() {
  [Vector<Item> mut] v{Vector<Item>{}}
  v.push(Item{7i32})
  return(v)
}

[effects(heap_alloc, io_out) return<int>]
main() {
  print_line(at(make(), 0i32).n)
  print_line(make()[0i32].n)
  return(0i32)
}
)") == 0);
}

TEST_CASE("hir binding facts: the argument bindings of a spawned task are typed from the HIR") {
  CHECK(fallbackReadsOfLowering(R"(
import /std/text/*

[return<i32> effects(none)]
measure([String] text) {
  return(text.count())
}

[return<i32> effects(none)]
total([vector<i32>] values) {
  return(values.count())
}

[effects(task, heap_alloc, io_out), return<int>]
main() {
  [String mut] text{stringFrom("abc")}
  [Task<i32>] measured{[spawn] measure(text)};
  [i32] count{wait(measured)}
  [vector<i32> mut] values{vector<i32>(1i32, 2i32)}
  [Task<i32>] summed{[spawn] total(values)};
  [i32] size{wait(summed)}
  print_line(count + size)
  return(0i32)
}
)") == 0);
}

TEST_CASE("hir binding facts: the result local of a spawn is typed from the HIR") {
  CHECK(fallbackReadsOfLowering(R"(
[return<i32> effects(none)]
compute() {
  return(7i32)
}

[effects(task, io_out), return<int>]
main() {
  [Task<i32>] task{[spawn] compute()};
  [i32] result{wait(task)}
  print_line(result)
  return(0i32)
}
)") == 0);
}

TEST_CASE("hir binding facts: a definition returns a builtin map by value when its HIR return type "
          "is a map") {
  primec::Definition mapMaker;
  mapMaker.fullPath = "/make_map";
  primec::Definition intMaker;
  intMaker.fullPath = "/make_int";
  primec::Definition specializedMapMaker;
  specializedMapMaker.fullPath = "/make_specialized_map";
  primec::Definition wrapperMaker;
  wrapperMaker.fullPath = "/make_wrapper";
  primec::Definition unknownMaker;
  unknownMaker.fullPath = "/not_in_the_hir";

  // No HIR in scope: no answer.
  CHECK_FALSE(primec::ir_lowerer::definitionReturnsBuiltinMap(mapMaker));

  HirNodeTypesScope hir;
  hir.function("/make_map", "/std/collections/map/MapValue__ta77c4e1cde0d2ba9", true)
      .function("/make_int", "i32")
      .function("/make_specialized_map", "/std/collections/map/MapValue__ta77c4e1cde0d2ba9")
      .function("/make_wrapper", "/std/collections/map/Map__ta77c4e1cde0d2ba9")
      .install();
  CHECK(primec::ir_lowerer::definitionReturnsBuiltinMap(mapMaker));
  // A function that returns the stdlib map record itself (the stdlib `map` constructor) is not a builtin map spelling.
  CHECK_FALSE(primec::ir_lowerer::definitionReturnsBuiltinMap(specializedMapMaker));
  CHECK_FALSE(primec::ir_lowerer::definitionReturnsBuiltinMap(wrapperMaker));
  CHECK_FALSE(primec::ir_lowerer::definitionReturnsBuiltinMap(intMaker));
  CHECK_FALSE(primec::ir_lowerer::definitionReturnsBuiltinMap(unknownMaker));
}

TEST_CASE("hir ast facts: the readers answer from the HIR in scope by node id") {
  primec::HirModule module;
  primec::HirAstNode node;
  node.nameId = module.symbols.intern("add");
  primec::HirAstTransform effects;
  effects.nameId = module.symbols.intern("effects");
  effects.argumentIds.push_back(module.symbols.intern("io_out"));
  node.transforms.push_back(effects);
  node.templateArgIds.push_back(module.symbols.intern("i32"));
  module.astNodes.emplace(42, node);

  CHECK(primec::ir_lowerer::hirAstNode(42) == nullptr);
  const primec::ir_lowerer::HirLoweringScope scope(module);
  const primec::HirAstNode *found = primec::ir_lowerer::hirAstNode(42);
  REQUIRE(found != nullptr);
  CHECK(primec::ir_lowerer::hirAstText(found->nameId) == "add");
  const primec::HirAstTransform *transform =
      primec::ir_lowerer::hirAstFindTransform(found->transforms, "effects");
  REQUIRE(transform != nullptr);
  CHECK(primec::ir_lowerer::hirAstText(transform->argumentIds.front()) == "io_out");
  CHECK(primec::ir_lowerer::hirAstFindTransform(found->transforms, "mut") == nullptr);
  CHECK(primec::ir_lowerer::hirAstNode(0) == nullptr);
  CHECK(primec::ir_lowerer::hirAstNode(43) == nullptr);
  CHECK(primec::ir_lowerer::hirAstCallable(42) == nullptr);
}

TEST_SUITE_END();
