#include "third_party/doctest.h"

#include "tests/support/semantics/EffectChecker.h"

#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

TEST_SUITE_BEGIN("primestruct.semantics.effect_checker");

namespace {

using primec::Definition;
using primec::Execution;
using primec::Expr;
using primec::findEffectCeilingViolations;
using primec::Program;
using primec::Transform;
using primec::semantics::EffectCallerContext;

using primec::semantics::EffectChecker;
using primec::semantics::EffectCheckerHost;
using primec::semantics::EffectDemandGraph;
using primec::semantics::EffectScope;
using primec::semantics::ParameterInfo;

struct EffectTestHarness {
  Program program;
  std::unordered_map<std::string, const Definition *> defMap;
  std::unordered_map<std::string, std::vector<ParameterInfo>> paramsByDef;
  std::unordered_set<std::string> structNames;
  std::vector<std::string> diagnostics;

  EffectChecker makeChecker() {
    return EffectChecker(EffectCheckerHost{
        program,
        defMap,
        paramsByDef,
        structNames,
        [](const Expr &expr) {
          if (expr.name().rfind('/', 0) == 0) {
            return expr.name();
          }
          if (!expr.namespacePrefix().empty() && expr.namespacePrefix() != "/") {
            return expr.namespacePrefix() + "/" + expr.name();
          }
          return "/" + expr.name();
        },
        [this](const Expr &, std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
        [this](const Definition &, std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
        [this](const Execution &, std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
        [this](std::string message) {
          diagnostics.push_back(std::move(message));
          return false;
        },
    });
  }
};

Transform makeTransform(const std::string &name, std::vector<std::string> args = {}) {
  Transform t;
  t.name = name;
  t.arguments = std::move(args);
  return t;
}

} // namespace

TEST_CASE("EffectChecker initializes defaults and resolves implications") {
  EffectTestHarness harness;
  EffectChecker checker = harness.makeChecker();

  CHECK_FALSE(checker.initializeDefaultEffects({"bad-effect"}, {"io_out"}));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() == "invalid default effect: bad-effect");

  harness.diagnostics.clear();
  CHECK_FALSE(checker.initializeDefaultEffects({"io_out"}, {"bad-entry"}));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() == "invalid entry default effect: bad-entry");

  REQUIRE(checker.initializeDefaultEffects({"io_out"}, {"file_write"}));
  CHECK(checker.defaultEffectSet() == std::unordered_set<std::string>{"io_out"});
  CHECK(checker.entryDefaultEffectSet() == std::unordered_set<std::string>{"file_write"});

  const std::vector<Transform> noEffectTransforms;
  CHECK(checker.resolveEffects(noEffectTransforms, false) ==
        std::unordered_set<std::string>{"io_out"});
  CHECK(checker.resolveEffects(noEffectTransforms, true) ==
        std::unordered_set<std::string>{"file_write", "file_read"});

  const std::vector<Transform> noneTransforms = {makeTransform("effects", {})};
  CHECK(checker.resolveEffects(noneTransforms, true).empty());

  const std::vector<Transform> fileWriteTransforms = {makeTransform("effects", {"file_write"})};
  CHECK(checker.resolveEffects(fileWriteTransforms, false) ==
        std::unordered_set<std::string>{"file_write", "file_read"});
}

TEST_CASE("EffectChecker validates capabilities and execution subsets") {
  EffectTestHarness harness;
  EffectChecker checker = harness.makeChecker();
  REQUIRE(checker.initializeDefaultEffects({"io_out"}, {"io_out"}));

  Definition def;
  def.fullPath = "/worker";
  const std::unordered_set<std::string> activeEffects = {"file_write", "file_read"};
  EffectCallerContext caller{activeEffects, def.fullPath, &def, nullptr};

  CHECK(checker.validateCapabilitiesSubset(
      {makeTransform("capabilities", {"file_read"})}, def.fullPath, caller));

  CHECK_FALSE(checker.validateCapabilitiesSubset(
      {makeTransform("capabilities", {"heap_alloc"})}, def.fullPath, caller));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() == "capability requires matching effect on /worker: heap_alloc");

  Expr callExpr;
  callExpr.setKind(Expr::Kind::Call);
  callExpr.setName("step");
  callExpr.mutableTransforms() = {makeTransform("effects", {"file_read"}),
                                  makeTransform("capabilities", {"file_read"})};
  std::unordered_set<std::string> resolvedExecutionEffects;
  CHECK(checker.resolveExecutionEffects(callExpr, activeEffects, resolvedExecutionEffects));
  CHECK(resolvedExecutionEffects == std::unordered_set<std::string>{"file_read"});

  {
    std::unordered_set<std::string> scopedActive = activeEffects;
    EffectScope scope(scopedActive, resolvedExecutionEffects);
    CHECK(scopedActive == std::unordered_set<std::string>{"file_read"});
  }

  harness.diagnostics.clear();
  callExpr.mutableTransforms() = {makeTransform("effects", {"gpu_dispatch"})};
  CHECK_FALSE(checker.resolveExecutionEffects(callExpr, activeEffects, resolvedExecutionEffects));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() ==
        "execution effects must be a subset of enclosing effects on /step: gpu_dispatch");
}

TEST_CASE("EffectChecker validates callee effects and records effect demand graph") {
  EffectTestHarness harness;

  Definition callerDef;
  callerDef.fullPath = "/caller";
  callerDef.transforms = {makeTransform("effects", {"io_out"})};

  Definition writerDef;
  writerDef.fullPath = "/writer";
  writerDef.transforms = {makeTransform("effects", {"heap_alloc"})};

  Definition hostDef;
  hostDef.fullPath = "/host_fn";
  hostDef.transforms = {makeTransform("host")};

  Definition helperStruct;
  helperStruct.fullPath = "/Box";
  helperStruct.transforms = {makeTransform("struct")};

  harness.program.definitions = {callerDef, writerDef, hostDef, helperStruct};
  for (const Definition &def : harness.program.definitions) {
    harness.defMap.emplace(def.fullPath, &def);
  }
  harness.structNames.insert("/Box");

  EffectChecker checker = harness.makeChecker();
  REQUIRE(checker.initializeDefaultEffects({"io_out", "gpu_dispatch"}, {"io_out"}));

  const std::unordered_set<std::string> callerActive = {"io_out"};
  EffectCallerContext caller{callerActive, callerDef.fullPath, &callerDef, nullptr};

  Expr callExpr;
  callExpr.setKind(Expr::Kind::Call);
  callExpr.setName("writer");
  CHECK_FALSE(checker.validateCalleeEffects(callExpr, harness.program.definitions[1], caller));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() == "/writer requires heap_alloc effect in /caller");

  // Neither [host] nor struct definitions inherit default effects.
  CHECK(checker.validateCalleeEffects(callExpr, harness.program.definitions[2], caller));
  CHECK(checker.validateCalleeEffects(callExpr, harness.program.definitions[3], caller));

  CHECK(checker.requireEffect("io_out", caller));
  const std::unordered_set<std::string> emptyActive;
  EffectCallerContext noIoCaller{emptyActive, "/quiet", nullptr, nullptr};
  CHECK_FALSE(checker.requireEffect("io_out", noIoCaller));

  EffectDemandGraph extra;
  extra.addDemand("/extra", "file_read");
  checker.mergeDemands(extra);
  const auto inferred = checker.inferredEffects();
  CHECK(inferred.at("/caller").count("io_out") == 1);
  CHECK(inferred.at("/extra") == std::set<std::string>{"file_read"});
}

TEST_CASE("EffectChecker checks function box effects and EffectCeiling integration") {
  EffectTestHarness harness;

  Definition closureCallDef;
  closureCallDef.fullPath = "/Closure/call";
  closureCallDef.transforms = {makeTransform("effects", {"gpu_dispatch"})};

  Definition boxDef;
  boxDef.fullPath = "/__fn_box_0";
  boxDef.isGeneratedFunctionBox = true;
  boxDef.transforms = {makeTransform("effects", {"none"})};

  ParameterInfo boxParam;
  boxParam.name = "fn";
  boxParam.binding.typeName = "/Closure";
  harness.paramsByDef["/__fn_box_0"] = {boxParam};

  harness.program.definitions = {closureCallDef, boxDef};
  for (const Definition &def : harness.program.definitions) {
    harness.defMap.emplace(def.fullPath, &def);
  }

  EffectChecker checker = harness.makeChecker();
  REQUIRE(checker.initializeDefaultEffects({"io_out"}, {"io_out"}));

  Expr fnRef;
  fnRef.setKind(Expr::Kind::Name);
  fnRef.setName("/Closure");

  Expr boxCall;
  boxCall.setKind(Expr::Kind::Call);
  boxCall.setName("/__fn_box_0");
  boxCall.mutableArgs() = {fnRef};

  const std::unordered_set<std::string> activeEffects = {"io_out"};
  EffectCallerContext caller{activeEffects, "/main", nullptr, nullptr};
  CHECK_FALSE(checker.validateExprTreeFunctionBoxEffects(boxCall, boxCall, caller));
  REQUIRE(harness.diagnostics.size() == 1);
  CHECK(harness.diagnostics.back() ==
        "boxing /Closure/call into Function requires gpu_dispatch effect in /main");

  Program ceilingProgram;
  Definition mainDef;
  mainDef.fullPath = "/main";
  mainDef.transforms = {makeTransform("effects", {"file_write"})};
  Expr callNode;
  callNode.setKind(Expr::Kind::Call);
  callNode.setName("helper");
  callNode.sourceLine = 10;
  mainDef.statements = {callNode};

  Definition helperDef;
  helperDef.fullPath = "/helper";
  helperDef.sourceLine = 22;
  helperDef.transforms = {makeTransform("effects", {"file_read", "gpu_dispatch"})};
  ceilingProgram.definitions = {mainDef, helperDef};

  const auto impliedViolations = EffectChecker::findCeilingViolations(
      ceilingProgram, "/main", {"file_write"}, {"io_out"}, {"io_out"}, nullptr);
  REQUIRE(impliedViolations.size() == 3);
  CHECK(impliedViolations[0].message ==
        "definition /main declares effect file_read, outside the allowed effects: file_write");

  const auto violations = findEffectCeilingViolations(
      ceilingProgram, "/main", {"file_write", "file_read"}, {"io_out"}, {"io_out"}, nullptr);
  REQUIRE(violations.size() == 1);
  CHECK(violations[0].message == "definition /helper declares effect gpu_dispatch, outside the "
                                 "allowed effects: file_write,file_read");
  CHECK(violations[0].line == 22);
}

TEST_SUITE_END();
