#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory_resource>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/frontend/SymbolInterner.h"

namespace primec::semantics {

struct CallTargetResolutionScratch {
  struct SymbolPairKey {
    SymbolId first = InvalidSymbolId;
    SymbolId second = InvalidSymbolId;

    bool operator==(const SymbolPairKey &other) const {
      return first == other.first && second == other.second;
    }
  };

  struct SymbolPairKeyHash {
    std::size_t operator()(const SymbolPairKey &key) const {
      std::size_t hash = std::hash<SymbolId>{}(key.first);
      hash ^= std::hash<SymbolId>{}(key.second) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  struct MethodTargetMemoKey {
    uint64_t semanticNodeId = 0;
    int sourceLine = 0;
    int sourceColumn = 0;
    uint64_t localsRevision = 0;
    SymbolId receiverTypeText = InvalidSymbolId;
    SymbolId methodName = InvalidSymbolId;

    bool operator==(const MethodTargetMemoKey &other) const {
      return semanticNodeId == other.semanticNodeId && sourceLine == other.sourceLine &&
             sourceColumn == other.sourceColumn && localsRevision == other.localsRevision &&
             receiverTypeText == other.receiverTypeText && methodName == other.methodName;
    }
  };

  struct MethodTargetMemoKeyHash {
    std::size_t operator()(const MethodTargetMemoKey &key) const {
      std::size_t hash = std::hash<uint64_t>{}(key.semanticNodeId);
      hash ^= std::hash<int>{}(key.sourceLine) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<int>{}(key.sourceColumn) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<uint64_t>{}(key.localsRevision) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<SymbolId>{}(key.receiverTypeText) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<SymbolId>{}(key.methodName) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  struct SymbolIndexKey {
    SymbolId symbol = InvalidSymbolId;
    uint32_t index = 0;

    bool operator==(const SymbolIndexKey &other) const {
      return symbol == other.symbol && index == other.index;
    }
  };

  struct SymbolIndexKeyHash {
    std::size_t operator()(const SymbolIndexKey &key) const {
      std::size_t hash = std::hash<SymbolId>{}(key.symbol);
      hash ^= std::hash<uint32_t>{}(key.index) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  using PmrBoolMap = std::pmr::unordered_map<SymbolId, bool>;
  using PmrSymbolStringMap = std::pmr::unordered_map<SymbolId, std::string>;
  using PmrPairStringMap = std::pmr::unordered_map<SymbolPairKey, std::string, SymbolPairKeyHash>;
  using PmrMethodMemoMap =
      std::pmr::unordered_map<MethodTargetMemoKey, std::string, MethodTargetMemoKeyHash>;
  using PmrIndexStringMap =
      std::pmr::unordered_map<SymbolIndexKey, std::string, SymbolIndexKeyHash>;
  using PmrStringVector = std::pmr::vector<std::string>;

  const Definition *definitionOwner = nullptr;
  const Execution *executionOwner = nullptr;
  SymbolInterner keyInterner;
  std::array<std::byte, 8192> inlineArenaBuffer{};
  std::pmr::monotonic_buffer_resource arenaResource{
      inlineArenaBuffer.data(), inlineArenaBuffer.size(), std::pmr::new_delete_resource()};
  PmrBoolMap definitionFamilyPathCache{&arenaResource};
  PmrBoolMap overloadFamilyPathCache{&arenaResource};
  PmrSymbolStringMap overloadFamilyPrefixCache{&arenaResource};
  PmrSymbolStringMap specializationPrefixCache{&arenaResource};
  PmrIndexStringMap overloadCandidatePathCache{&arenaResource};
  PmrSymbolStringMap rootedCallNamePathCache{&arenaResource};
  PmrSymbolStringMap normalizedNamespacePrefixCache{&arenaResource};
  PmrPairStringMap joinedCallPathCache{&arenaResource};
  PmrSymbolStringMap normalizedMethodNameCache{&arenaResource};
  PmrPairStringMap explicitRemovedMethodPathCache{&arenaResource};
  PmrMethodMemoMap methodTargetMemoCache{&arenaResource};
  PmrStringVector concreteCallBaseCandidates{&arenaResource};
  PmrStringVector methodReceiverResolutionCandidates{&arenaResource};
  PmrSymbolStringMap canonicalReceiverAliasPathCache{&arenaResource};

  void resetArena() {
    this->~CallTargetResolutionScratch();
    new (this) CallTargetResolutionScratch();
  }
};

} // namespace primec::semantics
