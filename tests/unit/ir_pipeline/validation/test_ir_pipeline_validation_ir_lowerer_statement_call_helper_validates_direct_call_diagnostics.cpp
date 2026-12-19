#include "test_ir_pipeline_validation_callback_factories.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer statement call helper validates direct-call diagnostics") {
  using EmitResult = primec::ir_lowerer::DirectCallStatementEmitResult;

  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Call);
  stmt.setName("write");
  stmt.isMethodCall = true;
  stmt.hasBodyArguments = true;

  primec::Definition methodDef;
  methodDef.fullPath = "/main/Writer.write";

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            stmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &methodDef; },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &,
               bool) { return true; },
            instructions,
            error) == EmitResult::Error);
  CHECK(error == "native backend does not support block arguments on calls");

  stmt.hasBodyArguments = false;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            stmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &,
               bool) { return true; },
            instructions,
            error) == EmitResult::Error);
  // TODO-4950: with hasBodyArguments cleared, this isMethodCall stmt falls
  // through to resolveMethodStatementDefinition, which (with both
  // resolveMethodCallDefinition and semanticProgram's method-call-target
  // lookup unable to resolve "write") now sets a diagnostic instead of
  // leaving error empty. Verified via doctest run.
  CHECK(error == "missing semantic-product method-call target: write");

  primec::Expr defStmt;
  defStmt.setKind(primec::Expr::Kind::Call);
  defStmt.setName("/main/g");
  primec::Definition def;
  def.fullPath = "/main/g";
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            defStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return &def;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &,
               bool) { return true; },
            instructions,
            error) == EmitResult::Error);

  primec::Expr otherStmt;
  otherStmt.setKind(primec::Expr::Kind::Call);
  otherStmt.setName("notify");
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            otherStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &,
               bool) { return true; },
            instructions,
            error) == EmitResult::NotMatched);
  CHECK(error.empty());

  primec::Expr soaFieldStmt;
  soaFieldStmt.setKind(primec::Expr::Kind::Call);
  soaFieldStmt.setName("x");
  primec::Expr soaValuesName;
  soaValuesName.setKind(primec::Expr::Kind::Name);
  soaValuesName.setName("values");
  soaFieldStmt.mutableArgs().push_back(soaValuesName);
  soaFieldStmt.mutableArgNames().push_back(std::nullopt);

  primec::ir_lowerer::LocalMap soaLocals;
  primec::ir_lowerer::LocalInfo soaValuesInfo;
  soaValuesInfo.isSoaVector = true;
  soaLocals.emplace("values", soaValuesInfo);

  int methodResolutionCalls = 0;
  int definitionResolutionCalls = 0;
  error = "preserve me";
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            soaFieldStmt,
            soaLocals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++methodResolutionCalls;
              return nullptr;
            },
            [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              ++definitionResolutionCalls;
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::HirDefinitionView &,
               const primec::ir_lowerer::LocalMap &,
               bool) { return true; },
            instructions,
            error) == EmitResult::NotMatched);
  CHECK(error == "preserve me");
  CHECK(methodResolutionCalls == 1);
  CHECK(definitionResolutionCalls == 2);
}

TEST_CASE("ir lowerer statement call helper emits semantic direct void helpers as statements") {
  using EmitResult = primec::ir_lowerer::DirectCallStatementEmitResult;

  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Call);
  stmt.setName("/pkg/do_work");
  stmt.semanticNodeId = 42;

  primec::Definition def;
  def.fullPath = "/pkg/do_work__t_i32";

  primec::SemanticProgram semanticProgram;
  primec::SemanticProgramDefinition semanticDef;
  semanticDef.fullPath = def.fullPath;
  semanticProgram.definitions.push_back(semanticDef);
  bool emittedInlineCall = false;
  bool requiredValue = true;
  std::vector<primec::IrInstruction> instructions;
  std::string error = "preserve me";
  const HirCallTargetsScope hirScope66(semanticProgram);
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            stmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &candidate)
                -> primec::ir_lowerer::HirDefinitionPtr {
              return candidate.name() == def.fullPath ? &def : nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &info) {
              info.returnsVoid = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &callee,
                const primec::ir_lowerer::LocalMap &,
                bool expectValue) {
              emittedInlineCall = callee.fullPath == def.fullPath;
              requiredValue = expectValue;
              return true;
            },
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error == "preserve me");
  CHECK(emittedInlineCall);
  CHECK_FALSE(requiredValue);
  CHECK(instructions.empty());

  primec::Expr methodStmt;
  methodStmt.setKind(primec::Expr::Kind::Call);
  methodStmt.setName("doWork");
  methodStmt.isMethodCall = true;
  methodStmt.semanticNodeId = 43;
  const primec::SymbolId methodTargetId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "/pkg/do_work");
  semanticProgram.publishedRoutingLookups.methodCallTargetIdsByExpr.emplace(
      methodStmt.semanticNodeId, methodTargetId);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  emittedInlineCall = false;
  requiredValue = true;
  instructions.clear();
  error = "preserve me";
  const HirCallTargetsScope hirScope65(semanticProgram);
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            methodStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &candidate)
                -> primec::ir_lowerer::HirDefinitionPtr {
              return candidate.name() == def.fullPath ? &def : nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &info) {
              info.returnsVoid = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &callee,
                const primec::ir_lowerer::LocalMap &,
                bool expectValue) {
              emittedInlineCall = callee.fullPath == def.fullPath;
              requiredValue = expectValue;
              return true;
            },
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error == "preserve me");
  CHECK(emittedInlineCall);
  CHECK_FALSE(requiredValue);
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer statement call helper does not pop direct struct statements") {
  using EmitResult = primec::ir_lowerer::DirectCallStatementEmitResult;

  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Call);
  stmt.setName("/pkg/Owned");

  primec::Definition def;
  def.fullPath = "/pkg/Owned";
  def.transforms.push_back(primec::Transform{.name = "struct"});

  bool emittedInlineCall = false;
  bool requiredValue = true;
  std::vector<primec::IrInstruction> instructions;
  std::string error = "preserve me";
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            stmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return nullptr; },
            [&](const primec::ir_lowerer::HirExprView &candidate)
                -> primec::ir_lowerer::HirDefinitionPtr {
              return candidate.name() == def.fullPath ? &def : nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &info) {
              info.returnsVoid = false;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &callee,
                const primec::ir_lowerer::LocalMap &,
                bool expectValue) {
              emittedInlineCall = callee.fullPath == def.fullPath;
              requiredValue = expectValue;
              instructions.push_back({primec::IrOpcode::PushI32, 7});
              instructions.push_back({primec::IrOpcode::StoreLocal, 3});
              return true;
            },
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error == "preserve me");
  CHECK(emittedInlineCall);
  CHECK_FALSE(requiredValue);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
}

TEST_CASE("ir lowerer statement call helper updates referenced soa metadata receivers") {
  using EmitResult = primec::ir_lowerer::DirectCallStatementEmitResult;

  primec::Expr receiver;
  receiver.setKind(primec::Expr::Kind::Name);
  receiver.setName("values");
  primec::Expr value;
  value.setKind(primec::Expr::Kind::Literal);
  value.setLiteralValue(1);

  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Call);
  stmt.setName("set_field_count");
  stmt.isMethodCall = true;
  stmt.mutableArgs() = {receiver, value};

  primec::ir_lowerer::LocalInfo valuesInfo;
  valuesInfo.index = 4;
  valuesInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  valuesInfo.structTypeName =
      "/std/collections/soa_storage/SoaColumn__Particle";
  primec::ir_lowerer::LocalMap locals;
  locals.emplace("values", valuesInfo);

  primec::Definition callee;
  callee.fullPath =
      "/std/collections/soa_storage/SoaColumn/set_field_count";

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitDirectCallStatement(
            stmt,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name) {
                instructions.push_back({primec::IrOpcode::PushI64, 9999});
                return true;
              }
              instructions.push_back({primec::IrOpcode::PushI32, expr.literalValue()});
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &)
                -> primec::ir_lowerer::HirDefinitionPtr { return &callee; },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return true; },
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::HirDefinitionView &,
                const primec::ir_lowerer::LocalMap &,
                bool) { return true; },
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());

  bool loadedReferencePointer = false;
  bool emittedReceiverValueFallback = false;
  for (const auto &instruction : instructions) {
    loadedReferencePointer |=
        instruction.op == primec::IrOpcode::LoadLocal && instruction.imm == 4;
    emittedReceiverValueFallback |=
        instruction.op == primec::IrOpcode::PushI64 && instruction.imm == 9999;
  }
  CHECK(loadedReferencePointer);
  CHECK_FALSE(emittedReceiverValueFallback);
}

TEST_CASE("ir lowerer statement call helper emits assign and expression pops") {
  using EmitResult = primec::ir_lowerer::AssignOrExprStatementEmitResult;

  primec::Expr assignStmt;
  assignStmt.setKind(primec::Expr::Kind::Call);
  assignStmt.setName("assign");

  std::vector<primec::IrInstruction> instructions;
  CHECK(primec::ir_lowerer::emitAssignOrExprStatementWithPop(
            assignStmt,
            {},
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI32, 10});
              return true;
            },
            instructions) == EmitResult::Emitted);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[1].op == primec::IrOpcode::Pop);

  primec::Expr exprStmt;
  exprStmt.setKind(primec::Expr::Kind::Call);
  exprStmt.setName("notify");
  instructions.clear();
  CHECK(primec::ir_lowerer::emitAssignOrExprStatementWithPop(
            exprStmt,
            {},
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI64, 11});
              return true;
            },
            instructions) == EmitResult::Emitted);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].op == primec::IrOpcode::Pop);
}

TEST_CASE("ir lowerer statement call helper validates assign and expression pop errors") {
  using EmitResult = primec::ir_lowerer::AssignOrExprStatementEmitResult;

  primec::Expr assignStmt;
  assignStmt.setKind(primec::Expr::Kind::Call);
  assignStmt.setName("assign");

  std::vector<primec::IrInstruction> instructions;
  CHECK(primec::ir_lowerer::emitAssignOrExprStatementWithPop(
            assignStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            instructions) == EmitResult::Error);
  CHECK(instructions.empty());

  primec::Expr exprStmt;
  exprStmt.setKind(primec::Expr::Kind::Call);
  exprStmt.setName("notify");
  CHECK(primec::ir_lowerer::emitAssignOrExprStatementWithPop(
            exprStmt,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            instructions) == EmitResult::Error);
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer statement call helper builds callable definition contexts") {
  primec::Definition def;
  def.fullPath = "/main/Kernel";
  def.namespacePrefix = "/main";
  def.transforms.push_back(primec::Transform{.name = "compute"});
  primec::Expr p0;
  p0.setKind(primec::Expr::Kind::Name);
  p0.setName("x");
  primec::Expr p1;
  p1.setKind(primec::Expr::Kind::Name);
  p1.setName("y");
  def.parameters = {p0, p1};

  int32_t nextLocal = 0;
  const std::unordered_set<std::string> structNames;
  primec::ir_lowerer::LocalMap locals;
  primec::Expr callExpr;
  std::string error;
  CHECK(primec::ir_lowerer::buildCallableDefinitionCallContext(
      def,
      structNames,
      nextLocal,
      locals,
      callExpr,
      [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo &info,
         std::string &) {
        info.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
        info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        return true;
      },
      error));
  CHECK(error.empty());
  CHECK(nextLocal == 5);
  CHECK(locals.count("__gpu_global_id_x") == 1);
  CHECK(locals.count("__gpu_global_id_y") == 1);
  CHECK(locals.count("__gpu_global_id_z") == 1);
  CHECK(locals.count("x") == 1);
  CHECK(locals.count("y") == 1);
  CHECK(callExpr.name() == "/main/Kernel");
  REQUIRE(callExpr.args().size() == 2);
  CHECK(callExpr.args()[0].name() == "x");
  CHECK(callExpr.args()[1].name() == "y");

  nextLocal = 0;
  locals.clear();
  callExpr = {};
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::buildCallableDefinitionCallContext(
      def,
      structNames,
      nextLocal,
      locals,
      callExpr,
      [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo &info,
         std::string &) {
        info.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
        info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return true;
      },
      error));
  CHECK(error == "native backend requires typed parameters on /main/Kernel");
}

TEST_CASE("ir lowerer statement call helper builds callable context for struct helpers with implicit this") {
  primec::Definition structDef;
  structDef.fullPath = "/pkg/Widget";
  structDef.namespacePrefix = "/pkg";
  structDef.transforms.push_back(primec::Transform{.name = "struct"});

  primec::Definition helperDef;
  helperDef.fullPath = "/pkg/Widget/count";
  helperDef.namespacePrefix = "/pkg";
  helperDef.isNested = true;
  helperDef.transforms.push_back(primec::Transform{.name = "return", .templateArgs = {"i32"}});

  std::unordered_set<std::string> structNames = {"/pkg/Widget"};
  int32_t nextLocal = 0;
  primec::ir_lowerer::LocalMap locals;
  primec::Expr callExpr;
  std::string error;
  CHECK(primec::ir_lowerer::buildCallableDefinitionCallContext(
      helperDef,
      structNames,
      nextLocal,
      locals,
      callExpr,
      [](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layout) {
        if (structPath != "/pkg/Widget") {
          return false;
        }
        layout.structPath = structPath;
        layout.totalSlots = 1;
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &param,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo &info,
         std::string &) {
        info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
        info.structTypeName = "/pkg/Widget";
        if (param.name() != "this") {
          info.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
          info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
          info.structTypeName.clear();
        }
        return true;
      },
      error));
  CHECK(error.empty());
  CHECK(locals.count("this") == 1u);
  CHECK(locals.at("this").kind == primec::ir_lowerer::LocalInfo::Kind::Reference);
  CHECK(locals.at("this").structTypeName == "/pkg/Widget");
  REQUIRE(callExpr.args().size() == 1u);
  CHECK(callExpr.args().front().name() == "this");
}

TEST_CASE("ir lowerer statement call helper skips struct layouts for file-handle this locals") {
  primec::Definition helperDef;
  helperDef.fullPath = "/std/file/File/close";
  helperDef.namespacePrefix = "/std/file";
  helperDef.isNested = true;
  helperDef.transforms.push_back(primec::Transform{.name = "return", .templateArgs = {"void"}});

  std::unordered_set<std::string> structNames = {"/std/file/File"};
  int32_t nextLocal = 0;
  primec::ir_lowerer::LocalMap locals;
  primec::Expr callExpr;
  std::string error;
  int layoutLookups = 0;
  CHECK(primec::ir_lowerer::buildCallableDefinitionCallContext(
      helperDef,
      structNames,
      nextLocal,
      locals,
      callExpr,
      [&](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) {
        ++layoutLookups;
        return false;
      },
      [](const primec::ir_lowerer::HirExprView &param,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo &info,
         std::string &) {
        if (param.name() == "this") {
          info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
          info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
          info.isFileHandle = true;
          info.structTypeName = "/std/file/File<Write>";
          return true;
        }
        return false;
      },
      error));
  CHECK(error.empty());
  CHECK(layoutLookups == 0);
  REQUIRE(locals.count("this") == 1u);
  CHECK(locals.at("this").isFileHandle);
  CHECK(locals.at("this").structTypeName.empty());
  REQUIRE(callExpr.args().size() == 1u);
  CHECK(callExpr.args().front().name() == "this");
}

TEST_CASE("ir lowerer statement call helper preserves struct slot counts for variadic callable locals") {
  primec::Definition def;
  def.fullPath = "/pkg/score";

  primec::Expr valuesParam = primec::validation_test_support::makeBindingNameExpr("values");
  primec::Transform argsTransform;
  argsTransform.name = "args";
  argsTransform.templateArgs = {"/pkg/MapLike"};
  valuesParam.mutableTransforms().push_back(std::move(argsTransform));
  def.parameters = {valuesParam};

  int32_t nextLocal = 0;
  const std::unordered_set<std::string> structNames;
  primec::ir_lowerer::LocalMap locals;
  primec::Expr callExpr;
  std::string error;
  CHECK(primec::ir_lowerer::buildCallableDefinitionCallContext(
      def,
      structNames,
      nextLocal,
      locals,
      callExpr,
      [](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layout) {
        if (structPath != "/pkg/MapLike") {
          return false;
        }
        layout.structPath = structPath;
        layout.totalSlots = 2;
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo &info,
         std::string &) {
        info.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
        info.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        info.structTypeName = "/pkg/MapLike";
        info.isArgsPack = true;
        return true;
      },
      error));
  CHECK(error.empty());
  REQUIRE(locals.count("values") == 1u);
  CHECK(locals.at("values").structTypeName == "/pkg/MapLike");
  CHECK(locals.at("values").structSlotCount == 2);
  CHECK(locals.at("values").argsPackElementCount == 0);
  REQUIRE(callExpr.args().size() == 1u);
  CHECK(callExpr.args().front().name() == "values");
}

TEST_CASE("ir lowerer statement call helper orchestrates entry execution cleanup") {
  using Result = primec::ir_lowerer::EntryCallableExecutionResult;

  primec::Definition entry;
  entry.fullPath = "/main/entry";
  primec::Expr stmtA;
  stmtA.setKind(primec::Expr::Kind::Call);
  stmtA.setName("first");
  primec::Expr stmtB;
  stmtB.setKind(primec::Expr::Kind::Call);
  stmtB.setName("second");
  entry.statements = {stmtA, stmtB};

  bool sawReturn = false;
  std::optional<primec::ir_lowerer::OnErrorHandler> currentOnError;
  currentOnError = primec::ir_lowerer::OnErrorHandler{.errorType = "FileError", .handlerPath = "/main/prev"};
  const std::optional<primec::ir_lowerer::OnErrorHandler> entryOnError =
      primec::ir_lowerer::OnErrorHandler{.errorType = "FileError", .handlerPath = "/main/handler"};
  std::optional<primec::ir_lowerer::ResultReturnInfo> currentReturnResult;
  currentReturnResult = primec::ir_lowerer::ResultReturnInfo{.isResult = false, .hasValue = false};
  const std::optional<primec::ir_lowerer::ResultReturnInfo> entryResult =
      primec::ir_lowerer::ResultReturnInfo{.isResult = true, .hasValue = true};

  int emitStatementCalls = 0;
  int pushCalls = 0;
  int cleanupCalls = 0;
  int popCalls = 0;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::emitEntryCallableExecutionWithCleanup(
            entry,
            true,
            sawReturn,
            currentOnError,
            entryOnError,
            currentReturnResult,
            entryResult,
            [&](const primec::ir_lowerer::HirExprView &) {
              ++emitStatementCalls;
              return true;
            },
            [&]() { ++pushCalls; },
            [&]() { ++cleanupCalls; },
            [&]() { ++popCalls; },
            instructions,
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(sawReturn);
  CHECK(emitStatementCalls == 2);
  CHECK(pushCalls == 1);
  CHECK(cleanupCalls == 1);
  CHECK(popCalls == 1);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions.front().op == primec::IrOpcode::ReturnVoid);
  REQUIRE(currentOnError.has_value());
  CHECK(currentOnError->handlerPath == "/main/prev");
  REQUIRE(currentReturnResult.has_value());
  CHECK_FALSE(currentReturnResult->isResult);
}

TEST_CASE("ir lowerer statement call helper validates entry execution diagnostics") {
  using Result = primec::ir_lowerer::EntryCallableExecutionResult;

  primec::Definition entry;
  entry.fullPath = "/main/entry";
  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Call);
  stmt.setName("body");
  entry.statements = {stmt};

  bool sawReturn = false;
  std::optional<primec::ir_lowerer::OnErrorHandler> currentOnError;
  std::optional<primec::ir_lowerer::ResultReturnInfo> currentReturnResult;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::emitEntryCallableExecutionWithCleanup(
            entry,
            true,
            sawReturn,
            currentOnError,
            std::nullopt,
            currentReturnResult,
            std::nullopt,
            [&](const primec::ir_lowerer::HirExprView &) { return false; },
            []() {},
            []() {},
            []() {},
            instructions,
            error) == Result::Error);
  CHECK(error.empty());
  CHECK(instructions.empty());

  error.clear();
  CHECK(primec::ir_lowerer::emitEntryCallableExecutionWithCleanup(
            entry,
            false,
            sawReturn,
            currentOnError,
            std::nullopt,
            currentReturnResult,
            std::nullopt,
            [&](const primec::ir_lowerer::HirExprView &) { return true; },
            []() {},
            []() {},
            []() {},
            instructions,
            error) == Result::Error);
  CHECK(error == "native backend requires an explicit return statement");
}

TEST_CASE("ir lowerer statement call helper finalizes function table wiring") {
  // The entry becomes function 0. A definition inlined at its call sites gets no standalone body: no Call reaches
  // one; real-call bodies are appended later by the calls stage.
  primec::IrFunction entryFunction;
  entryFunction.name = "/main/entry";
  entryFunction.instructions.push_back({primec::IrOpcode::PushI32, 7});

  std::vector<primec::IrFunction> outFunctions;
  int32_t entryIndex = -1;
  primec::ir_lowerer::finalizeEntryFunctionTable(entryFunction, outFunctions, entryIndex);
  CHECK(entryIndex == 0);
  REQUIRE(outFunctions.size() == 1);
  CHECK(outFunctions[0].name == "/main/entry");
  REQUIRE(outFunctions[0].instructions.size() == 1);
  CHECK(outFunctions[0].instructions[0].op == primec::IrOpcode::PushI32);
}

TEST_SUITE_END();
