#include "reflection/SemanticsValidateReflectionGeneratedHelpersSerialization.h"

#include "helpers/SemanticsAstBuilders.h"
#include "helpers/SemanticsHelpers.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace primec::semantics {
namespace {

constexpr uint64_t SerializationFormatVersionTag = 1ULL;
constexpr uint64_t DeserializePayloadSizeErrorCode = 1ULL;
constexpr uint64_t DeserializeFormatVersionErrorCode = 2ULL;

} // namespace

bool emitReflectionSerializeHelper(ReflectionGeneratedHelperContext &context) {
  const std::string helperPath = context.def.fullPath + "/Serialize";
  if (context.definitionPaths.count(helperPath) > 0) {
    context.error = "generated reflection helper already exists: " + helperPath;
    return false;
  }

  Definition helper;
  helper.name = "Serialize";
  helper.fullPath = helperPath;
  helper.namespacePrefix = context.def.fullPath;
  helper.sourceLine = context.def.sourceLine;
  helper.sourceColumn = context.def.sourceColumn;

  appendPublicVisibility(helper);
  appendNoEffects(helper);
  Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs.push_back("array<u64>");
  helper.transforms.push_back(std::move(returnTransform));
  helper.parameters.push_back(makeTypeBinding("value", context.def.fullPath, helper.namespacePrefix));

  Expr payloadCall;
  payloadCall.setKind(Expr::Kind::Call);
  payloadCall.setName("array");
  payloadCall.mutableTemplateArgs().push_back("u64");
  payloadCall.mutableArgs().push_back(makeU64LiteralExpr(SerializationFormatVersionTag));
  payloadCall.mutableArgNames().push_back(std::nullopt);
  for (const auto &fieldName : context.fieldNames) {
    Expr convertFieldExpr;
    convertFieldExpr.setKind(Expr::Kind::Call);
    convertFieldExpr.setName("convert");
    convertFieldExpr.mutableTemplateArgs().push_back("u64");
    convertFieldExpr.mutableArgs().push_back(makeFieldAccessExpr("value", fieldName));
    convertFieldExpr.mutableArgNames().push_back(std::nullopt);
    payloadCall.mutableArgs().push_back(std::move(convertFieldExpr));
    payloadCall.mutableArgNames().push_back(std::nullopt);
  }
  helper.returnExpr = std::move(payloadCall);
  helper.hasReturnStatement = true;

  context.rewrittenDefinitions.push_back(std::move(helper));
  context.definitionPaths.insert(helperPath);
  return true;
}

bool emitReflectionDeserializeHelper(ReflectionGeneratedHelperContext &context) {
  const std::string helperPath = context.def.fullPath + "/Deserialize";
  if (context.definitionPaths.count(helperPath) > 0) {
    context.error = "generated reflection helper already exists: " + helperPath;
    return false;
  }

  Definition helper;
  helper.name = "Deserialize";
  helper.fullPath = helperPath;
  helper.namespacePrefix = context.def.fullPath;
  helper.sourceLine = context.def.sourceLine;
  helper.sourceColumn = context.def.sourceColumn;

  appendPublicVisibility(helper);
  appendNoEffects(helper);
  Transform returnTransform;
  returnTransform.name = "return";
  returnTransform.templateArgs.push_back("Result<FileError>");
  helper.transforms.push_back(std::move(returnTransform));
  helper.parameters.push_back(makeTypeBinding("value", context.def.fullPath, helper.namespacePrefix, true));
  helper.parameters.push_back(makeTypeBinding("payload", "array<u64>", helper.namespacePrefix));

  Expr payloadCountExpr;
  payloadCountExpr.setKind(Expr::Kind::Call);
  payloadCountExpr.setName("count");
  payloadCountExpr.mutableArgs().push_back(makeNameExpr("payload"));
  payloadCountExpr.mutableArgNames().push_back(std::nullopt);
  // Backends reject non-arithmetic/comparison calls nested inside another
  // expression (e.g. `not_equal(count(payload), N)`) - bind the count to a
  // local first, matching the shape ordinary hand-written code would use.
  Expr payloadCountBinding;
  payloadCountBinding.setKind(Expr::Kind::Call);
  payloadCountBinding.isBinding = true;
  payloadCountBinding.setName("payloadCount");
  Transform payloadCountType;
  payloadCountType.name = "i32";
  payloadCountBinding.mutableTransforms().push_back(std::move(payloadCountType));
  payloadCountBinding.mutableArgs().push_back(std::move(payloadCountExpr));
  payloadCountBinding.mutableArgNames().push_back(std::nullopt);
  helper.statements.push_back(std::move(payloadCountBinding));
  Expr sizeCheckExpr =
      makeBinaryCallExpr("not_equal",
                         makeNameExpr("payloadCount"),
                         makeI32LiteralExpr(static_cast<uint64_t>(context.fieldNames.size() + 1)));
  std::vector<Expr> sizeCheckBody;
  sizeCheckBody.push_back(makeReturnStatementExpr(makeI32LiteralExpr(DeserializePayloadSizeErrorCode)));
  helper.statements.push_back(makeIfStatementExpr(
      std::move(sizeCheckExpr), makeEnvelopeExpr("then", std::move(sizeCheckBody)), makeEnvelopeExpr("else", {})));

  Expr payloadVersionExpr;
  payloadVersionExpr.setKind(Expr::Kind::Call);
  payloadVersionExpr.setName("at");
  payloadVersionExpr.mutableArgs().push_back(makeNameExpr("payload"));
  payloadVersionExpr.mutableArgNames().push_back(std::nullopt);
  payloadVersionExpr.mutableArgs().push_back(makeI32LiteralExpr(0));
  payloadVersionExpr.mutableArgNames().push_back(std::nullopt);
  Expr formatCheckExpr =
      makeBinaryCallExpr("not_equal", std::move(payloadVersionExpr), makeU64LiteralExpr(SerializationFormatVersionTag));
  std::vector<Expr> formatCheckBody;
  formatCheckBody.push_back(makeReturnStatementExpr(makeI32LiteralExpr(DeserializeFormatVersionErrorCode)));
  helper.statements.push_back(makeIfStatementExpr(
      std::move(formatCheckExpr), makeEnvelopeExpr("then", std::move(formatCheckBody)), makeEnvelopeExpr("else", {})));

  for (size_t fieldIndex = 0; fieldIndex < context.fieldNames.size(); ++fieldIndex) {
    const std::string &fieldName = context.fieldNames[fieldIndex];
    std::string fieldTypeName = "int";
    const auto fieldTypeIt = context.fieldTypeNames.find(fieldName);
    if (fieldTypeIt != context.fieldTypeNames.end()) {
      fieldTypeName = fieldTypeIt->second;
    }

    Expr payloadFieldExpr;
    payloadFieldExpr.setKind(Expr::Kind::Call);
    payloadFieldExpr.setName("at");
    payloadFieldExpr.mutableArgs().push_back(makeNameExpr("payload"));
    payloadFieldExpr.mutableArgNames().push_back(std::nullopt);
    payloadFieldExpr.mutableArgs().push_back(
        makeI32LiteralExpr(static_cast<uint64_t>(fieldIndex + 1)));
    payloadFieldExpr.mutableArgNames().push_back(std::nullopt);

    Expr convertFieldExpr;
    convertFieldExpr.setKind(Expr::Kind::Call);
    convertFieldExpr.setName("convert");
    convertFieldExpr.mutableTemplateArgs().push_back(fieldTypeName);
    convertFieldExpr.mutableArgs().push_back(std::move(payloadFieldExpr));
    convertFieldExpr.mutableArgNames().push_back(std::nullopt);

    Expr assignExpr;
    assignExpr.setKind(Expr::Kind::Call);
    assignExpr.setName("assign");
    assignExpr.mutableArgs().push_back(makeFieldAccessExpr("value", fieldName));
    assignExpr.mutableArgNames().push_back(std::nullopt);
    assignExpr.mutableArgs().push_back(std::move(convertFieldExpr));
    assignExpr.mutableArgNames().push_back(std::nullopt);
    helper.statements.push_back(std::move(assignExpr));
  }

  helper.returnExpr = makeOkResultExpr();
  helper.hasReturnStatement = true;

  context.rewrittenDefinitions.push_back(std::move(helper));
  context.definitionPaths.insert(helperPath);
  return true;
}

} // namespace primec::semantics
