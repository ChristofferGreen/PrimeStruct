#include "inference/IrLowererLowerInferenceSetup.h"

#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirScope.h"
#include "inference/IrLowererHirValueKind.h"
#include "inference/IrLowererLowerInferenceBaseKindHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"

namespace primec::ir_lowerer {

bool runLowerInferenceExprKindCallFallbackSetup(LowerInferenceSetupBootstrapState &stateInOut,
                                                std::string &errorOut) {
  (void)errorOut;
  // The value kind of a call or field access the earlier stages left open: the kind of its HIR type, through the
  // lowerer's value-kind policy (collection element reads, counts, field reads, buffer loads). An expression the HIR has
  // no scalar kind for is not resolved here and falls through to the next stage.
  stateInOut.inferCallExprCountAccessGpuFallbackKind =
      [](const Expr &expr, const LocalMap &, LocalInfo::ValueKind &kindOut) {
        kindOut = LocalInfo::ValueKind::Unknown;
        const HirIndex *hirIndex = currentHirIndex();
        if (hirIndex == nullptr || expr.kind() != Expr::Kind::Call || expr.hirNodeId() == 0) {
          return false;
        }
        const auto answer = valueKindOfHirExpr(*hirIndex, expr.hirNodeId());
        if (!answer || answer->kind == LocalInfo::ValueKind::Unknown) {
          return false;
        }
        kindOut = answer->kind;
        return true;
      };
  return true;
}

bool runLowerInferenceExprKindCallOperatorFallbackSetup(
    const LowerInferenceExprKindCallOperatorFallbackSetupInput &input,
    LowerInferenceSetupBootstrapState &stateInOut,
    std::string &errorOut) {
  if (!input.combineNumericKinds) {
    errorOut = "native backend missing inference expr-kind call-operator fallback setup dependency: combineNumericKinds";
    return false;
  }
  if (!stateInOut.inferPointerTargetKind) {
    errorOut = "native backend missing inference expr-kind call-operator fallback setup state: inferPointerTargetKind";
    return false;
  }

  const bool hasMathImport = input.hasMathImport;
  const auto combineNumericKinds = input.combineNumericKinds;

  stateInOut.inferCallExprOperatorFallbackKind = [hasMathImport, combineNumericKinds, &stateInOut](
                                                     const Expr &expr,
                                                     const LocalMap &localsIn,
                                                     LocalInfo::ValueKind &kindOut) {
    kindOut = LocalInfo::ValueKind::Unknown;
    const auto inferExprKindOrUnknown = [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
      if (!stateInOut.inferExprKind) {
        return LocalInfo::ValueKind::Unknown;
      }
      return stateInOut.inferExprKind(candidateExpr, candidateLocals);
    };

    LocalInfo::ValueKind comparisonOperatorKind = LocalInfo::ValueKind::Unknown;
    if (inferComparisonOperatorCallReturnKind(
            expr,
            localsIn,
            [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
              return inferExprKindOrUnknown(candidateExpr, candidateLocals);
            },
            [&](LocalInfo::ValueKind left, LocalInfo::ValueKind right) {
              return combineNumericKinds(left, right);
            },
            comparisonOperatorKind) == ComparisonOperatorCallReturnKindResolution::Resolved) {
      kindOut = comparisonOperatorKind;
      return true;
    }

    LocalInfo::ValueKind mathBuiltinKind = LocalInfo::ValueKind::Unknown;
    if (inferMathBuiltinReturnKind(
            expr,
            localsIn,
            hasMathImport,
            [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
              return inferExprKindOrUnknown(candidateExpr, candidateLocals);
            },
            [&](LocalInfo::ValueKind left, LocalInfo::ValueKind right) {
              return combineNumericKinds(left, right);
            },
            mathBuiltinKind) == MathBuiltinReturnKindResolution::Resolved) {
      kindOut = mathBuiltinKind;
      return true;
    }

    LocalInfo::ValueKind nonMathScalarKind = LocalInfo::ValueKind::Unknown;
    if (inferNonMathScalarCallReturnKind(
            expr,
            localsIn,
            [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
              return inferExprKindOrUnknown(candidateExpr, candidateLocals);
            },
            [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
              return stateInOut.inferPointerTargetKind(candidateExpr, candidateLocals);
            },
            nonMathScalarKind) == NonMathScalarCallReturnKindResolution::Resolved) {
      kindOut = nonMathScalarKind;
      return true;
    }

    return false;
  };
  return true;
}

bool runLowerInferenceExprKindCallControlFlowFallbackSetup(
    const LowerInferenceExprKindCallControlFlowFallbackSetupInput &input,
    LowerInferenceSetupBootstrapState &stateInOut,
    std::string &errorOut) {
  if (input.defMap == nullptr) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: defMap";
    return false;
  }
  if (!input.resolveExprPath) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: resolveExprPath";
    return false;
  }
  if (!input.lowerMatchToIf) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: lowerMatchToIf";
    return false;
  }
  if (!input.combineNumericKinds) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: combineNumericKinds";
    return false;
  }
  if (!input.isBindingMutable) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: isBindingMutable";
    return false;
  }
  if (!input.bindingKind) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: bindingKind";
    return false;
  }
  if (!input.hasExplicitBindingTypeTransform) {
    errorOut =
        "native backend missing inference expr-kind call-control-flow fallback setup dependency: hasExplicitBindingTypeTransform";
    return false;
  }
  if (!input.bindingValueKind) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: bindingValueKind";
    return false;
  }
  if (!input.applyStructArrayInfo) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: applyStructArrayInfo";
    return false;
  }
  if (!input.applyStructValueInfo) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: applyStructValueInfo";
    return false;
  }
  if (!input.inferStructExprPath) {
    errorOut = "native backend missing inference expr-kind call-control-flow fallback setup dependency: inferStructExprPath";
    return false;
  }

  const auto *defMap = input.defMap;
  const auto resolveExprPath = input.resolveExprPath;
  const auto lowerMatchToIf = input.lowerMatchToIf;
  const auto combineNumericKinds = input.combineNumericKinds;
  const auto isBindingMutable = input.isBindingMutable;
  const auto bindingKind = input.bindingKind;
  const auto hasExplicitBindingTypeTransform = input.hasExplicitBindingTypeTransform;
  const auto bindingValueKind = input.bindingValueKind;
  const auto applyStructArrayInfo = input.applyStructArrayInfo;
  const auto applyStructValueInfo = input.applyStructValueInfo;
  const auto inferStructExprPath = input.inferStructExprPath;
  const auto *semanticProgram = input.semanticProgram;
  const auto *semanticIndex = input.semanticIndex;

  stateInOut.inferCallExprControlFlowFallbackKind = [defMap,
                                                     resolveExprPath,
                                                     lowerMatchToIf,
                                                     combineNumericKinds,
                                                     isBindingMutable,
                                                     bindingKind,
                                                     hasExplicitBindingTypeTransform,
                                                     bindingValueKind,
                                                     applyStructArrayInfo,
                                                     applyStructValueInfo,
                                                     inferStructExprPath,
                                                     semanticProgram,
                                                     semanticIndex,
                                                     &stateInOut](const Expr &expr,
                                                                  const LocalMap &localsIn,
                                                                  std::string &errorInOut,
                                                                  LocalInfo::ValueKind &kindOut) {
    kindOut = LocalInfo::ValueKind::Unknown;
    const auto inferExprKindOrUnknown = [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
      if (!stateInOut.inferExprKind) {
        return LocalInfo::ValueKind::Unknown;
      }
      return stateInOut.inferExprKind(candidateExpr, candidateLocals);
    };

    const auto resolution = inferControlFlowCallReturnKind(
        expr,
        localsIn,
        [&](const Expr &candidateExpr) { return resolveExprPath(candidateExpr); },
        [&](const Expr &candidateExpr, Expr &expandedExpr, std::string &candidateErrorOut) {
          return lowerMatchToIf(candidateExpr, expandedExpr, candidateErrorOut);
        },
        [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
          return inferExprKindOrUnknown(candidateExpr, candidateLocals);
        },
        [&](LocalInfo::ValueKind left, LocalInfo::ValueKind right) {
          return combineNumericKinds(left, right);
        },
        [&](const std::vector<Expr> &bodyExpressions, const LocalMap &localsBase) {
          return inferBodyValueKindWithLocalsScaffolding(
              bodyExpressions,
              localsBase,
              [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                return inferExprKindOrUnknown(candidateExpr, candidateLocals);
              },
              [&](const Expr &candidateExpr) { return isBindingMutable(candidateExpr); },
              [&](const Expr &candidateExpr) { return bindingKind(candidateExpr); },
              [&](const Expr &candidateExpr) { return hasExplicitBindingTypeTransform(candidateExpr); },
              [&](const Expr &candidateExpr, LocalInfo::Kind kind) {
                return bindingValueKind(candidateExpr, kind);
              },
              [&](const Expr &candidateExpr, LocalInfo &info) { applyStructArrayInfo(candidateExpr, info); },
              [&](const Expr &candidateExpr, LocalInfo &info) { applyStructValueInfo(candidateExpr, info); },
              [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
                return inferStructExprPath(candidateExpr, candidateLocals);
              },
              [&](const Expr &candidateExpr) {
                return stateInOut.resolveDefinitionCall
                           ? stateInOut.resolveDefinitionCall(candidateExpr)
                           : nullptr;
              },
              semanticProgram,
              semanticIndex);
        },
        [&](const std::string &path) { return defMap->find(path) != defMap->end(); },
        errorInOut,
        kindOut);
    return resolution == ControlFlowCallReturnKindResolution::Resolved;
  };

  return true;
}

bool runLowerInferenceExprKindCallPointerFallbackSetup(const LowerInferenceExprKindCallPointerFallbackSetupInput &,
                                                       LowerInferenceSetupBootstrapState &stateInOut,
                                                       std::string &errorOut) {
  if (!stateInOut.inferPointerTargetKind) {
    errorOut = "native backend missing inference expr-kind call-pointer fallback setup state: inferPointerTargetKind";
    return false;
  }

  stateInOut.inferCallExprPointerFallbackKind = [&stateInOut](const Expr &expr,
                                                              const LocalMap &localsIn,
                                                              LocalInfo::ValueKind &kindOut) {
    kindOut = LocalInfo::ValueKind::Unknown;
    LocalInfo::ValueKind pointerBuiltinKind = LocalInfo::ValueKind::Unknown;
    if (inferPointerBuiltinCallReturnKind(
            expr,
            localsIn,
            [&](const Expr &candidateExpr, const LocalMap &candidateLocals) {
              return stateInOut.inferPointerTargetKind(candidateExpr, candidateLocals);
            },
            pointerBuiltinKind) == PointerBuiltinCallReturnKindResolution::Resolved) {
      // `alloc` and `realloc` yield the pointer, an expression of pointer type that has no scalar kind like every
      // other one; the pointee kind is what `inferPointerTargetKind` answers for it.
      std::string memoryBuiltinName;
      const bool yieldsPointer = getBuiltinMemoryName(expr, memoryBuiltinName) &&
                                 (memoryBuiltinName == "alloc" || memoryBuiltinName == "realloc");
      kindOut = yieldsPointer ? LocalInfo::ValueKind::Unknown : pointerBuiltinKind;
      return true;
    }
    return false;
  };

  return true;
}

} // namespace primec::ir_lowerer
