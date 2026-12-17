#include "third_party/doctest.h"

#include "primec/hir/Hir.h"
#include "primec/hir/HirContractClauses.h"
#include "primec/hir/HirIndex.h"
#include "primec/hir/HirLowerer.h"
#include "primec/hir/HirPrinter.h"
#include "primec/hir/HirVerifier.h"
#include "primec/pipeline/CompilePipeline.h"
#include "../semantics/test_semantics_helpers.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

bool compileToVerifiedHir(const std::string &source,
                          primec::HirModule &hirOut,
                          std::string &errorOut) {
  const std::filesystem::path tempPath = makeTempSemanticSourcePath();
  {
    std::ofstream file(tempPath);
    if (!file) {
      errorOut = "failed to open temp source for HIR test";
      return false;
    }
    file << source;
  }

  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);

  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, errorOut);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  if (!ok || !output.hasHirModule) {
    if (errorOut.empty()) {
      errorOut = "compile pipeline did not produce an HIR module";
    }
    return false;
  }
  hirOut = std::move(output.hirModule);
  return primec::verifyHirModule(hirOut, errorOut);
}

const primec::HirFunction *findHirFunctionByPath(const primec::HirModule &module,
                                                 std::string_view fullPath) {
  const auto idIt = module.symbols.lookup(fullPath);
  if (!idIt.has_value()) {
    return nullptr;
  }
  const auto defIt = module.defByPath.find(*idIt);
  if (defIt == module.defByPath.end()) {
    return nullptr;
  }
  return module.findFunction(defIt->second);
}

const primec::HirStruct *findHirStructByPath(const primec::HirModule &module,
                                             std::string_view fullPath) {
  const auto idIt = module.symbols.lookup(fullPath);
  if (!idIt.has_value()) {
    return nullptr;
  }
  const auto defIt = module.defByPath.find(*idIt);
  if (defIt == module.defByPath.end()) {
    return nullptr;
  }
  return module.findStruct(defIt->second);
}

// The callee of each expression statement of `path`, in order: "builtin <name>" for a builtin call and
// "call <path>" for a call of a definition.
std::vector<std::string> describeCallStatements(const primec::HirModule &module,
                                                std::string_view path) {
  std::vector<std::string> out;
  const primec::HirFunction *function = findHirFunctionByPath(module, path);
  if (function == nullptr) {
    return out;
  }
  for (const primec::HirStmtId stmtId : function->bodyStmts) {
    const primec::HirStmt *stmt = module.findStmt(stmtId);
    const auto *exprStmt =
        stmt != nullptr ? std::get_if<primec::HirExprStmt>(&stmt->payload) : nullptr;
    const primec::HirExpr *expr = exprStmt != nullptr ? module.findExpr(exprStmt->expr) : nullptr;
    if (expr == nullptr) {
      continue;
    }
    if (const auto *builtin = std::get_if<primec::HirBuiltinCallExpr>(&expr->payload)) {
      out.push_back("builtin " + std::string(module.resolveSymbol(builtin->builtinNameId)));
    } else if (const auto *call = std::get_if<primec::HirCallExpr>(&expr->payload)) {
      const primec::HirFunction *callee = module.findFunction(call->calleeDefId);
      out.push_back("call " + (callee != nullptr
                                   ? std::string(module.resolveSymbol(callee->fullPathId))
                                   : std::string("?")));
    }
  }
  return out;
}

} // namespace

TEST_SUITE_BEGIN("primestruct.semantics.hir");

TEST_CASE("hir lowers structs enums sums fields and execution entries with valid type ids") {
  const std::string source = R"(
[enum]
Mode() {
  assign(Fast, 1)
  Safe
}

[sum]
Outcome {
  empty
  [i32] value
}

[struct]
Pair {
  [i32] left{1}
  [i32] right{2}
}

[i32]
score([Outcome] value, [Pair] pair) {
  [auto] base{pair.left + pair.right}
  return(pick(value) {
    empty { base + Mode.Fast.value }
    value(v) { base + v }
  })
}

[i32]
main() {
  [Pair] pair{Pair{3, 4}}
  [Outcome] out{[value] 5}
  return(score(out, pair))
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));
  CHECK(error.empty());
  CHECK(hir.entryDefId != primec::InvalidDefId);
  CHECK(hir.resolveSymbol(hir.entryPathId) == "/main");

  const primec::HirStruct *pairStruct = findHirStructByPath(hir, "/Pair");
  REQUIRE(pairStruct != nullptr);
  CHECK(pairStruct->category == primec::HirStructCategory::Struct);
  REQUIRE(pairStruct->fields.size() == 2);
  CHECK(hir.typeText(pairStruct->fields[0].typeId) == "i32");
  CHECK(hir.typeText(pairStruct->fields[1].typeId) == "i32");

  const primec::HirStruct *modeEnum = findHirStructByPath(hir, "/Mode");
  REQUIRE(modeEnum != nullptr);
  CHECK(modeEnum->fields.size() >= 1);

  const primec::HirStruct *outcomeSum = findHirStructByPath(hir, "/Outcome");
  REQUIRE(outcomeSum != nullptr);
  CHECK(outcomeSum->category == primec::HirStructCategory::Sum);
  REQUIRE(outcomeSum->sumVariants.size() == 2);
  CHECK_FALSE(outcomeSum->sumVariants[0].hasPayload);
  CHECK(outcomeSum->sumVariants[1].hasPayload);
  CHECK(hir.typeText(outcomeSum->sumVariants[1].payloadTypeId) == "i32");

  const primec::HirFunction *scoreFn = findHirFunctionByPath(hir, "/score");
  REQUIRE(scoreFn != nullptr);
  CHECK(hir.typeText(scoreFn->returnTypeId) == "i32");
  CHECK(scoreFn->paramLocalIds.size() == 2);

  for (const primec::HirExpr &expr : hir.exprs) {
    CHECK(expr.typeId != primec::InvalidTypeId);
    CHECK(hir.resolveType(expr.typeId) != nullptr);
  }
}

TEST_CASE("hir lowers specialized generics and disambiguates overloaded instantiations") {
  const std::string source = R"(
[T]
identity<T>([T] value) {
  return(value)
}

[i32]
main() {
  [i32] a{identity(10)}
  [i64] b{identity(20i64)}
  return(a + convert<i32>(b))
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));
  CHECK(error.empty());

  int specializedCount = 0;
  for (const primec::HirFunction &fn : hir.functions) {
    if (hir.resolveSymbol(fn.templateOriginPathId) == "/identity") {
      ++specializedCount;
      CHECK(fn.specializationTypeArgs.size() == 1);
    }
  }
  CHECK(specializedCount == 2);

  const primec::HirFunction *mainFn = findHirFunctionByPath(hir, "/main");
  REQUIRE(mainFn != nullptr);
  std::vector<primec::DefId> calledDefs;
  for (const primec::HirExpr &expr : hir.exprs) {
    if (const auto *call = std::get_if<primec::HirCallExpr>(&expr.payload)) {
      calledDefs.push_back(call->calleeDefId);
    }
  }
  REQUIRE(calledDefs.size() >= 2);
  CHECK(calledDefs[0] != calledDefs[1]);
}

TEST_CASE("hir lowers closures collections and control flow into deterministic dumps") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), i32]
main() {
  [i32] offset{5}
  addOffset{[offset]([i32] x) { return(x + offset) }}
  [vector<i32> mut] values{vector<i32>(1, 2, 3)}
  values.push(addOffset(4))

  [i32 mut] total{0}
  for([i32 mut] idx{0}, idx < values.count(), increment(idx), do() {
    assign(total, total + values[idx])
  })

  [i32 mut] bonus{0}
  [i32] step{2}
  repeat(step) {
    assign(bonus, bonus + 1)
  }

  [i32] picked{if(total > 0, then() { total + bonus }, else() { 0 })}
  [i32] matched{match(picked, case(0) { -1 }, else() { picked })}
  return(matched)
}
)";
  primec::HirModule hirA;
  primec::HirModule hirB;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hirA, error));
  CHECK(error.empty());
  REQUIRE(compileToVerifiedHir(source, hirB, error));
  CHECK(error.empty());

  const std::string dumpA = primec::formatHirModule(hirA);
  const std::string dumpB = primec::formatHirModule(hirB);
  CHECK(dumpA == dumpB);
  CHECK(dumpA.find("hir_module {") != std::string::npos);
  CHECK(dumpA.find("for ") != std::string::npos);
  CHECK(dumpA.find("repeat ") != std::string::npos);
  CHECK(dumpA.find("if ") != std::string::npos);
  CHECK(dumpA.find("match ") != std::string::npos);
  CHECK(dumpA.find("builtin.collection") != std::string::npos);
}

TEST_CASE("hir lowers result helpers try and on_error handlers") {
  const std::string source = R"(
import /std/file/*

[effects(io_out)]
handle_file_err([FileError] err) {
  print_line(err.status())
}

[i32, effects(io_out, file_read), on_error<FileError, /handle_file_err>]
read_status() {
  [File<Read>] handle{File<Read>("missing_hir_test_file.txt")?}
  return(1)
}

[i32, effects(io_out, file_read)]
main() {
  [Result<FileError>] okVal{Result.ok()}
  if(Result.error(okVal), then() {
    print_line(Result.why(okVal))
  }, else() { })
  return(read_status())
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));
  CHECK(error.empty());

  const primec::HirFunction *readFn = findHirFunctionByPath(hir, "/read_status");
  REQUIRE(readFn != nullptr);
  CHECK(readFn->onError.present);
  CHECK(hir.resolveSymbol(readFn->onError.handlerPathId) == "/handle_file_err");
  CHECK(readFn->onError.handlerDefId != primec::InvalidDefId);
}

TEST_CASE("hir carries published call targets of placed and folded nodes") {
  const std::string source = R"(
[i32]
twice([i32] value) {
  return(value + value)
}

[i32]
main() {
  [i32] x{twice(2)}
  if(x > 0) {
    return(1)
  } else {
    return(2)
  }
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));
  const primec::HirIndex index(hir);

  bool foundDirectCall = false;
  for (const primec::HirExpr &expr : hir.exprs) {
    const auto *call = std::get_if<primec::HirCallExpr>(&expr.payload);
    if (call == nullptr || hir.resolveSymbol(call->calleePathId) != "/twice") {
      continue;
    }
    foundDirectCall = true;
    const primec::HirResolvedCallTargets *targets = index.findCallTargets(expr.semanticNodeId);
    REQUIRE(targets != nullptr);
    CHECK(hir.resolveSymbol(targets->directPathId) == "/twice");
    CHECK(targets->methodPathId == primec::InvalidSymbolId);
    CHECK(targets->bridgeChoicePathId == primec::InvalidSymbolId);
  }
  CHECK(foundDirectCall);

  std::vector<std::string> unplacedPaths;
  for (const auto &entry : hir.unplacedCallTargets) {
    const primec::HirResolvedCallTargets *targets = index.findCallTargets(entry.first);
    REQUIRE(targets != nullptr);
    unplacedPaths.emplace_back(hir.resolveSymbol(targets->directPathId));
  }
  CHECK(std::find(unplacedPaths.begin(), unplacedPaths.end(), "/then") != unplacedPaths.end());
  CHECK(std::find(unplacedPaths.begin(), unplacedPaths.end(), "/else") != unplacedPaths.end());
  CHECK(index.findCallTargets(0) == nullptr);
}

TEST_CASE("hir carries method receiver and binding type texts in product spelling") {
  const std::string source = R"(
[struct]
Counter {
  [i32] count{1}

  [i32]
  doubled() {
    return(this.count + this.count)
  }
}

[i32]
main() {
  [auto] counter{Counter{3}}
  [i32] total{counter.doubled()}
  return(total)
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));

  bool foundMethodReceiver = false;
  for (const primec::HirExpr &expr : hir.exprs) {
    const primec::HirResolvedCallTargets *targets = nullptr;
    const primec::HirIndex index(hir);
    targets = index.findCallTargets(expr.semanticNodeId);
    if (targets == nullptr || targets->methodReceiverTypeTextId == primec::InvalidSymbolId) {
      continue;
    }
    foundMethodReceiver = true;
    CHECK(hir.resolveSymbol(targets->methodReceiverTypeTextId).find("Counter") !=
          std::string_view::npos);
  }
  CHECK(foundMethodReceiver);

  bool foundLocalAuto = false;
  bool foundBinding = false;
  for (const auto &entry : hir.publishedBindingTypes) {
    if (entry.second.hasLocalAutoFact) {
      foundLocalAuto =
          foundLocalAuto || hir.resolveSymbol(entry.second.localAutoTypeTextId).find("Counter") !=
                                std::string_view::npos;
    }
    if (entry.second.hasBindingFact) {
      foundBinding = foundBinding || hir.resolveSymbol(entry.second.bindingTypeTextId) == "i32";
    }
  }
  CHECK(foundLocalAuto);
  CHECK(foundBinding);
}

TEST_CASE("hir verifier rejects missing TypeId in HirExpr") {
  const std::string source = R"(
[i32]
main() {
  return(7)
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));

  REQUIRE_FALSE(hir.exprs.empty());
  hir.exprs.front().typeId = primec::InvalidTypeId;
  CHECK_FALSE(primec::verifyHirModule(hir, error));
  CHECK(error.find("invalid TypeId") != std::string::npos);
}

TEST_CASE("hir verifier rejects unresolved callee DefId and LocalId") {
  const std::string source = R"(
[i32]
helper([i32] x) {
  return(x + 1)
}

[i32]
main() {
  return(helper(4))
}
)";
  primec::HirModule hirCall;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hirCall, error));

  bool corruptedCall = false;
  for (primec::HirExpr &expr : hirCall.exprs) {
    if (auto *call = std::get_if<primec::HirCallExpr>(&expr.payload)) {
      call->calleeDefId = 999999;
      corruptedCall = true;
      break;
    }
  }
  REQUIRE(corruptedCall);
  CHECK_FALSE(primec::verifyHirModule(hirCall, error));
  CHECK(error.find("invalid calleeDefId") != std::string::npos);

  primec::HirModule hirLocal;
  REQUIRE(compileToVerifiedHir(source, hirLocal, error));
  bool corruptedLocal = false;
  for (primec::HirExpr &expr : hirLocal.exprs) {
    if (auto *loc = std::get_if<primec::HirLocalRefExpr>(&expr.payload)) {
      loc->localId = 999999;
      corruptedLocal = true;
      break;
    }
  }
  REQUIRE(corruptedLocal);
  CHECK_FALSE(primec::verifyHirModule(hirLocal, error));
  CHECK(error.find("unresolved LocalId") != std::string::npos);
}

TEST_CASE("hir verifier rejects out-of-range struct field and cycle graphs") {
  const std::string source = R"(
[struct]
Box {
  [i32] value{3}
}

[i32]
main() {
  [Box] b{Box{9}}
  return(b.value)
}
)";
  primec::HirModule hirField;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hirField, error));

  bool corruptedField = false;
  for (primec::HirExpr &expr : hirField.exprs) {
    if (auto *access = std::get_if<primec::HirFieldAccessExpr>(&expr.payload)) {
      access->fieldIndex = 42;
      corruptedField = true;
      break;
    }
  }
  REQUIRE(corruptedField);
  CHECK_FALSE(primec::verifyHirModule(hirField, error));
  CHECK(error.find("invalid struct/field reference") != std::string::npos);

  primec::HirModule hirCycle;
  REQUIRE(compileToVerifiedHir(source, hirCycle, error));
  bool createdCycle = false;
  for (size_t i = 0; i < hirCycle.exprs.size(); ++i) {
    if (auto *access = std::get_if<primec::HirFieldAccessExpr>(&hirCycle.exprs[i].payload)) {
      access->receiver = static_cast<primec::HirExprId>(i + 1);
      createdCycle = true;
      break;
    }
  }
  REQUIRE(createdCycle);
  CHECK_FALSE(primec::verifyHirModule(hirCycle, error));
  CHECK(error.find("cycle in HirExpr") != std::string::npos);
}

TEST_CASE("hir lowerer rejects unmonomorphized template definitions") {
  primec::Program program;
  primec::Definition def;
  def.name = "bad";
  def.fullPath = "/bad";
  def.templateArgs = {"T"};
  program.definitions.push_back(std::move(def));

  primec::SemanticProgram semanticProgram;
  semanticProgram.entryPath = "/bad";
  primec::HirModule hir;
  std::string error;
  CHECK_FALSE(primec::lowerAstToHir(program, semanticProgram, hir, error));
  CHECK(error.find("unmonomorphized template definition") != std::string::npos);
}

TEST_CASE("hir lowers out of order struct static fields sum unit constructors and match arms") {
  const std::string source = R"(
import /std/maybe/*
import /std/ui/events/*

[struct]
Filter() {
  [Key] wanted{Key.escape}
  [Maybe<i32>] cached{none}
}

[sum]
Shape {
  empty
  [i32] circle
}

[return<Shape>]
make_shape([i32] kind) {
  if(kind == 0i32) {
    return(Shape{empty})
  }
  return(Shape{[circle] kind})
}

[return<i32>]
eval_match([i32] x) {
  return(match(x, case(1i32) { 10i32 }, else() { 20i32 }))
}

[return<int>]
main() {
  [Filter] filter{Filter{}}
  [Shape mut] s{empty}
  s = make_shape(0i32)
  [i32] picked{pick(s) {
    empty { 1i32 }
    circle(r) { r }
  }}
  [Maybe<i32>] m{Maybe<i32>{none}}
  [i32] mv{pick(m) {
    none { 0i32 }
    some(v) { v }
  }}
  return(picked + mv + eval_match(1i32) + filter.wanted.code)
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));
  CHECK(error.empty());

  int sumConstructWithVariant = 0;
  for (const primec::HirExpr &expr : hir.exprs) {
    if (const auto *ctor = std::get_if<primec::HirConstructExpr>(&expr.payload)) {
      if (ctor->sumVariantIndex.has_value()) {
        ++sumConstructWithVariant;
      }
    }
  }
  CHECK(sumConstructWithVariant >= 3);

  const std::string dumped = primec::formatHirModule(hir);
  CHECK(dumped.find("variant#0 empty") != std::string::npos);
  CHECK(dumped.find("builtin.intrinsic /case") == std::string::npos);
  CHECK(dumped.find("builtin.intrinsic /circle") == std::string::npos);
}

TEST_CASE("hir lowers Result.map and_then and map2 inline lambdas") {
  const std::string source = R"(
import /std/result/*

[effects(io_err)]
log_err([FileError] err) {
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_err>]
main() {
  [i32] limit{5i32}
  [auto] m1{Result.map(Result.ok(7i32), [limit]([i32] value) {
    if(value > limit) {
      return(100i32)
    }
    return(value)
  })}
  [auto] m2{Result.and_then(m1, [](v) {
    return(Result.ok(v + 1i32))
  })}
  [auto] m3{Result.map2(m1, m2, [](a, b) {
    return(a + b)
  })}
  return(try(m3))
}
)";
  primec::HirModule hir;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, hir, error));
  CHECK(error.empty());

  int lambdaCount = 0;
  for (const primec::HirExpr &expr : hir.exprs) {
    if (const auto *lam = std::get_if<primec::HirLambdaExpr>(&expr.payload)) {
      ++lambdaCount;
      CHECK_FALSE(lam->paramLocalIds.empty());
      CHECK(lam->resultTypeId != primec::InvalidTypeId);
    }
  }
  CHECK(lambdaCount >= 3);
}

TEST_CASE("hir verifier rejects bad sum variant index and lambda metadata") {
  const std::string source = R"(
import /std/result/*

[sum]
Shape {
  empty
  [i32] circle
}

[return<int>]
main() {
  [Shape] s{Shape{empty}}
  [auto] mapped{Result.map(Result.ok(2i32), []([i32] v) { return(v + 1i32) })}
  return(0i32)
}
)";
  primec::HirModule hirVariant;
  std::string error;
  CAPTURE(error);
  REQUIRE(compileToVerifiedHir(source, hirVariant, error));
  bool corruptedVariant = false;
  for (primec::HirExpr &expr : hirVariant.exprs) {
    if (auto *ctor = std::get_if<primec::HirConstructExpr>(&expr.payload)) {
      if (ctor->sumVariantIndex.has_value()) {
        ctor->sumVariantIndex = 999u;
        corruptedVariant = true;
        break;
      }
    }
  }
  REQUIRE(corruptedVariant);
  CHECK_FALSE(primec::verifyHirModule(hirVariant, error));
  CHECK(error.find("sumVariantIndex out of range") != std::string::npos);

  primec::HirModule hirLambda;
  REQUIRE(compileToVerifiedHir(source, hirLambda, error));
  bool corruptedLambda = false;
  for (primec::HirExpr &expr : hirLambda.exprs) {
    if (auto *lam = std::get_if<primec::HirLambdaExpr>(&expr.payload)) {
      REQUIRE_FALSE(lam->paramLocalIds.empty());
      lam->paramLocalIds.front() = 999999;
      corruptedLambda = true;
      break;
    }
  }
  REQUIRE(corruptedLambda);
  CHECK_FALSE(primec::verifyHirModule(hirLambda, error));
  CHECK(error.find("unresolved paramLocalId in HirLambdaExpr") != std::string::npos);
}

TEST_CASE("hir captures field categories param defaults import aliases and preflight facts") {
  const std::string source = R"(
import /Helper

namespace Helper {
  [public i32]
  helper([i32] x{7}) {
    return(x)
  }
}

[struct]
DeviceState {
  [pod i32] tag{1}
  [handle i64] fd{2i64}
  [gpu_lane i32] lane{3}
}

[return<int>]
main() {
  [DeviceState] st{DeviceState{1, 2i64, 3}}
  return(st.tag + helper())
}
)";
  primec::HirModule hir;
  std::string error;
  CAPTURE(error);
  REQUIRE(compileToVerifiedHir(source, hir, error));
  CHECK(error.empty());

  const primec::HirStruct *st = findHirStructByPath(hir, "/DeviceState");
  REQUIRE(st != nullptr);
  REQUIRE(st->fields.size() == 3);
  CHECK(st->fields[0].category == primec::HirStructFieldCategory::Pod);
  CHECK(st->fields[1].category == primec::HirStructFieldCategory::Handle);
  CHECK(st->fields[2].category == primec::HirStructFieldCategory::GpuLane);

  const primec::HirFunction *helperFn = findHirFunctionByPath(hir, "/Helper/helper");
  REQUIRE(helperFn != nullptr);
  REQUIRE(helperFn->paramLocalIds.size() == 1);
  const primec::HirLocalDecl *param = helperFn->findLocal(helperFn->paramLocalIds.front());
  REQUIRE(param != nullptr);
  CHECK(param->defaultInitArgs.size() == 1);

  const primec::HirFunction *mainFn = findHirFunctionByPath(hir, "/main");
  REQUIRE(mainFn != nullptr);
  CHECK(mainFn->hasExplicitReturnTransform);
  CHECK(mainFn->hasResolvedEffects);

  const auto aliasKey = hir.symbols.lookup("helper");
  const auto aliasTarget = hir.symbols.lookup("/Helper/helper");
  REQUIRE(aliasKey.has_value());
  REQUIRE(aliasTarget.has_value());
  const auto aliasIt = hir.importAliasTargets.find(*aliasKey);
  REQUIRE(aliasIt != hir.importAliasTargets.end());
  CHECK(aliasIt->second == *aliasTarget);

  primec::HirModule badPreflight = hir;
  badPreflight.hasSoftwareNumericType = true;
  badPreflight.firstSoftwareNumericTypeId = primec::InvalidSymbolId;
  CHECK_FALSE(primec::verifyHirModule(badPreflight, error));
  CHECK(error.find("firstSoftwareNumericTypeId") != std::string::npos);

  primec::HirModule badReflection = hir;
  badReflection.hasRuntimeReflectionPath = true;
  badReflection.firstRuntimeReflectionPathId = primec::InvalidSymbolId;
  CHECK_FALSE(primec::verifyHirModule(badReflection, error));
  CHECK(error.find("firstRuntimeReflectionPathId") != std::string::npos);

  primec::HirModule badParamDefault = hir;
  bool mutatedDefault = false;
  for (primec::HirFunction &fn : badParamDefault.functions) {
    if (fn.id == helperFn->id) {
      fn.locals[helperFn->paramLocalIds.front() - 1].defaultInitArgs[0] = 999999;
      mutatedDefault = true;
      break;
    }
  }
  REQUIRE(mutatedDefault);
  CHECK_FALSE(primec::verifyHirModule(badParamDefault, error));
  CHECK(error.find("out-of-range HirExprId") != std::string::npos);
}

TEST_CASE("hir index finds every node by the semantic node id of its AST node") {
  const std::string source = R"(
[return<int>]
twice([i32] value) {
  [i32] doubled{plus(value, value)}
  return(doubled)
}

[return<int>]
main() {
  return(twice(4i32))
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirIndex index(module);
  CHECK(&index.module() == &module);

  size_t numberedExprs = 0;
  for (const primec::HirExpr &expr : module.exprs) {
    if (expr.semanticNodeId == 0) {
      continue;
    }
    ++numberedExprs;
    const primec::HirExpr *found = index.findExpr(expr.semanticNodeId);
    REQUIRE(found != nullptr);
    CHECK(found->semanticNodeId == expr.semanticNodeId);
  }
  CHECK(numberedExprs > 0);
  CHECK(index.exprCount() <= numberedExprs);

  const primec::HirFunction *twice = findHirFunctionByPath(module, "/twice");
  REQUIRE(twice != nullptr);
  size_t numberedLocals = 0;
  for (const primec::HirLocalDecl &local : twice->locals) {
    if (local.semanticNodeId == 0) {
      continue;
    }
    ++numberedLocals;
    const primec::HirLocalDecl *found = index.findLocal(local.semanticNodeId);
    REQUIRE(found != nullptr);
    CHECK(found->semanticNodeId == local.semanticNodeId);
  }
  CHECK(numberedLocals > 0);

  CHECK(index.findExpr(0) == nullptr);
  CHECK(index.findStmt(0xFFFFFFFFFFFFull) == nullptr);
  CHECK(index.findLocal(0xFFFFFFFFFFFFull) == nullptr);
}

TEST_CASE("hir lowers the call operands of a runtime contract under their contract node ids") {
  const std::string source = R"(
import /std/collections/vector

[return<int> require(count(values) > 0) effects(none)]
first_value([vector<int>] values) {
  return(at(values, 0))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<int> mut] values{}
  push(values, 41)
  return(first_value(values))
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirFunction *function = findHirFunctionByPath(module, "/first_value");
  REQUIRE(function != nullptr);
  REQUIRE(function->semanticNodeId != 0);
  const primec::HirIndex index(module);
  const primec::HirExpr *count =
      index.findExpr(primec::contractOperandNodeId(function->semanticNodeId, "require", 1, 1, 0));
  REQUIRE(count != nullptr);
  CHECK(module.types.canonicalText(count->typeId) == "i32");
  CHECK(index.findExpr(primec::contractOperandNodeId(
            function->semanticNodeId, "require", 1, 1, 1)) == nullptr);
}

TEST_CASE(
    "hir keeps a vector method call builtin and resolves call syntax to the generic instance") {
  // The method form of a vector helper is the builtin of the semantic product even when the call form of the same helper
  // makes the program instantiate the stdlib generic; the lowering of a method call is not routed to that instance.
  const std::string source = R"(
import /std/collections/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] viaCall{vector<i32>(10i32, 20i32, 30i32)}
  [vector<i32> mut] viaMethod{vector<i32>(10i32, 20i32, 30i32)}
  pop(viaCall)
  viaMethod.pop()
  reserve(viaCall, 8i32)
  viaMethod.reserve(8i32)
  push(viaCall, 40i32)
  viaMethod.push(40i32)
  remove_at(viaCall, 0i32)
  viaMethod.remove_at(0i32)
  remove_swap(viaCall, 0i32)
  viaMethod.remove_swap(0i32)
  count(viaCall)
  viaMethod.count()
  capacity(viaCall)
  viaMethod.capacity()
  clear(viaCall)
  viaMethod.clear()
  return(0i32)
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const std::string vec = "/std/collections/vector/";
  const std::vector<std::string> expected = {
      "call " + vec + "pop__tead9077f04525e0f",
      "builtin " + vec + "pop",
      "call " + vec + "reserve__tead9077f04525e0f",
      "builtin " + vec + "reserve",
      "call " + vec + "push__tead9077f04525e0f",
      "builtin " + vec + "push",
      "call " + vec + "remove_at__tead9077f04525e0f",
      "call " + vec + "remove_at__tead9077f04525e0f",
      "call " + vec + "remove_swap__tead9077f04525e0f",
      "call " + vec + "remove_swap__tead9077f04525e0f",
      "builtin " + vec + "count",
      "builtin " + vec + "count",
      "builtin " + vec + "capacity",
      "builtin " + vec + "capacity",
      "call " + vec + "clear__tead9077f04525e0f",
      "builtin " + vec + "clear",
  };
  CHECK(describeCallStatements(module, "/main") == expected);
}

TEST_CASE("hir indexes the at and count calls of a range for by their node ids") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] items{vector<i32>(1i32, 2i32, 3i32)}
  [i32 mut] total{0i32}
  for([i32] item : items) {
    total = total + item
  }
  return(total)
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  // The desugar builds `count(items)` at the position of the `for` and `at(items, index)` where the body reads the element.
  const size_t forOffset = source.find("for([i32]");
  REQUIRE(forOffset != std::string::npos);
  const auto forLine =
      static_cast<int32_t>(1 + std::count(source.begin(), source.begin() + forOffset, '\n'));
  const primec::HirIndex index(module);
  int found = 0;
  for (const primec::HirExpr &expr : module.exprs) {
    const auto *builtin = std::get_if<primec::HirBuiltinCallExpr>(&expr.payload);
    if (builtin == nullptr || (expr.span.line != forLine && expr.span.line != forLine + 1)) {
      continue;
    }
    const std::string_view name = module.resolveSymbol(builtin->builtinNameId);
    const auto endsWith = [&](std::string_view suffix) {
      return name.size() >= suffix.size() && name.substr(name.size() - suffix.size()) == suffix;
    };
    if (!endsWith("/at") && !endsWith("/count")) {
      continue;
    }
    ++found;
    CHECK(expr.semanticNodeId != 0);
    CHECK(index.findExpr(expr.semanticNodeId) == &expr);
  }
  CHECK(found == 2);
}

TEST_CASE("hir lowers the statements of a pick arm of a variant without a payload") {
  const std::string source = R"(
import /std/collections/*
import /std/text/*
import /std/maybe/*

[effects(heap_alloc), return<i32>]
text_arms([Maybe<i32>] m) {
  [String] r{pick(m) {
    none {
      [String mut] built{String{}}
      built.pushByte(convert<u8>(53i32))
      built
    }
    some(v) {
      [String mut] other{String{}}
      other
    }
  }}
  return(convert<i32>(r.byteAt(0i32)))
}

[effects(heap_alloc), return<int>]
main() {
  [Maybe<i32>] e{}
  return(text_arms(e))
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirPickExpr *pick = nullptr;
  for (const primec::HirExpr &expr : module.exprs) {
    if (const auto *candidate = std::get_if<primec::HirPickExpr>(&expr.payload)) {
      pick = candidate;
    }
  }
  REQUIRE(pick != nullptr);
  REQUIRE(pick->arms.size() == 2);
  const primec::HirExpr *noneBody = module.findExpr(pick->arms[0].body);
  REQUIRE(noneBody != nullptr);
  const auto *block = std::get_if<primec::HirBlockExpr>(&noneBody->payload);
  REQUIRE(block != nullptr);
  // The binding and the pushByte call, then the value `built`.
  CHECK(block->stmts.size() == 2);
  CHECK(block->valueExpr != primec::InvalidHirExprId);
  CHECK(module.types.canonicalText(noneBody->typeId) == "/std/text/String");
  const primec::HirIndex index(module);
  bool foundPushByte = false;
  for (const primec::HirExpr &expr : module.exprs) {
    const auto *call = std::get_if<primec::HirCallExpr>(&expr.payload);
    const primec::HirFunction *callee =
        call != nullptr ? module.findFunction(call->calleeDefId) : nullptr;
    if (callee != nullptr &&
        module.resolveSymbol(callee->fullPathId) == "/std/text/String/pushByte" &&
        expr.semanticNodeId != 0 && index.findExpr(expr.semanticNodeId) == &expr) {
      foundPushByte = true;
    }
  }
  CHECK(foundPushByte);
}

TEST_CASE("hir spells the canonical path of a builtin collection type as the builtin type") {
  const std::string source = R"(
import /std/collections/*

[return<int> effects(heap_alloc)]
main() {
  [/std/collections/map<i32, string>] table{map<i32, string>(1i32, "hello"utf8)}
  [/std/collections/vector<i32>] items{vector<i32>(1i32)}
  return(plus(table.count(), items.count()))
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirFunction *function = findHirFunctionByPath(module, "/main");
  REQUIRE(function != nullptr);
  bool sawTable = false;
  bool sawItems = false;
  for (const primec::HirLocalDecl &local : function->locals) {
    const std::string_view name = module.resolveSymbol(local.nameId);
    if (name == "table") {
      sawTable = true;
      CHECK(module.typeText(local.typeId) == "map<i32, string>");
    } else if (name == "items") {
      sawItems = true;
      CHECK(module.typeText(local.typeId) == "vector<i32>");
    }
  }
  CHECK(sawTable);
  CHECK(sawItems);
}

TEST_CASE("hir types the construction soa<T>(..) as the soa") {
  const std::string source = R"(
[struct reflect]
Particle() {
  [i32] x{0}
}

[effects(heap_alloc), return<int>]
main() {
  [soa<Particle>] values{soa<Particle>(Particle(1), Particle(2))}
  return(0)
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  bool sawSoaConstruction = false;
  for (const primec::HirExpr &expr : module.exprs) {
    if (module.typeText(expr.typeId) == "soa</Particle>") {
      sawSoaConstruction = true;
    }
    const bool isElementConstruction =
        module.typeText(expr.typeId) == "/Particle" &&
        std::holds_alternative<primec::HirConstructExpr>(expr.payload);
    const bool isElementType = module.typeText(expr.typeId) == "/Particle";
    CHECK(isElementType == isElementConstruction);
  }
  CHECK(sawSoaConstruction);
}

TEST_CASE("hir types File<Read>(..) next to a user struct File as the handle") {
  const std::string source = R"(
import /std/file/*

[struct]
File() {
  [i32] id{7}
}

[effects(file_read), return<int>]
main() {
  [Result<File<Read>, FileError>] opened{File<Read>("probe.txt")}
  return(0)
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  bool sawHandleConstruction = false;
  for (const primec::HirExpr &expr : module.exprs) {
    if (std::holds_alternative<primec::HirConstructExpr>(expr.payload) &&
        module.typeText(expr.typeId) == "File<Read>") {
      sawHandleConstruction = true;
    }
  }
  CHECK(sawHandleConstruction);
}

TEST_CASE("hir lowers a pick arm that is one plain expression as the value of the arm") {
  const std::string source = R"(
import /std/maybe/*
import /std/collections/*

[effects(heap_alloc), return<Maybe<vector<i32>>>]
get_values([i32] first) {
  if(first < 0i32) {
    return(none<vector<i32>>())
  }
  [vector<i32> mut] values{vector<i32>{}}
  values.push(first)
  return(some<vector<i32>>(values))
}

[effects(heap_alloc), return<int>]
main() {
  [vector<i32>] kept{pick(get_values(7i32)) { none { vector<i32>{} } some(values) { values } }}
  return(kept.count())
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirPickExpr *pick = nullptr;
  for (const primec::HirExpr &expr : module.exprs) {
    if (const auto *candidate = std::get_if<primec::HirPickExpr>(&expr.payload)) {
      pick = candidate;
    }
  }
  REQUIRE(pick != nullptr);
  REQUIRE(pick->arms.size() == 2);
  const primec::HirExpr *noneBody = module.findExpr(pick->arms[0].body);
  REQUIRE(noneBody != nullptr);
  const auto *block = std::get_if<primec::HirBlockExpr>(&noneBody->payload);
  REQUIRE(block != nullptr);
  CHECK(block->stmts.empty());
  REQUIRE(block->valueExpr != primec::InvalidHirExprId);
  const primec::HirExpr *value = module.findExpr(block->valueExpr);
  REQUIRE(value != nullptr);
  CHECK(module.typeText(value->typeId) == "vector<i32>");
  CHECK(module.typeText(noneBody->typeId) == "vector<i32>");
  // The value is a node the index finds by its semantic node id.
  const primec::HirIndex index(module);
  CHECK(value->semanticNodeId != 0);
  CHECK(index.findExpr(value->semanticNodeId) == value);
}

TEST_CASE("hir types the index of a range for over a call as i32 and its hidden range as the call "
          "result") {
  const std::string source = R"(
import /std/collections/vector

[return<vector<int>> effects(heap_alloc)]
squares([i32] n) {
  [vector<int> mut] out{}
  push(out, n)
  return(out)
}

[return<int> effects(heap_alloc)]
main() {
  [i32 mut] sum{0}
  for([i32] square : squares(4)) {
    sum = sum + square
  }
  return(sum)
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirFunction *function = findHirFunctionByPath(module, "/main");
  REQUIRE(function != nullptr);
  bool sawIndex = false;
  bool sawItems = false;
  for (const primec::HirLocalDecl &local : function->locals) {
    const std::string_view name = module.resolveSymbol(local.nameId);
    if (name == "__range_for_index_0") {
      sawIndex = true;
      CHECK(module.typeText(local.typeId) == "i32");
    } else if (name == "__range_for_items_0") {
      sawItems = true;
      CHECK(module.typeText(local.typeId) == "vector<i32>");
    }
  }
  CHECK(sawIndex);
  CHECK(sawItems);
}

TEST_CASE("hir types an index into the wait result of a Task<Vector<T>> as the element") {
  const std::string source = R"(
import /std/collections/*

[return<Vector<i32>> effects(heap_alloc)]
make_numbers([i32] count) {
  [Vector<i32> mut] out{/std/collections/vector/vector<i32>()}
  [i32 mut] i{0i32}
  while(i < count) {
    out.push(i * 3i32)
    i = i + 1i32
  }
  return(out)
}

[return<int> effects(task, heap_alloc)]
main() {
  [Task<Vector<i32>>] b{[spawn] make_numbers(6i32)}
  [i32] nb{wait(b)[2i32]}
  return(nb)
}
)";
  primec::HirModule module;
  std::string error;
  REQUIRE(compileToVerifiedHir(source, module, error));
  const primec::HirFunction *function = findHirFunctionByPath(module, "/main");
  REQUIRE(function != nullptr);
  bool sawIndex = false;
  for (const primec::HirExpr &expr : module.exprs) {
    const auto *call = std::get_if<primec::HirBuiltinCallExpr>(&expr.payload);
    if (call == nullptr || call->args.size() != 2 ||
        module.resolveSymbol(call->builtinNameId).find("/at") == std::string_view::npos) {
      continue;
    }
    const primec::HirExpr *receiver = module.findExpr(call->args.front());
    if (receiver == nullptr ||
        module.typeText(receiver->typeId).find("/Vector__t") == std::string_view::npos) {
      continue;
    }
    sawIndex = true;
    CHECK(module.typeText(expr.typeId) == "i32");
  }
  CHECK(sawIndex);
}

TEST_CASE("hir function marks a return transform that spells a builtin map") {
  const std::string source = R"(import /std/collections/*

[return<map<i32, i32>> effects(heap_alloc)]
make_table([i32] value) {
  [map<i32, i32>] out{map<i32, i32>(1i32, value, 3i32, 4i32)}
  return(out)
}

[return<vector<i32>> effects(heap_alloc)]
make_numbers([i32] value) {
  [vector<i32>] out{vector<i32>(value, 2i32)}
  return(out)
}

[return<int> effects(heap_alloc)]
main() {
  make_table(9i32)
  make_numbers(3i32)
  return(0i32)
}
)";
  primec::HirModule hir;
  std::string error;
  CAPTURE(error);
  REQUIRE(compileToVerifiedHir(source, hir, error));

  const primec::HirFunction *tableFn = findHirFunctionByPath(hir, "/make_table");
  REQUIRE(tableFn != nullptr);
  CHECK(tableFn->returnsBuiltinMap);
  const primec::HirFunction *numbersFn = findHirFunctionByPath(hir, "/make_numbers");
  REQUIRE(numbersFn != nullptr);
  CHECK_FALSE(numbersFn->returnsBuiltinMap);
  const primec::HirFunction *mainFn = findHirFunctionByPath(hir, "/main");
  REQUIRE(mainFn != nullptr);
  CHECK_FALSE(mainFn->returnsBuiltinMap);
}

TEST_CASE("hir locals record whether a binding spells its type") {
  const std::string source = R"([struct]
Box() {
  [i32] size{3i32}
  [mut] extra{4i32}
}

[return<int>]
sum_up([i32] spelled) {
  [i32 mut] explicitLocal{1i32}
  [mut] deducedLocal{2i32}
  [auto] autoLocal{3i32}
  return(spelled + explicitLocal + deducedLocal + autoLocal)
}

[return<int>]
main() {
  return(sum_up(1i32))
}
)";
  primec::HirModule hir;
  std::string error;
  CAPTURE(error);
  REQUIRE(compileToVerifiedHir(source, hir, error));

  const primec::HirFunction *mainFn = findHirFunctionByPath(hir, "/sum_up");
  REQUIRE(mainFn != nullptr);
  const auto flagOf = [&](const char *name) {
    for (const primec::HirLocalDecl &local : mainFn->locals) {
      if (hir.symbols.resolve(local.nameId) == name) {
        return local.hasExplicitType;
      }
    }
    FAIL("no local named " << name);
    return false;
  };
  CHECK(flagOf("spelled"));
  CHECK(flagOf("explicitLocal"));
  CHECK_FALSE(flagOf("deducedLocal"));
  CHECK_FALSE(flagOf("autoLocal"));
}

TEST_SUITE_END();
