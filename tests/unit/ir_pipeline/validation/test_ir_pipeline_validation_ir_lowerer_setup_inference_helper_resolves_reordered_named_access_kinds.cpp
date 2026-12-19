#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup inference helper ignores reordered bare access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float32;
  locals.emplace("values", vectorInfo);

  primec::ir_lowerer::LocalInfo indexInfo;
  indexInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  indexInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("indexValue", indexInfo);

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Name);
  indexExpr.setName("indexValue");
  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {indexExpr, valuesExpr};
  accessExpr.mutableArgNames() = {std::string("index"), std::string("values")};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper keeps leading collection receiver for positional access") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo leadingMapInfo;
  leadingMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  leadingMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("values", leadingMapInfo);

  primec::ir_lowerer::LocalInfo fallbackMapInfo;
  fallbackMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  fallbackMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("fallback", fallbackMapInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");
  primec::Expr fallbackExpr;
  fallbackExpr.setKind(primec::Expr::Kind::Name);
  fallbackExpr.setName("fallback");

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesExpr, fallbackExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper keeps leading soa receiver for positional access") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo leadingSoaInfo;
  leadingSoaInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  leadingSoaInfo.isSoaVector = true;
  locals.emplace("values", leadingSoaInfo);

  primec::ir_lowerer::LocalInfo fallbackVectorInfo;
  fallbackVectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  fallbackVectorInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("fallback", fallbackVectorInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");
  primec::Expr fallbackExpr;
  fallbackExpr.setKind(primec::Expr::Kind::Name);
  fallbackExpr.setName("fallback");

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("get");
  accessExpr.mutableArgs() = {valuesExpr, fallbackExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper keeps labeled named receiver for access") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo leadingMapInfo;
  leadingMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  leadingMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  locals.emplace("values", leadingMapInfo);

  primec::ir_lowerer::LocalInfo fallbackMapInfo;
  fallbackMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  fallbackMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("fallback", fallbackMapInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");
  primec::Expr fallbackExpr;
  fallbackExpr.setKind(primec::Expr::Kind::Name);
  fallbackExpr.setName("fallback");

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesExpr, fallbackExpr};
  accessExpr.mutableArgNames() = {std::string("values"), std::string("index")};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper handles invalid and templated access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::Expr nonAccess;
  nonAccess.setKind(primec::Expr::Kind::Call);
  nonAccess.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            nonAccess,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr entryArgsTarget;
  entryArgsTarget.setKind(primec::Expr::Kind::Name);
  entryArgsTarget.setName("entry_args");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(1);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {entryArgsTarget, indexExpr};
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              return expr.kind() == primec::Expr::Kind::Name && expr.name() == "entry_args";
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr vectorTarget;
  vectorTarget.setKind(primec::Expr::Kind::Call);
  vectorTarget.setName("vector");
  vectorTarget.mutableTemplateArgs() = {"string"};
  accessExpr.mutableArgs() = {vectorTarget, indexExpr};
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper prefers graph facts for string access receivers") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo staleStringInfo;
  staleStringInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleStringInfo.valueKind = ValueKind::String;
  locals.emplace("text", staleStringInfo);

  primec::Expr textExpr;
  textExpr.setKind(primec::Expr::Kind::Name);
  textExpr.setName("text");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(1);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {textExpr, indexExpr};

  const auto noEntryArgs = [](const primec::ir_lowerer::HirExprView &,
                              const primec::ir_lowerer::LocalMap &) { return false; };
  const auto noCallCollectionAccess = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &,
                                         primec::ir_lowerer::LocalInfo::ValueKind &) {
    return false;
  };
  primec::ir_lowerer::LocalInfo::ValueKind kindOut = ValueKind::Int32;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            noEntryArgs,
            kindOut,
            noCallCollectionAccess,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &) {
              return candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "text"
                         ? ValueKind::Int32
                         : ValueKind::Unknown;
            }) == Resolution::NotMatched);
  CHECK(kindOut == ValueKind::Unknown);

  kindOut = ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            noEntryArgs,
            kindOut,
            noCallCollectionAccess,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &) {
              return candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "text"
                         ? ValueKind::String
                         : ValueKind::Unknown;
            }) == Resolution::NotMatched);
  CHECK(kindOut == ValueKind::Unknown);

  kindOut = ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            noEntryArgs,
            kindOut,
            noCallCollectionAccess,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Unknown;
            }) == Resolution::NotMatched);
  CHECK(kindOut == ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper ignores wrapper-returned canonical map access string kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::Expr wrapMapCall;
  wrapMapCall.setKind(primec::Expr::Kind::Call);
  wrapMapCall.setName("wrapMap");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(1);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("/std/collections/map/at");
  accessExpr.mutableArgs() = {wrapMapCall, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &candidateKindOut) {
              if (candidate.kind() != primec::Expr::Kind::Call || candidate.name() != "wrapMap") {
                return false;
              }
              candidateKindOut = primec::ir_lowerer::LocalInfo::ValueKind::String;
              return true;
            }) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.isMethodCall = true;
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {wrapMapCall, indexExpr};
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &candidateKindOut) {
              if (candidate.kind() != primec::Expr::Kind::Call || candidate.name() != "wrapMap") {
                return false;
              }
              candidateKindOut = primec::ir_lowerer::LocalInfo::ValueKind::String;
              return true;
            }) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut,
            [](const primec::ir_lowerer::HirExprView &candidate,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &candidateKindOut) {
              if (candidate.kind() != primec::Expr::Kind::Call || candidate.name() != "wrapMap") {
                return false;
              }
              candidateKindOut = primec::ir_lowerer::LocalInfo::ValueKind::String;
              return true;
            }) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper defers canonical vector access string kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.emplace("values", vectorInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("/std/collections/vector/at");
  accessExpr.mutableArgs() = {valuesExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/std/collections/vector/at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper defers bare vector method access string kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.emplace("values", vectorInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.isMethodCall = true;
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper defers std-namespaced vector method access string kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.emplace("values", vectorInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.isMethodCall = true;
  accessExpr.setName("/std/collections/vector/at");
  accessExpr.mutableArgs() = {valuesExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/std/collections/vector/at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper resolves slash-method vector access string kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo vectorInfo;
  vectorInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.emplace("values", vectorInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.isMethodCall = true;
  accessExpr.setName("/vector/at");
  accessExpr.mutableArgs() = {valuesExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/vector/at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/std/collections/vector/at");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  accessExpr.setName("/std/collections/vector/at_unsafe");
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper defers wrapper-returned vector access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::Expr wrapValuesCall;
  wrapValuesCall.setKind(primec::Expr::Kind::Call);
  wrapValuesCall.setName("wrapValues");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr directAccessExpr;
  directAccessExpr.setKind(primec::Expr::Kind::Call);
  directAccessExpr.setName("/vector/at");
  directAccessExpr.mutableArgs() = {wrapValuesCall, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  auto resolveWrapValuesKind = [](const primec::ir_lowerer::HirExprView &candidate,
                                  const primec::ir_lowerer::LocalMap &,
                                  primec::ir_lowerer::LocalInfo::ValueKind &candidateKindOut) {
    if (candidate.kind() != primec::Expr::Kind::Call || candidate.name() != "wrapValues") {
      return false;
    }
    candidateKindOut = primec::ir_lowerer::LocalInfo::ValueKind::String;
    return true;
  };

  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            directAccessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut,
            resolveWrapValuesKind) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr methodAccessExpr;
  methodAccessExpr.setKind(primec::Expr::Kind::Call);
  methodAccessExpr.isMethodCall = true;
  methodAccessExpr.setName("at_unsafe");
  methodAccessExpr.mutableArgs() = {wrapValuesCall, indexExpr};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            methodAccessExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut,
            resolveWrapValuesKind) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers body value kinds with locals scaffolding") {
  primec::Expr bindingExpr;
  bindingExpr.isBinding = true;
  bindingExpr.setName("x");
  primec::Expr initializer;
  initializer.setKind(primec::Expr::Kind::Literal);
  initializer.setLiteralValue(1);
  bindingExpr.mutableArgs() = {initializer};

  primec::Expr readExpr;
  readExpr.setKind(primec::Expr::Kind::Name);
  readExpr.setName("x");

  int applyArrayInfoCalls = 0;
  int applyValueInfoCalls = 0;
  const primec::ir_lowerer::LocalInfo::ValueKind kind =
      primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
          {bindingExpr, readExpr},
          {},
          [](const primec::ir_lowerer::HirExprView &expr,
             const primec::ir_lowerer::LocalMap &locals) {
            if (expr.kind() == primec::Expr::Kind::Name) {
              auto it = locals.find(expr.name());
              if (it != locals.end() && !it->second.structTypeName.empty()) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
              }
              if (it != locals.end()) {
                return it->second.valueKind;
              }
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &) { return true; },
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [&](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {
            ++applyArrayInfoCalls;
          },
          [&](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {
            ++applyValueInfoCalls;
          },
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return std::string("/pkg/Vec3");
          });
  CHECK(kind == primec::ir_lowerer::LocalInfo::ValueKind::Float32);
  CHECK(applyArrayInfoCalls == 1);
  CHECK(applyValueInfoCalls == 1);
}

TEST_CASE("ir lowerer setup inference helper recovers bool body comparison tails") {
  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("greater_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};

  const primec::ir_lowerer::LocalInfo::ValueKind tailKind =
      primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
          {comparisonExpr},
          {},
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &) { return false; },
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return std::string();
          });
  CHECK(tailKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr returnExpr;
  returnExpr.setKind(primec::Expr::Kind::Call);
  returnExpr.setName("return");
  returnExpr.mutableArgs() = {comparisonExpr};

  const primec::ir_lowerer::LocalInfo::ValueKind returnKind =
      primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
          {returnExpr},
          {},
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &) { return false; },
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return std::string();
          });
  CHECK(returnKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer setup inference helper recovers bool body-local comparison bindings") {
  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("greater_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};

  primec::Expr bindingExpr;
  bindingExpr.isBinding = true;
  bindingExpr.setName("flag");
  bindingExpr.mutableArgs() = {comparisonExpr};

  primec::Expr readExpr;
  readExpr.setKind(primec::Expr::Kind::Name);
  readExpr.setName("flag");

  const primec::ir_lowerer::LocalInfo::ValueKind kind =
      primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
          {bindingExpr, readExpr},
          {},
          [](const primec::ir_lowerer::HirExprView &expr,
             const primec::ir_lowerer::LocalMap &locals) {
            if (expr.kind() == primec::Expr::Kind::Name) {
              auto it = locals.find(expr.name());
              if (it != locals.end()) {
                return it->second.valueKind;
              }
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &) { return false; },
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return std::string();
          });
  CHECK(kind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer setup inference helper prefers semantic binding facts for body locals scaffolding") {
  primec::Expr bindingExpr;
  bindingExpr.isBinding = true;
  bindingExpr.setName("x");
  bindingExpr.semanticNodeId = 321;
  primec::Expr initializer;
  initializer.setKind(primec::Expr::Kind::Literal);
  initializer.setLiteralValue(1);
  bindingExpr.mutableArgs() = {initializer};

  primec::Expr readExpr;
  readExpr.setKind(primec::Expr::Kind::Name);
  readExpr.setName("x");

  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "local",
      .name = "x",
      .bindingTypeText = "i64",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 321,
      .provenanceHandle = 0,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/main/x"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(321, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  const primec::ir_lowerer::LocalInfo::ValueKind kind =
      primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
          {bindingExpr, readExpr},
          {},
          [](const primec::ir_lowerer::HirExprView &expr,
             const primec::ir_lowerer::LocalMap &locals) {
            if (expr.kind() == primec::Expr::Kind::Name) {
              auto it = locals.find(expr.name());
              if (it != locals.end()) {
                return it->second.valueKind;
              }
            }
            if (expr.kind() == primec::Expr::Kind::Literal) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &) { return false; },
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return std::string();
          },
          [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
            return nullptr;
          });

  CHECK(kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup inference helper validates body locals scaffolding diagnostics") {
  primec::Expr badBindingExpr;
  badBindingExpr.isBinding = true;
  badBindingExpr.setName("x");
  badBindingExpr.mutableArgs() = {};

  CHECK(primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
            {badBindingExpr},
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
            [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string();
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr returnExpr;
  returnExpr.setKind(primec::Expr::Kind::Call);
  returnExpr.setName("return");
  primec::Expr arg;
  arg.setKind(primec::Expr::Kind::Literal);
  returnExpr.mutableArgs() = {arg, arg};

  CHECK(primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
            {returnExpr},
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
            },
            [](const primec::ir_lowerer::HirExprView &) { return true; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
            [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string();
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers math builtin return kinds") {
  using Resolution = primec::ir_lowerer::MathBuiltinReturnKindResolution;

  primec::Expr x;
  x.setKind(primec::Expr::Kind::Name);
  x.setName("x");
  primec::Expr y;
  y.setKind(primec::Expr::Kind::Name);
  y.setName("y");
  primec::Expr z;
  z.setKind(primec::Expr::Kind::Name);
  z.setName("z");

  primec::Expr clampExpr;
  clampExpr.setKind(primec::Expr::Kind::Call);
  clampExpr.setName("clamp");
  clampExpr.mutableArgs() = {x, y, z};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::inferMathBuiltinReturnKind(
            clampExpr,
            {},
            true,
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.name() == "x") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              }
              if (expr.name() == "y") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
              }
              if (expr.name() == "z") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind right) {
              return (left == primec::ir_lowerer::LocalInfo::ValueKind::Int64 ||
                      right == primec::ir_lowerer::LocalInfo::ValueKind::Int64)
                         ? primec::ir_lowerer::LocalInfo::ValueKind::Int64
                         : primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr predicateExpr;
  predicateExpr.setKind(primec::Expr::Kind::Call);
  predicateExpr.setName("is_nan");
  predicateExpr.mutableArgs() = {x};
  CHECK(primec::ir_lowerer::inferMathBuiltinReturnKind(
            predicateExpr,
            {},
            true,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_SUITE_END();
