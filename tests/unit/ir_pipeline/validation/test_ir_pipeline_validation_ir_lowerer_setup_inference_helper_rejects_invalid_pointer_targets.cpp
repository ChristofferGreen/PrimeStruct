#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup inference helper rejects invalid pointer targets") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pointerInfo;
  pointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("ptr", pointerInfo);

  primec::ir_lowerer::LocalInfo arrayRefInfo;
  arrayRefInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  arrayRefInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  arrayRefInfo.referenceToArray = true;
  locals.emplace("arrayRef", arrayRefInfo);

  primec::Expr arrayRefName;
  arrayRefName.setKind(primec::Expr::Kind::Name);
  arrayRefName.setName("arrayRef");
  primec::Expr locationArrayRef;
  locationArrayRef.setKind(primec::Expr::Kind::Call);
  locationArrayRef.setName("location");
  locationArrayRef.mutableArgs() = {arrayRefName};
  CHECK(primec::ir_lowerer::inferPointerTargetValueKind(
            locationArrayRef,
            locals,
            [](const primec::ir_lowerer::HirExprView &expr, std::string &builtinName) {
              return primec::ir_lowerer::getBuiltinOperatorName(expr, builtinName);
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::Expr ptrName;
  ptrName.setKind(primec::Expr::Kind::Name);
  ptrName.setName("ptr");
  primec::Expr one;
  one.setKind(primec::Expr::Kind::Literal);
  one.setLiteralValue(1);
  primec::Expr ptrOffset;
  ptrOffset.setKind(primec::Expr::Kind::Call);
  ptrOffset.setName("plus");
  ptrOffset.mutableArgs() = {ptrName, one};
  CHECK(primec::ir_lowerer::inferPointerTargetValueKind(
            ptrOffset,
            locals,
            [](const primec::ir_lowerer::HirExprView &expr, std::string &builtinName) {
              return primec::ir_lowerer::getBuiltinOperatorName(expr, builtinName);
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  primec::Expr nestedInvalid;
  nestedInvalid.setKind(primec::Expr::Kind::Call);
  nestedInvalid.setName("plus");
  nestedInvalid.mutableArgs() = {ptrOffset, ptrName};
  CHECK(primec::ir_lowerer::inferPointerTargetValueKind(
            nestedInvalid,
            locals,
            [](const primec::ir_lowerer::HirExprView &expr, std::string &builtinName) {
              return primec::ir_lowerer::getBuiltinOperatorName(expr, builtinName);
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::ir_lowerer::LocalInfo argsPackArrayRefInfo;
  argsPackArrayRefInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  argsPackArrayRefInfo.isArgsPack = true;
  argsPackArrayRefInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  argsPackArrayRefInfo.referenceToArray = true;
  argsPackArrayRefInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("arrayValues", argsPackArrayRefInfo);

  primec::Expr arrayValuesName;
  arrayValuesName.setKind(primec::Expr::Kind::Name);
  arrayValuesName.setName("arrayValues");
  primec::Expr atArrayCall;
  atArrayCall.setKind(primec::Expr::Kind::Call);
  atArrayCall.setName("at");
  atArrayCall.mutableArgs() = {arrayValuesName, one};
  CHECK(primec::ir_lowerer::inferPointerTargetValueKind(
            atArrayCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &expr, std::string &builtinName) {
              return primec::ir_lowerer::getBuiltinOperatorName(expr, builtinName);
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers buffer element kinds") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo bufferInfo;
  bufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  locals.emplace("values", bufferInfo);

  primec::Expr bufferName;
  bufferName.setKind(primec::Expr::Kind::Name);
  bufferName.setName("values");
  CHECK(primec::ir_lowerer::inferBufferElementValueKind(
            bufferName,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr bufferCtor;
  bufferCtor.setKind(primec::Expr::Kind::Call);
  bufferCtor.setName("buffer");
  bufferCtor.mutableTemplateArgs() = {"i32"};
  CHECK(primec::ir_lowerer::inferBufferElementValueKind(
            bufferCtor,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::Expr arrayExpr;
  arrayExpr.setKind(primec::Expr::Kind::Name);
  arrayExpr.setName("arr");
  primec::Expr uploadCall;
  uploadCall.setKind(primec::Expr::Kind::Call);
  uploadCall.setName("upload");
  uploadCall.mutableArgs() = {arrayExpr};
  CHECK(primec::ir_lowerer::inferBufferElementValueKind(
            uploadCall,
            locals,
            [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "arr") {
                return primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::UInt64);

  primec::ir_lowerer::LocalInfo packedBufferInfo;
  packedBufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  packedBufferInfo.isArgsPack = true;
  packedBufferInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  packedBufferInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("buffers", packedBufferInfo);

  primec::Expr packedBuffersName;
  packedBuffersName.setKind(primec::Expr::Kind::Name);
  packedBuffersName.setName("buffers");
  primec::Expr packedBufferIndex;
  packedBufferIndex.setKind(primec::Expr::Kind::Literal);
  packedBufferIndex.intWidth = 32;
  packedBufferIndex.setLiteralValue(0);
  primec::Expr packedBufferAccess;
  packedBufferAccess.setKind(primec::Expr::Kind::Call);
  packedBufferAccess.setName("at");
  packedBufferAccess.mutableArgs() = {packedBuffersName, packedBufferIndex};
  CHECK(primec::ir_lowerer::inferBufferElementValueKind(
            packedBufferAccess,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::ir_lowerer::LocalInfo borrowedBufferInfo;
  borrowedBufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  borrowedBufferInfo.isArgsPack = true;
  borrowedBufferInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  borrowedBufferInfo.referenceToBuffer = true;
  borrowedBufferInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float32;
  locals.emplace("borrowedBuffers", borrowedBufferInfo);

  primec::Expr borrowedBuffersName;
  borrowedBuffersName.setKind(primec::Expr::Kind::Name);
  borrowedBuffersName.setName("borrowedBuffers");
  primec::Expr borrowedBufferIndex;
  borrowedBufferIndex.setKind(primec::Expr::Kind::Literal);
  borrowedBufferIndex.intWidth = 32;
  borrowedBufferIndex.setLiteralValue(0);
  primec::Expr borrowedBufferAccess;
  borrowedBufferAccess.setKind(primec::Expr::Kind::Call);
  borrowedBufferAccess.setName("at");
  borrowedBufferAccess.mutableArgs() = {borrowedBuffersName, borrowedBufferIndex};
  primec::Expr borrowedBufferDeref;
  borrowedBufferDeref.setKind(primec::Expr::Kind::Call);
  borrowedBufferDeref.setName("dereference");
  borrowedBufferDeref.mutableArgs() = {borrowedBufferAccess};
  CHECK(primec::ir_lowerer::inferBufferElementValueKind(
            borrowedBufferDeref,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::ir_lowerer::LocalInfo pointerBufferInfo;
  pointerBufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  pointerBufferInfo.isArgsPack = true;
  pointerBufferInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerBufferInfo.pointerToBuffer = true;
  pointerBufferInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
  locals.emplace("pointerBuffers", pointerBufferInfo);

  primec::Expr pointerBuffersName;
  pointerBuffersName.setKind(primec::Expr::Kind::Name);
  pointerBuffersName.setName("pointerBuffers");
  primec::Expr pointerBufferIndex;
  pointerBufferIndex.setKind(primec::Expr::Kind::Literal);
  pointerBufferIndex.intWidth = 32;
  pointerBufferIndex.setLiteralValue(0);
  primec::Expr pointerBufferAccess;
  pointerBufferAccess.setKind(primec::Expr::Kind::Call);
  pointerBufferAccess.setName("at");
  pointerBufferAccess.mutableArgs() = {pointerBuffersName, pointerBufferIndex};
  primec::Expr pointerBufferDeref;
  pointerBufferDeref.setKind(primec::Expr::Kind::Call);
  pointerBufferDeref.setName("dereference");
  pointerBufferDeref.mutableArgs() = {pointerBufferAccess};
  CHECK(primec::ir_lowerer::inferBufferElementValueKind(
            pointerBufferDeref,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers and validates array element kinds") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo arrayInfo;
  arrayInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  arrayInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("items", arrayInfo);

  primec::Expr itemsName;
  itemsName.setKind(primec::Expr::Kind::Name);
  itemsName.setName("items");
  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            itemsName,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
            [](const std::string &, primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; }) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr readbackCall;
  readbackCall.setKind(primec::Expr::Kind::Call);
  readbackCall.setName("readback");
  readbackCall.mutableArgs() = {itemsName};
  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            readbackCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
            },
            [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
            [](const std::string &, primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; }) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Float32);

  primec::Expr structCall;
  structCall.setKind(primec::Expr::Kind::Call);
  structCall.setName("/pkg/MyStructArray");
  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            structCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &expr) { return expr.name(); },
            [](const std::string &path, primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
              if (path == "/pkg/MyStructArray") {
                kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
                return true;
              }
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; }) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr directCall;
  directCall.setKind(primec::Expr::Kind::Call);
  directCall.setName("/pkg/load");
  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            directCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
            [](const std::string &, primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
              kindOut = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; }) ==
        primec::ir_lowerer::LocalInfo::ValueKind::UInt64);

  primec::Expr canonicalMapCtorCall;
  canonicalMapCtorCall.setKind(primec::Expr::Kind::Call);
  canonicalMapCtorCall.setName("/std/collections/map/map");
  canonicalMapCtorCall.mutableTemplateArgs() = {"i32", "bool"};
  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            canonicalMapCtorCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
            [](const std::string &, primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &expr,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
              if (expr.name() == "/std/collections/map/map") {
                kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
                return true;
              }
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; }) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.isMethodCall = true;
  methodCall.setName("load");
  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            methodCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
            [](const std::string &, primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
              kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
              return true;
            }) == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  CHECK(primec::ir_lowerer::inferArrayElementValueKind(
            readbackCall,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::String;
            },
            [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
            [](const std::string &, primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &) { return false; }) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper resolves call expression return kinds") {
  using Resolution = primec::ir_lowerer::CallExpressionReturnKindResolution;

  primec::Expr directCall;
  directCall.setKind(primec::Expr::Kind::Call);
  directCall.setName("/pkg/load");

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("count");

  primec::Expr methodCall;
  methodCall.setKind(primec::Expr::Kind::Call);
  methodCall.isMethodCall = true;
  methodCall.setName("load");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            directCall,
            {},
            [](const primec::ir_lowerer::HirExprView &expr,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &kindOut,
               bool &matchedOut) {
              matchedOut = (expr.name() == "/pkg/load");
              if (!matchedOut) {
                return false;
              }
              kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            countCall,
            {},
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &expr,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &kindOut,
               bool &matchedOut) {
              matchedOut = (expr.name() == "count");
              if (!matchedOut) {
                return false;
              }
              kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            methodCall,
            {},
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &expr,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &kindOut,
               bool &matchedOut) {
              matchedOut = expr.isMethodCall && expr.name() == "load";
              if (!matchedOut) {
                return false;
              }
              kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
              return true;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
}

TEST_CASE("ir lowerer setup inference helper handles unresolved call return kinds") {
  using Resolution = primec::ir_lowerer::CallExpressionReturnKindResolution;

  primec::Expr unsupportedDirectCall;
  unsupportedDirectCall.setKind(primec::Expr::Kind::Call);
  unsupportedDirectCall.setName("/pkg/unsupported");

  primec::Expr unknownCall;
  unknownCall.setKind(primec::Expr::Kind::Call);
  unknownCall.setName("noop");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            unsupportedDirectCall,
            {},
            [](const primec::ir_lowerer::HirExprView &expr,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = (expr.name() == "/pkg/unsupported");
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            kindOut) == Resolution::MatchedButUnsupported);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            unknownCall,
            {},
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            kindOut) == Resolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr dereferenceCall;
  dereferenceCall.setKind(primec::Expr::Kind::Call);
  dereferenceCall.setName("dereference");
  primec::Expr pointerName;
  pointerName.setKind(primec::Expr::Kind::Name);
  pointerName.setName("ptr");
  dereferenceCall.mutableArgs() = {pointerName};

  kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            dereferenceCall,
            {},
            [](const primec::ir_lowerer::HirExprView &expr,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = (expr.name() == "dereference");
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &,
               const primec::ir_lowerer::LocalMap &,
               primec::ir_lowerer::LocalInfo::ValueKind &,
               bool &matchedOut) {
              matchedOut = false;
              return false;
            },
            kindOut) == Resolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper ignores unqualified array and map access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapInfo;
  mapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
  locals.emplace("scores", mapInfo);

  primec::ir_lowerer::LocalInfo arrayInfo;
  arrayInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  arrayInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float32;
  locals.emplace("values", arrayInfo);

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);

  primec::Expr stringTarget;
  stringTarget.setKind(primec::Expr::Kind::StringLiteral);
  stringTarget.setStringValue("text");
  primec::Expr stringAccess;
  stringAccess.setKind(primec::Expr::Kind::Call);
  stringAccess.setName("at");
  stringAccess.mutableArgs() = {stringTarget, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            stringAccess,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr mapTarget;
  mapTarget.setKind(primec::Expr::Kind::Name);
  mapTarget.setName("scores");
  primec::Expr mapAccess;
  mapAccess.setKind(primec::Expr::Kind::Call);
  mapAccess.setName("at");
  mapAccess.mutableArgs() = {mapTarget, indexExpr};
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            mapAccess,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr arrayTarget;
  arrayTarget.setKind(primec::Expr::Kind::Name);
  arrayTarget.setName("values");
  primec::Expr arrayAccess;
  arrayAccess.setKind(primec::Expr::Kind::Call);
  arrayAccess.setName("at_unsafe");
  arrayAccess.mutableArgs() = {arrayTarget, indexExpr};
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            arrayAccess,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper rejects reordered bare key/value access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapInfo;
  mapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::UInt64;
  locals.emplace("values", mapInfo);

  primec::ir_lowerer::LocalInfo keyInfo;
  keyInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  keyInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("indexName", keyInfo);

  primec::Expr keyNameExpr;
  keyNameExpr.setKind(primec::Expr::Kind::Name);
  keyNameExpr.setName("indexName");
  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at_unsafe");
  accessExpr.mutableArgs() = {keyNameExpr, valuesExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper rejects bare key/value reference access kinds") {
  using Resolution = primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution;

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapRefInfo;
  mapRefInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  mapRefInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  locals.emplace("values", mapRefInfo);

  primec::Expr valuesExpr;
  valuesExpr.setKind(primec::Expr::Kind::Name);
  valuesExpr.setName("values");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(1);

  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesExpr, indexExpr};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}


TEST_SUITE_END();
