#pragma once

#include "primec/ir/Ir.h"

namespace primec::vm_detail {

inline bool isTaskSchedulerOpcode(IrOpcode op) {
  return op == IrOpcode::TaskSpawn || op == IrOpcode::TaskWait || op == IrOpcode::AtomicLoad ||
         op == IrOpcode::AtomicStore || op == IrOpcode::AtomicAdd ||
         op == IrOpcode::AtomicExchange || op == IrOpcode::AtomicCompareExchange ||
         op == IrOpcode::MutexLock || op == IrOpcode::MutexUnlock ||
         op == IrOpcode::ConditionWait || op == IrOpcode::ConditionNotify;
}

inline bool isFrameLocalOpcode(IrOpcode op) {
  return op == IrOpcode::LoadLocal || op == IrOpcode::StoreLocal ||
         op == IrOpcode::AddressOfLocal || op == IrOpcode::AddressOfLocalBytes ||
         op == IrOpcode::FileReadByte;
}

inline int ssaComparisonKind(IrOpcode op) {
  switch (op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
    return 0;
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    return 1;
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLtI64:
    return 2;
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpLeI64:
    return 3;
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGtI64:
    return 4;
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpGeI64:
    return 5;
  default:
    return -1;
  }
}

inline int flipComparisonKind(int kind) {
  switch (kind) {
  case 2:
    return 4;
  case 3:
    return 5;
  case 4:
    return 2;
  case 5:
    return 3;
  default:
    return kind;
  }
}

inline int negateComparisonKind(int kind) {
  switch (kind) {
  case 0:
    return 1; // Eq -> Ne
  case 1:
    return 0; // Ne -> Eq
  case 2:
    return 5; // Lt -> Ge
  case 3:
    return 4; // Le -> Gt
  case 4:
    return 3; // Gt -> Le
  case 5:
    return 2; // Ge -> Lt
  default:
    return kind;
  }
}

inline int ssaIntArithKind(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddI32:
  case IrOpcode::AddI64:
    return 0;
  case IrOpcode::SubI32:
  case IrOpcode::SubI64:
    return 1;
  case IrOpcode::MulI32:
  case IrOpcode::MulI64:
    return 2;
  default:
    return -1;
  }
}

inline bool isI32ArithOpcode(IrOpcode op) {
  return op == IrOpcode::AddI32 || op == IrOpcode::SubI32 || op == IrOpcode::MulI32;
}

} // namespace primec::vm_detail
