#include "OperatorHelperPrediction.h"

#include "primec/support/OperatorRewriteTargets.h"

#include <algorithm>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace primec {

namespace {

// The path of a math type spelled `Vec2` or `/std/math/Vec2`, empty for any other spelling.
std::string mathTypePath(std::string_view spelling) {
  constexpr std::string_view Namespace = "/std/math/";
  std::string_view leaf = spelling;
  if (leaf.substr(0, Namespace.size()) == Namespace) {
    leaf.remove_prefix(Namespace.size());
  }
  for (const std::string_view known : {"Vec2", "Vec3", "Vec4", "Mat2", "Mat3", "Mat4", "Quat"}) {
    if (leaf == known) {
      return std::string(Namespace) + std::string(known);
    }
  }
  return {};
}

bool isMathTypePath(const std::string &path) {
  return !path.empty() && mathTypePath(path) == path;
}

bool isVectorPath(const std::string &path) {
  return path.rfind("/std/math/Vec", 0) == 0;
}

// What the program declares about the types of its own names: the structs, the math type each of their fields
// holds and the math type each definition returns. A spelling is followed from the namespace it is written in.
class DeclaredTypes {
public:
  explicit DeclaredTypes(const Program &program) {
    for (const Definition &definition : program.definitions) {
      if (isStruct(definition)) {
        structs_.insert(definition.fullPath);
      }
    }
    for (const Definition &definition : program.definitions) {
      if (structs_.count(definition.fullPath) != 0) {
        std::unordered_map<std::string, std::string> &fields = fields_[definition.fullPath];
        for (const Expr &statement : definition.statements) {
          if (statement.isBinding) {
            const std::string type = bindingDeclaredType(statement, definition.namespacePrefix);
            if (!type.empty()) {
              fields[statement.name()] = type;
            }
          }
        }
        continue;
      }
      const std::string type = declaredReturnType(definition);
      if (!type.empty()) {
        returns_[definition.fullPath] = type;
      }
    }
  }

  // The math type or program struct a spelling names from `namespacePrefix`, empty for any other spelling.
  std::string resolve(std::string_view spelling, const std::string &namespacePrefix) const {
    std::string math = mathTypePath(spelling);
    if (!math.empty()) {
      return math;
    }
    if (spelling.empty()) {
      return {};
    }
    if (spelling.front() == '/') {
      return structs_.count(std::string(spelling)) != 0 ? std::string(spelling) : std::string();
    }
    std::string prefix = namespacePrefix;
    while (true) {
      const std::string candidate = prefix + "/" + std::string(spelling);
      if (structs_.count(candidate) != 0) {
        return candidate;
      }
      if (prefix.empty()) {
        return {};
      }
      const std::size_t cut = prefix.find_last_of('/');
      prefix = cut == std::string::npos ? std::string() : prefix.substr(0, cut);
    }
  }

  // The type a binding or parameter declares (`Vec2`, `Reference<Body>`), empty when it declares none.
  std::string bindingDeclaredType(const Expr &binding, const std::string &namespacePrefix) const {
    for (const Transform &transform : binding.transforms()) {
      std::string path = resolve(transform.name, namespacePrefix);
      if (path.empty() && transform.templateArgs.size() == 1 &&
          (transform.name == "Reference" || transform.name == "Pointer")) {
        path = resolve(transform.templateArgs.front(), namespacePrefix);
      }
      if (!path.empty()) {
        return path;
      }
    }
    return {};
  }

  // The type a call of `name` yields from `namespacePrefix`: what a definition declares with `return<T>`, or the
  // type a constructor names.
  std::string callResult(const std::string &name, const std::string &namespacePrefix) const {
    for (const std::string &path : callPaths(name, namespacePrefix)) {
      const auto found = returns_.find(path);
      if (found != returns_.end()) {
        return found->second;
      }
    }
    return resolve(name, namespacePrefix);
  }

  // The type a method of a math or struct receiver type returns, when the program defines the method.
  std::string methodResult(const std::string &receiverType, const std::string &method) const {
    const auto found = returns_.find(receiverType + "/" + method);
    return found == returns_.end() ? std::string() : found->second;
  }

  // The type of a field of a program struct.
  std::string fieldType(const std::string &structPath, const std::string &field) const {
    const auto fields = fields_.find(structPath);
    if (fields == fields_.end()) {
      return {};
    }
    const auto found = fields->second.find(field);
    return found == fields->second.end() ? std::string() : found->second;
  }

private:
  static bool isStruct(const Definition &definition) {
    return std::any_of(definition.transforms.begin(),
                       definition.transforms.end(),
                       [](const Transform &transform) { return transform.name == "struct"; });
  }

  static std::vector<std::string> callPaths(const std::string &name,
                                            const std::string &namespacePrefix) {
    if (name.empty()) {
      return {};
    }
    if (name.front() == '/') {
      return {name};
    }
    std::vector<std::string> paths;
    std::string prefix = namespacePrefix;
    while (true) {
      paths.push_back(prefix + "/" + name);
      if (prefix.empty()) {
        return paths;
      }
      const std::size_t cut = prefix.find_last_of('/');
      prefix = cut == std::string::npos ? std::string() : prefix.substr(0, cut);
    }
  }

  // The type of `return<T>` of a definition that is not a template, empty for any other return.
  std::string declaredReturnType(const Definition &definition) const {
    if (!definition.templateArgs.empty()) {
      return {};
    }
    for (const Transform &transform : definition.transforms) {
      if (transform.name == "return" && transform.templateArgs.size() == 1) {
        return resolve(transform.templateArgs.front(), definition.namespacePrefix);
      }
    }
    return {};
  }

  std::unordered_set<std::string> structs_;
  std::unordered_map<std::string, std::unordered_map<std::string, std::string>> fields_;
  std::unordered_map<std::string, std::string> returns_;
};

class OperatorSiteScanner {
public:
  explicit OperatorSiteScanner(const Program &program) : declared_(program) {
  }

  std::vector<std::string> scan(const Program &program) {
    for (const Definition &definition : program.definitions) {
      locals_.clear();
      namespace_ = definition.namespacePrefix;
      for (const Expr &parameter : definition.parameters) {
        bindLocal(parameter);
      }
      for (const Expr &statement : definition.statements) {
        visit(statement);
      }
      if (definition.returnExpr.has_value()) {
        visit(*definition.returnExpr);
      }
    }
    std::sort(demand_.begin(), demand_.end());
    demand_.erase(std::unique(demand_.begin(), demand_.end()), demand_.end());
    return std::move(demand_);
  }

private:
  // The type of a binding or parameter: its declared type (`Vec2`, `Reference<Vec2>`, a struct of the program)
  // or, when it declares none, the type of its initializer.
  std::string bindingType(const Expr &binding) {
    std::string path = declared_.bindingDeclaredType(binding, namespace_);
    if (!path.empty()) {
      return path;
    }
    return binding.args().size() == 1 ? typeOf(binding.args().front()) : std::string();
  }

  void bindLocal(const Expr &binding) {
    std::string path = bindingType(binding);
    if (!path.empty()) {
      locals_[binding.name()] = std::move(path);
    }
  }

  static std::string operatorName(const Expr &expr) {
    std::string_view name = expr.name();
    if (!name.empty() && name.front() == '/') {
      name.remove_prefix(1);
    }
    return std::string(name);
  }

  static bool isOperatorCall(const Expr &expr) {
    if (expr.kind() != Expr::Kind::Call || expr.args().size() != 2 || expr.isBinding ||
        expr.isMethodCall || expr.isFieldAccess || expr.isBraceConstructor) {
      return false;
    }
    const std::string name = operatorName(expr);
    return name == "plus" || name == "minus" || name == "multiply" || name == "divide";
  }

  // The type an expression evaluates to when it is a math type or a struct of the program, empty for a scalar or
  // for a shape this scan does not follow.
  std::string typeOf(const Expr &expr) {
    if (expr.kind() == Expr::Kind::Name) {
      const auto found = locals_.find(expr.name());
      return found == locals_.end() ? std::string() : found->second;
    }
    if (expr.kind() != Expr::Kind::Call || expr.isBinding) {
      return {};
    }
    if (expr.isFieldAccess) {
      return expr.args().size() == 1 ? declared_.fieldType(typeOf(expr.args().front()), expr.name())
                                     : std::string();
    }
    if (expr.isMethodCall) {
      return expr.args().empty() ? std::string()
                                 : declared_.methodResult(typeOf(expr.args().front()), expr.name());
    }
    if (isOperatorCall(expr)) {
      const std::string left = typeOf(expr.args()[0]);
      const std::string right = typeOf(expr.args()[1]);
      if (!isMathTypePath(left) && !isMathTypePath(right)) {
        return {};
      }
      const std::string name = operatorName(expr);
      if (!isMathTypePath(left)) {
        return name == "multiply" ? right : std::string();
      }
      if (!isMathTypePath(right) || left == right) {
        return left;
      }
      // A matrix on a vector gives the vector, a quaternion on a vector the vector.
      return isVectorPath(right) ? right : left;
    }
    return declared_.callResult(
        expr.name(), expr.namespacePrefix().empty() ? namespace_ : expr.namespacePrefix());
  }

  // The math type of an operand: a struct of the program is not one.
  std::string mathTypeOf(const Expr &expr) {
    std::string path = typeOf(expr);
    return isMathTypePath(path) ? path : std::string();
  }

  void visit(const Expr &expr) {
    if (expr.isBinding) {
      for (const Expr &arg : expr.args()) {
        visit(arg);
      }
      bindLocal(expr);
    } else {
      if (isOperatorCall(expr)) {
        const std::string helper = primec::operatorRewriteTargetPath(
            operatorName(expr), mathTypeOf(expr.args()[0]), mathTypeOf(expr.args()[1]));
        if (!helper.empty()) {
          demand_.push_back(helper);
        }
      }
      for (const Expr &arg : expr.args()) {
        visit(arg);
      }
    }
    for (const Expr &body : expr.bodyArguments()) {
      visit(body);
    }
  }

  DeclaredTypes declared_;
  std::string namespace_;
  std::unordered_map<std::string, std::string> locals_;
  std::vector<std::string> demand_;
};

} // namespace

std::vector<std::string> predictOperatorRewriteDemand(const Program &program) {
  return OperatorSiteScanner(program).scan(program);
}

} // namespace primec
