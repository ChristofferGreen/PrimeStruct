#include "ownership/SemanticsValidateSliceLoans.h"

#include "ownership/SemanticsSliceLoanCallHelpers.h"
#include "ownership/SemanticsSliceLoanParameterUse.h"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "primec/support/BitwiseOperatorNames.h"

namespace primec::semantics {

namespace {

bool hasTypeLeaf(const Expr &expr, std::string_view leaf) {
  if (!expr.isBinding) {
    return false;
  }
  for (const Transform &transform : expr.transforms()) {
    if (sliceLoanTypeLeafName(transform.name) == leaf) {
      return true;
    }
  }
  return false;
}

template <size_t N>
bool listed(const std::array<std::string_view, N> &names, const std::string &name) {
  return std::find(names.begin(), names.end(), std::string_view(name)) != names.end();
}

bool mentionsName(const Expr &expr, const std::string &name) {
  if (expr.kind() == Expr::Kind::Name && expr.name() == name) {
    return true;
  }
  for (const Expr &arg : expr.args()) {
    if (mentionsName(arg, name)) {
      return true;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (mentionsName(arg, name)) {
      return true;
    }
  }
  return false;
}

// Whether the binding has a Write capability: `WriteSlice<T>` or `Slice<T, Write>`.
bool isWriteView(const Expr &binding) {
  for (const Transform &transform : binding.transforms()) {
    const std::string leaf = sliceLoanTypeLeafName(transform.name);
    if (leaf == "WriteSlice") {
      return true;
    }
    if (leaf == "Slice" && transform.templateArgs.size() >= 2) {
      const std::string &capability = transform.templateArgs[1];
      if (capability.find("Write") != std::string::npos) {
        return true;
      }
    }
  }
  return false;
}

struct LiveLoan {
  std::string name;
  std::set<std::string> roots;
  std::set<std::string> ancestors; // the views this one was narrowed from
  bool write = false;
  size_t blockDepth = 0;
  size_t lastUse = 0;
};

struct Checker {
  const Definition &def;
  const SliceLoanStructSet &allStructs;
  const SliceLoanCarrierSet &carriers;
  const SliceLoanDefinitionMap &definitions;
  const std::unordered_map<std::string, std::string> *importAliases = nullptr;
  std::vector<LiveLoan> liveLoans;
  std::vector<size_t> blockPosition; // the statement being checked in each enclosing block
  std::set<std::string> parameterNames;
  bool returnsView = false;
  std::string error;
  // view binding -> the root bindings it borrows from
  std::map<std::string, std::set<std::string>> loanRoots;
  std::set<std::string> returnedRoots;
  std::set<std::string> viewParameters;
  std::set<std::string> viewLocals;
  // Open string arenas: binding name and the scope depth that holds it; Strings made while one is open.
  std::vector<std::pair<std::string, size_t>> arenas;
  std::map<std::string, size_t>
      arenaStrings; // String or SharedString binding -> index into `arenas`
  std::map<std::string, size_t> declarationOrder; // binding -> position in the order of declaration
  size_t declarationCount = 0;
  std::vector<size_t> arenaOrder;     // declaration position of each open arena
  std::set<std::string> channelNames; // parameters and bindings whose type is a /std/sync Channel
  // names declared by each enclosing block, innermost last
  std::vector<std::set<std::string>> scopes;

  Checker(const Definition &definition,
          const SliceLoanStructSet &structSet,
          const SliceLoanCarrierSet &carrierSet,
          const SliceLoanDefinitionMap &definitionMap,
          const std::unordered_map<std::string, std::string> *aliases)
      : def(definition), allStructs(structSet), carriers(carrierSet), definitions(definitionMap),
        importAliases(aliases) {
    for (const Expr &param : def.parameters) {
      parameterNames.insert(param.name());
      if (hasTypeLeaf(param, "Channel")) {
        channelNames.insert(param.name());
      }
      if (isSliceLoanViewBinding(param, def.namespacePrefix, carriers, allStructs, importAliases)) {
        viewParameters.insert(param.name());
      }
    }
    if (sliceLoanCalleeHasImplicitThis(def, allStructs)) {
      parameterNames.insert("this");
    }
    returnsView = isSliceLoanViewReturnType(
        def.transforms, def.namespacePrefix, carriers, allStructs, importAliases);
  }

  bool fail(const std::string &message) {
    if (error.empty()) {
      error = message + " in " + def.fullPath;
    }
    return false;
  }

  // The root bindings a view-producing expression borrows from. A constructor takes the roots of all its arguments; a
  // call on a binding takes that binding's roots (or the binding itself when it is not a view).
  std::set<std::string> rootsOf(const Expr &expr) const {
    std::set<std::string> roots;
    if (expr.kind() == Expr::Kind::Name) {
      const auto it = loanRoots.find(expr.name());
      if (it != loanRoots.end()) {
        roots = it->second;
      }
      return roots;
    }
    if (expr.kind() != Expr::Kind::Call || expr.isBinding) {
      return roots;
    }
    if (expr.isBraceConstructor || isCarrierConstructor(expr) || isClosureFactory(expr)) {
      return closureRootsOf(expr);
    }
    // A callee that says which parameter its result borrows from (`[returns_borrow<name>]`) lends that argument's roots.
    if (const Definition *callee = calleeOf(expr)) {
      for (const Transform &transform : callee->transforms) {
        if (transform.name != "returns_borrow" || transform.templateArgs.size() != 1) {
          continue;
        }
        const std::string &targetParam = transform.templateArgs.front();
        SliceLoanMappedCallArgs mapped;
        mapSliceLoanCallArguments(expr, *callee, allStructs, mapped);
        auto rootsFromArg = [&](const Expr &arg) -> std::set<std::string> {
          std::set<std::string> argRoots = rootsOf(arg);
          if (argRoots.empty()) {
            const Expr *base = sliceLoanPlaceBase(arg);
            if (base->kind() == Expr::Kind::Name) {
              if (const auto it = loanRoots.find(base->name()); it != loanRoots.end()) {
                return it->second;
              }
              if (viewLocals.count(base->name()) == 0) {
                return {base->name()};
              }
            }
          }
          return argRoots;
        };
        if (targetParam == "this" && mapped.implicitThisArg != nullptr) {
          return rootsFromArg(*mapped.implicitThisArg);
        }
        for (size_t k = 0; k < callee->parameters.size(); ++k) {
          if (callee->parameters[k].name() == targetParam && mapped.ordered[k] != nullptr) {
            return rootsFromArg(*mapped.ordered[k]);
          }
        }
      }
    }
    if (!expr.args().empty()) {
      const Expr *base = sliceLoanPlaceBase(expr.args().front());
      if (base->kind() == Expr::Kind::Name) {
        const auto it = loanRoots.find(base->name());
        if (it != loanRoots.end()) {
          roots = it->second;
        } else if (viewLocals.count(base->name()) == 0) {
          roots.insert(
              base->name()); // an owner; a view of unknown provenance borrows nothing we can name
        }
      }
    }
    return roots;
  }

  // The definition a call runs, when it is in the program.
  const Definition *calleeOf(const Expr &expr) const {
    return resolveSliceLoanCallDefinition(expr, def.namespacePrefix, definitions);
  }

  // A closure factory (`/ns/__lambdaN_make`), made by the lambda-closures pass.
  bool isClosureFactory(const Expr &expr) const {
    if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall) {
      return false;
    }
    const Definition *callee = calleeOf(expr);
    const std::string leaf = sliceLoanLeafName(callee != nullptr ? callee->fullPath : expr.name());
    return leaf.find("__lambda") != std::string::npos && leaf.find("_make") != std::string::npos;
  }

  // A constructor of a carrier struct: braces, or the call form it has after validation.
  bool isCarrierConstructor(const Expr &expr) const {
    if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall) {
      return false;
    }
    if (const Definition *callee = calleeOf(expr)) {
      if (isSliceLoanStructDef(*callee)) {
        return carriers.count(callee->fullPath) > 0;
      }
    }
    if (expr.isBraceConstructor) {
      const std::string &scope =
          expr.namespacePrefix().empty() ? def.namespacePrefix : expr.namespacePrefix();
      return isSliceLoanViewTypeName(expr.name(), scope, carriers, allStructs, importAliases);
    }
    return false;
  }

  // Whether an untyped binding's initializer makes a carrier: a brace constructor of a carrier struct, or a call whose
  // result type is one (a closure factory whose closure borrows).
  bool initializerIsCarrier(const Expr &init) const {
    if (init.kind() != Expr::Kind::Call || init.isBinding) {
      return false;
    }
    if (isCarrierConstructor(init)) {
      return true;
    }
    const Definition *callee = calleeOf(init);
    if (callee == nullptr) {
      return false;
    }
    return isSliceLoanViewReturnType(
        callee->transforms, callee->namespacePrefix, carriers, allStructs, importAliases);
  }

  bool isViewLocal(const Expr &statement) const {
    if (isSliceLoanViewBinding(
            statement, def.namespacePrefix, carriers, allStructs, importAliases)) {
      return true;
    }
    if (!statement.isBinding || statement.args().size() != 1) {
      return false;
    }
    for (const Transform &transform : statement.transforms()) {
      const std::string &name = transform.name;
      if (name != "mut" && name != "public" && name != "private" && name != "static" &&
          name != "ctor_only" && name != "copy" && name != "move" && name != "restrict" &&
          name != "unsafe") {
        return false; // an explicit type that is not a carrier
      }
    }
    return initializerIsCarrier(statement.args().front());
  }

  // The bindings a constructor or closure factory call borrows: each `location(name)` argument (a `[ref name]`
  // capture) and the roots of each view argument.
  std::set<std::string> closureRootsOf(const Expr &expr) const {
    std::set<std::string> roots;
    for (const Expr &arg : expr.args()) {
      if (arg.kind() == Expr::Kind::Call && sliceLoanLeafName(arg.name()) == "location" &&
          arg.args().size() == 1 && arg.args().front().kind() == Expr::Kind::Name) {
        const auto it = loanRoots.find(arg.args().front().name());
        if (it != loanRoots.end()) {
          roots.insert(it->second.begin(), it->second.end());
        } else {
          roots.insert(arg.args().front().name());
        }
        continue;
      }
      const std::set<std::string> inner = viewRootsOf(arg);
      roots.insert(inner.begin(), inner.end());
    }
    return roots;
  }

  // Whether a call's declared result type cannot carry a borrow: a number, `bool`, `void`, an owned `String`, or a
  // struct with no view fields. Unknown or generic result types (a template parameter, `auto`) may borrow.
  bool resultCannotBorrow(const Expr &expr, int depth = 0) const {
    const Definition *callee = calleeOf(expr);
    if (callee == nullptr) {
      return false;
    }
    bool declared = false;
    for (const Transform &transform : callee->transforms) {
      declared = declared || transform.name == "return";
    }
    if (!declared) {
      // An inferred result (a closure's `call`): its `return(...)` value is a number or `bool` expression.
      return callee->returnExpr.has_value() && valueCannotBorrow(*callee->returnExpr, depth + 1);
    }
    const std::string &scope =
        !callee->namespacePrefix.empty() ? callee->namespacePrefix : def.namespacePrefix;
    for (const Transform &transform : callee->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      const std::string &type = transform.templateArgs.front();
      if (type.find('<') != std::string::npos) {
        return false; // `Result<T, E>`, `Pointer<T>`, ...: leave to the existing rules
      }
      static constexpr std::array<std::string_view, 14> Scalars = {"i32",
                                                                   "i64",
                                                                   "u64",
                                                                   "u32",
                                                                   "u8",
                                                                   "f32",
                                                                   "f64",
                                                                   "bool",
                                                                   "int",
                                                                   "float",
                                                                   "void",
                                                                   "string",
                                                                   "String",
                                                                   "integer"};
      const std::string leaf = sliceLoanTypeLeafName(type);
      if (listed(Scalars, leaf)) {
        return true;
      }
      if (isSliceLoanViewTypeName(type, scope, carriers, allStructs, importAliases)) {
        return false;
      }
      const std::string structPath =
          resolveSliceLoanStructPath(type, scope, allStructs, importAliases);
      if (!structPath.empty()) {
        const auto found = definitions.find(structPath);
        return found != definitions.end() && found->second->templateArgs.empty();
      }
      return false;
    }
    return false;
  }

  // Whether a returned value is plainly a number or `bool`: a literal, arithmetic or a comparison, a count, or a call
  // whose result cannot borrow.
  bool valueCannotBorrow(const Expr &value, int depth) const {
    if (depth > 4) {
      return false;
    }
    if (value.kind() == Expr::Kind::Literal || value.kind() == Expr::Kind::BoolLiteral ||
        value.kind() == Expr::Kind::FloatLiteral) {
      return true;
    }
    if (value.kind() != Expr::Kind::Call || value.isBinding) {
      return false;
    }
    static constexpr std::array<std::string_view, 15> Numeric = {"plus",
                                                                 "minus",
                                                                 "multiply",
                                                                 "divide",
                                                                 "negate",
                                                                 "equal",
                                                                 "not_equal",
                                                                 "less_than",
                                                                 "greater_than",
                                                                 "less_equal",
                                                                 "greater_equal",
                                                                 "and",
                                                                 "or",
                                                                 "not",
                                                                 "count"};
    if (listed(Numeric, sliceLoanLeafName(value.name())) ||
        isBitwiseOperatorName(sliceLoanLeafName(value.name()))) {
      return true;
    }
    return resultCannotBorrow(value, depth);
  }

  // Whether `name` is a view or a carrier struct (a view-typed local or parameter).
  bool isViewish(const std::string &name) const {
    return loanRoots.count(name) > 0 || viewParameters.count(name) > 0;
  }

  // The roots of a constructor argument, only when the argument is itself a view: a view name, or a call that makes a
  // view (`s.view()`, `v.slice(a, b)`) or works on one. Arithmetic on parameters is not a borrow.
  std::set<std::string> viewRootsOf(const Expr &expr) const {
    if (expr.kind() == Expr::Kind::Name) {
      const auto it = loanRoots.find(expr.name());
      if (it != loanRoots.end()) {
        return it->second;
      }
      if (viewParameters.count(expr.name()) > 0) {
        return {expr.name()};
      }
      return {};
    }
    if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.args().empty()) {
      return {};
    }
    if (isClosureFactory(expr) || isCarrierConstructor(expr)) {
      return closureRootsOf(expr);
    }
    // A call whose result cannot hold a borrow (a number, `bool`, an owned `String`, a struct without view fields)
    // lends nothing, whatever views it takes: `total = total + score(req)`.
    if (resultCannotBorrow(expr)) {
      return {};
    }
    // A callee that names the parameter its view result borrows from (`[returns_borrow<name>]`, as the wrapper of a C++
    // member that returns a view of the object's memory does) lends that argument's roots, whatever its name.
    if (const Definition *callee = calleeOf(expr)) {
      for (const Transform &transform : callee->transforms) {
        if (transform.name == "returns_borrow" && transform.templateArgs.size() == 1) {
          return rootsOf(expr);
        }
      }
    }
    static constexpr std::array<std::string_view, 18> Makers = {"view",
                                                                "viewMut",
                                                                "arrayView",
                                                                "arrayViewMut",
                                                                "slice",
                                                                "sliceMut",
                                                                "readOnly",
                                                                "takeFirst",
                                                                "dropFirst",
                                                                "takeLast",
                                                                "dropLast",
                                                                "head",
                                                                "tail",
                                                                "trim",
                                                                "trimStart",
                                                                "trimEnd",
                                                                "lineAt",
                                                                "splitPart"};
    const Expr *base = sliceLoanPlaceBase(expr.args().front());
    const std::string callLeaf = sliceLoanTypeLeafName(
        !expr.resolvedCallPath().empty() ? expr.resolvedCallPath() : expr.name());
    if (listed(Makers, callLeaf) || (base->kind() == Expr::Kind::Name && isViewish(base->name()))) {
      return rootsOf(expr);
    }
    // A call that takes a view (`parseRequest(buffer.view())`) hands back a borrow of what the view borrows.
    std::set<std::string> roots;
    for (const Expr &arg : expr.args()) {
      const std::set<std::string> inner = viewRootsOf(arg);
      roots.insert(inner.begin(), inner.end());
    }
    return roots;
  }

  bool declaredInOuterScope(const std::string &name) const {
    for (size_t i = 0; i + 1 < scopes.size(); ++i) {
      if (scopes[i].count(name) > 0) {
        return scopes.back().count(name) == 0;
      }
    }
    return false;
  }

  // A binding typed as a Channel, made from one (`jobs{Channel<i64>{[capacity] 4i32}}`) or copied from one.
  bool isChannelBinding(const Expr &statement) const {
    if (hasTypeLeaf(statement, "Channel")) {
      return true;
    }
    if (statement.args().size() != 1) {
      return false;
    }
    const Expr &initializer = statement.args().front();
    if (initializer.kind() == Expr::Kind::Name) {
      return channelNames.count(initializer.name()) > 0;
    }
    return initializer.kind() == Expr::Kind::Call && !initializer.isBinding &&
           sliceLoanTypeLeafName(initializer.name()) == "Channel";
  }

  bool checkBlock(const std::vector<Expr> &statements, const std::string &armBinder = std::string()) {
    scopes.emplace_back();
    if (!armBinder.empty()) {
      scopes.back().insert(armBinder);
    }
    blockPosition.push_back(0);
    const bool ok = checkStatements(statements);
    blockPosition.pop_back();
    while (!liveLoans.empty() && liveLoans.back().blockDepth == scopes.size()) {
      liveLoans.pop_back();
    }
    while (!arenas.empty() && arenas.back().second == scopes.size()) {
      for (auto it = arenaStrings.begin(); it != arenaStrings.end();) {
        it = it->second == arenas.size() - 1 ? arenaStrings.erase(it) : std::next(it);
      }
      arenas.pop_back();
      arenaOrder.pop_back();
    }
    scopes.pop_back();
    return ok;
  }

  bool checkStatements(const std::vector<Expr> &statements) {
    for (size_t i = 0; i < statements.size(); ++i) {
      const Expr &statement = statements[i];
      blockPosition.back() = i;
      if (statement.isBinding) {
        scopes.back().insert(statement.name());
        declarationOrder[statement.name()] = ++declarationCount;
        if (isChannelBinding(statement)) {
          channelNames.insert(statement.name());
        }
        if (hasTypeLeaf(statement, "StringArena")) {
          arenas.emplace_back(statement.name(), scopes.size());
          arenaOrder.push_back(declarationCount);
        } else if ((hasTypeLeaf(statement, "String") || hasTypeLeaf(statement, "SharedString")) &&
                   !arenas.empty()) {
          arenaStrings[statement.name()] = arenas.size() - 1;
        } else if (!arenas.empty() && statement.args().size() == 1 &&
                   isClosureFactory(statement.args().front())) {
          // A closure that captures a String made in an open arena carries that String: same escape rules.
          for (const Expr &arg : statement.args().front().args()) {
            const Expr *base = sliceLoanPlaceBase(arg);
            if (arg.kind() == Expr::Kind::Call && sliceLoanLeafName(arg.name()) == "move" &&
                !arg.args().empty()) {
              base = sliceLoanPlaceBase(arg.args().front());
            }
            if (base->kind() == Expr::Kind::Name) {
              const auto it = arenaStrings.find(base->name());
              if (it != arenaStrings.end()) {
                arenaStrings[statement.name()] = it->second;
                break;
              }
            }
          }
        }
      }
      const bool viewLocal = isViewLocal(statement);
      if (viewLocal) {
        viewLocals.insert(statement.name());
      }
      if (viewLocal && !statement.args().empty()) {
        std::set<std::string> roots = rootsOf(statement.args().front());
        roots.erase(statement.name());
        if (roots.empty()) {
          loanRoots.erase(statement.name());
        } else {
          loanRoots[statement.name()] = roots;
          size_t lastUse = i;
          for (size_t j = i + 1; j < statements.size(); ++j) {
            if (mentionsName(statements[j], statement.name())) {
              lastUse = j;
            }
          }
          for (size_t j = i + 1; j < lastUse; ++j) {
            for (const std::string &root : roots) {
              if (sliceLoanMutatesRoot(statements[j], root) ||
                  sliceLoanPassesToMutableParameter(
                      statements[j], root, def.namespacePrefix, allStructs, definitions)) {
                return fail("borrowed binding: " + root + " (root: " + root +
                            ", sink: " + statement.name() + ")");
              }
            }
          }
          // A Write view conflicts with any other live view of the same owner (the views it was narrowed from excepted).
          std::set<std::string> ancestors;
          if (!statement.args().empty()) {
            const Expr *base = sliceLoanPlaceBase(statement.args().front());
            if (base->kind() == Expr::Kind::Name && loanRoots.count(base->name()) > 0) {
              ancestors.insert(base->name());
              for (const LiveLoan &loan : liveLoans) {
                if (loan.name == base->name()) {
                  ancestors.insert(loan.ancestors.begin(), loan.ancestors.end());
                }
              }
            }
          }
          const bool writes = isWriteView(statement);
          for (const LiveLoan &loan : liveLoans) {
            if (loan.name == statement.name() || ancestors.count(loan.name) > 0 ||
                (!writes && !loan.write)) {
              continue;
            }
            const size_t position = blockPosition[loan.blockDepth - 1];
            if (loan.lastUse <= position) {
              continue; // its last use is behind us
            }
            for (const std::string &root : roots) {
              if (loan.roots.count(root) > 0) {
                return fail("borrowed binding: " + root + " (root: " + root +
                            ", sink: " + statement.name() + ")");
              }
            }
          }
          liveLoans.push_back(
              LiveLoan{statement.name(), roots, ancestors, writes, scopes.size(), lastUse});
        }
      }
      if (!checkEscapes(statement)) {
        return false;
      }
      if (!checkNested(statement)) {
        return false;
      }
    }
    return true;
  }

  // A `pick` arm (`ok(owner) { ... }`) binds its payload for its own body, so the payload is an inner owner there.
  static bool isPickStatement(const Expr &statement) {
    return statement.kind() == Expr::Kind::Call && !statement.isBinding && !statement.isMethodCall &&
           statement.args().size() == 1 && sliceLoanLeafName(statement.name()) == "pick";
  }

  bool checkPickArms(const Expr &pick) {
    for (const Expr &arm : pick.bodyArguments()) {
      const bool binds = arm.kind() == Expr::Kind::Call && !arm.isBinding && !arm.isMethodCall &&
                         arm.args().size() == 1 && arm.args().front().kind() == Expr::Kind::Name &&
                         !arm.bodyArguments().empty();
      if (binds) {
        if (!checkBlock(arm.bodyArguments(), arm.args().front().name())) {
          return false;
        }
      } else if (!checkNested(arm)) {
        return false;
      }
    }
    return true;
  }

  bool checkNested(const Expr &statement) {
    if (isPickStatement(statement) && !statement.bodyArguments().empty()) {
      if (!checkPickArms(statement)) {
        return false;
      }
    } else if (!statement.bodyArguments().empty() && !checkBlock(statement.bodyArguments())) {
      return false;
    }
    for (const Expr &arg : statement.args()) {
      if (arg.kind() == Expr::Kind::Call && !arg.bodyArguments().empty() && !checkNested(arg)) {
        return false;
      }
    }
    return true;
  }

  static std::string firstOf(const std::set<std::string> &roots) {
    return *roots.begin();
  }

  // A String made while an arena is open cannot be returned, assigned to a binding made before the arena, or pushed
  // into a container made before it: its memory is freed when the arena ends.
  bool checkArenaEscapes(const Expr &statement, const std::string &leaf) {
    if (arenaStrings.empty()) {
      return true;
    }
    auto arenaOf = [&](const Expr &value) -> const std::pair<std::string, size_t> * {
      if (value.kind() != Expr::Kind::Name) {
        return nullptr;
      }
      const auto it = arenaStrings.find(value.name());
      return it == arenaStrings.end() ? nullptr : &arenas[it->second];
    };
    auto arenaIndexOf = [&](const Expr &value) -> size_t {
      return arenaStrings.find(value.name())->second;
    };
    auto madeBefore = [&](const std::string &name, size_t arenaIndex) {
      const auto it = declarationOrder.find(name);
      return it == declarationOrder.end() || it->second < arenaOrder[arenaIndex];
    };
    if (leaf == "return" && statement.args().size() == 1) {
      if (const auto *arena = arenaOf(statement.args().front())) {
        return fail("string escapes its arena via return (arena: " + arena->first + ")");
      }
    }
    if (leaf == "assign" && statement.args().size() == 2 &&
        statement.args()[0].kind() == Expr::Kind::Name) {
      if (const auto *arena = arenaOf(statement.args()[1])) {
        if (madeBefore(statement.args()[0].name(), arenaIndexOf(statement.args()[1]))) {
          return fail("string escapes its arena via outer binding " + statement.args()[0].name() +
                      " (arena: " + arena->first + ")");
        }
      }
    }
    if ((leaf == "push" || leaf == "insert") && statement.args().size() >= 2) {
      const Expr *base = sliceLoanPlaceBase(statement.args().front());
      for (size_t k = 1; k < statement.args().size(); ++k) {
        if (const auto *arena = arenaOf(statement.args()[k])) {
          if (base->kind() == Expr::Kind::Name &&
              madeBefore(base->name(), arenaIndexOf(statement.args()[k]))) {
            return fail("string escapes its arena via container " + base->name() +
                        " (arena: " + arena->first + ")");
          }
        }
      }
    }
    return true;
  }

  // A spawn argument is copied into a task that may outlive the arena, so a String made in an open arena cannot be one.
  // The spawn marker is a transform (`[spawn] f(x)`) or, in a `Task<T>{[spawn] f(x)}` carrier, an argument label.
  bool checkArenaSpawns(const Expr &expr, bool spawnedByLabel = false) {
    if (arenaStrings.empty() || expr.kind() != Expr::Kind::Call) {
      return true;
    }
    const bool spawned = spawnedByLabel || std::any_of(expr.transforms().begin(),
                                                       expr.transforms().end(),
                                                       [](const Transform &transform) {
                                                         return transform.name == "spawn" ||
                                                                transform.name == "/spawn";
                                                       });
    if (spawned) {
      for (const Expr &arg : expr.args()) {
        if (arg.kind() != Expr::Kind::Name) {
          continue;
        }
        if (const auto it = arenaStrings.find(arg.name()); it != arenaStrings.end()) {
          return fail("string escapes its arena via spawn (arena: " + arenas[it->second].first +
                      ")");
        }
      }
    }
    for (size_t i = 0; i < expr.args().size(); ++i) {
      const bool labeled = i < expr.argNames().size() && expr.argNames()[i].has_value() &&
                           (*expr.argNames()[i] == "spawn" || *expr.argNames()[i] == "/spawn");
      if (!checkArenaSpawns(expr.args()[i], labeled)) {
        return false;
      }
    }
    return true;
  }

  // What is sent on a channel is received by a task that may outlive the arena, so a String made in an open arena
  // cannot be sent (`jobs.send(line)` or `jobs.send(move(line))`).
  bool checkArenaSends(const Expr &expr) {
    if (arenaStrings.empty() || channelNames.empty() || expr.kind() != Expr::Kind::Call) {
      return true;
    }
    const std::string callLeaf = sliceLoanTypeLeafName(
        !expr.resolvedCallPath().empty() ? expr.resolvedCallPath() : expr.name());
    if (!expr.isBinding && callLeaf == "send" && expr.args().size() == 2 &&
        expr.args()[0].kind() == Expr::Kind::Name &&
        channelNames.count(expr.args()[0].name()) > 0) {
      const Expr *sent = &expr.args()[1];
      if (sent->kind() == Expr::Kind::Call && sliceLoanLeafName(sent->name()) == "move" &&
          sent->args().size() == 1) {
        sent = &sent->args().front();
      }
      if (sent->kind() == Expr::Kind::Name) {
        if (const auto it = arenaStrings.find(sent->name()); it != arenaStrings.end()) {
          return fail("string escapes its arena via channel (arena: " + arenas[it->second].first +
                      ")");
        }
      }
    }
    for (const Expr &arg : expr.args()) {
      if (!checkArenaSends(arg)) {
        return false;
      }
    }
    return true;
  }

  // `Function<R, A...>{closure}` moves the closure to the heap (`/__fn_box`): a closure that borrows cannot go there.
  bool checkFunctionBoxes(const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.isMethodCall &&
        expr.args().size() == 1) {
      const Definition *callee = calleeOf(expr);
      const std::string leaf =
          sliceLoanLeafName(callee != nullptr ? callee->fullPath : expr.name());
      if (leaf.rfind("__fn_box", 0) == 0) {
        const Expr *boxed = &expr.args().front();
        if (boxed->kind() == Expr::Kind::Call && boxed->name() == "block" &&
            boxed->bodyArguments().size() == 1) {
          boxed = &boxed->bodyArguments().front(); // `Function<R>{closure}` parses as a value block
        }
        std::set<std::string> roots = viewRootsOf(*boxed);
        if (roots.empty()) {
          const Expr *base = sliceLoanPlaceBase(*boxed);
          if (base->kind() == Expr::Kind::Name && loanRoots.count(base->name()) > 0) {
            roots = loanRoots.at(base->name());
          }
        }
        if (!roots.empty()) {
          return fail("closure escapes via Function (root: " + firstOf(roots) + ")");
        }
      }
    }
    for (const Expr &arg : expr.args()) {
      if (!checkFunctionBoxes(arg)) {
        return false;
      }
    }
    return true;
  }

  // A view cannot be stored in a field, a container or an outer binding, and cannot be returned when it borrows a local.
  bool checkEscapes(const Expr &statement) {
    if (!checkFunctionBoxes(statement)) {
      return false;
    }
    if (!checkArenaSpawns(statement)) {
      return false;
    }
    if (!checkArenaSends(statement)) {
      return false;
    }
    if (statement.kind() != Expr::Kind::Call || statement.isBinding) {
      return true;
    }
    const std::string leaf = sliceLoanTypeLeafName(
        !statement.resolvedCallPath().empty() ? statement.resolvedCallPath() : statement.name());
    if (!checkArenaEscapes(statement, leaf)) {
      return false;
    }
    if (leaf == "assign" && statement.args().size() == 2) {
      const Expr &target = statement.args()[0];
      const Expr &value = statement.args()[1];
      const std::set<std::string> roots = viewRootsOf(value);
      if (!roots.empty() && value.kind() == Expr::Kind::Name && target.kind() == Expr::Kind::Call &&
          target.isFieldAccess) {
        return fail("slice escapes via field " + target.name() + " (root: " + firstOf(roots) + ")");
      }
      if (!roots.empty() && target.kind() == Expr::Kind::Name &&
          declaredInOuterScope(target.name())) {
        for (const std::string &root : roots) {
          if (scopes.back().count(root) > 0) {
            return fail("slice escapes via outer binding " + target.name() + " (root: " + root +
                        ")");
          }
        }
      }
    }
    if ((leaf == "push" || leaf == "insert") && statement.args().size() >= 2) {
      for (size_t k = 0; k < statement.args().size(); ++k) {
        if (k == 0 && (k >= statement.argNames().size() || !statement.argNames()[k].has_value())) {
          continue;
        }
        const Expr &value = statement.args()[k];
        // A callee that only reads a view parameter (it copies the bytes) may take the view.
        if (value.kind() == Expr::Kind::Name && loanRoots.count(value.name()) > 0 &&
            !sliceLoanCallOnlyReadsViewArgument(
                statement,
                value,
                def,
                SliceLoanProgramView{allStructs, carriers, definitions, importAliases})) {
          return fail("slice escapes via container (root: " + firstOf(loanRoots[value.name()]) +
                      ")");
        }
      }
    }
    if (leaf == "return" && statement.args().size() == 1) {
      return checkReturned(statement.args().front());
    }
    return true;
  }

  bool checkReturned(const Expr &value) {
    if (!returnsView) {
      return true;
    }
    for (const std::string &root : viewRootsOf(value)) {
      returnedRoots.insert(root);
      if (parameterNames.count(root) == 0) {
        return fail("slice escapes via return (root: " + root + ")");
      }
    }
    return true;
  }

  bool run() {
    if (!checkBlock(def.statements)) {
      return false;
    }
    if (def.returnExpr.has_value() && !checkReturned(*def.returnExpr)) {
      return false;
    }
    if (returnsView) {
      std::set<std::string> borrowedParameters;
      for (const std::string &root : returnedRoots) {
        if (parameterNames.count(root) > 0) {
          borrowedParameters.insert(root);
        }
      }
      std::string named;
      for (const Transform &transform : def.transforms) {
        if (transform.name == "returns_borrow" && transform.templateArgs.size() == 1) {
          named = transform.templateArgs.front();
        }
      }
      if (!named.empty() && parameterNames.count(named) == 0) {
        return fail("returns_borrow names an unknown parameter: " + named);
      }
      if (named.empty() && borrowedParameters.size() > 1) {
        return fail(
            "returned view could borrow from more than one parameter; add [returns_borrow<name>]");
      }
    }
    return true;
  }
};

} // namespace

bool validateSliceLoans(const Program &program,
                        std::string &error,
                        const std::unordered_map<std::string, std::string> *importAliases) {
  SliceLoanStructSet allStructs;
  SliceLoanCarrierSet carriers;
  collectSliceLoanCarriers(program, importAliases, allStructs, carriers);
  SliceLoanDefinitionMap definitions;
  definitions.reserve(program.definitions.size());
  for (const Definition &def : program.definitions) {
    definitions.emplace(def.fullPath, &def);
  }
  for (const Definition &def : program.definitions) {
    if (def.statements.empty() && !def.returnExpr.has_value()) {
      continue;
    }
    Checker checker(def, allStructs, carriers, definitions, importAliases);
    if (!checker.run()) {
      error = checker.error;
      return false;
    }
  }
  return true;
}

} // namespace primec::semantics
