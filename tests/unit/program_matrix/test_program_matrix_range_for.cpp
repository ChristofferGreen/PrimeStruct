#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.range_for");

// The range loop `for([T] item : items)` (docs/spec/host-and-core-library.md, Range for) is the index loop over
// `items.count()` with `item` standing for `items[index]`: a builtin vector (read, written through with `mut`, left
// by an early return), a call's result evaluated once, nested loops, an array, a field path and String bytes.
TEST_CASE("range for walks builtin collections, writes through mut and returns early") {
  program_matrix::ProgramCase program;
  program.name = "range_for_builtin";
  program.source = R"(
import /std/collections/*
import /std/text/*

first_over([vector<i32>] items, [i32] limit) {
  for([i32] item : items) {
    if(item > limit) {
      return(item)
    }
  }
  return(-1)
}

[effects(heap_alloc)]
squares([i32] n) {
  [vector<i32> mut] out{vector<i32>()}
  for([i32 mut] i{0}; i < n; ++i) {
    out.push(i * i)
  }
  return(out)
}

[struct]
Box() {
  [vector<i32> mut] values{vector<i32>(4, 5)}

  sum() {
    [i32 mut] total{0}
    for([i32] value : this.values) {
      total = total + value
    }
    return(total)
  }
}

[effects(heap_alloc, io_out)]
main() {
  [vector<i32> mut] xs{vector<i32>(1, 2, 3, 4)}
  [i32 mut] total{0}
  for([i32] x : xs) {
    total = total + x
  }
  print_line(total)
  for([i32 mut] x : xs) {
    x = x * 10
  }
  print_line(xs[2])
  print_line(first_over(xs, 15))
  [i32 mut] sum{0}
  for([i32] square : squares(4)) {
    sum = sum + square
  }
  print_line(sum)
  [i32 mut] pairs{0}
  for([i32] a : xs) {
    for([i32] b : xs) {
      if(a < b) {
        ++pairs
      }
    }
  }
  print_line(pairs)
  [array<i32>] fixed{array<i32>(7, 8)}
  for([i32] f : fixed) {
    print_line(f)
  }
  [Box] box{Box{}}
  print_line(box.sum())
  [String mut] word{String{}}
  word.pushByte(convert<u8>(104))
  word.pushByte(convert<u8>(105))
  [i32 mut] bytes{0}
  for([u8] byte : word) {
    bytes = bytes + convert<i32>(byte)
  }
  print_line(bytes)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "10\n30\n20\n14\n6\n7\n8\n9\n209\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  program_matrix::runProgramMatrix(program);
}

// A read-only walk over a `Vector<String>` reads each element in place: the string heap and the heap blocks do
// not grow inside the body. A `[Todo mut]` walk writes the fields of the stdlib vector's elements.
TEST_CASE("range for reads stdlib vector elements in place and writes struct fields") {
  program_matrix::ProgramCase program;
  program.name = "range_for_stdlib_vector";
  program.source = R"(
import /std/text/*
import /std/collections/vector/*

[effects(heap_alloc)]
label([i32] id) {
  [String mut] text{String{}}
  text.pushByte(convert<u8>(48 + id))
  return(text)
}

[struct]
Todo() {
  [i32 mut] id{0}
  [bool mut] done{false}
}

[effects(heap_alloc, io_out)]
main() {
  [Vector<String> mut] names{Vector<String>{}}
  names.push(label(1))
  names.push(label(2))
  [u64] bytes{stringHeapBytesInUse()}
  [i32] blocks{heapLiveBlocks()}
  [i32 mut] total{0}
  for([String] name : names) {
    total = total + name.count()
    print_line(convert<i32>(stringHeapBytesInUse() - bytes))
    print_line(heapLiveBlocks() - blocks)
  }
  print_line(total)
  [Vector<Todo> mut] todos{Vector<Todo>{}}
  todos.push(Todo{1, false})
  todos.push(Todo{2, false})
  for([Todo mut] todo : todos) {
    todo.done = true
    todo.id = todo.id * 10
  }
  for([Todo] todo : todos) {
    if(todo.done) {
      print_line(todo.id)
    }
  }
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "0\n0\n0\n0\n2\n10\n20\n";
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
  program_matrix::runProgramMatrix(program);
}

TEST_SUITE_END();
