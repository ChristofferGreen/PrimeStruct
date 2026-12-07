#include "primec/frontend/ImportResolver.h"
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace {
std::string writeTemp(const std::string &name, const std::string &contents) {
  const auto path = primec::testing::testScratchPath("imports_multiple/" + name);
  std::ofstream file(path);
  CHECK(file.good());
  file << contents;
  CHECK(file.good());
  return path.string();
}
} // namespace

TEST_SUITE_BEGIN("primestruct.imports.multiple");

TEST_CASE("expands multiple import paths") {
  const std::string libA = writeTemp("lib_multi_a.prime", "// LIB_A\n[return<int>]\nhelper_a(){ return(1i32) }\n");
  const std::string libB = writeTemp("lib_multi_b.prime", "// LIB_B\n[return<int>]\nhelper_b(){ return(2i32) }\n");
  const std::string srcPath = writeTemp("main_multi.prime",
                                        "import<\"" + libA + "\"; \"" + libB + "\",>\n"
                                        "[return<int>]\nmain(){ return(helper_a()) }\n");

  std::string source;
  std::string error;
  primec::ImportResolver resolver;
  CHECK(resolver.expandImports(srcPath, source, error));
  CHECK(error.empty());
  CHECK(source.find("LIB_A") != std::string::npos);
  CHECK(source.find("LIB_B") != std::string::npos);
}

TEST_CASE("expands whitespace-separated import paths") {
  const std::string libA = writeTemp("lib_ws_a.prime", "// LIB_WS_A\n[return<int>]\nhelper_a(){ return(1i32) }\n");
  const std::string libB = writeTemp("lib_ws_b.prime", "// LIB_WS_B\n[return<int>]\nhelper_b(){ return(2i32) }\n");
  const std::string srcPath = writeTemp(
      "main_ws_multiple.prime", "import<\"" + libA + "\" \"" + libB + "\">\n[return<int>]\nmain(){ return(helper_a()) }\n");

  std::string source;
  std::string error;
  primec::ImportResolver resolver;
  CHECK(resolver.expandImports(srcPath, source, error));
  CHECK(error.empty());
  CHECK(source.find("LIB_WS_A") != std::string::npos);
  CHECK(source.find("LIB_WS_B") != std::string::npos);
}

TEST_CASE("ignores nested duplicate imports") {
  const std::string marker = "LIB_D_MARKER";
  const std::string libD = writeTemp("lib_nested_d.prime",
                                     "// " + marker + "\n"
                                     "[return<int>]\nhelper_d(){ return(4i32) }\n");
  const std::string libB =
      writeTemp("lib_nested_b.prime", "import<\"" + libD + "\">\n// LIB_B\n");
  const std::string libC =
      writeTemp("lib_nested_c.prime", "import<\"" + libD + "\">\n// LIB_C\n");
  const std::string srcPath = writeTemp("main_nested.prime",
                                        "import<\"" + libB + "\">\n"
                                        "import<\"" + libC + "\">\n"
                                        "[return<int>]\nmain(){ return(helper_d()) }\n");

  std::string source;
  std::string error;
  primec::ImportResolver resolver;
  CHECK(resolver.expandImports(srcPath, source, error));
  CHECK(error.empty());
  const auto first = source.find(marker);
  const auto second = source.find(marker, first == std::string::npos ? 0 : first + 1);
  CHECK(first != std::string::npos);
  CHECK(second == std::string::npos);
}

TEST_CASE("expands an import after wildcard import statements") {
  const std::string libA = writeTemp("lib_after_wildcard.prime",
                                     "// LIB_AFTER_WILDCARD\n[int]\nhelper_a(){ return(1) }\n");
  const std::string srcPath = writeTemp("main_after_wildcard.prime",
                                        "import /std/text/*\n"
                                        "import /std/collections/*, /std/math/*\n"
                                        "import<\"" +
                                            libA +
                                            "\">\n"
                                            "/* import<\"missing_in_comment.prime\"> */\n"
                                            "[int]\nmain(){ return(helper_a()/*note*/) }\n");

  std::string source;
  std::string error;
  primec::ImportResolver resolver;
  CHECK(resolver.expandImports(srcPath, source, error));
  CHECK(error.empty());
  CHECK(source.find("LIB_AFTER_WILDCARD") != std::string::npos);
  CHECK(source.find("import /std/text/*\n") != std::string::npos);
  CHECK(source.find("missing_in_comment.prime") != std::string::npos);
}

TEST_SUITE_END();
