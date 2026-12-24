#include "third_party/doctest.h"

#include "primec/frontend/SemanticProduct.h"

#include <string>

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.type_packs");

TEST_CASE("type pack index resolves return type and field access") {
  const std::string source = R"(
[struct]
Tuple<Ts...> {
  [Ts...] values
}

[return<Ts[Index]>]
get<Index, Ts...>([Tuple<Ts...>] values) {
  return(pack_at<Index, values>(values))
}

[return<i32>]
main() {
  [auto] tuple{Tuple<i32, bool>{7i32, true}}
  return(get<0, i32, bool>(tuple))
}
)";

  std::string error;
  primec::Program program;
  INFO(error);
  REQUIRE(validateProgramCapturingProgram(source, "/main", error, program));

  const primec::Definition *getSpecialization = nullptr;
  for (const auto &def : program.definitions) {
    if (def.fullPath.rfind("/get__t", 0) == 0) {
      getSpecialization = &def;
      break;
    }
  }
  REQUIRE(getSpecialization != nullptr);
  REQUIRE(getSpecialization->transforms.size() == 1);
  REQUIRE(getSpecialization->transforms[0].templateArgs.size() == 1);
  CHECK(getSpecialization->transforms[0].templateArgs[0] == "i32");
  REQUIRE(getSpecialization->statements.size() == 1);
  REQUIRE(getSpecialization->statements[0].args().size() == 1);
  const primec::Expr &fieldAccess = getSpecialization->statements[0].args()[0];
  CHECK(fieldAccess.isFieldAccess);
  CHECK(fieldAccess.name() == "__pack_values_0");
}

TEST_CASE("type pack index supports borrowed field access") {
  const std::string source = R"(
[struct]
Tuple<Ts...> {
  [Ts...] values
}

[return<Reference<Ts[Index]>>]
get_ref<Index, Ts...>([Reference<Tuple<Ts...>>] values) {
  return(pack_at<Index, values>(values))
}

[return<i32>]
main() {
  [auto] tuple{Tuple<i32, bool>{7i32, true}}
  [auto] picked{get_ref<1, i32, bool>(location(tuple))}
  return(0i32)
}
)";

  std::string error;
  INFO(error);
  CHECK(validateProgram(source, "/main", error));
}

TEST_CASE("type pack index reports invalid index diagnostics") {
  {
    const std::string source = R"(
[struct]
Tuple<Ts...> {
  [Ts...] values
}

[return<Ts[Index]>]
bad<Index, Ts...>() {
  return(0i32)
}

[return<i32>]
main() {
  return(bad<NotInteger, i32>())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("type-pack index must resolve to an integer template argument: Index") !=
          std::string::npos);
  }

  {
    const std::string source = R"(
[struct]
Tuple<Ts...> {
  [Ts...] values
}

[return<Ts[Index]>]
bad<Index, Ts...>() {
  return(0i32)
}

[return<i32>]
main() {
  return(bad<2, i32, bool>())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("type-pack index out of range: Ts[Index] has 2 elements") !=
          std::string::npos);
  }

  {
    const std::string source = R"(
[return<T[Index]>]
bad<Index, T>() {
  return(0i32)
}

[return<i32>]
main() {
  return(bad<0, i32>())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("unknown type-pack parameter for type index: T") !=
          std::string::npos);
  }
}

TEST_CASE("template instantiation depth cap rejects infinite growing recursion") {
  SUBCASE("direct growing recursive function template") {
    const std::string source = R"(
[return<i32> effects(none)]
grow<T>() {
  return(grow<array<T>>())
}

[return<i32>]
main() {
  return(grow<i32>())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("template instantiation depth exceeds limit (64)") != std::string::npos);
  }

  SUBCASE("mutually recursive growing function templates") {
    const std::string source = R"(
[return<i32> effects(none)]
ping<T>() {
  return(pong<array<T>>())
}

[return<i32> effects(none)]
pong<U>() {
  return(ping<U>())
}

[return<i32>]
main() {
  return(ping<i32>())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("template instantiation depth exceeds limit (64)") != std::string::npos);
  }

  SUBCASE("growing recursive struct template") {
    const std::string source = R"(
[struct]
Wrap<T>() {
  [Wrap<array<T>>] next
}

[return<i32>]
main() {
  [Wrap<i32>] head{}
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("template instantiation depth exceeds limit (64)") != std::string::npos);
  }
}

TEST_CASE("non-growing recursive and bounded templates succeed under depth cap") {
  const std::string source = R"(
[return<i32> effects(none)]
countdown<T>([T] value) {
  if(less_equal(value, 0i32),
     then() { return(0i32) },
     else() { return(plus(1i32, countdown<T>(minus(value, 1i32)))) })
}

[return<i32> effects(none)]
wrap_depth<T>() {
  return(0i32)
}

[return<i32> effects(none)]
step_two<T>() {
  return(wrap_depth<array<T>>())
}

[return<i32> effects(none)]
step_one<T>() {
  return(step_two<array<T>>())
}

[return<i32>]
main() {
  return(plus(countdown<i32>(3i32), step_one<i32>()))
}
)";
  std::string error;
  INFO(error);
  CHECK(validateProgram(source, "/main", error));
}

TEST_CASE("mapped type pack field expansion and ct_for validate and specialize") {
  const std::string source = R"(
[struct]
Box<T>() {
  [public mut T] value{0i32}
}

[struct]
Boxes<Ts...>() {
  [public mut Box<Ts>...] items{Box<Ts>{}}
}

[return<i32> effects(none)]
count_items<Ts...>([Reference<Boxes<Ts...>>] boxes) {
  [i32 mut] total{0i32}
  ct_for<Index, Ts...>() {
    [Reference<Box<Ts[Index]>>] slot{pack_at<Index, items>(boxes)}
    assign(total, plus(total, 1i32))
  }
  return(plus(total, pack_count<Ts...>()))
}

[return<i32>]
main() {
  [Boxes<i32, i32, i32>] boxes{Boxes<i32, i32, i32>{}}
  return(count_items<i32, i32, i32>(location(boxes)))
}
)";
  std::string error;
  primec::Program program;
  INFO(error);
  REQUIRE(validateProgramCapturingProgram(source, "/main", error, program));

  const primec::Definition *boxesSpec = nullptr;
  for (const auto &def : program.definitions) {
    if (def.fullPath.rfind("/Boxes__t", 0) == 0) {
      boxesSpec = &def;
      break;
    }
  }
  REQUIRE(boxesSpec != nullptr);
  REQUIRE(boxesSpec->statements.size() == 3);
  CHECK(boxesSpec->statements[0].name() == "__pack_items_0");
  CHECK(boxesSpec->statements[1].name() == "__pack_items_1");
  CHECK(boxesSpec->statements[2].name() == "__pack_items_2");
}

TEST_CASE("mapped type pack expansion and ct_for reject non-variadic usage") {
  SUBCASE("mapped pack expansion outside variadic struct") {
    const std::string source = R"(
[struct]
Box<T>() {
  [public T] value{0i32}
}

[struct]
Bad() {
  [Box<Ts>...] items
}

[return<i32>]
main() {
  [Bad] b{}
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("unknown type-pack parameter for field expansion") != std::string::npos);
  }

  SUBCASE("ct_for outside variadic function") {
    const std::string source = R"(
[return<i32>]
main() {
  ct_for<Index, Ts...>() {
    [i32] x{0i32}
  }
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("unknown type-pack parameter for ct_for: Ts") != std::string::npos);
  }

  SUBCASE("pack_count outside variadic function") {
    const std::string source = R"(
[return<i32>]
main() {
  return(pack_count<Ts...>())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK(error.find("unknown type-pack parameter for pack_count: Ts") != std::string::npos);
  }
}

TEST_SUITE_END();
