#include "operators/IrLowererNarrowIntegerCut.h"
#include "core/IrLowererHirExprView.h"

#include <string>

#include "core/IrLowererHirScope.h"

namespace primec::ir_lowerer {

NarrowInteger narrowIntegerForTypeName(const std::string &typeName) {
  switch (scalarTypeKindForName(typeName)) {
  case ScalarTypeKind::Int8:
    return NarrowInteger::I8;
  case ScalarTypeKind::Int16:
    return NarrowInteger::I16;
  case ScalarTypeKind::UInt16:
    return NarrowInteger::U16;
  case ScalarTypeKind::UInt32:
    return NarrowInteger::U32;
  default:
    return NarrowInteger::None;
  }
}

NarrowInteger narrowIntegerOfExpr(const HirExprView &expr) {
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || expr.semanticNodeId == 0) {
    return NarrowInteger::None;
  }
  const HirExpr *hirExpr = index->findExpr(expr.semanticNodeId);
  if (hirExpr == nullptr || hirExpr->typeId == InvalidTypeId) {
    return NarrowInteger::None;
  }
  return narrowIntegerForTypeName(
      std::string(index->module().types.canonicalText(hirExpr->typeId)));
}

int narrowIntegerBits(NarrowInteger type) {
  switch (type) {
  case NarrowInteger::I8:
    return 8;
  case NarrowInteger::I16:
  case NarrowInteger::U16:
    return 16;
  case NarrowInteger::U32:
    return 32;
  case NarrowInteger::None:
    break;
  }
  return 0;
}

NarrowIntegerRange narrowIntegerRange(NarrowInteger type) {
  switch (type) {
  case NarrowInteger::I8:
    return {-128, 127};
  case NarrowInteger::I16:
    return {-32768, 32767};
  case NarrowInteger::U16:
    return {0, 65535};
  case NarrowInteger::U32:
    return {0, 4294967295};
  case NarrowInteger::None:
    break;
  }
  return {};
}

void emitNarrowIntegerCut(NarrowInteger type, const std::function<void(IrOpcode, uint64_t)> &emit) {
  switch (type) {
  case NarrowInteger::I8:
  case NarrowInteger::I16: {
    const uint64_t shift = type == NarrowInteger::I8 ? 24 : 16;
    emit(IrOpcode::PushI32, shift);
    emit(IrOpcode::ShlI32, 0);
    emit(IrOpcode::PushI32, shift);
    emit(IrOpcode::ShrI32, 0);
    break;
  }
  case NarrowInteger::U16:
    emit(IrOpcode::PushI32, 0xFFFF);
    emit(IrOpcode::AndI32, 0);
    break;
  case NarrowInteger::U32:
    emit(IrOpcode::PushI64, 0xFFFFFFFFull);
    emit(IrOpcode::AndI64, 0);
    break;
  case NarrowInteger::None:
    break;
  }
}

} // namespace primec::ir_lowerer
