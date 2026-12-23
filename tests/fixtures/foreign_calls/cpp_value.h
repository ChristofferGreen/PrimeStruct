// Fixed-layout/trivially-relocatable C++ value types for inline aligned stack storage tests (`layout(cpp)`).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <stdexcept>

namespace cppval {

inline int heapAllocations = 0;
inline int liveCount = 0;

inline int heapAllocs() noexcept {
  return heapAllocations;
}
inline int liveObjects() noexcept {
  return liveCount;
}

struct alignas(16) Vec4 {
  float x;
  float y;
  float z;
  float w;

  static void *operator new(std::size_t n) {
    ++heapAllocations;
    return std::malloc(n);
  }
  static void operator delete(void *p) noexcept {
    ++heapAllocations;
    std::free(p);
  }
  static void *operator new(std::size_t, void *p) noexcept {
    return p;
  }
  static void operator delete(void *, void *) noexcept {
  }

  Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {
    if (reinterpret_cast<std::uintptr_t>(this) % 16 != 0) {
      throw std::runtime_error("Vec4 misaligned");
    }
    ++liveCount;
  }
  Vec4(const Vec4 &other) : x(other.x), y(other.y), z(other.z), w(other.w) {
    if (reinterpret_cast<std::uintptr_t>(this) % 16 != 0) {
      throw std::runtime_error("Vec4 copy misaligned");
    }
    ++liveCount;
  }
  ~Vec4() {
    --liveCount;
  }

  float dot(float ox, float oy, float oz, float ow) const noexcept {
    if (reinterpret_cast<std::uintptr_t>(this) % 16 != 0) {
      return -999.0f;
    }
    return x * ox + y * oy + z * oz + w * ow;
  }

  void scale(float factor) noexcept {
    if (reinterpret_cast<std::uintptr_t>(this) % 16 != 0) {
      x = -999.0f;
      return;
    }
    x *= factor;
    y *= factor;
    z *= factor;
    w *= factor;
  }

  float sum() const noexcept {
    return x + y + z + w;
  }

  int isAligned16() const noexcept {
    return reinterpret_cast<std::uintptr_t>(this) % 16 == 0 ? 1 : 0;
  }
};

struct alignas(32) Aligned32 {
  int64_t a;
  int64_t b;
  int64_t c;
  int64_t d;

  static void *operator new(std::size_t n) {
    ++heapAllocations;
    return std::malloc(n);
  }
  static void operator delete(void *p) noexcept {
    ++heapAllocations;
    std::free(p);
  }
  static void *operator new(std::size_t, void *p) noexcept {
    return p;
  }
  static void operator delete(void *, void *) noexcept {
  }

  explicit Aligned32(int64_t seed) : a(seed), b(seed + 1), c(seed + 2), d(seed + 3) {
    if (reinterpret_cast<std::uintptr_t>(this) % 32 != 0) {
      throw std::runtime_error("Aligned32 misaligned");
    }
    ++liveCount;
  }
  ~Aligned32() {
    --liveCount;
  }

  int64_t total() const noexcept {
    return a + b + c + d;
  }

  int isAligned32() const noexcept {
    return reinterpret_cast<std::uintptr_t>(this) % 32 == 0 ? 1 : 0;
  }
};

static_assert(sizeof(Vec4) == 16 && alignof(Vec4) == 16);
static_assert(sizeof(Aligned32) == 32 && alignof(Aligned32) == 32);

} // namespace cppval
