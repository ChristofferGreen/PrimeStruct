#include "third_party/doctest.h"

#include "tests/support/semantics/NameResolver.h"
#include "tests/support/semantics/TypeChecker.h"

#include <memory>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.semantics.type_checker");

namespace {

using primec::Definition;
using primec::Expr;
using primec::Program;
using primec::Transform;
using primec::semantics::BorrowChecker;
using primec::semantics::BorrowCheckerHost;
using primec::semantics::buildSemanticValidationPlan;
using primec::semantics::EffectCallerContext;
using primec::semantics::EffectChecker;
using primec::semantics::EffectCheckerHost;
using primec::semantics::expectedBindingTypeText;
using primec::semantics::getIfBlockEnvelopeValueExpr;
using primec::semantics::NameResolver;
using primec::semantics::NameResolverHost;
using primec::semantics::ReturnKind;
using primec::semantics::SemanticDiagnostics;
using primec::semantics::SemanticValidationPlan;
using primec::semantics::SemanticValidatorState;
using primec::semantics::TypeChecker;
using primec::semantics::typeNameForReturnKind;

struct TypeCheckerTestHarness {
  Program program;
  std::string entryPath = "/main";
  std::string error;
  std::vector<std::string> defaultEffects = {"io_out"};
  std::vector<std::string> entryDefaultEffects = {"io_out"};
  std::shared_ptr<const SemanticValidationPlan> plan;
  std::unique_ptr<SemanticValidatorState> state;
  std::unique_ptr<SemanticDiagnostics> diagnostics;
  std::unique_ptr<EffectChecker> effectChecker;
  std::unique_ptr<NameResolver> nameResolver;
  std::unique_ptr<BorrowChecker> borrowChecker;
  std::unique_ptr<TypeChecker> typeChecker;

  void build() {
    plan =
        std::make_shared<SemanticValidationPlan>(buildSemanticValidationPlan(program, entryPath));
    state = std::make_unique<SemanticValidatorState>(program,
                                                     entryPath,
                                                     defaultEffects,
                                                     entryDefaultEffects,
                                                     plan,
                                                     nullptr,
                                                     1,
                                                     false,
                                                     true,
                                                     true,
                                                     true);
    diagnostics = std::make_unique<SemanticDiagnostics>(error, nullptr, false);
    effectChecker = std::make_unique<EffectChecker>(EffectCheckerHost{
        state->program,
        state->defMap,
        state->paramsByDef,
        state->structNames,
        [this](const Expr &expr) { return nameResolver->resolveCalleePath(expr); },
        [this](const Expr &expr, std::string msg) {
          return diagnostics->failExprDiagnostic(expr, std::move(msg));
        },
        [this](const Definition &def, std::string msg) {
          return diagnostics->failDefinitionDiagnostic(def, std::move(msg));
        },
        [this](const primec::Execution &exec, std::string msg) {
          return diagnostics->failExecutionDiagnostic(exec, std::move(msg));
        },
        [this](std::string msg) {
          return diagnostics->failUncontextualizedDiagnostic(std::move(msg));
        },
    });
    nameResolver = std::make_unique<NameResolver>(
        *state,
        *diagnostics,
        NameResolverHost{
            [this](const Expr &expr,
                   const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals) {
              return typeChecker->inference().inferExprReturnKind(expr, params, locals);
            },
            [this](const Expr &expr,
                   const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals) {
              return typeChecker->inference().inferStructReturnPath(expr, params, locals);
            },
            [this](const Definition &def, primec::semantics::BindingInfo &bindingOut) {
              return typeChecker->inference().inferDefinitionReturnBinding(def, bindingOut);
            },
            [this](const Expr &expr,
                   const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   std::string &typeTextOut) {
              return typeChecker->inference().inferQueryExprTypeText(
                  expr, params, locals, typeTextOut);
            },
            [this](const Expr &initializer,
                   const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   primec::semantics::BindingInfo &bindingOut,
                   const Expr *bindingExpr) {
              return typeChecker->inference().inferBindingTypeFromInitializer(
                  initializer, params, locals, bindingOut, bindingExpr);
            },
            [this](const Expr &initializer,
                   const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   primec::semantics::BindingInfo &bindingOut,
                   const Expr *bindingExpr) {
              return typeChecker->inference().inferCallInitializerBinding(
                  initializer, params, locals, bindingOut, bindingExpr);
            },
            [this](const std::string &resolvedPath, primec::semantics::BindingInfo &bindingOut) {
              return typeChecker->inference().inferResolvedDirectCallBindingType(resolvedPath,
                                                                                 bindingOut);
            },
            [this](const Definition &def) {
              return typeChecker->inference().ensureDefinitionReturnKindReady(def);
            },
            [this]() { return !typeChecker->inference().queryTypeInferenceExprStackEmpty(); },
            [this](const Definition &structDef,
                   const Expr &fieldStmt,
                   primec::semantics::BindingInfo &bindingOut) {
              return typeChecker->inference().resolveStructFieldBinding(
                  structDef, fieldStmt, bindingOut);
            },
            [this](const Expr &expr,
                   const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   primec::semantics::ResultTypeInfo &out) {
              return typeChecker->inference().resolveResultTypeForExpr(expr, params, locals, out);
            },
            [this](const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   const Expr &storage,
                   primec::semantics::BindingInfo &bindingOut,
                   bool &resolvedOut) {
              return typeChecker->inference().resolveUninitializedStorageBinding(
                  params, locals, storage, bindingOut, resolvedOut);
            },
            [this](const Expr &initializer, primec::semantics::BindingInfo &bindingOut) {
              return typeChecker->exprs().inferExplicitSumConstructorBinding(initializer,
                                                                             bindingOut);
            },
            [this](const Expr &expr) {
              return typeChecker->exprs().isStructConstructorValueExpr(expr);
            },
            [this](const std::string &name) {
              return typeChecker->statements().isEntryArgsName(name);
            },
            [this](const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   const Expr &expr,
                   const std::string &builtinName,
                   std::string &helperPathOut) {
              return typeChecker->exprs().resolveReflectedStructEqualityHelperPath(
                  params, locals, expr, builtinName, helperPathOut);
            },
            [this](const std::vector<primec::semantics::ParameterInfo> &params,
                   const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
                   const Expr &expr) {
              return typeChecker->exprs().validateExpr(params, locals, expr);
            },
        });
    borrowChecker = std::make_unique<BorrowChecker>(BorrowCheckerHost{
        state->defMap,
        state->paramsByDef,
        state->structNames,
        state->sumNames,
        nameResolver->importAliases(),
        [this](const Expr &expr) { return nameResolver->resolveCalleePath(expr); },
        [this](const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               const Expr &expr,
               const std::string &candidatePath) {
          return nameResolver->resolveExprConcreteCallPath(params, locals, expr, candidatePath);
        },
        [this](const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               const std::string &callNs,
               const Expr &receiver,
               const std::string &methodName,
               std::string &resolvedOut,
               bool &isBuiltinOut) {
          return nameResolver->resolveMethodTarget(
              params, locals, callNs, receiver, methodName, resolvedOut, isBuiltinOut);
        },
        [this](std::string_view path) { return nameResolver->hasDefinitionFamilyPath(path); },
        [this](const Definition &structDef,
               const Expr &fieldStmt,
               primec::semantics::BindingInfo &bindingOut) {
          return typeChecker->inference().resolveStructFieldBinding(
              structDef, fieldStmt, bindingOut);
        },
        [this](const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               const Expr &receiver,
               const std::string &fieldName,
               primec::semantics::BindingInfo &bindingOut) {
          return nameResolver->resolveStructFieldBinding(
              params, locals, receiver, fieldName, bindingOut);
        },
        [this](const std::string &typeText, const std::string &nsPrefix) {
          return nameResolver->resolveSumDefinitionForTypeText(typeText, nsPrefix);
        },
        [this](const Expr &expr,
               const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals) {
          return typeChecker->inference().inferStructReturnPath(expr, params, locals);
        },
        [this](const Expr &expr,
               const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               std::string &typeTextOut) {
          return typeChecker->inference().inferQueryExprTypeText(expr, params, locals, typeTextOut);
        },
        [this](const Expr &initializer,
               const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               primec::semantics::BindingInfo &bindingOut) {
          return typeChecker->inference().inferCallInitializerBinding(
              initializer, params, locals, bindingOut);
        },
        [this](const Definition &def, primec::semantics::BindingInfo &bindingOut) {
          return typeChecker->inference().inferDefinitionReturnBinding(def, bindingOut);
        },
        [this](const Expr &expr,
               const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals) {
          return typeChecker->inference().inferExprReturnKind(expr, params, locals);
        },
        [](ReturnKind kind) { return typeNameForReturnKind(kind); },
        [](const primec::semantics::BindingInfo &binding) {
          return expectedBindingTypeText(binding);
        },
        [this](const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               const Expr &value,
               const std::string &expectedTypeText) {
          return typeChecker->exprs().valueTypeMismatch(params, locals, value, expectedTypeText);
        },
        [this](const std::string &typePath) {
          return nameResolver->normalizeCollectionTypePath(typePath);
        },
        [this](const std::string &left, const std::string &right, const std::string &nsPrefix) {
          return typeChecker->inference().errorTypesMatch(left, right, nsPrefix);
        },
        [this](const std::vector<primec::semantics::ParameterInfo> &params,
               const std::unordered_map<std::string, primec::semantics::BindingInfo> &locals,
               const Expr &expr,
               const std::vector<Expr> *enclosingStatements,
               std::size_t statementIndex) {
          return typeChecker->exprs().validateExpr(
              params, locals, expr, enclosingStatements, statementIndex);
        },
        [this](const Expr &candidate, std::string &nameOut) {
          return nameResolver->getVectorMutatorHelperName(candidate, nameOut);
        },
        [this](const Expr &expr, bool allowAnyName) {
          return nameResolver->getEnvelopeValueExpr(expr, allowAnyName);
        },
        [](const Expr &expr) { return getIfBlockEnvelopeValueExpr(expr); },
        [](const std::unordered_map<std::string, primec::semantics::BindingInfo> &,
           const std::string &) { return std::size_t{0}; },
        [this](const std::function<bool()> &fn) {
          return diagnostics->runWithPreservedDiagnostic(fn);
        },
        [this](const std::string &effect) {
          return effectChecker->requireEffect(
              effect,
              EffectCallerContext{
                  state->currentValidationState.context.activeEffects,
                  state->currentValidationState.context.definitionPath,
                  diagnostics->currentDefinition(),
                  diagnostics->currentExecution(),
              });
        },
        [](std::string_view, const Expr &, bool) {},
        [this](const Expr &expr, std::string msg) {
          return diagnostics->failExprDiagnostic(expr, std::move(msg));
        },
        [this](const Definition &def, std::string msg) {
          return diagnostics->failDefinitionDiagnostic(def, std::move(msg));
        },
        [this](std::string msg) {
          return diagnostics->failUncontextualizedDiagnostic(std::move(msg));
        },
    });
    typeChecker = std::make_unique<TypeChecker>(
        *state, *diagnostics, *nameResolver, *effectChecker, *borrowChecker, nullptr);
  }
};

Expr intLiteral(uint64_t value) {
  Expr expr;
  expr.setKind(Expr::Kind::Literal);
  expr.setLiteralValue(value);
  expr.intWidth = 32;
  expr.isUnsigned = false;
  return expr;
}

} // namespace

TEST_CASE("TypeChecker runs semantic passes directly without SemanticsValidator") {
  TypeCheckerTestHarness harness;

  Definition helper;
  helper.fullPath = "/compute";
  helper.name = "compute";
  Transform helperReturn;
  helperReturn.name = "return";
  helperReturn.templateArgs = {"i32"};
  helper.transforms.push_back(helperReturn);
  Expr retVal = intLiteral(7);
  helper.returnExpr = retVal;
  Expr helperRet;
  helperRet.setKind(Expr::Kind::Call);
  helperRet.setName("return");
  helperRet.mutableArgs().push_back(retVal);
  helper.statements.push_back(helperRet);
  helper.hasReturnStatement = true;

  Definition mainDef;
  mainDef.fullPath = "/main";
  mainDef.name = "main";
  Transform mainReturn;
  mainReturn.name = "return";
  mainReturn.templateArgs = {"i32"};
  mainDef.transforms.push_back(mainReturn);
  Expr callCompute;
  callCompute.setKind(Expr::Kind::Call);
  callCompute.setName("compute");
  mainDef.returnExpr = callCompute;
  Expr mainRet;
  mainRet.setKind(Expr::Kind::Call);
  mainRet.setName("return");
  mainRet.mutableArgs().push_back(callCompute);
  mainDef.statements.push_back(mainRet);
  mainDef.hasReturnStatement = true;

  harness.program.definitions = {helper, mainDef};
  harness.build();

  CHECK(harness.typeChecker->runPasses());
  CHECK(harness.error.empty());
  CHECK(harness.state->returnKinds.at("/main") == ReturnKind::Int);
  CHECK(harness.typeChecker->returnResolutionSnapshotForTesting().size() == 2);
}

TEST_CASE("TypeChecker reports diagnostics on missing entry or mismatched return type") {
  TypeCheckerTestHarness harness;
  Definition mainDef;
  mainDef.fullPath = "/main";
  mainDef.name = "main";
  Transform mainReturn;
  mainReturn.name = "return";
  mainReturn.templateArgs = {"bool"};
  mainDef.transforms.push_back(mainReturn);
  Expr badRetVal = intLiteral(42);
  mainDef.returnExpr = badRetVal;
  Expr mainRet;
  mainRet.setKind(Expr::Kind::Call);
  mainRet.setName("return");
  mainRet.mutableArgs().push_back(badRetVal);
  mainDef.statements.push_back(mainRet);
  mainDef.hasReturnStatement = true;

  harness.program.definitions = {mainDef};
  harness.build();

  CHECK_FALSE(harness.typeChecker->runPasses());
  CHECK_FALSE(harness.error.empty());
}

TEST_SUITE_END();
