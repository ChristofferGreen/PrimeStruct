#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.user_shadows");

// A user definition can take the place of a collection helper or constructor spelling
// (docs/spec/type-system.md, rooted same-path shadows). The same program gives the same output on every backend.

TEST_CASE("rooted vector count and capacity shadows win for calls and not for methods") {
  program_matrix::ProgramCase program;
  program.name = "shadow_rooted_vector_helpers";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
/vector/count([vector<i32>] values) {
  return(97i32)
}

[effects(heap_alloc), return<int>]
/vector/capacity([vector<i32>] values) {
  return(77i32)
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [vector<i32>] values{vector<i32>(1i32, 2i32)}
  print_line(count(values))
  print_line(values.count())
  print_line(capacity(values))
  print_line(values.capacity())
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "97\n2\n77\n2\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("user array at and at_unsafe methods shadow the builtin ones") {
  program_matrix::ProgramCase program;
  program.name = "shadow_array_at_methods";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[return<int>]
/array/at([array<i32>] values, [i32] index) {
  return(63i32)
}

[return<int>]
/array/at_unsafe([array<i32>] values, [i32] index) {
  return(86i32)
}

[effects(io_out), return<int>]
main() {
  [array<i32>] values{array<i32>(1i32, 2i32)}
  print_line(values.at(1i32))
  print_line(values.at_unsafe(1i32))
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "63\n86\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("user functions named push, vector and map are ordinary calls") {
  program_matrix::ProgramCase program;
  program.name = "shadow_builtin_names_calls";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[return<int>]
push([i32] left, [i32] right) {
  return(plus(left, right))
}

[return<int> effects(none)]
vector([i32] value) {
  return(value)
}

[return<int>]
map([i32] key, [i32] value) {
  return(plus(key, value))
}

[effects(io_out), return<int>]
main() {
  print_line(push(4i32, 3i32))
  print_line(vector([value] 9i32))
  print_line(map([key] 4i32, [value] 6i32))
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "7\n9\n10\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("user vector and map functions take a block") {
  program_matrix::ProgramCase program;
  program.name = "shadow_builtin_names_blocks";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[return<int> effects(none)]
vector([i32] value) {
  return(value)
}

[return<int>]
map([i32] key, [i32] value) {
  return(plus(key, value))
}

[effects(io_out), return<int>]
main() {
  [i32 mut] block_vector{0i32}
  [i32 mut] block_map{0i32}
  [effects(none)]
  vector(9i32) {
    assign(block_vector, 4i32)
  }
  map(4i32, 6i32) {
    assign(block_map, 7i32)
  }
  print_line(block_vector)
  print_line(block_map)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "4\n7\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a block-form call and a value call of one user function share a body") {
  program_matrix::ProgramCase program;
  program.name = "user_call_block_and_value_calls";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[return<int> effects(none)]
twice([i32] value) {
  return(plus(value, value))
}

[return<int> effects(none)]
vector([i32] value) {
  return(value)
}

[return<int>]
map([i32] key, [i32] value) {
  return(plus(key, value))
}

[effects(io_out), return<int>]
main() {
  [i32 mut] seen{0i32}
  [effects(none)]
  twice(9i32) {
    assign(seen, 4i32)
  }
  print_line(twice(5i32))
  print_line(seen)
  [i32] kept{twice(7i32) { assign(seen, 6i32) }}
  print_line(kept)
  print_line(seen)
  [effects(none)]
  vector(9i32) {
    assign(seen, 8i32)
  }
  map(4i32, 6i32) {
    assign(seen, plus(seen, 1i32))
  }
  print_line(vector(3i32))
  print_line(map(1i32, 2i32))
  print_line(seen)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "10\n4\n14\n6\n3\n3\n9\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a bare statement call of a user vector, map or array function runs it") {
  program_matrix::ProgramCase program;
  program.name = "user_shadow_statement_calls";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[effects(io_out), return<int>]
vector([i32] value) {
  print_line(value)
  return(plus(value, 1i32))
}

[effects(io_out), return<int>]
map([i32] key, [i32] value) {
  print_line(plus(key, value))
  return(key)
}

[effects(io_out), return<int>]
array([i32] value) {
  print_line(multiply(value, 2i32))
  return(value)
}

[effects(io_out), return<int>]
main() {
  vector(9i32)
  map(4i32, 6i32)
  array(5i32)
  print_line(vector(3i32))
  print_line(map(1i32, 2i32))
  print_line(array(7i32))
  [i32] kept{vector(20i32)}
  print_line(kept)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "9\n10\n10\n3\n4\n3\n1\n14\n7\n20\n21\n";
  program_matrix::runProgramMatrix(program);
}

// A bare `Task` names the program's own struct of that name; the handle spelling is always `Task<T>` and stays the
// builtin (docs/spec/type-system.md, "User types named like builtin types").
TEST_CASE("a user struct named Task is a struct in bindings, fields, parameters and returns") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_task";
  program.source = R"(
[struct]
Task() {
  [i32] id{7}
  [i32] weight{2}
}

[struct]
Queue() {
  [Task] head{Task{[id] 4}}
}

[Task]
make_task([i32] id) {
  return(Task{[id] id, [weight] 5})
}

[i32]
score([Task] task) {
  return(task.id * task.weight)
}

[effects(io_out)]
main() {
  [Task mut] plain{Task{}}
  [Task] made{make_task(3)}
  [Queue] queue{Queue{}}
  plain.id = 9
  print_line(plain.id)
  print_line(score(made))
  print_line(queue.head.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "9\n15\n4\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user struct named Task leaves the Task<T> handle builtin") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_task_handle";
  program.source = R"(
[struct]
Task() {
  [i32] id{7}
}

[i32]
double_it([i32] value) {
  return(value * 2)
}

[effects(task, io_out)]
main() {
  [Task<i32>] handle{[spawn] double_it(21)}
  [Task] own{Task{[id] 1}}
  print_line(wait(handle))
  print_line(own.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "42\n1\n";
  program_matrix::runProgramMatrix(program);
}

// The same rule holds for the other builtin generic type names (`File<Mode>`, `Buffer<T>`): the bare spelling names
// the program's own struct and the templated spelling stays the builtin.
TEST_CASE("a user struct named File is a struct in bindings, fields, parameters and returns") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_file";
  program.source = R"(
[struct]
File() {
  [i32] id{7}
  [i32] size{2}
}

[struct]
Folder() {
  [File] first{File{[id] 4}}
}

[File]
make_file([i32] id) {
  return(File{[id] id, [size] 5})
}

[i32]
weigh([File] file) {
  return(file.id * file.size)
}

[effects(io_out)]
main() {
  [File mut] plain{File{}}
  [File] made{make_file(3)}
  [Folder] folder{Folder{}}
  plain.id = 9
  print_line(plain.id)
  print_line(weigh(made))
  print_line(folder.first.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "9\n15\n4\n";
  program_matrix::runProgramMatrix(program);
}

// `File<Mode>` is the builtin handle next to the user's `File` struct, including inside the /std/file helpers, so a
// program can import /std/file/* and still construct its own `File{}`.
TEST_CASE("a user struct named File leaves the File<Mode> handle and /std/file builtin") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_file_handle";
  program.source = R"(
import /std/file/*

[struct]
File() {
  [i32] id{7}
}

[effects(io_out)]
on_file_err([FileError] err) {
  print_line(err.status())
}

[Result<FileError> effects(file_write, io_out) on_error<FileError, /on_file_err>]
write_lines() {
  [File<Write>] file{File<Write>("program_matrix_shadow_file_probe.txt")?}
  file.write("ab")?
  file.writeLine("c")?
  return(Result.ok())
}

[i32 effects(io_out, file_read) on_error<FileError, /on_file_err>]
read_one([File<Read>] file) {
  [i32 mut] byte{0}
  file.readByte(byte)?
  return(byte)
}

[i32 effects(io_out, file_read) on_error<FileError, /on_file_err>]
read_back() {
  [File<Read>] file{File<Read>("program_matrix_shadow_file_probe.txt")?}
  print_line(read_one(file))
  print_line(read_one(file))
  return(read_one(file))
}

[effects(io_out, file_read, file_write)]
main() {
  [File] own{File{[id] 1}}
  write_lines()
  print_line(read_back())
  print_line(own.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "97\n98\n99\n1\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user struct named Buffer is a struct in bindings, fields, parameters and returns") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_buffer";
  program.source = R"(
[struct]
Buffer() {
  [i32] id{7}
  [i32] size{2}
}

[struct]
Ring() {
  [Buffer] head{Buffer{[id] 4}}
}

[Buffer]
make_buffer([i32] id) {
  return(Buffer{[id] id, [size] 5})
}

[i32]
weigh([Buffer] buffer) {
  return(buffer.id * buffer.size)
}

[effects(io_out)]
main() {
  [Buffer mut] plain{Buffer{}}
  [Buffer] made{make_buffer(3)}
  [Ring] ring{Ring{}}
  plain.id = 9
  print_line(plain.id)
  print_line(weigh(made))
  print_line(ring.head.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "9\n15\n4\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user struct named Buffer leaves the Buffer<T> type builtin") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_buffer_builtin";
  program.source = R"(
import /std/gfx/*

[struct]
Buffer() {
  [i32] id{7}
}

[effects(gpu_dispatch, io_out)]
main() {
  [Buffer<i32>] gpu{/std/gfx/Buffer/upload(array<i32>(1, 2, 3))}
  [Buffer] own{Buffer{[id] 1}}
  print_line(own.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n";
  program_matrix::runProgramMatrix(program);
}

// The map's entry type keeps its name to the map module: a user struct named `Entry` is the user's struct in a vector
// and its helpers, beside a map.
TEST_CASE("a user struct named Entry is a struct in a vector beside a map") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_entry";
  program.source = R"(
import /std/collections/vector/*
import /std/collections/*

[struct]
Entry() {
  [i32] key{0}
  [i32] weight{1}
}

[i32 effects(heap_alloc)]
distinct([vector<Entry>] log) {
  [map<i32, i32> mut] seen{map<i32, i32>{}}
  for([i32 mut] n{0}; n < log.count(); ++n) {
    seen.insert(log[n].key, log[n].weight)
  }
  return(seen.count())
}

[effects(heap_alloc, io_out)]
main() {
  [vector<Entry> mut] log{vector<Entry>{}}
  log.push(Entry{[key] 4, [weight] 2})
  log.push(Entry{[key] 5, [weight] 3})
  log.push(Entry{[key] 4, [weight] 6})
  [vector<Entry>] copied{log}
  print_line(distinct(copied))
  print_line(copied[2].weight)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "2\n6\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user struct named Pointer is a struct in bindings, fields, parameters and returns") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_pointer";
  program.source = R"(
[struct]
Pointer() {
  [i32] id{7}
  [i32] size{2}
}

[struct]
Ring() {
  [Pointer] head{Pointer{[id] 4}}
}

[Pointer]
make_pointer([i32] id) {
  return(Pointer{[id] id, [size] 5})
}

[i32]
weigh([Pointer] item) {
  return(item.id * item.size)
}

[effects(io_out)]
main() {
  [Pointer mut] plain{Pointer{}}
  [Pointer] made{make_pointer(3)}
  [Ring] ring{Ring{}}
  plain.id = 9
  print_line(plain.id)
  print_line(weigh(made))
  print_line(ring.head.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "9\n15\n4\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user struct named Reference is a struct in bindings, fields, parameters and returns") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_reference";
  program.source = R"(
[struct]
Reference() {
  [i32] id{7}
  [i32] size{2}
}

[struct]
Ring() {
  [Reference] head{Reference{[id] 4}}
}

[Reference]
make_reference([i32] id) {
  return(Reference{[id] id, [size] 5})
}

[i32]
weigh([Reference] item) {
  return(item.id * item.size)
}

[effects(io_out)]
main() {
  [Reference mut] plain{Reference{}}
  [Reference] made{make_reference(3)}
  [Ring] ring{Ring{}}
  plain.id = 9
  print_line(plain.id)
  print_line(weigh(made))
  print_line(ring.head.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "9\n15\n4\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("user structs named Pointer and Reference leave Pointer<T> and Reference<T> builtin") {
  program_matrix::ProgramCase program;
  program.name = "shadow_user_struct_named_pointer_reference_builtin";
  program.source = R"(
[struct]
Pointer() {
  [i32] id{7}
}

[struct]
Reference() {
  [i32] id{8}
}

[i32]
read_through([Reference<i32>] value) {
  return(value + 1)
}

[effects(io_out)]
main() {
  [i32 mut] value{5}
  [Pointer<i32>] ptr{location(value)}
  [Pointer] own_pointer{Pointer{[id] 1}}
  [Reference] own_reference{Reference{[id] 2}}
  print_line(read_through(location(value)))
  print_line(own_pointer.id + own_reference.id)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "6\n3\n";
  program_matrix::runProgramMatrix(program);
}

// A local value or parameter shadows a definition of the same name in value position; call syntax still reaches the
// definition (docs/spec/language-core.md, Bare zero-argument execution).
TEST_CASE("a local named like a definition wins as a bare name, calls keep the definition") {
  program_matrix::ProgramCase program;
  program.name = "shadow_local_named_like_definition";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[i32 effects(none)]
answer() {
  return(40)
}

[i32 effects(none)]
helper() {
  [i32] answer{3}
  return(answer + answer())
}

[i32 effects(none)]
with_parameter([i32] answer) {
  return(answer + 1)
}

[effects(io_out)]
main() {
  print_line(helper())
  print_line(with_parameter(6))
  print_line(answer)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "43\n7\n40\n";
  program_matrix::runProgramMatrix(program);
}

TEST_SUITE_END();
