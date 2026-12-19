#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer struct return helpers reject canonical fallback from alias defs without returns") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Entry",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition aliasAt;
  aliasAt.fullPath = "/vector/at";
  aliasAt.namespacePrefix = "/vector";

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/vector/at";
  canonicalAt.namespacePrefix = "/std/collections/vector";
  primec::Transform returnEntry;
  returnEntry.name = "return";
  returnEntry.templateArgs = {"Entry"};
  canonicalAt.transforms.push_back(returnEntry);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {aliasAt.fullPath, &aliasAt},
      {canonicalAt.fullPath, &canonicalAt},
  };
  const std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexLiteral;
  indexLiteral.setKind(primec::Expr::Kind::Literal);
  indexLiteral.intWidth = 32;
  indexLiteral.setLiteralValue(0);

  primec::Expr aliasAtCall;
  aliasAtCall.setKind(primec::Expr::Kind::Call);
  aliasAtCall.setName("/vector/at");
  aliasAtCall.mutableArgs() = {valuesName, indexLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(aliasAtCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}

TEST_CASE("ir lowerer struct return helpers keep empty result when alias candidates have no struct returns") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Entry",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition aliasAt;
  aliasAt.fullPath = "/vector/at";
  aliasAt.namespacePrefix = "/vector";

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/vector/at";
  canonicalAt.namespacePrefix = "/std/collections/vector";
  primec::Transform returnInt;
  returnInt.name = "return";
  returnInt.templateArgs = {"i32"};
  canonicalAt.transforms.push_back(returnInt);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {aliasAt.fullPath, &aliasAt},
      {canonicalAt.fullPath, &canonicalAt},
  };
  const std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexLiteral;
  indexLiteral.setKind(primec::Expr::Kind::Literal);
  indexLiteral.intWidth = 32;
  indexLiteral.setLiteralValue(0);

  primec::Expr aliasAtCall;
  aliasAtCall.setKind(primec::Expr::Kind::Call);
  aliasAtCall.setName("/vector/at");
  aliasAtCall.mutableArgs() = {valuesName, indexLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(aliasAtCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}

TEST_CASE("ir lowerer struct return helpers reject canonical vector access call forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/vector/at";
  canonicalAt.namespacePrefix = "/std/collections/vector";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAt.transforms.push_back(returnMarker);

  primec::Definition canonicalAtUnsafe;
  canonicalAtUnsafe.fullPath = "/std/collections/vector/at_unsafe";
  canonicalAtUnsafe.namespacePrefix = "/std/collections/vector";
  canonicalAtUnsafe.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalAt.fullPath, &canonicalAt},
      {canonicalAtUnsafe.fullPath, &canonicalAtUnsafe},
  };
  std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;
  knownFields["values"].typeName = "vector";
  knownFields["values"].typeTemplateArg = "i32";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexLiteral;
  indexLiteral.setKind(primec::Expr::Kind::Literal);
  indexLiteral.intWidth = 32;
  indexLiteral.setLiteralValue(2);

  primec::Expr canonicalAtCall;
  canonicalAtCall.setKind(primec::Expr::Kind::Call);
  canonicalAtCall.setName("/std/collections/vector/at");
  canonicalAtCall.mutableArgs() = {valuesName, indexLiteral};
  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(canonicalAtCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());

  primec::Expr canonicalAtUnsafeCall;
  canonicalAtUnsafeCall.setKind(primec::Expr::Kind::Call);
  canonicalAtUnsafeCall.setName("/std/collections/vector/at_unsafe");
  canonicalAtUnsafeCall.mutableArgs() = {valuesName, indexLiteral};
  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(canonicalAtUnsafeCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}

TEST_CASE("ir lowerer struct return helpers keep vector method alias precedence") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/AliasMarker",
      "/pkg/CanonicalMarker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition aliasAt;
  aliasAt.fullPath = "/vector/at";
  aliasAt.namespacePrefix = "/vector";
  primec::Transform returnAliasMarker;
  returnAliasMarker.name = "return";
  returnAliasMarker.templateArgs = {"AliasMarker"};
  aliasAt.transforms.push_back(returnAliasMarker);

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/vector/at";
  canonicalAt.namespacePrefix = "/std/collections/vector";
  primec::Transform returnCanonicalMarker;
  returnCanonicalMarker.name = "return";
  returnCanonicalMarker.templateArgs = {"CanonicalMarker"};
  canonicalAt.transforms.push_back(returnCanonicalMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {aliasAt.fullPath, &aliasAt},
      {canonicalAt.fullPath, &canonicalAt},
  };
  std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;
  knownFields["values"].typeName = "vector";
  knownFields["values"].typeTemplateArg = "i32";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexLiteral;
  indexLiteral.setKind(primec::Expr::Kind::Literal);
  indexLiteral.intWidth = 32;
  indexLiteral.setLiteralValue(2);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.isMethodCall = true;
  methodCall.setName("at");
  methodCall.mutableArgs() = {valuesName, indexLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(methodCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}

TEST_CASE("ir lowerer struct return helpers reject canonical vector method forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/vector/at";
  canonicalAt.namespacePrefix = "/std/collections/vector";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAt.transforms.push_back(returnMarker);

  primec::Definition canonicalAtUnsafe;
  canonicalAtUnsafe.fullPath = "/std/collections/vector/at_unsafe";
  canonicalAtUnsafe.namespacePrefix = "/std/collections/vector";
  canonicalAtUnsafe.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalAt.fullPath, &canonicalAt},
      {canonicalAtUnsafe.fullPath, &canonicalAtUnsafe},
  };
  std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;
  knownFields["values"].typeName = "vector";
  knownFields["values"].typeTemplateArg = "i32";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr indexLiteral;
  indexLiteral.setKind(primec::Expr::Kind::Literal);
  indexLiteral.intWidth = 32;
  indexLiteral.setLiteralValue(2);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.isMethodCall = true;
  methodCall.setName("at");
  methodCall.mutableArgs() = {valuesName, indexLiteral};
  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(methodCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());

  methodCall.setName("at_unsafe");
  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(methodCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}

TEST_CASE("ir lowerer struct return helpers keep bare map access canonical forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/map",
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  canonicalAt.namespacePrefix = "/std/collections/map";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAt.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalAt.fullPath, &canonicalAt},
  };
  std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;
  knownFields["values"].typeName = "map";
  knownFields["values"].typeTemplateArg = "i32, i32";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(2);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.isMethodCall = true;
  methodCall.setName("at");
  methodCall.mutableArgs() = {valuesName, keyLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(methodCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap) == "/pkg/Marker");
}

TEST_CASE("ir lowerer struct return helpers keep canonical slash-path map access forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/map",
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  canonicalAt.namespacePrefix = "/std/collections/map";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAt.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalAt.fullPath, &canonicalAt},
  };
  std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;
  knownFields["values"].typeName = "map";
  knownFields["values"].typeTemplateArg = "i32, i32";

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(2);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.isMethodCall = true;
  methodCall.setName("/std/collections/map/at");
  methodCall.mutableArgs() = {valuesName, keyLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(methodCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap) == "/pkg/Marker");
}

TEST_CASE("ir lowerer struct return helpers keep canonical map access call forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  canonicalAt.namespacePrefix = "/std/collections/map";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAt.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalAt.fullPath, &canonicalAt},
  };
  const std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(2);

  primec::Expr canonicalAtCall;
  canonicalAtCall.setKind(primec::Expr::Kind::Call);
  canonicalAtCall.setName("/std/collections/map/at");
  canonicalAtCall.mutableArgs() = {valuesName, keyLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(canonicalAtCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap) == "/pkg/Marker");
}

TEST_CASE("ir lowerer struct return helpers reject map access compatibility call forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalAt;
  canonicalAt.fullPath = "/std/collections/map/at";
  canonicalAt.namespacePrefix = "/std/collections/map";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalAt.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalAt.fullPath, &canonicalAt},
  };
  const std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(2);

  primec::Expr aliasAtCall;
  aliasAtCall.setKind(primec::Expr::Kind::Call);
  aliasAtCall.setName("/map/at");
  aliasAtCall.mutableArgs() = {valuesName, keyLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(aliasAtCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}

TEST_CASE("ir lowerer struct return helpers reject map tryAt compatibility call forwarding") {
  const std::unordered_set<std::string> structNames = {
      "/pkg/Marker",
  };
  const std::unordered_map<std::string, std::string> importAliases;
  const auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) {
    return primec::ir_lowerer::resolveStructTypePathCandidateFromScope(
        typeName, namespacePrefix, structNames, importAliases);
  };
  const auto resolveStructLayoutExprPath = [](const primec::ir_lowerer::HirExprView &expr) {
    if (!expr.name().empty() && expr.name()[0] == '/') {
      return expr.name();
    }
    if (expr.name().find('/') != std::string::npos) {
      return "/" + expr.name();
    }
    if (!expr.namespacePrefix().empty()) {
      return expr.namespacePrefix() + "/" + expr.name();
    }
    return std::string("/pkg/") + expr.name();
  };

  primec::Definition canonicalTryAt;
  canonicalTryAt.fullPath = "/std/collections/map/tryAt";
  canonicalTryAt.namespacePrefix = "/std/collections/map";
  primec::Transform returnMarker;
  returnMarker.name = "return";
  returnMarker.templateArgs = {"Marker"};
  canonicalTryAt.transforms.push_back(returnMarker);

  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap = {
      {canonicalTryAt.fullPath, &canonicalTryAt},
  };
  const std::unordered_map<std::string, primec::ir_lowerer::LayoutFieldBinding> knownFields;

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");

  primec::Expr keyLiteral;
  keyLiteral.setKind(primec::Expr::Kind::Literal);
  keyLiteral.intWidth = 32;
  keyLiteral.setLiteralValue(2);

  primec::Expr aliasTryAtCall;
  aliasTryAtCall.setKind(primec::Expr::Kind::Call);
  aliasTryAtCall.setName("/map/tryAt");
  aliasTryAtCall.mutableArgs() = {valuesName, keyLiteral};

  CHECK(primec::ir_lowerer::inferStructReturnPathFromExpr(aliasTryAtCall,
                                                          knownFields,
                                                          structNames,
                                                          resolveStructTypePath,
                                                          resolveStructLayoutExprPath,
                                                          defMap).empty());
}


TEST_SUITE_END();
