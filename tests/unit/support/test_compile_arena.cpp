#include "primec/support/CompileArena.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>

#include "third_party/doctest.h"

TEST_SUITE_BEGIN("primestruct.support.compile_arena");

TEST_CASE("CompileArena systemAllocate rejects kHeaderSize overflow with bad_alloc") {
  constexpr std::size_t maxSize = std::numeric_limits<std::size_t>::max();
  CHECK_THROWS_AS((void)primec::CompileArena::systemAllocate(maxSize), std::bad_alloc);
  CHECK_THROWS_AS((void)primec::CompileArena::systemAllocate(maxSize - 1), std::bad_alloc);
  CHECK_THROWS_AS((void)primec::CompileArena::systemAllocate(maxSize - primec::CompileArena::HeaderSize + 1),
                  std::bad_alloc);

  primec::CompileArena arena;
  CHECK_THROWS_AS((void)arena.allocate(maxSize), std::bad_alloc);
  CHECK_THROWS_AS((void)arena.allocate(maxSize - primec::CompileArena::HeaderSize + 1), std::bad_alloc);
}

TEST_CASE("CompileArena explicitly allocates, recycles, resets, and handles large blocks") {
  void *sysPtr = primec::CompileArena::systemAllocate(64);
  REQUIRE(sysPtr != nullptr);
  std::memset(sysPtr, 0x5A, 64);
  CHECK(static_cast<unsigned char *>(sysPtr)[0] == 0x5A);
  CHECK(static_cast<unsigned char *>(sysPtr)[63] == 0x5A);
  primec::CompileArena::systemDeallocate(sysPtr);
  primec::CompileArena::systemDeallocate(nullptr);

  primec::CompileArena arena;
  void *first = arena.allocate(24);
  REQUIRE(first != nullptr);
  std::memset(first, 0xA5, 24);
  arena.deallocate(first);

  void *reused = arena.allocate(24);
  CHECK(reused == first);

  void *large = arena.allocate(8192);
  REQUIRE(large != nullptr);
  std::memset(large, 0x3C, 8192);
  CHECK(static_cast<unsigned char *>(large)[8191] == 0x3C);
  arena.deallocate(large);
  arena.deallocate(nullptr);

  arena.reset();
  void *afterReset = arena.allocate(24);
  CHECK(afterReset == first);
}
