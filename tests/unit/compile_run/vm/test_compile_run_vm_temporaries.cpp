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

// A local inferred from an element of a collection (`entry{this.items[i]}`) is an independent copy, as the typed
// form is: the same copies and destroys, and the source element stays as it was. The semantic product said
// `Item` for the inferred local and `/Item` for the binding, and lowering stopped on the stale local-auto fact.
static std::string withEntryDeclaration(const std::string &tmpl, const std::string &declaration) {
  std::string out = tmpl;
  const std::string marker = "ENTRY";
  for (std::size_t at = out.find(marker); at != std::string::npos;
       at = out.find(marker, at + declaration.size())) {
    out.replace(at, marker.size(), declaration);
  }
  return out;
}

TEST_CASE("an inferred local copied from a vector element in a loop matches the typed local") {
  const std::string tmpl = R"PS(import /std/collections/*
import /std/text/*

[struct]
Item() {
  [i32 mut] id{0}
  [String mut] name{String{}}

  [public effects(io_out)]
  Copy([Reference<Self>] other) {
    print_line(7)
    this.id = other.id
    this.name = other.name
  }

  [public effects(io_out)]
  Destroy() {
    print_line(100)
  }
}

[struct]
Box() {
  [vector<Item> mut] items{vector<Item>{}}

  [mut effects(io_out, heap_alloc)]
  duplicate([i32] id) {
    for([i32 mut] i{0}, i < this.items.count(), i = i + 1) {
      if(this.items[i].id == 1) {
        ENTRY{this.items[i]}
        entry.id = id
        this.items.push(entry)
      }
    }
  }
}

[int effects(io_out, heap_alloc)]
main() {
  [Box mut] box{Box{}}
  box.items.push(Item{[id] 1, [name] stringFrom("a")})
  print_line(1)
  box.duplicate(2)
  print_line(2)
  print_line(box.items[0].id)
  print_line(box.items[1].id)
  return(box.items.count())
}
)PS";
  const std::string output = "1\n7\n2\n1\n2\n100\n100\n";
  runOnBackends("element_copy_typed", withEntryDeclaration(tmpl, "[Item mut] entry"), 2, output);
  runOnBackends("element_copy_inferred", withEntryDeclaration(tmpl, "[mut] entry"), 2, output);
}

TEST_CASE(
    "an inferred local copied from an element leaves the element unchanged in every loop shape") {
  const std::string tmpl = R"PS(import /std/collections/*
import /std/text/*

[struct]
Item() {
  [i32 mut] id{0}
  [String mut] name{String{}}
}

[struct]
Wrap() {
  [Item mut] inner{Item{}}
}

[i32 effects(heap_alloc)]
free_param([vector<Item> mut] v) {
  ENTRY{v[0]}
  entry.id = 50
  return(v[0].id)
}

[i32 effects(heap_alloc)]
free_local() {
  [vector<Item> mut] v{vector<Item>{}}
  v.push(Item{[id] 3, [name] stringFrom("x")})
  [mut] i{0}
  while(i < 1) {
    ENTRY{v[i]}
    entry.id = 9
    i = i + 1
  }
  loop(1) {
    ENTRY{v[0]}
    entry.id = entry.id + 1
  }
  return(v[0].id * 100 + 0)
}

[i32 effects(heap_alloc)]
nested() {
  [vector<Item> mut] v{vector<Item>{}}
  v.push(Item{[id] 4})
  [mut] sum{0}
  for([i32 mut] i{0}, i < 1, i = i + 1) {
    for([i32 mut] j{0}, j < 1, j = j + 1) {
      ENTRY{v[j]}
      entry.id = 77
      sum = sum + entry.id
    }
  }
  return(sum + v[0].id)
}

[i32 effects(heap_alloc)]
field_path() {
  [vector<Wrap> mut] v{vector<Wrap>{}}
  v.push(Wrap{})
  ENTRY{v[0].inner}
  return(entry.id)
}

[int effects(heap_alloc)]
main() {
  [vector<Item> mut] v{vector<Item>{}}
  v.push(Item{[id] 1, [name] stringFrom("a")})
  return(free_param(v) + free_local() + nested() + field_path())
}
)PS";
  // free_param 1 + free_local 300 + nested 81 + field_path 0 = 382, modulo 256 as an exit code.
  runOnBackends("element_shapes_typed", withEntryDeclaration(tmpl, "[Item mut] entry"), 126, "");
  runOnBackends("element_shapes_inferred", withEntryDeclaration(tmpl, "[mut] entry"), 126, "");
}

// A `map<i32, Item>` of a struct value runs: the map local names the `MapValue` specialization semantics made for
// the arguments as the source spelled them (`Item`), where lowering looked it up by the rooted HIR spelling (`/Item`)
// and stopped on "struct parameter type mismatch". Every value is copied and destroyed exactly once.
TEST_CASE("a map of struct values inserts, overwrites and copies out like a vector of them") {
  const std::string source = R"PS(import /std/collections/*

[struct]
Item() {
  [i32 mut] id{0}

  [public effects(io_out)]
  Copy([Reference<Self>] other) {
    print_line(7)
    this.id = other.id
  }

  [public effects(io_out)]
  Destroy() {
    print_line(100)
  }
}

[int effects(io_out, heap_alloc)]
main() {
  [map<i32, Item> mut] m{map<i32, Item>{}}
  print_line(1)
  m.insert(1, Item{[id] 5})
  print_line(2)
  m.insert(1, Item{[id] 6})
  print_line(3)
  print_line(m.at(1).id)
  print_line(m.count())
  print_line(m.contains(1))
  print_line(m.contains(2))
  [Item mut] typed{m.at(1)}
  typed.id = 40
  [mut] inferred{m.at(1)}
  inferred.id = 50
  print_line(4)
  print_line(m.at(1).id)
  return(typed.id + inferred.id)
}
)PS";
  const std::string output =
      "1\n2\n7\n100\n100\n3\n7\n100\n6\n1\n1\n0\n7\n7\n4\n7\n100\n6\n100\n100\n100\n";
  runOnBackends("map_struct_values_lifecycle", source, 90, output);
}

TEST_CASE("a map of struct values grows, takes a namespaced struct and crosses calls") {
  const std::string source = R"PS(import /std/collections/*

namespace shop {
  [struct]
  Good() {
    [i32 mut] qty{0}
  }
}

[struct]
Item() {
  [i32 mut] id{0}
}

[i32 effects(heap_alloc)]
by_reference([Reference<map<i32, Item>> mut] m) {
  m.insert(100, Item{[id] 1})
  return(m.at(100).id)
}

[i32 effects(heap_alloc)]
by_value([map<i32, Item>] m) {
  return(m.at(39).id)
}

[int effects(heap_alloc)]
main() {
  [map<i32, Item> mut] m{map<i32, Item>{}}
  [i32 mut] i{0}
  while(i < 40) {
    m.insert(i, Item{[id] i * 2})
    i = i + 1
  }
  [map<i32, /shop/Good> mut] goods{map<i32, /shop/Good>{}}
  goods.insert(3, /shop/Good{[qty] 11})
  // count 40, at(39) 78 twice, goods 11, by_reference 1 = 40 + 78 + 78 + 11 + 1 = 208
  return(m.count() + m.at(39).id + by_value(m) + goods.at(3).qty + by_reference(m))
}
)PS";
  runOnBackends("map_struct_values_shapes", source, 208, "");
}

TEST_CASE(
    "a struct field holding a map<i32, i32> inserts, overwrites and reads with neighbor fields") {
  const std::string source = R"PS(import /std/collections/*

[struct]
Store() {
  [i32 mut] before{11}
  [map<i32, i32> mut] items{map<i32, i32>{}}
  [i32 mut] after{22}
}

[int effects(heap_alloc)]
main() {
  [Store mut] s{Store{}}
  s.items.insert(1, 2)
  s.items.insert(1, 9)
  return(s.before + s.items.at(1) + s.after)
}
)PS";
  runOnBackends("map_i32_field_ops", source, 42, "");
}

TEST_CASE(
    "a struct field holding a map<i32, Item> inserts, overwrites, reads and destroys its values") {
  const std::string source = R"PS(import /std/collections/*

[struct]
Item() {
  [i32 mut] id{0}

  [public effects(io_out)]
  Copy([Reference<Self>] other) {
    print_line(7)
    this.id = other.id
  }

  [public effects(io_out)]
  Destroy() {
    print_line(100)
  }
}

[struct]
Store() {
  [i32 mut] before{10}
  [map<i32, Item> mut] items{map<i32, Item>{}}
  [i32 mut] after{20}
}

[int effects(io_out, heap_alloc)]
main() {
  [Store mut] s{Store{}}
  print_line(1)
  s.items.insert(1, Item{[id] 5})
  s.items.insert(1, Item{[id] 6})
  print_line(s.items.at(1).id)
  [Item] copied{s.items.at(1)}
  print_line(s.before + s.after)
  return(copied.id + s.before + s.after)
}
)PS";
  const std::string output = "1\n7\n100\n100\n7\n100\n6\n7\n30\n100\n100\n";
  runOnBackends("map_struct_field_lifecycle", source, 36, output);
}

TEST_CASE("a struct field holding a map<i32, Item> grows across rehashes") {
  const std::string source = R"PS(import /std/collections/*

[struct]
Item() {
  [i32 mut] id{0}
}

[struct]
Store() {
  [i32 mut] tag{3}
  [map<i32, Item> mut] items{map<i32, Item>{}}
  [i32 mut] extra{4}
}

[int effects(heap_alloc)]
main() {
  [Store mut] s{Store{}}
  [i32 mut] i{0}
  while(i < 40) {
    s.items.insert(i, Item{[id] i * 2})
    i = i + 1
  }
  return(s.items.count() + s.items.at(39).id + s.tag + s.extra)
}
)PS";
  runOnBackends("map_struct_field_growth", source, 125, "");
}

// A `map<string, Item>` insert and lookup lower: the string key comparison in `findIndex` no longer stops with
// "unsupported operand types for not_equal" when the value type is a struct without a String field.
TEST_CASE("a map of struct values keyed by string inserts and reads back") {
  const std::string source = R"PS(import /std/collections/*

[struct]
Item() {
  [i32 mut] id{0}
}

[int effects(heap_alloc)]
main() {
  [map<string, Item> mut] m{map<string, Item>{}}
  m.insert("a"utf8, Item{[id] 1})
  m.insert("b"utf8, Item{[id] 5})
  return(m.at("a"utf8).id + m.at("b"utf8).id * 10)
}
)PS";
  runOnBackends("map_string_key_struct_values", source, 51, "");
}

// A bare `at` (what `v[0]` lowers to) resolves by spelling to the key/value helper `/std/collections/map/at`, and its
// struct return type was then taken from the first specialization of that helper made for any map, so once a program
// held a `map<i32, Item>` every `v[0]` of a vector of structs read as an `Item`: `.inner` was "missing on HIR struct
// /Item", and where the field names agreed the read came from the wrong struct's offset. Item, Inner and Other
// share the names `id` and `extra` at different offsets, so a wrong struct reads a wrong number.
static const char *const ElementTypeStructs = R"PS(import /std/collections/*

[struct]
Item() {
  [i32 mut] id{0}
  [i32 mut] extra{0}
}

[struct]
Inner() {
  [i32 mut] extra{0}
  [i32 mut] id{0}
  [i32 mut] n{0}
}

[struct]
Wrap() {
  [i32 mut] pad{0}
  [Inner mut] inner{Inner{}}
}

[struct]
Other() {
  [bool mut] flag{false}
  [i32 mut] extra{0}
  [i32 mut] id{0}
}
)PS";

static const char *const ElementTypeMapFunctions = R"PS(
[i32 effects(heap_alloc)]
from_item_map() {
  [map<i32, Item> mut] m{map<i32, Item>{}}
  m.insert(1, Item{[id] 5, [extra] 7})
  return(m.at(1).id * 10 + m.at(1).extra)
}

[i32 effects(heap_alloc)]
from_other_map() {
  [map<i32, Other> mut] m{map<i32, Other>{}}
  m.insert(1, Other{[flag] true, [extra] 2, [id] 3})
  return(m.at(1).id * 10 + m.at(1).extra)
}
)PS";

static const char *const ElementTypeVectorFunctions = R"PS(
[i32 effects(heap_alloc)]
from_wrap_vector() {
  [vector<Wrap> mut] v{vector<Wrap>{}}
  v.push(Wrap{[pad] 1, [inner] Inner{[extra] 3, [id] 4, [n] 9}})
  return(v[0].inner.n * 100 + v[0].inner.id * 10 + v[0].inner.extra)
}

[i32 effects(heap_alloc)]
from_other_vector() {
  [vector<Other> mut] v{vector<Other>{}}
  v.push(Other{[flag] true, [extra] 6, [id] 8})
  return(v[0].id * 10 + v[0].extra)
}

[i32 effects(heap_alloc)]
from_wrap_array() {
  [array<Wrap>] a{array<Wrap>{Wrap{[pad] 2, [inner] Inner{[extra] 3, [id] 4, [n] 9}}}}
  return(a[0].inner.n * 100 + a[0].inner.id * 10 + a[0].pad)
}

[i32 effects(heap_alloc)]
both_in_one_function() {
  [map<i32, Item> mut] m{map<i32, Item>{}}
  m.insert(1, Item{[id] 5, [extra] 7})
  [vector<Wrap> mut] v{vector<Wrap>{}}
  v.push(Wrap{[pad] 1, [inner] Inner{[extra] 3, [id] 4, [n] 9}})
  [Wrap] typed{v[0]}
  [mut] inferred{v[0]}
  return(m.at(1).id * 10 + v[0].inner.n * 100 + typed.inner.id + inferred.inner.extra * 1000)
}
)PS";

static const char *const ElementTypeMain = R"PS(
[int effects(io_out, heap_alloc)]
main() {
  print_line(from_item_map())
  print_line(from_other_map())
  print_line(from_wrap_vector())
  print_line(from_other_vector())
  print_line(from_wrap_array())
  print_line(both_in_one_function())
  return(0)
}
)PS";

static const char *const ElementTypeOutput = "57\n32\n943\n86\n942\n3954\n";

TEST_CASE(
    "a vector element read keeps its struct after a map of struct values in an earlier function") {
  const std::string source = std::string(ElementTypeStructs) + ElementTypeMapFunctions +
                             ElementTypeVectorFunctions + ElementTypeMain;
  runOnBackends("element_type_map_first", source, 0, ElementTypeOutput);
}

TEST_CASE(
    "a vector element read keeps its struct before a map of struct values in a later function") {
  const std::string source = std::string(ElementTypeStructs) + ElementTypeVectorFunctions +
                             ElementTypeMapFunctions + ElementTypeMain;
  runOnBackends("element_type_vector_first", source, 0, ElementTypeOutput);
}

TEST_CASE("the semantic product gives a vector element read its own struct next to a map of struct "
          "values") {
  const std::string source = R"PS(import /std/collections/*

[struct]
Item() {
  [i32 mut] id{0}
}

[struct]
Inner() {
  [i32 mut] n{0}
}

[struct]
Wrap() {
  [Inner mut] inner{Inner{}}
}

[i32 effects(heap_alloc)]
mapped() {
  [map<i32, Item> mut] m{map<i32, Item>{}}
  m.insert(1, Item{[id] 5})
  return(m.at(1).id)
}

[i32 effects(heap_alloc)]
nested() {
  [vector<Wrap> mut] v{vector<Wrap>{}}
  v.push(Wrap{})
  return(v[0].inner.n)
}

[int effects(heap_alloc)]
main() {
  return(mapped() + nested())
}
)PS";
  const std::string srcPath = writeTemp("vm_element_type_semantic_product.prime", source);
  const std::string dumpPath =
      (testScratchPath("") / "primec_element_type_semantic_product.txt").string();
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main") == 5);
  CHECK(runCommand("./primec --dump-stage=semantic-product " + srcPath + " --entry /main > " +
                   dumpPath) == 0);
  const std::string dump = readFile(dumpPath);
  // The vector keeps its element spelling (`Wrap`, as with no map in the program) and the string `at` its `i32`;
  // both were published as `/Item`.
  size_t vectorAtFacts = 0;
  size_t stringAtFacts = 0;
  size_t pos = 0;
  while ((pos = dump.find("query_facts[", pos)) != std::string::npos) {
    const size_t end = dump.find('\n', pos);
    const std::string line = dump.substr(pos, end - pos);
    pos = end == std::string::npos ? dump.size() : end;
    if (line.find("scope_path=\"/nested\" call_name=\"at\"") != std::string::npos) {
      ++vectorAtFacts;
      CHECK(line.find("query_type_text=\"Wrap\"") != std::string::npos);
      CHECK(line.find("receiver_binding_type_text=\"vector<Wrap>\"") != std::string::npos);
    }
    if (line.find("scope_path=\"/string/equal\" call_name=\"at\"") != std::string::npos) {
      ++stringAtFacts;
      CHECK(line.find("query_type_text=\"i32\"") != std::string::npos);
    }
    if (line.find("call_name=\"inner\"") != std::string::npos) {
      CHECK(line.find("receiver_binding_type_text=\"Wrap\"") != std::string::npos);
    }
  }
  CHECK(vectorAtFacts > 0);
  CHECK(stringAtFacts > 0);
  CHECK(
      dump.find(
          "name=\"at\" resolved_path=\"/std/collections/vector/at\" binding_type_text=\"/Item\"") ==
      std::string::npos);
}

TEST_SUITE_END();
