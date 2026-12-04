#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.temporaries");

// A method call on a field of a call result (`grade(course, 1).reason.view()`) reads the field in place, so the
// temporary lives to the end of the statement (docs/spec/value-lifecycle.md, Ownership).
static void checkTemporaryFieldView(const std::string &name, const std::string &condition, int expected) {
  const std::string source = R"(
import /std/text/*
import /std/text/view/*

[struct]
Course() {
  [i32] size{3}
}

[struct]
Grade() {
  [i32] outcome{0}
  [String] reason{String{}}
}

[struct]
Report() {
  [Grade] grade{Grade{}}
}

[Grade effects(heap_alloc)]
grade([Course] course, [i32] n) {
  return(Grade{[outcome] n, [reason] stringFrom("the order is wrong")})
}

[Report effects(heap_alloc)]
report([Course] course) {
  return(Report{[grade] grade(course, 2)})
}

[int effects(heap_alloc)]
main() {
  [Course] course{Course{}}
  if()" + condition + R"() {
    return(1)
  }
  return(0)
}
)";
  const std::string srcPath = writeTemp("vm_temporary_field_view_" + name + ".prime", source);
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main") == expected);
  const std::string exePath = (testScratchPath("") / ("primec_temporary_field_view_" + name)).string();
  CHECK(runCommand("./primec --emit=optexe " + srcPath + " -o " + exePath + " --entry /main") == 0);
  CHECK(runCommand(exePath) == expected);
}

TEST_CASE("a view of a String field of a temporary reads live text on the VM and optexe") {
  checkTemporaryFieldView("found", "grade(course, 1).reason.view().contains(textOf(\"order\"))", 1);
}

TEST_CASE("a view of a String field of a temporary finds nothing absent from the text") {
  checkTemporaryFieldView("absent", "grade(course, 1).reason.view().contains(textOf(\"missing\"))", 0);
}

TEST_CASE("a view of a String field of a nested temporary reads live text on the VM and optexe") {
  checkTemporaryFieldView("nested", "report(course).grade.reason.view().contains(textOf(\"order\"))", 1);
}

TEST_SUITE_END();
