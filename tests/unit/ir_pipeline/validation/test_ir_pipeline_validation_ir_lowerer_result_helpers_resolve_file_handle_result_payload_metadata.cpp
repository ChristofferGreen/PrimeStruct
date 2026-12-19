#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer result helpers resolve file handle Result payload metadata") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo fileLocal;
  fileLocal.isFileHandle = true;
  fileLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("file", fileLocal);

  primec::ir_lowerer::LocalInfo resultLocal;
  resultLocal.isResult = true;
  resultLocal.resultHasValue = true;
  resultLocal.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  resultLocal.resultValueIsFileHandle = true;
  resultLocal.resultErrorType = "FileError";
  locals.emplace("source", resultLocal);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr fileExpr;
  fileExpr.setKind(primec::Expr::Kind::Name);
  fileExpr.setName("file");

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, fileExpr};

  primec::Expr fileCtorExpr;
  fileCtorExpr.setKind(primec::Expr::Kind::Call);
  fileCtorExpr.setName("File");

  primec::Expr okCtorExpr = okExpr;
  okCtorExpr.mutableArgs() = {resultName, fileCtorExpr};

  primec::Expr scopedFileCtorExpr = fileCtorExpr;
  scopedFileCtorExpr.setNamespacePrefix("/std/file");

  primec::Expr scopedOkCtorExpr = okExpr;
  scopedOkCtorExpr.mutableArgs() = {resultName, scopedFileCtorExpr};

  primec::Expr sourceExpr;
  sourceExpr.setKind(primec::Expr::Kind::Name);
  sourceExpr.setName("source");

  primec::Expr paramExpr;
  paramExpr.setKind(primec::Expr::Kind::Name);
  paramExpr.setName("opened");

  primec::Expr lambdaExpr;
  lambdaExpr.isLambda = true;
  lambdaExpr.mutableArgs().push_back(paramExpr);
  lambdaExpr.mutableBodyArguments().push_back(paramExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceExpr, lambdaExpr};

  primec::Expr okParamExpr;
  okParamExpr.setKind(primec::Expr::Kind::Call);
  okParamExpr.isMethodCall = true;
  okParamExpr.setName("ok");
  okParamExpr.mutableArgs() = {resultName, paramExpr};

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceExpr, lambdaExpr};
  andThenExpr.mutableArgs()[2].mutableBodyArguments().clear();
  andThenExpr.mutableArgs()[2].mutableBodyArguments().push_back(okParamExpr);

  primec::ir_lowerer::LocalInfo otherResultLocal = resultLocal;
  locals.emplace("other", otherResultLocal);

  primec::Expr otherExpr;
  otherExpr.setKind(primec::Expr::Kind::Name);
  otherExpr.setName("other");

  primec::Expr leftParamExpr;
  leftParamExpr.setKind(primec::Expr::Kind::Name);
  leftParamExpr.setName("left");

  primec::Expr rightParamExpr;
  rightParamExpr.setKind(primec::Expr::Kind::Name);
  rightParamExpr.setName("right");

  primec::Expr map2LambdaExpr;
  map2LambdaExpr.isLambda = true;
  map2LambdaExpr.mutableArgs() = {leftParamExpr, rightParamExpr};
  map2LambdaExpr.mutableBodyArguments().push_back(leftParamExpr);

  primec::Expr map2Expr;
  map2Expr.setKind(primec::Expr::Kind::Call);
  map2Expr.isMethodCall = true;
  map2Expr.setName("map2");
  map2Expr.mutableArgs() = {resultName, sourceExpr, otherExpr, map2LambdaExpr};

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
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okCtorExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      scopedOkCtorExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      map2Expr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());
}

TEST_CASE("ir lowerer result helpers prefer file handles over stale struct paths") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo fileLocal;
  fileLocal.isFileHandle = true;
  fileLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  fileLocal.structTypeName = "/std/file/File<Read>";
  locals.emplace("file", fileLocal);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr fileExpr;
  fileExpr.setKind(primec::Expr::Kind::Name);
  fileExpr.setName("file");

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, fileExpr};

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
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());
}

TEST_CASE("ir lowerer result helpers preserve semantic-id file handle payload metadata") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo fileLocal;
  fileLocal.isFileHandle = true;
  fileLocal.valueKind = ValueKind::Int64;
  locals.emplace("file", fileLocal);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr fileExpr;
  fileExpr.setKind(primec::Expr::Kind::Name);
  fileExpr.setName("file");
  fileExpr.semanticNodeId = 701;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, fileExpr};

  primec::Expr paramExpr;
  paramExpr.setKind(primec::Expr::Kind::Name);
  paramExpr.setName("opened");
  paramExpr.semanticNodeId = 702;

  primec::Expr lambdaExpr;
  lambdaExpr.isLambda = true;
  lambdaExpr.mutableArgs().push_back(paramExpr);
  lambdaExpr.mutableBodyArguments().push_back(paramExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, okExpr, lambdaExpr};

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
  bool fallbackCalled = false;
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind =
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        fallbackCalled = true;
        return ValueKind::Unknown;
      };
  primec::SemanticProgram semanticProgram;
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(okExpr,
                                                            locals,
                                                            resolveMethodCall,
                                                            resolveDefinitionCall,
                                                            lookupReturnInfo,
                                                            inferExprKind,
                                                            out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());
  CHECK_FALSE(fallbackCalled);

  out = {};
  fallbackCalled = false;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(mapExpr,
                                                            locals,
                                                            resolveMethodCall,
                                                            resolveDefinitionCall,
                                                            lookupReturnInfo,
                                                            inferExprKind,
                                                            out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.valueStructType.empty());
  CHECK_FALSE(fallbackCalled);
}

TEST_CASE("ir lowerer result helpers resolve array and vector Result payload metadata") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo arrayLocal;
  arrayLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  arrayLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("numbers", arrayLocal);

  primec::ir_lowerer::LocalInfo arrayResult;
  arrayResult.isResult = true;
  arrayResult.resultHasValue = true;
  arrayResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  arrayResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Array;
  arrayResult.resultErrorType = "FileError";
  locals.emplace("sourceArray", arrayResult);

  primec::ir_lowerer::LocalInfo vectorResult;
  vectorResult.isResult = true;
  vectorResult.resultHasValue = true;
  vectorResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  vectorResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  vectorResult.resultErrorType = "FileError";
  locals.emplace("sourceVector", vectorResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr numbersExpr;
  numbersExpr.setKind(primec::Expr::Kind::Name);
  numbersExpr.setName("numbers");

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, numbersExpr};

  primec::Expr sourceArrayExpr;
  sourceArrayExpr.setKind(primec::Expr::Kind::Name);
  sourceArrayExpr.setName("sourceArray");

  primec::Expr arrayParamExpr;
  arrayParamExpr.setKind(primec::Expr::Kind::Name);
  arrayParamExpr.setName("value");

  primec::Expr mapLambdaExpr;
  mapLambdaExpr.isLambda = true;
  mapLambdaExpr.mutableArgs().push_back(arrayParamExpr);
  mapLambdaExpr.mutableBodyArguments().push_back(arrayParamExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceArrayExpr, mapLambdaExpr};

  primec::Expr sourceVectorExpr;
  sourceVectorExpr.setKind(primec::Expr::Kind::Name);
  sourceVectorExpr.setName("sourceVector");

  primec::Expr vectorParamExpr;
  vectorParamExpr.setKind(primec::Expr::Kind::Name);
  vectorParamExpr.setName("items");

  primec::Expr okVectorExpr;
  okVectorExpr.setKind(primec::Expr::Kind::Call);
  okVectorExpr.isMethodCall = true;
  okVectorExpr.setName("ok");
  okVectorExpr.mutableArgs() = {resultName, vectorParamExpr};

  primec::Expr andThenLambdaExpr;
  andThenLambdaExpr.isLambda = true;
  andThenLambdaExpr.mutableArgs().push_back(vectorParamExpr);
  andThenLambdaExpr.mutableBodyArguments().push_back(okVectorExpr);

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceVectorExpr, andThenLambdaExpr};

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
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Array);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Array);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer result helpers resolve Buffer Result payload metadata") {
  primec::ir_lowerer::LocalMap locals;

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr bufferCtorExpr;
  bufferCtorExpr.setKind(primec::Expr::Kind::Call);
  bufferCtorExpr.setName("Buffer");
  bufferCtorExpr.mutableTemplateArgs().push_back("i32");
  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.setLiteralValue(3);
  bufferCtorExpr.mutableArgs().push_back(countExpr);

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, bufferCtorExpr};

  primec::Expr scopedBufferCtorExpr = bufferCtorExpr;
  scopedBufferCtorExpr.setNamespacePrefix("/std/gfx");

  primec::Expr scopedOkExpr = okExpr;
  scopedOkExpr.mutableArgs() = {resultName, scopedBufferCtorExpr};

  primec::ir_lowerer::LocalInfo bufferResult;
  bufferResult.isResult = true;
  bufferResult.resultHasValue = true;
  bufferResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  bufferResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferResult.resultErrorType = "GfxError";
  locals.emplace("sourceBuffer", bufferResult);
  locals.emplace("sourceBufferRight", bufferResult);

  primec::Expr sourceBufferExpr;
  sourceBufferExpr.setKind(primec::Expr::Kind::Name);
  sourceBufferExpr.setName("sourceBuffer");

  primec::Expr sourceBufferRightExpr;
  sourceBufferRightExpr.setKind(primec::Expr::Kind::Name);
  sourceBufferRightExpr.setName("sourceBufferRight");

  primec::Expr bufferParamExpr;
  bufferParamExpr.setKind(primec::Expr::Kind::Name);
  bufferParamExpr.setName("value");

  primec::Expr mapLambdaExpr;
  mapLambdaExpr.isLambda = true;
  mapLambdaExpr.mutableArgs().push_back(bufferParamExpr);
  mapLambdaExpr.mutableBodyArguments().push_back(bufferParamExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceBufferExpr, mapLambdaExpr};

  primec::Expr okBufferExpr;
  okBufferExpr.setKind(primec::Expr::Kind::Call);
  okBufferExpr.isMethodCall = true;
  okBufferExpr.setName("ok");
  okBufferExpr.mutableArgs() = {resultName, bufferParamExpr};

  primec::Expr andThenLambdaExpr;
  andThenLambdaExpr.isLambda = true;
  andThenLambdaExpr.mutableArgs().push_back(bufferParamExpr);
  andThenLambdaExpr.mutableBodyArguments().push_back(okBufferExpr);

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceBufferExpr, andThenLambdaExpr};

  primec::Expr leftParamExpr;
  leftParamExpr.setKind(primec::Expr::Kind::Name);
  leftParamExpr.setName("left");

  primec::Expr rightParamExpr;
  rightParamExpr.setKind(primec::Expr::Kind::Name);
  rightParamExpr.setName("right");

  primec::Expr map2LambdaExpr;
  map2LambdaExpr.isLambda = true;
  map2LambdaExpr.mutableArgs().push_back(leftParamExpr);
  map2LambdaExpr.mutableArgs().push_back(rightParamExpr);
  map2LambdaExpr.mutableBodyArguments().push_back(rightParamExpr);

  primec::Expr map2Expr;
  map2Expr.setKind(primec::Expr::Kind::Call);
  map2Expr.isMethodCall = true;
  map2Expr.setName("map2");
  map2Expr.mutableArgs() = {resultName, sourceBufferExpr, sourceBufferRightExpr, map2LambdaExpr};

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
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      scopedOkExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      map2Expr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer result helpers resolve map Result payload metadata") {
  primec::ir_lowerer::LocalMap locals;

  primec::ir_lowerer::LocalInfo mapLocal;
  mapLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapLocal.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapLocal.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("values", mapLocal);

  primec::ir_lowerer::LocalInfo mapResult;
  mapResult.isResult = true;
  mapResult.resultHasValue = true;
  mapResult.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapResult.resultValueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapResult.resultValueMapKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapResult.resultErrorType = "FileError";
  locals.emplace("sourceMap", mapResult);
  locals.emplace("sourceMapRight", mapResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr directMapCtorExpr;
  directMapCtorExpr.setKind(primec::Expr::Kind::Call);
  directMapCtorExpr.setName("map");
  directMapCtorExpr.setNamespacePrefix("/std/collections/map");
  directMapCtorExpr.mutableTemplateArgs() = {"i32", "i32"};

  primec::Expr okCtorExpr;
  okCtorExpr.setKind(primec::Expr::Kind::Call);
  okCtorExpr.isMethodCall = true;
  okCtorExpr.setName("ok");
  okCtorExpr.mutableArgs() = {resultName, directMapCtorExpr};

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, valuesExpr};

  primec::Expr sourceMapExpr;
  sourceMapExpr.setKind(primec::Expr::Kind::Name);
  sourceMapExpr.setName("sourceMap");

  primec::Expr sourceMapRightExpr;
  sourceMapRightExpr.setKind(primec::Expr::Kind::Name);
  sourceMapRightExpr.setName("sourceMapRight");

  primec::Expr mapParamExpr;
  mapParamExpr.setKind(primec::Expr::Kind::Name);
  mapParamExpr.setName("value");

  primec::Expr mapLambdaExpr;
  mapLambdaExpr.isLambda = true;
  mapLambdaExpr.mutableArgs().push_back(mapParamExpr);
  mapLambdaExpr.mutableBodyArguments().push_back(mapParamExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceMapExpr, mapLambdaExpr};

  primec::Expr okMapExpr;
  okMapExpr.setKind(primec::Expr::Kind::Call);
  okMapExpr.isMethodCall = true;
  okMapExpr.setName("ok");
  okMapExpr.mutableArgs() = {resultName, mapParamExpr};

  primec::Expr andThenLambdaExpr;
  andThenLambdaExpr.isLambda = true;
  andThenLambdaExpr.mutableArgs().push_back(mapParamExpr);
  andThenLambdaExpr.mutableBodyArguments().push_back(okMapExpr);

  primec::Expr andThenExpr;
  andThenExpr.setKind(primec::Expr::Kind::Call);
  andThenExpr.isMethodCall = true;
  andThenExpr.setName("and_then");
  andThenExpr.mutableArgs() = {resultName, sourceMapExpr, andThenLambdaExpr};

  primec::Expr leftParamExpr;
  leftParamExpr.setKind(primec::Expr::Kind::Name);
  leftParamExpr.setName("left");

  primec::Expr rightParamExpr;
  rightParamExpr.setKind(primec::Expr::Kind::Name);
  rightParamExpr.setName("right");

  primec::Expr map2LambdaExpr;
  map2LambdaExpr.isLambda = true;
  map2LambdaExpr.mutableArgs().push_back(leftParamExpr);
  map2LambdaExpr.mutableArgs().push_back(rightParamExpr);
  map2LambdaExpr.mutableBodyArguments().push_back(rightParamExpr);

  primec::Expr map2Expr;
  map2Expr.setKind(primec::Expr::Kind::Call);
  map2Expr.isMethodCall = true;
  map2Expr.setName("map2");
  map2Expr.mutableArgs() = {resultName, sourceMapExpr, sourceMapRightExpr, map2LambdaExpr};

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
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueMapKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okCtorExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueMapKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueMapKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      andThenExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueMapKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  out = {};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      map2Expr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueMapKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}


TEST_SUITE_END();
