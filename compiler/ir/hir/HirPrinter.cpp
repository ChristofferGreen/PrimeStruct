#include "primec/hir/HirPrinter.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace primec {
namespace {

std::string quoteStr(std::string_view text) {
  std::string out = "\"";
  for (unsigned char c : text) {
    switch (c) {
    case '\n':
      out += "\\n";
      break;
    case '\t':
      out += "\\t";
      break;
    case '\r':
      out += "\\r";
      break;
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    default:
      out.push_back(static_cast<char>(c));
      break;
    }
  }
  out.push_back('"');
  return out;
}

std::string_view structCategoryName(HirStructCategory cat) {
  switch (cat) {
  case HirStructCategory::Struct:
    return "struct";
  case HirStructCategory::Pod:
    return "pod";
  case HirStructCategory::Handle:
    return "handle";
  case HirStructCategory::GpuLane:
    return "gpu_lane";
  case HirStructCategory::Enum:
    return "enum";
  case HirStructCategory::Sum:
    return "sum";
  }
  return "struct";
}

std::string_view builtinCategoryName(HirBuiltinCategory cat) {
  switch (cat) {
  case HirBuiltinCategory::Arithmetic:
    return "arith";
  case HirBuiltinCategory::Comparison:
    return "cmp";
  case HirBuiltinCategory::Logical:
    return "logic";
  case HirBuiltinCategory::Conversion:
    return "conv";
  case HirBuiltinCategory::Memory:
    return "mem";
  case HirBuiltinCategory::Collection:
    return "collection";
  case HirBuiltinCategory::ControlSupport:
    return "ctrl";
  case HirBuiltinCategory::FileIo:
    return "io";
  case HirBuiltinCategory::Result:
    return "result";
  case HirBuiltinCategory::Concurrency:
    return "conc";
  case HirBuiltinCategory::Math:
    return "math";
  case HirBuiltinCategory::Gpu:
    return "gpu";
  case HirBuiltinCategory::Reflection:
    return "reflect";
  case HirBuiltinCategory::Intrinsic:
    return "intrinsic";
  }
  return "intrinsic";
}

std::string formatTypeTag(const HirModule &module, TypeId id) {
  const std::string_view text = module.typeText(id);
  return std::string(text.empty() ? "<invalid>" : text) + "#" + std::to_string(id);
}

void indent(std::ostringstream &out, int depth) {
  for (int i = 0; i < depth; ++i) {
    out << "  ";
  }
}

void printStmt(std::ostringstream &out, const HirModule &module, HirStmtId stmtId, int depth);

void printCallTargets(std::ostringstream &out,
                      const HirModule &module,
                      const HirResolvedCallTargets &targets) {
  const auto printOne =
      [&](const char *label, SymbolId pathId, const std::optional<StdlibSurfaceId> &surfaceId) {
        if (pathId == InvalidSymbolId && !surfaceId.has_value()) {
          return;
        }
        out << " " << label << "=";
        if (pathId != InvalidSymbolId) {
          out << module.resolveSymbol(pathId);
        }
        if (surfaceId.has_value()) {
          out << "#" << static_cast<uint64_t>(*surfaceId);
        }
      };
  out << " [targets";
  printOne("direct", targets.directPathId, targets.directSurfaceId);
  printOne("method", targets.methodPathId, targets.methodSurfaceId);
  printOne("bridge", targets.bridgeChoicePathId, targets.bridgeChoiceSurfaceId);
  if (targets.methodReceiverTypeTextId != InvalidSymbolId) {
    out << " receiver=" << module.resolveSymbol(targets.methodReceiverTypeTextId);
  }
  out << "]";
}

void printExpr(std::ostringstream &out, const HirModule &module, HirExprId exprId, int depth) {
  const HirExpr *expr = module.findExpr(exprId);
  if (expr == nullptr) {
    out << "<invalid-expr#" << exprId << ">";
    return;
  }
  out << "(e#" << exprId << " : " << formatTypeTag(module, expr->typeId) << " ";
  std::visit(
      [&](const auto &payload) {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, HirIntLiteralExpr>) {
          if (payload.isUnsigned) {
            out << "int " << payload.value << (payload.width == 8 ? "u8" : "u64");
          } else {
            out << "int " << static_cast<int64_t>(payload.value)
                << (payload.width == 64 ? "i64" : "i32");
          }
        } else if constexpr (std::is_same_v<T, HirBoolLiteralExpr>) {
          out << "bool " << (payload.value ? "true" : "false");
        } else if constexpr (std::is_same_v<T, HirFloatLiteralExpr>) {
          out << "float " << module.resolveSymbol(payload.textId)
              << (payload.width == 64 ? "f64" : "f32");
        } else if constexpr (std::is_same_v<T, HirStringLiteralExpr>) {
          out << "str " << module.resolveSymbol(payload.textId);
        } else if constexpr (std::is_same_v<T, HirLocalRefExpr>) {
          out << "local $" << payload.localId << " " << module.resolveSymbol(payload.nameId);
        } else if constexpr (std::is_same_v<T, HirDefRefExpr>) {
          out << "def_ref @" << payload.defId << " " << module.resolveSymbol(payload.pathId);
        } else if constexpr (std::is_same_v<T, HirTypeRefExpr>) {
          out << "type_ref " << formatTypeTag(module, payload.referencedTypeId);
          if (payload.structDefId != InvalidDefId) {
            out << " @" << payload.structDefId;
          }
        } else if constexpr (std::is_same_v<T, HirFieldAccessExpr>) {
          out << (payload.isStatic ? "static_field " : "field ") << "@" << payload.ownerStructDefId
              << "[" << payload.fieldIndex << "]." << module.resolveSymbol(payload.fieldNameId)
              << " recv=";
          printExpr(out, module, payload.receiver, depth);
        } else if constexpr (std::is_same_v<T, HirConstructExpr>) {
          out << "construct @" << payload.structDefId << " "
              << module.resolveSymbol(payload.structPathId);
          if (payload.sumVariantIndex.has_value()) {
            out << "[variant#" << *payload.sumVariantIndex;
            if (const HirStruct *st = module.findStruct(payload.structDefId);
                st != nullptr && *payload.sumVariantIndex < st->sumVariants.size()) {
              out << " "
                  << module.resolveSymbol(st->sumVariants[*payload.sumVariantIndex].nameId);
            }
            out << "]";
          }
          out << "(";
          for (size_t i = 0; i < payload.args.size(); ++i) {
            if (i > 0) {
              out << ", ";
            }
            if (i < payload.argNames.size() && payload.argNames[i] != InvalidSymbolId) {
              out << "[" << module.resolveSymbol(payload.argNames[i]) << "] ";
            }
            printExpr(out, module, payload.args[i], depth);
          }
          out << ")";
        } else if constexpr (std::is_same_v<T, HirCallExpr>) {
          out << (payload.isMethodCall ? "mcall @" : "call @") << payload.calleeDefId << " "
              << module.resolveSymbol(payload.calleePathId);
          if (!payload.explicitTypeArgs.empty()) {
            out << "<";
            for (size_t i = 0; i < payload.explicitTypeArgs.size(); ++i) {
              if (i > 0) {
                out << ", ";
              }
              out << formatTypeTag(module, payload.explicitTypeArgs[i]);
            }
            out << ">";
          }
          out << "(";
          for (size_t i = 0; i < payload.args.size(); ++i) {
            if (i > 0) {
              out << ", ";
            }
            if (i < payload.argNames.size() && payload.argNames[i] != InvalidSymbolId) {
              out << "[" << module.resolveSymbol(payload.argNames[i]) << "] ";
            }
            printExpr(out, module, payload.args[i], depth);
          }
          out << ")";
        } else if constexpr (std::is_same_v<T, HirBuiltinCallExpr>) {
          out << "builtin." << builtinCategoryName(payload.category) << " "
              << module.resolveSymbol(payload.builtinNameId);
          if (!payload.explicitTypeArgs.empty()) {
            out << "<";
            for (size_t i = 0; i < payload.explicitTypeArgs.size(); ++i) {
              if (i > 0) {
                out << ", ";
              }
              out << formatTypeTag(module, payload.explicitTypeArgs[i]);
            }
            out << ">";
          }
          out << "(";
          for (size_t i = 0; i < payload.args.size(); ++i) {
            if (i > 0) {
              out << ", ";
            }
            if (i < payload.argNames.size() && payload.argNames[i] != InvalidSymbolId) {
              out << "[" << module.resolveSymbol(payload.argNames[i]) << "] ";
            }
            printExpr(out, module, payload.args[i], depth);
          }
          out << ")";
        } else if constexpr (std::is_same_v<T, HirBlockExpr>) {
          out << "block {";
          if (!payload.stmts.empty() || payload.valueExpr != InvalidHirExprId) {
            out << "\n";
            for (HirStmtId sub : payload.stmts) {
              printStmt(out, module, sub, depth + 1);
            }
            if (payload.valueExpr != InvalidHirExprId) {
              indent(out, depth + 1);
              out << "value ";
              printExpr(out, module, payload.valueExpr, depth + 1);
              out << "\n";
            }
            indent(out, depth);
          }
          out << "}";
        } else if constexpr (std::is_same_v<T, HirIfExpr>) {
          out << "if ";
          printExpr(out, module, payload.condition, depth);
          out << " then ";
          printExpr(out, module, payload.thenExpr, depth);
          if (payload.elseExpr != InvalidHirExprId) {
            out << " else ";
            printExpr(out, module, payload.elseExpr, depth);
          }
        } else if constexpr (std::is_same_v<T, HirMatchExpr>) {
          out << "match ";
          printExpr(out, module, payload.scrutinee, depth);
          out << " {";
          for (const HirMatchCase &c : payload.cases) {
            out << "\n";
            indent(out, depth + 1);
            if (c.isElse) {
              out << "else => ";
            } else {
              out << "case ";
              printExpr(out, module, c.pattern, depth + 1);
              out << " => ";
            }
            printExpr(out, module, c.body, depth + 1);
          }
          out << "\n";
          indent(out, depth);
          out << "}";
        } else if constexpr (std::is_same_v<T, HirPickExpr>) {
          out << "pick @" << payload.sumDefId << " ";
          printExpr(out, module, payload.scrutinee, depth);
          out << " {";
          for (const HirPickArm &arm : payload.arms) {
            out << "\n";
            indent(out, depth + 1);
            out << "variant#" << arm.variantIndex << " " << module.resolveSymbol(arm.variantNameId);
            if (arm.payloadLocalId != InvalidLocalId) {
              out << "($" << arm.payloadLocalId << ")";
            }
            out << " => ";
            printExpr(out, module, arm.body, depth + 1);
          }
          out << "\n";
          indent(out, depth);
          out << "}";
        } else if constexpr (std::is_same_v<T, HirLambdaExpr>) {
          out << "lambda(";
          for (size_t i = 0; i < payload.paramLocalIds.size(); ++i) {
            if (i > 0) {
              out << ", ";
            }
            out << "$" << payload.paramLocalIds[i];
          }
          out << ") -> " << formatTypeTag(module, payload.resultTypeId) << " {";
          if (!payload.initCaptureStmts.empty() || !payload.bodyStmts.empty() ||
              payload.valueExpr != InvalidHirExprId) {
            out << "\n";
            for (HirStmtId sub : payload.initCaptureStmts) {
              printStmt(out, module, sub, depth + 1);
            }
            for (HirStmtId sub : payload.bodyStmts) {
              printStmt(out, module, sub, depth + 1);
            }
            if (payload.valueExpr != InvalidHirExprId) {
              indent(out, depth + 1);
              out << "value ";
              printExpr(out, module, payload.valueExpr, depth + 1);
              out << "\n";
            }
            indent(out, depth);
          }
          out << "}";
        }
      },
      expr->payload);
  if (!expr->callTargets.empty()) {
    printCallTargets(out, module, expr->callTargets);
  }
  out << ")";
}

void printStmt(std::ostringstream &out, const HirModule &module, HirStmtId stmtId, int depth) {
  const HirStmt *stmt = module.findStmt(stmtId);
  indent(out, depth);
  if (stmt == nullptr) {
    out << "<invalid-stmt#" << stmtId << ">\n";
    return;
  }
  std::visit(
      [&](const auto &payload) {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, HirBindingStmt>) {
          out << "let $" << payload.localId << " = (";
          for (size_t i = 0; i < payload.initArgs.size(); ++i) {
            if (i > 0) {
              out << ", ";
            }
            printExpr(out, module, payload.initArgs[i], depth);
          }
          out << ")\n";
        } else if constexpr (std::is_same_v<T, HirExprStmt>) {
          out << "expr ";
          printExpr(out, module, payload.expr, depth);
          out << "\n";
        } else if constexpr (std::is_same_v<T, HirReturnStmt>) {
          out << "return";
          if (payload.value != InvalidHirExprId) {
            out << " ";
            printExpr(out, module, payload.value, depth);
          }
          out << "\n";
        } else if constexpr (std::is_same_v<T, HirBlockStmt>) {
          out << "block {\n";
          for (HirStmtId sub : payload.stmts) {
            printStmt(out, module, sub, depth + 1);
          }
          indent(out, depth);
          out << "}\n";
        } else if constexpr (std::is_same_v<T, HirIfStmt>) {
          out << "if ";
          printExpr(out, module, payload.condition, depth);
          out << " {\n";
          for (HirStmtId sub : payload.thenStmts) {
            printStmt(out, module, sub, depth + 1);
          }
          indent(out, depth);
          out << "}";
          if (!payload.elseStmts.empty()) {
            out << " else {\n";
            for (HirStmtId sub : payload.elseStmts) {
              printStmt(out, module, sub, depth + 1);
            }
            indent(out, depth);
            out << "}";
          }
          out << "\n";
        } else if constexpr (std::is_same_v<T, HirLoopStmt>) {
          const char *kindName = "loop";
          if (payload.kind == HirLoopKind::While) {
            kindName = "while";
          } else if (payload.kind == HirLoopKind::For) {
            kindName = "for";
          } else if (payload.kind == HirLoopKind::Repeat) {
            kindName = "repeat";
          }
          out << kindName << " ";
          printExpr(out, module, payload.conditionOrCount, depth);
          out << " {\n";
          if (payload.initStmt != InvalidHirStmtId) {
            printStmt(out, module, payload.initStmt, depth + 1);
          }
          if (payload.conditionBindingStmt != InvalidHirStmtId) {
            printStmt(out, module, payload.conditionBindingStmt, depth + 1);
          }
          for (HirStmtId sub : payload.bodyStmts) {
            printStmt(out, module, sub, depth + 1);
          }
          if (payload.stepStmt != InvalidHirStmtId) {
            printStmt(out, module, payload.stepStmt, depth + 1);
          }
          indent(out, depth);
          out << "}\n";
        } else if constexpr (std::is_same_v<T, HirMatchStmt>) {
          out << "match ";
          printExpr(out, module, payload.scrutinee, depth);
          out << "\n";
        } else if constexpr (std::is_same_v<T, HirPickStmt>) {
          out << "pick @" << payload.sumDefId << " ";
          printExpr(out, module, payload.scrutinee, depth);
          out << "\n";
        }
      },
      stmt->payload);
  if (!stmt->callTargets.empty()) {
    indent(out, depth);
    out << "  targets:";
    printCallTargets(out, module, stmt->callTargets);
    out << "\n";
  }
}

} // namespace

std::string formatHirModule(const HirModule &module) {
  std::ostringstream out;
  out << "hir_module {\n";
  out << "  entry_path=" << quoteStr(module.resolveSymbol(module.entryPathId)) << " entry_def=@"
      << module.entryDefId << "\n";
  out << "  symbols=" << module.symbols.size() << " types=" << module.types.size()
      << " structs=" << module.structs.size() << " functions=" << module.functions.size()
      << " executions=" << module.executions.size() << " stmts=" << module.stmts.size()
      << " exprs=" << module.exprs.size() << "\n";

  for (const HirStruct &st : module.structs) {
    out << "  " << structCategoryName(st.category) << " @" << st.id << " "
        << quoteStr(module.resolveSymbol(st.fullPathId))
        << " type=" << formatTypeTag(module, st.selfTypeId);
    if (st.isPublic) {
      out << " [public]";
    }
    out << " {\n";
    for (const HirLocalDecl &loc : st.fieldInitLocals) {
      out << "    init_local $" << loc.localId << " " << module.resolveSymbol(loc.nameId) << ": "
          << formatTypeTag(module, loc.typeId) << "\n";
    }
    for (const HirStructField &f : st.fields) {
      out << "    field[" << f.fieldIndex << "] " << module.resolveSymbol(f.nameId) << " : "
          << formatTypeTag(module, f.typeId);
      if (f.isStatic) {
        out << " static";
      }
      if (f.isMutable) {
        out << " mut";
      }
      out << "\n";
    }
    for (const HirEnumEntry &e : st.enumEntries) {
      out << "    enum[" << e.index << "] " << module.resolveSymbol(e.nameId) << " = "
          << (e.isUnsigned ? static_cast<int64_t>(e.unsignedValue) : e.signedValue) << "\n";
    }
    for (const HirSumVariant &v : st.sumVariants) {
      out << "    variant[" << v.variantIndex << "] " << module.resolveSymbol(v.nameId);
      if (v.hasPayload) {
        out << "(" << formatTypeTag(module, v.payloadTypeId) << ")";
      }
      out << "\n";
    }
    out << "  }\n";
  }

  for (const HirFunction &fn : module.functions) {
    out << "  fn @" << fn.id << " " << quoteStr(module.resolveSymbol(fn.fullPathId)) << "(";
    for (size_t i = 0; i < fn.paramLocalIds.size(); ++i) {
      if (i > 0) {
        out << ", ";
      }
      const HirLocalDecl *p = fn.findLocal(fn.paramLocalIds[i]);
      if (p != nullptr) {
        out << "$" << p->localId << " " << module.resolveSymbol(p->nameId) << ": "
            << formatTypeTag(module, p->typeId);
      }
    }
    out << ") -> " << formatTypeTag(module, fn.returnTypeId);
    if (fn.ownerStructDefId != InvalidDefId) {
      out << " owner=@" << fn.ownerStructDefId;
    }
    if (!fn.activeEffectIds.empty()) {
      out << " effects(";
      for (size_t i = 0; i < fn.activeEffectIds.size(); ++i) {
        if (i > 0) {
          out << ", ";
        }
        out << module.resolveSymbol(fn.activeEffectIds[i]);
      }
      out << ")";
    }
    out << " {\n";
    for (const HirLocalDecl &loc : fn.locals) {
      if (!loc.isParam) {
        out << "    decl $" << loc.localId << " " << module.resolveSymbol(loc.nameId) << ": "
            << formatTypeTag(module, loc.typeId) << (loc.isMutable ? " mut" : "") << "\n";
      }
    }
    for (HirStmtId stmtId : fn.bodyStmts) {
      printStmt(out, module, stmtId, 2);
    }
    if (fn.returnExpr != InvalidHirExprId) {
      out << "    return_expr ";
      printExpr(out, module, fn.returnExpr, 2);
      out << "\n";
    }
    out << "  }\n";
  }

  if (!module.unplacedCallTargets.empty()) {
    std::vector<uint64_t> nodeIds;
    nodeIds.reserve(module.unplacedCallTargets.size());
    for (const auto &entry : module.unplacedCallTargets) {
      nodeIds.push_back(entry.first);
    }
    std::sort(nodeIds.begin(), nodeIds.end());
    for (const uint64_t nodeId : nodeIds) {
      out << "  unplaced_targets node#" << nodeId;
      printCallTargets(out, module, module.unplacedCallTargets.at(nodeId));
      out << "\n";
    }
  }

  for (const HirExecution &exec : module.executions) {
    out << "  exec @" << exec.id << " " << quoteStr(module.resolveSymbol(exec.fullPathId))
        << " target=@" << exec.targetDefId << "(";
    for (size_t i = 0; i < exec.arguments.size(); ++i) {
      if (i > 0) {
        out << ", ";
      }
      printExpr(out, module, exec.arguments[i], 1);
    }
    out << ")";
    if (!exec.bodyStmts.empty()) {
      out << " {\n";
      for (HirStmtId stmtId : exec.bodyStmts) {
        printStmt(out, module, stmtId, 2);
      }
      out << "  }";
    }
    out << "\n";
  }

  out << "}\n";
  return out.str();
}

} // namespace primec
