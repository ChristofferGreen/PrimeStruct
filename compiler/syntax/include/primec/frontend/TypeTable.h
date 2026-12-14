#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "primec/frontend/SymbolInterner.h"

namespace primec {

using TypeId = uint32_t;
constexpr TypeId InvalidTypeId = 0;

enum class TypeKind : uint8_t {
  Void,
  Bool,
  I32,
  I64,
  U64,
  U8,
  I8,
  I16,
  U16,
  U32,
  F32,
  F64,
  Integer,
  Decimal,
  Complex,
  String,
  Pointer,
  Reference,
  Array,
  ArgsPack,
  Result,
  Buffer,
  File,
  Uninitialized,
  Function,
  Struct,
  Named,
};

struct CanonicalType {
  TypeKind kind = TypeKind::Named;
  SymbolId baseNameId = InvalidSymbolId;
  SymbolId canonicalTextId = InvalidSymbolId;
  std::string canonicalText;
  std::vector<TypeId> typeArgs;
  std::vector<SymbolId> valueArgs;
  bool hasValue = false;
};

// The `Base` and the text between the outer angle brackets of a type with arguments, as views of its canonical text.
// For that text this is what `splitTemplateTypeName` returns, without a lookup. Returns false for a type without
// arguments (a plain name, a primitive, `fn(...)`); the caller then reads the whole text as the name.
bool splitCanonicalType(const CanonicalType &type, std::string_view &base, std::string_view &args);

class TypeTable {
public:
  TypeTable() = default;
  TypeTable(const TypeTable &other);
  TypeTable &operator=(const TypeTable &other);
  TypeTable(TypeTable &&other) noexcept;
  TypeTable &operator=(TypeTable &&other) noexcept;
  ~TypeTable() = default;

  TypeId internBuiltin(TypeKind kind, SymbolInterner &symbols);
  TypeId intern(TypeKind kind,
                SymbolId baseNameId,
                std::vector<TypeId> typeArgs,
                std::vector<SymbolId> valueArgs,
                SymbolInterner &symbols,
                bool hasValue = false,
                std::string canonicalTextOverride = {});
  TypeId internFromText(std::string_view typeText, SymbolInterner &symbols);

  std::optional<TypeId> lookupByText(std::string_view canonicalText) const;
  const CanonicalType *resolve(TypeId id) const noexcept;
  std::string_view canonicalText(TypeId id) const noexcept;
  TypeKind kind(TypeId id) const noexcept;

  std::size_t size() const noexcept;
  bool empty() const noexcept;
  void clear();

private:
  struct StringViewHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view value) const noexcept;
    std::size_t operator()(const std::string &value) const noexcept;
    std::size_t operator()(const char *value) const noexcept;
  };

  struct StringViewEqual {
    using is_transparent = void;
    bool operator()(std::string_view left, std::string_view right) const noexcept;
    bool operator()(const std::string &left, std::string_view right) const noexcept;
    bool operator()(std::string_view left, const std::string &right) const noexcept;
    bool operator()(const char *left, std::string_view right) const noexcept;
    bool operator()(std::string_view left, const char *right) const noexcept;
  };

  struct TypeKey {
    TypeKind kind = TypeKind::Named;
    SymbolId baseNameId = InvalidSymbolId;
    std::vector<TypeId> typeArgs;
    std::vector<SymbolId> valueArgs;
    bool hasValue = false;

    bool operator==(const TypeKey &other) const = default;
  };

  struct TypeKeyHash {
    std::size_t operator()(const TypeKey &key) const noexcept;
  };

  void rebuildTextIndex();
  void swap(TypeTable &other) noexcept;

  std::deque<CanonicalType> storage_;
  std::unordered_map<TypeKey, TypeId, TypeKeyHash> idsByKey_;
  std::unordered_map<std::string_view, TypeId, StringViewHash, StringViewEqual> idsByText_;
};

} // namespace primec
