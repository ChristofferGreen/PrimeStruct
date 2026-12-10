#include "third_party/doctest.h"

#include "tests/support/semantics/BorrowChecker.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

TEST_SUITE_BEGIN("primestruct.semantics.borrow_checker");

namespace {

using primec::Definition;
using primec::Expr;
using primec::Transform;
using primec::semantics::BindingInfo;
using primec::semantics::BorrowChecker;
using primec::semantics::BorrowCheckerHost;
using primec::semantics::BorrowCheckerState;
using primec::semantics::BorrowContext;
using primec::semantics::BorrowContinuationScope;
using primec::semantics::BorrowEndScope;
using primec::semantics::BorrowLivenessRange;
using primec::semantics::BorrowReadContext;
using primec::semantics::MovedScope;
using primec::semantics::ParameterInfo;
using primec::semantics::ReturnKind;
using primec::semantics::TaskHandleState;

struct BorrowTestHarness {
  std::unordered_map<std::string, const Definition *> defMap;
  std::unordered_map<std::string, std::vector<ParameterInfo>> paramsByDef;
  std::unordered_set<std::string> structNames;
  std::unordered_set<std::string> sumNames;
  std::unordered_map<std::string, std::string> importAliases;
  std::vector<std::string> diagnostics;
  std::string activeEffectError;
  bool allowAllEffects = true;

  BorrowChecker makeChecker() {
    BorrowCheckerHost host{
        defMap,
        paramsByDef,
        structNames,
        sumNames,
        importAliases,
        [](const Expr &expr) {
          if (expr.name().rfind('/', 0) == 0) {
            return expr.name();
          }
          return "/" + expr.name();
        },
        [](const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           const Expr &,
           const std::string &candidatePath) { return candidatePath; },
        [](const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           const std::string &,
           const Expr &,
           const std::string &,
           std::string &,
           bool &) { return false; },
        [](std::string_view) { return false; },
        [](const Definition &, const Expr &, BindingInfo &) { return false; },
        [](const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           const Expr &,
           const std::string &,
           BindingInfo &) { return false; },
        [](const std::string &, const std::string &) -> const Definition * { return nullptr; },
        [](const Expr &,
           const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &) { return std::string(); },
        [](const Expr &,
           const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           std::string &) { return false; },
        [](const Expr &,
           const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           BindingInfo &) { return false; },
        [](const Definition &, BindingInfo &) { return false; },
        [](const Expr &,
           const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &) { return ReturnKind::Int; },
        [](ReturnKind) { return std::string("i32"); },
        [](const BindingInfo &binding) {
          if (binding.typeTemplateArg.empty()) {
            return binding.typeName;
          }
          return binding.typeName + "<" + binding.typeTemplateArg + ">";
        },
        [](const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           const Expr &,
           const std::string &) { return std::string(); },
        [](const std::string &typePath) { return typePath; },
        [](const std::string &left, const std::string &right, const std::string &) {
          return left == right;
        },
        [](const std::vector<ParameterInfo> &,
           const std::unordered_map<std::string, BindingInfo> &,
           const Expr &,
           const std::vector<Expr> *,
           size_t) { return true; },
        [](const Expr &, std::string &) { return false; },
        [](const Expr &, bool) -> const Expr * { return nullptr; },
        [](const Expr &) -> const Expr * { return nullptr; },
        [](const std::unordered_map<std::string, BindingInfo> &, const std::string &) -> size_t {
          return 1;
        },
        [](const std::function<bool()> &fn) { return fn(); },
        [this](const std::string &effect) {
          if (!allowAllEffects) {
            activeEffectError = effect;
          }
          return allowAllEffects;
        },
        [](std::string_view, const Expr &, bool) {},
        [this](const Expr &, std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
        [this](const Definition &, std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
        [this](std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
    };
    return BorrowChecker(std::move(host));
  }
};

Expr makeName(const std::string &name, int line = 0, int col = 0) {
  Expr expr;
  expr.setKind(Expr::Kind::Name);
  expr.setName(name);
  expr.sourceLine = line;
  expr.sourceColumn = col;
  return expr;
}

Expr makeCall(const std::string &name, std::vector<Expr> args = {}, bool isFieldAccess = false) {
  Expr expr;
  expr.setKind(Expr::Kind::Call);
  expr.setName(name);
  expr.mutableArgs() = std::move(args);
  expr.isFieldAccess = isFieldAccess;
  return expr;
}

} // namespace

TEST_CASE("BorrowChecker respects write targets and expires dead reference borrows") {
  BorrowTestHarness harness;
  BorrowChecker checker = harness.makeChecker();

  Expr directAssign =
      makeCall("assign", {makeName("r"), makeCall("plus", {makeName("x"), makeName("y")})});
  CHECK(checker.exprUsesName(directAssign, "r"));
  CHECK(checker.exprUsesName(directAssign, "x"));

  Expr refBinding;
  refBinding.isBinding = true;
  refBinding.setName("r");

  std::unordered_map<std::string, BindingInfo> locals;
  BindingInfo ownerBinding;
  ownerBinding.typeName = "i32";
  ownerBinding.isMutable = true;
  locals.emplace("x", ownerBinding);

  BindingInfo refInfo;
  refInfo.typeName = "Reference";
  refInfo.typeTemplateArg = "i32";
  refInfo.isMutable = true;
  refInfo.referenceRoot = "x";
  locals.emplace("r", refInfo);

  BindingInfo ptrInfo;
  ptrInfo.typeName = "Pointer";
  ptrInfo.typeTemplateArg = "i32";
  ptrInfo.isMutable = true;
  ptrInfo.referenceRoot = "x";
  locals.emplace("p", ptrInfo);

  // Writing to pointer `p` itself without mentioning `r` lets both `r` and `p` expire.
  const std::vector<Expr> tailNoR = {makeCall("assign", {makeName("p"), makeName("other")})};
  BorrowCheckerState state;
  const std::vector<BorrowLivenessRange> ranges = {{&tailNoR, 0}};
  checker.expireReferenceBorrowsForRanges({}, locals, ranges, state);
  CHECK(state.endedReferenceBorrows.count("r") == 1);

  const std::vector<Expr> tailReadsR = {makeCall("plus", {makeName("r"), makeName("x")})};
  const std::vector<BorrowLivenessRange> liveRanges = {{&tailReadsR, 0}};
  checker.expireReferenceBorrowsForRanges({}, locals, liveRanges, state);
  CHECK(state.endedReferenceBorrows.count("r") == 0);

  Expr ptrBinding = makeCall("dereference", {makeName("p")});
  Expr ptrWrite = makeCall("assign", {ptrBinding, makeName("x")});

  {
    BorrowContinuationScope cont(state, &ptrWrite);
    cont.push(&tailReadsR, 0);
    BorrowReadContext readCtx(state, "/main", false);
    CHECK(checker.hasActiveBorrowAfterCurrentPointerWrite({}, locals, ptrWrite, "x", "", readCtx));
  }
}

TEST_CASE("BorrowChecker tracks active borrows, conflicts, container views, and moves") {
  BorrowTestHarness harness;
  BorrowChecker checker = harness.makeChecker();
  BorrowCheckerState state;
  BorrowReadContext readCtx(state, "/main", false);

  std::unordered_map<std::string, BindingInfo> locals;
  BindingInfo vecBinding;
  vecBinding.typeName = "vector";
  vecBinding.typeTemplateArg = "i32";
  vecBinding.isMutable = true;
  locals.emplace("nums", vecBinding);

  BindingInfo immutRef;
  immutRef.typeName = "Reference";
  immutRef.typeTemplateArg = "i32";
  immutRef.isMutable = false;
  immutRef.referenceRoot = "nums";
  locals.emplace("r1", immutRef);

  CHECK_FALSE(checker.hasBorrowConflictForRoot({}, locals, "nums", false, readCtx));
  CHECK(checker.hasBorrowConflictForRoot({}, locals, "nums", true, readCtx));
  CHECK(checker.hasActiveBorrowForRoot({}, locals, "nums", "", readCtx));
  CHECK_FALSE(checker.hasActiveBorrowForRoot({}, locals, "nums", "r1", readCtx));
  CHECK(checker.activeBorrowSinkOf({}, locals, "nums", "", false, readCtx) == "r1");

  {
    BorrowEndScope endScope(state, {"r1"});
    CHECK_FALSE(checker.hasActiveBorrowForRoot({}, locals, "nums", "", readCtx));
  }
  CHECK(checker.hasActiveBorrowForRoot({}, locals, "nums", "", readCtx));

  Expr nestedPlace =
      makeCall("field",
               {makeCall("at", {makeCall("dereference", {makeName("ptr")}), makeName("idx")})},
               true);
  const Expr *root = BorrowChecker::containerPlaceRoot(nestedPlace);
  REQUIRE(root != nullptr);
  CHECK(root->kind() == Expr::Kind::Name);
  CHECK(root->name() == "ptr");

  Expr site1 = makeName("nums", 10, 4);
  Expr site2 = makeName("nums", 12, 4);
  {
    MovedScope movedScope(state, {});
    CHECK(checker.recordMovedBinding(site1, "nums", state));
    CHECK_FALSE(checker.movedAtOtherSite("nums", site1, state));
    CHECK(checker.movedAtOtherSite("nums", site2, state));
    BorrowChecker::forgetMovedBinding("nums", state);
    CHECK_FALSE(checker.movedAtOtherSite("nums", site2, state));
  }
}

TEST_CASE("BorrowChecker detects local reference/pointer escapes and task handle leaks") {
  BorrowTestHarness harness;
  BorrowChecker checker = harness.makeChecker();
  BorrowCheckerState state;
  BorrowReadContext readCtx(state, "/main", false);

  std::unordered_map<std::string, BindingInfo> locals;
  BindingInfo localInt;
  localInt.typeName = "i32";
  localInt.isMutable = true;
  locals.emplace("local_val", localInt);

  BindingInfo refParamInfo;
  refParamInfo.typeName = "Reference";
  refParamInfo.typeTemplateArg = "i32";
  refParamInfo.isMutable = true;
  ParameterInfo outParam{"out_ref", refParamInfo};
  const std::vector<ParameterInfo> params = {outParam};

  Expr locLocal = makeCall("location", {makeName("local_val")});
  Expr assignEscape = makeCall("assign", {makeName("out_ref"), locLocal});
  CHECK(checker.reportAssignmentValueEscape(params, locals, assignEscape, readCtx));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() ==
        "pointer escapes via assignment to out_ref (root: local_val)");

  harness.diagnostics.clear();
  BorrowCheckerState taskState;
  BindingInfo taskInfo;
  taskInfo.typeName = "Task";
  taskInfo.typeTemplateArg = "i32";
  checker.recordTaskHandleBinding("handle", taskInfo, taskState);
  REQUIRE(taskState.taskHandles.size() == 1);
  CHECK(taskState.taskHandles.at("handle").live);

  Expr returnStmt = makeCall("return");
  CHECK_FALSE(checker.validateNoLiveTaskHandlesAtReturn(returnStmt, taskState));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() == "task handle must be waited before return: handle");

  harness.diagnostics.clear();
  locals.emplace("handle", taskInfo);
  Expr waitExpr = makeCall("wait", {makeName("handle")});
  CHECK(checker.validateTaskWaitExpr(params, locals, waitExpr, taskState));
  CHECK_FALSE(taskState.taskHandles.at("handle").live);
  CHECK(taskState.taskHandles.at("handle").waited);

  CHECK(checker.validateNoLiveTaskHandlesAtReturn(returnStmt, taskState));

  CHECK_FALSE(checker.validateTaskWaitExpr(params, locals, waitExpr, taskState));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() == "task handle already waited: handle");

  std::unordered_map<std::string, TaskHandleState> before;
  before["h"] = TaskHandleState{"i32", true, false, 0, 0};
  auto afterThen = before;
  afterThen["h"].live = false;
  afterThen["h"].waited = true;
  auto afterElse = before;
  checker.mergeIfTaskHandles(before, afterThen, false, afterElse, true, taskState);
  CHECK_FALSE(taskState.taskHandles.at("h").live);
  CHECK(taskState.taskHandles.at("h").waited);
}

TEST_SUITE_END();
