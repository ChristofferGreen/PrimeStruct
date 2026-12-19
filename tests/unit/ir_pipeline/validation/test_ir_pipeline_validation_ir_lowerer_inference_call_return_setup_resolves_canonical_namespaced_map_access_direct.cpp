#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inference call-return setup resolves canonical namespaced map access directly") {
  primec::Definition receiverAtDef;
  receiverAtDef.fullPath = "/map/at";
  primec::Definition canonicalAtDef;
  canonicalAtDef.fullPath = "/std/collections/map/at";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/std/collections/map/at", &canonicalAtDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/map/at") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/map/at") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::ir_lowerer::HirExprView &methodExpr,
          const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "at" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverAtDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return expr.name(); },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/map/at");
  callExpr.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup resolves canonical namespaced map at unsafe directly") {
  primec::Definition receiverAtUnsafeDef;
  receiverAtUnsafeDef.fullPath = "/map/at_unsafe";
  primec::Definition canonicalAtUnsafeDef;
  canonicalAtUnsafeDef.fullPath = "/std/collections/map/at_unsafe";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/std/collections/map/at_unsafe", &canonicalAtUnsafeDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/map/at_unsafe") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/map/at_unsafe") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::ir_lowerer::HirExprView &methodExpr,
          const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "at_unsafe" ||
        methodExpr.args().empty()) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverAtUnsafeDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return expr.name(); },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/map/at_unsafe");
  callExpr.mutableArgs() = {receiverExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup resolves namespaced push definition directly") {
  primec::Definition receiverPushDef;
  receiverPushDef.fullPath = "/vector/push";
  primec::Definition canonicalPushDef;
  canonicalPushDef.fullPath = "/std/collections/vector/push";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/std/collections/vector/push", &canonicalPushDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/vector/push") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/vector/push") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::ir_lowerer::HirExprView &methodExpr,
          const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "push" ||
        methodExpr.args().size() != 2) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverPushDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return expr.name(); },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Literal);
  valueExpr.intWidth = 32;
  valueExpr.setLiteralValue(7);
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/vector/push");
  callExpr.mutableArgs() = {receiverExpr, valueExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference call-return setup resolves namespaced pop definition directly") {
  primec::Definition receiverPopDef;
  receiverPopDef.fullPath = "/vector/pop";
  primec::Definition canonicalPopDef;
  canonicalPopDef.fullPath = "/std/collections/vector/pop";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/std/collections/vector/pop", &canonicalPopDef},
  };

  bool resolveReceiverHelper = true;
  int resolveMethodCalls = 0;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    out.returnsVoid = false;
    out.returnsArray = false;
    if (path == "/vector/pop") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return true;
    }
    if (path == "/std/collections/vector/pop") {
      out.kind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
      return true;
    }
    return false;
  };
  state.resolveMethodCallDefinition =
      [&](const primec::ir_lowerer::HirExprView &methodExpr,
          const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    ++resolveMethodCalls;
    if (!resolveReceiverHelper || !methodExpr.isMethodCall || methodExpr.name() != "pop" ||
        methodExpr.args().size() != 1) {
      return nullptr;
    }
    if (methodExpr.args().front().kind() == primec::Expr::Kind::Name &&
        methodExpr.args().front().name() == "values") {
      return &receiverPopDef;
    }
    return nullptr;
  };

  const primec::validation_test_support::DefMapHirScope hirScope(defMap, state.getReturnInfo);
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return expr.name(); },
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error.empty());

  primec::Expr receiverExpr;
  receiverExpr.setKind(primec::Expr::Kind::Name);
  receiverExpr.setName("values");
  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("/std/collections/vector/pop");
  callExpr.mutableArgs() = {receiverExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);

  resolveReceiverHelper = false;
  resolveMethodCalls = 0;
  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(state.inferCallExprDirectReturnKind(callExpr, {}, kindOut) ==
        primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);
  CHECK(resolveMethodCalls == 0);
}

TEST_CASE("ir lowerer inference expr-kind call-return setup validates dependencies") {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.resolveMethodCallDefinition = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) {
    return static_cast<primec::ir_lowerer::HirDefinitionPtr>(nullptr);
  };

  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceExprKindCallReturnSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = {},
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
      },
      state,
      error));
  CHECK(error == "native backend missing inference expr-kind call-return setup dependency: resolveExprPath");
}

TEST_CASE("ir lowerer inference return-info setup handles declared return transforms") {
  primec::Definition definition;
  definition.fullPath = "/callee";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs = {"i64"};
  definition.transforms.push_back(returnTransform);

  primec::ir_lowerer::ReturnInfo info;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceReturnInfoSetup(
      {
          .resolveStructTypeName =
              [](const std::string &, const std::string &, std::string &) { return false; },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .bindingKind =
              [](const primec::ir_lowerer::HirExprView &) {
                return primec::ir_lowerer::LocalInfo::Kind::Value;
              },
          .bindingValueKind =
              [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                      primec::ir_lowerer::LocalInfo &) {},
          .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string{}; },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .inferArrayElementKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .lowerMatchToIf = [](const primec::ir_lowerer::HirExprView &,
                               primec::Expr &,
                               std::string &) { return true; },
      },
      definition,
      info,
      error));
  CHECK(error.empty());
  CHECK_FALSE(info.returnsVoid);
  CHECK_FALSE(info.returnsArray);
  CHECK(info.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer inference return-info setup treats pointerish returns as address-like i64") {
  auto checkReturnType = [](const std::string &returnType) {
    primec::Definition definition;
    definition.fullPath = "/pointerish";
    primec::Transform returnTransform;
    returnTransform.name = "return";
    returnTransform.templateArgs = {returnType};
    definition.transforms.push_back(returnTransform);

    primec::ir_lowerer::ReturnInfo info;
    std::string error;
    CHECK(primec::ir_lowerer::runLowerInferenceReturnInfoSetup(
        {
            .resolveStructTypeName =
                [](const std::string &, const std::string &, std::string &) { return false; },
            .resolveStructArrayInfoFromPath =
                [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) {
                  return false;
                },
            .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
            .bindingKind =
                [](const primec::ir_lowerer::HirExprView &) {
                  return primec::ir_lowerer::LocalInfo::Kind::Value;
                },
            .bindingValueKind =
                [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
                  return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
                },
            .inferExprKind =
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
                },
            .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
            .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                        primec::ir_lowerer::LocalInfo &) {},
            .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                       primec::ir_lowerer::LocalInfo &) {},
            .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                       primec::ir_lowerer::LocalInfo &) {},
            .inferStructExprPath =
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return std::string{};
                },
            .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
            .inferArrayElementKind =
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
                },
            .lowerMatchToIf = [](const primec::ir_lowerer::HirExprView &,
                                 primec::Expr &,
                                 std::string &) { return true; },
        },
        definition,
        info,
        error));
    CHECK(error.empty());
    CHECK_FALSE(info.returnsVoid);
    CHECK_FALSE(info.returnsArray);
    CHECK(info.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  };

  checkReturnType("Pointer<i32>");
  checkReturnType("Reference<i32>");
}

TEST_CASE("ir lowerer inference return-info setup infers auto returns") {
  primec::Definition definition;
  definition.fullPath = "/auto";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs = {"auto"};
  definition.transforms.push_back(returnTransform);

  primec::Expr returnExpr;
  returnExpr.setKind(primec::Expr::Kind::Literal);
  returnExpr.intWidth = 64;
  definition.returnExpr = returnExpr;

  primec::ir_lowerer::ReturnInfo info;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceReturnInfoSetup(
      {
          .resolveStructTypeName =
              [](const std::string &, const std::string &, std::string &) { return false; },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .bindingKind =
              [](const primec::ir_lowerer::HirExprView &) {
                return primec::ir_lowerer::LocalInfo::Kind::Value;
              },
          .bindingValueKind =
              [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &expr,
                 const primec::ir_lowerer::LocalMap &) {
                if (expr.kind() == primec::Expr::Kind::Literal && expr.intWidth == 64) {
                  return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
                }
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                      primec::ir_lowerer::LocalInfo &) {},
          .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string{}; },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .inferArrayElementKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .lowerMatchToIf = [](const primec::ir_lowerer::HirExprView &,
                               primec::Expr &,
                               std::string &) { return true; },
      },
      definition,
      info,
      error));
  CHECK(error.empty());
  CHECK_FALSE(info.returnsVoid);
  CHECK_FALSE(info.returnsArray);
  CHECK(info.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer inference return-info setup infers implicit auto canonical map returns") {
  primec::Definition definition;
  definition.fullPath = "/auto_map";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs = {"auto"};
  definition.transforms.push_back(returnTransform);

  primec::Expr leftKeyExpr;
  leftKeyExpr.setKind(primec::Expr::Kind::StringLiteral);
  leftKeyExpr.setStringValue("left");

  primec::Expr leftValueExpr;
  leftValueExpr.setKind(primec::Expr::Kind::Literal);
  leftValueExpr.intWidth = 32;
  leftValueExpr.setLiteralValue(4);

  primec::Expr rightKeyExpr;
  rightKeyExpr.setKind(primec::Expr::Kind::StringLiteral);
  rightKeyExpr.setStringValue("other");

  primec::Expr rightValueExpr;
  rightValueExpr.setKind(primec::Expr::Kind::Literal);
  rightValueExpr.intWidth = 32;
  rightValueExpr.setLiteralValue(2);

  primec::Expr mapCall;
  mapCall.setKind(primec::Expr::Kind::Call);
  mapCall.setName("/std/collections/map/map");
  mapCall.mutableArgs() = {leftKeyExpr, leftValueExpr, rightKeyExpr, rightValueExpr};
  mapCall.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt, std::nullopt};
  definition.statements.push_back(mapCall);

  primec::ir_lowerer::ReturnInfo info;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceReturnInfoSetup(
      {
          .resolveStructTypeName =
              [](const std::string &, const std::string &, std::string &) { return false; },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .bindingKind =
              [](const primec::ir_lowerer::HirExprView &) {
                return primec::ir_lowerer::LocalInfo::Kind::Value;
              },
          .bindingValueKind =
              [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              },
          .inferExprKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                      primec::ir_lowerer::LocalInfo &) {},
          .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string{}; },
          .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .inferArrayElementKind =
              [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .lowerMatchToIf = [](const primec::ir_lowerer::HirExprView &,
                               primec::Expr &,
                               std::string &) { return true; },
      },
      definition,
      info,
      error));
  CHECK(error.empty());
  CHECK_FALSE(info.returnsVoid);
  CHECK(info.returnsArray);
  CHECK(info.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer inference return-info setup validates dependencies") {
  primec::Definition definition;
  definition.fullPath = "/missing";
  primec::ir_lowerer::ReturnInfo info;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceReturnInfoSetup(
      {
          .resolveStructTypeName = {},
      },
      definition,
      info,
      error));
  CHECK(error == "native backend missing inference return-info setup dependency: resolveStructTypeName");
}

TEST_CASE("ir lowerer inference get-return-info step resolves and caches returns") {
  primec::Definition definition;
  definition.fullPath = "/callee";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs = {"i64"};
  definition.transforms.push_back(returnTransform);

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/callee", &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = {
      .resolveStructTypeName =
          [](const std::string &, const std::string &, std::string &) { return false; },
      .resolveStructArrayInfoFromPath =
          [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
      .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
      .bindingKind =
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
      .bindingValueKind =
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
          },
      .inferExprKind =
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
      .isFileErrorBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
      .setReferenceArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                  primec::ir_lowerer::LocalInfo &) {},
      .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                 primec::ir_lowerer::LocalInfo &) {},
      .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                 primec::ir_lowerer::LocalInfo &) {},
      .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return std::string{}; },
      .isStringBinding = [](const primec::ir_lowerer::HirExprView &) { return false; },
      .inferArrayElementKind =
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
      .lowerMatchToIf = [](const primec::ir_lowerer::HirExprView &,
                           primec::Expr &,
                           std::string &) { return true; },
  };

  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/callee", outInfo, error));
  CHECK(error.empty());
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(returnInfoCache.count("/callee") == 1);
  CHECK(returnInferenceStack.empty());

  defMap.clear();
  outInfo.kind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/callee", outInfo, error));
  CHECK(error.empty());
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}


TEST_SUITE_END();
