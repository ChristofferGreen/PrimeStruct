#include "third_party/doctest.h"

#include "primec/frontend/SemanticProduct.h"

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.fixed_width_scalars");

namespace {

// Runs the compile pipeline on `source`; `lower` also lowers it to IR (the VM emit), otherwise it stops after semantics.
bool compileSource(const std::string &source, bool lower, std::string &error) {
  const std::filesystem::path path = makeTempSemanticSourcePath();
  {
    std::ofstream file(path);
    file << source;
  }
  primec::Options options;
  options.inputPath = path.string();
  options.entryPath = "/main";
  options.emitKind = lower ? "vm" : "native";
  options.wasmProfile = "wasi";
  options.defaultEffects = {"io_out", "io_err"};
  options.entryDefaultEffects = {"io_out", "io_err"};
  if (!lower) {
    options.dumpStage = "ast_semantic";
  }
  applySemanticsCompilePipelineSemanticProductIntentForTesting(
      options, SemanticsCompilePipelineSemanticProductIntentForTesting::SkipForNonConsumingPath);
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);
  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error, nullptr);
  std::error_code ec;
  std::filesystem::remove(path, ec);
  return ok;
}

// Validates `body` as the body of `main`; the error lands in `error`.
bool validateMain(const std::string &body, std::string &error, const std::string &prelude = "") {
  return compileSource(prelude + "\n[return<int>]\nmain() {\n" + body + "\n}\n", false, error);
}

} // namespace

TEST_CASE("fixed-width scalars accept bindings in range") {
  for (const char *typeName : {"i8", "i16", "u16", "u32"}) {
    std::string error;
    const std::string body = std::string("  [") + typeName + "] a{5}\n  return(0)";
    CHECK_MESSAGE(validateMain(body, error), typeName << ": " << error);
  }
}

TEST_CASE("fixed-width scalars accept the edges of their range") {
  std::string error;
  CHECK(validateMain("  [i8] a{-128}\n  [i8] b{127}\n  return(0)", error));
  CHECK(validateMain("  [i16] a{-32768}\n  [i16] b{32767}\n  return(0)", error));
  CHECK(validateMain("  [u16] a{0}\n  [u16] b{65535}\n  return(0)", error));
  CHECK(validateMain("  [u32] a{0}\n  [u32] b{4294967295}\n  return(0)", error));
}

TEST_CASE("fixed-width scalar literal suffixes parse") {
  std::string error;
  CHECK(validateMain(
      "  [i8] a{5i8}\n  [i16] b{5i16}\n  [u16] c{5u16}\n  [u32] d{5u32}\n  return(0)", error));
}

TEST_CASE("fixed-width scalars reject out of range literals") {
  std::string error;
  CHECK_FALSE(validateMain("  [i8] a{128}\n  return(0)", error));
  CHECK(error.find("does not fit i8") != std::string::npos);
  CHECK_FALSE(validateMain("  [i16] a{40000}\n  return(0)", error));
  CHECK(error.find("does not fit i16") != std::string::npos);
  CHECK_FALSE(validateMain("  [u16] a{65536}\n  return(0)", error));
  CHECK(error.find("does not fit u16") != std::string::npos);
  CHECK_FALSE(validateMain("  [u32] a{4294967296}\n  return(0)", error));
  CHECK(error.find("does not fit u32") != std::string::npos);
  CHECK_FALSE(validateMain("  [u16] a{-1}\n  return(0)", error));
}

TEST_CASE("fixed-width scalar suffix literals reject out of range values") {
  std::string error;
  CHECK_FALSE(validateMain("  [i8] a{200i8}\n  return(0)", error));
  CHECK(error.find("i8 literal out of range") != std::string::npos);
  CHECK_FALSE(validateMain("  [u16] a{70000u16}\n  return(0)", error));
  CHECK(error.find("u16 literal out of range") != std::string::npos);
  CHECK_FALSE(validateMain("  [u32] a{4294967296u32}\n  return(0)", error));
  CHECK(error.find("u32 literal out of range") != std::string::npos);
}

TEST_CASE("fixed-width scalars work as parameters and returns") {
  std::string error;
  const std::string prelude = "[i16]\nkeep([i16] value) {\n  return(value)\n}\n";
  CHECK(validateMain("  [i16] a{keep(3)}\n  return(0)", error, prelude));
}

TEST_CASE("fixed-width scalars reject a mixed width operand") {
  std::string error;
  CHECK_FALSE(validateMain("  [i8] a{1}\n  [i16] b{2}\n  return(convert<i32>(plus(a, b)))", error));
  CHECK_FALSE(
      validateMain("  [u16] a{1}\n  [u32] b{2}\n  return(convert<i32>(plus(a, b)))", error));
  CHECK_FALSE(
      validateMain("  [u32] a{1}\n  [i32] b{2}\n  return(convert<i32>(plus(a, b)))", error));
}

TEST_CASE("fixed-width scalars convert to and from every scalar") {
  for (const char *typeName : {"i8", "i16", "u16", "u32"}) {
    for (const char *other : {"i32", "i64", "u64", "u8", "f32"}) {
      std::string error;
      const std::string to = std::string("  [") + other + "] x{1}\n  [" + typeName +
                             "] y{convert<" + typeName + ">(x)}\n  return(0)";
      CHECK_MESSAGE(validateMain(to, error),
                    "to " << typeName << " from " << other << ": " << error);
      const std::string from = std::string("  [") + typeName + "] x{1}\n  [" + other +
                               "] y{convert<" + other + ">(x)}\n  return(0)";
      CHECK_MESSAGE(validateMain(from, error),
                    "from " << typeName << " to " << other << ": " << error);
    }
  }
}

TEST_CASE("fixed-width scalars compare within one width") {
  std::string error;
  for (const char *typeName : {"i8", "i16", "u16", "u32"}) {
    const std::string body =
        std::string("  [") + typeName + "] a{1}\n  [" + typeName +
        "] b{2}\n  [bool] c{less_than(a, b)}\n  [bool] d{equal(a, b)}\n  return(0)";
    CHECK_MESSAGE(validateMain(body, error), typeName << ": " << error);
  }
  CHECK_FALSE(
      validateMain("  [i8] a{1}\n  [i16] b{2}\n  [bool] c{less_than(a, b)}\n  return(0)", error));
}

TEST_CASE("the semantic product publishes the binding type text of each fixed-width scalar") {
  const std::string source = R"(
[return<int>]
main() {
  [i8] a{5i8}
  [i16] b{5i16}
  [u16] c{5u16}
  [u32] d{5u32}
  return(0i32)
}
)";
  auto program = parseProgram(source);
  primec::Semantics semantics;
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  std::string error;
  primec::SemanticProgram semanticProgram;
  REQUIRE(semantics.validate(
      program, "/main", error, defaults, defaults, {}, nullptr, false, &semanticProgram));
  const auto publishedType = [&](const std::string &name) {
    for (const primec::SemanticProgramBindingFact &fact : semanticProgram.bindingFacts) {
      const std::string factName = fact.nameId == primec::InvalidSymbolId
                                       ? fact.name
                                       : std::string(primec::semanticProgramResolveCallTargetString(
                                             semanticProgram, fact.nameId));
      if (factName == name) {
        return fact.bindingTypeTextId == primec::InvalidSymbolId
                   ? fact.bindingTypeText
                   : std::string(primec::semanticProgramResolveCallTargetString(
                         semanticProgram, fact.bindingTypeTextId));
      }
    }
    return std::string("<none>");
  };
  CHECK(publishedType("a") == "i8");
  CHECK(publishedType("b") == "i16");
  CHECK(publishedType("c") == "u16");
  CHECK(publishedType("d") == "u32");
}

TEST_SUITE_END();
