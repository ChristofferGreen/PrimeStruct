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

// A call that takes a struct's field (`find_item(course.items, textOf("P1"))`) probes the field's owner type while it
// is inferred. The failed probe of the bare type name used to leave "cannot resolve struct layout: Course" behind, and
// the next statement with a String temporary reported it.
static void checkFieldArgumentThenStringTemporary(const std::string &name,
                                                  const std::string &compared,
                                                  int expected) {
  const std::string source = R"(
import /std/collections/*
import /std/text/*
import /std/text/view/*

[struct]
Item() {
  [String mut] id{String{}}
}

[struct]
Course() {
  [vector<Item> mut] items{vector<Item>()}
}

[struct]
Checks() {
  [i32 mut] failures{0}

  [mut effects(none)]
  expect([bool] condition) {
    if(!condition) {
      this.failures = this.failures + 1
    }
  }
}

[i32 effects(none)]
find_item([vector<Item>] items, [StringView] id) {
  for([i32 mut] n{0}; n < items.count(); ++n) {
    if(items[n].id.view().equals(id)) {
      return(n)
    }
  }
  return(-1)
}

[effects(heap_alloc)]
check_course([Reference<Checks> mut] c, [Course] course) {
  [i32] position{find_item(course.items, textOf("P1"))}
  c.expect(position == 0)
  c.expect(stringFrom("ma5").view().equals(stringFrom(")" +
                             compared + R"(").view()))
}

[int effects(heap_alloc)]
main() {
  [Course mut] course{Course{}}
  [Item mut] item{Item{}}
  item.id.appendString(stringFrom("P1"))
  course.items.push(item)
  [Checks mut] checks{Checks{}}
  check_course(checks, course)
  return(checks.failures)
}
)";
  const std::string srcPath = writeTemp("vm_field_argument_" + name + ".prime", source);
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main") == expected);
  const std::string exePath = (testScratchPath("") / ("primec_field_argument_" + name)).string();
  CHECK(runCommand("./primec --emit=optexe " + srcPath + " -o " + exePath + " --entry /main") == 0);
  CHECK(runCommand(exePath) == expected);
}

TEST_CASE(
    "a String temporary after a call with a struct field argument lowers on the VM and optexe") {
  checkFieldArgumentThenStringTemporary("equal", "ma5", 0);
}

TEST_CASE("a String temporary after a call with a struct field argument still compares") {
  checkFieldArgumentThenStringTemporary("different", "ma", 1);
}

// The shapes of TODO-6526, TODO-6557, TODO-6558, TODO-6616 and TODO-6670: a method call or a field read on a call
// result, and a view of a String temporary passed as an argument, in a function that takes a struct, after a call
// with a struct field argument. Each reported "cannot resolve struct layout: Course", the stale error of the bare-name
// probe above, until the probe looked the absolute path up first.
static void checkFieldArgumentThenTemporaryShape(const std::string &name,
                                                 const std::string &condition,
                                                 int expected) {
  const std::string source = R"(
import /std/collections/*
import /std/text/*
import /std/text/view/*

[struct]
Item() {
  [String mut] id{String{}}
}

[struct]
Course() {
  [vector<Item> mut] items{vector<Item>()}
}

[struct]
Learner() {
  [i32 mut] seen{0}
}

[struct]
Probe() {
  [vector<i32> mut] labels{vector<i32>()}
}

[i32 effects(none)]
find_item([vector<Item>] items, [StringView] id) {
  for([i32 mut] n{0}; n < items.count(); ++n) {
    if(items[n].id.view().equals(id)) {
      return(n)
    }
  }
  return(-1)
}

[Learner effects(none)]
new_learner([Course] course) {
  return(Learner{[seen] course.items.count()})
}

[String effects(heap_alloc)]
intro_view([Course] course, [Learner] learner) {
  [String mut] text{String{}}
  if(learner.seen > 5) {
    text.append("many")
  }
  return(text)
}

[Probe effects(heap_alloc)]
probe([Course] course, [i32] n) {
  [vector<i32> mut] labels{vector<i32>()}
  labels.push(course.items.count() + n)
  return(Probe{labels})
}

[String effects(heap_alloc)]
built_text([i32] n) {
  [String mut] text{String{}}
  text.appendI64(convert<i64>(n))
  return(text)
}

[i32 effects(none)]
view_size([StringView] text) {
  return(text.count())
}

[i32 effects(heap_alloc)]
check_course([Course] course) {
  [i32] position{find_item(course.items, textOf("P1"))}
  if(position != 0) {
    return(2)
  }
  if()" + condition + R"() {
    return(0)
  }
  return(1)
}

[int effects(heap_alloc)]
main() {
  [Course mut] course{Course{}}
  [Item mut] item{Item{}}
  item.id.appendString(stringFrom("P1"))
  course.items.push(item)
  return(check_course(course))
}
)";
  const std::string srcPath = writeTemp("vm_field_argument_shape_" + name + ".prime", source);
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main") == expected);
  const std::string exePath =
      (testScratchPath("") / ("primec_field_argument_shape_" + name)).string();
  CHECK(runCommand("./primec --emit=optexe " + srcPath + " -o " + exePath + " --entry /main") == 0);
  CHECK(runCommand(exePath) == expected);
}

TEST_CASE("a method call on a call result lowers after a field argument") {
  checkFieldArgumentThenTemporaryShape(
      "method", "intro_view(course, new_learner(course)).count() == 0", 0);
}

TEST_CASE("a field of a call result that takes the struct lowers after a field argument") {
  checkFieldArgumentThenTemporaryShape("field", "probe(course, 2).labels.count() == 1", 0);
}

TEST_CASE("a view of a String temporary as an argument lowers after a field argument") {
  checkFieldArgumentThenTemporaryShape("view",
                                       "view_size(built_text(42).view()) == 2 && "
                                       "find_item(course.items, built_text(7).view()) == -1",
                                       0);
}

TEST_CASE("a view of a String temporary after a field argument still compares") {
  checkFieldArgumentThenTemporaryShape(
      "view_different", "view_size(built_text(420).view()) == 2", 1);
}

TEST_SUITE_END();
