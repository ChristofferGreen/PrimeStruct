#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

namespace {
primec::ir_lowerer::HirDefinitionPtr noResolveDefinition(const primec::ir_lowerer::HirExprView &) {
  return nullptr;
}
} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer result helpers try emit Result.why method calls") {
  using EmitResult = primec::ir_lowerer::ResultWhyMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("why");
  expr.setNamespacePrefix("/pkg");
  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");
  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("res");
  expr.mutableArgs() = {resultType, valueExpr};

  primec::Definition i32WhyDef;
  i32WhyDef.fullPath = "/i32/why";
  i32WhyDef.parameters.resize(1);
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap{
      {"/i32/why", &i32WhyDef},
  };

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  int32_t tempCounter = 0;
  int allocCounter = 0;
  bool inlineCalled = false;
  bool fileErrorCalled = false;
  std::string error;

  CHECK(primec::ir_lowerer::tryEmitResultWhyCall(
            expr,
            locals,
            defMap,
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &out) {
              out = primec::ir_lowerer::ResultExprInfo{};
              out.isResult = true;
              out.hasValue = true;
              out.errorType = "AnyInt";
              return true;
            },
            noResolveDefinition,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&]() {
              ++allocCounter;
              return allocCounter;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            [&](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &path, primec::ir_lowerer::ReturnInfo &returnInfoOut) {
              if (path != "/i32/why") {
                return false;
              }
              returnInfoOut = primec::ir_lowerer::ReturnInfo{};
              returnInfoOut.kind = ValueKind::String;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &typeName) {
              if (typeName == "AnyInt") {
                return ValueKind::Int32;
              }
              return ValueKind::Unknown;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &callee,
                const primec::ir_lowerer::LocalMap &) {
              inlineCalled = true;
              CHECK(callee.fullPath == "/i32/why");
              return true;
            },
            [&](int32_t) {
              fileErrorCalled = true;
              return true;
            },
            &instructions,
            error) == EmitResult::Emitted);
  CHECK(inlineCalled);
  CHECK_FALSE(fileErrorCalled);

  primec::Expr nonResultExpr = expr;
  nonResultExpr.setName("map");
  CHECK(primec::ir_lowerer::tryEmitResultWhyCall(
            nonResultExpr,
            locals,
            defMap,
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &) { return false; },
            noResolveDefinition,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&]() { return 0; },
            [&](primec::IrOpcode, uint64_t) {},
            [&](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [&](int32_t) { return false; },
            nullptr,
            error) == EmitResult::NotHandled);

  primec::Expr invalidArgExpr = expr;
  invalidArgExpr.mutableArgs() = {resultType};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyCall(
            invalidArgExpr,
            locals,
            defMap,
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &) { return false; },
            noResolveDefinition,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&]() { return 0; },
            [&](primec::IrOpcode, uint64_t) {},
            [&](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [&](int32_t) { return false; },
            nullptr,
            error) == EmitResult::Error);
  CHECK(error == "Result.why requires exactly one argument");
}

TEST_CASE("ir lowerer Result.why source queries prefer interned error ids") {
  using EmitResult = primec::ir_lowerer::ResultWhyMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("why");
  expr.setNamespacePrefix("/pkg");
  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");
  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Call);
  valueExpr.setName("makeStatus");
  valueExpr.setNamespacePrefix("/pkg");
  valueExpr.semanticNodeId = 9001;
  expr.mutableArgs() = {resultType, valueExpr};

  primec::Definition stdResultDef;
  stdResultDef.fullPath = "/std/result/Result";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap{
      {"/std/result/Result", &stdResultDef},
  };

  auto emitWithQueryErrorId =
      [&](const std::string &publishedErrorType,
          const std::string &copiedErrorType,
          std::vector<primec::IrInstruction> &instructions,
          std::string &error,
          bool &resolveDefinitionCalled,
          bool &fileErrorCalled) {
        primec::SemanticProgram semanticProgram;
        primec::SemanticProgramQueryFact queryFact;
        queryFact.scopePath = "/pkg";
        queryFact.callName = "makeStatus";
        queryFact.queryTypeText = "Result<Unit, " + copiedErrorType + ">";
        queryFact.bindingTypeText = queryFact.queryTypeText;
        queryFact.hasResultType = true;
        queryFact.resultTypeHasValue = false;
        queryFact.resultErrorType = copiedErrorType;
        queryFact.semanticNodeId = valueExpr.semanticNodeId;
        queryFact.resolvedPathId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                "/pkg/makeStatus");
        queryFact.queryTypeTextId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                queryFact.queryTypeText);
        queryFact.bindingTypeTextId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                queryFact.bindingTypeText);
        queryFact.resultErrorTypeId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                publishedErrorType);
        semanticProgram.queryFacts.push_back(queryFact);
        semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr
            .insert_or_assign(valueExpr.semanticNodeId, 0);
        HirCallTargetsScope hirCallTargets(semanticProgram);
        const primec::ir_lowerer::SemanticProductTargetAdapter targets =
            primec::ir_lowerer::buildSemanticProductTargetAdapter(
                &semanticProgram);

        primec::ir_lowerer::LocalMap locals;
        int32_t tempCounter = 0;
        int32_t nextTempLocal = 40;
        instructions.clear();
        error.clear();
        resolveDefinitionCalled = false;
        fileErrorCalled = false;

        return primec::ir_lowerer::tryEmitResultWhyCall(
            expr,
            locals,
            defMap,
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &out) {
              out = primec::ir_lowerer::ResultExprInfo{};
              out.isResult = true;
              out.hasValue = false;
              out.errorType = "FileError";
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              resolveDefinitionCalled = true;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &candidate,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(candidate.name() == "makeStatus");
              instructions.push_back({primec::IrOpcode::PushI64, 99});
              return true;
            },
            [&]() {
              ++nextTempLocal;
              return nextTempLocal;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            [](const std::string &) { return 77; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &typeName) {
              if (typeName == "FileError") {
                return ValueKind::Int32;
              }
              return ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [&](int32_t) {
              fileErrorCalled = true;
              return true;
            },
            &instructions,
            error);
      };

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool resolveDefinitionCalled = false;
  bool fileErrorCalled = false;
  CHECK(emitWithQueryErrorId(
            "FileError",
            "CopiedStaleError",
            instructions,
            error,
            resolveDefinitionCalled,
            fileErrorCalled) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(resolveDefinitionCalled);
  CHECK(fileErrorCalled);
  CHECK_FALSE(instructions.empty());

  CHECK(emitWithQueryErrorId(
            "OtherError",
            "FileError",
            instructions,
            error,
            resolveDefinitionCalled,
            fileErrorCalled) == EmitResult::Error);
  CHECK(error == "stale semantic-product Result.why source query metadata: "
                 "makeStatus");
  CHECK_FALSE(resolveDefinitionCalled);
  CHECK_FALSE(fileErrorCalled);
}

TEST_CASE("ir lowerer Result.error source queries prefer interned error ids") {
  using EmitResult = primec::ir_lowerer::ResultErrorMethodCallEmitResult;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("error");
  expr.setNamespacePrefix("/pkg");
  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");
  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Call);
  valueExpr.setName("makeStatus");
  valueExpr.setNamespacePrefix("/pkg");
  valueExpr.semanticNodeId = 9002;
  expr.mutableArgs() = {resultType, valueExpr};

  primec::Definition stdResultDef;
  stdResultDef.fullPath = "/std/result/Result";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap{
      {"/std/result/Result", &stdResultDef},
  };

  auto emitWithQueryErrorId =
      [&](const std::string &publishedErrorType,
          const std::string &copiedErrorType,
          std::vector<primec::IrInstruction> &instructions,
          std::string &error,
          bool &resolveDefinitionCalled) {
        primec::SemanticProgram semanticProgram;
        primec::SemanticProgramQueryFact queryFact;
        queryFact.scopePath = "/pkg";
        queryFact.callName = "makeStatus";
        queryFact.queryTypeText = "Result<Unit, " + copiedErrorType + ">";
        queryFact.bindingTypeText = queryFact.queryTypeText;
        queryFact.hasResultType = true;
        queryFact.resultTypeHasValue = false;
        queryFact.resultErrorType = copiedErrorType;
        queryFact.semanticNodeId = valueExpr.semanticNodeId;
        queryFact.resolvedPathId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                "/pkg/makeStatus");
        queryFact.queryTypeTextId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                queryFact.queryTypeText);
        queryFact.bindingTypeTextId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                queryFact.bindingTypeText);
        queryFact.resultErrorTypeId =
            primec::semanticProgramInternCallTargetString(
                semanticProgram,
                publishedErrorType);
        semanticProgram.queryFacts.push_back(queryFact);
        semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr
            .insert_or_assign(valueExpr.semanticNodeId, 0);
        HirCallTargetsScope hirCallTargets(semanticProgram);
        const primec::ir_lowerer::SemanticProductTargetAdapter targets =
            primec::ir_lowerer::buildSemanticProductTargetAdapter(
                &semanticProgram);

        primec::ir_lowerer::LocalMap locals;
        int32_t nextTempLocal = 50;
        instructions.clear();
        error.clear();
        resolveDefinitionCalled = false;

        return primec::ir_lowerer::tryEmitResultErrorCall(
            expr,
            locals,
            defMap,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &out) {
              out = primec::ir_lowerer::ResultExprInfo{};
              out.isResult = true;
              out.hasValue = false;
              out.errorType = "FileError";
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              resolveDefinitionCalled = true;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &candidate,
                const primec::ir_lowerer::LocalMap &) {
              CHECK(candidate.name() == "makeStatus");
              instructions.push_back({primec::IrOpcode::PushI64, 101});
              return true;
            },
            [&]() {
              ++nextTempLocal;
              return nextTempLocal;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error);
      };

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  bool resolveDefinitionCalled = false;
  CHECK(emitWithQueryErrorId(
            "FileError",
            "CopiedStaleError",
            instructions,
            error,
            resolveDefinitionCalled) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(resolveDefinitionCalled);
  CHECK_FALSE(instructions.empty());

  CHECK(emitWithQueryErrorId(
            "OtherError",
            "FileError",
            instructions,
            error,
            resolveDefinitionCalled) == EmitResult::Error);
  CHECK(error == "stale semantic-product Result.error source query metadata: "
                 "makeStatus");
  CHECK_FALSE(resolveDefinitionCalled);
}

TEST_CASE("ir lowerer result helpers dispatch Result.why and FileError.why") {
  using EmitResult = primec::ir_lowerer::ResultWhyDispatchEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultWhyExpr;
  resultWhyExpr.setKind(primec::Expr::Kind::Call);
  resultWhyExpr.isMethodCall = true;
  resultWhyExpr.setName("why");
  resultWhyExpr.setNamespacePrefix("/pkg");
  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");
  primec::Expr resultValue;
  resultValue.setKind(primec::Expr::Kind::Name);
  resultValue.setName("res");
  resultWhyExpr.mutableArgs() = {resultType, resultValue};

  primec::Definition i32WhyDef;
  i32WhyDef.fullPath = "/i32/why";
  i32WhyDef.parameters.resize(1);
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap{
      {"/i32/why", &i32WhyDef},
  };

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  int32_t tempCounter = 0;
  int allocCounter = 0;
  bool inlineCalled = false;
  bool fileErrorCalled = false;
  std::string error;

  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            resultWhyExpr,
            locals,
            defMap,
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &out) {
              out = primec::ir_lowerer::ResultExprInfo{};
              out.isResult = true;
              out.hasValue = true;
              out.errorType = "AnyInt";
              return true;
            },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&]() {
              ++allocCounter;
              return allocCounter;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &path, primec::ir_lowerer::ReturnInfo &returnInfoOut) {
              if (path != "/i32/why") {
                return false;
              }
              returnInfoOut = primec::ir_lowerer::ReturnInfo{};
              returnInfoOut.kind = ValueKind::String;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &typeName) {
              if (typeName == "AnyInt") {
                return ValueKind::Int32;
              }
              return ValueKind::Unknown;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              inlineCalled = true;
              return true;
            },
            [&](int32_t) {
              fileErrorCalled = true;
              return true;
            },
            &instructions,
            error) == EmitResult::Emitted);
  CHECK(inlineCalled);
  CHECK_FALSE(fileErrorCalled);

  primec::Definition fileErrorWhyDef;
  fileErrorWhyDef.fullPath = "/std/file/FileError/why";
  fileErrorWhyDef.parameters.resize(1);
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> fileErrorDefMap{
      {"/std/file/FileError/why", &fileErrorWhyDef},
  };

  inlineCalled = false;
  fileErrorCalled = false;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            resultWhyExpr,
            locals,
            fileErrorDefMap,
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &out) {
              out = primec::ir_lowerer::ResultExprInfo{};
              out.isResult = true;
              out.hasValue = false;
              out.errorType = "FileError";
              return true;
            },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            []() { return 0; },
            [&](primec::IrOpcode, uint64_t) {},
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &path, primec::ir_lowerer::ReturnInfo &returnInfoOut) {
              if (path != "/std/file/FileError/why") {
                return false;
              }
              returnInfoOut = primec::ir_lowerer::ReturnInfo{};
              returnInfoOut.kind = ValueKind::String;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &typeName) {
              if (typeName == "FileError") {
                return ValueKind::Int32;
              }
              return ValueKind::Unknown;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &callee,
                const primec::ir_lowerer::LocalMap &) {
              inlineCalled = true;
              CHECK(callee.fullPath == "/std/file/FileError/why");
              return true;
            },
            [&](int32_t) {
              fileErrorCalled = true;
              return true;
            },
            &instructions,
            error) == EmitResult::Emitted);
  CHECK_FALSE(inlineCalled);
  CHECK(fileErrorCalled);

  inlineCalled = false;
  fileErrorCalled = false;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            resultWhyExpr,
            locals,
            {},
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &out) {
              out = primec::ir_lowerer::ResultExprInfo{};
              out.isResult = true;
              out.hasValue = false;
              out.errorType = "/std/file/FileError";
              return true;
            },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            []() { return 0; },
            [&](primec::IrOpcode, uint64_t) {},
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &) {
              inlineCalled = true;
              return true;
            },
            [&](int32_t) {
              fileErrorCalled = true;
              return true;
            },
            &instructions,
            error) == EmitResult::Emitted);
  CHECK_FALSE(inlineCalled);
  CHECK(fileErrorCalled);

  primec::Expr fileErrorWhyExpr;
  fileErrorWhyExpr.setKind(primec::Expr::Kind::Call);
  fileErrorWhyExpr.isMethodCall = true;
  fileErrorWhyExpr.setName("why");
  primec::Expr fileErrorName;
  fileErrorName.setKind(primec::Expr::Kind::Name);
  fileErrorName.setName("fileErr");
  fileErrorWhyExpr.mutableArgs() = {fileErrorName};

  primec::ir_lowerer::LocalMap fileErrorLocals;
  primec::ir_lowerer::LocalInfo fileErrorInfo;
  fileErrorInfo.index = 33;
  fileErrorInfo.isFileError = true;
  fileErrorLocals.emplace("fileErr", fileErrorInfo);
  int32_t emittedFileErrorLocal = -1;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            fileErrorWhyExpr,
            fileErrorLocals,
            {},
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &) { return false; },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            []() { return 0; },
            [&](primec::IrOpcode, uint64_t) {},
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [&](int32_t errorLocal) {
              emittedFileErrorLocal = errorLocal;
              return true;
            },
            nullptr,
            error) == EmitResult::Emitted);
  CHECK(emittedFileErrorLocal == 33);

  primec::Expr nonWhyExpr;
  nonWhyExpr.setKind(primec::Expr::Kind::Call);
  nonWhyExpr.isMethodCall = true;
  nonWhyExpr.setName("map");
  nonWhyExpr.mutableArgs() = {resultType};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            nonWhyExpr,
            {},
            {},
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &) { return false; },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            []() { return 0; },
            [](primec::IrOpcode, uint64_t) {},
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [](int32_t) { return false; },
            nullptr,
            error) == EmitResult::NotHandled);

  primec::Expr badResultWhyExpr = resultWhyExpr;
  badResultWhyExpr.mutableArgs() = {resultType};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            badResultWhyExpr,
            {},
            {},
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &) { return false; },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            []() { return 0; },
            [](primec::IrOpcode, uint64_t) {},
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [](int32_t) { return false; },
            nullptr,
            error) == EmitResult::Error);
  CHECK(error == "Result.why requires exactly one argument");

  primec::Expr badFileErrorWhyExpr;
  badFileErrorWhyExpr.setKind(primec::Expr::Kind::Call);
  badFileErrorWhyExpr.isMethodCall = true;
  badFileErrorWhyExpr.setName("why");
  primec::Expr fileErrorType;
  fileErrorType.setKind(primec::Expr::Kind::Name);
  fileErrorType.setName("FileError");
  badFileErrorWhyExpr.mutableArgs() = {fileErrorType};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultWhyDispatchCall(
            badFileErrorWhyExpr,
            {},
            {},
            tempCounter,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::ResultExprInfo &) { return false; },
            noResolveDefinition,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            []() { return 0; },
            [](primec::IrOpcode, uint64_t) {},
            [](const std::string &) { return 0; },
            [](const std::string &, const std::string &, std::string &) { return false; },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &) {
              return primec::ir_lowerer::LocalInfo::Kind::Value;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [](const std::string &) { return ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &) { return false; },
            [](int32_t) { return false; },
            nullptr,
            error) == EmitResult::Error);
  CHECK(error == "FileError.why requires exactly one argument");
}

TEST_CASE("ir lowerer result helpers compose Result.why expression ops") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  std::vector<primec::IrInstruction> instructions;
  int32_t tempCounter = 5;
  int internCalls = 0;
  int allocCalls = 0;

  const primec::ir_lowerer::ResultWhyExprOps exprOps = primec::ir_lowerer::makeResultWhyExprOps(
      17,
      "/pkg",
      tempCounter,
      [&](const std::string &value) {
        ++internCalls;
        CHECK(value.empty());
        return 23;
      },
      [&]() {
        ++allocCalls;
        return 41;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); });

  CHECK(exprOps.emitEmptyString());
  CHECK(internCalls == 1);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::ir_lowerer::stringLiteralPushOp(primec::IrOpcode::PushI64));
  CHECK(instructions[0].imm == 23);

  primec::ir_lowerer::LocalMap locals;
  const primec::Expr errorExpr = exprOps.makeErrorValueExpr(locals, ValueKind::Int32);
  CHECK(errorExpr.kind() == primec::Expr::Kind::Name);
  CHECK(errorExpr.name() == "__result_why_err_5");
  CHECK(errorExpr.namespacePrefix() == "/pkg");
  CHECK(tempCounter == 6);
  auto errorIt = locals.find("__result_why_err_5");
  REQUIRE(errorIt != locals.end());
  CHECK(errorIt->second.index == 17);
  CHECK(errorIt->second.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(errorIt->second.valueKind == ValueKind::Int32);

  instructions.clear();
  const primec::Expr boolExpr = exprOps.makeBoolErrorExpr(locals);
  CHECK(boolExpr.kind() == primec::Expr::Kind::Name);
  CHECK(boolExpr.name() == "__result_why_bool_6");
  CHECK(boolExpr.namespacePrefix() == "/pkg");
  CHECK(tempCounter == 7);
  CHECK(allocCalls == 1);
  auto boolIt = locals.find("__result_why_bool_6");
  REQUIRE(boolIt != locals.end());
  CHECK(boolIt->second.index == 41);
  CHECK(boolIt->second.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(boolIt->second.valueKind == ValueKind::Bool);

  REQUIRE(instructions.size() == 6);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 17);
  CHECK(instructions[1].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].imm == 0);
  CHECK(instructions[2].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[2].imm == 0);
  CHECK(instructions[3].op == primec::IrOpcode::PushI64);
  CHECK(instructions[3].imm == 0);
  CHECK(instructions[4].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[4].imm == 0);
  CHECK(instructions[5].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[5].imm == 41);
}

TEST_CASE("ir lowerer result helpers compose Result.why call ops") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  bool resolveStructCalled = false;
  bool getReturnInfoCalled = false;
  bool bindingKindCalled = false;
  bool resolveLayoutCalled = false;
  bool valueKindCalled = false;
  bool makeErrorExprCalled = false;
  bool makeBoolExprCalled = false;
  bool emitInlineCalled = false;
  bool emitFileErrorCalled = false;
  bool emitEmptyStringCalled = false;
  int32_t seenFileErrorLocal = -1;

  const primec::ir_lowerer::ResultWhyCallOps ops = primec::ir_lowerer::makeResultWhyCallOps(
      [&](const std::string &typeName, const std::string &nsPrefix, std::string &structPathOut) {
        resolveStructCalled = true;
        CHECK(typeName == "ErrType");
        CHECK(nsPrefix == "/pkg");
        structPathOut = "/ErrType";
        return true;
      },
      [&](const std::string &path, primec::ir_lowerer::ReturnInfo &returnInfoOut) {
        getReturnInfoCalled = true;
        CHECK(path == "/ErrType/why");
        returnInfoOut = primec::ir_lowerer::ReturnInfo{};
        returnInfoOut.kind = ValueKind::String;
        return true;
      },
      [&](const primec::ir_lowerer::HirExprView &bindingExpr) {
        bindingKindCalled = true;
        CHECK(bindingExpr.kind() == primec::Expr::Kind::Name);
        return primec::ir_lowerer::LocalInfo::Kind::Value;
      },
      [&](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layoutOut) {
        resolveLayoutCalled = true;
        CHECK(structPath == "/ErrType");
        layoutOut = primec::ir_lowerer::StructSlotLayoutInfo{};
        primec::ir_lowerer::StructSlotFieldInfo field;
        field.slotOffset = 0;
        field.slotCount = 1;
        field.valueKind = ValueKind::Int32;
        layoutOut.fields.push_back(field);
        return true;
      },
      [&](const std::string &typeName) {
        valueKindCalled = true;
        CHECK(typeName == "ErrType");
        return ValueKind::Int32;
      },
      [&](primec::ir_lowerer::LocalMap &, ValueKind kind) {
        makeErrorExprCalled = true;
        CHECK(kind == ValueKind::Int32);
        primec::Expr valueExpr;
        valueExpr.setKind(primec::Expr::Kind::Name);
        valueExpr.setName("err_value");
        return valueExpr;
      },
      [&](primec::ir_lowerer::LocalMap &) {
        makeBoolExprCalled = true;
        primec::Expr valueExpr;
        valueExpr.setKind(primec::Expr::Kind::Name);
        valueExpr.setName("err_bool");
        return valueExpr;
      },
      [&](const primec::ir_lowerer::HirExprView &callExpr,
          const primec::ir_lowerer::HirDefinitionView &callee,
          const primec::ir_lowerer::LocalMap &) {
        emitInlineCalled = true;
        CHECK(callExpr.kind() == primec::Expr::Kind::Call);
        CHECK(callee.fullPath == "/ErrType/why");
        return true;
      },
      [&](int32_t errorLocal) {
        emitFileErrorCalled = true;
        seenFileErrorLocal = errorLocal;
        return true;
      },
      [&]() {
        emitEmptyStringCalled = true;
        return true;
      });

  std::string resolvedPath;
  CHECK(ops.resolveStructTypeName("ErrType", "/pkg", resolvedPath));
  CHECK(resolvedPath == "/ErrType");
  CHECK(resolveStructCalled);

  primec::ir_lowerer::ReturnInfo returnInfo;
  CHECK(ops.getReturnInfo("/ErrType/why", returnInfo));
  CHECK(returnInfo.kind == ValueKind::String);
  CHECK(getReturnInfoCalled);

  primec::Expr typedBinding;
  typedBinding.setKind(primec::Expr::Kind::Name);
  primec::Transform qualifier;
  qualifier.name = "mut";
  typedBinding.mutableTransforms().push_back(qualifier);
  primec::Transform typeTransform;
  typeTransform.name = "ErrType";
  typedBinding.mutableTransforms().push_back(typeTransform);
  std::string typeName;
  std::vector<std::string> templateArgs;
  CHECK(ops.extractFirstBindingTypeTransform(typedBinding, typeName, templateArgs));
  CHECK(typeName == "ErrType");
  CHECK(templateArgs.empty());

  primec::Expr untypedBinding;
  CHECK_FALSE(ops.extractFirstBindingTypeTransform(untypedBinding, typeName, templateArgs));
  CHECK(typeName.empty());
  CHECK(templateArgs.empty());

  CHECK(ops.bindingKind(typedBinding) == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(bindingKindCalled);

  primec::ir_lowerer::StructSlotLayoutInfo layout;
  CHECK(ops.resolveStructSlotLayout("/ErrType", layout));
  REQUIRE(layout.fields.size() == 1);
  CHECK(layout.fields.front().slotOffset == 0);
  CHECK(layout.fields.front().valueKind == ValueKind::Int32);
  CHECK(resolveLayoutCalled);

  CHECK(ops.valueKindFromTypeName("ErrType") == ValueKind::Int32);
  CHECK(valueKindCalled);

  primec::ir_lowerer::LocalMap callLocals;
  primec::Expr errorExpr = ops.makeErrorValueExpr(callLocals, ValueKind::Int32);
  CHECK(errorExpr.kind() == primec::Expr::Kind::Name);
  CHECK(errorExpr.name() == "err_value");
  CHECK(makeErrorExprCalled);

  primec::Expr boolExpr = ops.makeBoolErrorExpr(callLocals);
  CHECK(boolExpr.kind() == primec::Expr::Kind::Name);
  CHECK(boolExpr.name() == "err_bool");
  CHECK(makeBoolExprCalled);

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  primec::Definition callee;
  callee.fullPath = "/ErrType/why";
  CHECK(ops.emitInlineDefinitionCall(callExpr, callee, callLocals));
  CHECK(emitInlineCalled);

  CHECK(ops.emitFileErrorWhy(42));
  CHECK(emitFileErrorCalled);
  CHECK(seenFileErrorLocal == 42);

  CHECK(ops.emitEmptyString());
  CHECK(emitEmptyStringCalled);
}


TEST_SUITE_END();
