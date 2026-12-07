#include "primec/support/TextFilterPipeline.h"

#include "third_party/doctest.h"

TEST_SUITE_BEGIN("primestruct.text_filters.pipeline.basics");

TEST_CASE("pipeline passes through text") {
  const std::string source = "import</std>\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("pipeline preserves quoted import paths") {
  const std::string source = "import<\"/std/io\">\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("pipeline no longer treats legacy include paths as import directives") {
  const std::string source = "include<\"/std/io\">\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"implicit-utf8"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("\"/std/io\"utf8") != std::string::npos);
}

TEST_CASE("pipeline no longer preserves versioned legacy include payload strings") {
  const std::string source =
      "include<version=\"1.2\", \"/std/io\">\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"implicit-utf8"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("\"1.2\"utf8") != std::string::npos);
  CHECK(output.find("\"/std/io\"utf8") != std::string::npos);
}

TEST_CASE("pipeline preserves import with version attribute") {
  const std::string source =
      "import<\"/std/io\", version=\"1.2\">\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("pipeline preserves import with comments") {
  const std::string source =
      "import /* comment */ <\"/std/io\">\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("pipeline preserves import with tight comment") {
  const std::string source =
      "import/* comment */<\"/std/io\">\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("pipeline preserves import with payload comments") {
  const std::string source =
      "import</std/io /* > should be ignored */>\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("implicit-utf8 runs in import-like paths") {
  const std::string source = "main(){ /path/import<\"hello\"> }\n";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"implicit-utf8"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("\"hello\"utf8") != std::string::npos);
}

TEST_CASE("pipeline preserves single-quoted import paths") {
  const std::string source = "import<'/std\\\\'>\n[return<int>]\nmain(){ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("pipeline preserves line comments") {
  const std::string source = "main(){ value(1i32)// a+b should stay\n return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("// a+b should stay") != std::string::npos);
  CHECK(output.find("plus(a, b)") == std::string::npos);
}

TEST_CASE("filters ignore line comments") {
  const std::string source =
      "main(){\n"
      "  value(1i32)// a+b and array<i32>{1i32,2i32} should stay\n"
      "  return(1i32)\n"
      "}\n";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"collections", "operators", "implicit-utf8", "implicit-i32"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("// a+b and array<i32>{1i32,2i32} should stay") != std::string::npos);
  CHECK(output.find("plus(a, b)") == std::string::npos);
  CHECK(output.find("array<i32>(1i32,2i32)") == std::string::npos);
}

TEST_CASE("pipeline preserves block comments") {
  const std::string source = "main(){ /* a*b should stay */ return(1i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("/* a*b should stay */") != std::string::npos);
  CHECK(output.find("multiply(a, b)") == std::string::npos);
}

TEST_CASE("filters ignore block comments") {
  const std::string source =
      "main(){\n"
      "  /* a*b and \"raw\" should stay */\n"
      "  return(1i32)\n"
      "}\n";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"collections", "operators", "implicit-utf8", "implicit-i32"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("/* a*b and \"raw\" should stay */") != std::string::npos);
  CHECK(output.find("multiply(a, b)") == std::string::npos);
  CHECK(output.find("\"raw\"utf8") == std::string::npos);
}

TEST_CASE("append_operators only modifies opted-in lists") {
  const std::string source = R"(
[return<int>]
main(){ return(1i32+2i32) }

[append_operators return<int>]
helper(){ return(1i32+2i32) }
)";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"append_operators"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("[return<int> operators]") == std::string::npos);
  CHECK(output.find("[append_operators return<int> operators]") != std::string::npos);
}

TEST_CASE("append_operators does not duplicate operators") {
  const std::string source = R"(
[append_operators operators return<int>]
main(){ return(1i32+2i32) }
)";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {"append_operators"};
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("[append_operators operators return<int> operators]") == std::string::npos);
  CHECK(output.find("[append_operators operators return<int>]") != std::string::npos);
}

TEST_CASE("pipeline isolates lambda bodies from transforms") {
  const std::string source = R"(
[operators]
main() {
  return(1i32+2i32)
  return([]([i32] value){ return(value+3i32) })
}
)";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters.clear();
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("plus(1i32, 2i32)") != std::string::npos);
  CHECK(output.find("value+3i32") != std::string::npos);
}

TEST_CASE("pipeline rewrites operators around a labeled call value") {
  const std::string source = R"(
main() {
  [Pair] p{Pair{[a] five() + 1i32, [b] 2i32}}
  later = Win{[handle] h()}
  return(p.a)
}
)";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("[a] plus(five(), 1i32)") != std::string::npos);
  CHECK(output.find("assign(later, Win{[handle] h()})") != std::string::npos);
}

TEST_CASE("pipeline keeps a lambda in call arguments inside the assignment") {
  const std::string source = R"(
main() {
  a = apply([]([i32] x) { [i32] y{x + 1i32}
 return(y) }, 4i32)
}
)";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(a, apply(") != std::string::npos);
  CHECK(output.find("[i32] y{plus(x, 1i32)}") != std::string::npos);
}

TEST_CASE("import wildcard slash star does not swallow following transform envelopes") {
  const std::string source = "import /std/math/*\n\n"
                             "[operators]\n"
                             "main() {\n"
                             "  return(1 + 2)\n"
                             "}\n";
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters = {};
  std::string output;
  std::string error;
  REQUIRE(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("plus(1, 2)") != std::string::npos);

  const std::string appendSource = "import /std/math/*\n"
                                   "/* real block comment */\n"
                                   "[append_operators return<int>]\n"
                                   "main() { return(1i32 + 2i32) }\n";
  primec::TextFilterOptions appendOptions;
  appendOptions.enabledFilters = {"append_operators"};
  std::string appendOutput;
  std::string appendError;
  REQUIRE(pipeline.apply(appendSource, appendOutput, appendError, appendOptions));
  CHECK(appendError.empty());
  CHECK(appendOutput.find("[append_operators return<int> operators]") != std::string::npos);
}

TEST_CASE("pipeline fails cleanly on unterminated block comment") {
  const std::string source = "main() { /* unterminated\n  return(1i32)\n}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK_FALSE(pipeline.apply(source, output, error));
  CHECK(error.find("unterminated block comment") != std::string::npos);
}

TEST_CASE("pipeline passes an import without its closing angle through unchanged") {
  // The operator pass used to stop advancing on an `import<` with no `>` and never return.
  const std::string sources[] = {
      "import</std/io",
      "import</std/io\n[return<int>]\nmain(){ return(1i32) }\n",
  };
  for (const std::string &source : sources) {
    CAPTURE(source);
    primec::TextFilterPipeline pipeline;
    std::string output;
    std::string error;
    CHECK(pipeline.apply(source, output, error));
    CHECK(error.empty());
    CHECK(output == source);
  }
  // The truncated file of the original report also ends in an unterminated string.
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply("import<\"./tra", output, error));
  CHECK(error.empty());
  CHECK(output == "import<\"./tra");
}

TEST_CASE("pipeline keeps the source bytes of an invalid token") {
  // The lexer's invalid tokens carry a diagnostic as their text; the filtered
  // source keeps the original bytes so the parser reports them in place.
  const std::string sources[] = {
      "main(){ x(\"abc }",
      "main(){ x(\"abc\n  return(1)\n}\n",
      "main(){ return(1e+) }\n",
      "main(){ return(1_) }\n",
  };
  for (const std::string &source : sources) {
    CAPTURE(source);
    primec::TextFilterPipeline pipeline;
    std::string output;
    std::string error;
    CHECK(pipeline.apply(source, output, error));
    CHECK(error.empty());
    CHECK(output.find("unterminated string literal") == std::string::npos);
    CHECK(output.find("invalid float literal") == std::string::npos);
    CHECK(output.find("digit separator") == std::string::npos);
  }
}

TEST_SUITE_END();
