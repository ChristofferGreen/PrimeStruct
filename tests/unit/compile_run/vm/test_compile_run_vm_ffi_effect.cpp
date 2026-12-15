#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.ffi_effect");

namespace {

const char *CalleeWithFfi = R"(
[effects(ffi), return<int>]
foreign_answer() {
  return(42)
}
)";

// Compiles `source` with `flags` and returns the exit code of the compiler (the VM exit code of a run is the result).
int runWith(const std::string &name,
            const std::string &source,
            const std::string &flags,
            std::string &stderrText) {
  const std::string srcPath = writeTemp("ffi_effect_" + name + ".prime", source);
  const std::string errPath = (testScratchPath("") / ("ffi_effect_" + name + ".err.txt")).string();
  const int code = runCommand("./primec --emit=vm " + flags + " " + quoteShellArg(srcPath) +
                              " --entry /main 2> " + quoteShellArg(errPath));
  stderrText = readFile(errPath);
  return code;
}

} // namespace

TEST_CASE("a definition with effects(ffi) runs when its caller names ffi") {
  std::string errors;
  CHECK(runWith("named",
                std::string(CalleeWithFfi) +
                    "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "",
                errors) == 42);
}

TEST_CASE("a caller without the ffi effect is rejected") {
  std::string errors;
  CHECK(runWith("missing",
                std::string(CalleeWithFfi) +
                    "\n[effects(io_out), return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "",
                errors) != 42);
  CHECK(errors.find("requires ffi effect") != std::string::npos);
}

TEST_CASE("ffi is not a default effect") {
  std::string errors;
  CHECK(runWith("default",
                std::string(CalleeWithFfi) +
                    "\n[return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "",
                errors) != 42);
  CHECK(errors.find("requires ffi effect") != std::string::npos);
}

TEST_CASE("the build profile does not allow the ffi effect") {
  std::string errors;
  const std::string source =
      std::string(CalleeWithFfi) +
      "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n";
  CHECK(runWith("build_profile", source, "--profile build", errors) != 42);
  CHECK(errors.find("effect ffi, outside the allowed effects") != std::string::npos);
}

TEST_CASE("--allow-effects accepts ffi by name and rejects a misspelling") {
  std::string errors;
  const std::string source =
      std::string(CalleeWithFfi) +
      "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n";
  CHECK(runWith("allow_ffi", source, "--allow-effects=ffi", errors) == 42);
  CHECK(runWith("allow_typo", source, "--allow-effects=fii", errors) != 42);
  CHECK(errors.find("unknown effect in --allow-effects: fii") != std::string::npos);
}

namespace {

const char *Main7 = "\n[return<int>]\nmain() {\n  return(7)\n}\n";

void checkExternRejected(const std::string &name,
                         const std::string &declaration,
                         const std::string &message) {
  std::string errors;
  CHECK(runWith(name, declaration + Main7, "", errors) != 7);
  CHECK(errors.find(message) != std::string::npos);
}

} // namespace

TEST_CASE("extern declarations with every narrowing parse and validate") {
  std::string errors;
  CHECK(runWith("extern_plain",
                std::string("[extern return<int>]\nforeign_answer() {}\n") + Main7,
                "",
                errors) == 7);
  CHECK(
      runWith("extern_symbol",
              std::string(
                  "[extern(symbol=\"c_answer\", abi=\"cpp\") return<int>]\nforeign_answer() {}\n") +
                  Main7,
              "",
              errors) == 7);
  CHECK(runWith("extern_trusted",
                std::string("[extern return<int> trusted]\nforeign_answer(a) {}\n") + Main7,
                "",
                errors) == 7);
  CHECK(runWith("extern_pure",
                std::string("[extern return<int> pure trusted]\nforeign_answer() {}\n") + Main7,
                "",
                errors) == 7);
  CHECK(runWith("extern_narrow",
                std::string("[extern return<int> effects(io_out) trusted]\nforeign_answer() {}\n") +
                    Main7,
                "",
                errors) == 7);
}

TEST_CASE("extern declaration rules are diagnosed by name") {
  checkExternRejected("extern_body",
                      "[extern return<int>]\nforeign_answer() {\n  return(1)\n}\n",
                      "extern declaration must have an empty body");
  checkExternRejected("extern_untyped",
                      "[extern]\nforeign_answer() {}\n",
                      "extern declaration requires an explicit return type");
  checkExternRejected("extern_generic",
                      "[extern return<int>]\nforeign_answer<T>() {}\n",
                      "extern declaration cannot be generic");
  checkExternRejected("extern_host",
                      "[extern host return<int>]\nforeign_answer() {}\n",
                      "extern declaration cannot also be host");
  checkExternRejected("extern_abi",
                      "[extern(abi=\"rust\") return<int>]\nforeign_answer() {}\n",
                      "extern abi must be \"c\" or \"cpp\"");
  checkExternRejected("extern_key",
                      "[extern(foo=\"m\") return<int>]\nforeign_answer() {}\n",
                      "extern has unknown argument foo");
  checkExternRejected("extern_symbol_shape",
                      "[extern(symbol=\"a b\") return<int>]\nforeign_answer() {}\n",
                      "extern symbol must be a C identifier");
  checkExternRejected("extern_pure_untrusted",
                      "[extern return<int> pure]\nforeign_answer() {}\n",
                      "extern declaration cannot be pure without trusted");
}

TEST_CASE("a safe caller of an untrusted extern declaration is rejected") {
  std::string errors;
  CHECK(runWith("extern_safe_caller",
                std::string("[extern return<int>]\nforeign_answer() {}\n") +
                    "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "",
                errors) != 7);
  CHECK(errors.find("requires an unsafe definition") != std::string::npos);
}

namespace {

// Dumps the parsed program of `source` and returns the compiler's exit code.
int dumpAst(const std::string &name,
            const std::string &source,
            std::string &out,
            std::string &errors) {
  const std::string srcPath = writeTemp("ffi_effect_" + name + ".prime", source);
  const std::string outPath = (testScratchPath("") / ("ffi_effect_" + name + ".out.txt")).string();
  const std::string errPath = (testScratchPath("") / ("ffi_effect_" + name + ".err.txt")).string();
  const int code =
      runCommand("./primec --dump-stage ast " + quoteShellArg(srcPath) + " --entry /main > " +
                 quoteShellArg(outPath) + " 2> " + quoteShellArg(errPath));
  out = readFile(outPath);
  errors = readFile(errPath);
  return code;
}

const char *NamespaceSource = R"([namespace extern(abi="c", lib="sqlite3", header="sqlite3.h")]
sqlite {
  [return<int>]
  close() {}
  [extern(abi="cpp") return<int>]
  open() {}
  [return<int>]
  local() { return(3) }
}

[return<int>]
main() { return(0) }
)";

} // namespace

TEST_CASE("an extern namespace gives its body-less functions abi, lib and header") {
  std::string out;
  std::string errors;
  CHECK(dumpAst("extern_namespace", NamespaceSource, out, errors) == 0);
  CHECK(out.find("[return<int>, extern(assign(abi, \"c\"utf8), assign(lib, \"sqlite3\"utf8), "
                 "assign(header, \"sqlite3.h\"utf8)), effects(ffi), unsafe_api] /sqlite/close()") !=
        std::string::npos);
  // An own abi overrides the namespace's.
  CHECK(out.find("extern(assign(abi, \"cpp\"utf8), assign(lib, \"sqlite3\"utf8), assign(header, "
                 "\"sqlite3.h\"utf8))") != std::string::npos);
  // A function with a body stays an ordinary definition.
  CHECK(out.find("[return<int>] /sqlite/local()") != std::string::npos);
}

TEST_CASE("an extern namespace is checked by name") {
  std::string errors;
  CHECK(runWith("ns_key",
                "[namespace extern(symbol=\"x\")]\nlibx {\n  [return<int>]\n  f() {}\n}\n" +
                    std::string(Main7),
                "",
                errors) != 7);
  CHECK(errors.find("extern has unknown argument symbol") != std::string::npos);
  CHECK(runWith("ns_lib",
                "[namespace extern(lib=3)]\nlibx {\n  [return<int>]\n  f() {}\n}\n" +
                    std::string(Main7),
                "",
                errors) != 7);
  CHECK(errors.find("extern arguments must be named strings") != std::string::npos);
  CHECK(runWith("ns_abi",
                "[namespace extern(abi=\"rust\")]\nlibx {\n  [return<int>]\n  f() {}\n}\n" +
                    std::string(Main7),
                "",
                errors) != 7);
  CHECK(errors.find("extern abi must be") != std::string::npos);
}

TEST_CASE("a normal namespace nested in an extern one inherits nothing") {
  std::string errors;
  CHECK(runWith("ns_nested_normal",
                std::string("[namespace extern(abi=\"c\")]\nouter {\n  [namespace]\n  inner {\n    "
                            "[return<int>]\n    f() "
                            "{}\n  }\n}\n") +
                    Main7,
                "",
                errors) != 7);
}

TEST_CASE("an extern namespace nested in a normal one is accepted") {
  std::string errors;
  CHECK(runWith("ns_extern_in_normal",
                std::string("[namespace]\nouter {\n  [namespace extern(abi=\"c\")]\n  inner {\n    "
                            "[return<int>]\n    f() "
                            "{}\n  }\n}\n") +
                    Main7,
                "",
                errors) == 7);
}

TEST_CASE("foreign metadata is published in the semantic product, deterministically") {
  const std::string srcPath = writeTemp("ffi_effect_product.prime", NamespaceSource);
  const std::string firstPath = (testScratchPath("") / "ffi_effect_product_1.txt").string();
  const std::string secondPath = (testScratchPath("") / "ffi_effect_product_2.txt").string();
  const std::string command =
      "./primec --dump-stage semantic-product " + quoteShellArg(srcPath) + " --entry /main > ";
  CHECK(runCommand(command + quoteShellArg(firstPath)) == 0);
  CHECK(runCommand(command + quoteShellArg(secondPath)) == 0);
  const std::string first = readFile(firstPath);
  CHECK(first == readFile(secondPath));
  CHECK(first.find("full_path=\"/sqlite/close\" name=\"close\" namespace_prefix=\"/sqlite\" extern "
                   "abi=\"c\" "
                   "symbol=\"close\" lib=\"sqlite3\" header=\"sqlite3.h\"") != std::string::npos);
  CHECK(first.find("full_path=\"/sqlite/open\" name=\"open\" namespace_prefix=\"/sqlite\" extern "
                   "abi=\"cpp\" "
                   "symbol=\"open\" lib=\"sqlite3\" header=\"sqlite3.h\"") != std::string::npos);
  // An ordinary definition carries no foreign metadata.
  CHECK(first.find("full_path=\"/sqlite/local\" name=\"local\" namespace_prefix=\"/sqlite\" "
                   "provenance_handle") != std::string::npos);
}

TEST_SUITE_END();
