#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

struct SsaFunctionOptCacheKey {
  std::string compilerSourceId;
  IrValidationTarget target = IrValidationTarget::Any;
  std::string passName;
  std::string functionHash;

  bool operator==(const SsaFunctionOptCacheKey &other) const = default;
};

struct SsaFunctionOptCacheKeyHash {
  size_t operator()(const SsaFunctionOptCacheKey &key) const noexcept;
};

struct SsaFunctionOptCacheStats {
  uint64_t hits = 0;
  uint64_t misses = 0;
  uint64_t stores = 0;
  uint64_t evictions = 0;
};

// Computes a deterministic SHA-256 hex digest over all fields of `function` that can affect
// optimization results or emitted IR/SSA output.
std::string hashSsaFunctionForOptCache(const SsaFunction &function);

// Thread-safe, bounded-LRU in-memory cache for pure per-function SSA optimization pass results.
// Unchanged results store only `changed = false` without duplicating the function body.
class SsaFunctionOptCache {
public:
  static constexpr size_t DefaultMaxEntries = 4096;

  explicit SsaFunctionOptCache(size_t maxEntries = DefaultMaxEntries);

  bool lookup(const SsaFunctionOptCacheKey &key, bool &changed, SsaFunction &function);
  void store(const SsaFunctionOptCacheKey &key, bool changed, const SsaFunction &function);
  void clear();
  size_t size() const;
  SsaFunctionOptCacheStats stats() const;

private:
  struct Entry {
    SsaFunctionOptCacheKey key;
    bool changed = false;
    SsaFunction optimized;
  };

  size_t maxEntries_;
  mutable std::mutex mutex_;
  std::list<Entry> lru_;
  std::unordered_map<SsaFunctionOptCacheKey, std::list<Entry>::iterator, SsaFunctionOptCacheKeyHash>
      index_;
  SsaFunctionOptCacheStats stats_;
};

// Process-wide cache used by `IrSsaSession` for pure per-function SSA passes.
SsaFunctionOptCache &globalSsaFunctionOptCache();

SsaFunctionOptCacheKey makeSsaFunctionOptCacheKey(std::string_view compilerSourceId,
                                                  IrValidationTarget target,
                                                  std::string_view passName,
                                                  std::string functionHash);

} // namespace primec
