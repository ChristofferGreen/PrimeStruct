#include "primec/ast/AstPrinter.h"
#include "primec/support/CallNames.h"

#include <cstdint>
#include <sstream>

namespace primec {

namespace {
void indent(std::ostringstream &out, int depth) {
  for (int i = 0; i < depth; ++i) {
    out << "  ";
  }
}

void printTransforms(std::ostringstream &out, const std::vector<Transform> &transforms);

bool isReturnCall(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call || expr.name().empty()) {
    return false;
  }
  return isSingleSegmentName(expr.name(), call_names::Return);
}

// `resolved` prints a call through the path the validator resolved it to (`x.get()` as `/S/get(x)`), which is the
// text the definition hashes are taken from; without it a call is printed as written.
void printExpr(std::ostringstream &out, const Expr &expr, bool resolved) {
  if (expr.isSpread) {
    out << "[spread] ";
  }
  switch (expr.kind()) {
  case Expr::Kind::Literal:
    if (!expr.isUnsigned && expr.intWidth == 32) {
      out << static_cast<int64_t>(expr.literalValue());
    } else {
      if (expr.isUnsigned) {
        out << expr.literalValue();
        out << (expr.intWidth == 64 ? "u64" : "u8");
      } else {
        out << static_cast<int64_t>(expr.literalValue());
        out << (expr.intWidth == 64 ? "i64" : "i32");
      }
    }
    break;
  case Expr::Kind::BoolLiteral:
    out << (expr.boolValue ? "true" : "false");
    break;
  case Expr::Kind::FloatLiteral:
    out << expr.floatValue() << (expr.floatWidth == 64 ? "f64" : "f32");
    break;
  case Expr::Kind::StringLiteral:
    out << expr.stringValue();
    break;
  case Expr::Kind::Name:
    if (!expr.transforms().empty()) {
      printTransforms(out, expr.transforms());
    }
    out << expr.name();
    break;
  case Expr::Kind::Call: {
    const bool useResolved =
        resolved && !expr.resolvedCallPath().empty() && !expr.isBinding && !expr.isFieldAccess;
    if (expr.isMethodCall && !expr.args().empty() && !useResolved) {
      printExpr(out, expr.args().front(), resolved);
      out << "." << expr.name();
      if (expr.isFieldAccess) {
        break;
      }
      if (!expr.templateArgs().empty()) {
        out << "<";
        for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
          if (i > 0) {
            out << ", ";
          }
          out << expr.templateArgs()[i];
        }
        out << ">";
      }
      out << "(";
      for (size_t i = 1; i < expr.args().size(); ++i) {
        if (i > 1) {
          out << ", ";
        }
        if (i < expr.argNames().size() && expr.argNames()[i].has_value()) {
          out << "[" << *expr.argNames()[i] << "] ";
        }
        printExpr(out, expr.args()[i], resolved);
      }
      out << ")";
    } else {
      if (!expr.transforms().empty()) {
        printTransforms(out, expr.transforms());
      }
      out << (useResolved ? expr.resolvedCallPath() : expr.name());
      if (!useResolved && !expr.templateArgs().empty()) {
        out << "<";
        for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
          if (i > 0) {
            out << ", ";
          }
          out << expr.templateArgs()[i];
        }
        out << ">";
      }
      const bool useBraces = expr.isBinding;
      out << (useBraces ? "{" : "(");
      for (size_t i = 0; i < expr.args().size(); ++i) {
        if (i > 0) {
          out << ", ";
        }
        if (i < expr.argNames().size() && expr.argNames()[i].has_value()) {
          out << "[" << *expr.argNames()[i] << "] ";
        }
        printExpr(out, expr.args()[i], resolved);
      }
      out << (useBraces ? "}" : ")");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      out << " { ";
      for (size_t i = 0; i < expr.bodyArguments().size(); ++i) {
        if (i > 0) {
          out << ", ";
        }
        printExpr(out, expr.bodyArguments()[i], resolved);
      }
      out << " }";
    }
    break;
  }
  }
}

void printTransforms(std::ostringstream &out, const std::vector<Transform> &transforms) {
  if (transforms.empty()) {
    return;
  }
  out << "[";
  for (size_t i = 0; i < transforms.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << transforms[i].name;
    if (!transforms[i].templateArgs.empty()) {
      out << "<";
      for (size_t t = 0; t < transforms[i].templateArgs.size(); ++t) {
        if (t > 0) {
          out << ", ";
        }
        out << transforms[i].templateArgs[t];
      }
      out << ">";
    }
    if (transforms[i].isPackExpansion) {
      out << "...";
    }
    if (transforms[i].name == "effects" && transforms[i].templateArgs.empty() &&
        transforms[i].arguments.empty()) {
      out << "(none)";
    }
    if (!transforms[i].arguments.empty()) {
      out << "(";
      for (size_t argIndex = 0; argIndex < transforms[i].arguments.size(); ++argIndex) {
        if (argIndex > 0) {
          out << ", ";
        }
        out << transforms[i].arguments[argIndex];
      }
      out << ")";
    }
  }
  out << "] ";
}

bool isTemplateArgPack(const std::vector<bool> &templateArgIsPack, size_t index) {
  return index < templateArgIsPack.size() && templateArgIsPack[index];
}

void printTemplateArgs(std::ostringstream &out,
                       const std::vector<std::string> &args,
                       const std::vector<bool> &templateArgIsPack = {}) {
  if (args.empty()) {
    return;
  }
  out << "<";
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << args[i];
    if (isTemplateArgPack(templateArgIsPack, i)) {
      out << "...";
    }
  }
  out << ">";
}

void printParameter(std::ostringstream &out, const Expr &param, bool resolved) {
  printTransforms(out, param.transforms());
  out << param.name();
  if (!param.args().empty()) {
    out << "(";
    for (size_t i = 0; i < param.args().size(); ++i) {
      if (i > 0) {
        out << ", ";
      }
      printExpr(out, param.args()[i], resolved);
    }
    out << ")";
  }
}

void printDefinitionHead(std::ostringstream &out,
                         const Definition &def,
                         const std::vector<Transform> &transforms,
                         bool resolved) {
  printTransforms(out, transforms);
  // The hash text leaves the name out: it says what the definition is, and two definitions that differ only in their
  // name are the same.
  if (!resolved) {
    out << def.fullPath;
  }
  printTemplateArgs(out, def.templateArgs, def.templateArgIsPack);
  out << "(";
  for (size_t i = 0; i < def.parameters.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    printParameter(out, def.parameters[i], resolved);
  }
  out << ")";
}

void printStatement(std::ostringstream &out, const Expr &stmt, bool resolved) {
  if (isReturnCall(stmt)) {
    out << "return";
    if (!stmt.args().empty()) {
      out << " ";
      printExpr(out, stmt.args().front(), resolved);
    }
  } else {
    printExpr(out, stmt, resolved);
  }
}

void printDefinition(std::ostringstream &out, const Definition &def, int depth) {
  indent(out, depth);
  printDefinitionHead(out, def, def.transforms, false);
  out << " {\n";
  for (const auto &stmt : def.statements) {
    indent(out, depth + 1);
    printStatement(out, stmt, false);
    out << "\n";
  }
  indent(out, depth);
  out << "}\n";
}

void printExecution(std::ostringstream &out, const Execution &exec, int depth) {
  indent(out, depth);
  printTransforms(out, exec.transforms);
  out << exec.fullPath;
  printTemplateArgs(out, exec.templateArgs, exec.templateArgIsPack);
  out << "(";
  for (size_t i = 0; i < exec.arguments.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    if (i < exec.argumentNames.size() && exec.argumentNames[i].has_value()) {
      out << "[" << *exec.argumentNames[i] << "] ";
    }
    printExpr(out, exec.arguments[i], false);
  }
  out << ")";
  if (exec.hasBodyArguments || !exec.bodyArguments.empty()) {
    if (exec.bodyArguments.empty()) {
      out << " { }";
    } else {
      out << " { ";
      for (size_t i = 0; i < exec.bodyArguments.size(); ++i) {
        if (i > 0) {
          out << ", ";
        }
        printExpr(out, exec.bodyArguments[i], false);
      }
      out << " }";
    }
  }
  out << "\n";
}
} // namespace

std::string AstPrinter::printDefinitionSignature(const Definition &definition) const {
  // The summary text documents a definition and is not part of what it is.
  std::vector<Transform> transforms;
  for (const Transform &transform : definition.transforms) {
    if (transform.name != "summary") {
      transforms.push_back(transform);
    }
  }
  std::ostringstream out;
  printDefinitionHead(out, definition, transforms, true);
  return out.str();
}

std::string AstPrinter::printDefinitionBody(const Definition &definition) const {
  std::ostringstream out;
  for (const auto &stmt : definition.statements) {
    printStatement(out, stmt, true);
    out << "\n";
  }
  return out.str();
}

std::string AstPrinter::print(const Program &program) const {
  std::ostringstream out;
  out << "ast {\n";
  for (const auto &def : program.definitions) {
    printDefinition(out, def, 1);
  }
  for (const auto &exec : program.executions) {
    printExecution(out, exec, 1);
  }
  out << "}\n";
  return out.str();
}

} // namespace primec
