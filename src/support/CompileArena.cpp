#include "primec/support/CompileArena.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <new>

namespace primec {

CompileArena::~CompileArena() {
  Chunk *chunk = firstChunk_;
  while (chunk != nullptr) {
    Chunk *next = chunk->next;
    std::free(chunk->data);
    std::free(chunk);
    chunk = next;
  }
}

int CompileArena::classIndexForPayload(std::size_t size) noexcept {
  for (std::size_t i = 0; i < NumSizeClasses; ++i) {
    if (size <= SizeClasses[i]) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

CompileArena::Chunk *CompileArena::allocateChunkNode(std::size_t dataSize) {
  auto *chunk = static_cast<Chunk *>(std::malloc(sizeof(Chunk)));
  auto *data = static_cast<unsigned char *>(std::malloc(dataSize));
  if (chunk == nullptr || data == nullptr) {
    std::free(chunk);
    std::free(data);
    throw std::bad_alloc();
  }
  chunk->data = data;
  chunk->size = dataSize;
  chunk->used = 0;
  chunk->next = nullptr;
  return chunk;
}

void *CompileArena::bumpAllocate(std::size_t blockSize) {
  // blockSize is always a multiple of HeaderSize (16), so chunks stay 16-byte aligned.
  while (currentChunk_ != nullptr) {
    if (currentChunk_->size - currentChunk_->used >= blockSize) {
      void *block = currentChunk_->data + currentChunk_->used;
      currentChunk_->used += blockSize;
      return block;
    }
    if (currentChunk_->next == nullptr) {
      break;
    }
    currentChunk_ = currentChunk_->next;
  }
  const std::size_t newChunkSize = blockSize > ChunkSize ? blockSize : ChunkSize;
  Chunk *chunk = allocateChunkNode(newChunkSize);
  chunk->used = blockSize;
  if (currentChunk_ != nullptr) {
    currentChunk_->next = chunk;
  } else {
    firstChunk_ = chunk;
  }
  currentChunk_ = chunk;
  return chunk->data;
}

void *CompileArena::systemAllocate(std::size_t size) {
  if (size > std::numeric_limits<std::size_t>::max() - HeaderSize) {
    throw std::bad_alloc();
  }
  void *raw = std::malloc(HeaderSize + size);
  if (raw == nullptr) {
    throw std::bad_alloc();
  }
  auto *header = static_cast<BlockHeader *>(raw);
  header->owner = nullptr;
  header->classIndex = 0;
  header->reserved = 0;
  return static_cast<unsigned char *>(raw) + HeaderSize;
}

void CompileArena::systemDeallocate(void *ptr) noexcept {
  if (ptr == nullptr) {
    return;
  }
  auto *block = static_cast<unsigned char *>(ptr) - HeaderSize;
  auto *header = reinterpret_cast<BlockHeader *>(block);
  if (header->owner == nullptr) {
    std::free(block);
  }
}

void *CompileArena::allocate(std::size_t size) {
  const int classIndex = classIndexForPayload(size);
  if (classIndex < 0) {
    return systemAllocate(size);
  }
  const std::size_t index = static_cast<std::size_t>(classIndex);
  void *block = nullptr;
  if (freeLists_[index] != nullptr) {
    FreeNode *head = freeLists_[index];
    freeLists_[index] = head->next;
    block = head;
  } else {
    block = bumpAllocate(HeaderSize + SizeClasses[index]);
  }
  auto *header = static_cast<BlockHeader *>(block);
  header->owner = this;
  header->classIndex = static_cast<std::uint32_t>(index);
  header->reserved = 0;
  return static_cast<unsigned char *>(block) + HeaderSize;
}

void CompileArena::deallocate(void *ptr) noexcept {
  if (ptr == nullptr) {
    return;
  }
  auto *block = static_cast<unsigned char *>(ptr) - HeaderSize;
  auto *header = reinterpret_cast<BlockHeader *>(block);
  if (header->owner == nullptr) {
    std::free(block);
    return;
  }
  if (header->owner == this && header->classIndex < NumSizeClasses) {
    auto *node = reinterpret_cast<FreeNode *>(block);
    node->next = freeLists_[header->classIndex];
    freeLists_[header->classIndex] = node;
  }
}

void CompileArena::reset() noexcept {
  for (Chunk *chunk = firstChunk_; chunk != nullptr; chunk = chunk->next) {
    chunk->used = 0;
  }
  currentChunk_ = firstChunk_;
  freeLists_.fill(nullptr);
}

} // namespace primec
