#include "primec/ir/optimizer/SsaFunctionOptCache.h"

#include "primec/support/Hash.h"
#include "primec/support/Sha256.h"

#include <cstring>

namespace primec {
namespace {

template <typename T> void hashScalar(Sha256 &hasher, T value) {
  static_assert(std::is_trivially_copyable_v<T>);
  char bytes[sizeof(T)];
  std::memcpy(bytes, &value, sizeof(T));
  hasher.update(bytes, sizeof(T));
}

void hashString(Sha256 &hasher, const std::string &value) {
  const uint64_t size = static_cast<uint64_t>(value.size());
  hashScalar(hasher, size);
  if (!value.empty()) {
    hasher.update(value.data(), value.size());
  }
}

void hashBranchTarget(Sha256 &hasher, const SsaBranchTarget &target) {
  hashScalar(hasher, target.block);
  const uint64_t argCount = static_cast<uint64_t>(target.args.size());
  hashScalar(hasher, argCount);
  for (const SsaValueId arg : target.args) {
    hashScalar(hasher, arg);
  }
}

size_t hashCombine(size_t seed, size_t value) noexcept {
  seed ^= value + 0x9e3779b97f4a7c15ull + (seed << 6u) + (seed >> 2u);
  return seed;
}

} // namespace

size_t SsaFunctionOptCacheKeyHash::operator()(const SsaFunctionOptCacheKey &key) const noexcept {
  size_t seed = static_cast<size_t>(fnv1a64(key.compilerSourceId));
  seed = hashCombine(seed, static_cast<size_t>(static_cast<uint32_t>(key.target)));
  seed = hashCombine(seed, static_cast<size_t>(fnv1a64(key.passName)));
  seed = hashCombine(seed, static_cast<size_t>(fnv1a64(key.functionHash)));
  return seed;
}

std::string hashSsaFunctionForOptCache(const SsaFunction &function) {
  Sha256 hasher;
  hashString(hasher, function.name);
  hashScalar(hasher, function.metadata.effectMask);
  hashScalar(hasher, function.metadata.capabilityMask);
  hashScalar(hasher, static_cast<uint8_t>(function.metadata.schedulingScope));
  hashScalar(hasher, function.metadata.instrumentationFlags);

  hashScalar(hasher, static_cast<uint64_t>(function.localDebugSlots.size()));
  for (const IrLocalDebugSlot &slot : function.localDebugSlots) {
    hashScalar(hasher, slot.slotIndex);
    hashString(hasher, slot.name);
    hashString(hasher, slot.typeName);
  }

  hashScalar(hasher, static_cast<uint64_t>(function.parameterTypes.size()));
  for (const SsaType type : function.parameterTypes) {
    hashScalar(hasher, static_cast<uint8_t>(type));
  }
  hashScalar(hasher, static_cast<uint8_t>(function.returnType));
  hashScalar(hasher, static_cast<uint8_t>(function.isImport ? 1 : 0));
  hashString(hasher, function.importLibrary);
  hashScalar(hasher, static_cast<uint8_t>(function.droppedUnreachableCode ? 1 : 0));

  hashScalar(hasher, static_cast<uint64_t>(function.values.size()));
  for (const SsaValue &value : function.values) {
    hashScalar(hasher, static_cast<uint8_t>(value.type));
    hashScalar(hasher, static_cast<uint8_t>(value.isBlockParam ? 1 : 0));
    hashScalar(hasher, value.block);
    hashScalar(hasher, value.index);
  }

  hashScalar(hasher, static_cast<uint64_t>(function.blocks.size()));
  for (const SsaBlock &block : function.blocks) {
    hashScalar(hasher, static_cast<uint64_t>(block.params.size()));
    for (const SsaValueId param : block.params) {
      hashScalar(hasher, param);
    }

    hashScalar(hasher, static_cast<uint64_t>(block.instructions.size()));
    for (const SsaInstruction &inst : block.instructions) {
      hashScalar(hasher, static_cast<uint8_t>(inst.kind));
      hashScalar(hasher, static_cast<uint8_t>(inst.op));
      hashScalar(hasher, inst.imm);
      hashScalar(hasher, inst.debugId);
      hashScalar(hasher, static_cast<uint8_t>(inst.isStringLiteral ? 1 : 0));
      hashScalar(hasher, static_cast<uint64_t>(inst.operands.size()));
      for (const SsaValueId operand : inst.operands) {
        hashScalar(hasher, operand);
      }
      hashScalar(hasher, inst.result);
    }

    hashScalar(hasher, static_cast<uint8_t>(block.terminator.kind));
    hashScalar(hasher, block.terminator.value);
    hashBranchTarget(hasher, block.terminator.onTrue);
    hashBranchTarget(hasher, block.terminator.onFalse);
    hashScalar(hasher, block.terminator.imm);
    hashScalar(hasher, block.terminator.debugId);
  }
  return hasher.finishHex();
}

SsaFunctionOptCache::SsaFunctionOptCache(size_t maxEntries) : maxEntries_(maxEntries) {
}

bool SsaFunctionOptCache::lookup(const SsaFunctionOptCacheKey &key,
                                 bool &changed,
                                 SsaFunction &function) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = index_.find(key);
  if (it == index_.end()) {
    ++stats_.misses;
    return false;
  }
  // Promote to most-recently-used.
  lru_.splice(lru_.begin(), lru_, it->second);
  changed = it->second->changed;
  if (changed) {
    function = it->second->optimized;
  }
  ++stats_.hits;
  return true;
}

void SsaFunctionOptCache::store(const SsaFunctionOptCacheKey &key,
                                bool changed,
                                const SsaFunction &function) {
  if (maxEntries_ == 0) {
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = index_.find(key);
  if (it != index_.end()) {
    lru_.splice(lru_.begin(), lru_, it->second);
    it->second->changed = changed;
    if (changed) {
      it->second->optimized = function;
    } else {
      it->second->optimized = {};
    }
    ++stats_.stores;
    return;
  }
  while (lru_.size() >= maxEntries_) {
    const auto victim = std::prev(lru_.end());
    index_.erase(victim->key);
    lru_.pop_back();
    ++stats_.evictions;
  }
  Entry entry;
  entry.key = key;
  entry.changed = changed;
  if (changed) {
    entry.optimized = function;
  }
  lru_.push_front(std::move(entry));
  index_.emplace(lru_.front().key, lru_.begin());
  ++stats_.stores;
}

void SsaFunctionOptCache::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  index_.clear();
  lru_.clear();
  stats_ = {};
}

size_t SsaFunctionOptCache::size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return lru_.size();
}

SsaFunctionOptCacheStats SsaFunctionOptCache::stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_;
}

SsaFunctionOptCache &globalSsaFunctionOptCache() {
  static SsaFunctionOptCache cache;
  return cache;
}

SsaFunctionOptCacheKey makeSsaFunctionOptCacheKey(std::string_view compilerSourceId,
                                                  IrValidationTarget target,
                                                  std::string_view passName,
                                                  std::string functionHash) {
  SsaFunctionOptCacheKey key;
  key.compilerSourceId.assign(compilerSourceId);
  key.target = target;
  key.passName.assign(passName);
  key.functionHash = std::move(functionHash);
  return key;
}

} // namespace primec
