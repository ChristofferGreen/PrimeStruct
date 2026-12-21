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

// A view that a call on a temporary returns (`make_text().view()`) stays valid while the rest of the expression reads
// it: the temporary is destroyed once, at the end of the full expression, not when the call that took it as an
// argument ends (`make_text().view().trim().toOwned()` read freed text after `trim`).
static void runOnBackends(const std::string &name,
                          const std::string &source,
                          int expectedExit,
                          const std::string &expectedOutput) {
  const std::string srcPath = writeTemp("vm_temporary_chain_" + name + ".prime", source);
  const std::string outPath = (testScratchPath("") / ("primec_temporary_chain_" + name + ".out")).string();
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main > " + outPath) == expectedExit);
  CHECK(readFile(outPath) == expectedOutput);
  const std::string exePath = (testScratchPath("") / ("primec_temporary_chain_" + name)).string();
  CHECK(runCommand("./primec --emit=optexe " + srcPath + " -o " + exePath + " --entry /main") == 0);
  CHECK(runCommand(exePath + " > " + outPath) == expectedExit);
  CHECK(readFile(outPath) == expectedOutput);
#if defined(__APPLE__) && (defined(__arm64__) || defined(__aarch64__))
  const std::string nativePath = exePath + "_native";
  CHECK(runCommand("./primec --emit=native " + srcPath + " -o " + nativePath + " --entry /main") == 0);
  CHECK(runCommand(nativePath + " > " + outPath) == expectedExit);
  CHECK(readFile(outPath) == expectedOutput);
#endif
}

TEST_CASE("chained calls on a view of a temporary text give the held text") {
  const std::string source = R"PS(import /std/text/*
import /std/text/view/*

[String effects(heap_alloc)]
make_text() {
  return(stringFrom("   the quick brown fox jumps over the lazy dog and keeps running on and on   "))
}

[String effects(heap_alloc)]
owned_of([StringView] v) {
  return(v.toOwned())
}

[int effects(heap_alloc)]
main() {
  [String] held{make_text()}
  [String] want{held.view().trim().toOwned()}
  [i32 mut] bad{0}
  if(!make_text().view().trim().toOwned().view().equals(want.view())) {
    bad = bad + 1
  }
  if(!owned_of(make_text().view().trim()).view().equals(want.view())) {
    bad = bad + 2
  }
  if(!make_text().view().toOwned().view().equals(held.view())) {
    bad = bad + 4
  }
  return(bad)
}
)PS";
  runOnBackends("held", source, 0, "");
}

TEST_CASE("chained views of a temporary text agree with the held form in every statement shape") {
  const std::string source = R"PS(import /std/text/*
import /std/text/view/*

[String effects(heap_alloc)]
make_text() {
  return(stringFrom("   the quick brown fox jumps over the lazy dog and keeps running on and on   "))
}
[String effects(heap_alloc)]
want() {
  [String] held{make_text()}
  return(held.view().trim().toOwned())
}
[String effects(heap_alloc)]
viaReturn() {
  return(make_text().view().trim().toOwned())
}
[String effects(heap_alloc)]
viaView() {
  return(make_text().view().toOwned())
}

[int effects(heap_alloc)]
main() {
  [i32 mut] bad{0}
  [String] w{want()}
  if(!viaReturn().view().equals(w.view())) { bad = bad + 1 }
  [String] a{make_text().view().trim().toOwned()}
  if(!a.view().equals(w.view())) { bad = bad + 2 }
  [String mut] c{String{}}
  c = make_text().view().trim().toOwned()
  if(!c.view().equals(w.view())) { bad = bad + 4 }
  [i32] n{make_text().view().trim().count()}
  if(n != w.count()) { bad = bad + 8 }
  if(make_text().view().trim().equals(w.view()) == false) { bad = bad + 16 }
  return(bad)
}
)PS";
  runOnBackends("shapes", source, 0, "");
}

TEST_CASE("a temporary read through chained views is destroyed once at the end of its statement") {
  const std::string source = R"PS(import /std/text/*
import /std/text/view/*

[struct]
Doc() {
  [String] body{String{}}

  [public effects(io_out)]
  Destroy() {
    print_line(100i32)
  }

  [return</std/text/view/StringView> effects(none)]
  text() {
    return(this.body.view())
  }
}

[Doc effects(heap_alloc)]
make_doc() {
  return(Doc{[body] stringFrom("   the quick brown fox jumps over the lazy dog and keeps running on and on   ")})
}

[String effects(heap_alloc, io_out)]
owned_of([StringView] v) {
  return(v.toOwned())
}

[int effects(heap_alloc, io_out)]
main() {
  [String] a{make_doc().text().trim().toOwned()}
  print_line(1i32)
  [String] b{make_doc().text().trim().trim().toOwned()}
  print_line(2i32)
  [String] c{owned_of(make_doc().text().trim())}
  print_line(3i32)
  [i32] n{make_doc().text().trim().trim().count()}
  print_line(4i32)
  if(make_doc().text().trim().equals(a.view())) {
    print_line(5i32)
  }
  print_line(6i32)
  [i32 mut] i{0}
  while(make_doc().text().trim().count() > 3 && i < 2) {
    i = i + 1
  }
  print_line(7i32)
  if(make_doc().text().trim().equals(make_doc().text().trim())) {
    print_line(8i32)
  }
  print_line(9i32)
  return(0)
}
)PS";
  runOnBackends("destroy_once", source, 0,
                "100\n1\n100\n2\n100\n3\n100\n4\n5\n100\n6\n100\n100\n100\n7\n8\n100\n100\n9\n");
}

TEST_CASE("a temporary read through chained views in a return and a loop body is destroyed once") {
  const std::string source = R"PS(import /std/text/*
import /std/text/view/*

[struct]
Doc() {
  [String] body{String{}}
  [public effects(io_out)]
  Destroy() {
    print_line(100i32)
  }
  [return</std/text/view/StringView> effects(none)]
  text() {
    return(this.body.view())
  }
}

[Doc effects(heap_alloc)]
make_doc() {
  return(Doc{[body] stringFrom("   the quick brown fox jumps over the lazy dog and keeps running on and on   ")})
}

[String effects(heap_alloc, io_out)]
via_return() {
  return(make_doc().text().trim().toOwned())
}

[i32 effects(heap_alloc, io_out)]
via_loop() {
  [i32 mut] total{0}
  [i32 mut] i{0}
  while(i < 2) {
    [String] s{make_doc().text().trim().toOwned()}
    total = total + s.count()
    i = i + 1
  }
  return(total)
}

[int effects(heap_alloc, io_out)]
main() {
  [String] r{via_return()}
  print_line(1i32)
  [i32] t{via_loop()}
  print_line(2i32)
  [String] s2{make_doc().text().slice(3, 20).trim().toOwned()}
  print_line(3i32)
  [String] s3{make_doc().text().trim().slice(2, 8).toOwned()}
  print_line(4i32)
  if(s3.count() == 6 && r.count() == 71 && s2.count() == 17) { return(t) }
  return(1)
}
)PS";
  runOnBackends("destroy_return_loop", source, 142,
                "100\n1\n100\n100\n2\n100\n3\n100\n4\n");
}

TEST_SUITE_END();
