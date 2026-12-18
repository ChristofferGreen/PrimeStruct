#include "rewrites/SemanticsValidateLambdaClosures.h"
#include "rewrites/SemanticsLambdaNameCollection.h"

#include "definitions/SemanticsFunctionRoutines.h"
#include "rewrites/SemanticsValidateFunctionForwarders.h"
#include "rewrites/SemanticsValidateFunctionTypeRewrite.h"

#include "helpers/SemanticsHelpers.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace primec::semantics {

namespace {

using NameSet = std::set<std::string>;

enum class CaptureKind { Value, Move, Ref, Init };

struct Capture {
  std::string name;
  CaptureKind kind = CaptureKind::Value;
  bool isMutable = false;
  std::optional<Expr> initializer;
};

std::vector<std::string> splitCaptureTokens(const std::string &text) {
  std::vector<std::string> tokens;
  std::string current;
  for (char ch : text) {
    if (ch == ' ' || ch == '\t') {
      if (!current.empty()) {
        tokens.push_back(std::move(current));
        current.clear();
      }
      continue;
    }
    current.push_back(ch);
  }
  if (!current.empty()) {
    tokens.push_back(std::move(current));
  }
  return tokens;
}

Transform namedTransform(std::string name) {
  Transform transform;
  transform.name = std::move(name);
  return transform;
}

Expr nameExpr(const std::string &name, const Expr &origin) {
  Expr out;
  out.setKind(Expr::Kind::Name);
  out.setName(name);
  out.setNamespacePrefix(origin.namespacePrefix());
  out.sourceLine = origin.sourceLine;
  out.sourceColumn = origin.sourceColumn;
  return out;
}

Expr thisFieldAccess(const std::string &field, const Expr &origin) {
  Expr access;
  access.setKind(Expr::Kind::Call);
  access.setName(field);
  access.setSourceName(field);
  access.setNamespacePrefix(origin.namespacePrefix());
  access.isMethodCall = true;
  access.sourceIsMethodCall = true;
  access.isFieldAccess = true;
  access.sourceLine = origin.sourceLine;
  access.sourceColumn = origin.sourceColumn;
  access.mutableArgs().push_back(nameExpr("this", origin));
  access.mutableArgNames().push_back(std::nullopt);
  return access;
}

bool isResultHelperCall(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  if (expr.name() == "Result.map" || expr.name() == "Result.and_then" ||
      expr.name() == "Result.map2" || expr.name() == "/Result/map" ||
      expr.name() == "/Result/and_then" || expr.name() == "/Result/map2") {
    return true;
  }
  if (expr.isMethodCall && !expr.args().empty() && expr.args().front().kind() == Expr::Kind::Name &&
      expr.args().front().name() == "Result") {
    return expr.name() == "map" || expr.name() == "and_then" || expr.name() == "map2";
  }
  return false;
}

class LambdaClosureRewriter {
public:
  LambdaClosureRewriter(Program &program, std::string &error) : program_(program), error_(error) {
    for (const Definition &def : program.definitions) {
      for (const Transform &transform : def.transforms) {
        if (transform.name == "sum") {
          break;
        }
        if (isStructTransformName(transform.name)) {
          structPaths_.insert(def.fullPath);
          structTemplateParams_[def.fullPath] = def.templateArgs;
          break;
        }
      }
      if (def.fullPath.find(LambdaClosureStructPrefix) != std::string::npos) {
        ++counter_;
      }
    }
  }

  bool rewriteFunctionValues() {
    for (const Definition &def : program_.definitions) {
      if (def.fullPath == "/Function") {
        return true;  // a user type named Function
      }
      if (def.isGeneratedFunctionCall ||
          (def.fullPath.rfind("/__Function", 0) == 0 && def.name == "call" &&
           std::any_of(def.transforms.begin(), def.transforms.end(), [](const Transform &t) {
             return t.name == "imported";
           }))) {
        // Already rewritten, or the box of a library's interface: a closure converted to it still needs the helper
        // that moves it into the heap block, and the box's `Copy` and `Destroy` the two declarations.
        const bool hasHelper = std::any_of(program_.definitions.begin(), program_.definitions.end(),
                                           [](const Definition &candidate) {
                                             return candidate.fullPath.rfind("/__fn_box", 0) == 0;
                                           });
        if (hasHelper) {
          return true;
        }
        const size_t generatedStart = generated_.size();
        if (!parseGeneratedDefinitions(
                functionBoxText() + functionSharedCallDeclarationsText(), generated_, error_)) {
          return false;
        }
        for (size_t i = generatedStart; i < generated_.size(); ++i) {
          if (generated_[i].fullPath == "/__fn_box") {
            generated_[i].isGeneratedFunctionBox = true;
          }
        }
        return true;
      }
    }
    std::set<size_t> arities;
    for (Definition &def : program_.definitions) {
      for (Transform &transform : def.transforms) {
        rewriteFunctionTransform(transform, arities);
      }
      for (Expr &param : def.parameters) {
        if (!rewriteFunctionTypes(param, arities, error_)) {
          return false;
        }
      }
      for (Expr &stmt : def.statements) {
        if (!rewriteFunctionTypes(stmt, arities, error_)) {
          return false;
        }
      }
      if (def.returnExpr.has_value() && !rewriteFunctionTypes(*def.returnExpr, arities, error_)) {
        return false;
      }
    }
    for (Execution &exec : program_.executions) {
      for (Expr &arg : exec.arguments) {
        if (!rewriteFunctionTypes(arg, arities, error_)) {
          return false;
        }
      }
      for (Expr &arg : exec.bodyArguments) {
        if (!rewriteFunctionTypes(arg, arities, error_)) {
          return false;
        }
      }
    }
    if (arities.empty()) {
      return true;
    }
    std::string text = functionBoxText() + functionSharedCallDeclarationsText();
    for (size_t arity : arities) {
      text += functionShellText(arity);
    }
    const size_t generatedStart = generated_.size();
    if (!parseGeneratedDefinitions(text, generated_, error_)) {
      return false;
    }
    for (size_t i = generatedStart; i < generated_.size(); ++i) {
      if (generated_[i].fullPath == "/__fn_box") {
        generated_[i].isGeneratedFunctionBox = true;
      } else if (generated_[i].fullPath.rfind("/__Function", 0) == 0 &&
                 generated_[i].name == "call") {
        generated_[i].isGeneratedFunctionCall = true;
      }
    }
    return true;
  }

  bool run() {
    if (!rewriteFunctionValues()) {
      return false;
    }
    generateFunctionForwarders(program_, structPaths_, generated_);
    for (const Definition &def : program_.definitions) {
      for (const Transform &transform : def.transforms) {
        if (transform.name == "extern") {
          externLeaves_.insert(def.name);
          externPaths_.insert(def.fullPath);
        }
      }
      definedPaths_.insert(def.fullPath);
    }
    const size_t originalCount = program_.definitions.size();
    for (size_t index = 0; index < originalCount; ++index) {
      // Copy out: generated definitions are appended to program_.definitions while this one is rewritten.
      Definition def = std::move(program_.definitions[index]);
      const bool ok = rewriteDefinition(def);
      program_.definitions[index] = std::move(def);
      if (!ok) {
        return false;
      }
    }
    for (Definition &generated : generated_) {
      program_.definitions.push_back(std::move(generated));
    }
    return true;
  }

private:
  static bool hasMutTransform(const Expr &binding) {
    for (const Transform &transform : binding.transforms()) {
      if (transform.name == "mut") {
        return true;
      }
    }
    return false;
  }

  void collectMutableNames(const Expr &expr) {
    if (expr.isBinding && hasMutTransform(expr)) {
      mutableNames_.insert(expr.name());
    }
    if (expr.isBinding && !expr.transforms().empty() &&
        (expr.transforms().front().name == "Reference" ||
         expr.transforms().front().name == "Pointer")) {
      referenceNames_.insert(expr.name());
    }
    for (const Expr &arg : expr.args()) {
      collectMutableNames(arg);
    }
    for (const Expr &arg : expr.bodyArguments()) {
      collectMutableNames(arg);
    }
  }

  bool rewriteDefinition(Definition &def) {
    currentDef_ = &def;
    mutableNames_.clear();
    referenceNames_.clear();
    for (const Expr &param : def.parameters) {
      collectMutableNames(param);
    }
    for (const Expr &stmt : def.statements) {
      collectMutableNames(stmt);
    }
    closureNamespace_ = def.namespacePrefix;
    // Closures of a struct method live next to the struct, never inside it (a path under a struct is a member).
    while (!closureNamespace_.empty() && structPaths_.count(closureNamespace_) > 0) {
      const size_t slash = closureNamespace_.rfind('/');
      closureNamespace_ = slash == std::string::npos ? std::string() : closureNamespace_.substr(0, slash);
    }
    NameSet visible;
    for (const Expr &param : def.parameters) {
      if (param.isBinding) {
        visible.insert(param.name());
      }
    }
    for (Expr &param : def.parameters) {
      if (!rewriteExpr(param, visible, false)) {
        return false;
      }
    }
    if (!rewriteList(def.statements, visible)) {
      return false;
    }
    if (def.returnExpr.has_value()) {
      // The parser keeps a copy of the last return argument; refresh it from the rewritten statement.
      for (auto it = def.statements.rbegin(); it != def.statements.rend(); ++it) {
        if (it->kind() == Expr::Kind::Call && it->name() == "return" && !it->isMethodCall) {
          if (!it->args().empty()) {
            def.returnExpr = it->mutableArgs().front();
          }
          break;
        }
      }
    }
    return true;
  }

  bool rewriteList(std::vector<Expr> &list, const NameSet &visibleIn) {
    NameSet visible = visibleIn;
    for (Expr &expr : list) {
      if (!rewriteExpr(expr, visible, false)) {
        return false;
      }
      if (expr.isBinding) {
        visible.insert(expr.name());
      }
    }
    return true;
  }

  bool rewriteExpr(Expr &expr, NameSet &visible, bool skipLambda) {
    if (expr.isLambda) {
      NameSet inner = visible;
      for (const Expr &param : expr.args()) {
        inner.insert(param.name());
      }
      for (Expr &init : expr.mutableLambdaInitCapturesSpan()) {
        for (Expr &arg : init.mutableArgsSpan()) {
          if (!rewriteExpr(arg, visible, false)) {
            return false;
          }
        }
        inner.insert(init.name());
      }
      if (!expr.bodyArguments().empty() && !rewriteList(expr.mutableBodyArguments(), inner)) {
        return false;
      }
      if (skipLambda) {
        // The helpers inline a plain lambda, which keeps their Result payload inference; one with an early `return`
        // or a capture that needs closure storage (`mut`, `move`, `ref`, init) goes through a closure.
        if (!resultHelperLambdaNeedsClosure(expr)) {
          return true;
        }
        return desugarResultHelperLambda(expr, visible);
      }
      return desugarLambda(expr, visible);
    }
    const bool resultHelper = isResultHelperCall(expr);
    NameSet scoped = visible;
    const bool externCall = isExternCall(expr);
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (externCall && arg.isLambda) {
        bool converted = false;
        if (!cCallbackFromLambda(arg, scoped, converted)) {
          return false;
        }
        if (converted) {
          continue;
        }
      }
      if (!rewriteExpr(arg, scoped, resultHelper)) {
        return false;
      }
      if (arg.isBinding) {
        scoped.insert(arg.name());
      }
    }
    if (expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.isMethodCall &&
        expr.name() == "pick" && expr.args().size() == 1) {
      // A `variant(payload) { ... }` arm binds its payload for its own body only.
      for (Expr &arm : expr.mutableBodyArgumentsSpan()) {
        NameSet armVisible = scoped;
        if (arm.kind() == Expr::Kind::Call && !arm.isBinding && !arm.isMethodCall &&
            arm.args().size() == 1 && arm.args().front().kind() == Expr::Kind::Name &&
            !arm.bodyArguments().empty()) {
          armVisible.insert(arm.args().front().name());
          if (!rewriteList(arm.mutableBodyArguments(), armVisible)) {
            return false;
          }
          continue;
        }
        if (!rewriteExpr(arm, armVisible, false)) {
          return false;
        }
      }
      return true;
    }
    if (expr.bodyArguments().empty()) {
      return true;
    }
    return rewriteList(expr.mutableBodyArguments(), scoped);
  }

  bool isExternCall(const Expr &expr) const {
    if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
        externLeaves_.empty()) {
      return false;
    }
    const size_t slash = expr.name().rfind('/');
    if (externLeaves_.count(slash == std::string::npos ? expr.name()
                                                       : expr.name().substr(slash + 1)) == 0) {
      return false;
    }
    // Resolve the callee the way a call looks up its name: the path as written, then from each enclosing namespace of
    // the calling definition outward. An ordinary function that shares the leaf name of an extern one is not a callee
    // of C. A name that no definition answers to (it reaches the callee through an import) falls back to the leaf.
    std::vector<std::string> candidates;
    if (expr.name().front() == '/') {
      candidates.push_back(expr.name());
    } else {
      std::string scope = currentDef_ != nullptr ? currentDef_->namespacePrefix : std::string();
      while (true) {
        candidates.push_back(scope + "/" + expr.name());
        const size_t cut = scope.rfind('/');
        if (scope.empty() || cut == std::string::npos) {
          break;
        }
        scope.erase(cut);
      }
    }
    for (const std::string &candidate : candidates) {
      if (externPaths_.count(candidate) > 0) {
        return true;
      }
      if (definedPaths_.count(candidate) > 0) {
        return false;
      }
    }
    return true;
  }

  // A lambda that captures nothing, passed to an `[extern]` function, is a C callback: it becomes a function of its
  // own and the argument the address of that function, as if written `[function_address("/name")]` by hand. A
  // capturing lambda stays a closure, which the callback conversion rejects (a C function pointer has no state).
  bool cCallbackFromLambda(Expr &lambda, const NameSet &visible, bool &converted) {
    converted = false;
    if (!lambda.templateArgs().empty() || !lambda.lambdaInitCaptures().empty() ||
        !lambda.lambdaCaptures().empty() || !enclosingTypeParamsNamedBy(lambda).empty()) {
      return true;
    }
    std::vector<Capture> captures;
    if (!collectCaptures(lambda, visible, captures)) {
      return false;
    }
    if (!captures.empty()) {
      return true;
    }
    NameSet inner = visible;
    for (const Expr &param : lambda.args()) {
      inner.insert(param.name());
    }
    if (!lambda.bodyArguments().empty() && !rewriteList(lambda.mutableBodyArguments(), inner)) {
      return false;
    }
    std::string ownerLeaf = currentDef_->name;
    for (char &ch : ownerLeaf) {
      if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') {
        ch = '_';
      }
    }
    const std::string name = ownerLeaf + "__cfn" + std::to_string(counter_++);
    Definition function;
    function.name = name;
    function.namespacePrefix = closureNamespace_;
    function.fullPath = closureNamespace_ + "/" + name;
    function.sourceLine = lambda.sourceLine;
    function.sourceColumn = lambda.sourceColumn;
    bool declaresEffects = false;
    for (const Transform &transform : lambda.transforms()) {
      declaresEffects = declaresEffects || transform.name == "effects";
    }
    if (!declaresEffects) {
      for (const Transform &transform : currentDef_->transforms) {
        if (transform.name == "effects" || transform.name == "capabilities" ||
            transform.name == "unsafe") {
          function.transforms.push_back(transform);
        }
      }
    }
    for (const Transform &transform : lambda.transforms()) {
      if (transform.name == "return" || transform.name == "effects") {
        function.transforms.push_back(transform);
      }
    }
    function.parameters = lambda.args();
    function.statements = std::move(lambda.mutableBodyArguments());
    for (const Expr &stmt : function.statements) {
      if (stmt.kind() == Expr::Kind::Call && stmt.name() == "return" && !stmt.isMethodCall) {
        function.hasReturnStatement = true;
        if (!stmt.args().empty()) {
          function.returnExpr = stmt.args().front();
        }
      }
    }
    const std::string getterPath = "/" + name + "_address";
    if (!parseGeneratedDefinitions(
            functionAddressGetterText(getterPath, function.fullPath), generated_, error_)) {
      return false;
    }
    generated_.push_back(std::move(function));
    Expr call;
    call.setKind(Expr::Kind::Call);
    call.setName(getterPath);
    call.setNamespacePrefix(lambda.namespacePrefix());
    call.sourceLine = lambda.sourceLine;
    call.sourceColumn = lambda.sourceColumn;
    lambda = std::move(call);
    converted = true;
    return true;
  }

  bool fail(const Expr &at, const std::string &message) {
    error_ = message;
    if (at.sourceLine > 0) {
      error_ += " (line " + std::to_string(at.sourceLine) + ")";
    }
    return false;
  }

  bool collectCaptures(const Expr &lambda, const NameSet &visible, std::vector<Capture> &captures) {
    NameSet params;
    for (const Expr &param : lambda.args()) {
      params.insert(param.name());
    }
    NameSet explicitNames;
    std::optional<CaptureKind> captureAll;
    for (const std::string &text : lambda.lambdaCaptures()) {
      std::vector<std::string> tokens = splitCaptureTokens(text);
      if (tokens.empty()) {
        return fail(lambda, "invalid lambda capture");
      }
      if (tokens.size() == 1 && (tokens.front() == "=" || tokens.front() == "&")) {
        if (captureAll.has_value()) {
          return fail(lambda, "invalid lambda capture");
        }
        captureAll = tokens.front() == "=" ? CaptureKind::Value : CaptureKind::Ref;
        continue;
      }
      Capture capture;
      capture.name = tokens.back();
      bool sawKind = false;
      for (size_t i = 0; i + 1 < tokens.size(); ++i) {
        const std::string &qualifier = tokens[i];
        if (qualifier == "mut") {
          if (capture.isMutable) {
            return fail(lambda, "invalid lambda capture");
          }
          capture.isMutable = true;
          continue;
        }
        if (sawKind) {
          return fail(lambda, "invalid lambda capture");
        }
        sawKind = true;
        if (qualifier == "value") {
          capture.kind = CaptureKind::Value;
        } else if (qualifier == "move") {
          capture.kind = CaptureKind::Move;
        } else if (qualifier == "ref") {
          capture.kind = CaptureKind::Ref;
        } else {
          return fail(lambda, "invalid lambda capture");
        }
      }
      if (capture.name == "=" || capture.name == "&") {
        return fail(lambda, "invalid lambda capture");
      }
      if (capture.kind == CaptureKind::Ref && capture.isMutable) {
        return fail(lambda, "ref capture cannot be mut; capture a mut binding by ref to write it: " + capture.name);
      }
      if (!explicitNames.insert(capture.name).second) {
        return fail(lambda, "duplicate lambda capture: " + capture.name);
      }
      if (visible.count(capture.name) == 0) {
        return fail(lambda, "unknown capture: " + capture.name);
      }
      if (params.count(capture.name) > 0) {
        return fail(lambda, "duplicate binding name: " + capture.name);
      }
      captures.push_back(std::move(capture));
    }
    for (const Expr &init : lambda.lambdaInitCaptures()) {
      if (!explicitNames.insert(init.name()).second) {
        return fail(lambda, "duplicate lambda capture: " + init.name());
      }
      if (params.count(init.name()) > 0) {
        return fail(lambda, "duplicate binding name: " + init.name());
      }
      Capture capture;
      capture.name = init.name();
      capture.kind = CaptureKind::Init;
      for (const Transform &transform : init.transforms()) {
        if (transform.name == "mut") {
          capture.isMutable = true;
        }
      }
      capture.initializer = init.args().front();
      captures.push_back(std::move(capture));
    }
    if (!captureAll.has_value()) {
      // A body that reads an enclosing binding it did not capture: say so here, where the lambda is written.
      NameSet read;
      NameSet bound;
      for (const Expr &stmt : lambda.bodyArguments()) {
        collectValueNames(stmt, read);
        collectBoundNames(stmt, bound);
      }
      for (const std::string &name : read) {
        if (visible.count(name) > 0 && params.count(name) == 0 && bound.count(name) == 0 &&
            explicitNames.count(name) == 0 && name != "this") {
          return fail(lambda, "unknown identifier: " + name + " (the lambda does not capture it; add [" + name + "])");
        }
      }
    }
    if (captureAll.has_value()) {
      NameSet used;
      NameSet bound;
      for (const Expr &stmt : lambda.bodyArguments()) {
        collectUsedNames(stmt, used);
        collectBoundNames(stmt, bound);
      }
      for (const std::string &name : used) {
        if (visible.count(name) == 0 || params.count(name) > 0 || bound.count(name) > 0 ||
            explicitNames.count(name) > 0 || name == "this") {
          continue;
        }
        Capture capture;
        capture.name = name;
        capture.kind = *captureAll;
        captures.push_back(std::move(capture));
      }
    }
    return true;
  }

  // A `[ref name]` capture is read through a `Reference` local of the same name that `call` binds from its field
  // first, so the body keeps using the plain name.
  bool renameCaptures(Expr &expr, const NameSet &captured) {
    if (expr.kind() == Expr::Kind::Name) {
      if (captured.count(expr.name()) > 0 && refCaptures_.count(expr.name()) == 0) {
        expr = thisFieldAccess(expr.name(), expr);
      }
      return true;
    }
    if (expr.isBinding && captured.count(expr.name()) > 0) {
      return fail(expr, "lambda binding shadows a capture: " + expr.name());
    }
    if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall && !expr.isBinding &&
        captured.count(expr.name()) > 0 && refCaptures_.count(expr.name()) == 0) {
      // Calling a captured callable: `f(x)` becomes `this.f(x)`, which resolves to the field's `call`.
      expr.isMethodCall = true;
      expr.mutableArgs().insert(expr.args().begin(), nameExpr("this", expr));
      expr.mutableArgNames().insert(expr.argNames().begin(), std::nullopt);
      for (size_t i = 1; i < expr.args().size(); ++i) {
        if (!renameCaptures(expr.mutableArgs()[i], captured)) {
          return false;
        }
      }
      for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
        if (!renameCaptures(arg, captured)) {
          return false;
        }
      }
      return true;
    }
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (!renameCaptures(arg, captured)) {
        return false;
      }
    }
    for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
      if (!renameCaptures(arg, captured)) {
        return false;
      }
    }
    return true;
  }

  static bool containsReturn(const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call && expr.name() == "return" && !expr.isMethodCall) {
      return true;
    }
    for (const Expr &arg : expr.args()) {
      if (containsReturn(arg)) {
        return true;
      }
    }
    for (const Expr &arg : expr.bodyArguments()) {
      if (containsReturn(arg)) {
        return true;
      }
    }
    return false;
  }

  static bool resultHelperLambdaNeedsClosure(const Expr &lambda) {
    if (!lambda.lambdaInitCaptures().empty()) {
      return true;
    }
    for (const std::string &capture : lambda.lambdaCaptures()) {
      const std::vector<std::string> tokens = splitCaptureTokens(capture);
      for (const std::string &token : tokens) {
        if (token == "mut" || token == "move" || token == "ref" || token == "&") {
          return true;
        }
      }
    }
    // A `return` that is not in tail position leaves the body early.
    return !returnsOnlyInTail(lambda.bodyArguments());
  }

  // Whether every `return` in `block` is its last statement, or sits in tail position of a final `if`
  // (`if(c) { return(a) } else { return(b) }`), the shapes the inline Result-helper lowering handles.
  static bool returnsOnlyInTail(const std::vector<Expr> &block) {
    for (size_t i = 0; i < block.size(); ++i) {
      const Expr &stmt = block[i];
      const bool last = i + 1 == block.size();
      if (!last) {
        if (containsReturn(stmt)) {
          return false;
        }
        continue;
      }
      if (stmt.kind() == Expr::Kind::Call && stmt.name() == "return" && !stmt.isMethodCall) {
        for (const Expr &arg : stmt.args()) {
          if (containsReturn(arg)) {
            return false;
          }
        }
        continue;
      }
      if (stmt.kind() == Expr::Kind::Call && stmt.name() == "if" && !stmt.isMethodCall) {
        for (size_t k = 0; k < stmt.args().size(); ++k) {
          const Expr &arg = stmt.args()[k];
          if (k == 0) {
            if (containsReturn(arg)) {
              return false;
            }
            continue;
          }
          if (!arg.bodyArguments().empty() || arg.hasBodyArguments) {
            if (!returnsOnlyInTail(arg.bodyArguments())) {
              return false;
            }
          } else if (containsReturn(arg)) {
            return false;
          }
        }
        continue;
      }
      if (containsReturn(stmt)) {
        return false;
      }
    }
    return true;
  }

  // `Result.map`/`and_then`/`map2` inline their lambda argument. The user lambda becomes a closure like any other, and
  // the helper gets a one-statement trampoline `[names](params) { return(<closure>.call(params)) }`: the body's own
  // `return`s stay inside `call`, and by-value captures are real copies.
  bool desugarResultHelperLambda(Expr &lambda, const NameSet &visible) {
    std::vector<Expr> params = lambda.args();
    const std::string namespacePrefix = lambda.namespacePrefix();
    const Expr origin = nameExpr("lambda", lambda);
    if (!desugarLambda(lambda, visible)) {
      return false;
    }
    Expr factoryCall = std::move(lambda);
    NameSet captured;
    collectUsedNames(factoryCall, captured);
    Expr invoke;
    invoke.setKind(Expr::Kind::Call);
    invoke.setName("call");
    invoke.setSourceName("call");
    invoke.setNamespacePrefix(namespacePrefix);
    invoke.isMethodCall = true;
    invoke.sourceLine = origin.sourceLine;
    invoke.sourceColumn = origin.sourceColumn;
    invoke.mutableArgs().push_back(std::move(factoryCall));
    invoke.mutableArgNames().push_back(std::nullopt);
    for (const Expr &param : params) {
      invoke.mutableArgs().push_back(nameExpr(param.name(), origin));
      invoke.mutableArgNames().push_back(std::nullopt);
    }
    Expr returnCall;
    returnCall.setKind(Expr::Kind::Call);
    returnCall.setName("return");
    returnCall.setSourceName("return");
    returnCall.setNamespacePrefix(namespacePrefix);
    returnCall.sourceLine = origin.sourceLine;
    returnCall.sourceColumn = origin.sourceColumn;
    returnCall.mutableArgs().push_back(std::move(invoke));
    returnCall.mutableArgNames().push_back(std::nullopt);

    Expr trampoline;
    trampoline.setKind(Expr::Kind::Call);
    trampoline.setName("lambda");
    trampoline.setNamespacePrefix(namespacePrefix);
    trampoline.sourceLine = origin.sourceLine;
    trampoline.sourceColumn = origin.sourceColumn;
    trampoline.isLambda = true;
    trampoline.hasBodyArguments = true;
    for (const std::string &name : captured) {
      if (visible.count(name) > 0) {
        trampoline.mutableLambdaCaptures().push_back(name);
      }
    }
    for (Expr &param : params) {
      if (!param.args().empty()) {
        param.mutableArgs().clear();
      }
      if (!param.argNames().empty()) {
        param.mutableArgNames().clear();
      }
    }
    trampoline.mutableArgs() = std::move(params);
    trampoline.mutableArgNames().resize(trampoline.args().size());
    trampoline.mutableBodyArguments().push_back(std::move(returnCall));
    lambda = std::move(trampoline);
    return true;
  }

  // The type parameters of the enclosing definition (and of the struct it is a method of) that `lambda` names. The
  // closure struct and its factory take them as leading template parameters, which the factory call or the in-place
  // constructor states explicitly, so the closure's parameter and body types can name them. The capture types
  // after them are still inferred.
  std::vector<std::string> enclosingTypeParamsNamedBy(const Expr &lambda) const {
    std::vector<std::string> candidates;
    std::vector<const std::vector<std::string> *> structLevels;
    std::string owner = currentDef_->namespacePrefix;
    while (!owner.empty() && structPaths_.count(owner) > 0) {
      if (auto it = structTemplateParams_.find(owner); it != structTemplateParams_.end()) {
        structLevels.push_back(&it->second);
      }
      const size_t slash = owner.rfind('/');
      owner = slash == std::string::npos ? std::string() : owner.substr(0, slash);
    }
    for (auto level = structLevels.rbegin(); level != structLevels.rend(); ++level) {
      candidates.insert(candidates.end(), (*level)->begin(), (*level)->end());
    }
    candidates.insert(
        candidates.end(), currentDef_->templateArgs.begin(), currentDef_->templateArgs.end());
    if (candidates.empty()) {
      return {};
    }
    NameSet named;
    collectTypeIdentifiers(lambda, named);
    std::vector<std::string> outer;
    for (const std::string &candidate : candidates) {
      if (named.count(candidate) > 0 &&
          std::find(outer.begin(), outer.end(), candidate) == outer.end()) {
        outer.push_back(candidate);
      }
    }
    return outer;
  }

  bool desugarLambda(Expr &lambda, const NameSet &visible) {
    if (lambda.sourceLine <= 0) {
      // A lambda written as a statement has no position of its own: diagnostics in its body point at the body.
      for (const Expr &stmt : lambda.bodyArguments()) {
        if (stmt.sourceLine > 0) {
          lambda.sourceLine = stmt.sourceLine;
          lambda.sourceColumn = stmt.sourceColumn;
          break;
        }
      }
      if (lambda.sourceLine <= 0 && currentDef_ != nullptr) {
        lambda.sourceLine = currentDef_->sourceLine;
        lambda.sourceColumn = currentDef_->sourceColumn;
      }
    }
    std::vector<Capture> captures;
    if (!collectCaptures(lambda, visible, captures)) {
      return false;
    }
    for (Capture &capture : captures) {
      // A binding that already is a Reference or Pointer is captured as that reference (copied).
      if (capture.kind == CaptureKind::Ref && referenceNames_.count(capture.name) > 0) {
        capture.kind = CaptureKind::Value;
        continue;
      }
      // A reference capture holds a pointer to the binding; it can write through it when the binding is mut.
      if (capture.kind == CaptureKind::Ref && mutableNames_.count(capture.name) > 0) {
        capture.isMutable = true;
      }
    }

    // Named after the enclosing definition (`/main__lambda0`), so diagnostics in a lambda body point at its owner.
    const std::string index = std::to_string(counter_++);
    std::string ownerLeaf = currentDef_->name;
    for (char &ch : ownerLeaf) {
      if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') {
        ch = '_';
      }
    }
    const std::string structName = ownerLeaf + LambdaClosureStructPrefix + index;
    const std::string structPath = closureNamespace_ + "/" + structName;
    const std::string factoryName = structName + "_make";
    const std::string factoryPath = closureNamespace_ + "/" + factoryName;

    std::vector<std::string> typeParams;
    typeParams.reserve(captures.size());
    for (size_t i = 0; i < captures.size(); ++i) {
      typeParams.push_back("C" + std::to_string(i));
    }
    // Enclosing type parameters the lambda names come first: `/show__lambda0<T, C0>`.
    const std::vector<std::string> outerParams = enclosingTypeParamsNamedBy(lambda);
    std::vector<std::string> templateParams = outerParams;
    templateParams.insert(templateParams.end(), typeParams.begin(), typeParams.end());
    std::string structType = structPath;
    if (!templateParams.empty()) {
      structType += "<";
      for (size_t i = 0; i < templateParams.size(); ++i) {
        structType += (i == 0 ? "" : ", ") + templateParams[i];
      }
      structType += ">";
    }

    // Writing through a `[ref name]` capture does not change the closure, so only value captures make `call` mut.
    bool mutableCall = false;
    for (const Capture &capture : captures) {
      mutableCall = mutableCall || (capture.isMutable && capture.kind != CaptureKind::Ref);
    }

    // The `call` method: the lambda body with captured names read through `this`.
    Definition method;
    method.name = "call";
    method.namespacePrefix = structPath;
    method.fullPath = structPath + "/call";
    method.isNested = true;
    method.isGeneratedLambdaClosure = true;
    method.sourceLine = lambda.sourceLine;
    method.sourceColumn = lambda.sourceColumn;
    if (mutableCall) {
      method.transforms.push_back(namedTransform("mut"));
    }
    // A lambda that states `effects(...)` has those; any other takes the effects of the definition it is written in.
    for (const Transform &transform : lambda.transforms()) {
      if (transform.name == "effects") {
        method.lambdaDeclaresEffects = true;
      }
    }
    if (!method.lambdaDeclaresEffects) {
      for (const Transform &transform : currentDef_->transforms) {
        if (transform.name == "effects" || transform.name == "capabilities") {
          method.transforms.push_back(transform);
        }
      }
    }
    for (const Transform &transform : lambda.transforms()) {
      if (transform.name == "return" || transform.name == "effects") {
        method.transforms.push_back(transform);
      }
    }
    method.templateArgs = lambda.templateArgs();
    method.parameters = lambda.args();
    NameSet capturedNames;
    refCaptures_.clear();
    for (const Capture &capture : captures) {
      capturedNames.insert(capture.name);
      if (capture.kind == CaptureKind::Ref) {
        refCaptures_.insert(capture.name);
      }
    }
    method.statements = std::move(lambda.mutableBodyArguments());
    for (Expr &stmt : method.statements) {
      if (!renameCaptures(stmt, capturedNames)) {
        return false;
      }
    }
    {
      // `[Reference<Ci> mut] name{this.name}` for each `[ref name]` capture.
      std::vector<Expr> prologue;
      for (size_t i = 0; i < captures.size(); ++i) {
        if (captures[i].kind != CaptureKind::Ref) {
          continue;
        }
        Expr local;
        local.setKind(Expr::Kind::Call);
        local.isBinding = true;
        local.setName(captures[i].name);
        local.setNamespacePrefix(lambda.namespacePrefix());
        local.sourceLine = lambda.sourceLine;
        local.sourceColumn = lambda.sourceColumn;
        Transform reference = namedTransform("Reference");
        reference.templateArgs.push_back("C" + std::to_string(i));
        local.mutableTransforms().push_back(std::move(reference));
        if (captures[i].isMutable) {
          local.mutableTransforms().push_back(namedTransform("mut"));
        }
        local.mutableArgs().push_back(thisFieldAccess(captures[i].name, lambda));
        local.mutableArgNames().push_back(std::nullopt);
        prologue.push_back(std::move(local));
      }
      method.statements.insert(method.statements.begin(), std::make_move_iterator(prologue.begin()),
                               std::make_move_iterator(prologue.end()));
    }
    for (Expr &stmt : method.statements) {
      if (stmt.kind() == Expr::Kind::Call && stmt.name() == "return" && !stmt.isMethodCall) {
        method.hasReturnStatement = true;
        if (!stmt.args().empty()) {
          method.returnExpr = stmt.mutableArgs().front();
        }
      }
    }

    // The closure struct: one field per capture, typed by a template parameter the factory call infers.
    Definition closure;
    closure.name = structName;
    closure.namespacePrefix = closureNamespace_;
    closure.fullPath = structPath;
    closure.isGeneratedLambdaClosure = true;
    closure.sourceLine = lambda.sourceLine;
    closure.sourceColumn = lambda.sourceColumn;
    closure.transforms.push_back(namedTransform("struct"));
    closure.templateArgs = templateParams;
    closure.templateArgIsPack.assign(templateParams.size(), false);
    for (size_t i = 0; i < captures.size(); ++i) {
      Expr field;
      field.setKind(Expr::Kind::Call);
      field.isBinding = true;
      field.setName(captures[i].name);
      field.setNamespacePrefix(structPath);
      field.sourceLine = lambda.sourceLine;
      field.sourceColumn = lambda.sourceColumn;
      if (captures[i].kind == CaptureKind::Ref) {
        Transform reference = namedTransform("Reference");
        reference.templateArgs.push_back(typeParams[i]);
        field.mutableTransforms().push_back(std::move(reference));
      } else {
        field.mutableTransforms().push_back(namedTransform(typeParams[i]));
      }
      if (captures[i].isMutable) {
        field.mutableTransforms().push_back(namedTransform("mut"));
      }
      closure.statements.push_back(std::move(field));
    }

    // The factory: `__lambdaN_make<C0, ...>([C0] a, ...) { return(__lambdaN<C0, ...>{[a] a, ...}) }`.
    Definition factory;
    factory.name = factoryName;
    factory.namespacePrefix = closureNamespace_;
    factory.fullPath = factoryPath;
    factory.isGeneratedLambdaClosure = true;
    factory.sourceLine = lambda.sourceLine;
    factory.sourceColumn = lambda.sourceColumn;
    factory.templateArgs = templateParams;
    factory.templateArgIsPack.assign(templateParams.size(), false);
    Transform returnTransform = namedTransform("return");
    returnTransform.templateArgs.push_back(structType);
    factory.transforms.push_back(std::move(returnTransform));
    for (const Transform &transform : currentDef_->transforms) {
      if (transform.name == "effects" || transform.name == "capabilities") {
        factory.transforms.push_back(transform);
      }
    }
    Expr construct;
    construct.setKind(Expr::Kind::Call);
    construct.setName(structPath);
    construct.setNamespacePrefix(closureNamespace_);
    construct.isBraceConstructor = true;
    construct.mutableTemplateArgs() = templateParams;
    construct.sourceLine = lambda.sourceLine;
    construct.sourceColumn = lambda.sourceColumn;
    for (size_t i = 0; i < captures.size(); ++i) {
      Expr param;
      param.setKind(Expr::Kind::Call);
      param.isBinding = true;
      param.setName(captures[i].name);
      param.setNamespacePrefix(factoryPath);
      param.sourceLine = lambda.sourceLine;
      param.sourceColumn = lambda.sourceColumn;
      param.mutableTransforms().push_back(namedTransform(typeParams[i]));
      factory.parameters.push_back(std::move(param));
      if (captures[i].kind == CaptureKind::Move) {
        Expr moved;
        moved.setKind(Expr::Kind::Call);
        moved.setName("move");
        moved.setSourceName("move");
        moved.setNamespacePrefix(closureNamespace_);
        moved.sourceLine = lambda.sourceLine;
        moved.sourceColumn = lambda.sourceColumn;
        moved.mutableArgs().push_back(nameExpr(captures[i].name, lambda));
        moved.mutableArgNames().push_back(std::nullopt);
        construct.mutableArgs().push_back(std::move(moved));
      } else {
        construct.mutableArgs().push_back(nameExpr(captures[i].name, lambda));
      }
      construct.mutableArgNames().push_back(captures[i].name);
    }
    Expr returnCall;
    returnCall.setKind(Expr::Kind::Call);
    returnCall.setName("return");
    returnCall.setSourceName("return");
    returnCall.setNamespacePrefix(closureNamespace_);
    returnCall.sourceLine = lambda.sourceLine;
    returnCall.sourceColumn = lambda.sourceColumn;
    returnCall.mutableArgs().push_back(construct);
    returnCall.mutableArgNames().push_back(std::nullopt);
    factory.statements.push_back(std::move(returnCall));
    factory.hasReturnStatement = true;
    factory.returnExpr = std::move(construct);

    // The lambda expression becomes the factory call.
    Expr call;
    call.setKind(Expr::Kind::Call);
    call.setName(factoryPath);
    call.setSourceName("lambda");
    call.mutableTemplateArgs() = outerParams; // the capture types after them are inferred
    call.setNamespacePrefix(lambda.namespacePrefix());
    call.sourceLine = lambda.sourceLine;
    call.sourceColumn = lambda.sourceColumn;
    for (Capture &capture : captures) {
      Expr arg;
      if (capture.kind == CaptureKind::Init) {
        arg = std::move(*capture.initializer);
      } else if (capture.kind == CaptureKind::Ref) {
        arg.setKind(Expr::Kind::Call);
        arg.setName("location");
        arg.setSourceName("location");
        arg.setNamespacePrefix(lambda.namespacePrefix());
        arg.sourceLine = lambda.sourceLine;
        arg.sourceColumn = lambda.sourceColumn;
        arg.mutableArgs().push_back(nameExpr(capture.name, lambda));
        arg.mutableArgNames().push_back(std::nullopt);
      } else if (capture.kind == CaptureKind::Move) {
        arg.setKind(Expr::Kind::Call);
        arg.setName("move");
        arg.setSourceName("move");
        arg.setNamespacePrefix(lambda.namespacePrefix());
        arg.sourceLine = lambda.sourceLine;
        arg.sourceColumn = lambda.sourceColumn;
        arg.mutableArgs().push_back(nameExpr(capture.name, lambda));
        arg.mutableArgNames().push_back(std::nullopt);
      } else {
        arg = nameExpr(capture.name, lambda);
      }
      call.mutableArgs().push_back(std::move(arg));
      call.mutableArgNames().push_back(std::nullopt);
    }

    bool hasRefCapture = false;
    for (const Capture &capture : captures) {
      hasRefCapture = hasRefCapture || capture.kind == CaptureKind::Ref;
    }
    generated_.push_back(std::move(method));
    generated_.push_back(std::move(closure));
    if (!hasRefCapture) {
      generated_.push_back(std::move(factory));
      lambda = std::move(call);
      return true;
    }
    // A closure with a `[ref name]` capture is built in place: `Reference` fields are initialized from
    // `location(name)` where the binding lives (a reference does not pass through a factory parameter). The
    // monomorphizer infers the struct's template arguments from the field arguments.
    Expr inPlace;
    inPlace.setKind(Expr::Kind::Call);
    inPlace.setName(structPath);
    inPlace.setSourceName("lambda");
    inPlace.setNamespacePrefix(lambda.namespacePrefix());
    inPlace.isBraceConstructor = true;
    inPlace.mutableTemplateArgs() = outerParams;
    inPlace.sourceLine = lambda.sourceLine;
    inPlace.sourceColumn = lambda.sourceColumn;
    for (size_t i = 0; i < captures.size(); ++i) {
      inPlace.mutableArgs().push_back(std::move(call.mutableArgs()[i]));
      inPlace.mutableArgNames().push_back(captures[i].name);
    }
    lambda = std::move(inPlace);
    return true;
  }

  Program &program_;
  std::string &error_;
  std::unordered_set<std::string> structPaths_;
  std::unordered_map<std::string, std::vector<std::string>> structTemplateParams_;
  std::vector<Definition> generated_;
  const Definition *currentDef_ = nullptr;
  std::string closureNamespace_;
  NameSet mutableNames_;
  NameSet referenceNames_;
  NameSet refCaptures_;
  NameSet externLeaves_;
  std::set<std::string> externPaths_;
  std::set<std::string> definedPaths_;
  size_t counter_ = 0;
};

} // namespace

bool rewriteLambdaClosures(Program &program, std::string &error) {
  LambdaClosureRewriter rewriter(program, error);
  return rewriter.run();
}

} // namespace primec::semantics
