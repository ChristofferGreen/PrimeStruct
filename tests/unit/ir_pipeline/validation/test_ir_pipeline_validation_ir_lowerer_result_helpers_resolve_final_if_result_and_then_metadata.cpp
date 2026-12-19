#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer result helpers resolve final-if Result.and_then metadata") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo sourceResult;
  sourceResult.isResult = true;
  sourceResult.resultHasValue = true;
  sourceResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  sourceResult.resultErrorType = "FileError";
  locals.emplace("sourceResult", sourceResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr sourceResultExpr;
  sourceResultExpr.setKind(primec::Expr::Kind::Name);
  sourceResultExpr.setName("sourceResult");

  primec::Expr valueParamExpr;
  valueParamExpr.setKind(primec::Expr::Kind::Name);
  valueParamExpr.setName("value");

  primec::Expr okThenExpr;
  okThenExpr.setKind(primec::Expr::Kind::Call);
  okThenExpr.isMethodCall = true;
  okThenExpr.setName("ok");
  okThenExpr.mutableArgs() = {resultName, valueParamExpr};

  primec::Expr thenReturnExpr;
  thenReturnExpr.setKind(primec::Expr::Kind::Call);
  thenReturnExpr.setName("return");
  thenReturnExpr.mutableArgs() = {okThenExpr};

  primec::Expr elseLiteralExpr;
  elseLiteralExpr.setKind(primec::Expr::Kind::Literal);
  elseLiteralExpr.setLiteralValue(0);

  primec::Expr okElseExpr;
  okElseExpr.setKind(primec::Expr::Kind::Call);
  okElseExpr.isMethodCall = true;
  okElseExpr.setName("ok");
  okElseExpr.mutableArgs() = {resultName, elseLiteralExpr};

  primec::Expr elseReturnExpr;
  elseReturnExpr.setKind(primec::Expr::Kind::Call);
  elseReturnExpr.setName("return");
  elseReturnExpr.mutableArgs() = {okElseExpr};

  primec::Expr thenBlockExpr;
  thenBlockExpr.setKind(primec::Expr::Kind::Call);
  thenBlockExpr.setName("then");
  thenBlockExpr.hasBodyArguments = true;
  thenBlockExpr.mutableBodyArguments().push_back(thenReturnExpr);

  primec::Expr elseBlockExpr;
  elseBlockExpr.setKind(primec::Expr::Kind::Call);
  elseBlockExpr.setName("else");
  elseBlockExpr.hasBodyArguments = true;
  elseBlockExpr.mutableBodyArguments().push_back(elseReturnExpr);

  primec::Expr condExpr;
  condExpr.setKind(primec::Expr::Kind::Literal);
  condExpr.setLiteralValue(1);

  primec::Expr ifExpr;
  ifExpr.setKind(primec::Expr::Kind::Call);
  ifExpr.setName("if");
  ifExpr.mutableArgs() = {condExpr, thenBlockExpr, elseBlockExpr};

  primec::Expr andThenLambdaExpr;
  andThenLambdaExpr.isLambda = true;
  andThenLambdaExpr.mutableArgs().push_back(valueParamExpr);
  andThenLambdaExpr.mutableBodyArguments().push_back(ifExpr);

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceResultExpr, andThenLambdaExpr};

  auto resolveMethodCall = primec::validation_test_support::noMethodDefinition;

  auto resolveDefinitionCall = primec::validation_test_support::noDefinitionCall;

  auto lookupReturnInfo = primec::validation_test_support::noReturnInfo;
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                          const primec::ir_lowerer::LocalMap &localsIn) {
    if (expr.kind() == primec::Expr::Kind::Name) {
      auto localIt = localsIn.find(expr.name());
      if (localIt != localsIn.end()) {
        return localIt->second.valueKind;
      }
    }
    if (expr.kind() == primec::Expr::Kind::Literal) {
      return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "FileError");
}

TEST_CASE("ir lowerer result helpers require semantic query facts for unresolved Result.map metadata") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo sourceResult;
  sourceResult.isResult = true;
  sourceResult.resultHasValue = true;
  sourceResult.resultValueKind = ValueKind::Int32;
  sourceResult.resultErrorType = "FileError";
  locals.emplace("sourceResult", sourceResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr sourceResultExpr;
  sourceResultExpr.setKind(primec::Expr::Kind::Name);
  sourceResultExpr.setName("sourceResult");

  primec::Expr valueParamExpr;
  valueParamExpr.setKind(primec::Expr::Kind::Name);
  valueParamExpr.setName("value");

  primec::Expr unresolvedValueExpr;
  unresolvedValueExpr.setKind(primec::Expr::Kind::Call);
  unresolvedValueExpr.setName("mystery");

  primec::Expr mapLambdaExpr;
  mapLambdaExpr.isLambda = true;
  mapLambdaExpr.mutableArgs().push_back(valueParamExpr);
  mapLambdaExpr.mutableBodyArguments().push_back(unresolvedValueExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceResultExpr, mapLambdaExpr};
  mapExpr.semanticNodeId = 771;

  const auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const auto inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) {
    return ValueKind::Unknown;
  };

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "map",
      .queryTypeText = "Result<i64, FileError>",
      .bindingTypeText = "Result<i64, FileError>",
      .receiverBindingTypeText = "",
      .hasResultType = true,
      .resultTypeHasValue = true,
      .resultValueType = "i32",
      .resultErrorType = "StaleError",
      .sourceLine = 12,
      .sourceColumn = 5,
      .semanticNodeId = 771,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/Result/map"),
      .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "Result<i64, FileError>"),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "Result<i64, FileError>"),
      .resultValueTypeId = primec::semanticProgramInternCallTargetString(semanticProgram, "i64"),
      .resultErrorTypeId = primec::semanticProgramInternCallTargetString(semanticProgram, "FileError"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(771, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::ResultExprInfo out;
  std::string error;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(mapExpr,
                                                            locals,
                                                            resolveMethodCall,
                                                            resolveDefinitionCall,
                                                            lookupReturnInfo,
                                                            inferExprKind,
                                                            out,
                                                            &error));
  CHECK(error.empty());
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int64);
  CHECK(out.errorType == "FileError");

  primec::SemanticProgram missingSemanticProgram;
  const auto missingTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  out = {};
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(mapExpr,
                                                                  locals,
                                                                  resolveMethodCall,
                                                                  resolveDefinitionCall,
                                                                  lookupReturnInfo,
                                                                  inferExprKind,
                                                                  out,
                                                                  &error));
  CHECK(error == "missing semantic-product query fact: map");

  primec::SemanticProgram incompleteSemanticProgram;
  incompleteSemanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "map",
      .queryTypeText = "Result<i64, FileError>",
      .bindingTypeText = "Result<i64, FileError>",
      .receiverBindingTypeText = "",
      .hasResultType = true,
      .resultTypeHasValue = true,
      .resultValueType = "",
      .resultErrorType = "FileError",
      .sourceLine = 12,
      .sourceColumn = 5,
      .semanticNodeId = 771,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(incompleteSemanticProgram, "/Result/map"),
  });
  incompleteSemanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
      771, 0);
  const auto incompleteTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&incompleteSemanticProgram);
  hirCallTargets.refresh(incompleteSemanticProgram);
  out = {};
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(mapExpr,
                                                                  locals,
                                                                  resolveMethodCall,
                                                                  resolveDefinitionCall,
                                                                  lookupReturnInfo,
                                                                  inferExprKind,
                                                                  out,
                                                                  &error));
  CHECK(error == "incomplete semantic-product query fact: map");
}

TEST_CASE("ir lowerer result helpers resolve packed error struct Result combinator metadata") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo sourceResult;
  sourceResult.isResult = true;
  sourceResult.resultHasValue = true;
  sourceResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  sourceResult.resultErrorType = "FileError";
  locals.emplace("sourceResult", sourceResult);
  locals.emplace("leftResult", sourceResult);
  locals.emplace("rightResult", sourceResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr sourceResultExpr;
  sourceResultExpr.setKind(primec::Expr::Kind::Name);
  sourceResultExpr.setName("sourceResult");

  primec::Expr leftResultExpr;
  leftResultExpr.setKind(primec::Expr::Kind::Name);
  leftResultExpr.setName("leftResult");

  primec::Expr rightResultExpr;
  rightResultExpr.setKind(primec::Expr::Kind::Name);
  rightResultExpr.setName("rightResult");

  primec::Expr valueParamExpr;
  valueParamExpr.setKind(primec::Expr::Kind::Name);
  valueParamExpr.setName("value");

  primec::Expr leftParamExpr;
  leftParamExpr.setKind(primec::Expr::Kind::Name);
  leftParamExpr.setName("left");

  primec::Expr rightParamExpr;
  rightParamExpr.setKind(primec::Expr::Kind::Name);
  rightParamExpr.setName("right");

  primec::Expr containerCtorExpr;
  containerCtorExpr.setKind(primec::Expr::Kind::Call);
  containerCtorExpr.setName("ContainerError");
  containerCtorExpr.mutableArgs() = {valueParamExpr};

  primec::Expr mapLambdaExpr;
  mapLambdaExpr.isLambda = true;
  mapLambdaExpr.mutableArgs().push_back(valueParamExpr);
  mapLambdaExpr.mutableBodyArguments().push_back(containerCtorExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceResultExpr, mapLambdaExpr};

  primec::Expr imageCtorExpr;
  imageCtorExpr.setKind(primec::Expr::Kind::Call);
  imageCtorExpr.setName("ImageError");
  imageCtorExpr.mutableArgs() = {valueParamExpr};

  primec::Expr okImageExpr;
  okImageExpr.setKind(primec::Expr::Kind::Call);
  okImageExpr.isMethodCall = true;
  okImageExpr.setName("ok");
  okImageExpr.mutableArgs() = {resultName, imageCtorExpr};

  primec::Expr andThenLambdaExpr;
  andThenLambdaExpr.isLambda = true;
  andThenLambdaExpr.mutableArgs().push_back(valueParamExpr);
  andThenLambdaExpr.mutableBodyArguments().push_back(okImageExpr);

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceResultExpr, andThenLambdaExpr};

  primec::Expr plusExpr;
  plusExpr.setKind(primec::Expr::Kind::Call);
  plusExpr.setName("plus");
  plusExpr.mutableArgs() = {leftParamExpr, rightParamExpr};

  primec::Expr gfxCtorExpr;
  gfxCtorExpr.setKind(primec::Expr::Kind::Call);
  gfxCtorExpr.setName("GfxError");
  gfxCtorExpr.mutableArgs() = {plusExpr};

  primec::Expr map2LambdaExpr;
  map2LambdaExpr.isLambda = true;
  map2LambdaExpr.mutableArgs() = {leftParamExpr, rightParamExpr};
  map2LambdaExpr.mutableBodyArguments().push_back(gfxCtorExpr);

  primec::Expr map2Expr;
  map2Expr.setKind(primec::Expr::Kind::Call);
  map2Expr.isMethodCall = true;
  map2Expr.setName("map2");
  map2Expr.mutableArgs() = {resultName, leftResultExpr, rightResultExpr, map2LambdaExpr};

  auto resolveMethodCall = primec::validation_test_support::noMethodDefinition;

  auto resolveDefinitionCall = primec::validation_test_support::noDefinitionCall;

  auto lookupReturnInfo = primec::validation_test_support::noReturnInfo;
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                          const primec::ir_lowerer::LocalMap &localsIn) {
    if (expr.kind() == primec::Expr::Kind::Name) {
      auto localIt = localsIn.find(expr.name());
      if (localIt != localsIn.end()) {
        return localIt->second.valueKind;
      }
    }
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "plus") {
      return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueStructType == "/std/collections/ContainerError");
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueStructType == "/std/image/ImageError");
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      map2Expr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueStructType == "/std/gfx/GfxError");
  CHECK(out.errorType == "FileError");
}

TEST_CASE("ir lowerer result helpers resolve parser-shaped packed error struct Result combinator metadata") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo sourceResult;
  sourceResult.isResult = true;
  sourceResult.resultHasValue = true;
  sourceResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  sourceResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  sourceResult.resultErrorType = "FileError";
  locals.emplace("sourceResult", sourceResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr sourceResultExpr;
  sourceResultExpr.setKind(primec::Expr::Kind::Name);
  sourceResultExpr.setName("sourceResult");

  primec::Expr leftResultExpr;
  leftResultExpr.setKind(primec::Expr::Kind::Name);
  leftResultExpr.setName("leftResult");

  primec::Expr rightResultExpr;
  rightResultExpr.setKind(primec::Expr::Kind::Name);
  rightResultExpr.setName("rightResult");

  primec::Expr valueParamExpr;
  valueParamExpr.setKind(primec::Expr::Kind::Name);
  valueParamExpr.setName("value");

  primec::Expr leftParamExpr;
  leftParamExpr.setKind(primec::Expr::Kind::Name);
  leftParamExpr.setName("left");

  primec::Expr rightParamExpr;
  rightParamExpr.setKind(primec::Expr::Kind::Name);
  rightParamExpr.setName("right");

  primec::Expr containerCtorExpr;
  containerCtorExpr.setKind(primec::Expr::Kind::Call);
  containerCtorExpr.setName("ContainerError");
  containerCtorExpr.setNamespacePrefix("/std/collections");
  containerCtorExpr.mutableArgs() = {valueParamExpr};

  primec::Expr mapLambdaExpr;
  mapLambdaExpr.isLambda = true;
  mapLambdaExpr.mutableArgs().push_back(valueParamExpr);
  mapLambdaExpr.mutableBodyArguments().push_back(containerCtorExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceResultExpr, mapLambdaExpr};

  primec::Expr imageCtorExpr;
  imageCtorExpr.setKind(primec::Expr::Kind::Call);
  imageCtorExpr.setName("ImageError");
  imageCtorExpr.setNamespacePrefix("/std/image");
  imageCtorExpr.mutableArgs() = {valueParamExpr};

  primec::Expr okImageExpr;
  okImageExpr.setKind(primec::Expr::Kind::Call);
  okImageExpr.isMethodCall = true;
  okImageExpr.setName("ok");
  okImageExpr.mutableArgs() = {resultName, imageCtorExpr};

  primec::Expr andThenLambdaExpr;
  andThenLambdaExpr.isLambda = true;
  andThenLambdaExpr.mutableArgs().push_back(valueParamExpr);
  andThenLambdaExpr.mutableBodyArguments().push_back(okImageExpr);

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceResultExpr, andThenLambdaExpr};

  primec::ir_lowerer::LocalInfo leftResult = sourceResult;
  locals.emplace("leftResult", leftResult);
  primec::ir_lowerer::LocalInfo rightResult = sourceResult;
  locals.emplace("rightResult", rightResult);

  primec::Expr plusExpr;
  plusExpr.setKind(primec::Expr::Kind::Call);
  plusExpr.setName("plus");
  plusExpr.mutableArgs() = {leftParamExpr, rightParamExpr};

  primec::Expr gfxCtorExpr;
  gfxCtorExpr.setKind(primec::Expr::Kind::Call);
  gfxCtorExpr.setName("GfxError");
  gfxCtorExpr.setNamespacePrefix("/std/gfx");
  gfxCtorExpr.mutableArgs() = {plusExpr};

  primec::Expr map2LambdaExpr;
  map2LambdaExpr.isLambda = true;
  map2LambdaExpr.mutableArgs() = {leftParamExpr, rightParamExpr};
  map2LambdaExpr.mutableBodyArguments().push_back(gfxCtorExpr);

  primec::Expr map2Expr;
  map2Expr.setKind(primec::Expr::Kind::Call);
  map2Expr.isMethodCall = true;
  map2Expr.setName("map2");
  map2Expr.mutableArgs() = {resultName, leftResultExpr, rightResultExpr, map2LambdaExpr};

  auto resolveMethodCall = primec::validation_test_support::noMethodDefinition;

  auto resolveDefinitionCall = primec::validation_test_support::noDefinitionCall;

  auto lookupReturnInfo = primec::validation_test_support::noReturnInfo;
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                          const primec::ir_lowerer::LocalMap &localsIn) {
    if (expr.kind() == primec::Expr::Kind::Name) {
      auto localIt = localsIn.find(expr.name());
      if (localIt != localsIn.end()) {
        return localIt->second.valueKind;
      }
    }
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "plus") {
      return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    }
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.valueStructType == "/std/collections/ContainerError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.valueStructType == "/std/image/ImageError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      map2Expr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.valueStructType == "/std/gfx/GfxError");
}

TEST_CASE("ir lowerer result helpers resolve function-returned array Result payload metadata") {
  primec::Definition makeNumbersDef;
  makeNumbersDef.fullPath = "/make_numbers";

  primec::Expr makeNumbersExpr;
  makeNumbersExpr.setKind(primec::Expr::Kind::Call);
  makeNumbersExpr.setName("make_numbers");

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "make_numbers") {
      return &makeNumbersDef;
    }
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &infoOut) {
    if (path != "/make_numbers") {
      return false;
    }
    infoOut = primec::ir_lowerer::ReturnInfo{};
    infoOut.isResult = true;
    infoOut.resultHasValue = true;
    infoOut.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    infoOut.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Array;
    infoOut.resultErrorType = "FileError";
    return true;
  };
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                          const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeNumbersExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Array);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "FileError");
}

TEST_CASE("ir lowerer result helpers resolve function-returned map Result payload metadata") {
  primec::Definition makeValuesDef;
  makeValuesDef.fullPath = "/make_values";

  primec::Expr makeValuesExpr;
  makeValuesExpr.setKind(primec::Expr::Kind::Call);
  makeValuesExpr.setName("make_values");

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "make_values") {
      return &makeValuesDef;
    }
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &infoOut) {
    if (path != "/make_values") {
      return false;
    }
    infoOut = primec::ir_lowerer::ReturnInfo{};
    infoOut.isResult = true;
    infoOut.resultHasValue = true;
    infoOut.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    infoOut.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Value;
    infoOut.resultValueMapKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    infoOut.resultErrorType = "FileError";
    return true;
  };
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                          const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeValuesExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueMapKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "FileError");
}

TEST_CASE("ir lowerer result helpers resolve function-returned Buffer Result payload metadata") {
  primec::Definition makeBufferDef;
  makeBufferDef.fullPath = "/make_buffer";

  primec::Expr makeBufferExpr;
  makeBufferExpr.setKind(primec::Expr::Kind::Call);
  makeBufferExpr.setName("make_buffer");

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "make_buffer") {
      return &makeBufferDef;
    }
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &infoOut) {
    if (path != "/make_buffer") {
      return false;
    }
    infoOut = primec::ir_lowerer::ReturnInfo{};
    infoOut.isResult = true;
    infoOut.resultHasValue = true;
    infoOut.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
    infoOut.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
    infoOut.resultErrorType = "GfxError";
    return true;
  };
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                          const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeBufferExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "GfxError");
}

TEST_CASE("ir lowerer result helpers build locals-aware resolver adapters") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localResult;
  localResult.isResult = true;
  localResult.resultHasValue = false;
  localResult.resultErrorType = "LocalError";
  locals.emplace("resultLocal", localResult);

  primec::Expr localNameExpr;
  localNameExpr.setKind(primec::Expr::Kind::Name);
  localNameExpr.setName("resultLocal");

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  const auto resolveResultExprInfo = primec::ir_lowerer::makeResolveResultExprInfoFromLocals(
      resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind);

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(resolveResultExprInfo(localNameExpr, locals, out));
  CHECK(out.isResult);
  CHECK_FALSE(out.hasValue);
  CHECK(out.errorType == "LocalError");

  primec::Expr unknownName;
  unknownName.setKind(primec::Expr::Kind::Name);
  unknownName.setName("missing");
  CHECK_FALSE(resolveResultExprInfo(unknownName, locals, out));
}

TEST_CASE("ir lowerer result helpers resolve indexed args-pack Result expressions") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo resultPack;
  resultPack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  resultPack.isArgsPack = true;
  resultPack.isResult = true;
  resultPack.resultHasValue = true;
  resultPack.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  resultPack.resultErrorType = "ParseError";
  locals.emplace("values", resultPack);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesName, indexExpr};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      accessExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "ParseError");
}

TEST_CASE("ir lowerer result helpers use semantic local Result source facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addBindingFact = [](primec::SemanticProgram &semanticProgram,
                           uint64_t semanticNodeId,
                           const std::string &name,
                           const std::string &bindingTypeText) {
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
        .scopePath = "/main",
        .siteKind = "local",
        .name = name,
        .bindingTypeText = bindingTypeText,
        .isMutable = false,
        .isEntryArgString = false,
        .isUnsafeReference = false,
        .referenceRoot = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .siteKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "local"),
        .nameId = primec::semanticProgramInternCallTargetString(semanticProgram, name),
        .resolvedPathId = primec::InvalidSymbolId,
        .bindingTypeTextId =
            primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addLocalAutoFact = [](primec::SemanticProgram &semanticProgram,
                             uint64_t semanticNodeId,
                             const std::string &bindingName,
                             const std::string &bindingTypeText) {
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(primec::SemanticProgramLocalAutoFact{
        .scopePath = "/main",
        .bindingName = bindingName,
        .bindingTypeText = bindingTypeText,
        .initializerBindingTypeText = bindingTypeText,
        .initializerReceiverBindingTypeText = "",
        .initializerQueryTypeText = "",
        .initializerResultHasValue = false,
        .initializerResultValueType = "",
        .initializerResultErrorType = "",
        .initializerHasTry = false,
        .initializerTryOperandResolvedPath = "",
        .initializerTryOperandBindingTypeText = "",
        .initializerTryOperandReceiverBindingTypeText = "",
        .initializerTryOperandQueryTypeText = "",
        .initializerTryValueType = "",
        .initializerTryErrorType = "",
        .initializerTryContextReturnKind = "",
        .initializerTryOnErrorHandlerPath = "",
        .initializerTryOnErrorErrorType = "",
        .initializerTryOnErrorBoundArgCount = 0,
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .initializerDirectCallResolvedPath = "",
        .initializerDirectCallReturnKind = "",
        .initializerMethodCallResolvedPath = "",
        .initializerMethodCallReturnKind = "",
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .bindingNameId = primec::semanticProgramInternCallTargetString(semanticProgram, bindingName),
        .bindingTypeTextId =
            primec::semanticProgramInternCallTargetString(semanticProgram, bindingTypeText),
    });
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeNameExpr = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeDereferenceExpr = [](primec::Expr target) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("dereference");
    expr.mutableArgs() = {target};
    return expr;
  };

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::SemanticProgram semanticProgram;
  addBindingFact(semanticProgram, 8901, "status", "Result<bool, FileError>");
  addBindingFact(semanticProgram, 8902, "status", "i32");
  addLocalAutoFact(semanticProgram, 8903, "autoStatus", "Result<FileError>");
  addBindingFact(semanticProgram, 8904, "statusRef", "Reference<Result<bool, FileError>>");
  addBindingFact(semanticProgram, 8905, "statusRef", "Reference<i32>");
  const std::string generatedStdlibResultPath =
      "/std/result/Result__arity2__t123456";
  addBindingFact(semanticProgram, 8906, "stdlibStatus", generatedStdlibResultPath);
  semanticProgram.sumVariantMetadata.push_back(primec::SemanticProgramSumVariantMetadata{
      .sumPath = generatedStdlibResultPath,
      .variantName = "ok",
      .variantIndex = 0,
      .tagValue = 0,
      .hasPayload = true,
      .payloadTypeText = "i32",
  });
  semanticProgram.sumVariantMetadata.push_back(primec::SemanticProgramSumVariantMetadata{
      .sumPath = generatedStdlibResultPath,
      .variantName = "error",
      .variantIndex = 1,
      .tagValue = 1,
      .hasPayload = true,
      .payloadTypeText = "MyError",
  });
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LocalInfo staleResult;
  staleResult.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleResult.isResult = true;
  staleResult.resultHasValue = true;
  staleResult.resultValueKind = ValueKind::Int32;
  staleResult.resultErrorType = "ParseError";

  primec::ir_lowerer::LocalInfo staleReferenceResult = staleResult;
  staleReferenceResult.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("status", staleResult);
  staleLocals.emplace("autoStatus", staleResult);
  staleLocals.emplace("statusRef", staleReferenceResult);

  std::string error;
  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeNameExpr("status", 8901),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Bool);
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeNameExpr("status", 8902),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(error.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeNameExpr("autoStatus", 8903),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK_FALSE(out.hasValue);
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeNameExpr("stdlibStatus", 8906),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int32);
  CHECK(out.errorType == "MyError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeNameExpr("statusRef", 8904)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Bool);
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeNameExpr("statusRef", 8905)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(error.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeNameExpr("statusRef", 0)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int32);
  CHECK(out.errorType == "ParseError");
}

TEST_CASE("ir lowerer result helpers use semantic indexed args-pack Result facts") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  auto addQueryResultFact = [](primec::SemanticProgram &semanticProgram,
                               uint64_t semanticNodeId,
                               const std::string &resultValueType,
                               const std::string &resultErrorType) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "at",
        .queryTypeText = "",
        .bindingTypeText = "",
        .receiverBindingTypeText = "",
        .hasResultType = true,
        .resultTypeHasValue = true,
        .resultValueType = resultValueType,
        .resultErrorType = resultErrorType,
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "at"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/at"),
        .resultValueTypeId = primec::semanticProgramInternCallTargetString(semanticProgram, resultValueType),
        .resultErrorTypeId = primec::semanticProgramInternCallTargetString(semanticProgram, resultErrorType),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto addQueryTypeFact = [](primec::SemanticProgram &semanticProgram,
                             uint64_t semanticNodeId,
                             const std::string &queryTypeText) {
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
        .scopePath = "/main",
        .callName = "at",
        .queryTypeText = queryTypeText,
        .bindingTypeText = queryTypeText,
        .receiverBindingTypeText = "",
        .hasResultType = false,
        .resultTypeHasValue = false,
        .resultValueType = "",
        .resultErrorType = "",
        .sourceLine = 0,
        .sourceColumn = 0,
        .semanticNodeId = semanticNodeId,
        .provenanceHandle = 0,
        .scopePathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main"),
        .callNameId = primec::semanticProgramInternCallTargetString(semanticProgram, "at"),
        .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/main/at"),
        .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
        .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, queryTypeText),
    });
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(
        semanticNodeId, index);
  };

  auto makeNameExpr = [](const std::string &name) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    return expr;
  };

  auto makeIndexExpr = [] {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Literal);
    expr.setLiteralValue(0);
    return expr;
  };

  auto makeAtExpr = [&](uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("at");
    expr.mutableArgs() = {makeNameExpr("values"), makeIndexExpr()};
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };

  auto makeDereferenceExpr = [](primec::Expr target) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("dereference");
    expr.mutableArgs() = {target};
    return expr;
  };

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::SemanticProgram semanticProgram;
  addQueryResultFact(semanticProgram, 8801, "bool", "FileError");
  addQueryTypeFact(semanticProgram, 8802, "i32");
  addQueryResultFact(semanticProgram, 8803, "bool", "FileError");
  addQueryTypeFact(semanticProgram, 8804, "i32");
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LocalInfo staleResultPack;
  staleResultPack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  staleResultPack.isArgsPack = true;
  staleResultPack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  staleResultPack.isResult = true;
  staleResultPack.resultHasValue = true;
  staleResultPack.resultValueKind = ValueKind::Int32;
  staleResultPack.resultErrorType = "ParseError";

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("values", staleResultPack);

  std::string error;
  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeAtExpr(8801),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Bool);
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeAtExpr(8802),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(error.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeAtExpr(8803)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Bool);
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeAtExpr(8804)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(error.empty());

  addQueryTypeFact(semanticProgram, 8805, "Reference<Result<bool, FileError>>");
  hirCallTargets.refresh(semanticProgram);
  const auto semanticIndexWithPointerLikeResult =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeAtExpr(8805)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out,
      &error));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Bool);
  CHECK(out.errorType == "FileError");

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      makeDereferenceExpr(makeAtExpr(0)),
      staleLocals,
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int32);
  CHECK(out.errorType == "ParseError");
}

TEST_CASE("ir lowerer result helpers resolve indexed args-pack file handle method results") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo handlePack;
  handlePack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  handlePack.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  handlePack.isArgsPack = true;
  handlePack.isFileHandle = true;
  handlePack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  locals.emplace("values", handlePack);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesName, indexExpr};

  primec::Expr lineExpr;
  lineExpr.setKind(primec::Expr::Kind::StringLiteral);
  lineExpr.setStringValue("msg");

  primec::Expr writeExpr;
  writeExpr.setKind(primec::Expr::Kind::Call);
  writeExpr.isMethodCall = true;
  writeExpr.setName("write_line");
  writeExpr.mutableArgs() = {accessExpr, lineExpr};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      writeExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK_FALSE(out.isResult);
  CHECK_FALSE(out.hasValue);
  CHECK(out.errorType.empty());

  primec::Expr wrappedWriteExpr = writeExpr;
  wrappedWriteExpr.mutableArgs() = {accessExpr, lineExpr};

  primec::ir_lowerer::ResultExprInfo wrappedOut;
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      wrappedWriteExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, wrappedOut));
  CHECK_FALSE(wrappedOut.isResult);
  CHECK_FALSE(wrappedOut.hasValue);
  CHECK(wrappedOut.errorType.empty());
}

TEST_CASE("ir lowerer result helpers resolve indexed borrowed args-pack file handle method results") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo handlePack;
  handlePack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  handlePack.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  handlePack.isArgsPack = true;
  handlePack.isFileHandle = true;
  handlePack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  locals.emplace("values", handlePack);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesName, indexExpr};

  primec::Expr derefExpr;
  derefExpr.setKind(primec::Expr::Kind::Call);
  derefExpr.setName("dereference");
  derefExpr.mutableArgs() = {accessExpr};

  primec::Expr lineExpr;
  lineExpr.setKind(primec::Expr::Kind::StringLiteral);
  lineExpr.setStringValue("msg");

  primec::Expr writeExpr;
  writeExpr.setKind(primec::Expr::Kind::Call);
  writeExpr.isMethodCall = true;
  writeExpr.setName("write_line");
  writeExpr.mutableArgs() = {derefExpr, lineExpr};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      writeExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK_FALSE(out.isResult);
  CHECK_FALSE(out.hasValue);
  CHECK(out.errorType.empty());

  primec::Expr wrappedWriteExpr = writeExpr;
  wrappedWriteExpr.mutableArgs() = {accessExpr, lineExpr};

  primec::ir_lowerer::ResultExprInfo wrappedOut;
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      wrappedWriteExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, wrappedOut));
  CHECK_FALSE(wrappedOut.isResult);
  CHECK_FALSE(wrappedOut.hasValue);
  CHECK(wrappedOut.errorType.empty());
}

TEST_SUITE_END();
