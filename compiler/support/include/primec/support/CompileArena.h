#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace primec {

// Explicit size-classed chunk arena with system-heap fallback for large allocations.
class CompileArena final {
public:
  static constexpr std::size_t HeaderSize = 16;

  CompileArena() = default;
  ~CompileArena();

  CompileArena(const CompileArena &) = delete;
  CompileArena &operator=(const CompileArena &) = delete;
  CompileArena(CompileArena &&) = delete;
  CompileArena &operator=(CompileArena &&) = delete;

  [[nodiscard]] void *allocate(std::size_t size);
  void deallocate(void *ptr) noexcept;
  void reset() noexcept;

  [[nodiscard]] static void *systemAllocate(std::size_t size);
  static void systemDeallocate(void *ptr) noexcept;

private:
  static constexpr std::size_t SizeClasses[] = {16, 32, 64, 128, 256, 512, 1024, 2048, 4096};
  static constexpr std::size_t NumSizeClasses = sizeof(SizeClasses) / sizeof(SizeClasses[0]);
  static constexpr std::size_t ChunkSize = 4u * 1024u * 1024u;

  struct BlockHeader {
    void *owner = nullptr;
    std::uint32_t classIndex = 0;
    std::uint32_t reserved = 0;
  };

  struct FreeNode {
    FreeNode *next = nullptr;
  };

  struct Chunk {
    unsigned char *data = nullptr;
    std::size_t size = 0;
    std::size_t used = 0;
    Chunk *next = nullptr;
  };

  static_assert(sizeof(BlockHeader) == HeaderSize, "BlockHeader must be exactly 16 bytes");
  static_assert(alignof(std::max_align_t) <= HeaderSize,
                "CompileArena assumes <=16-byte default alignment");

  static int classIndexForPayload(std::size_t size) noexcept;
  static Chunk *allocateChunkNode(std::size_t dataSize);
  void *bumpAllocate(std::size_t blockSize);

  Chunk *firstChunk_ = nullptr;
  Chunk *currentChunk_ = nullptr;
  std::array<FreeNode *, NumSizeClasses> freeLists_{};
};

} // namespace primec
