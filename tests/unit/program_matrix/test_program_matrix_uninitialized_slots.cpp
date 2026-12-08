#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.uninitialized_slots");

// Slots of builtin vectors (docs/spec/value-lifecycle.md, Uninitialized Storage) and `block() { place }` given to a
// `move` parameter (Block expressions). Each program prints lines that name the live block count
// (`heapLiveBlocks() - start`), which only the VM and optexe have. The heap form runs on those; the values form
// (the same program without the heap lines) runs on native, which has no heap statistic. A value line the program
// prints is the same in both.

namespace {

struct Line {
  std::string text;
  bool heap = false;
};

// The expected output as space-separated lines; a line that ends in `h` reads the heap statistic (`3h` is the line
// `3`, printed only where the heap statistic exists).
std::vector<Line> parseLines(const std::string &tokens) {
  std::vector<Line> lines;
  std::istringstream stream(tokens);
  std::string token;
  while (stream >> token) {
    const bool heap = token.back() == 'h';
    lines.push_back({heap ? token.substr(0, token.size() - 1) : token, heap});
  }
  return lines;
}

std::string joinLines(const std::vector<Line> &lines, bool withHeap) {
  std::string out;
  for (const Line &line : lines) {
    if (withHeap || !line.heap) {
      out += line.text + "\n";
    }
  }
  return out;
}

// Drops every source line that reads the heap statistic.
std::string withoutHeapLines(const std::string &source) {
  std::string out;
  size_t at = 0;
  while (at < source.size()) {
    size_t end = source.find('\n', at);
    if (end == std::string::npos) {
      end = source.size();
    }
    const std::string line = source.substr(at, end - at);
    if (line.find("heapLiveBlocks") == std::string::npos) {
      out += line + "\n";
    }
    at = end + 1;
  }
  return out;
}

// The programs of this file that run on Wasm like the VM (`PRIMESTRUCT_MATRIX_WASM_RUN=1`).
const std::vector<std::string> WasmPrograms = {"slot_pointer_stride",
                                               "block_place_move_parameter",
                                               "uninitialized_vector_field",
                                               "slot_of_vector_of_structs",
                                               "reference_vector_element_reads"};

void runSlotProgram(const std::string &name,
                    const std::string &source,
                    const std::string &expectedTokens,
                    bool runOnWasm = true) {
  const std::vector<Line> expected = parseLines(expectedTokens);
  program_matrix::ProgramCase heap;
  heap.name = name;
  heap.source = source;
  heap.exitCode = 0;
  heap.stdoutText = joinLines(expected, true);
  heap.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  program_matrix::listWasmIf(heap, WasmPrograms);
  program_matrix::runProgramMatrix(heap);
  if (!program_matrix::nativeSupported()) {
    return;
  }
  program_matrix::ProgramCase values;
  values.name = name + "_values";
  values.source = withoutHeapLines(source);
  values.exitCode = 0;
  values.stdoutText = joinLines(expected, false);
  values.onlyConfigs = {"native-O0", "native-O2"};
  if (runOnWasm) {
    values.extraConfigs = {"wasm-wasi"};
  }
  program_matrix::runProgramMatrix(values);
}

} // namespace

// `at_unsafe`, `at`, `realloc` and `plus` on a `Pointer<uninitialized<vector<T>>>` step one five-slot record per
// element. The stdlib `Vector<vector<i64>>` a `Reference<vector<vector<i64>>>` helper pushes into grows by moving each
// record to its own place in the new buffer, so every pushed vector stays readable and the heap returns to its start.
TEST_CASE("a slot pointer of a builtin vector steps one record per element") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*

[effects(heap_alloc), return<void>]
add([Reference<vector<vector<i64>>> mut] rows, [i64] first, [i64] second) {
  [vector<i64> mut] pair{vector<i64>(first)}
  pair.push(second)
  rows.push(pair)
}

[effects(heap_alloc), return<void>]
add_fresh([Reference<vector<vector<i64>>> mut] rows, [i64] value) {
  rows.push(vector<i64>(value))
}

[unsafe effects(heap_alloc), return<Pointer<uninitialized<vector<i64>>>>]
nth([Pointer<uninitialized<vector<i64>>> mut] base, [i32] index) {
  return(/std/intrinsics/memory/at_unsafe(base, index))
}

[unsafe effects(heap_alloc), return<void>]
release([Pointer<uninitialized<vector<i64>>> mut] base) {
  /std/intrinsics/memory/free(base)
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [vector<vector<i64>> mut] rows{vector<vector<i64>>()}
    add(rows, 1i64, 2i64)
    add_fresh(rows, 3i64)
    add(rows, 4i64, 5i64)
    add_fresh(rows, 6i64)
    add_fresh(rows, 7i64)
    print_line(rows.count())
    print_line(rows[0i32][1i32] * 1000i64 + rows[1i32][0i32] * 100i64 + rows[2i32][1i32] * 10i64 + rows[4i32][0i32])
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Pointer<uninitialized<vector<i64>>> mut] base{/std/intrinsics/memory/alloc<uninitialized<vector<i64>>>(2i32)}
    [Pointer<uninitialized<vector<i64>>> mut] first{nth(base, 0i32)}
    [Pointer<uninitialized<vector<i64>>> mut] second{nth(base, 1i32)}
    init(*first, vector<i64>(1i64, 2i64, 3i64))
    init(*second, vector<i64>(4i64, 5i64))
    [Reference<vector<i64>>] a{borrow(*first)}
    [Reference<vector<i64>>] b{borrow(*second)}
    print_line(a.count() * 10i32 + b.count())
    print_line(heapLiveBlocks() - start)
    drop(*first)
    drop(*second)
    release(base)
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  runSlotProgram("slot_pointer_stride", source, "5 2357 0h 32 3h 0h");
}

// `consume(block() { seed })` into a `move` parameter is a copy of the place `seed` (the owner keeps it, Block
// expressions); a bare name and `move(x)` hand it over. The callee destroys its value once and the owner its own once.
TEST_CASE("a block place given to a move parameter is copied") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*

[struct]
Holder() {
  [vector<i64>] items{vector<i64>()}
  [i32] id{0i32}
}

[struct]
Noisy() {
  [i32] id{0i32}
  Destroy() { print_line(this.id) }
}

[effects(heap_alloc, io_out), return<void>]
consume_holder([Holder move] h) {
  print_line(h.items.count())
}

[effects(heap_alloc, io_out), return<void>]
consume_vector([vector<i64> move] v) {
  print_line(v.count())
}

[effects(io_out), return<void>]
consume_noisy([Noisy move] n) {
  print_line(100i32)
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [Holder] h{Holder{vector<i64>(1i64, 2i64), 1i32}}
    consume_holder(block() { h })
    print_line(h.items.count())
    print_line(heapLiveBlocks() - start)
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [vector<i64> mut] v{vector<i64>(1i64, 2i64, 3i64)}
    consume_vector(block() { v })
    print_line(v.count())
    print_line(heapLiveBlocks() - start)
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Holder] h{Holder{vector<i64>(1i64, 2i64), 1i32}}
    consume_holder(h)
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Holder] h{Holder{vector<i64>(1i64), 2i32}}
    consume_holder(move(h))
  }
  print_line(heapLiveBlocks() - start)
  [Noisy] a{Noisy{1i32}}
  consume_noisy(block() { a })
  print_line(200i32)
  [Noisy] b{Noisy{2i32}}
  consume_noisy(move(b))
  print_line(300i32)
  return(0i32)
}
)";
  runSlotProgram(
      "block_place_move_parameter", source, "2 2 1h 0h 3 3 1h 0h 2 0h 1 0h 100 1 200 100 2 300 1");
}

// A struct field `[uninitialized<vector<T>>]` is the five-slot record: `init` stores it, `take` moves it out,
// `drop` frees it. Neither leaves an operand on the stack, so a block of the program joins cleanly.
TEST_CASE("a struct field of an uninitialized vector stores the whole record") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*

[struct]
Holder() {
  [uninitialized<vector<i64>>] items{uninitialized<vector<i64>>()}
  Create() {
  }
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [Holder mut] h{Holder{}}
    init(h.items, vector<i64>(1i64, 2i64, 3i64))
    print_line(heapLiveBlocks() - start)
    [vector<i64> mut] out{take(h.items)}
    out.push(4i64)
    print_line(out.count())
    print_line(out[2i32] * 10i64 + out[3i32])
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Holder mut] h{Holder{}}
    init(h.items, vector<i64>(5i64, 6i64))
    print_line(heapLiveBlocks() - start)
    drop(h.items)
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  runSlotProgram("uninitialized_vector_field", source, "1h 4 34 0h 1h 0h");
}

// A slot of a vector of structs: `init` of a named owner or a temporary hands the buffer over, of a place copies each
// element; `drop` destroys each element once (`Destroy` prints its id) and frees every buffer.
TEST_CASE("a slot of a vector of structs copies on init and destroys on drop") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*

[struct]
Noisy() {
  [i32] id{0i32}
  [vector<i64>] data{vector<i64>()}
  Destroy() { print_line(this.id) }
}

[effects(heap_alloc), return<vector<Noisy>>]
make([i32] first, [i32] second) {
  [vector<Noisy> mut] out{vector<Noisy>()}
  out.push(Noisy{first, vector<i64>(5i64)})
  out.push(Noisy{second, vector<i64>(6i64)})
  return(out)
}

[effects(heap_alloc), return<void>]
store_copy([Pointer<uninitialized<vector<Noisy>>> mut] slot, [vector<Noisy>] shared) {
  init(*slot, shared)
}

[unsafe effects(heap_alloc), return<void>]
release([Pointer<uninitialized<vector<Noisy>>> mut] slot) {
  drop(*slot)
  /std/intrinsics/memory/free(slot)
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [vector<Noisy> mut] owner{make(11i32, 22i32)}
    [Pointer<uninitialized<vector<Noisy>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<vector<Noisy>>>(1i32)}
    init(*slot, owner)
    [Reference<vector<Noisy>>] stored{borrow(*slot)}
    print_line(stored.count())
    print_line(900i32)
    release(slot)
    print_line(901i32)
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Pointer<uninitialized<vector<Noisy>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<vector<Noisy>>>(1i32)}
    init(*slot, make(33i32, 44i32))
    print_line(910i32)
    release(slot)
    print_line(911i32)
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [vector<Noisy> mut] place{make(55i32, 66i32)}
    [Pointer<uninitialized<vector<Noisy>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<vector<Noisy>>>(1i32)}
    store_copy(slot, place)
    print_line(920i32)
    release(slot)
    print_line(921i32)
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  runSlotProgram("slot_of_vector_of_structs",
                 source,
                 "2 900 11 22 901 0h 910 33 44 911 0h 920 55 66 921 55 66 0h");
}

// `rows[i]`, `rows[i].count()` and `rows[i][j]` read an element of a builtin vector of vectors through a
// `Reference<vector<vector<i64>>>` parameter in place (TODO-6104): the owner keeps every buffer, so repeated reads leave
// the heap alone and the owner's destroy at scope end frees each buffer once.
TEST_CASE("an element of a vector of vectors read through a Reference stays owned") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*

[effects(heap_alloc), return<i32>]
peek_count([Reference<vector<vector<i64>>>] rows, [i32] index) {
  return(rows[index].count())
}

[effects(heap_alloc), return<i64>]
peek_value([Reference<vector<vector<i64>>>] rows, [i32] index, [i32] at) {
  return(rows[index][at])
}

[effects(heap_alloc), return<i64>]
peek_sum([Reference<vector<vector<i64>>>] rows) {
  [i64 mut] total{0i64}
  for([i32 mut] i{0i32}, i < rows.count(), i++) {
    for([i32 mut] j{0i32}, j < rows[i].count(), j++) {
      [i64] value{rows[i][j]}
      total = total + value
    }
  }
  return(total)
}

[effects(heap_alloc), return<i32>]
peek_bound([Reference<vector<vector<i64>>>] rows) {
  [vector<i64>] copied{rows[1i32]}
  return(copied.count())
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [vector<vector<i64>> mut] rows{vector<vector<i64>>()}
    rows.push(vector<i64>(7i64, 8i64))
    rows.push(vector<i64>(9i64, 10i64, 11i64))
    print_line(peek_count(rows, 0i32))
    print_line(heapLiveBlocks() - start)
    print_line(peek_count(rows, 1i32))
    print_line(peek_value(rows, 1i32, 2i32))
    print_line(peek_value(rows, 0i32, 0i32))
    print_line(peek_sum(rows))
    print_line(peek_bound(rows))
    print_line(heapLiveBlocks() - start)
    print_line(rows[0i32].count() + rows[1i32].count())
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  runSlotProgram("reference_vector_element_reads", source, "2 3h 3 11 7 45 3 3h 5 0h");
}

// A slot of a `map<K, V>` is the whole table (its key and payload buffers): `init` of a named owner or a temporary
// hands both buffers over, `borrow` reads the slot, `take` moves the table out and `drop` frees both buffers.
TEST_CASE("a slot of a map holds the whole table") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*

[effects(heap_alloc), return<map<i32, i32>>]
make_table([i32] base) {
  [map<i32, i32> mut] out{map<i32, i32>()}
  out.insert(1i32, base)
  out.insert(2i32, base + 1i32)
  out.insert(3i32, base + 2i32)
  return(out)
}

[unsafe effects(heap_alloc), return<void>]
release([Pointer<uninitialized<map<i32, i32>>> mut] slot) {
  drop(*slot)
  /std/intrinsics/memory/free(slot)
}

[unsafe effects(heap_alloc), return<void>]
free_slot([Pointer<uninitialized<map<i32, i32>>> mut] slot) {
  /std/intrinsics/memory/free(slot)
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [map<i32, i32> mut] owner{make_table(10i32)}
    [Pointer<uninitialized<map<i32, i32>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<map<i32, i32>>>(1i32)}
    init(*slot, owner)
    print_line(heapLiveBlocks() - start)
    [Reference<map<i32, i32>>] stored{borrow(*slot)}
    print_line(count(stored))
    release(slot)
  }
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Pointer<uninitialized<map<i32, i32>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<map<i32, i32>>>(1i32)}
    init(*slot, make_table(20i32))
    [map<i32, i32> mut] out{take(*slot)}
    out.insert(4i32, 99i32)
    print_line(out.count())
    free_slot(slot)
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  runSlotProgram("slot_of_map", source, "3h 3 0h 4 0h");
}

// Reads of a map slot inside nested blocks (TODO-6352, TODO-6354): `.at`, `.contains` and `.count()` on the
// `Reference<map<K, V>>` from `borrow(*slot)` take the `_ref` helpers in an `if` body as at the top of `main`, and
// `.at` reads the `map` local `take(*slot)` initializes.
TEST_CASE("a borrowed or taken map slot is read inside nested blocks") {
  const std::string source = R"(
import /std/collections/*

[map<i32, i32> effects(heap_alloc)]
make_table([i32] base) {
  [map<i32, i32> mut] out{map<i32, i32>()}
  out.insert(1, base)
  out.insert(2, base + 1)
  out.insert(3, base + 2)
  return(out)
}

[void unsafe effects(heap_alloc)]
free_slot([Pointer<uninitialized<map<i32, i32>>> mut] slot) {
  /std/intrinsics/memory/free(slot)
}

[int effects(heap_alloc, io_out)]
main() {
  [Pointer<uninitialized<map<i32, i32>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<map<i32, i32>>>(1)}
  init(*slot, make_table(10))
  [Reference<map<i32, i32>>] stored{borrow(*slot)}
  print_line(stored.at(1))
  if(stored.contains(2)) {
    print_line(stored.at(2))
    print_line(stored.count())
    if(!stored.contains(9)) {
      print_line(stored.at_unsafe(3))
    }
  }
  [map<i32, i32> mut] out{take(*slot)}
  out.insert(4, 99)
  if(out.contains(4)) {
    print_line(out.at(4))
  }
  print_line(out.at(1))
  free_slot(slot)
  return(0)
}
)";
  runSlotProgram("slot_of_map_nested_reads", source, "10 11 3 12 99 10", false);
}

// A slot of a `soa<T>` is the whole record (header and column): `init` of a temporary hands the column buffer over,
// `borrow` reads elements in place and `drop` frees the column buffer.
TEST_CASE("a slot of a soa holds the whole record") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0i32}
  [i32] y{0i32}
}

[effects(heap_alloc), return<soa<Particle>>]
make_particles([i32] base) {
  [soa<Particle> mut] out{soa<Particle>{}}
  out.push(Particle{base, 1i32})
  out.push(Particle{base + 1i32, 2i32})
  out.push(Particle{base + 2i32, 3i32})
  return(out)
}

[unsafe effects(heap_alloc), return<void>]
release([Pointer<uninitialized<soa<Particle>>> mut] slot) {
  drop(*slot)
  /std/intrinsics/memory/free(slot)
}

[effects(heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [Pointer<uninitialized<soa<Particle>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<soa<Particle>>>(1i32)}
    init(*slot, make_particles(10i32))
    print_line(heapLiveBlocks() - start)
    [Reference<soa<Particle>>] stored{borrow(*slot)}
    [Particle] second{get(stored, 1i32)}
    print_line(second.x)
    [Particle] third{get(stored, 2i32)}
    print_line(third.x * 10i32 + third.y)
    release(slot)
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  // The Wasm emitter has no soa columns (an unsupported control-flow pattern), so the values form skips it.
  runSlotProgram("slot_of_soa", source, "2h 11 123 0h", false);
}

// A `soa<T>` local that makes a soa, or is handed one by a call, destroys it when its scope ends and so frees its
// column once; a read-only view of it, a `soa<T>` parameter and a `Reference<soa<T>>` parameter free nothing, and a
// discarded returned soa is destroyed at the end of its statement. A local, a parameter and the stdlib helpers name
// the same record, so `count_ref` takes the `Reference` parameter.
TEST_CASE("a soa local frees its column once when its scope ends") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
  [i32] y{0}
}

[effects(heap_alloc), soa<Particle>]
make_particles([i32] base) {
  [soa<Particle> mut] out{soa<Particle>{}}
  out.push(Particle{base, 1})
  out.push(Particle{base + 1, 2})
  return(out)
}

[effects(none)]
view_total([soa<Particle>] values) {
  return(count(values) * 10)
}

[effects(none)]
reference_count([Reference<soa<Particle>>] values) {
  return(/std/collections/soa/count_ref<Particle>(values))
}

[effects(heap_alloc)]
local_count() {
  [soa<Particle> mut] out{soa<Particle>{}}
  out.push(Particle{9, 9})
  return(count(out))
}

[effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  print_line(local_count() + local_count())
  print_line(heapLiveBlocks() - start)
  if(true) {
    [soa<Particle> mut] got{make_particles(4)}
    [soa<Particle>] view{got}
    [Particle] second{got.get(1)}
    print_line(view_total(got) + count(view) * 100 + second.x)
    print_line(reference_count(location(got)))
    print_line(heapLiveBlocks() - start)
  }
  print_line(heapLiveBlocks() - start)
  repeat(3) {
    make_particles(1)
  }
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  // The Wasm emitter has no soa columns.
  runSlotProgram("soa_local_scope_end", source, "2 0h 225 2 1h 0h 0h", false);
}

// The record of a `soa<T>` whose element is named inside a namespace is the same stdlib specialization the soa
// helpers use, so the local's column is freed too.
TEST_CASE("a soa of a namespaced element frees its column") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

namespace geo {
  [public reflect struct]
  Point() {
    [i32] x{0}
  }

  [public effects(heap_alloc)]
  point_total([i32] first) {
    [soa<Point> mut] points{soa<Point>{}}
    points.push(Point{first})
    points.push(Point{first + 1})
    [Point] second{points.get(1)}
    return(count(points) * 100 + second.x)
  }
}

[effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  print_line(/geo/point_total(5))
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  runSlotProgram("soa_namespaced_element", source, "206 0h", false);
}

// `count` through a `Reference<soa<T>>`, a dereferenced `Pointer<soa<T>>` and a `Reference` borrowed from a soa slot
// reads the column's count, as the soa local does; a `Reference<vector<T>>` keeps the vector's.
TEST_CASE("count reads a soa through a reference or a pointer") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[effects(heap_alloc), soa<Particle>]
make_particles() {
  [soa<Particle> mut] out{soa<Particle>{}}
  out.push(Particle{1})
  out.push(Particle{2})
  out.push(Particle{3})
  return(out)
}

[effects(heap_alloc)]
vector_reference_count() {
  [vector<i32> mut] numbers{vector<i32>{4, 5}}
  [Reference<vector<i32>>] numbersRef{location(numbers)}
  return(count(numbersRef))
}

[unsafe effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [soa<Particle> mut] owner{make_particles()}
    [Reference<soa<Particle>>] stored{location(owner)}
    print_line(count(stored))
    [Pointer<soa<Particle>>] pointer{location(owner)}
    print_line(count(dereference(pointer)))
    [Pointer<uninitialized<soa<Particle>>> mut] slot{/std/intrinsics/memory/alloc<uninitialized<soa<Particle>>>(1)}
    init(*slot, make_particles())
    [Reference<soa<Particle>>] borrowed{borrow(*slot)}
    print_line(count(borrowed))
    [Particle] third{get(borrowed, 2)}
    print_line(third.x)
    drop(*slot)
    /std/intrinsics/memory/free(slot)
  }
  print_line(vector_reference_count())
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  runSlotProgram("soa_count_through_reference", source, "3 3 3 3 2 0h", false);
}

// `Mutex<map<i32, i32>>` owns the table in a map slot: the handle's copies share it, and its last destroy frees both
// buffers, the slot and the control cell.
TEST_CASE("a Mutex of a map owns the table in a slot") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/sync/*

[effects(heap_alloc), return<map<i32, i32>>]
make_table([i32] base) {
  [map<i32, i32> mut] out{map<i32, i32>()}
  out.insert(1i32, base)
  out.insert(2i32, base + 1i32)
  out.insert(3i32, base + 2i32)
  return(out)
}

[effects(lock, heap_alloc, io_out), return<int>]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    cell{Mutex<map<i32, i32>>{make_table(10i32)}}
    print_line(cell.locked([]([Reference<map<i32, i32>>] values) { return(values.count()) }))
    print_line(heapLiveBlocks() - start)
    cell.locked([]([Reference<map<i32, i32>>] values) {
      values.insert(4i32, 40i32)
    })
    print_line(cell.locked([]([Reference<map<i32, i32>>] values) { return(values.count()) }))
  }
  print_line(heapLiveBlocks() - start)
  return(0i32)
}
)";
  runSlotProgram("mutex_of_map_slot", source, "3 4h 4 0h");
}

// `Mutex<soa<T>>` keeps the whole soa record in a slot; a `locked` body takes it as a `Reference<soa<T>>`, which
// names the record the stdlib soa helpers take, so `count_ref` and `get` read the column in place.
TEST_CASE("a Mutex of a soa hands its body a reference the soa helpers take") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*
import /std/sync/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[effects(heap_alloc), soa<Particle>]
make_particles([i32] base) {
  [soa<Particle> mut] out{soa<Particle>{}}
  out.push(Particle{base})
  out.push(Particle{base + 1})
  out.push(Particle{base + 2})
  return(out)
}

[effects(lock, heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    cell{Mutex<soa<Particle>>{make_particles(10)}}
    print_line(cell.locked([]([Reference<soa<Particle>>] values) {
      return(/std/collections/soa/count_ref<Particle>(values))
    }))
    print_line(cell.locked([]([Reference<soa<Particle>>] values) {
      [Particle] third{get(values, 2)}
      return(third.x)
    }))
  }
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  runSlotProgram("mutex_of_soa_slot", source, "3 12 0h", false);
}

// A `soa<T>` field holds the whole stdlib soa record inline: `count` reads the column's count, a copy of the struct
// (a binding, a `vector<Cloud>` element) gets a column of its own, and destroying the struct frees its column, so
// the heap is back at its start.
TEST_CASE("a soa field owns its column and frees it with its struct") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[struct]
Cloud() {
  [soa<Particle> mut] items{soa<Particle>{}}
}

[effects(heap_alloc), soa<Particle>]
make_particles([i32] base, [i32] amount) {
  [soa<Particle> mut] out{soa<Particle>{}}
  for([i32 mut] i{0}; i < amount; ++i) {
    out.push(Particle{base + i})
  }
  return(out)
}

[effects(heap_alloc), Cloud]
make_cloud([i32] amount) {
  return(Cloud{make_particles(1, amount)})
}

[effects(heap_alloc)]
use_field() {
  [Cloud] cloud{Cloud{make_particles(7, 2)}}
  return(count(cloud.items))
}

[effects(heap_alloc)]
copies() {
  [Cloud] first{make_cloud(3)}
  [Cloud mut] second{first}
  [Cloud] third{second}
  second = make_cloud(1)
  [vector<Cloud> mut] clouds{vector<Cloud>{}}
  clouds.push(third)
  clouds.push(Cloud{make_particles(2, 4)})
  return(count(first.items) * 1000 + count(second.items) * 100 + count(clouds[0].items) * 10 +
         count(clouds[1].items))
}

[effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  print_line(use_field())
  print_line(heapLiveBlocks() - start)
  print_line(copies())
  print_line(heapLiveBlocks() - start)
  if(true) {
    [Cloud] empty{Cloud{}}
    print_line(count(empty.items))
  }
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  // The Wasm emitter has no soa columns.
  runSlotProgram("soa_struct_field", source, "2 0h 3134 0h 0 0h", false);
}

// With two soa element types in one program, `get`, `ref` and `count` on each soa (as a method, as a call and on a
// `soa<T>` parameter) take the specialization of its own element type.
TEST_CASE("soa helpers of two element types resolve to their own specialization") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
A() {
  [i32] x{0}
}

[reflect struct]
B() {
  [i32] y{0}
}

[effects(none)]
first_b([soa<B>] values) {
  [B] b{get(values, 0)}
  return(b.y)
}

[effects(none)]
first_a([soa<A>] values) {
  [A] a{values.get(0)}
  return(a.x)
}

[effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [soa<A> mut] as{soa<A>{}}
    as.push(A{1})
    as.push(A{5})
    [soa<B> mut] bs{soa<B>{}}
    bs.push(B{2})
    [A] a{as.get(1)}
    [B] b{bs.get(0)}
    [B] again{get(bs, 0)}
    print_line(a.x + b.y + again.y)
    print_line(as.count() * 10 + bs.count() + count(as) * 100)
    print_line(first_a(as) * 10 + first_b(bs))
    [Reference<B>] rb{bs.ref(0)}
    [Reference<A>] ra{ref(as, 1)}
    print_line(rb.y * 10 + ra.x)
  }
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  // The Wasm emitter has no soa columns.
  runSlotProgram("soa_two_element_types", source, "9 221 12 25 0h", false);
}

// `push`, `get` and assignment on a `soa<T>` field take the soa helpers of the field's element type, as on a soa
// local: on a field of a local, of a field, of `this` in a method and through a `Reference` parameter. Assigning the
// field frees the column it held, so the heap is back at its start.
TEST_CASE("push, get and assignment on a soa field use the soa helpers") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[struct]
Cloud() {
  [soa<Particle> mut] items{soa<Particle>{}}

  [mut effects(heap_alloc)]
  add([i32] x) {
    this.items.push(Particle{x})
  }
}

[struct]
Scene() {
  [Cloud mut] cloud{Cloud{}}
}

[effects(heap_alloc)]
make_particles([i32] amount) {
  [soa<Particle> mut] out{soa<Particle>{}}
  for([i32 mut] i{0}; i < amount; ++i) {
    out.push(Particle{i})
  }
  return(out)
}

[effects(heap_alloc)]
fill([Reference<Cloud> mut] target, [i32] x) {
  target.items.push(Particle{x})
}

[effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [Cloud mut] cloud{Cloud{}}
    cloud.items.push(Particle{4})
    [Particle] first{cloud.items.get(0)}
    print_line(count(cloud.items))
    print_line(first.x)
    cloud.items = make_particles(5)
    [Particle] fourth{cloud.items.get(3)}
    print_line(count(cloud.items) * 10 + fourth.x)
    [Scene mut] scene{Scene{}}
    scene.cloud.items.push(Particle{7})
    scene.cloud.add(8)
    fill(location(scene.cloud), 9)
    [Particle] last{scene.cloud.items.get(2)}
    print_line(count(scene.cloud.items) * 10 + last.x)
  }
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  // The Wasm emitter has no soa columns.
  runSlotProgram("soa_field_methods", source, "1 4 53 39 0h", false);
}

// Assigning to a `soa<T>` local frees the column it held and takes over a fresh soa (a call result) or copies a place
// (another soa local), so the two locals never share a column; a soa local made by a call whose result type is inferred
// owns its column too. The heap is back at its start.
TEST_CASE("assignment to a soa local replaces its column") {
  const std::string source = R"(
import /std/text/*
import /std/collections/*
import /std/collections/soa/*

[reflect struct]
Particle() {
  [i32] x{0}
}

[effects(heap_alloc)]
make_particles([i32] n) {
  [soa<Particle> mut] out{soa<Particle>{}}
  for([i32 mut] i{0}; i < n; ++i) {
    out.push(Particle{i})
  }
  return(out)
}

[effects(heap_alloc, io_out)]
main() {
  [i32] start{heapLiveBlocks()}
  if(true) {
    [soa<Particle> mut] items{soa<Particle>{}}
    items = make_particles(5)
    print_line(count(items))
    for([i32 mut] i{0}; i < 3; ++i) {
      items = make_particles(i + 1)
      items = items
    }
    [soa<Particle> mut] other{make_particles(2)}
    other = items
    items.push(Particle{9})
    [Particle] third{other.get(2)}
    print_line(count(items) * 10 + count(other))
    print_line(third.x)
  }
  print_line(heapLiveBlocks() - start)
  return(0)
}
)";
  // The Wasm emitter has no soa columns.
  runSlotProgram("soa_local_assign", source, "5 43 2 0h", false);
}

TEST_SUITE_END();
