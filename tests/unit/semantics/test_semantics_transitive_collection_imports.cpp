#include "third_party/doctest.h"

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.transitive_collection_imports");

// Regression coverage for TODO-4677/4678: transitive wildcard imports of the
// vector module must expose helper member names (vectorCount, vectorPush, ...)
// exactly like every other module. Before the fix, buildImportAliases special-
// cased the vector folder in the transitive branch and registered only the
// Vector type alias, so bare vectorCount calls inside imported stdlib modules
// (map.prime) failed with "unknown call target" whenever the user imported
// /std/collections/* instead of /std/collections/vector/* directly.

TEST_CASE("bare vector helper resolves with directory wildcard import") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [Vector<i32> mut] values{/std/collections/vector/vector<i32>(4i32, 5i32)}
  return(vectorCount<i32>(values))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("bare vector helper resolves inside monomorphized templated caller") {
  const std::string source = R"(
import /std/collections/*

[return<i32> effects(none)]
wrapped<K>([Vector<K>] values) {
  return(vectorCount<K>(values))
}

[effects(heap_alloc), return<int>]
main() {
  [Vector<i32> mut] values{/std/collections/vector/vector<i32>(4i32)}
  return(wrapped<i32>(values))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("builtin count keeps map dispatch despite vector helper aliases") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [map<i32, i32> mut] values{/std/collections/map/map<i32, i32>(1i32, 10i32)}
  insert(values, 2i32, 20i32)
  return(count(values))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

// A user struct named like the map's entry type stays the user's struct inside the vector helpers instantiated for
// it, also when the program imports the vector module and fills a string map beside it.
TEST_CASE("a user struct named Entry in a vector beside a string map validates") {
  const std::string source = R"(
import /std/text/*
import /std/text/view/*
import /std/collections/vector/*
import /std/collections/*
import /std/text/string_map/*

[struct]
Entry() {
  [String mut] item{String{}}
}

[i32 effects(heap_alloc)]
distinct([vector<Entry>] log) {
  [StringMap<i32> mut] seen{StringMap<i32>{}}
  for([i32 mut] n{0}; n < log.count(); ++n) {
    [StringView] item{log[n].item.view()}
    if(!seen.contains(item)) {
      seen.insert(item, n)
    }
  }
  return(seen.count())
}

[effects(heap_alloc)]
main() {
  [vector<Entry> mut] log{vector<Entry>{}}
  log.push(Entry{stringFrom("a")})
  log.push(Entry{stringFrom("b")})
  log.push(Entry{stringFrom("a")})
  return(distinct(log))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("a user struct named Entry is not a map in return checks") {
  const std::string prelude = R"(
import /std/collections/vector/*
import /std/collections/*

[struct]
Entry() {
  [i32] value{0}
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(prelude + R"(
[T]
first_value<T>([vector<T>] values) {
  return(0)
}

[effects(heap_alloc)]
main() {
  [vector<Entry> mut] values{vector<Entry>{}}
  values.push(Entry{4})
  [Entry] first{first_value<Entry>(values)}
  return(first.value)
}
)",
                              "/main",
                              error));
  CHECK(error.find("return type mismatch") != std::string::npos);
  CHECK(error.find("Entry") != std::string::npos);

  error.clear();
  CHECK_FALSE(validateProgram(prelude + R"(
[map<i32, i32> effects(heap_alloc)]
make_map() {
  return(Entry{4})
}

[effects(heap_alloc)]
main() {
  return(make_map().count())
}
)",
                              "/main",
                              error));
  CHECK(error.find("return type mismatch") != std::string::npos);
}

TEST_SUITE_END();
