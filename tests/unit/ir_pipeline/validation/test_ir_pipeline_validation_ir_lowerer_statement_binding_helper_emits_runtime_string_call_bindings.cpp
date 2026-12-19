#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer statement binding helper emits runtime string call bindings") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr stmt;
  stmt.setName("label");
  stmt.isBinding = true;

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("mapAt");

  primec::ir_lowerer::LocalMap locals;
  int32_t nextLocal = 4;
  std::vector<primec::IrInstruction> instructions;
  int emitExprCalls = 0;
  int boundsCalls = 0;
  std::string error;
  REQUIRE(primec::ir_lowerer::emitStringStatementBindingInitializer(
      stmt,
      init,
      locals,
      nextLocal,
      instructions,
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const std::string &) { return 0; },
      [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
        ++emitExprCalls;
        CHECK(expr.kind() == primec::Expr::Kind::Call);
        instructions.push_back({primec::IrOpcode::PushI64, 77});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
        if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "mapAt") {
          return ValueKind::String;
        }
        return ValueKind::Unknown;
      },
      []() { return 90; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return false;
      },
      [&]() { ++boundsCalls; },
      error));
  CHECK(error.empty());
  CHECK(emitExprCalls == 1);
  CHECK(boundsCalls == 0);
  CHECK(nextLocal == 5);
  auto it = locals.find("label");
  REQUIRE(it != locals.end());
  CHECK(it->second.index == 4);
  CHECK(it->second.valueKind == ValueKind::String);
  CHECK(it->second.stringSource == primec::ir_lowerer::LocalInfo::StringSource::RuntimeIndex);
  CHECK(it->second.stringIndex == -1);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI64);
  CHECK(instructions[0].imm == 77);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 4);
}

TEST_CASE("ir lowerer statement binding helper emits runtime string access bindings") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr stmt;
  stmt.setName("label");
  stmt.isBinding = true;

  primec::Expr keysExpr;
  keysExpr.setKind(primec::Expr::Kind::Name);
  keysExpr.setName("keys");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("at");
  init.mutableArgs() = {keysExpr, indexExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo keysInfo;
  keysInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Vector;
  keysInfo.valueKind = ValueKind::String;
  keysInfo.index = 2;
  locals.emplace("keys", keysInfo);

  int32_t nextLocal = 4;
  std::vector<primec::IrInstruction> instructions;
  int emitExprCalls = 0;
  int boundsCalls = 0;
  std::string error;
  REQUIRE(primec::ir_lowerer::emitStringStatementBindingInitializer(
      stmt,
      init,
      locals,
      nextLocal,
      instructions,
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const std::string &) { return 0; },
      [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
        ++emitExprCalls;
        CHECK(expr.kind() == primec::Expr::Kind::Call);
        CHECK(expr.name() == "at");
        instructions.push_back({primec::IrOpcode::PushI64, 91});
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
        if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "at") {
          return ValueKind::String;
        }
        if (expr.kind() == primec::Expr::Kind::Literal) {
          return ValueKind::Int32;
        }
        return ValueKind::Unknown;
      },
      []() { return 90; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return false;
      },
      [&]() { ++boundsCalls; },
      error));
  CHECK(error.empty());
  CHECK(emitExprCalls == 1);
  CHECK(boundsCalls == 0);
  CHECK(nextLocal == 5);
  auto it = locals.find("label");
  REQUIRE(it != locals.end());
  CHECK(it->second.index == 4);
  CHECK(it->second.valueKind == ValueKind::String);
  CHECK(it->second.stringSource == primec::ir_lowerer::LocalInfo::StringSource::RuntimeIndex);
  CHECK(it->second.stringIndex == -1);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI64);
  CHECK(instructions[0].imm == 91);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 4);
}

TEST_CASE("ir lowerer statement binding helper rejects non-string source bindings") {
  primec::Expr stmt;
  stmt.setName("label");
  stmt.isBinding = true;

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Name);
  init.setName("src");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo srcInfo;
  srcInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  srcInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  srcInfo.stringSource = primec::ir_lowerer::LocalInfo::StringSource::None;
  locals.emplace("src", srcInfo);

  int32_t nextLocal = 3;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::emitStringStatementBindingInitializer(
      stmt,
      init,
      locals,
      nextLocal,
      instructions,
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const std::string &) { return 0; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      []() { return 0; },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return false;
      },
      []() {},
      error));
  CHECK(error == "native backend requires string arguments to use string literals, bindings, or entry args");
}

TEST_CASE("ir lowerer statement binding helper emits uninitialized local init and drop") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Literal);
  valueExpr.intWidth = 32;
  valueExpr.setLiteralValue(77);

  primec::Expr initCall;
  initCall.setKind(primec::Expr::Kind::Call);
  initCall.setName("init");
  initCall.mutableArgs() = {storageExpr, valueExpr};

  primec::Expr dropCall;
  dropCall.setKind(primec::Expr::Kind::Call);
  dropCall.setName("drop");
  dropCall.mutableArgs() = {storageExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo storageInfo;
  storageInfo.index = 8;
  storageInfo.isUninitializedStorage = true;

  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 50;
  int structCopyCalls = 0;
  std::string error;

  auto resolveAccess = [&](const primec::ir_lowerer::HirExprView &storage,
                           const primec::ir_lowerer::LocalMap &,
                           primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                           bool &resolved) {
    if (storage.kind() == primec::Expr::Kind::Name && storage.name() == "slot") {
      access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local;
      access.local = &storageInfo;
      resolved = true;
      return true;
    }
    resolved = false;
    return true;
  };

  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            initCall,
            locals,
            instructions,
            resolveAccess,
            [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI32, expr.literalValue()});
              return true;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&]() { return nextTempLocal++; },
            [&](int32_t, int32_t, int32_t) {
              ++structCopyCalls;
              return true;
            },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(structCopyCalls == 0);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[0].imm == 77);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 8);

  instructions.clear();
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            dropCall,
            locals,
            instructions,
            resolveAccess,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&]() { return nextTempLocal++; },
            [&](int32_t, int32_t, int32_t) {
              ++structCopyCalls;
              return true;
            },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer statement binding helper routes local drop through optional ptr callback") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr dropCall;
  dropCall.setKind(primec::Expr::Kind::Call);
  dropCall.setName("drop");
  dropCall.mutableArgs() = {storageExpr};

  primec::ir_lowerer::LocalInfo storageInfo;
  storageInfo.index = 14;
  storageInfo.isUninitializedStorage = true;
  storageInfo.structTypeName = "/Choice";

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 50;
  int droppedPtrLocal = -1;
  std::string droppedStructPath;
  bool callbackHandled = false;
  std::string error;

  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            dropCall,
            locals,
            instructions,
            [&](const primec::ir_lowerer::HirExprView &storage,
                const primec::ir_lowerer::LocalMap &,
                primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                bool &resolved) {
              if (storage.kind() == primec::Expr::Kind::Name && storage.name() == "slot") {
                access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local;
                access.local = &storageInfo;
                access.typeInfo.structPath = storageInfo.structTypeName;
                resolved = true;
                return true;
              }
              resolved = false;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&]() { return nextTempLocal++; },
            [](int32_t, int32_t, int32_t) { return true; },
            error,
            [&](const primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                int32_t valuePtrLocal,
                bool &handled) {
              handled = true;
              if (valuePtrLocal < 0) {
                return true;
              }
              droppedPtrLocal = valuePtrLocal;
              droppedStructPath = access.typeInfo.structPath;
              callbackHandled = true;
              instructions.push_back({primec::IrOpcode::PushI32, 1});
              return true;
            }) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(callbackHandled);
  CHECK(droppedPtrLocal == 14);
  CHECK(droppedStructPath == "/Choice");
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
}

TEST_CASE("ir lowerer statement binding helper emits struct-storage init via ptr copy") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("srcPtr");

  primec::Expr initCall;
  initCall.setKind(primec::Expr::Kind::Call);
  initCall.setName("init");
  initCall.mutableArgs() = {storageExpr, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo storageInfo;
  storageInfo.index = 11;
  storageInfo.structTypeName = "/Pair";

  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 30;
  int copiedSlotCount = 0;
  std::string error;

  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            initCall,
            locals,
            instructions,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &,
                primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                bool &resolved) {
              access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local;
              access.local = &storageInfo;
              resolved = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI64, 1234});
              return true;
            },
            [](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layout) {
              if (structPath != "/Pair") {
                return false;
              }
              layout.totalSlots = 3;
              return true;
            },
            [&]() { return nextTempLocal++; },
            [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slotCount) {
              copiedSlotCount = slotCount;
              instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(destPtrLocal)});
              instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(srcPtrLocal)});
              return true;
            },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(copiedSlotCount == 3);
  CHECK_FALSE(instructions.empty());
}

TEST_CASE("ir lowerer statement binding helper skips struct copy for file-handle storage locals") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Call);
  valueExpr.setName("/std/file/File<Read>");

  primec::Expr initCall;
  initCall.setKind(primec::Expr::Kind::Call);
  initCall.setName("init");
  initCall.mutableArgs() = {storageExpr, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo storageInfo;
  storageInfo.index = 11;
  storageInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  storageInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  storageInfo.isFileHandle = true;
  storageInfo.structTypeName = "/std/file/File<Read>";

  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 30;
  int structCopyCalls = 0;
  int layoutLookups = 0;
  std::string error;

  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            initCall,
            locals,
            instructions,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &,
                primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                bool &resolved) {
              access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Local;
              access.local = &storageInfo;
              resolved = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI64, 1234});
              return true;
            },
            [&](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) {
              ++layoutLookups;
              return false;
            },
            [&]() { return nextTempLocal++; },
            [&](int32_t, int32_t, int32_t) {
              ++structCopyCalls;
              return true;
            },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(layoutLookups == 0);
  CHECK(structCopyCalls == 0);
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 11);
}

TEST_CASE("ir lowerer statement binding helper emits indirect uninitialized init") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");
  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Call);
  storageExpr.setName("dereference");
  storageExpr.mutableArgs() = {pointerExpr};

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Literal);
  valueExpr.intWidth = 32;
  valueExpr.setLiteralValue(77);

  primec::Expr initCall;
  initCall.setKind(primec::Expr::Kind::Call);
  initCall.setName("init");
  initCall.mutableArgs() = {storageExpr, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.index = 9;
  pointerInfo.targetsUninitializedStorage = true;
  locals.emplace("ptr", pointerInfo);

  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 50;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            initCall,
            locals,
            instructions,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &,
                primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                bool &resolved) {
              access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect;
              access.pointer = &locals.find("ptr")->second;
              access.pointerExpr = &storageExpr.mutableArgs().front();
              access.typeInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              resolved = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back(
                  {primec::IrOpcode::PushI32, static_cast<uint64_t>(expr.literalValue())});
              return true;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&]() { return nextTempLocal++; },
            [](int32_t, int32_t, int32_t) { return true; },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 8);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 9);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[2].op == primec::IrOpcode::PushI32);
  CHECK(instructions[2].imm == 77);
  CHECK(instructions[4].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[5].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[6].op == primec::IrOpcode::StoreIndirect);
  CHECK(instructions[7].op == primec::IrOpcode::Pop);
}

TEST_CASE("ir lowerer statement binding helper emits indirect struct init via ptr copy") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr refExpr;
  refExpr.setKind(primec::Expr::Kind::Name);
  refExpr.setName("ref");
  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Call);
  storageExpr.setName("dereference");
  storageExpr.mutableArgs() = {refExpr};

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("srcPtr");

  primec::Expr initCall;
  initCall.setKind(primec::Expr::Kind::Call);
  initCall.setName("init");
  initCall.mutableArgs() = {storageExpr, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo refInfo;
  refInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  refInfo.index = 11;
  refInfo.targetsUninitializedStorage = true;
  refInfo.structTypeName = "/Pair";
  locals.emplace("ref", refInfo);

  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 30;
  int copiedSlotCount = 0;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            initCall,
            locals,
            instructions,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &,
                primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                bool &resolved) {
              access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect;
              access.pointer = &locals.find("ref")->second;
              access.pointerExpr = &storageExpr.mutableArgs().front();
              access.typeInfo.structPath = "/Pair";
              resolved = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI64, 1234});
              return true;
            },
            [](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layout) {
              if (structPath != "/Pair") {
                return false;
              }
              layout.totalSlots = 3;
              return true;
            },
            [&]() { return nextTempLocal++; },
            [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slotCount) {
              copiedSlotCount = slotCount;
              instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(destPtrLocal)});
              instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(srcPtrLocal)});
              return true;
            },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(copiedSlotCount == 3);
  CHECK_FALSE(instructions.empty());
}

TEST_CASE("ir lowerer statement binding helper skips indirect struct copy for file handles") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr refExpr;
  refExpr.setKind(primec::Expr::Kind::Name);
  refExpr.setName("ref");
  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Call);
  storageExpr.setName("dereference");
  storageExpr.mutableArgs() = {refExpr};

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Call);
  valueExpr.setName("/std/file/File<Read>");

  primec::Expr initCall;
  initCall.setKind(primec::Expr::Kind::Call);
  initCall.setName("init");
  initCall.mutableArgs() = {storageExpr, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo refInfo;
  refInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  refInfo.index = 11;
  refInfo.targetsUninitializedStorage = true;
  refInfo.isFileHandle = true;
  refInfo.structTypeName = "/std/file/File<Read>";
  locals.emplace("ref", refInfo);

  std::vector<primec::IrInstruction> instructions;
  int32_t nextTempLocal = 30;
  int structCopyCalls = 0;
  int layoutLookups = 0;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            initCall,
            locals,
            instructions,
            [&](const primec::ir_lowerer::HirExprView &,
                const primec::ir_lowerer::LocalMap &,
                primec::ir_lowerer::UninitializedStorageAccessInfo &access,
                bool &resolved) {
              access.location = primec::ir_lowerer::UninitializedStorageAccessInfo::Location::Indirect;
              access.pointer = &locals.find("ref")->second;
              access.pointerExpr = &storageExpr.mutableArgs().front();
              access.typeInfo.structPath = "/std/file/File<Read>";
              resolved = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI64, 1234});
              return true;
            },
            [&](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) {
              ++layoutLookups;
              return false;
            },
            [&]() { return nextTempLocal++; },
            [&](int32_t, int32_t, int32_t) {
              ++structCopyCalls;
              return true;
            },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(layoutLookups == 0);
  CHECK(structCopyCalls == 0);
  REQUIRE(instructions.size() == 8);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 11);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[2].op == primec::IrOpcode::PushI64);
  CHECK(instructions[4].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[5].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[6].op == primec::IrOpcode::StoreIndirect);
  CHECK(instructions[7].op == primec::IrOpcode::Pop);
}

TEST_CASE("ir lowerer statement binding helper validates uninitialized init drop diagnostics") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageInitDropEmitResult;

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("init");
  callExpr.mutableArgs().push_back(primec::Expr{});

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;

  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            callExpr,
            locals,
            instructions,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::UninitializedStorageAccessInfo &,
               bool &) { return true; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
            []() { return 0; },
            [](int32_t, int32_t, int32_t) { return true; },
            error) == EmitResult::Error);
  CHECK(error == "init requires exactly 2 arguments");

  primec::Expr dropCall;
  dropCall.setKind(primec::Expr::Kind::Call);
  dropCall.setName("drop");
  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("x");
  dropCall.mutableArgs() = {storageExpr};

  error.clear();
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
            dropCall,
            locals,
            instructions,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::UninitializedStorageAccessInfo &,
               bool &resolved) {
              resolved = false;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return true; },
            []() { return 0; },
            [](int32_t, int32_t, int32_t) { return true; },
            error) == EmitResult::Error);
  CHECK(error == "drop requires uninitialized storage");
}

TEST_CASE("ir lowerer statement binding helper emits uninitialized take statements") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageTakeEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr takeCall;
  takeCall.setKind(primec::Expr::Kind::Call);
  takeCall.setName("take");
  takeCall.mutableArgs() = {storageExpr};

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageTakeStatement(
            takeCall,
            locals,
            instructions,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::UninitializedStorageAccessInfo &,
               bool &resolved) {
              resolved = true;
              return true;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::PushI64, 7});
              return true;
            }) == EmitResult::Emitted);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].op == primec::IrOpcode::Pop);
}

TEST_CASE("ir lowerer statement binding helper skips non-emittable take statements") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageTakeEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr takeCall = storageExpr;
  takeCall.setKind(primec::Expr::Kind::Call);
  takeCall.setName("take");
  takeCall.mutableArgs() = {storageExpr};

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageTakeStatement(
            takeCall,
            locals,
            instructions,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::UninitializedStorageAccessInfo &,
               bool &resolved) {
              resolved = false;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            }) == EmitResult::NotMatched);
  CHECK(error.empty());
  CHECK(instructions.empty());

  primec::Expr wrongArity = takeCall;
  wrongArity.mutableArgs().push_back(storageExpr);
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageTakeStatement(
            wrongArity,
            locals,
            instructions,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::UninitializedStorageAccessInfo &,
               bool &resolved) {
              resolved = true;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            }) == EmitResult::NotMatched);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer statement binding helper surfaces take resolution errors") {
  using EmitResult = primec::ir_lowerer::UninitializedStorageTakeEmitResult;

  primec::Expr storageExpr;
  storageExpr.setKind(primec::Expr::Kind::Name);
  storageExpr.setName("slot");

  primec::Expr takeCall;
  takeCall.setKind(primec::Expr::Kind::Call);
  takeCall.setName("take");
  takeCall.mutableArgs() = {storageExpr};

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitUninitializedStorageTakeStatement(
            takeCall,
            locals,
            instructions,
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::UninitializedStorageAccessInfo &,
               bool &) { return false; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            }) == EmitResult::Error);
}

TEST_CASE("ir lowerer statement binding helper emits print statement builtins") {
  using EmitResult = primec::ir_lowerer::StatementPrintPathSpaceEmitResult;

  primec::Expr argExpr;
  argExpr.setKind(primec::Expr::Kind::Literal);
  argExpr.intWidth = 32;
  argExpr.setLiteralValue(3);

  primec::Expr stmt;
  stmt.setKind(primec::Expr::Kind::Call);
  stmt.setName("print_line");
  stmt.mutableArgs() = {argExpr};

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  int printCalls = 0;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitPrintPathSpaceStatementBuiltin(
            stmt,
            locals,
            [&](const primec::ir_lowerer::HirExprView &printedArg,
                const primec::ir_lowerer::LocalMap &,
                const primec::ir_lowerer::PrintBuiltin &builtin) {
              ++printCalls;
              CHECK(printedArg.literalValue() == 3);
              CHECK(builtin.name == "print_line");
              CHECK(builtin.newline);
              CHECK(builtin.target == primec::ir_lowerer::PrintTarget::Out);
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            instructions,
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(printCalls == 1);
  CHECK(instructions.empty());
}


TEST_SUITE_END();
