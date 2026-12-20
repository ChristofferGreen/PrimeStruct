#include "test_ir_pipeline_validation_callback_factories.h"
#include "test_ir_pipeline_validation_hir_locals_scope.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer inference get-return-info step reports missing definitions") {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = primec::validation_test_support::defaultReturnInfoSetupInput(primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/missing", outInfo, error));
  CHECK(error == "native backend cannot resolve definition: /missing");
}

TEST_CASE("ir lowerer inference get-return-info step treats sums as type returns") {
  primec::Definition sumDefinition;
  sumDefinition.fullPath = "/Choice";
  primec::Transform sumTransform;
  sumTransform.name = "sum";
  sumDefinition.transforms.push_back(sumTransform);

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/Choice", &sumDefinition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = primec::validation_test_support::defaultReturnInfoSetupInput(primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  primec::SemanticProgram semanticProgram;
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirScope51(semanticProgram);
  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/Choice", outInfo, error));
  CHECK(error.empty());
  CHECK(outInfo.returnsArray);
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(returnInfoCache.count("/Choice") == 1);
}

TEST_CASE("ir lowerer inference get-return-info step treats semantic-product sums as type returns") {
  primec::Definition sumDefinition;
  sumDefinition.fullPath = "/std/result/Result__arity2__tabc";
  sumDefinition.semanticNodeId = 37;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {sumDefinition.fullPath, &sumDefinition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = primec::validation_test_support::defaultReturnInfoSetupInput(primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  primec::SemanticProgram semanticProgram;
  semanticProgram.typeMetadata.push_back(primec::SemanticProgramTypeMetadata{
      .fullPath = sumDefinition.fullPath,
      .category = "sum",
      .semanticNodeId = sumDefinition.semanticNodeId,
  });
  semanticProgram.sumTypeMetadata.push_back(primec::SemanticProgramSumTypeMetadata{
      .fullPath = sumDefinition.fullPath,
      .isPublic = false,
      .activeTagTypeText = "u32",
      .payloadStorageText = "array",
      .variantCount = 2,
      .semanticNodeId = sumDefinition.semanticNodeId,
  });
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirScope52(semanticProgram);
  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(
      input, sumDefinition.fullPath, outInfo, error));
  CHECK(error.empty());
  CHECK(outInfo.returnsArray);
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(returnInfoCache.count(sumDefinition.fullPath) == 1);
}

TEST_CASE("ir lowerer inference get-return-info step rejects recursive lookup") {
  primec::Definition definition;
  definition.fullPath = "/callee";
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/callee", &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack = {
      "/callee",
  };
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = primec::validation_test_support::defaultReturnInfoSetupInput(primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/callee", outInfo, error));
  CHECK(error == "native backend return type inference requires explicit annotation on /callee");
}

TEST_CASE("ir lowerer inference get-return-info step validates dependencies") {
  primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input;
  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/callee", outInfo, error));
  CHECK(error == "native backend missing inference get-return-info step dependency: defMap");
}

TEST_CASE("ir lowerer inference get-return-info callback setup wires callback") {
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
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = primec::validation_test_support::defaultReturnInfoSetupInput(primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> getReturnInfo;
  std::string inferenceError;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoCallbackSetup(
      {
          .defMap = &defMap,
          .returnInfoCache = &returnInfoCache,
          .returnInferenceStack = &returnInferenceStack,
          .returnInfoSetupInput = &returnInfoSetupInput,
          .error = &inferenceError,
      },
      getReturnInfo,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(getReturnInfo));

  primec::ir_lowerer::ReturnInfo outInfo;
  CHECK(getReturnInfo("/callee", outInfo));
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(returnInfoCache.count("/callee") == 1);
}

TEST_CASE("ir lowerer inference get-return-info keeps file handles scalar") {
  primec::Definition definition;
  definition.fullPath = "/pkg/open_read";
  definition.namespacePrefix = "/pkg";
  primec::Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs = {"File<Read>"};
  definition.transforms.push_back(returnTransform);

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/open_read", &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = {
      .resolveStructTypeName =
          [](const std::string &typeName, const std::string &, std::string &resolvedOut) {
            if (typeName == "File<Read>") {
              resolvedOut = "/std/file/File<Read>";
              return true;
            }
            return false;
          },
      .resolveStructArrayInfoFromPath =
          [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
      .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
      .bindingKind =
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
      .bindingValueKind =
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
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
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(
      input, "/pkg/open_read", outInfo, error));
  CHECK(error.empty());
  CHECK_FALSE(outInfo.returnsVoid);
  CHECK_FALSE(outInfo.returnsArray);
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK_FALSE(outInfo.isResult);
}

TEST_CASE("ir lowerer inference get-return-info callback setup validates dependencies") {
  std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> getReturnInfo;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceGetReturnInfoCallbackSetup(
      {},
      getReturnInfo,
      error));
  CHECK(error == "native backend missing inference get-return-info callback setup dependency: defMap");
  CHECK_FALSE(static_cast<bool>(getReturnInfo));
}

TEST_CASE("ir lowerer inference get-return-info setup wires callback") {
  primec::Program program;
  const primec::ir_lowerer::HirProgramView programView(program);
  program.definitions.emplace_back();
  primec::Definition &definition = program.definitions.back();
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

  std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> getReturnInfo;
  std::string inferenceError;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoSetup(
      {
          .program = &programView,
          .defMap = &defMap,
          .returnInfoCache = &returnInfoCache,
          .returnInferenceStack = &returnInferenceStack,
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
          .error = &inferenceError,
      },
      getReturnInfo,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(getReturnInfo));

  primec::ir_lowerer::ReturnInfo outInfo;
  CHECK(getReturnInfo("/callee", outInfo));
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(returnInfoCache.count("/callee") == 1);
}

TEST_CASE("ir lowerer inference get-return-info setup validates dependencies") {
  primec::Program program;
  const primec::ir_lowerer::HirProgramView programView(program);
  std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> getReturnInfo;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceGetReturnInfoSetup(
      {
          .program = &programView,
      },
      getReturnInfo,
      error));
  CHECK(error == "native backend missing inference get-return-info setup dependency: defMap");
  CHECK_FALSE(static_cast<bool>(getReturnInfo));
}

TEST_CASE("ir lowerer inference get-return-info step uses semantic-product return metadata") {
  primec::Definition definition;
  definition.fullPath = "/pkg/current";
  definition.namespacePrefix = "/pkg";
  definition.semanticNodeId = 91;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/current", &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput = {
      .resolveStructTypeName =
          [](const std::string &typeName, const std::string &, std::string &structPathOut) {
            if (typeName == "Pair") {
              structPathOut = "/pkg/Pair";
              return true;
            }
            return false;
          },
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

  primec::SemanticProgram semanticProgram;
  semanticProgram.callableSummaries.push_back(primec::SemanticProgramCallableSummary{
      .isExecution = false,
      .returnKind = "int64",
      .isCompute = false,
      .isUnsafe = false,
      .activeEffects = {},
      .activeCapabilities = {},
      .hasResultType = true,
      .resultTypeHasValue = true,
      .resultValueType = "StalePair",
      .resultErrorType = "StaleError",
      .hasOnError = false,
      .onErrorHandlerPath = "",
      .onErrorErrorType = "",
      .onErrorBoundArgCount = 0,
      .semanticNodeId = 91,
      .provenanceHandle = 0,
      .fullPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/pkg/current"),
      .resultValueTypeId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "Pair"),
      .resultErrorTypeId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "MyError"),
  });
  semanticProgram.publishedRoutingLookups.callableSummaryIndicesByPathId.insert_or_assign(
      semanticProgram.callableSummaries.back().fullPathId,
      0);
  semanticProgram.returnFacts.push_back(primec::SemanticProgramReturnFact{
      .returnKind = "int64",
      .structPath = "/pkg/Pair",
      .bindingTypeText = "Result<StalePair, StaleError>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 91,
      .definitionPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/pkg/legacy"),
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "Result<Pair, MyError>"),
  });
  semanticProgram.publishedRoutingLookups.returnFactIndicesByDefinitionId
      .insert_or_assign(91, 0);
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);
  const HirCallTargetsScope hirScope53(semanticProgram);

  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(input, "/pkg/current", outInfo, error));
  CHECK(error.empty());
  CHECK(outInfo.isResult);
  CHECK(outInfo.resultHasValue);
  CHECK(outInfo.resultValueStructType == "/pkg/Pair");
  CHECK(outInfo.resultErrorType == "MyError");
  CHECK(returnInfoCache.count("/pkg/current") == 1);
}

TEST_CASE("ir lowerer inference get-return-info setup precomputes semantic-product return metadata") {
  primec::Program program;
  const primec::ir_lowerer::HirProgramView programView(program);
  program.definitions.emplace_back();
  primec::Definition &definition = program.definitions.back();
  definition.fullPath = "/pkg/current";
  definition.namespacePrefix = "/pkg";
  definition.semanticNodeId = 97;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/current", &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;

  primec::SemanticProgram semanticProgram;
  semanticProgram.callableSummaries.push_back(primec::SemanticProgramCallableSummary{
      .isExecution = false,
      .returnKind = "void",
      .isCompute = false,
      .isUnsafe = false,
      .activeEffects = {},
      .activeCapabilities = {},
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .hasOnError = false,
      .onErrorHandlerPath = "",
      .onErrorErrorType = "",
      .onErrorBoundArgCount = 0,
      .semanticNodeId = 97,
      .provenanceHandle = 0,
      .fullPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/pkg/current"),
      .returnKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "array"),
  });
  semanticProgram.publishedRoutingLookups.callableSummaryIndicesByPathId.insert_or_assign(
      semanticProgram.callableSummaries.back().fullPathId,
      0);
  semanticProgram.returnFacts.push_back(primec::SemanticProgramReturnFact{
      .returnKind = "array",
      .structPath = "/vector",
      .bindingTypeText = "vector<StalePair>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 0,
      .sourceColumn = 0,
      .semanticNodeId = 97,
      .definitionPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/pkg/current"),
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "vector<Pair>"),
  });
  semanticProgram.publishedRoutingLookups.returnFactIndicesByDefinitionId
      .insert_or_assign(97, 0);
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> getReturnInfo;
  std::string inferenceError;
  std::string error;
  const HirCallTargetsScope hirScope54(semanticProgram);
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoSetup(
      {
          .program = &programView,
          .defMap = &defMap,
          .returnInfoCache = &returnInfoCache,
          .returnInferenceStack = &returnInferenceStack,
          .resolveStructTypeName =
              [](const std::string &typeName, const std::string &, std::string &structPathOut) {
                if (typeName == "Pair") {
                  structPathOut = "/pkg/Pair";
                  return true;
                }
                return false;
              },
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
          .error = &inferenceError,
      },
      getReturnInfo,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(getReturnInfo));
  CHECK(returnInfoCache.count("/pkg/current") == 1);

  defMap.clear();
  primec::ir_lowerer::ReturnInfo outInfo;
  CHECK(getReturnInfo("/pkg/current", outInfo));
  CHECK(outInfo.returnsArray);
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer inference get-return-info setup requires published callable summary maps") {
  primec::Program program;
  const primec::ir_lowerer::HirProgramView programView(program);
  program.definitions.emplace_back();
  primec::Definition &definition = program.definitions.back();
  definition.fullPath = "/pkg/current";
  definition.namespacePrefix = "/pkg";
  definition.semanticNodeId = 98;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {"/pkg/current", &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;

  primec::SemanticProgram semanticProgram;
  semanticProgram.callableSummaries.push_back(primec::SemanticProgramCallableSummary{
      .isExecution = false,
      .returnKind = "void",
      .isCompute = false,
      .isUnsafe = false,
      .activeEffects = {},
      .activeCapabilities = {},
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .hasOnError = false,
      .onErrorHandlerPath = "",
      .onErrorErrorType = "",
      .onErrorBoundArgCount = 0,
      .semanticNodeId = 98,
      .provenanceHandle = 0,
      .fullPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/pkg/current"),
      .returnKindId = primec::semanticProgramInternCallTargetString(semanticProgram, "void"),
  });
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> getReturnInfo;
  std::string inferenceError;
  std::string error;
  const HirCallTargetsScope hirScope55(semanticProgram);
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceGetReturnInfoSetup(
      {
          .program = &programView,
          .defMap = &defMap,
          .returnInfoCache = &returnInfoCache,
          .returnInferenceStack = &returnInferenceStack,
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
          .error = &inferenceError,
      },
      getReturnInfo,
      error));
  // The HIR copies carry the summary by path, so the lowerer reports the missing summary of the path; the path id
  // diagnostic belongs to the product validation (validateSemanticProductForLowering).
  CHECK(error == "missing semantic-product callable summary: /pkg/current");
  CHECK(returnInfoCache.empty());
  CHECK_FALSE(static_cast<bool>(getReturnInfo));
}

TEST_CASE("ir lowerer inference rejects canonical count auto wrappers without semantic product") {
  primec::Program program;
  const primec::ir_lowerer::HirProgramView programView(program);
  program.definitions.reserve(2);
  program.definitions.emplace_back();
  program.definitions.emplace_back();
  primec::Definition &canonicalCountDef = program.definitions[0];
  primec::Definition &projectDef = program.definitions[1];
  canonicalCountDef.fullPath = "/std/collections/map/count_ref";
  primec::Transform countReturnTransform;
  countReturnTransform.name = "return";
  countReturnTransform.templateArgs = {"i32"};
  canonicalCountDef.transforms.push_back(countReturnTransform);

  projectDef.fullPath = "/project";
  primec::Transform projectReturnTransform;
  projectReturnTransform.name = "return";
  projectReturnTransform.templateArgs = {"auto"};
  projectDef.transforms.push_back(projectReturnTransform);

  primec::Expr refParam;
  refParam.isBinding = true;
  refParam.setName("ref");
  primec::Transform refTransform;
  refTransform.name = "Reference";
  refTransform.templateArgs = {"std/collections/map<i32, i32>"};
  refParam.mutableTransforms().push_back(refTransform);
  refParam.rewrittenFromNodeId = 1;
  projectDef.parameters.push_back(refParam);

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("/std/collections/map/count_ref");
  primec::Expr refName;
  refName.setKind(primec::Expr::Kind::Name);
  refName.setName("ref");
  countCall.mutableArgs() = {refName};
  projectDef.returnExpr = countCall;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalCountDef.fullPath, &canonicalCountDef},
      {projectDef.fullPath, &projectDef},
  };
  std::unordered_map<std::string, std::string> importAliases;
  std::unordered_set<std::string> structNames;

  // The binding adapters answer from the HIR type of the expression a parameter names.
  HirNodeTypesScope hir;
  hir.expr(1, "Reference<std/collections/map<i32, i32>>").astFacts(program).install();
  const primec::ir_lowerer::BindingTypeAdapters bindingAdapters =
      primec::ir_lowerer::makeBindingTypeAdapters();

  const primec::ir_lowerer::HirProductSuppression noHirProduct;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::runLowerInferenceSetup(
      {
          .program = &programView,
          .defMap = &defMap,
          .importAliases = &importAliases,
          .structNames = &structNames,
          .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                 const primec::ir_lowerer::LocalMap &) { return false; },
          .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; },
          .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
          .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return false; },
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) {
                if (expr.kind() == primec::Expr::Kind::Call && !expr.name().empty() &&
                    expr.name().front() != '/') {
                  return std::string("/") + expr.name();
                }
                return expr.name();
              },
          .getBuiltinOperatorName = [](const primec::ir_lowerer::HirExprView &,
                                       std::string &) { return false; },
          .resolveStructArrayInfoFromPath =
              [](const std::string &, primec::ir_lowerer::StructArrayTypeInfo &) { return false; },
          .inferStructExprPath = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return std::string(); },
          .resolveStructFieldSlot = [](const std::string &,
                                       const std::string &,
                                       primec::ir_lowerer::StructSlotFieldInfo &) { return false; },
          .resolveUninitializedStorage =
              [](const primec::ir_lowerer::HirExprView &,
                 const primec::ir_lowerer::LocalMap &,
                 primec::ir_lowerer::UninitializedStorageAccessInfo &,
                 bool &resolved) {
                resolved = false;
                return true;
              },
          .hasMathImport = false,
          .combineNumericKinds =
              [](primec::ir_lowerer::LocalInfo::ValueKind left,
                 primec::ir_lowerer::LocalInfo::ValueKind right) {
                return (left == right) ? left : primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
              },
          .getMathConstantName = [](const std::string &, std::string &) { return false; },
          .resolveStructTypeName =
              [](const std::string &, const std::string &, std::string &) { return false; },
          .isBindingMutable = [](const primec::ir_lowerer::HirExprView &) { return false; },
          .bindingKind = bindingAdapters.bindingKind,
          .bindingValueKind = bindingAdapters.bindingValueKind,
          .isFileErrorBinding = bindingAdapters.isFileErrorBinding,
          .setReferenceArrayInfo = bindingAdapters.setReferenceArrayInfo,
          .applyStructArrayInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .applyStructValueInfo = [](const primec::ir_lowerer::HirExprView &,
                                     primec::ir_lowerer::LocalInfo &) {},
          .isStringBinding = bindingAdapters.isStringBinding,
          .lowerMatchToIf =
              [](const primec::ir_lowerer::HirExprView &expr,
                 primec::Expr &expandedExpr,
                 std::string &) {
                expandedExpr = expr.toExpr();
                return true;
              },
      },
      state,
      error));
  CHECK(error == "unable to infer return type on /project");
  CHECK_FALSE(static_cast<bool>(state.getReturnInfo));
}

TEST_CASE("ir lowerer inference expr-kind dispatch setup wires callback") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.kind() == primec::Expr::Kind::BoolLiteral) {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
      return true;
    }
    if (expr.kind() == primec::Expr::Kind::StringLiteral) {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::String;
      return true;
    }
    return false;
  };
  state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &expr,
                                   const primec::ir_lowerer::LocalMap &,
                                   primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.name() == "base") {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      return true;
    }
    return false;
  };
  state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &expr,
                                           const primec::ir_lowerer::LocalMap &,
                                           primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.name() == "direct") {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
      return primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved;
    }
    if (expr.name() == "unsupported") {
      return primec::ir_lowerer::CallExpressionReturnKindResolution::MatchedButUnsupported;
    }
    return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
  };
  state.inferCallExprCountAccessGpuFallbackKind =
      [](const primec::ir_lowerer::HirExprView &expr,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        if (expr.name() == "fallback") {
          kindOut = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
          return true;
        }
        return false;
      };
  state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &expr,
                                               const primec::ir_lowerer::LocalMap &,
                                               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.name() == "operator") {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
      return true;
    }
    return false;
  };
  state.inferCallExprControlFlowFallbackKind =
      [](const primec::ir_lowerer::HirExprView &expr,
         const primec::ir_lowerer::LocalMap &,
         std::string &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        if (expr.name() == "flow") {
          kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Float32;
          return true;
        }
        return false;
      };
  state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &expr,
                                              const primec::ir_lowerer::LocalMap &,
                                              primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.name() == "pointer") {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::String;
      return true;
    }
    return false;
  };

  primec::Definition resultDefinition;
  resultDefinition.fullPath = "/statusResult";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap{
      {"/statusResult", &resultDefinition},
  };

  state.getReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &out) {
    if (path != "/statusResult") {
      return false;
    }
    out.kind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
    out.isResult = true;
    out.resultHasValue = true;
    out.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
    out.resultErrorType = "ContainerError";
    return true;
  };

  std::string inferenceError;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return "/" + expr.name(); },
          .error = &inferenceError,
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferExprKind));

  primec::Expr boolExpr;
  boolExpr.setKind(primec::Expr::Kind::BoolLiteral);
  CHECK(state.inferExprKind(boolExpr, primec::ir_lowerer::LocalMap{}) == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr directExpr;
  directExpr.setKind(primec::Expr::Kind::Call);
  directExpr.setName("direct");
  CHECK(state.inferExprKind(directExpr, primec::ir_lowerer::LocalMap{}) == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr unsupportedExpr;
  unsupportedExpr.setKind(primec::Expr::Kind::Call);
  unsupportedExpr.setName("unsupported");
  CHECK(state.inferExprKind(unsupportedExpr, primec::ir_lowerer::LocalMap{}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr fallbackExpr;
  fallbackExpr.setKind(primec::Expr::Kind::Call);
  fallbackExpr.setName("fallback");
  CHECK(state.inferExprKind(fallbackExpr, primec::ir_lowerer::LocalMap{}) == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Call);
  pointerExpr.setName("pointer");
  CHECK(state.inferExprKind(pointerExpr, primec::ir_lowerer::LocalMap{}) == primec::ir_lowerer::LocalInfo::ValueKind::String);

  primec::Expr scopedFileErrorExpr;
  scopedFileErrorExpr.setKind(primec::Expr::Kind::Name);
  scopedFileErrorExpr.setName("FileError");
  scopedFileErrorExpr.setNamespacePrefix("/std/file");

  primec::Expr scopedWhyExpr;
  scopedWhyExpr.setKind(primec::Expr::Kind::Call);
  scopedWhyExpr.isMethodCall = true;
  scopedWhyExpr.setName("why");
  scopedWhyExpr.mutableArgs().push_back(scopedFileErrorExpr);
  CHECK(state.inferExprKind(scopedWhyExpr, primec::ir_lowerer::LocalMap{}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::String);

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo resultLocal;
  resultLocal.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  resultLocal.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  resultLocal.isResult = true;
  resultLocal.resultHasValue = true;
  resultLocal.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  resultLocal.resultErrorType = "ContainerError";
  locals.emplace("status", resultLocal);

  primec::Expr localResultExpr;
  localResultExpr.setKind(primec::Expr::Kind::Name);
  localResultExpr.setName("status");

  primec::Expr tryLocalExpr;
  tryLocalExpr.setKind(primec::Expr::Kind::Call);
  tryLocalExpr.setName("try");
  tryLocalExpr.mutableArgs().push_back(localResultExpr);
  CHECK(state.inferExprKind(tryLocalExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::String);

  primec::Expr resultCallExpr;
  resultCallExpr.setKind(primec::Expr::Kind::Call);
  resultCallExpr.setName("statusResult");

  primec::Expr tryCallExpr;
  tryCallExpr.setKind(primec::Expr::Kind::Call);
  tryCallExpr.setName("try");
  tryCallExpr.mutableArgs().push_back(resultCallExpr);
  CHECK(state.inferExprKind(tryCallExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::String);
}

TEST_CASE("ir lowerer inference expr-kind dispatch prefers builtin comparison fallback over unknown direct return") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.kind() == primec::Expr::Kind::Literal) {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      return true;
    }
    return false;
  };
  state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &,
                                   primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &expr,
                                           const primec::ir_lowerer::LocalMap &,
                                           primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.name() == "greater_than") {
      return primec::ir_lowerer::CallExpressionReturnKindResolution::Resolved;
    }
    return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
  };
  state.inferCallExprCountAccessGpuFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &expr,
                                               const primec::ir_lowerer::LocalMap &,
                                               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.name() == "greater_than") {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
      return true;
    }
    return false;
  };
  state.inferCallExprControlFlowFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         std::string &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                              const primec::ir_lowerer::LocalMap &,
                                              primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::string inferenceError;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return "/" + expr.name(); },
          .error = &inferenceError,
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferExprKind));

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.setLiteralValue(0);
  lhs.intWidth = 32;

  primec::Expr rhs = lhs;

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("greater_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};

  CHECK(state.inferExprKind(comparisonExpr, primec::ir_lowerer::LocalMap{}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer inference expr-kind dispatch infers try from namespaced File constructors") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &,
                                   primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
  };
  state.inferCallExprCountAccessGpuFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.resolveMethodCallDefinition =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprControlFlowFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         std::string &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                              const primec::ir_lowerer::LocalMap &,
                                              primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::string inferenceError;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return "/" + expr.name(); },
          .error = &inferenceError,
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferExprKind));

  primec::Expr fileCall;
  fileCall.setKind(primec::Expr::Kind::Call);
  fileCall.setName("File");
  fileCall.setNamespacePrefix("/std/file");
  fileCall.mutableTemplateArgs() = {"Read"};

  primec::Expr tryExpr;
  tryExpr.setKind(primec::Expr::Kind::Call);
  tryExpr.setName("try");
  tryExpr.mutableArgs().push_back(fileCall);

  CHECK(state.inferExprKind(tryExpr, primec::ir_lowerer::LocalMap{}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer inference expr-kind dispatch rejects stale indexed pointer Result args packs") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &expr,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    if (expr.kind() == primec::Expr::Kind::Literal) {
      kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
      return true;
    }
    return false;
  };
  state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &,
                                   primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
  };
  state.inferCallExprCountAccessGpuFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.resolveMethodCallDefinition =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprControlFlowFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         std::string &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                              const primec::ir_lowerer::LocalMap &,
                                              primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  std::string inferenceError;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath =
              [](const primec::ir_lowerer::HirExprView &expr) { return "/" + expr.name(); },
          .error = &inferenceError,
      },
      state,
      error));
  CHECK(error.empty());
  CHECK(static_cast<bool>(state.inferExprKind));

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo valuesInfo;
  valuesInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  valuesInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  valuesInfo.isArgsPack = true;
  valuesInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  valuesInfo.isResult = true;
  valuesInfo.resultHasValue = true;
  valuesInfo.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  valuesInfo.resultErrorType = "ParseError";
  locals.emplace("values", valuesInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr atExpr;
  atExpr.setKind(primec::Expr::Kind::Call);
  atExpr.setName("at");
  atExpr.mutableArgs().push_back(valuesExpr);
  atExpr.mutableArgs().push_back(indexExpr);

  primec::Expr dereferenceExpr;
  dereferenceExpr.setKind(primec::Expr::Kind::Call);
  dereferenceExpr.setName("dereference");
  dereferenceExpr.mutableArgs().push_back(atExpr);

  primec::Expr tryExpr;
  tryExpr.setKind(primec::Expr::Kind::Call);
  tryExpr.setName("try");
  tryExpr.mutableArgs().push_back(dereferenceExpr);

  CHECK(state.inferExprKind(tryExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE(
    "ir lowerer inference get-return-info step reads a generic instance as its declared scalar") {
  primec::Definition definition;
  definition.fullPath = "/remember_first__t0123";
  definition.semanticNodeId = 51;

  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {definition.fullPath, &definition},
  };
  std::unordered_map<std::string, primec::ir_lowerer::ReturnInfo> returnInfoCache;
  std::unordered_set<std::string> returnInferenceStack;
  const primec::ir_lowerer::LowerInferenceReturnInfoSetupInput returnInfoSetupInput =
      primec::validation_test_support::defaultReturnInfoSetupInput(
          primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::SemanticProgram semanticProgram;
  semanticProgram.callableSummaries.push_back(primec::SemanticProgramCallableSummary{
      .returnKind = "i32",
      .semanticNodeId = 51,
      .fullPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, definition.fullPath),
  });
  semanticProgram.publishedRoutingLookups.callableSummaryIndicesByPathId.insert_or_assign(
      semanticProgram.callableSummaries.back().fullPathId, 0);
  semanticProgram.returnFacts.push_back(primec::SemanticProgramReturnFact{
      .returnKind = "i32",
      .bindingTypeText = "i32",
      .semanticNodeId = 51,
      .definitionPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, definition.fullPath),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
  });
  semanticProgram.publishedRoutingLookups.returnFactIndicesByDefinitionId.insert_or_assign(51, 0);
  const auto semanticIndex = primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  const primec::ir_lowerer::LowerInferenceGetReturnInfoStepInput input = {
      .defMap = &defMap,
      .returnInfoCache = &returnInfoCache,
      .returnInferenceStack = &returnInferenceStack,
      .returnInfoSetupInput = &returnInfoSetupInput,
  };

  primec::ir_lowerer::ReturnInfo outInfo;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceGetReturnInfoStep(
      input, definition.fullPath, outInfo, error));
  CHECK(error.empty());
  CHECK_FALSE(outInfo.returnsArray);
  CHECK_FALSE(outInfo.returnsVoid);
  CHECK(outInfo.kind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_SUITE_END();
