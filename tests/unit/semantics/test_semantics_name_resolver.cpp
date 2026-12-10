#include "third_party/doctest.h"

#include "tests/support/semantics/NameResolver.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

TEST_SUITE_BEGIN("primestruct.semantics.name_resolver");

namespace {

using primec::Definition;
using primec::Expr;
using primec::Program;
using primec::Transform;
using primec::semantics::BindingInfo;
using primec::semantics::buildSemanticValidationPlan;
using primec::semantics::NameResolver;
using primec::semantics::NameResolverHost;
using primec::semantics::ParameterInfo;
using primec::semantics::ResultTypeInfo;
using primec::semantics::ReturnKind;
using primec::semantics::SemanticDiagnostics;
using primec::semantics::SemanticValidationPlan;
using primec::semantics::SemanticValidatorState;

struct NameResolverTestHarness {
  Program program;
  std::string entryPath = "/main";
  std::string error;
  std::vector<std::string> defaultEffects = {"io_out"};
  std::vector<std::string> entryDefaultEffects = {"io_out"};
  std::shared_ptr<const SemanticValidationPlan> plan;
  std::unique_ptr<SemanticValidatorState> state;
  std::unique_ptr<SemanticDiagnostics> diagnostics;

  NameResolver makeResolver() {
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
    for (const auto &def : program.definitions) {
      state->defMap.emplace(def.fullPath, &def);
      state->publicDefinitions.insert(def.fullPath);
    }
    return NameResolver(
        *state,
        *diagnostics,
        NameResolverHost{
            [](const Expr &,
               const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &) {
              return ReturnKind::Unknown;
            },
            [](const Expr &,
               const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &) { return std::string(); },
            [](const Definition &, BindingInfo &) { return false; },
            [](const Expr &,
               const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               std::string &) { return false; },
            [](const Expr &,
               const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               BindingInfo &,
               const Expr *) { return false; },
            [](const Expr &,
               const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               BindingInfo &,
               const Expr *) { return false; },
            [](const std::string &, BindingInfo &) { return false; },
            [](const Definition &) { return true; },
            []() { return false; },
            [](const Definition &, const Expr &, BindingInfo &) { return false; },
            [](const Expr &,
               const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               ResultTypeInfo &) { return false; },
            [](const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               const Expr &,
               BindingInfo &,
               bool &) { return false; },
            [](const Expr &, BindingInfo &) { return false; },
            [](const Expr &) { return false; },
            [](const std::string &) { return false; },
            [](const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               const Expr &,
               const std::string &,
               std::string &) { return false; },
            [](const std::vector<ParameterInfo> &,
               const std::unordered_map<std::string, BindingInfo> &,
               const Expr &) { return false; },
        });
  }
};

Definition makeDef(const std::string &fullPath, const std::string &nsPrefix = "") {
  Definition def;
  def.fullPath = fullPath;
  const std::size_t slash = fullPath.find_last_of('/');
  def.name = slash == std::string::npos ? fullPath : fullPath.substr(slash + 1);
  def.namespacePrefix = nsPrefix.empty() && slash != std::string::npos && slash > 0
                            ? fullPath.substr(0, slash)
                            : nsPrefix;
  return def;
}

} // namespace

TEST_CASE("NameResolver builds direct and ambiguous import aliases standalone") {
  NameResolverTestHarness harness;
  harness.program.sourceImports = {"/alpha/helper"};
  harness.program.imports = {"/alpha/*"};
  harness.program.definitions.push_back(makeDef("/main"));
  harness.program.definitions.push_back(makeDef("/alpha/helper"));

  NameResolver resolver = harness.makeResolver();
  REQUIRE(resolver.buildImportAliases());
  CHECK(resolver.importAliases().at("helper") == "/alpha/helper");
  CHECK(resolver.directImportAliases().at("helper") == "/alpha/helper");
  CHECK(resolver.hasDefinitionPath("/alpha/helper"));
  CHECK(resolver.hasDefinitionFamilyPath("/alpha/helper"));

  Expr call;
  call.setKind(Expr::Kind::Call);
  call.setName("helper");
  CHECK(resolver.resolveCalleePath(call) == "/alpha/helper");
  CHECK(harness.error.empty());
}

TEST_CASE("NameResolver tracks math imports and overload family indexes") {
  NameResolverTestHarness harness;
  harness.program.imports = {"/std/math/sin"};
  harness.program.definitions.push_back(makeDef("/main"));
  harness.program.definitions.push_back(makeDef("/work__t0", ""));
  harness.program.definitions.push_back(makeDef("/work__ov1", ""));

  NameResolver resolver = harness.makeResolver();
  CHECK(resolver.hasAnyMathImport());
  CHECK(resolver.isMathBuiltinImport("sin"));
  CHECK(resolver.allowMathBareName("sin"));
  CHECK_FALSE(resolver.allowMathBareName("/std/math/sin"));

  resolver.rebuildCallResolutionFamilyIndexes();
  CHECK(resolver.uniqueSpecializationPathCount() == 1);
  CHECK(resolver.overloadFamilyBasePathCount() == 1);
  CHECK(resolver.uniqueSpecializationPathByBase().at("/work") == "/work__t0");
  CHECK(resolver.definitionsMatchingPathOrSpecialization("/work").size() == 2);
}

TEST_CASE("NameResolver normalizes collection method and type paths") {
  NameResolverTestHarness harness;
  harness.program.definitions.push_back(makeDef("/main"));
  NameResolver resolver = harness.makeResolver();

  CHECK(resolver.normalizeCollectionTypePath("vector") == "/vector");
  CHECK(resolver.normalizeCollectionTypePath("map") == "/map");
  CHECK(resolver.normalizeCollectionMethodName("/std/collections/vector/count") == "count");
}

TEST_SUITE_END();
