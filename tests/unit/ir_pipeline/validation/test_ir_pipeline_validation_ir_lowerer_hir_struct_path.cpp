#include "test_ir_pipeline_validation_helpers.h"
#include "tests/support/ir_lowerer/IrLowererHirStructPath.h"

#include <set>
#include <string>

namespace {

using primec::ir_lowerer::structPathOfHirTypeText;

// The struct names a program declares, by path.
primec::ir_lowerer::ResolveStructTypeNameFn declares(std::set<std::string> paths) {
  return [paths = std::move(paths)](const std::string &name, const std::string &, std::string &out) {
    const std::string rooted = !name.empty() && name.front() == '/' ? name : "/" + name;
    if (paths.count(rooted) == 0) {
      return false;
    }
    out = rooted;
    return true;
  };
}

std::string pathOf(const std::string &text, bool readsTaskResult = false) {
  return structPathOfHirTypeText(text, "", declares({"/Reply", "/Pair", "/File", "/Particle"}), readsTaskResult);
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir struct path: a task name that is read is its result's struct") {
  CHECK(pathOf("Task</Reply>", true) == "/Reply");
  CHECK(pathOf("Task</Reply>").empty());
  CHECK(pathOf("Task<i32>", true).empty());
}

TEST_CASE("hir struct path: a path that already names a struct is that struct") {
  const std::string mapValue = "/std/collections/map/MapValue__t1234abcd";
  const std::string soaVector = "/std/collections/soa/SoaVector__t1234abcd";
  CHECK(pathOf(mapValue) == mapValue);
  CHECK(pathOf(soaVector) == soaVector);
  CHECK(pathOf("/File") == "/File");
  CHECK(pathOf("/Particle") == "/Particle");
  CHECK(pathOf("/NotDeclared").empty());
}

TEST_CASE("hir struct path: a reference or pointer is read as its referent") {
  const std::string mapValue = "/std/collections/map/MapValue__t1234abcd";
  CHECK(pathOf("Reference<" + mapValue + ">") == mapValue);
  CHECK(pathOf("Pointer<uninitialized</Pair>>") == "/Pair");
  CHECK(pathOf("Reference</Pair>") == "/Pair");
  CHECK(pathOf("Pointer<i32>").empty());
}

TEST_CASE("hir struct path: uninitialized storage that is no referent is no struct value") {
  CHECK(pathOf("uninitialized</Pair>").empty());
  CHECK(pathOf("uninitialized</std/collections/map/MapValue__t1234abcd>").empty());
}

TEST_CASE("hir struct path: a map is the specialization of its key and value") {
  const std::string plain = pathOf("map<i32, i32>");
  CHECK(plain.rfind("/std/collections/map/MapValue__t", 0) == 0);
  CHECK(pathOf("Reference<map<i32, i32>>") == plain);
  CHECK(pathOf("Pointer<uninitialized<map<i32, i32>>>") == plain);
  CHECK(pathOf("/std/collections/map<i32, i32>") == plain);
  CHECK(pathOf("map<i32, string>") != plain);
  CHECK(pathOf("map<i32>").empty());
}
