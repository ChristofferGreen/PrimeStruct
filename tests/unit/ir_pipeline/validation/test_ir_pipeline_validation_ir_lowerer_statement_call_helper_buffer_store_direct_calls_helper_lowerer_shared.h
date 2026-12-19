#pragma once

#include "test_ir_pipeline_validation_helpers.h"

struct DirectCallStatementFixtures {
  primec::Expr methodStmt;
  primec::Definition methodDef;
  primec::Expr defStmt;
  primec::Definition def;
  primec::Expr valuesFactoryCall;
  primec::Expr keyArg;
  primec::Expr valueArg;
  primec::Expr mapInsertStmt;
  primec::Definition mapValuesFactoryDef;
  primec::Transform mapValuesFactoryReturn;
  primec::Definition mapValuesRefFactoryDef;
  primec::Transform mapValuesRefFactoryReturn;
  primec::Definition mapInsertBuiltinDef;
  primec::Definition mapInsertMethodDef;
  primec::Definition mapInsertAliasDef;
  primec::Definition mapInsertGeneratedBareDef;
  primec::Definition mapInsertGeneratedAliasBareDef;
  primec::Definition mapInsertGeneratedPascalAliasBareDef;
  primec::Definition mapInsertGeneratedPascalRefAliasBareDef;
  primec::Definition mapAtArgsPackDef;
  primec::Definition mapAtArgsPackRefDef;
  primec::Definition mapAtArgsPackUnsafeDef;
  primec::Definition mapAtArgsPackUnsafeRefDef;
  primec::Definition mapAtAliasArgsPackDef;
  primec::Definition mapAtUnsafeAliasArgsPackDef;
  primec::Definition mapAtRefAliasArgsPackDef;
  primec::Definition mapAtUnsafeRefAliasArgsPackDef;
  primec::Expr mapInsertMethodValuesParam;
  primec::Transform mapInsertMethodMutTransform;
  primec::Transform mapInsertMethodTypeTransform;
  primec::Expr mapAtArgsPackValuesParam;
  primec::Transform mapAtArgsPackValuesTypeTransform;
  primec::Expr namespacedMapInsertStmt;
  primec::Expr mapInsertMethodStmt;
  primec::Expr holderName;
  primec::Expr holderValuesFieldExpr;
  primec::Expr mapInsertFieldAccessStmt;
  primec::Expr mapInsertFieldAccessInferredStmt;
  primec::Expr mapInsertFieldAccessAliasInferredStmt;
  primec::Expr mapInsertFieldAccessGeneratedPascalAliasPathInferredStmt;
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasPathInferredStmt;
  primec::Expr mapInsertFieldAccessGeneratedBareInferredStmt;
  primec::Expr mapInsertFieldAccessGeneratedAliasBareInferredStmt;
  primec::Expr mapInsertFieldAccessGeneratedPascalAliasBareInferredStmt;
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasBareInferredStmt;
  primec::Expr mapInsertFieldAccessMethodStmt;
  primec::Expr mapInsertFieldAccessGeneratedAliasMethodStmt;
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasMethodStmt;
  primec::Expr mapInsertFieldAccessGeneratedAliasSlashMethodStmt;
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasSlashMethodStmt;
  primec::Expr localMapValuesName;
  primec::Expr localMapValuesLocationExpr;
  primec::ir_lowerer::LocalMap localMapLocals;
  primec::ir_lowerer::LocalInfo localMapInfo;
  primec::Expr mapInsertLocationLocalMapInferredStmt;
  primec::Expr mapInsertLocationLocalMapMethodStmt;
  primec::Expr mapsPackName;
  primec::Expr mapsPackSlotIndex;
  primec::Expr mapsPackAtExpr;
  primec::Expr mapsPackAtLocationExpr;
  primec::Expr mapsPackAtLocationDerefExpr;
  primec::Expr mapsPackAtNestedLocationDerefExpr;
  primec::ir_lowerer::LocalMap mapsPackLocals;
  primec::ir_lowerer::LocalInfo mapsPackInfo;
  primec::Expr mapInsertArgsPackWrappedInferredStmt;
  primec::Expr mapInsertArgsPackWrappedMethodStmt;
  primec::Expr mapsPackReceiverLocationExpr;
  primec::Expr mapsPackAtWrappedReceiverExpr;
  primec::Expr mapInsertArgsPackReceiverLocationInferredStmt;
  primec::Expr mapInsertArgsPackReceiverLocationMethodStmt;
  primec::Expr holderMapsPackFieldExpr;
  primec::Expr holderMapsPackFieldLocationExpr;
  primec::Expr mapsPackAtNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtRefDirectNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeRefDirectNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtRefBareNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt;
  primec::Expr mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt;
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt;
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt;
  primec::Expr mapsPackAtAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtPascalMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt;
  primec::Expr mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt;
  primec::Expr mapsPackMapAtMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtRefMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackMapAtRefMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr;
  primec::Expr mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt;
  primec::Expr mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt;
  primec::Expr valuesFactoryLocationExpr;
  primec::Expr mapInsertLocationHelperInferredStmt;
  primec::Expr mapInsertLocationHelperMethodStmt;
  primec::Expr holderValuesLocationExpr;
  primec::Expr mapInsertLocationFieldAccessInferredStmt;
  primec::Expr mapInsertLocationFieldAccessMethodStmt;
  primec::Expr valuesRefFactoryCall;
  primec::Expr valuesRefDerefExpr;
  primec::Expr valuesRefLocationExpr;
  primec::Expr valuesRefLocationDerefExpr;
  primec::Expr valuesRefNestedLocationDerefExpr;
  primec::Expr mapInsertNestedLocationDerefHelperStmt;
  primec::Expr mapInsertNestedLocationDerefHelperMethodStmt;
  primec::Expr mapInsertDerefHelperStmt;
  primec::Expr mapInsertDerefHelperMethodStmt;
  primec::Expr holderValuesRefFieldExpr;
  primec::Expr holderValuesRefDerefExpr;
  primec::Expr holderValuesRefLocationExpr;
  primec::Expr holderValuesRefLocationDerefExpr;
  primec::Expr holderValuesRefNestedLocationDerefExpr;
  primec::Expr mapInsertNestedLocationDerefFieldAccessStmt;
  primec::Expr mapInsertNestedLocationDerefFieldAccessMethodStmt;
  primec::Expr mapInsertDerefFieldAccessInferredStmt;
  primec::Expr mapInsertDerefFieldAccessMethodStmt;
};

inline DirectCallStatementFixtures loadDirectCallStatementFixtures() {
  DirectCallStatementFixtures result;
  primec::Expr methodStmt;
  methodStmt.setKind(primec::Expr::Kind::Call);
  methodStmt.setName("write");
  methodStmt.isMethodCall = true;
  primec::Definition methodDef;
  methodDef.fullPath = "/main/Writer.write";
  primec::Expr defStmt;
  defStmt.setKind(primec::Expr::Kind::Call);
  defStmt.setName("/main/f");
  primec::Definition def;
  def.fullPath = "/main/f";
  primec::Expr valuesFactoryCall;
  valuesFactoryCall.setKind(primec::Expr::Kind::Call);
  valuesFactoryCall.setName("/main/makeValues");
  primec::Expr keyArg;
  keyArg.setKind(primec::Expr::Kind::Literal);
  keyArg.setLiteralValue(1);
  keyArg.intWidth = 32;
  primec::Expr valueArg;
  valueArg.setKind(primec::Expr::Kind::Literal);
  valueArg.setLiteralValue(4);
  valueArg.intWidth = 32;
  primec::Expr mapInsertStmt;
  mapInsertStmt.setKind(primec::Expr::Kind::Call);
  mapInsertStmt.setName("/std/collections/map/insert");
  mapInsertStmt.mutableArgs() = {valuesFactoryCall, keyArg, valueArg};
  mapInsertStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  mapInsertStmt.mutableTemplateArgs() = {"i32", "i32"};
  primec::Definition mapValuesFactoryDef;
  mapValuesFactoryDef.fullPath = "/main/makeValues";
  primec::Transform mapValuesFactoryReturn;
  mapValuesFactoryReturn.name = "return";
  mapValuesFactoryReturn.templateArgs = {"map<i32, i32>"};
  mapValuesFactoryDef.transforms.push_back(mapValuesFactoryReturn);
  primec::Definition mapValuesRefFactoryDef;
  mapValuesRefFactoryDef.fullPath = "/main/makeValuesRef";
  primec::Transform mapValuesRefFactoryReturn;
  mapValuesRefFactoryReturn.name = "return";
  mapValuesRefFactoryReturn.templateArgs = {"Reference<map<i32, i32>>"};
  mapValuesRefFactoryDef.transforms.push_back(mapValuesRefFactoryReturn);
  primec::Definition mapInsertBuiltinDef;
  mapInsertBuiltinDef.fullPath = "/std/collections/map/insert_builtin";
  primec::Definition mapInsertMethodDef;
  mapInsertMethodDef.fullPath = "/std/collections/map/insert";
  primec::Definition mapInsertAliasDef;
  mapInsertAliasDef.fullPath = "/std/collections/mapInsert";
  primec::Definition mapInsertGeneratedBareDef;
  mapInsertGeneratedBareDef.fullPath = "/insert__generated";
  primec::Definition mapInsertGeneratedAliasBareDef;
  mapInsertGeneratedAliasBareDef.fullPath = "/mapInsert__generated";
  primec::Definition mapInsertGeneratedPascalAliasBareDef;
  mapInsertGeneratedPascalAliasBareDef.fullPath = "/MapInsert__generated";
  primec::Definition mapInsertGeneratedPascalRefAliasBareDef;
  mapInsertGeneratedPascalRefAliasBareDef.fullPath = "/MapInsertRef__generated";
  primec::Definition mapAtArgsPackDef;
  mapAtArgsPackDef.fullPath = "/map/at";
  primec::Definition mapAtArgsPackRefDef;
  mapAtArgsPackRefDef.fullPath = "/map/at_ref";
  primec::Definition mapAtArgsPackUnsafeDef;
  mapAtArgsPackUnsafeDef.fullPath = "/map/at_unsafe";
  primec::Definition mapAtArgsPackUnsafeRefDef;
  mapAtArgsPackUnsafeRefDef.fullPath = "/map/at_unsafe_ref";
  primec::Definition mapAtAliasArgsPackDef;
  mapAtAliasArgsPackDef.fullPath = "/std/collections/mapAt";
  primec::Definition mapAtUnsafeAliasArgsPackDef;
  mapAtUnsafeAliasArgsPackDef.fullPath = "/std/collections/mapAtUnsafe";
  primec::Definition mapAtRefAliasArgsPackDef;
  mapAtRefAliasArgsPackDef.fullPath = "/std/collections/mapAtRef";
  primec::Definition mapAtUnsafeRefAliasArgsPackDef;
  mapAtUnsafeRefAliasArgsPackDef.fullPath = "/std/collections/mapAtUnsafeRef";
  primec::Expr mapInsertMethodValuesParam;
  mapInsertMethodValuesParam.setKind(primec::Expr::Kind::Name);
  mapInsertMethodValuesParam.setName("values");
  primec::Transform mapInsertMethodMutTransform;
  mapInsertMethodMutTransform.name = "mut";
  primec::Transform mapInsertMethodTypeTransform;
  mapInsertMethodTypeTransform.name = "map";
  mapInsertMethodTypeTransform.templateArgs = {"i32", "i32"};
  mapInsertMethodValuesParam.mutableTransforms() = {mapInsertMethodMutTransform,
                                                    mapInsertMethodTypeTransform};
  mapInsertMethodDef.parameters = {mapInsertMethodValuesParam};
  mapInsertAliasDef.parameters = {mapInsertMethodValuesParam};
  mapInsertGeneratedBareDef.parameters = {mapInsertMethodValuesParam};
  mapInsertGeneratedAliasBareDef.parameters = {mapInsertMethodValuesParam};
  mapInsertGeneratedPascalAliasBareDef.parameters = {mapInsertMethodValuesParam};
  mapInsertGeneratedPascalRefAliasBareDef.parameters = {mapInsertMethodValuesParam};
  primec::Expr mapAtArgsPackValuesParam;
  mapAtArgsPackValuesParam.setKind(primec::Expr::Kind::Name);
  mapAtArgsPackValuesParam.setName("values");
  primec::Transform mapAtArgsPackValuesTypeTransform;
  mapAtArgsPackValuesTypeTransform.name = "args";
  mapAtArgsPackValuesTypeTransform.templateArgs = {"Reference<map<i32, i32>>"};
  mapAtArgsPackValuesParam.mutableTransforms() = {mapAtArgsPackValuesTypeTransform};
  mapAtArgsPackDef.parameters = {mapAtArgsPackValuesParam};
  mapAtArgsPackRefDef.parameters = {mapAtArgsPackValuesParam};
  mapAtArgsPackUnsafeDef.parameters = {mapAtArgsPackValuesParam};
  mapAtArgsPackUnsafeRefDef.parameters = {mapAtArgsPackValuesParam};
  mapAtAliasArgsPackDef.parameters = {mapAtArgsPackValuesParam};
  mapAtUnsafeAliasArgsPackDef.parameters = {mapAtArgsPackValuesParam};
  mapAtRefAliasArgsPackDef.parameters = {mapAtArgsPackValuesParam};
  mapAtUnsafeRefAliasArgsPackDef.parameters = {mapAtArgsPackValuesParam};
  primec::Expr namespacedMapInsertStmt = mapInsertStmt;
  namespacedMapInsertStmt.setName("insert");
  namespacedMapInsertStmt.setNamespacePrefix("/std/collections/map");
  primec::Expr mapInsertMethodStmt = mapInsertStmt;
  mapInsertMethodStmt.setName("insert");
  mapInsertMethodStmt.isMethodCall = true;
  mapInsertMethodStmt.mutableTemplateArgs().clear();
  primec::Expr holderName;
  holderName.setKind(primec::Expr::Kind::Name);
  holderName.setName("holder");
  primec::Expr holderValuesFieldExpr;
  holderValuesFieldExpr.setKind(primec::Expr::Kind::Call);
  holderValuesFieldExpr.setName("values");
  holderValuesFieldExpr.isFieldAccess = true;
  holderValuesFieldExpr.mutableArgs() = {holderName};
  holderValuesFieldExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapInsertFieldAccessStmt = mapInsertStmt;
  mapInsertFieldAccessStmt.mutableArgs() = {holderValuesFieldExpr, keyArg, valueArg};
  mapInsertFieldAccessStmt.mutableTemplateArgs() = {"i32", "i32"};
  mapInsertFieldAccessStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertFieldAccessInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessAliasInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessAliasInferredStmt.setName("/std/collections/mapInsert");
  mapInsertFieldAccessAliasInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessGeneratedPascalAliasPathInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessGeneratedPascalAliasPathInferredStmt.setName(
      "/std/collections/MapInsert__generated");
  mapInsertFieldAccessGeneratedPascalAliasPathInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasPathInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessGeneratedPascalRefAliasPathInferredStmt.setName(
      "/std/collections/MapInsertRef__generated");
  mapInsertFieldAccessGeneratedPascalRefAliasPathInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessGeneratedBareInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessGeneratedBareInferredStmt.setName("insert__generated");
  mapInsertFieldAccessGeneratedBareInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessGeneratedAliasBareInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessGeneratedAliasBareInferredStmt.setName("mapInsert__generated");
  mapInsertFieldAccessGeneratedAliasBareInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessGeneratedPascalAliasBareInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessGeneratedPascalAliasBareInferredStmt.setName("MapInsert__generated");
  mapInsertFieldAccessGeneratedPascalAliasBareInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasBareInferredStmt = mapInsertFieldAccessStmt;
  mapInsertFieldAccessGeneratedPascalRefAliasBareInferredStmt.setName("MapInsertRef__generated");
  mapInsertFieldAccessGeneratedPascalRefAliasBareInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertFieldAccessMethodStmt;
  mapInsertFieldAccessMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertFieldAccessMethodStmt.setName("insert");
  mapInsertFieldAccessMethodStmt.isMethodCall = true;
  mapInsertFieldAccessMethodStmt.mutableArgs() = {holderValuesFieldExpr, keyArg, valueArg};
  mapInsertFieldAccessMethodStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertFieldAccessGeneratedAliasMethodStmt = mapInsertFieldAccessMethodStmt;
  mapInsertFieldAccessGeneratedAliasMethodStmt.setName("mapInsert__generated");
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasMethodStmt = mapInsertFieldAccessMethodStmt;
  mapInsertFieldAccessGeneratedPascalRefAliasMethodStmt.setName("MapInsertRef__generated");
  primec::Expr mapInsertFieldAccessGeneratedAliasSlashMethodStmt = mapInsertFieldAccessMethodStmt;
  mapInsertFieldAccessGeneratedAliasSlashMethodStmt.setName(
      "/std/collections/mapInsert__generated");
  primec::Expr mapInsertFieldAccessGeneratedPascalRefAliasSlashMethodStmt = mapInsertFieldAccessMethodStmt;
  mapInsertFieldAccessGeneratedPascalRefAliasSlashMethodStmt.setName(
      "/std/collections/MapInsertRef__generated");
  primec::Expr localMapValuesName;
  localMapValuesName.setKind(primec::Expr::Kind::Name);
  localMapValuesName.setName("valuesLocal");
  primec::Expr localMapValuesLocationExpr;
  localMapValuesLocationExpr.setKind(primec::Expr::Kind::Call);
  localMapValuesLocationExpr.setName("location");
  localMapValuesLocationExpr.mutableArgs() = {localMapValuesName};
  localMapValuesLocationExpr.mutableArgNames() = {std::nullopt};
  primec::ir_lowerer::LocalMap localMapLocals;
  primec::ir_lowerer::LocalInfo localMapInfo;
  localMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  localMapInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  localMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  localMapInfo.index = 4;
  localMapLocals.emplace("valuesLocal", localMapInfo);
  primec::Expr mapInsertLocationLocalMapInferredStmt = mapInsertStmt;
  mapInsertLocationLocalMapInferredStmt.mutableArgs() = {
      localMapValuesLocationExpr, keyArg, valueArg};
  mapInsertLocationLocalMapInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertLocationLocalMapInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertLocationLocalMapMethodStmt;
  mapInsertLocationLocalMapMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertLocationLocalMapMethodStmt.setName("insert");
  mapInsertLocationLocalMapMethodStmt.isMethodCall = true;
  mapInsertLocationLocalMapMethodStmt.mutableArgs() = {
      localMapValuesLocationExpr, keyArg, valueArg};
  mapInsertLocationLocalMapMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackName;
  mapsPackName.setKind(primec::Expr::Kind::Name);
  mapsPackName.setName("mapsPack");
  primec::Expr mapsPackSlotIndex;
  mapsPackSlotIndex.setKind(primec::Expr::Kind::Literal);
  mapsPackSlotIndex.setLiteralValue(0);
  mapsPackSlotIndex.intWidth = 32;
  primec::Expr mapsPackAtExpr;
  mapsPackAtExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtExpr.setName("/map/at");
  mapsPackAtExpr.mutableArgs() = {mapsPackName, mapsPackSlotIndex};
  mapsPackAtExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapsPackAtLocationExpr;
  mapsPackAtLocationExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtLocationExpr.setName("location");
  mapsPackAtLocationExpr.mutableArgs() = {mapsPackAtExpr};
  mapsPackAtLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapsPackAtLocationDerefExpr;
  mapsPackAtLocationDerefExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtLocationDerefExpr.setName("dereference");
  mapsPackAtLocationDerefExpr.mutableArgs() = {mapsPackAtLocationExpr};
  mapsPackAtLocationDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapsPackAtNestedLocationDerefExpr;
  mapsPackAtNestedLocationDerefExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtNestedLocationDerefExpr.setName("location");
  mapsPackAtNestedLocationDerefExpr.mutableArgs() = {mapsPackAtLocationDerefExpr};
  mapsPackAtNestedLocationDerefExpr.mutableArgNames() = {std::nullopt};
  primec::ir_lowerer::LocalMap mapsPackLocals;
  primec::ir_lowerer::LocalInfo mapsPackInfo;
  mapsPackInfo.isArgsPack = true;
  mapsPackInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  mapsPackInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapsPackInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapsPackLocals.emplace("mapsPack", mapsPackInfo);
  primec::Expr mapInsertArgsPackWrappedInferredStmt = mapInsertStmt;
  mapInsertArgsPackWrappedInferredStmt.mutableArgs() = {
      mapsPackAtNestedLocationDerefExpr, keyArg, valueArg};
  mapInsertArgsPackWrappedInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackWrappedInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackWrappedMethodStmt;
  mapInsertArgsPackWrappedMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackWrappedMethodStmt.setName("insert");
  mapInsertArgsPackWrappedMethodStmt.isMethodCall = true;
  mapInsertArgsPackWrappedMethodStmt.mutableArgs() = {
      mapsPackAtNestedLocationDerefExpr, keyArg, valueArg};
  mapInsertArgsPackWrappedMethodStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackReceiverLocationExpr;
  mapsPackReceiverLocationExpr.setKind(primec::Expr::Kind::Call);
  mapsPackReceiverLocationExpr.setName("location");
  mapsPackReceiverLocationExpr.mutableArgs() = {mapsPackName};
  mapsPackReceiverLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapsPackAtWrappedReceiverExpr;
  mapsPackAtWrappedReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtWrappedReceiverExpr.setName("/map/at");
  mapsPackAtWrappedReceiverExpr.mutableArgs() = {mapsPackReceiverLocationExpr, mapsPackSlotIndex};
  mapsPackAtWrappedReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackReceiverLocationInferredStmt = mapInsertStmt;
  mapInsertArgsPackReceiverLocationInferredStmt.mutableArgs() = {
      mapsPackAtWrappedReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackReceiverLocationInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackReceiverLocationInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackReceiverLocationMethodStmt;
  mapInsertArgsPackReceiverLocationMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackReceiverLocationMethodStmt.setName("insert");
  mapInsertArgsPackReceiverLocationMethodStmt.isMethodCall = true;
  mapInsertArgsPackReceiverLocationMethodStmt.mutableArgs() = {
      mapsPackAtWrappedReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackReceiverLocationMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr holderMapsPackFieldExpr;
  holderMapsPackFieldExpr.setKind(primec::Expr::Kind::Call);
  holderMapsPackFieldExpr.setName("mapsPack");
  holderMapsPackFieldExpr.isFieldAccess = true;
  holderMapsPackFieldExpr.mutableArgs() = {holderName};
  holderMapsPackFieldExpr.mutableArgNames() = {std::nullopt};
  primec::Expr holderMapsPackFieldLocationExpr;
  holderMapsPackFieldLocationExpr.setKind(primec::Expr::Kind::Call);
  holderMapsPackFieldLocationExpr.setName("location");
  holderMapsPackFieldLocationExpr.mutableArgs() = {holderMapsPackFieldExpr};
  holderMapsPackFieldLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapsPackAtNonLocalReceiverExpr;
  mapsPackAtNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtNonLocalReceiverExpr.setName("/map/at");
  mapsPackAtNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                  mapsPackSlotIndex};
  mapsPackAtNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackNonLocalReceiverMethodStmt;
  mapInsertArgsPackNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeNonLocalReceiverExpr;
  mapsPackAtUnsafeNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeNonLocalReceiverExpr.setName("/map/at_unsafe");
  mapsPackAtUnsafeNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                        mapsPackSlotIndex};
  mapsPackAtUnsafeNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt;
  mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtRefDirectNonLocalReceiverExpr;
  mapsPackAtRefDirectNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtRefDirectNonLocalReceiverExpr.setName("/map/at_ref");
  mapsPackAtRefDirectNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                           mapsPackSlotIndex};
  mapsPackAtRefDirectNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtRefDirectNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtRefDirectNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeRefDirectNonLocalReceiverExpr;
  mapsPackAtUnsafeRefDirectNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeRefDirectNonLocalReceiverExpr.setName("/map/at_unsafe_ref");
  mapsPackAtUnsafeRefDirectNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                                 mapsPackSlotIndex};
  mapsPackAtUnsafeRefDirectNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeRefDirectNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeRefDirectNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr;
  mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr.setName(
      "/std/collections/mapAtUnsafeRef__generated");
  mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                             std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtRefBareNonLocalReceiverExpr;
  mapsPackAtRefBareNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtRefBareNonLocalReceiverExpr.setName("at_ref");
  mapsPackAtRefBareNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                         mapsPackSlotIndex};
  mapsPackAtRefBareNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtRefBareNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtRefBareNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr;
  mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr.setName("mapAtUnsafeRef__generated");
  mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                               std::nullopt};
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt.setName(
      "insert__generated");
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt.isMethodCall = false;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt.mutableArgs() = {
      mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt
      .mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt.setName(
      "mapInsert__generated");
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt.isMethodCall = false;
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt
      .mutableArgs() = {mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt
      .mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtAliasNonLocalReceiverExpr;
  mapsPackAtAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtAliasNonLocalReceiverExpr.setName("/std/collections/mapAt");
  mapsPackAtAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                       mapsPackSlotIndex};
  mapsPackAtAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeAliasNonLocalReceiverExpr;
  mapsPackAtUnsafeAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeAliasNonLocalReceiverExpr.setName("/std/collections/mapAtUnsafe");
  mapsPackAtUnsafeAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                             mapsPackSlotIndex};
  mapsPackAtUnsafeAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtMethodAliasNonLocalReceiverExpr;
  mapsPackAtMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtMethodAliasNonLocalReceiverExpr.setName("at");
  mapsPackAtMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtMethodAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                             mapsPackSlotIndex};
  mapsPackAtMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr;
  mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr.setName("at_unsafe");
  mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                                   mapsPackSlotIndex};
  mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtPascalMethodAliasNonLocalReceiverExpr;
  mapsPackAtPascalMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtPascalMethodAliasNonLocalReceiverExpr.setName("At");
  mapsPackAtPascalMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtPascalMethodAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                                   mapsPackSlotIndex};
  mapsPackAtPascalMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtPascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtPascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr;
  mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr.setName("AtUnsafe");
  mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                             std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr;
  mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr.setName("AtRef");
  mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                          std::nullopt};
  primec::Expr mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr;
  mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr.setName("AtUnsafeRef");
  mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                                std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr;
  mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr.setName("mapAt__generated");
  mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                             std::nullopt};
  primec::Expr mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt;
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt.setName(
      "insert__generated");
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt
      .mutableArgs() = {mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt
      .mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr;
  mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr.setName("AtUnsafeRef__generated");
  mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                                   std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt;
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt.setName(
      "insert__generated");
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt
      .mutableArgs() = {
      mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt
      .mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackMapAtMethodAliasNonLocalReceiverExpr;
  mapsPackMapAtMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackMapAtMethodAliasNonLocalReceiverExpr.setName("mapAt");
  mapsPackMapAtMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackMapAtMethodAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                                mapsPackSlotIndex};
  mapsPackMapAtMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackMapAtMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackMapAtMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr;
  mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr.setName("mapAtUnsafe");
  mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                          std::nullopt};
  primec::Expr mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtRefMethodAliasNonLocalReceiverExpr;
  mapsPackAtRefMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtRefMethodAliasNonLocalReceiverExpr.setName("at_ref");
  mapsPackAtRefMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtRefMethodAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                                mapsPackSlotIndex};
  mapsPackAtRefMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr;
  mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr.setName("at_unsafe_ref");
  mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                          std::nullopt};
  primec::Expr mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackMapAtRefMethodAliasNonLocalReceiverExpr;
  mapsPackMapAtRefMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackMapAtRefMethodAliasNonLocalReceiverExpr.setName("mapAtRef");
  mapsPackMapAtRefMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackMapAtRefMethodAliasNonLocalReceiverExpr.mutableArgs() = {holderMapsPackFieldLocationExpr,
                                                                   mapsPackSlotIndex};
  mapsPackMapAtRefMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt, std::nullopt};
  primec::Expr mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackMapAtRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackMapAtRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr;
  mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr.setKind(primec::Expr::Kind::Call);
  mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr.setName("mapAtUnsafeRef");
  mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr.isMethodCall = true;
  mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr.mutableArgs() = {
      holderMapsPackFieldLocationExpr, mapsPackSlotIndex};
  mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr.mutableArgNames() = {std::nullopt,
                                                                             std::nullopt};
  primec::Expr mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt = mapInsertStmt;
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt.mutableArgs() = {
      mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt.mutableTemplateArgs()
      .clear();
  primec::Expr mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt;
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.setKind(
      primec::Expr::Kind::Call);
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.setName("insert");
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.isMethodCall = true;
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.mutableArgs() = {
      mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr, keyArg, valueArg};
  mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr valuesFactoryLocationExpr;
  valuesFactoryLocationExpr.setKind(primec::Expr::Kind::Call);
  valuesFactoryLocationExpr.setName("location");
  valuesFactoryLocationExpr.mutableArgs() = {valuesFactoryCall};
  valuesFactoryLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapInsertLocationHelperInferredStmt = mapInsertStmt;
  mapInsertLocationHelperInferredStmt.mutableArgs() = {valuesFactoryLocationExpr, keyArg, valueArg};
  mapInsertLocationHelperInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertLocationHelperInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertLocationHelperMethodStmt;
  mapInsertLocationHelperMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertLocationHelperMethodStmt.setName("insert");
  mapInsertLocationHelperMethodStmt.isMethodCall = true;
  mapInsertLocationHelperMethodStmt.mutableArgs() = {valuesFactoryLocationExpr, keyArg, valueArg};
  mapInsertLocationHelperMethodStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr holderValuesLocationExpr;
  holderValuesLocationExpr.setKind(primec::Expr::Kind::Call);
  holderValuesLocationExpr.setName("location");
  holderValuesLocationExpr.mutableArgs() = {holderValuesFieldExpr};
  holderValuesLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapInsertLocationFieldAccessInferredStmt = mapInsertStmt;
  mapInsertLocationFieldAccessInferredStmt.mutableArgs() = {
      holderValuesLocationExpr, keyArg, valueArg};
  mapInsertLocationFieldAccessInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertLocationFieldAccessInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertLocationFieldAccessMethodStmt;
  mapInsertLocationFieldAccessMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertLocationFieldAccessMethodStmt.setName("insert");
  mapInsertLocationFieldAccessMethodStmt.isMethodCall = true;
  mapInsertLocationFieldAccessMethodStmt.mutableArgs() = {
      holderValuesLocationExpr, keyArg, valueArg};
  mapInsertLocationFieldAccessMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr valuesRefFactoryCall;
  valuesRefFactoryCall.setKind(primec::Expr::Kind::Call);
  valuesRefFactoryCall.setName("/main/makeValuesRef");
  primec::Expr valuesRefDerefExpr;
  valuesRefDerefExpr.setKind(primec::Expr::Kind::Call);
  valuesRefDerefExpr.setName("dereference");
  valuesRefDerefExpr.mutableArgs() = {valuesRefFactoryCall};
  valuesRefDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr valuesRefLocationExpr;
  valuesRefLocationExpr.setKind(primec::Expr::Kind::Call);
  valuesRefLocationExpr.setName("location");
  valuesRefLocationExpr.mutableArgs() = {valuesRefFactoryCall};
  valuesRefLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr valuesRefLocationDerefExpr;
  valuesRefLocationDerefExpr.setKind(primec::Expr::Kind::Call);
  valuesRefLocationDerefExpr.setName("dereference");
  valuesRefLocationDerefExpr.mutableArgs() = {valuesRefLocationExpr};
  valuesRefLocationDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr valuesRefNestedLocationDerefExpr;
  valuesRefNestedLocationDerefExpr.setKind(primec::Expr::Kind::Call);
  valuesRefNestedLocationDerefExpr.setName("location");
  valuesRefNestedLocationDerefExpr.mutableArgs() = {valuesRefLocationDerefExpr};
  valuesRefNestedLocationDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapInsertNestedLocationDerefHelperStmt = mapInsertStmt;
  mapInsertNestedLocationDerefHelperStmt.mutableArgs() = {
      valuesRefNestedLocationDerefExpr, keyArg, valueArg};
  mapInsertNestedLocationDerefHelperStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertNestedLocationDerefHelperStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertNestedLocationDerefHelperMethodStmt;
  mapInsertNestedLocationDerefHelperMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertNestedLocationDerefHelperMethodStmt.setName("insert");
  mapInsertNestedLocationDerefHelperMethodStmt.isMethodCall = true;
  mapInsertNestedLocationDerefHelperMethodStmt.mutableArgs() = {
      valuesRefNestedLocationDerefExpr, keyArg, valueArg};
  mapInsertNestedLocationDerefHelperMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertDerefHelperStmt = mapInsertStmt;
  mapInsertDerefHelperStmt.mutableArgs() = {valuesRefDerefExpr, keyArg, valueArg};
  mapInsertDerefHelperStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  mapInsertDerefHelperStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertDerefHelperMethodStmt;
  mapInsertDerefHelperMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertDerefHelperMethodStmt.setName("insert");
  mapInsertDerefHelperMethodStmt.isMethodCall = true;
  mapInsertDerefHelperMethodStmt.mutableArgs() = {valuesRefDerefExpr, keyArg, valueArg};
  mapInsertDerefHelperMethodStmt.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
  primec::Expr holderValuesRefFieldExpr;
  holderValuesRefFieldExpr.setKind(primec::Expr::Kind::Call);
  holderValuesRefFieldExpr.setName("valuesRef");
  holderValuesRefFieldExpr.isFieldAccess = true;
  holderValuesRefFieldExpr.mutableArgs() = {holderName};
  holderValuesRefFieldExpr.mutableArgNames() = {std::nullopt};
  primec::Expr holderValuesRefDerefExpr;
  holderValuesRefDerefExpr.setKind(primec::Expr::Kind::Call);
  holderValuesRefDerefExpr.setName("dereference");
  holderValuesRefDerefExpr.mutableArgs() = {holderValuesRefFieldExpr};
  holderValuesRefDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr holderValuesRefLocationExpr;
  holderValuesRefLocationExpr.setKind(primec::Expr::Kind::Call);
  holderValuesRefLocationExpr.setName("location");
  holderValuesRefLocationExpr.mutableArgs() = {holderValuesRefFieldExpr};
  holderValuesRefLocationExpr.mutableArgNames() = {std::nullopt};
  primec::Expr holderValuesRefLocationDerefExpr;
  holderValuesRefLocationDerefExpr.setKind(primec::Expr::Kind::Call);
  holderValuesRefLocationDerefExpr.setName("dereference");
  holderValuesRefLocationDerefExpr.mutableArgs() = {holderValuesRefLocationExpr};
  holderValuesRefLocationDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr holderValuesRefNestedLocationDerefExpr;
  holderValuesRefNestedLocationDerefExpr.setKind(primec::Expr::Kind::Call);
  holderValuesRefNestedLocationDerefExpr.setName("location");
  holderValuesRefNestedLocationDerefExpr.mutableArgs() = {holderValuesRefLocationDerefExpr};
  holderValuesRefNestedLocationDerefExpr.mutableArgNames() = {std::nullopt};
  primec::Expr mapInsertNestedLocationDerefFieldAccessStmt = mapInsertStmt;
  mapInsertNestedLocationDerefFieldAccessStmt.mutableArgs() = {
      holderValuesRefNestedLocationDerefExpr, keyArg, valueArg};
  mapInsertNestedLocationDerefFieldAccessStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertNestedLocationDerefFieldAccessStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertNestedLocationDerefFieldAccessMethodStmt;
  mapInsertNestedLocationDerefFieldAccessMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertNestedLocationDerefFieldAccessMethodStmt.setName("insert");
  mapInsertNestedLocationDerefFieldAccessMethodStmt.isMethodCall = true;
  mapInsertNestedLocationDerefFieldAccessMethodStmt.mutableArgs() = {
      holderValuesRefNestedLocationDerefExpr, keyArg, valueArg};
  mapInsertNestedLocationDerefFieldAccessMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  primec::Expr mapInsertDerefFieldAccessInferredStmt = mapInsertStmt;
  mapInsertDerefFieldAccessInferredStmt.mutableArgs() = {
      holderValuesRefDerefExpr, keyArg, valueArg};
  mapInsertDerefFieldAccessInferredStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};
  mapInsertDerefFieldAccessInferredStmt.mutableTemplateArgs().clear();
  primec::Expr mapInsertDerefFieldAccessMethodStmt;
  mapInsertDerefFieldAccessMethodStmt.setKind(primec::Expr::Kind::Call);
  mapInsertDerefFieldAccessMethodStmt.setName("insert");
  mapInsertDerefFieldAccessMethodStmt.isMethodCall = true;
  mapInsertDerefFieldAccessMethodStmt.mutableArgs() = {holderValuesRefDerefExpr, keyArg, valueArg};
  mapInsertDerefFieldAccessMethodStmt.mutableArgNames() = {
      std::nullopt, std::nullopt, std::nullopt};

  result.methodStmt = methodStmt;
  result.methodDef = methodDef;
  result.defStmt = defStmt;
  result.def = def;
  result.valuesFactoryCall = valuesFactoryCall;
  result.keyArg = keyArg;
  result.valueArg = valueArg;
  result.mapInsertStmt = mapInsertStmt;
  result.mapValuesFactoryDef = mapValuesFactoryDef;
  result.mapValuesFactoryReturn = mapValuesFactoryReturn;
  result.mapValuesRefFactoryDef = mapValuesRefFactoryDef;
  result.mapValuesRefFactoryReturn = mapValuesRefFactoryReturn;
  result.mapInsertBuiltinDef = mapInsertBuiltinDef;
  result.mapInsertMethodDef = mapInsertMethodDef;
  result.mapInsertAliasDef = mapInsertAliasDef;
  result.mapInsertGeneratedBareDef = mapInsertGeneratedBareDef;
  result.mapInsertGeneratedAliasBareDef = mapInsertGeneratedAliasBareDef;
  result.mapInsertGeneratedPascalAliasBareDef = mapInsertGeneratedPascalAliasBareDef;
  result.mapInsertGeneratedPascalRefAliasBareDef = mapInsertGeneratedPascalRefAliasBareDef;
  result.mapAtArgsPackDef = mapAtArgsPackDef;
  result.mapAtArgsPackRefDef = mapAtArgsPackRefDef;
  result.mapAtArgsPackUnsafeDef = mapAtArgsPackUnsafeDef;
  result.mapAtArgsPackUnsafeRefDef = mapAtArgsPackUnsafeRefDef;
  result.mapAtAliasArgsPackDef = mapAtAliasArgsPackDef;
  result.mapAtUnsafeAliasArgsPackDef = mapAtUnsafeAliasArgsPackDef;
  result.mapAtRefAliasArgsPackDef = mapAtRefAliasArgsPackDef;
  result.mapAtUnsafeRefAliasArgsPackDef = mapAtUnsafeRefAliasArgsPackDef;
  result.mapInsertMethodValuesParam = mapInsertMethodValuesParam;
  result.mapInsertMethodMutTransform = mapInsertMethodMutTransform;
  result.mapInsertMethodTypeTransform = mapInsertMethodTypeTransform;
  result.mapAtArgsPackValuesParam = mapAtArgsPackValuesParam;
  result.mapAtArgsPackValuesTypeTransform = mapAtArgsPackValuesTypeTransform;
  result.namespacedMapInsertStmt = namespacedMapInsertStmt;
  result.mapInsertMethodStmt = mapInsertMethodStmt;
  result.holderName = holderName;
  result.holderValuesFieldExpr = holderValuesFieldExpr;
  result.mapInsertFieldAccessStmt = mapInsertFieldAccessStmt;
  result.mapInsertFieldAccessInferredStmt = mapInsertFieldAccessInferredStmt;
  result.mapInsertFieldAccessAliasInferredStmt = mapInsertFieldAccessAliasInferredStmt;
  result.mapInsertFieldAccessGeneratedPascalAliasPathInferredStmt = mapInsertFieldAccessGeneratedPascalAliasPathInferredStmt;
  result.mapInsertFieldAccessGeneratedPascalRefAliasPathInferredStmt = mapInsertFieldAccessGeneratedPascalRefAliasPathInferredStmt;
  result.mapInsertFieldAccessGeneratedBareInferredStmt = mapInsertFieldAccessGeneratedBareInferredStmt;
  result.mapInsertFieldAccessGeneratedAliasBareInferredStmt = mapInsertFieldAccessGeneratedAliasBareInferredStmt;
  result.mapInsertFieldAccessGeneratedPascalAliasBareInferredStmt = mapInsertFieldAccessGeneratedPascalAliasBareInferredStmt;
  result.mapInsertFieldAccessGeneratedPascalRefAliasBareInferredStmt = mapInsertFieldAccessGeneratedPascalRefAliasBareInferredStmt;
  result.mapInsertFieldAccessMethodStmt = mapInsertFieldAccessMethodStmt;
  result.mapInsertFieldAccessGeneratedAliasMethodStmt = mapInsertFieldAccessGeneratedAliasMethodStmt;
  result.mapInsertFieldAccessGeneratedPascalRefAliasMethodStmt = mapInsertFieldAccessGeneratedPascalRefAliasMethodStmt;
  result.mapInsertFieldAccessGeneratedAliasSlashMethodStmt = mapInsertFieldAccessGeneratedAliasSlashMethodStmt;
  result.mapInsertFieldAccessGeneratedPascalRefAliasSlashMethodStmt = mapInsertFieldAccessGeneratedPascalRefAliasSlashMethodStmt;
  result.localMapValuesName = localMapValuesName;
  result.localMapValuesLocationExpr = localMapValuesLocationExpr;
  result.localMapLocals = localMapLocals;
  result.localMapInfo = localMapInfo;
  result.mapInsertLocationLocalMapInferredStmt = mapInsertLocationLocalMapInferredStmt;
  result.mapInsertLocationLocalMapMethodStmt = mapInsertLocationLocalMapMethodStmt;
  result.mapsPackName = mapsPackName;
  result.mapsPackSlotIndex = mapsPackSlotIndex;
  result.mapsPackAtExpr = mapsPackAtExpr;
  result.mapsPackAtLocationExpr = mapsPackAtLocationExpr;
  result.mapsPackAtLocationDerefExpr = mapsPackAtLocationDerefExpr;
  result.mapsPackAtNestedLocationDerefExpr = mapsPackAtNestedLocationDerefExpr;
  result.mapsPackLocals = mapsPackLocals;
  result.mapsPackInfo = mapsPackInfo;
  result.mapInsertArgsPackWrappedInferredStmt = mapInsertArgsPackWrappedInferredStmt;
  result.mapInsertArgsPackWrappedMethodStmt = mapInsertArgsPackWrappedMethodStmt;
  result.mapsPackReceiverLocationExpr = mapsPackReceiverLocationExpr;
  result.mapsPackAtWrappedReceiverExpr = mapsPackAtWrappedReceiverExpr;
  result.mapInsertArgsPackReceiverLocationInferredStmt = mapInsertArgsPackReceiverLocationInferredStmt;
  result.mapInsertArgsPackReceiverLocationMethodStmt = mapInsertArgsPackReceiverLocationMethodStmt;
  result.holderMapsPackFieldExpr = holderMapsPackFieldExpr;
  result.holderMapsPackFieldLocationExpr = holderMapsPackFieldLocationExpr;
  result.mapsPackAtNonLocalReceiverExpr = mapsPackAtNonLocalReceiverExpr;
  result.mapInsertArgsPackNonLocalReceiverInferredStmt = mapInsertArgsPackNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackNonLocalReceiverMethodStmt = mapInsertArgsPackNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeNonLocalReceiverExpr = mapsPackAtUnsafeNonLocalReceiverExpr;
  result.mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt = mapInsertArgsPackUnsafeNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt = mapInsertArgsPackUnsafeNonLocalReceiverMethodStmt;
  result.mapsPackAtRefDirectNonLocalReceiverExpr = mapsPackAtRefDirectNonLocalReceiverExpr;
  result.mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt = mapInsertArgsPackAtRefDirectNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt = mapInsertArgsPackAtRefDirectNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeRefDirectNonLocalReceiverExpr = mapsPackAtUnsafeRefDirectNonLocalReceiverExpr;
  result.mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt = mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt = mapInsertArgsPackAtUnsafeRefDirectNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr = mapsPackAtUnsafeRefGeneratedAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtUnsafeRefGeneratedAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtRefBareNonLocalReceiverExpr = mapsPackAtRefBareNonLocalReceiverExpr;
  result.mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt = mapInsertArgsPackAtRefBareNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt = mapInsertArgsPackAtRefBareNonLocalReceiverMethodStmt;
  result.mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr = mapsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverExpr;
  result.mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt = mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt = mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverMethodStmt;
  result.mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt = mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedInsertStmt;
  result.mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt = mapInsertArgsPackMapAtUnsafeRefGeneratedBareNonLocalReceiverGeneratedMapInsertStmt;
  result.mapsPackAtAliasNonLocalReceiverExpr = mapsPackAtAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeAliasNonLocalReceiverExpr = mapsPackAtUnsafeAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt = mapInsertArgsPackUnsafeAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt = mapInsertArgsPackUnsafeAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtMethodAliasNonLocalReceiverExpr = mapsPackAtMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr = mapsPackAtUnsafeMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackUnsafeMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtPascalMethodAliasNonLocalReceiverExpr = mapsPackAtPascalMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtPascalMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr = mapsPackAtUnsafePascalMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtUnsafePascalMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr = mapsPackAtRefPascalMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtRefPascalMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr = mapsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtUnsafeRefPascalMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr = mapsPackMapAtGeneratedMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverMethodStmt;
  result.mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt = mapInsertArgsPackMapAtGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt;
  result.mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr = mapsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverMethodStmt;
  result.mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt = mapInsertArgsPackAtUnsafeRefGeneratedMethodAliasNonLocalReceiverGeneratedInsertMethodStmt;
  result.mapsPackMapAtMethodAliasNonLocalReceiverExpr = mapsPackMapAtMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackMapAtMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackMapAtMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr = mapsPackMapAtUnsafeMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackMapAtUnsafeMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtRefMethodAliasNonLocalReceiverExpr = mapsPackAtRefMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtRefMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtRefMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr = mapsPackAtUnsafeRefMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackMapAtRefMethodAliasNonLocalReceiverExpr = mapsPackMapAtRefMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackMapAtRefMethodAliasNonLocalReceiverMethodStmt;
  result.mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr = mapsPackMapAtUnsafeRefMethodAliasNonLocalReceiverExpr;
  result.mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt = mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverInferredStmt;
  result.mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt = mapInsertArgsPackMapAtUnsafeRefMethodAliasNonLocalReceiverMethodStmt;
  result.valuesFactoryLocationExpr = valuesFactoryLocationExpr;
  result.mapInsertLocationHelperInferredStmt = mapInsertLocationHelperInferredStmt;
  result.mapInsertLocationHelperMethodStmt = mapInsertLocationHelperMethodStmt;
  result.holderValuesLocationExpr = holderValuesLocationExpr;
  result.mapInsertLocationFieldAccessInferredStmt = mapInsertLocationFieldAccessInferredStmt;
  result.mapInsertLocationFieldAccessMethodStmt = mapInsertLocationFieldAccessMethodStmt;
  result.valuesRefFactoryCall = valuesRefFactoryCall;
  result.valuesRefDerefExpr = valuesRefDerefExpr;
  result.valuesRefLocationExpr = valuesRefLocationExpr;
  result.valuesRefLocationDerefExpr = valuesRefLocationDerefExpr;
  result.valuesRefNestedLocationDerefExpr = valuesRefNestedLocationDerefExpr;
  result.mapInsertNestedLocationDerefHelperStmt = mapInsertNestedLocationDerefHelperStmt;
  result.mapInsertNestedLocationDerefHelperMethodStmt = mapInsertNestedLocationDerefHelperMethodStmt;
  result.mapInsertDerefHelperStmt = mapInsertDerefHelperStmt;
  result.mapInsertDerefHelperMethodStmt = mapInsertDerefHelperMethodStmt;
  result.holderValuesRefFieldExpr = holderValuesRefFieldExpr;
  result.holderValuesRefDerefExpr = holderValuesRefDerefExpr;
  result.holderValuesRefLocationExpr = holderValuesRefLocationExpr;
  result.holderValuesRefLocationDerefExpr = holderValuesRefLocationDerefExpr;
  result.holderValuesRefNestedLocationDerefExpr = holderValuesRefNestedLocationDerefExpr;
  result.mapInsertNestedLocationDerefFieldAccessStmt = mapInsertNestedLocationDerefFieldAccessStmt;
  result.mapInsertNestedLocationDerefFieldAccessMethodStmt = mapInsertNestedLocationDerefFieldAccessMethodStmt;
  result.mapInsertDerefFieldAccessInferredStmt = mapInsertDerefFieldAccessInferredStmt;
  result.mapInsertDerefFieldAccessMethodStmt = mapInsertDerefFieldAccessMethodStmt;
  return result;
}

// Direct-call statement emission with an empty local map, no array/string count
// or vector-capacity calls, and no method-call definition (the setup most
// direct-call cases share; TODO-5390). Remaining arguments are the case's own.
inline primec::ir_lowerer::DirectCallStatementEmitResult tryEmitDirectCallStatementNoCounts(
    const primec::ir_lowerer::HirExprView &stmt,
    const std::function<primec::ir_lowerer::HirDefinitionPtr(
        const primec::ir_lowerer::HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, primec::ir_lowerer::ReturnInfo &)> &getReturnInfo,
    const std::function<bool(const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::HirDefinitionView &,
                             const primec::ir_lowerer::LocalMap &,
                             bool)> &emitInlineDefinitionCall,
    std::vector<primec::IrInstruction> &instructions,
    std::string &error) {
  return primec::ir_lowerer::tryEmitDirectCallStatement(
      stmt,
      primec::ir_lowerer::LocalMap{},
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
      resolveDefinitionCall,
      getReturnInfo,
      emitInlineDefinitionCall,
      instructions,
      error);
}

// Return info for the generated map insert builtin: a void helper, nothing else known.
inline bool insertBuiltinReturnInfo(const std::string &path, primec::ir_lowerer::ReturnInfo &info) {
  if (path == "/std/collections/map/insert_builtin") {
    info.returnsVoid = true;
    return true;
  }
  return false;
}

// Inline-call emitter that counts calls in `inlineCalls` and checks the call it
// receives: the call name, whether it is a method call, the callee path and the
// template arguments. Statement context only (a value is never expected).
inline std::function<bool(const primec::ir_lowerer::HirExprView &,
                          const primec::ir_lowerer::HirDefinitionView &,
                          const primec::ir_lowerer::LocalMap &,
                          bool)>
makeInlineCallChecker(int &inlineCalls,
                      std::string expectedName,
                      bool expectMethodCall,
                      std::string expectedCalleePath,
                      std::vector<std::string> expectedTemplateArgs) {
  return [&inlineCalls,
          expectedName = std::move(expectedName),
          expectMethodCall,
          expectedCalleePath = std::move(expectedCalleePath),
          expectedTemplateArgs =
              std::move(expectedTemplateArgs)](const primec::ir_lowerer::HirExprView &callExpr,
                                               const primec::ir_lowerer::HirDefinitionView &callee,
                                               const primec::ir_lowerer::LocalMap &,
                                               bool expectValue) {
    ++inlineCalls;
    CHECK(callExpr.name() == expectedName);
    CHECK(callExpr.isMethodCall == expectMethodCall);
    CHECK(callee.fullPath == expectedCalleePath);
    CHECK_FALSE(expectValue);
    CHECK(callExpr.templateArgs().toVector() == expectedTemplateArgs);
    return true;
  };
}

// One direct-call statement case: resets the shared outputs, runs
// tryEmitDirectCallStatementNoCounts(args..., instructions, error), then expects
// `expected`, no error, `expectedInlineCalls` inline emissions and no instructions.
template <class... Args>
void expectDirectCallEmpty(int &inlineCalls,
                           std::vector<primec::IrInstruction> &instructions,
                           std::string &error,
                           primec::ir_lowerer::DirectCallStatementEmitResult expected,
                           int expectedInlineCalls,
                           Args &&...args) {
  inlineCalls = 0;
  instructions.clear();
  error.clear();
  CHECK(tryEmitDirectCallStatementNoCounts(std::forward<Args>(args)..., instructions, error) == expected);
  CHECK(error.empty());
  CHECK(inlineCalls == expectedInlineCalls);
  CHECK(instructions.empty());
}
