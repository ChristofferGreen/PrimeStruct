#include "program_matrix.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.program_matrix.array_fields");

// A struct with an `array<T>` field owns a heap buffer holding the array (docs/spec/value-lifecycle.md): building
// the struct copies the array in, copying the struct clones the buffer, and destroying it frees the buffer. Each
// program that moves, copies or returns such structs prints the change of `heapLiveBlocks()` last: 0 means no
// leak and no double free.

namespace {

const std::string ArrayFieldPrelude = R"(
import /std/text/*
import /std/collections/*

[struct]
Bag() {
  [array<i32> mut] values{array<i32>{4, 5, 6}}
  [i32] tag{1}
}

[struct]
Branch() {
  [i32] id{7}
  [string] name{"bb"}
}

[struct]
Course() {
  [array<Branch>] branches{array<Branch>{Branch{}, Branch{[id] 9, [name] "cccc"}}}
}

[struct]
Slot() {
  [i32 mut] id{1}
  [i32] weight{2}
}

[struct]
Note() {
  [String mut] text{String{}}
  [i32] id{1}
}

[struct]
Notebook() {
  [array<Note> mut] notes{array<Note>{Note{}}}
}

[Notebook, effects(heap_alloc)]
make_notebook([i32] first) {
  [Notebook] book{Notebook{[notes] array<Note>{Note{[text] stringFrom("abc"), [id] first}, Note{[text] stringFrom("de")}}}}
  return(book)
}

[effects(heap_alloc)]
first_note_length([Notebook] book) {
  return(book.notes[0].text.count() + book.notes.count())
}

[i32 effects(heap_alloc)]
assign_numbers([array<i32> mut] p, [array<i32>] src) {
  p = src
  p[0] = 9
  return(src[0])
}

[i32 effects(heap_alloc)]
assign_slots([array<Slot> mut] p, [array<Slot>] src) {
  p = src
  p[0].id = 9
  return(src[0].id)
}

[i32 effects(heap_alloc, io_out)]
assign_notes([array<Note> mut] p) {
  [array<Note> mut] local{array<Note>{Note{[text] stringFrom("local")}}}
  p = local
  local[0].text = stringFrom("")
  print_line(p[0].text.count())
  p = array<Note>{Note{[text] stringFrom("p")}}
  return(p.count())
}

[Bag, effects(heap_alloc)]
make_bag([i32] first) {
  [Bag] bag{Bag{[values] array<i32>{first, first + 1}}}
  return(bag)
}

[i32 effects(heap_alloc)]
bump([array<i32> mut] p) {
  [array<i32> mut] q{p}
  q[1] = 70
  return(q[1] + p[1])
}

[array<i32> effects(heap_alloc)]
dup_array([array<i32>] src) {
  [array<i32> mut] c{src}
  c[0] = 50
  return(c)
}

[array<Slot> effects(heap_alloc)]
dup_slots([array<Slot>] src) {
  [array<Slot> mut] c{src}
  c[0].id = 50
  return(c)
}

[array<i32> effects(heap_alloc)]
pick_array([array<i32>] src, [bool] first) {
  [array<i32> mut] c{src}
  if(first) {
    c[0] = 11
    return(c)
  }
  c[0] = 22
  return(c)
}

[array<i32> effects(heap_alloc)]
forward_array([array<i32>] src) {
  return(dup_array(src))
}

[array<i32>]
pass_array([array<i32>] src) {
  return(src)
}

[array<i32> effects(heap_alloc, io_out)]
forward_pass([array<i32>] src) {
  return(pass_array(dup_array(src)))
}

[effects(heap_alloc)]
dup_inferred([array<i32>] src) {
  [array<i32> mut] c{src}
  c[0] = 50
  return(c)
}

[effects(heap_alloc)]
forward_inferred([array<i32>] src) {
  return(dup_inferred(src))
}

[array<i32>]
literal_array([i32] first) {
  return(array<i32>{first, first + 1})
}

[i32]
total_array([array<i32>] values) {
  return(values[0] + values.count())
}

[array<i32>]
bag_values([Bag] bag) {
  return(bag.values)
}

[array<i32>]
first_bag_values([vector<Bag>] bags) {
  return(bags[0].values)
}

[effects(heap_alloc)]
first_slot_id([array<Slot> copy] src) {
  return(src[0].id + src.count())
}

[effects(heap_alloc)]
bump_slots([array<Slot> copy mut] src) {
  src[0].id = 40
  return(src[0].id)
}

[effects(heap_alloc)]
bump_numbers([array<i32> copy mut] src) {
  src[0] = 40
  return(src[0])
}

[effects(heap_alloc)]
first_note_text([array<Note> copy] src) {
  return(src[0].text.count() + src.count())
}

[effects(heap_alloc)]
rewrite_note([array<Note> copy mut] src) {
  src[0].text = stringFrom("x")
  return(src[0].text.count())
}

[array<Note> effects(heap_alloc)]
dup_notes([array<Note>] src) {
  [array<Note> mut] c{src}
  c[0].text = stringFrom("dup")
  return(c)
}

[array<Note> effects(heap_alloc)]
fresh_notes() {
  return(array<Note>{Note{[text] stringFrom("lit")}, Note{[text] stringFrom("abcd"), [id] 2}})
}

[array<Note> effects(heap_alloc)]
local_notes() {
  [array<Note>] made{array<Note>{Note{[text] stringFrom("local")}}}
  return(made)
}

[array<Note> effects(heap_alloc)]
pass_notes([array<Note> copy] src) {
  return(src)
}

[effects(heap_alloc)]
sum_bag([Bag] bag) {
  return(bag.values[0] + bag.values[1] + bag.values.count())
}

[array<i32> effects(heap_alloc)]
view_of_copy([array<i32>] src) {
  [array<i32> mut] c{src}
  c[0] = 30
  [array<i32>] view{c}
  return(view)
}

[array<i32> effects(heap_alloc)]
view_of_parameter([array<i32>] src) {
  [array<i32> mut] c{src}
  c[0] = 60
  [array<i32>] view{src}
  return(view)
}

[array<i32> effects(heap_alloc)]
view_of_copy_parameter([array<i32> copy] src) {
  [array<i32>] view{src}
  return(view)
}

[array<i32> effects(heap_alloc)]
copied_bag_values([Bag copy] bag) {
  return(bag.values)
}

[array<Note> effects(heap_alloc)]
view_of_note_copy([array<Note>] src) {
  [array<Note> mut] c{src}
  c[0].text = stringFrom("view")
  [array<Note>] view{c}
  return(view)
}

[array<Note> effects(heap_alloc)]
view_of_note_parameter([array<Note> copy] src) {
  [array<Note>] view{src}
  return(view)
}

[array<Note> effects(heap_alloc)]
copied_notebook_notes([Notebook copy] book) {
  return(book.notes)
}
)";

void runArrayFieldProgram(const std::string &name,
                          const std::string &body,
                          const std::string &stdoutText) {
  program_matrix::ProgramCase program;
  program.name = name;
  program.source = ArrayFieldPrelude + R"(
[effects(heap_alloc, io_out)]
main() {
  [i32] blocks{heapLiveBlocks()}
  if(true) {
)" + body + R"(
  }
  print_line(heapLiveBlocks() - blocks)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = stdoutText + "0\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  if (program_matrix::nativeRunsStringHeap()) {
    program.onlyConfigs.push_back("native-O0");
    program.onlyConfigs.push_back("native-O2");
  }
  program_matrix::runProgramMatrix(program);
}

// The same for elements that own String text: the program prints the change of the string heap's bytes in use too.
void runNoteProgram(const std::string &name,
                    const std::string &body,
                    const std::string &stdoutText) {
  runArrayFieldProgram(name,
                       R"(
    [u64] textBefore{stringHeapBytesInUse()}
    if(true) {
)" + body + R"(
    }
    print_line(convert<i32>(stringHeapBytesInUse() - textBefore))
)",
                       stdoutText + "0\n");
}

} // namespace

TEST_CASE("an array field of numbers is built, read, indexed and counted") {
  runArrayFieldProgram("array_field_numbers",
                       R"(
    [Bag] bag{Bag{}}
    print_line(bag.values[0])
    print_line(bag.values[2])
    print_line(bag.values.count())
    print_line(bag.tag)
    [Bag] given{Bag{[values] array<i32>{40, 50}}}
    print_line(given.values[1])
    print_line(given.values.count())
)",
                       "4\n6\n3\n1\n50\n2\n");
}

TEST_CASE("an array field of structs reads its elements and their fields") {
  runArrayFieldProgram("array_field_structs",
                       R"(
    [Course] course{Course{}}
    print_line(course.branches.count())
    print_line(course.branches[0].id)
    print_line(course.branches[1].id)
    print_line(course.branches[0].name.count())
    print_line(course.branches[1].name.count())
)",
                       "2\n7\n9\n2\n4\n");
}

TEST_CASE("a copy of a struct owns its own array buffer") {
  runArrayFieldProgram("array_field_copy_independence",
                       R"(
    [Bag mut] a{make_bag(10)}
    [Bag mut] b{a}
    b.values[0] = 99
    a.values[1] = 77
    print_line(a.values[0])
    print_line(a.values[1])
    print_line(b.values[0])
    print_line(b.values[1])
)",
                       "10\n77\n99\n11\n");
}

TEST_CASE("a struct with an array field is returned, passed and moved without leaks") {
  runArrayFieldProgram("array_field_return_pass_move",
                       R"(
    [Bag] made{make_bag(10)}
    print_line(made.values[0])
    print_line(sum_bag(made))
    print_line(sum_bag(make_bag(1)))
    [Bag mut] source{make_bag(30)}
    [Bag] moved{move(source)}
    print_line(moved.values[1])
)",
                       "10\n23\n5\n31\n");
}

// A `mut` array binding from a place owns a copy of the elements (docs/spec/value-lifecycle.md, Copies); a read-only
// binding views the place. The programs print the heap change last, so a copy that is not freed shows.

TEST_CASE("a mutable array bound from a local array is a copy") {
  runArrayFieldProgram("array_mut_copy_local",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32> mut] b{a}
    b[0] = 9
    a[1] = 7
    print_line(a[0])
    print_line(a[1])
    print_line(b[0])
    print_line(b[1])
    print_line(b.count())
)",
                       "1\n7\n9\n2\n2\n");
}

TEST_CASE("a mutable array bound from a struct field leaves the field unchanged") {
  runArrayFieldProgram("array_mut_copy_field",
                       R"(
    [Bag mut] bag{Bag{}}
    [array<i32> mut] x{bag.values}
    x[0] = 99
    bag.values[2] = 60
    print_line(bag.values[0])
    print_line(bag.values[2])
    print_line(x[0])
    print_line(x[2])
)",
                       "4\n60\n99\n6\n");
}

TEST_CASE("a read-only array binding views its place") {
  runArrayFieldProgram("array_read_only_view",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32>] view{a}
    a[0] = 5
    print_line(view[0])
    [Bag] bag{Bag{}}
    [array<i32>] fieldView{bag.values}
    print_line(fieldView[1])
)",
                       "5\n5\n");
}

TEST_CASE("assigning an array and binding a mutable array from a parameter copy") {
  runArrayFieldProgram("array_mut_assign_and_param",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32> mut] e{array<i32>{7, 8}}
    a = e
    e[0] = 0
    print_line(a[0])
    print_line(a[1])
    a = a
    a[1] = 3
    print_line(a[1])
    [array<i32> mut] other{array<i32>{4, 5}}
    print_line(bump(other))
    print_line(other[1])
)",
                       "7\n8\n3\n75\n5\n");
}

TEST_CASE("a mutable array of structs bound from or assigned an array is a copy") {
  runArrayFieldProgram("array_of_structs_mut_copy",
                       R"(
    [array<Slot> mut] a{array<Slot>{Slot{}, Slot{[id] 3}}}
    [array<Slot> mut] b{a}
    b[0].id = 9
    print_line(a[0].id)
    print_line(b[0].id)
    [array<Slot> mut] c{array<Slot>{Slot{[id] 5}}}
    c = a
    c[1].id = 8
    print_line(a[1].id)
    print_line(c[1].id)
    print_line(c.count())
    c = c
    print_line(c[1].id + c[1].weight)
)",
                       "1\n9\n3\n8\n2\n10\n");
}

// A `mut` array parameter borrows the caller's array: `assign` copies the elements into it, so the caller sees them
// and a later write through the parameter never reaches the source.
TEST_CASE("assigning to a mutable array parameter copies into the caller's array") {
  runArrayFieldProgram("array_mut_param_assign",
                       R"(
    [array<i32> mut] numbers{array<i32>{1, 2}}
    [array<i32> mut] target{array<i32>{3, 4}}
    print_line(assign_numbers(target, numbers))
    print_line(target[0])
    print_line(target[1])
    [array<Slot> mut] slots{array<Slot>{Slot{}, Slot{[id] 4}}}
    [array<Slot> mut] copies{array<Slot>{Slot{[id] 6}, Slot{}}}
    print_line(assign_slots(copies, slots))
    print_line(copies[0].id)
    print_line(copies[1].id)
    print_line(slots[0].id)
)",
                       "1\n9\n2\n1\n9\n4\n1\n");
}

TEST_CASE("assigning an array of another count to a mutable array parameter stops") {
  program_matrix::ProgramCase program;
  program.name = "array_mut_param_assign_count";
  program.source = ArrayFieldPrelude + R"(
[effects(heap_alloc, io_out)]
main() {
  [array<i32> mut] numbers{array<i32>{1, 2, 3}}
  [array<i32> mut] target{array<i32>{3, 4}}
  print_line(assign_numbers(target, numbers))
  return(0)
}
)";
  program.exitCode = 3;
  program.stdoutText = "";
  program.vmStderr = "array index out of bounds\n";
  program.nativeStderr = "array index out of bounds\n";
  program.cppStderr = "array index out of bounds\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  if (program_matrix::nativeRunsStringHeap()) {
    program.onlyConfigs.push_back("native-O0");
    program.onlyConfigs.push_back("native-O2");
  }
  program_matrix::runProgramMatrix(program);
}

// A definition that returns a `mut` array copy hands the caller a heap buffer: a binding of the call result (`mut` or
// not) owns it, `assign` frees the buffer it replaces, and a call result that is only read is freed at the end of
// the statement. The programs print the heap change last.

TEST_CASE("a returned mutable array copy is owned by the binding of the call") {
  runArrayFieldProgram("array_returned_copy_bindings",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32> mut] d{dup_array(a)}
    [array<i32>] e{pick_array(a, true)}
    [array<i32>] g{pick_array(a, false)}
    [array<i32> mut] l{literal_array(3)}
    print_line(d[0])
    print_line(e[0] + g[0])
    print_line(a[0])
    l = dup_array(l)
    print_line(l[0] + l[1])
    [array<i32>] f{forward_array(a)}
    print_line(f[0])
)",
                       "50\n33\n1\n54\n50\n");
}

TEST_CASE("a returned array of structs is owned by the binding of the call") {
  runArrayFieldProgram("array_of_structs_returned_copy",
                       R"(
    [array<Slot> mut] a{array<Slot>{Slot{}, Slot{[id] 3}}}
    [array<Slot> mut] d{dup_slots(a)}
    [array<Slot>] e{dup_slots(a)}
    d[1].id = 7
    print_line(d[0].id)
    print_line(e[0].id)
    print_line(a[0].id)
    print_line(dup_slots(a)[0].id)
    print_line(dup_slots(a)[1].id + dup_slots(a).count())
    print_line(d[1].id + e[1].id)
)",
                       "50\n50\n1\n50\n5\n10\n");
}

TEST_CASE("a returned array copy that is only read inside an expression is freed") {
  runArrayFieldProgram("array_returned_copy_expressions",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32> mut] d{dup_array(a)}
    print_line(dup_array(a)[1])
    print_line(dup_array(a).count())
    print_line(total_array(dup_array(a)) + total_array(d))
    d = dup_array(d)
    [i32 mut] i{0}
    while(i < 3) {
      [array<i32>] h{dup_array(a)}
      print_line(h[0] + dup_array(a)[0])
      i = i + 1
    }
)",
                       "2\n2\n104\n100\n100\n100\n");
}

TEST_CASE("a returned array copy is not freed twice when the callee returns it") {
  runArrayFieldProgram("array_returned_copy_forwarded",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32>] f{forward_array(a)}
    [array<i32> mut] g{forward_array(f)}
    g[1] = 9
    print_line(f[0] + f[1] + g[1])
    print_line(forward_array(g)[1])
)",
                       "61\n9\n");
}

// A returned array that is an argument of a call that returns an array can be returned by that call as it is
// (`pass_array`) or copied by it (`dup_array`): either way exactly one owner frees the buffer.

TEST_CASE("a returned array passed to a call that returns an array is freed once") {
  runArrayFieldProgram("array_returned_copy_passed_on",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32>] p{pass_array(dup_array(a))}
    [array<i32> mut] m{pass_array(dup_array(a))}
    m[1] = 8
    print_line(p[0] + p[1])
    print_line(m[0] + m[1])
    print_line(pass_array(dup_array(a))[0])
    print_line(dup_array(dup_array(a))[0] + dup_array(pass_array(a)).count())
    [array<i32>] q{pass_array(pass_array(dup_array(a)))}
    print_line(q[0])
    [array<i32>] r{forward_pass(a)}
    print_line(r[0] + r[1])
    m = pass_array(dup_array(m))
    print_line(m[1])
    print_line(total_array(pass_array(dup_array(a))))
)",
                       "52\n58\n50\n52\n50\n52\n8\n52\n");
}

TEST_CASE("a returned array whose definition has no declared result type is freed") {
  runArrayFieldProgram("array_returned_copy_inferred",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32> mut] x{dup_inferred(a)}
    x[1] = 9
    [array<i32>] y{forward_inferred(a)}
    print_line(x[0] + x[1])
    print_line(y[0] + y[1])
    print_line(dup_inferred(a)[0] + dup_inferred(a).count())
    x = dup_inferred(x)
    print_line(pass_array(dup_inferred(x))[1])
    print_line(total_array(dup_inferred(a)))
)",
                       "59\n52\n52\n9\n52\n");
}

// An `array<T>` field built from a returned array takes an owned buffer over and clones any other array, in a
// binding and in a temporary struct passed on.

TEST_CASE("a struct built from a returned array takes its buffer over") {
  runArrayFieldProgram("array_field_from_returned_array",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [Bag] bag{Bag{[values] dup_array(a)}}
    print_line(bag.values[0] + bag.values[1])
    [Bag] view{Bag{[values] pass_array(a)}}
    print_line(view.values[0] + view.values[1])
    print_line(sum_bag(Bag{[values] dup_array(a)}))
    [Bag mut] m{Bag{[values] dup_inferred(a), [tag] 3}}
    m.values[1] = 9
    print_line(m.values[0] + m.values[1] + m.tag)
    [Bag] p{Bag{[values] pass_array(dup_array(a))}}
    print_line(p.values[0])
    print_line(a[0])
)",
                       "52\n3\n54\n62\n50\n1\n");
}

// A `mut` array bound from a call that returns a view (a parameter, a field, an element's field, a frame array)
// gets a copy of its own; an owned returned buffer is taken over without one.

TEST_CASE("a mut array bound from a returned view gets its own copy") {
  runArrayFieldProgram("array_mut_from_returned_view",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32> mut] q{pass_array(a)}
    q[0] = 7
    print_line(a[0] * 10 + q[0])
    [Bag] bag{Bag{}}
    [array<i32> mut] v{bag_values(bag)}
    v[0] = 8
    print_line(bag.values[0] * 10 + v[0])
    [vector<Bag> mut] bags{vector<Bag>{}}
    bags.push(Bag{})
    [array<i32> mut] e{first_bag_values(bags)}
    e[1] = 9
    print_line(bags[0].values[1] * 10 + e[1])
    [array<i32> mut] l{literal_array(3)}
    l[0] = 6
    print_line(l[0] + l[1])
    [array<i32> mut] d{forward_array(a)}
    d[1] = 3
    print_line(a[1] * 10 + d[0] + d[1])
)",
                       "17\n48\n59\n10\n73\n");
}

TEST_CASE("structs with array fields live in vectors and are copied with them") {
  runArrayFieldProgram("array_field_in_vector",
                       R"(
    [vector<Bag> mut] bags{vector<Bag>{}}
    bags.push(make_bag(20))
    [Bag] kept{make_bag(40)}
    bags.push(kept)
    print_line(bags.count())
    print_line(bags[0].values[1])
    [vector<Bag> mut] copied{bags}
    print_line(copied[1].values[0])
    print_line(kept.values[1])
)",
                       "2\n21\n40\n41\n");
}

// An `array<T>` field whose elements own String text copies each element's text with the struct and destroys it with
// the struct; a literal's elements are taken over.

TEST_CASE("an array field of structs holding Strings is built, copied and assigned") {
  runNoteProgram("array_field_string_elements_copy",
                 R"(
    [Notebook mut] empty{Notebook{}}
    print_line(empty.notes.count())
    print_line(empty.notes[0].id)
    [Notebook mut] book{make_notebook(2)}
    [Notebook mut] copy{book}
    copy.notes[0].text = stringFrom("zzzz")
    print_line(book.notes[0].text.count())
    print_line(copy.notes[0].text.count())
    print_line(copy.notes[1].text.count())
    empty.notes = book.notes
    book.notes[1].text = stringFrom("x")
    print_line(empty.notes[1].text.count())
    empty.notes = array<Note>{Note{[text] stringFrom("q")}}
    print_line(empty.notes[0].text.count())
    empty.notes = empty.notes
    print_line(empty.notes[0].text.count())
)",
                 "1\n1\n3\n4\n2\n2\n1\n1\n");
}

TEST_CASE("an array field of structs holding Strings is returned, passed and moved") {
  runNoteProgram("array_field_string_elements_moves",
                 R"(
    [Notebook] book{make_notebook(5)}
    print_line(book.notes[0].id)
    print_line(first_note_length(book))
    print_line(first_note_length(make_notebook(6)))
    [Notebook mut] moved{move(book)}
    print_line(moved.notes[1].text.count())
    [vector<Notebook> mut] books{vector<Notebook>{}}
    books.push(moved)
    books.push(make_notebook(7))
    [vector<Notebook> mut] copies{books}
    books[0].notes[0].text = stringFrom("")
    print_line(copies[0].notes[0].text.count())
    print_line(copies[1].notes[0].id)
)",
                 "5\n5\n5\n2\n3\n7\n");
}

// An `array<T>` local whose elements own String text copies each element's text when it copies a place, destroys
// the elements it owned when it is assigned or its scope ends, and owns the elements of a literal it is bound to.

TEST_CASE("an array local of structs holding Strings copies and destroys its elements") {
  runNoteProgram("array_local_string_elements_bind",
                 R"(
    [array<Note> mut] a{array<Note>{Note{[text] stringFrom("abcdefgh")}, Note{[id] 2}}}
    [array<Note> mut] b{a}
    b[0].text = stringFrom("xy")
    print_line(a[0].text.count())
    print_line(b[0].text.count())
    print_line(b[1].id)
    [array<Note>] view{a}
    print_line(view[0].text.count())
    [array<Note>] fixed{array<Note>{Note{[text] stringFrom("abc")}}}
    print_line(fixed[0].text.count())
    [Notebook] book{make_notebook(3)}
    [array<Note> mut] notes{book.notes}
    notes[1].text = stringFrom("")
    print_line(book.notes[1].text.count())
    print_line(notes[0].text.count())
)",
                 "8\n2\n2\n8\n3\n2\n3\n");
}

TEST_CASE("assigning an array local of structs holding Strings replaces its elements") {
  runNoteProgram("array_local_string_elements_assign",
                 R"(
    [array<Note> mut] a{array<Note>{Note{[text] stringFrom("abcd")}}}
    [array<Note> mut] c{array<Note>{Note{[text] stringFrom("q")}}}
    c = a
    a[0].text = stringFrom("zz")
    print_line(c[0].text.count())
    c = array<Note>{Note{[text] stringFrom("hello")}, Note{[id] 4}}
    print_line(c[0].text.count())
    print_line(c.count())
    c = c
    print_line(c[0].text.count() + c[1].id)
    [array<Note> mut] d{c}
    d = a
    print_line(d[0].text.count())
    print_line(assign_notes(d))
    print_line(d[0].text.count())
    print_line(a[0].text.count())
)",
                 "4\n5\n2\n9\n2\n5\n1\n1\n2\n");
}

// A `copy` parameter of an array owns a copy of the caller's array: a write through it never reaches the caller, the
// copied elements run their copy code, and the callee's scope end destroys them and frees the buffer. A temporary
// argument is the callee's as it is.

TEST_CASE("a copy parameter of an array of structs owns a copy of the caller's array") {
  runNoteProgram("array_copy_parameters",
                 R"(
    [array<Slot> mut] slots{array<Slot>{Slot{[id] 5}, Slot{}}}
    print_line(first_slot_id(slots))
    print_line(bump_slots(slots) + slots[0].id)
    print_line(first_slot_id(dup_slots(slots)) + first_slot_id(array<Slot>{Slot{[id] 3}}))
    [array<i32> mut] numbers{array<i32>{6}}
    print_line(bump_numbers(numbers) + numbers[0])
    [array<Note> mut] notes{array<Note>{Note{[text] stringFrom("abcdefgh")}}}
    print_line(first_note_text(notes))
    print_line(rewrite_note(notes) + notes[0].text.count())
    print_line(first_note_text(array<Note>{Note{[text] stringFrom("abc")}, Note{}}))
)",
                 "7\n45\n56\n46\n9\n9\n5\n");
}

// A struct built or returned inside an expression and only read through a field lives to the end of the statement
// and is destroyed there, so the buffer of its array field is freed and is still alive while it is read.

TEST_CASE("a field read of a temporary struct with an array field frees the buffer") {
  runArrayFieldProgram("array_field_temporary_struct_read",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    print_line(Bag{}.values[0])
    print_line(Bag{}.values.count())
    print_line(Bag{}.tag)
    print_line(Bag{[values] dup_array(a)}.values[0])
    print_line(Bag{[values] a}.values[1])
    print_line(make_bag(8).values[1])
    print_line(make_bag(8).values.count() + make_bag(8).tag)
)",
                       "4\n3\n1\n50\n2\n9\n3\n");
}

// Assigning a whole `array<T>` field gives the field a buffer of its own (a copy of a place, the buffer of an owned
// returned array) and frees the buffer it held.

TEST_CASE("assigning a whole array field frees the old buffer") {
  runArrayFieldProgram("array_field_assign_whole",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [Bag mut] bag{Bag{}}
    bag.values = array<i32>{7, 8}
    print_line(bag.values.count())
    bag.values = bag.values
    bag.values[0] = 9
    print_line(bag.values[0] + bag.values[1])
    [Bag] other{make_bag(20)}
    bag.values = other.values
    bag.values[0] = 1
    print_line(other.values[0] + bag.values[0])
    bag.values = dup_array(a)
    print_line(bag.values[0] + bag.values[1])
    bag.values = a
    a[0] = 3
    print_line(bag.values[0])
    print_line(bag.values.count())
)",
                       "2\n17\n21\n52\n1\n2\n");
}

// A returned array of structs whose copy or destroy runs code hands its elements on with it: an owned buffer (a
// `mut` copy, a `copy` parameter) and a returned literal's frame elements go to the binding, are destroyed at the end
// of the statement when the result is only indexed, and a `mut` binding owns its elements.

TEST_CASE("a definition returns an array of structs that own a String") {
  runNoteProgram("returned_array_string_elements",
                 R"(
    [array<Note> mut] a{array<Note>{Note{[text] stringFrom("abcdefgh")}}}
    [array<Note> mut] d{dup_notes(a)}
    [array<Note>] e{dup_notes(a)}
    print_line(d[0].text.count())
    print_line(e[0].text.count())
    print_line(a[0].text.count())
    print_line(dup_notes(a)[0].text.count())
    [array<Note>] f{fresh_notes()}
    print_line(f[1].text.count())
    [array<Note> mut] m{fresh_notes()}
    m[0].text = stringFrom("changed")
    print_line(m[0].text.count())
    print_line(fresh_notes()[0].text.count())
    [array<Note> mut] p{pass_notes(a)}
    p[0].text = stringFrom("xy")
    print_line(p[0].text.count() + a[0].text.count())
    print_line(pass_notes(a)[0].id)
    [array<Note>] l{local_notes()}
    print_line(l[0].text.count())
    print_line(local_notes()[0].text.count())
)",
                 "3\n3\n8\n3\n4\n7\n3\n10\n1\n5\n5\n");
}

TEST_CASE("an array field takes a returned array of structs that own a String") {
  runNoteProgram("returned_array_string_elements_fields",
                 R"(
    [array<Note> mut] a{array<Note>{Note{[text] stringFrom("abcdefgh")}}}
    [Notebook] b1{Notebook{[notes] fresh_notes()}}
    print_line(b1.notes[1].text.count())
    [Notebook] b2{Notebook{[notes] pass_notes(a)}}
    print_line(b2.notes[0].text.count())
    [Notebook] b3{Notebook{[notes] dup_notes(a)}}
    print_line(b3.notes[0].text.count())
    [Notebook mut] b4{Notebook{}}
    b4.notes = fresh_notes()
    print_line(b4.notes[0].text.count())
    b4.notes = pass_notes(a)
    print_line(b4.notes[0].text.count())
    b4.notes = dup_notes(a)
    print_line(b4.notes[0].text.count())
    print_line(a[0].text.count())
)",
                 "4\n8\n3\n3\n8\n3\n8\n");
}

// Returning a read-only view of an array the callee owns (a `mut` copy, a `copy` parameter, an array field of a
// `copy` struct parameter) hands the owned buffer and its elements to the caller instead of freeing them when the
// callee's body ends.

TEST_CASE("a returned view of an array the callee owns hands the buffer on") {
  runArrayFieldProgram("returned_view_of_owned_array",
                       R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    [array<i32>] v{view_of_copy(a)}
    print_line(v[0] + v[1])
    [array<i32> mut] m{view_of_copy(a)}
    m[1] = 9
    print_line(m[0] + m[1])
    print_line(view_of_copy(a)[0])
    [array<i32>] p{view_of_copy_parameter(a)}
    print_line(p[0] + p[1])
    print_line(view_of_copy_parameter(a)[1])
    [Bag] bag{Bag{}}
    [array<i32>] f{copied_bag_values(bag)}
    print_line(f[0] + f[2])
    print_line(copied_bag_values(bag)[1] + bag.values[1])
    [array<i32>] r{view_of_parameter(a)}
    print_line(r[0] + a[0])
    [array<i32> mut] s{view_of_parameter(a)}
    s[0] = 5
    print_line(s[0] + a[0])
    print_line(a[0])
)",
                       "32\n39\n30\n3\n2\n10\n10\n2\n6\n1\n");
}

TEST_CASE("a returned view of an array of structs that own a String hands the elements on") {
  runNoteProgram("returned_view_of_owned_string_elements",
                 R"(
    [array<Note> mut] a{array<Note>{Note{[text] stringFrom("abcdefgh")}}}
    [array<Note>] v{view_of_note_copy(a)}
    print_line(v[0].text.count())
    print_line(view_of_note_copy(a)[0].text.count())
    [array<Note>] p{view_of_note_parameter(a)}
    print_line(p[0].text.count())
    [array<Note> mut] q{view_of_note_parameter(a)}
    q[0].text = stringFrom("x")
    print_line(q[0].text.count() + a[0].text.count())
    [Notebook] book{Notebook{[notes] array<Note>{Note{[text] stringFrom("abc")}}}}
    [array<Note>] n{copied_notebook_notes(book)}
    print_line(n[0].text.count() + book.notes[0].text.count())
    print_line(copied_notebook_notes(book)[0].text.count())
)",
                 "4\n4\n8\n9\n6\n3\n");
}

// A call that returns an array and whose result nobody uses frees the result at the end of its statement: an owned
// buffer and the elements it owns, a returned literal's elements; a view of the caller's array stays the caller's.

TEST_CASE("a discarded returned array is freed at the end of its statement") {
  runNoteProgram("discarded_returned_arrays",
                 R"(
    [array<i32> mut] a{array<i32>{1, 2}}
    dup_array(a)
    pass_array(a)
    literal_array(3)
    view_of_copy_parameter(a)
    print_line(a[0] + a[1])
    [array<Note> mut] notes{array<Note>{Note{[text] stringFrom("abcdefgh")}}}
    dup_notes(notes)
    fresh_notes()
    pass_notes(notes)
    view_of_note_copy(notes)
    print_line(notes[0].text.count())
    [i32 mut] i{0}
    while(i < 3) {
      dup_array(a)
      dup_notes(notes)
      i = i + 1
    }
    print_line(i)
)",
                 "3\n8\n3\n");
}

TEST_SUITE_END();
