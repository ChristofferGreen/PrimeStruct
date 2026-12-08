#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.lifecycle");

// Destructors run automatically (docs/spec/value-lifecycle.md): an owning local is destroyed
// when its scope ends on every exit path, unless its value was moved or returned; field
// initializers and assignments copy from places so no two values own the same storage.

TEST_CASE("Destroy runs at scope end in reverse order, and for a moved value in the callee") {
  program_matrix::ProgramCase program;
  program.name = "destroy_scope_end";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[struct]
Noisy() {
  [i32 mut] id{0i32}
  [i64 mut] pad{0i64}

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[effects(io_out) return<void>]
scoped() {
  [Noisy] first{Noisy{1i32, 0i64}}
  [Noisy] second{Noisy{2i32, 0i64}}
  if(true) {
    [Noisy] inner{Noisy{3i32, 0i64}}
  }
}

[effects(io_out) return<i32>]
early([bool] leave) {
  [Noisy] guard{Noisy{4i32, 0i64}}
  if(leave) {
    return(1i32)
  }
  [Noisy] later{Noisy{5i32, 0i64}}
  return(2i32)
}

[effects(io_out) return<void>]
take([Noisy move] value) {
}

[effects(io_out) return<Noisy>]
make() {
  [Noisy] made{Noisy{6i32, 0i64}}
  return(made)
}

[effects(io_out) return<int>]
main() {
  scoped()
  print_line(100i32)
  early(true)
  print_line(101i32)
  early(false)
  print_line(102i32)
  [Noisy] moved{Noisy{7i32, 0i64}}
  take(move(moved))
  print_line(103i32)
  for([i32 mut] i{0i32}, i < 2i32, i++) {
    [Noisy] each{Noisy{8i32, 0i64}}
  }
  print_line(104i32)
  [Noisy] got{make()}
  print_line(105i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "3\n2\n1\n100\n4\n101\n5\n4\n102\n7\n103\n8\n8\n104\n105\n6\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a return from a nested block destroys the enclosing locals") {
  program_matrix::ProgramCase program;
  program.name = "destroy_nested_return";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[struct]
Noisy() {
  [i32 mut] id{0i32}
  [i64 mut] pad{0i64}

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}


[effects(io_out) return<i32>]
nested_return() {
  [Noisy] outer{Noisy{1i32, 0i64}}
  if(true) {
    [Noisy] inner{Noisy{2i32, 0i64}}
    return(1i32)
  }
  return(0i32)
}

[effects(io_out) return<int>]
main() {
  nested_return()
  print_line(100i32)
  for([i32 mut] i{0i32}, i < 3i32, i++) {
    [Noisy] each{Noisy{3i32, 0i64}}
    if(i == 1i32) {
      [Noisy] deep{Noisy{4i32, 0i64}}
    }
  }
  print_line(101i32)
  if(true) {
    [Noisy] top{Noisy{5i32, 0i64}}
    return(0i32)
  }
  return(1i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "2\n1\n100\n3\n4\n3\n3\n101\n5\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a struct field initialized from a local owns its own copy") {
  program_matrix::ProgramCase program;
  program.name = "destroy_constructor_field_copy";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Bag() {
  [Vector<i32> mut] items{vector<i32>()}
  [i32 mut] tag{0i32}
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Vector<i32> mut] items{vector<i32>()}
  vectorPush<i32>(items, 4i32)
  [Bag] bag{Bag{items, 1i32}}
  print_line(vectorCount<i32>(bag.items))
  print_line(vectorCount<i32>(items))
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n1\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("assigning an owning value destroys the old one and copies the new one") {
  program_matrix::ProgramCase program;
  program.name = "destroy_owned_assignment";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Bag() {
  [Vector<i32> mut] items{vector<i32>()}
  [i32 mut] tag{0i32}
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Vector<i32> mut] a{vector<i32>()}
  vectorPush<i32>(a, 4i32)
  [Vector<i32> mut] b{vector<i32>()}
  assign(b, a)
  vectorPush<i32>(b, 5i32)
  print_line(vectorCount<i32>(a))
  print_line(vectorCount<i32>(b))
  [Bag mut] bag{Bag{}}
  assign(bag.items, a)
  print_line(vectorCount<i32>(bag.items))
  b = vector<i32>()
  print_line(vectorCount<i32>(b))
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n2\n1\n0\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a container destroys its elements when they are dropped") {
  program_matrix::ProgramCase program;
  program.name = "destroy_container_elements";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [i64 mut] pad{0i64}

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Vector<Noisy> mut] items{vector<Noisy>()}
  vectorPush<Noisy>(items, Noisy{1i32, 0i64})
  vectorPush<Noisy>(items, Noisy{2i32, 0i64})
  vectorPush<Noisy>(items, Noisy{3i32, 0i64})
  print_line(100i32)
  vectorPop<Noisy>(items)
  print_line(101i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "100\n3\n101\n1\n2\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a callee destroys its copy and move parameters") {
  program_matrix::ProgramCase program;
  program.name = "destroy_owned_parameters";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [i64 mut] pad{0i64}

  [public]
  Copy([Reference<Self>] other) {
    assign(this.id, plus(other.id, 10i32))
    assign(this.pad, other.pad)
  }

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[effects(io_out) return<void>]
take_copy([Noisy copy] value) {
  print_line(200i32)
}

[effects(io_out) return<void>]
take_move([Noisy move] value) {
  print_line(201i32)
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Noisy] kept{Noisy{1i32, 0i64}}
  take_copy(kept)
  print_line(100i32)
  [Noisy] given{Noisy{2i32, 0i64}}
  take_move(given)
  print_line(101i32)
  [Noisy] explicit{Noisy{3i32, 0i64}}
  take_move(move(explicit))
  print_line(102i32)
  [Vector<Noisy> mut] items{vector<Noisy>()}
  [Noisy] pushed{Noisy{4i32, 0i64}}
  vectorPush<Noisy>(items, pushed)
  print_line(103i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "200\n11\n100\n201\n2\n101\n201\n3\n102\n103\n4\n1\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a struct whose fields share one scalar type is copied and destroyed") {
  program_matrix::ProgramCase program;
  program.name = "destroy_uniform_field_struct";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[struct]
Solo() {
  [i32 mut] id{0i32}
  [i32 mut] tag{0i32}

  [public]
  Copy([Reference<Self>] other) {
    assign(this.id, plus(other.id, 10i32))
    assign(this.tag, other.tag)
  }

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[effects(io_out) return<void>]
take_copy([Solo copy] value) {
  print_line(200i32)
}

[effects(io_out) return<int>]
main() {
  [Solo mut] a{Solo{1i32, 0i32}}
  [Solo] b{a}
  print_line(100i32)
  assign(a, Solo{2i32, 0i32})
  print_line(101i32)
  take_copy(b)
  print_line(102i32)
  if(true) {
    [Solo] inner{Solo{3i32, 0i32}}
  }
  print_line(103i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "100\n1\n101\n200\n21\n102\n3\n103\n11\n2\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a single-field struct is copied and destroyed, also through try on a map lookup") {
  program_matrix::ProgramCase program;
  program.name = "destroy_single_field_struct";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*
import /std/collections/map/*

[struct]
Solo() {
  [i32 mut] id{0i32}

  [public]
  Copy([Reference<Self>] other) {
    assign(this.id, plus(other.id, 10i32))
  }

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[effects(io_err)]
report_missing([ContainerError] err) {
  print_line_error(1i32)
}

[effects(io_out heap_alloc) return<Result<int, ContainerError>> on_error<ContainerError, /report_missing>]
main() {
  [Solo mut] a{Solo{1i32}}
  [Solo] b{a}
  print_line(100i32)
  assign(a, Solo{2i32})
  print_line(101i32)
  [Map<i32, Solo> mut] solos{mapSingle<i32, Solo>(7i32, Solo{3i32})}
  [Solo] found{try(solos.tryAt(7i32))}
  print_line(found.id)
  print_line(102i32)
  return(Result.ok(0i32))
}
)";
  program.exitCode = 0;
  program.stdoutText = "100\n1\n101\n13\n102\n13\n3\n11\n2\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("returns, while bodies and block temporaries destroy exactly the values they own") {
  program_matrix::ProgramCase program;
  program.name = "destroy_returns_loops_blocks";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}

  [public]
  Copy([Reference<Self>] other) {
    assign(this.id, plus(other.id, 10i32))
  }

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[struct]
Pair() {
  [Noisy mut] left{Noisy{1i32}}
  [Noisy mut] right{Noisy{2i32}}
}

[effects(io_out) return<i32>]
scalar_from_local() {
  [Noisy] a{Noisy{7i32}}
  return(plus(a.id, 1i32))
}

[effects(io_out heap_alloc) return<i32>]
count_of_local() {
  [Vector<Noisy> mut] v{vector<Noisy>()}
  vectorPush<Noisy>(v, Noisy{9i32})
  return(vectorCount<Noisy>(v))
}

[effects(io_out) return<Noisy>]
field_of_local() {
  [Pair] p{Pair{}}
  return(p.left)
}

[effects(io_out) return<Noisy>]
returned_local() {
  [Noisy] kept{Noisy{3i32}}
  return(kept)
}

[effects(io_out) return<i32>]
while_body([i32] limit) {
  [i32 mut] i{0i32}
  while(i < limit) {
    [Noisy] each{Noisy{plus(20i32, i)}}
    if(i == 1i32) {
      return(i)
    }
    i++
  }
  return(-1i32)
}

[effects(io_out heap_alloc) return<int>]
main() {
  print_line(scalar_from_local())
  print_line(100i32)
  print_line(count_of_local())
  print_line(101i32)
  [Noisy] left{field_of_local()}
  print_line(left.id)
  [Noisy] kept{returned_local()}
  print_line(kept.id)
  print_line(102i32)
  print_line(while_body(5i32))
  print_line(103i32)
  if(true) {
    [Vector<Noisy> mut] w{vector<Noisy>()}
    vectorPush<Noisy>(w, Noisy{6i32})
  }
  print_line(104i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "7\n8\n100\n9\n1\n101\n2\n1\n11\n3\n102\n20\n21\n1\n103\n6\n104\n3\n11\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("builtin vector locals destroy their elements in blocks, loops and callees") {
  program_matrix::ProgramCase program;
  program.name = "builtin_vector_locals_destroy_elements";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[effects(io_out heap_alloc)]
fill([i32] base) {
  [vector<Noisy> mut] inner{vector<Noisy>()}
  inner.push(Noisy{base})
  inner.push(Noisy{base + 1i32})
}

[effects(io_out heap_alloc) return<int>]
main() {
  if(true) {
    [vector<Noisy> mut] v{vector<Noisy>()}
    v.push(Noisy{5i32})
  }
  print_line(100i32)
  fill(10i32)
  print_line(101i32)
  [i32 mut] i{0i32}
  while(i < 2i32) {
    [vector<Noisy> mut] w{vector<Noisy>()}
    w.push(Noisy{20i32 + i})
    i = i + 1i32
  }
  print_line(102i32)
  [vector<Noisy> mut] last{vector<Noisy>()}
  vectorPush<Noisy>(last, Noisy{7i32})
  print_line(103i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "5\n100\n10\n11\n101\n20\n21\n102\n103\n7\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("returned and aliased builtin vectors are destroyed once by their owner") {
  program_matrix::ProgramCase program;
  program.name = "builtin_vector_owner_destroys_once";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[effects(io_out heap_alloc) return<vector<Noisy>>]
make([i32] base) {
  [vector<Noisy> mut] made{vector<Noisy>()}
  made.push(Noisy{base})
  return(made)
}

[effects(io_out heap_alloc) return<int>]
main() {
  if(true) {
    [vector<Noisy> mut] got{make(30i32)}
    print_line(got.count())
  }
  print_line(200i32)
  if(true) {
    [vector<Noisy> mut] v{vector<Noisy>()}
    v.push(Noisy{40i32})
    [vector<Noisy>] alias{v}
    print_line(alias.count())
  }
  print_line(201i32)
  [vector<i32> mut] total{vector<i32>()}
  [i32 mut] k{0i32}
  while(k < 50i32) {
    [vector<i32> mut] scratch{vector<i32>(k, k)}
    total.push(scratch.count())
    k = k + 1i32
  }
  print_line(total.count())
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n30\n200\n1\n40\n201\n50\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("unbound temporaries are destroyed once at the end of their expression") {
  program_matrix::ProgramCase program;
  program.name = "unbound_temporaries_destroyed";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 1000i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[return<Noisy>]
make([i32] id) {
  return(Noisy{id})
}

[return<i32> effects(none)]
peek([Noisy] n) {
  return(n.id)
}

[effects(io_out)]
bump([Noisy mut] n) {
  n.id = n.id + 1i32
}

[return<i32> effects(none)]
keep([Noisy copy] n) {
  return(n.id)
}

[effects(io_out heap_alloc) return<int>]
main() {
  make(1i32)
  print_line(100i32)
  print_line(101i32)
  print_line(peek(make(3i32)))
  print_line(102i32)
  print_line(make(4i32).id)
  print_line(103i32)
  print_line(keep(make(5i32)))
  print_line(104i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n100\n101\n3\n3\n102\n4\n4\n103\n5\n5\n104\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("temporaries passed to mut parameters and copied vectors run each helper once") {
  program_matrix::ProgramCase program;
  program.name = "temporaries_mut_params_vector_copy";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 1000i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[effects(io_out)]
bump([Noisy mut] n) {
  n.id = n.id + 1i32
  print_line(n.id)
}

[effects(io_out heap_alloc) return<Vector<Noisy>>]
make_vec() {
  [Vector<Noisy> mut] made{vector<Noisy>()}
  vectorPush<Noisy>(made, Noisy{7i32})
  return(made)
}

[effects(io_out heap_alloc) return<int>]
main() {
  bump(Noisy{1i32})
  print_line(100i32)
  print_line(vectorCount<Noisy>(make_vec()))
  print_line(101i32)
  [Vector<Noisy> mut] src{vector<Noisy>()}
  vectorPush<Noisy>(src, Noisy{3i32})
  print_line(102i32)
  [Vector<Noisy> mut] dup{src}
  print_line(103i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "2\n2\n100\n7\n1\n101\n102\n103\n1003\n3\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user Copy helper starts from fields it owns") {
  program_matrix::ProgramCase program;
  program.name = "user_copy_owns_fields";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Bag() {
  [Vector<i32> mut] items{vector<i32>()}
  [i32 mut] tag{0i32}

  [public effects(heap_alloc)]
  Copy([Reference<Self>] other) {
    assign(this.items, other.items)
    assign(this.tag, other.tag + 100i32)
  }
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Bag mut] a{Bag{}}
  vectorPush<i32>(a.items, 4i32)
  vectorPush<i32>(a.items, 5i32)
  a.tag = 1i32
  [Bag mut] b{a}
  vectorPush<i32>(b.items, 6i32)
  print_line(vectorCount<i32>(a.items))
  print_line(vectorCount<i32>(b.items))
  print_line(b.tag)
  print_line(vectorAt<i32>(b.items, 2i32))
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "2\n3\n101\n6\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a user Copy helper that skips owning fields still copies them") {
  program_matrix::ProgramCase program;
  program.name = "user_copy_skipped_fields";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 10i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[struct]
Pair() {
  [Noisy mut] left{Noisy{1i32}}
  [Vector<i32> mut] items{vector<i32>()}
  [i32 mut] copies{0i32}

  [public]
  Copy([Reference<Self>] other) {
    assign(this.copies, other.copies + 1i32)
  }
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Pair mut] a{Pair{}}
  vectorPush<i32>(a.items, 7i32)
  [Pair mut] b{a}
  vectorPush<i32>(b.items, 8i32)
  print_line(vectorCount<i32>(a.items))
  print_line(vectorCount<i32>(b.items))
  print_line(b.copies)
  print_line(b.left.id)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n2\n1\n11\n11\n1\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("assigning a value to itself copies before destroying") {
  program_matrix::ProgramCase program;
  program.name = "self_assignment_copies_first";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 10i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[effects(io_out heap_alloc) return<int>]
main() {
  [Noisy mut] x{Noisy{1i32}}
  assign(x, x)
  print_line(x.id)
  [Vector<Noisy> mut] v{vector<Noisy>()}
  vectorPush<Noisy>(v, Noisy{2i32})
  assign(v, v)
  print_line(vectorCount<Noisy>(v))
  print_line(100i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n11\n2\n1\n100\n12\n11\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("fields of a struct with a user Destroy are destroyed after it") {
  program_matrix::ProgramCase program;
  program.name = "user_destroy_then_fields";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 10i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[struct]
Bag() {
  [Noisy mut] inner{Noisy{3i32}}
  [Vector<Noisy> mut] items{vector<Noisy>()}
  [public effects(io_out)] Destroy() { print_line(200i32) }
}

[effects(io_out heap_alloc) return<int>]
main() {
  if(true) {
    [Bag mut] b{Bag{}}
    vectorPush<Noisy>(b.items, Noisy{4i32})
  }
  print_line(100i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "200\n4\n3\n100\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a Maybe payload is copied in and destroyed once") {
  program_matrix::ProgramCase program;
  program.name = "maybe_payload_destroyed_once";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/maybe/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 10i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[effects(io_out) return<int>]
main() {
  if(true) {
    [Maybe<Noisy>] m{some<Noisy>(Noisy{5i32})}
    print_line(100i32)
  }
  print_line(101i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "5\n100\n15\n101\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("sum payloads are destroyed once across returns, loops and pick") {
  program_matrix::ProgramCase program;
  program.name = "sum_payloads_destroyed_once";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
import /std/maybe/*
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 10i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[sum]
Shape {
  [Noisy] circle
  [i32] square
}

[effects(io_out) return<Maybe<Noisy>>]
find([bool] hit) {
  if(hit) {
    return(some<Noisy>(Noisy{20i32}))
  }
  return(none<Noisy>())
}

[effects(io_out) return<i32>]
peek([Maybe<Noisy>] m) {
  return(pick(m) {
    none { -1i32 }
    some(v) { v.id }
  })
}

[effects(io_out heap_alloc) return<int>]
main() {
  if(true) {
    [Maybe<Noisy>] a{find(true)}
    print_line(peek(a))
    [Maybe<Noisy>] b{find(false)}
    print_line(peek(b))
  }
  print_line(100i32)
  [i32 mut] i{0i32}
  while(i < 2i32) {
    [Maybe<Noisy>] c{some<Noisy>(Noisy{40i32 + i})}
    i = i + 1i32
  }
  print_line(101i32)
  if(true) {
    [Shape] s{[circle] Noisy{50i32}}
    [Shape] t{[square] 3i32}
    print_line(102i32)
  }
  print_line(103i32)
  if(true) {
    [Maybe<Vector<i32>>] mv{some<Vector<i32>>(vector<i32>(1i32, 2i32))}
    print_line(pick(mv) { none { 0i32 } some(v) { vectorCount<i32>(v) } })
  }
  print_line(104i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "20\n30\n-1\n30\n100\n40\n50\n41\n51\n101\n102\n50\n103\n2\n104\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a move parameter is destroyed by the callee on every exit") {
  program_matrix::ProgramCase program;
  program.name = "move_parameter_destroyed_on_every_exit";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[struct]
Noisy() {
  [i32 mut] id{0i32}
  [public] Copy([Reference<Self>] other) { assign(this.id, other.id + 10i32) }
  [public effects(io_out)] Destroy() { print_line(this.id) }
}

[effects(io_out) return<i32>]
consume([Noisy move] n, [bool] early) {
  if(early) {
    return(1i32)
  }
  print_line(50i32)
  return(2i32)
}

[effects(io_out) return<int>]
main() {
  if(true) {
    [Noisy mut] a{Noisy{6i32}}
    print_line(consume(move(a), true))
    print_line(100i32)
  }
  print_line(101i32)
  if(true) {
    [Noisy mut] b{Noisy{7i32}}
    print_line(consume(move(b), false))
    print_line(102i32)
  }
  print_line(103i32)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "6\n1\n100\n101\n50\n7\n2\n102\n103\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a Result local destroys its struct payload once and try copies it out") {
  program_matrix::ProgramCase program;
  program.name = "result_payload_try_copy";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(import /std/result/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [i64 mut] pad{0i64}
  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
  [public effects(io_out)]
  Copy([Reference<Self>] other) {
    this.id = other.id + 100i32
  }
}

[return<Result<Noisy, i32>> effects(io_out)]
make([i32] id) {
  return(Result.ok(Noisy{id, 0i64}))
}

[effects(io_out)]
on_err([i32] err) {
  print_line(1000i32 + err)
}

[return<i32> effects(io_out) on_error<i32, /on_err>]
use_it() {
  [Result<Noisy, i32>] r{make(1i32)}
  [Noisy] v{try(r)}
  print_line(10i32)
  return(v.id)
}

[return<int> effects(io_out)]
main() {
  print_line(use_it())
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "10\n101\n1\n101\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a Result local destroys an unread or failed payload exactly once") {
  program_matrix::ProgramCase program;
  program.name = "result_payload_unread_error";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(import /std/result/*

[struct]
Noisy() {
  [i32 mut] id{0i32}
  [i64 mut] pad{0i64}
  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
  [public effects(io_out)]
  Copy([Reference<Self>] other) {
    this.id = other.id + 100i32
  }
}

[return<Result<Noisy, i32>> effects(io_out)]
make([i32] id, [bool] fail) {
  if(fail) {
    return(/std/result/error<Noisy, i32>(7i32))
  }
  return(Result.ok(Noisy{id, 0i64}))
}

[return<Result<vector<i32>, i32>> effects(heap_alloc)]
make_vec() {
  [vector<i32> mut] v{vector<i32>(1i32, 2i32, 3i32)}
  return(Result.ok(v))
}

[effects(io_out)]
on_err([i32] err) {
  print_line(1000i32 + err)
}

[return<i32> effects(io_out)]
unused() {
  [Result<Noisy, i32>] r{make(2i32, false)}
  print_line(20i32)
  return(0i32)
}

[return<i32> effects(io_out)]
error_side() {
  [Result<Noisy, i32>] r{make(3i32, true)}
  print_line(Result.error(r))
  return(0i32)
}

[return<i32> effects(io_out) on_error<i32, /on_err>]
failing() {
  [Result<Noisy, i32>] r{make(4i32, true)}
  [Noisy] v{try(r)}
  print_line(30i32)
  return(v.id)
}

[return<int> effects(io_out, heap_alloc)]
main() {
  unused()
  error_side()
  print_line(failing())
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "20\n2\n1\n1007\n7\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a Result with a vector-holding struct payload copies on try and frees once") {
  program_matrix::ProgramCase program;
  program.name = "result_payload_vector_field";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(import /std/result/*
import /std/collections/*

[struct]
Bag() {
  [vector<i32> mut] items{vector<i32>()}
}

[return<Result<Bag, i32>> effects(heap_alloc)]
make_bag() {
  [Bag mut] bag{Bag{}}
  bag.items.push(4i32)
  bag.items.push(5i32)
  return(Result.ok(bag))
}

[effects(io_out)]
on_err([i32] err) {
  print_line(1000i32 + err)
}

[return<i32> effects(io_out, heap_alloc) on_error<i32, /on_err>]
read_bag() {
  [Result<Bag, i32>] r{make_bag()}
  [Bag mut] b{try(r)}
  b.items.push(6i32)
  return(b.items.count())
}

[return<int> effects(io_out, heap_alloc)]
main() {
  print_line(read_bag())
  print_line(read_bag())
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "3\n3\n";
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a Result local with a vector payload copies on try and frees once") {
  program_matrix::ProgramCase program;
  program.name = "result_payload_vector_local";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(import /std/result/*
import /std/collections/*

[return<Result<vector<i32>, i32>> effects(heap_alloc)]
make_vec([bool] fail) {
  if(fail) {
    return(/std/result/error<vector<i32>, i32>(9i32))
  }
  return(Result.ok(vector<i32>(1i32, 2i32, 3i32)))
}

[effects(io_out)]
on_err([i32] err) {
  print_line(1000i32 + err)
}

[return<i32> effects(io_out, heap_alloc) on_error<i32, /on_err>]
read_vec() {
  [Result<vector<i32>, i32>] r{make_vec(false)}
  [vector<i32> mut] v{try(r)}
  v.push(4i32)
  return(v.count() * 10i32 + v.at(3i32))
}

[return<i32> effects(io_out, heap_alloc)]
unread_vec() {
  [Result<vector<i32>, i32>] r{make_vec(false)}
  return(5i32)
}

[return<i32> effects(io_out, heap_alloc) on_error<i32, /on_err>]
failing_vec() {
  [Result<vector<i32>, i32>] r{make_vec(true)}
  [vector<i32>] v{try(r)}
  return(v.count())
}

[return<int> effects(io_out, heap_alloc)]
main() {
  print_line(read_vec())
  print_line(unread_vec())
  print_line(failing_vec())
  print_line(read_vec())
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "44\n5\n1009\n9\n44\n";
  program_matrix::runProgramMatrix(program);
}

// A discarded temporary is destroyed at the end of its statement (docs/spec/value-lifecycle.md, Ownership): a
// constructor statement, a bindings-only definition called as a statement (it constructs its implicit struct), and a
// fresh vector or a call returning one. Before TODO-5830 these leaked their String and vector buffers.
TEST_CASE("discarded constructor and vector temporaries free what they own") {
  program_matrix::ProgramCase program;
  program.name = "discarded_temporaries_heap_flat";
  program.source = R"(
import /std/collections/*
import /std/text/*

[struct]
Named {
  [i32] code{0i32}
  [String] name{String{}}
}

[struct]
KeepV {
  [vector<i32> mut] seen

  [effects(heap_alloc) return<vector<i32>>]
  fresh() {
    return(vector<i32>(1i32, 2i32))
  }
}

[struct]
Outer {
  [KeepV] inner
  [Named] label
}

[effects(heap_alloc)]
bindings_only() {
  [vector<i32> mut] v{vector<i32>(1i32)}
  [String] s{stringFrom("a bindings-only definition owns its strings too")}
}

[effects(heap_alloc) return<vector<Named>>]
make_rows() {
  [vector<Named> mut] rows{vector<Named>()}
  rows.push(Named{[code] 1i32, [name] stringFrom("a row returned by a call and dropped there")})
  return(rows)
}

[effects(heap_alloc) return<int>]
round() {
  [vector<i32> mut] a{vector<i32>(1i32, 2i32)}
  [String] s{stringFrom("a local string that a constructor statement copies")}
  [KeepV] keep{KeepV{[seen] vector<i32>(5i32)}}
  Named{[code] 1i32, [name] stringFrom("a string long enough to live on the heap for sure")}
  Named{[code] 2i32, [name] s}
  KeepV{[seen] vector<i32>(1i32)}
  KeepV{[seen] a}
  KeepV{[seen] keep.seen}
  Outer{[inner] KeepV{[seen] vector<i32>(3i32)}, [label] Named{[code] 3i32, [name] s}}
  Outer{[inner] keep, [label] Named{[code] 4i32, [name] s}}
  bindings_only()
  vector<i32>(1i32, 2i32)
  make_rows()
  keep.fresh()
  a.push(3i32)
  KeepV{[seen] move(a)}
  return(s.count() + keep.seen.count() * 100i32)
}

[return<int> effects(heap_alloc)]
main() {
  [i32] first{round()}
  [i32] before{heapLiveBlocks()}
  [u64] textBefore{stringHeapBytesInUse()}
  repeat(300i32) {
    round()
  }
  [i32] leakedBlocks{heapLiveBlocks() - before}
  [i32] leakedText{convert<i32>(stringHeapBytesInUse() - textBefore)}
  return(first - 127i32 + leakedBlocks * 1000i32 + leakedText * 1000i32)
}
)";
  program.exitCode = 23;
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  program_matrix::runProgramMatrix(program);
}

// A discarded call result that a definition returns by value is destroyed at the end of its statement: a builtin
// `map<K, V>` (its two buffers), a builtin vector and a `String`. The map one leaked before TODO-6324.
TEST_CASE("discarded map, vector and String call results free what they own") {
  program_matrix::ProgramCase program;
  program.name = "discarded_map_vector_string_results";
  program.source = R"(
import /std/collections/*
import /std/text/*

[return<map<i32, i32>> effects(heap_alloc)]
make_table([i32] value) {
  [map<i32, i32>] out{map<i32, i32>(1i32, value, 3i32, 4i32)}
  return(out)
}

[return<vector<i32>> effects(heap_alloc)]
make_numbers([i32] value) {
  [vector<i32>] out{vector<i32>(value, 2i32)}
  return(out)
}

[return<String> effects(heap_alloc)]
make_text() {
  [String mut] text{String{}}
  text.append("a string long enough to live on the heap for sure")
  return(text)
}

[return<i32> effects(heap_alloc)]
round() {
  make_table(9i32)
  make_numbers(3i32)
  make_text()
  return(7i32)
}

[return<int> effects(heap_alloc, io_out)]
main() {
  [i32] first{round()}
  [i32] before{heapLiveBlocks()}
  [u64] textBefore{stringHeapBytesInUse()}
  repeat(50i32) {
    round()
  }
  [i32] leakedBlocks{heapLiveBlocks() - before}
  [i32] leakedText{convert<i32>(stringHeapBytesInUse() - textBefore)}
  print_line(leakedBlocks)
  print_line(leakedText)
  return(first + leakedBlocks * 10i32 + leakedText)
}
)";
  program.exitCode = 7;
  program.stdoutText = "0\n0\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2", "wasm-wasi"};
  program_matrix::runProgramMatrix(program);
}

// The method form of the case above: `maker.make(9i32)` as a statement drops the map the method returns (TODO-6328).
TEST_CASE("a discarded map returned by a method call is freed") {
  program_matrix::ProgramCase program;
  program.name = "discarded_map_method_result";
  program.source = R"(
import /std/collections/*
import /std/text/*

[struct]
Maker() {
  [i32] seed{1i32}

  [return<map<i32, i32>> effects(heap_alloc)]
  make([i32] value) {
    [map<i32, i32>] out{map<i32, i32>(1i32, value, 3i32, 4i32)}
    return(out)
  }
}

[return<i32> effects(heap_alloc)]
round() {
  [Maker] maker{Maker{}}
  maker.make(9i32)
  return(7i32)
}

[return<int> effects(heap_alloc, io_out)]
main() {
  [i32] first{round()}
  [i32] before{heapLiveBlocks()}
  repeat(50i32) {
    round()
  }
  [i32] leakedBlocks{heapLiveBlocks() - before}
  print_line(leakedBlocks)
  return(first + leakedBlocks * 10i32)
}
)";
  program.exitCode = 7;
  program.stdoutText = "0\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2", "wasm-wasi"};
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a discarded constructor statement runs Destroy once at its end") {
  program_matrix::ProgramCase program;
  program.name = "discarded_constructor_destroy_once";
  program.source = R"(
import /std/collections/*

[struct]
Noisy() {
  [i32 mut] id{0i32}

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[struct]
KeepV {
  [vector<i32> mut] seen
}

[effects(heap_alloc)]
bindings_only() {
  [vector<i32> mut] v{vector<i32>(1i32, 2i32)}
}

[effects(heap_alloc) return<int>]
round() {
  [vector<i32> mut] a{vector<i32>(1i32, 2i32)}
  KeepV{[seen] a}
  KeepV{[seen] vector<i32>(4i32)}
  bindings_only()
  vector<i32>(1i32, 2i32)
  a.push(3i32)
  KeepV{[seen] move(a)}
  return(3i32)
}

[return<int> effects(io_out, heap_alloc)]
main() {
  Noisy{[id] 5i32}
  print_line(1i32)
  [Noisy] kept{Noisy{[id] 7i32}}
  Noisy{[id] 6i32}
  print_line(2i32)
  [i32 mut] total{0i32}
  repeat(500i32) {
    total = total + round()
  }
  print_line(total)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "5\n1\n6\n2\n1500\n7\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  program.extraConfigs = {"wasm-wasi"};
  if (program_matrix::nativeSupported()) {
    program.onlyConfigs.push_back("native-O0");
    program.onlyConfigs.push_back("native-O2");
  }
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a mut Reference field is written through and never rebound") {
  program_matrix::ProgramCase program;
  program.name = "reference_field_write_through";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[struct]
Keeper() {
  [Reference<i64> mut] kept

  [return<void>]
  store([i64] value) {
    *this.kept = value
  }

  [return<i64>]
  load() {
    return(*this.kept)
  }
}

[return<int>]
main() {
  [i64 mut] first{1i64}
  [i64 mut] second{100i64}
  [Keeper mut] keeper{Keeper{location(first)}}
  keeper.store(5i64)
  *keeper.kept = *keeper.kept + 2i64
  return(convert<i32>(first + keeper.load() + second))
}
)";
  // first becomes 7 through the field, the field still refers to it, second is untouched: 7 + 7 + 100.
  program.exitCode = 114;
  // Wasm has no Reference or Pointer opcodes (TODO-6124), so the case does not list it.
  program_matrix::runProgramMatrix(program);
}

TEST_CASE("a struct or String result inferred from the body returns from several call sites") {
  // A definition with two or more call sites may be lowered once and called; one whose result type is left out
  // and inferred as a struct or a String stays inline at each call site instead of returning a frame address.
  program_matrix::ProgramCase program;
  program.name = "inferred_struct_results";
  program.source = R"(
import /std/collections/*
import /std/text/*

[struct]
Bag() {
  [i32] tag{1}
  [i32] other{2}
}

[struct]
Labeled() {
  [String] label{String{}}
  [i32] tag{1}
}

make_bag([i32] first) {
  [Bag] bag{Bag{[tag] first}}
  return(bag)
}

[effects(heap_alloc)]
make_labeled([i32] first) {
  [Labeled] made{Labeled{[label] stringFrom("abc"), [tag] first}}
  return(made)
}

[effects(heap_alloc)]
make_text([i32] count) {
  [String mut] text{stringFrom("ab")}
  if(count > 1) {
    text = stringFrom("abcd")
  }
  return(text)
}

[effects(heap_alloc, io_out)]
main() {
  [i32] blocks{heapLiveBlocks()}
  text{stringHeapBytesInUse()}
  if(true) {
    [Bag] b{make_bag(3)}
    [Bag] c{make_bag(4)}
    print_line(b.tag + c.tag + c.other)
    [Labeled] l{make_labeled(5)}
    [Labeled] m{make_labeled(6)}
    print_line(l.label.count() + m.tag)
    print_line(make_text(1).count() + make_text(2).count())
  }
  print_line(heapLiveBlocks() - blocks)
  print_line(stringHeapBytesInUse() - text)
  return(make_bag(1).tag + make_bag(2).other)
}
)";
  program.exitCode = 3;
  program.stdoutText = "9\n9\n6\n0\n0\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  if (program_matrix::nativeRunsStringHeap()) {
    program.onlyConfigs.push_back("native-O0");
    program.onlyConfigs.push_back("native-O2");
  }
  program_matrix::runProgramMatrix(program);
}

TEST_SUITE_END();
