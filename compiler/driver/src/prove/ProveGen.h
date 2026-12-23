#pragma once

// The symbolic executor behind `generateProveScripts` (primec/pipeline/ProveVc.h). One `Generator` builds the script of
// one function: it walks the parsed body, keeps each variable as an SMT term, and writes a `(check-sat)` block for every
// obligation it meets. The members are split over ProveGen.cpp (values, types, scripts), ProveGenExpr.cpp (expressions)
// and ProveGenStmt.cpp (statements, loops and contracts).

#include "primec/ast/Ast.h"
#include "primec/pipeline/ProveVc.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace primec::prove {

struct SType;

struct SumVariantType {
  std::string name;
  // Null for a unit variant; otherwise the payload type.
  std::shared_ptr<const SType> payload;
};

struct SType {
  enum class Kind { Unit, Bool, Int, Enum, Struct, Sum, Seq };
  Kind kind = Kind::Unit;
  int width = 32;
  bool isSigned = true;
  // The path of an enum, struct or sum.
  std::string name;
  int enumCount = 0;
  std::vector<std::pair<std::string, SType>> fields;
  std::vector<SumVariantType> variants;
  // The element of a `vector<T>` or `array<T>`: a scalar.
  std::shared_ptr<const SType> elem;
  // Paths of `[type where(pred)]` refinement aliases wrapping this underlying type.
  std::vector<std::string> refinements;
};

// A symbolic value. A scalar is `term`; a struct is `parts` (one per field); a sequence is `term` (the array) and `len`.
struct SVal {
  SType type;
  std::string term;
  std::string len;
  std::vector<SVal> parts;
};

struct State {
  std::map<std::string, SVal> env;
  // The `Bool` term every fact up to this point is folded into.
  std::string pc = "true";
  // No execution reaches this point (after a `return`).
  bool dead = false;
};

// One `require`, `ensure`, `invariant` or `decreases` argument, parsed.
struct Clause {
  Expr expr;
  std::string text;
  int line = 0;
  int column = 0;
};

struct ModifiesTarget {
  std::string root;
  std::vector<std::string> fields;
  std::optional<Expr> index;
  std::optional<Expr> rangeLow;
  std::optional<Expr> rangeHigh;
  std::string text;
  int line = 0;
  int column = 0;
};

class Generator {
public:
  Generator(const std::vector<Definition> &definitions, const ProveSettings &settings);
  ProveScript generate(const Definition &def);
  // The `prove` transform of `def`, or of the nearest namespace around it that has one.
  const Transform *proveTransformOf(const Definition &def) const;

private:
  // ProveGen.cpp: types, values, names and the script text.
  const Definition *findDefinition(const std::string &name, const std::string &prefix) const;
  const Definition *enclosingStructOf(const Definition &def) const;
  bool resolveType(const std::string &name,
                   const std::vector<std::string> &args,
                   const std::string &prefix,
                   SType &out);
  bool transformType(const std::vector<Transform> &transforms,
                     const std::string &prefix,
                     SType &out,
                     bool &found,
                     bool lenient = false);
  std::string sortOf(const SType &type) const;
  std::string sumDatatypeName(const SType &type) const;
  std::string sumCtorName(const SType &type, const std::string &variant) const;
  std::string
  sumAccessorName(const SType &type, const std::string &variant, const std::string &suffix) const;
  void ensureDatatype(const SType &type);
  SVal extractSumPayload(const SVal &sumVal, const SumVariantType &variant);
  SVal buildSumValue(const SType &type, const SumVariantType &variant, const SVal *payload);
  std::string uniqueName(const std::string &base);
  std::string declare(const std::string &base, const std::string &sort);
  std::string define(const std::string &base, const std::string &sort, const std::string &term);
  SVal freshVal(const std::string &base, const SType &type);
  SVal defineVal(const std::string &base, const SVal &value);
  SVal zeroVal(const std::string &base, const SType &type);
  SVal scalar(const SType &type, std::string term) const;
  std::string bvLiteral(uint64_t value, int width) const;
  void fail(const Expr *at, const std::string &message);
  void failAt(int line, int column, const std::string &message);
  bool failed() const {
    return failed_;
  }
  // Writes the obligation `goal` under the facts of this point. `thenAssume`: execution goes on only where the check
  // holds (a trap ends it otherwise), so the later obligations may use the goal.
  void check(const std::string &kind,
             const std::string &description,
             const std::string &goal,
             int line,
             int column,
             bool thenAssume = false);
  void assume(const std::string &term);
  std::string conjoin(const std::string &a, const std::string &b);
  std::string describe(const Expr &expr) const;
  bool
  parseClause(const std::string &text, const Transform &at, const std::string &prefix, Clause &out);
  std::string iteVal(const std::string &cond, const std::string &a, const std::string &b) const;
  SVal mergeVals(const std::vector<std::pair<std::string, const SVal *>> &choices,
                 const std::string &base);
  void mergeStates(std::vector<State> &states);

  // ProveGenExpr.cpp
  SVal eval(const Expr &expr, const SType *hint);
  SVal evalName(const Expr &expr);
  SVal evalCall(const Expr &expr, const SType *hint);
  SVal evalLiteral(const Expr &expr, const SType *hint);
  SVal evalBinary(const Expr &expr, const SType *hint);
  SVal evalLogic(const Expr &expr);
  SVal evalAt(const Expr &expr);
  SVal evalConvert(const Expr &expr);
  SVal evalFieldAccess(const Expr &expr);
  bool isFieldOfStructValue(const Expr &expr) const;
  SVal evalConstruct(const Expr &expr, const SType &type);
  SVal evalConstructSum(const Expr &expr, const SType &type);
  SVal evalPick(const Expr &expr, const SType *hint);
  SVal evalSequence(const Expr &expr);
  SVal evalIfValue(const Expr &expr, const SType *hint);
  SVal evalQuantifier(const Expr &expr);
  SVal evalUserCall(const Expr &expr, const Definition &callee, const SVal *receiver = nullptr);
  SVal evalMinMaxAbs(const Expr &expr, const SType *hint);
  SVal boolVal(std::string term) const;
  bool checkSameType(const SVal &a, const SVal &b, const Expr &at);
  std::string compareTerm(const std::string &op, const SVal &a, const SVal &b, const Expr &at);
  std::string indexTerm(const SVal &index, const Expr &at);
  std::string inBounds(const SVal &sequence, const SVal &index, const Expr &at);

  // ProveGenStmt.cpp
  void run(const Definition &def);
  bool bindParameters(const Definition &def);
  bool readReturnType(const Definition &def);
  void assumeRequires(const Definition &def);
  // Vacuity: can the `require` clauses hold together, and can each `ensure` fail under them? (`sat` is the good answer.)
  void checkVacuity(const Definition &def);
  void checkSat(const std::string &kind,
                const std::string &description,
                const std::string &term,
                int line,
                int column);
  void checkEnsures(const Definition &def, const SVal &result, int line, int column);
  void execBlock(const std::vector<Expr> &statements);
  void execStatement(const Expr &statement);
  void execBinding(const Expr &statement);
  void execAssign(const Expr &statement);
  void execIf(const Expr &statement);
  void execPick(const Expr &statement);
  void execLoop(const Expr &statement);
  void execCountedLoop(const Expr &statement);
  void execReturn(const Expr &statement);
  void execAssert(const Expr &statement);
  void execAssume(const Expr &statement);
  void execCheck(const Expr &statement);
  // ProveGenInvariants.cpp
  bool isRefinementAlias(const Definition &def) const;
  bool resolveRefinementType(const Definition &def, SType &out);
  std::vector<Clause> refinementClausesOf(const std::string &refinementPath);
  void assumeRefinement(const SVal &value);
  void checkRefinement(const SVal &value,
                       const std::string &kind,
                       const std::string &reason,
                       int line,
                       int column,
                       bool thenAssume);
  std::vector<Clause> structInvariantsOf(const SType &structType);
  void assumeStructInvariant(const SVal &value);
  void checkStructInvariant(const SVal &value, const std::string &reason, int line, int column);

  // ProveGenFrame.cpp
  static bool isMutRefParameter(const Expr &parameter);
  static const Expr &unwrapLocation(const Expr &expr);
  SVal evalOld(const Expr &expr, const SType *hint);
  bool parseModifies(const Definition &def, std::vector<ModifiesTarget> &out);
  std::string valueEqualsTerm(const SVal &a, const SVal &b) const;
  std::string frameConditionTerm(const std::string &paramName,
                                 const SVal &inVal,
                                 const SVal &outVal,
                                 const std::vector<ModifiesTarget> &modifies);
  void checkFrameConditions(const Definition &def, int line, int column);
  bool assignTo(const Expr &place, const SVal &value);
  void cutPointLoop(const Expr &loop,
                    const Expr &condition,
                    const Expr *step,
                    const Expr &body,
                    const std::vector<Clause> &invariants,
                    const std::vector<Clause> &decreases);
  void unrollLoop(const Expr &condition,
                  const Expr *step,
                  const Expr &body,
                  const std::vector<Clause> &invariants);
  void collectModified(const Expr &expr, std::map<std::string, bool> &names) const;
  std::vector<Clause> loopClauses(const Expr &loop, const std::string &name);
  void havocModified(const std::map<std::string, bool> &names);
  void checkInvariants(const std::vector<Clause> &invariants, const std::string &kind);
  SVal evalQuiet(const Expr &expr, const SType *hint);
  std::string lexLess(const std::vector<SVal> &after, const std::vector<SVal> &before) const;

  const std::vector<Definition> &definitions_;
  ProveSettings settings_;
  std::map<std::string, const Definition *> byPath_;

  // The function being proved.
  const Definition *current_ = nullptr;
  std::string prefix_;
  bool bounded_ = false;
  int bound_ = 0;
  SType returnType_;
  std::vector<Clause> currentDecreases_;
  std::vector<SVal> entryMeasures_;
  std::set<std::string> declaredDatatypes_;
  bool failed_ = false;
  State st_;
  std::map<std::string, SVal> entryParams_;
  // The path condition once the `require` clauses are assumed.
  std::string entryPc_ = "true";
  std::vector<std::string> guards_;
  std::map<std::string, int> nameCounts_;
  std::set<std::string> usedNames_;
  // Above zero while a contract or predicate is read: it is a statement of logic, with no obligations of its own.
  int inPredicate_ = 0;
  // Above zero while evaluating `old(expr)`: names refer to entry state (`oldEnv_` or `entryParams_`).
  int inOld_ = 0;
  const std::map<std::string, SVal> *oldEnv_ = nullptr;
  std::set<std::string> quantifierVars_;
  std::set<std::string> mutRefParams_;
  bool hasModifies_ = false;
  std::vector<ModifiesTarget> modifies_;
  bool isTestProve_ = false;
  // The script being written.
  std::string text_;
  std::vector<ProveObligation> obligations_;
  std::vector<std::string> assumptions_;
  int solverChecks_ = 0;
  int currentLine_ = 0;
  int currentColumn_ = 0;
  // What `declare` records for the constants it makes: the role and source of the one being built.
  std::string role_ = "other";
  std::string roleSource_;
  std::vector<ProveSymbol> symbols_;
  std::set<std::string> declaredNames_;
  std::map<std::string, std::string> defs_;
  std::map<std::string, std::set<std::string>> reach_;
  // The declared constants `term` reads, through the definitions it names.
  std::set<std::string> reachable(const std::string &term);
  std::vector<std::string> reachableSorted(const std::string &term);
  ProveTerm termOf(const SVal &value) const;
};

// Sets the role of the constants declared while it lives.
class RoleScope {
public:
  RoleScope(std::string &role,
            std::string &source,
            const std::string &newRole,
            const std::string &newSource)
      : role_(role), source_(source), savedRole_(role), savedSource_(source) {
    role_ = newRole;
    source_ = newSource;
  }
  ~RoleScope() {
    role_ = savedRole_;
    source_ = savedSource_;
  }
  RoleScope(const RoleScope &) = delete;
  RoleScope &operator=(const RoleScope &) = delete;

private:
  std::string &role_;
  std::string &source_;
  std::string savedRole_;
  std::string savedSource_;
};

} // namespace primec::prove
