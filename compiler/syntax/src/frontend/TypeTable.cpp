#include "primec/frontend/TypeTable.h"

#include "primec/support/TypeText.h"

#include <limits>
#include <utility>

namespace primec {
namespace {

std::string_view builtinTypeText(TypeKind kind) {
  switch (kind) {
  case TypeKind::Void:
    return "void";
  case TypeKind::Bool:
    return "bool";
  case TypeKind::I32:
    return "i32";
  case TypeKind::I64:
    return "i64";
  case TypeKind::U64:
    return "u64";
  case TypeKind::U8:
    return "u8";
  case TypeKind::I8:
    return "i8";
  case TypeKind::I16:
    return "i16";
  case TypeKind::U16:
    return "u16";
  case TypeKind::U32:
    return "u32";
  case TypeKind::F32:
    return "f32";
  case TypeKind::F64:
    return "f64";
  case TypeKind::Integer:
    return "integer";
  case TypeKind::Decimal:
    return "decimal";
  case TypeKind::Complex:
    return "complex";
  case TypeKind::String:
    return "string";
  default:
    return {};
  }
}

std::optional<TypeKind> primitiveTypeKindFromName(std::string_view name) {
  if (name == "void" || name == "never") {
    return TypeKind::Void;
  }
  if (name == "bool") {
    return TypeKind::Bool;
  }
  if (name == "int" || name == "i32") {
    return TypeKind::I32;
  }
  if (name == "i64") {
    return TypeKind::I64;
  }
  if (name == "u64") {
    return TypeKind::U64;
  }
  if (name == "u8") {
    return TypeKind::U8;
  }
  if (name == "i8") {
    return TypeKind::I8;
  }
  if (name == "i16") {
    return TypeKind::I16;
  }
  if (name == "u16") {
    return TypeKind::U16;
  }
  if (name == "u32") {
    return TypeKind::U32;
  }
  if (name == "float" || name == "f32") {
    return TypeKind::F32;
  }
  if (name == "f64") {
    return TypeKind::F64;
  }
  if (name == "integer") {
    return TypeKind::Integer;
  }
  if (name == "decimal") {
    return TypeKind::Decimal;
  }
  if (name == "complex") {
    return TypeKind::Complex;
  }
  if (name == "string") {
    return TypeKind::String;
  }
  return std::nullopt;
}

std::string_view stripLeadingSlash(std::string_view text) {
  if (!text.empty() && text.front() == '/') {
    text.remove_prefix(1);
  }
  return text;
}

TypeKind classifyTemplatedBaseKind(std::string_view base) {
  const std::string_view bare = stripLeadingSlash(base);
  if (bare == "Pointer") {
    return TypeKind::Pointer;
  }
  if (bare == "Reference") {
    return TypeKind::Reference;
  }
  if (bare == "array") {
    return TypeKind::Array;
  }
  if (bare == "args") {
    return TypeKind::ArgsPack;
  }
  if (bare == "Result") {
    return TypeKind::Result;
  }
  if (bare == "Buffer") {
    return TypeKind::Buffer;
  }
  if (bare == "File") {
    return TypeKind::File;
  }
  if (bare == "uninitialized") {
    return TypeKind::Uninitialized;
  }
  if (bare == "Function") {
    return TypeKind::Function;
  }
  if (!base.empty() && base.front() == '/') {
    return TypeKind::Struct;
  }
  return TypeKind::Named;
}

std::string formatCanonicalTypeText(TypeKind kind,
                                    SymbolId baseNameId,
                                    const std::vector<TypeId> &typeArgs,
                                    const std::vector<SymbolId> &valueArgs,
                                    const TypeTable &table,
                                    const SymbolInterner &symbols) {
  std::string_view base = symbols.resolve(baseNameId);
  if (base.empty()) {
    base = builtinTypeText(kind);
  }
  if (typeArgs.empty() && valueArgs.empty()) {
    return std::string(base);
  }
  std::string out(base);
  out.push_back('<');
  bool first = true;
  for (TypeId argId : typeArgs) {
    if (!first) {
      out += ", ";
    }
    first = false;
    const std::string_view argText = table.canonicalText(argId);
    out.append(argText.empty() ? std::string_view("unknown") : argText);
  }
  for (SymbolId valueId : valueArgs) {
    if (!first) {
      out += ", ";
    }
    first = false;
    out.append(symbols.resolve(valueId));
  }
  out.push_back('>');
  return out;
}

bool isNumericLiteralText(std::string_view text) {
  if (text.empty()) {
    return false;
  }
  for (unsigned char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
  }
  return true;
}

} // namespace

bool splitCanonicalType(const CanonicalType &type, std::string_view &base, std::string_view &args) {
  if (type.typeArgs.empty() && type.valueArgs.empty()) {
    return false;
  }
  const std::string_view text = type.canonicalText;
  const std::size_t open = text.find('<');
  if (open == std::string_view::npos || open == 0 || text.back() != '>') {
    return false;
  }
  base = text.substr(0, open);
  args = text.substr(open + 1, text.size() - open - 2);
  return true;
}

TypeTable::TypeTable(const TypeTable &other)
    : storage_(other.storage_), idsByKey_(other.idsByKey_) {
  rebuildTextIndex();
}

TypeTable &TypeTable::operator=(const TypeTable &other) {
  if (this != &other) {
    TypeTable copy(other);
    swap(copy);
  }
  return *this;
}

TypeTable::TypeTable(TypeTable &&other) noexcept {
  swap(other);
}

TypeTable &TypeTable::operator=(TypeTable &&other) noexcept {
  if (this != &other) {
    clear();
    swap(other);
  }
  return *this;
}

std::size_t TypeTable::StringViewHash::operator()(std::string_view value) const noexcept {
  return std::hash<std::string_view>{}(value);
}

std::size_t TypeTable::StringViewHash::operator()(const std::string &value) const noexcept {
  return (*this)(std::string_view(value));
}

std::size_t TypeTable::StringViewHash::operator()(const char *value) const noexcept {
  return (*this)(std::string_view(value));
}

bool TypeTable::StringViewEqual::operator()(std::string_view left,
                                            std::string_view right) const noexcept {
  return left == right;
}

bool TypeTable::StringViewEqual::operator()(const std::string &left,
                                            std::string_view right) const noexcept {
  return std::string_view(left) == right;
}

bool TypeTable::StringViewEqual::operator()(std::string_view left,
                                            const std::string &right) const noexcept {
  return left == std::string_view(right);
}

bool TypeTable::StringViewEqual::operator()(const char *left,
                                            std::string_view right) const noexcept {
  return std::string_view(left) == right;
}

bool TypeTable::StringViewEqual::operator()(std::string_view left,
                                            const char *right) const noexcept {
  return left == std::string_view(right);
}

std::size_t TypeTable::TypeKeyHash::operator()(const TypeKey &key) const noexcept {
  std::size_t h = static_cast<std::size_t>(key.kind) * 0x9e3779b97f4a7c15ull;
  h ^= static_cast<std::size_t>(key.baseNameId) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  h ^= static_cast<std::size_t>(key.hasValue) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  for (TypeId id : key.typeArgs) {
    h ^= static_cast<std::size_t>(id) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  }
  for (SymbolId id : key.valueArgs) {
    h ^= static_cast<std::size_t>(id) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  }
  return h;
}

TypeId TypeTable::internBuiltin(TypeKind kind, SymbolInterner &symbols) {
  const std::string_view name = builtinTypeText(kind);
  if (name.empty()) {
    return InvalidTypeId;
  }
  const SymbolId baseId = symbols.intern(name);
  return intern(kind, baseId, {}, {}, symbols, false, std::string(name));
}

TypeId TypeTable::intern(TypeKind kind,
                         SymbolId baseNameId,
                         std::vector<TypeId> typeArgs,
                         std::vector<SymbolId> valueArgs,
                         SymbolInterner &symbols,
                         bool hasValue,
                         std::string canonicalTextOverride) {
  TypeKey key{
      .kind = kind,
      .baseNameId = baseNameId,
      .typeArgs = typeArgs,
      .valueArgs = valueArgs,
      .hasValue = hasValue,
  };
  if (const auto existing = idsByKey_.find(key); existing != idsByKey_.end()) {
    return existing->second;
  }
  if (storage_.size() >= static_cast<std::size_t>(std::numeric_limits<TypeId>::max())) {
    return InvalidTypeId;
  }

  std::string text =
      canonicalTextOverride.empty()
          ? formatCanonicalTypeText(kind, baseNameId, typeArgs, valueArgs, *this, symbols)
          : std::move(canonicalTextOverride);
  const SymbolId canonicalTextId = symbols.intern(text);

  CanonicalType entry;
  entry.kind = kind;
  entry.baseNameId = baseNameId;
  entry.canonicalTextId = canonicalTextId;
  entry.canonicalText = std::move(text);
  entry.typeArgs = std::move(typeArgs);
  entry.valueArgs = std::move(valueArgs);
  entry.hasValue = hasValue;

  storage_.push_back(std::move(entry));
  const TypeId id = static_cast<TypeId>(storage_.size());
  idsByKey_.emplace(std::move(key), id);
  if (!storage_.back().canonicalText.empty()) {
    idsByText_.emplace(std::string_view(storage_.back().canonicalText), id);
  }
  return id;
}

TypeId TypeTable::internFromText(std::string_view typeText, SymbolInterner &symbols) {
  const std::string trimmed = trimTemplateTypeText(std::string(typeText));
  if (trimmed.empty()) {
    return InvalidTypeId;
  }
  if (const auto existing = idsByText_.find(trimmed); existing != idsByText_.end()) {
    return existing->second;
  }

  if (const auto primKind = primitiveTypeKindFromName(trimmed); primKind.has_value()) {
    if (trimmed == "never") {
      const SymbolId baseId = symbols.intern("never");
      return intern(TypeKind::Void, baseId, {}, {}, symbols, false, "never");
    }
    return internBuiltin(*primKind, symbols);
  }

  std::string base;
  std::string argText;
  if (splitTemplateTypeName(trimmed, base, argText)) {
    const std::string trimmedBase = trimTemplateTypeText(base);
    const TypeKind kind = classifyTemplatedBaseKind(trimmedBase);
    std::vector<std::string> argTexts;
    if (!splitTopLevelTemplateArgs(argText, argTexts)) {
      const SymbolId baseId = symbols.intern(trimmed);
      return intern(kind, baseId, {}, {}, symbols, false, trimmed);
    }

    std::vector<TypeId> typeArgs;
    std::vector<SymbolId> valueArgs;
    bool hasValue = false;

    if ((kind == TypeKind::Pointer || kind == TypeKind::Reference) && argTexts.size() == 2) {
      typeArgs.push_back(internFromText(argTexts[0], symbols));
      valueArgs.push_back(symbols.intern(trimTemplateTypeText(argTexts[1])));
    } else if (kind == TypeKind::Array && argTexts.size() == 2 &&
               isNumericLiteralText(trimTemplateTypeText(argTexts[1]))) {
      typeArgs.push_back(internFromText(argTexts[0], symbols));
      valueArgs.push_back(symbols.intern(trimTemplateTypeText(argTexts[1])));
    } else if (kind == TypeKind::File && argTexts.size() == 1) {
      valueArgs.push_back(symbols.intern(trimTemplateTypeText(argTexts[0])));
    } else if (kind == TypeKind::Result) {
      hasValue = (argTexts.size() == 2);
      for (const std::string &arg : argTexts) {
        typeArgs.push_back(internFromText(arg, symbols));
      }
    } else {
      for (const std::string &arg : argTexts) {
        const std::string cleanArg = trimTemplateTypeText(arg);
        if (isNumericLiteralText(cleanArg)) {
          valueArgs.push_back(symbols.intern(cleanArg));
        } else {
          typeArgs.push_back(internFromText(cleanArg, symbols));
        }
      }
    }

    const SymbolId baseId = symbols.intern(trimmedBase);
    return intern(kind, baseId, std::move(typeArgs), std::move(valueArgs), symbols, hasValue);
  }

  if (trimmed.rfind("fn(", 0) == 0) {
    const SymbolId baseId = symbols.intern(trimmed);
    return intern(TypeKind::Function, baseId, {}, {}, symbols, false, trimmed);
  }

  const TypeKind kind =
      (!trimmed.empty() && trimmed.front() == '/') ? TypeKind::Struct : TypeKind::Named;
  const SymbolId baseId = symbols.intern(trimmed);
  return intern(kind, baseId, {}, {}, symbols, false, trimmed);
}

std::optional<TypeId> TypeTable::lookupByText(std::string_view canonicalText) const {
  const auto it = idsByText_.find(canonicalText);
  if (it == idsByText_.end()) {
    return std::nullopt;
  }
  return it->second;
}

const CanonicalType *TypeTable::resolve(TypeId id) const noexcept {
  if (id == InvalidTypeId || id > storage_.size()) {
    return nullptr;
  }
  return &storage_[id - 1];
}

std::string_view TypeTable::canonicalText(TypeId id) const noexcept {
  const CanonicalType *entry = resolve(id);
  if (entry == nullptr) {
    return {};
  }
  return entry->canonicalText;
}

TypeKind TypeTable::kind(TypeId id) const noexcept {
  const CanonicalType *entry = resolve(id);
  if (entry == nullptr) {
    return TypeKind::Named;
  }
  return entry->kind;
}

std::size_t TypeTable::size() const noexcept {
  return storage_.size();
}

bool TypeTable::empty() const noexcept {
  return storage_.empty();
}

void TypeTable::clear() {
  idsByText_.clear();
  idsByKey_.clear();
  storage_.clear();
}

void TypeTable::rebuildTextIndex() {
  idsByText_.clear();
  idsByText_.reserve(storage_.size());
  for (std::size_t i = 0; i < storage_.size(); ++i) {
    if (!storage_[i].canonicalText.empty()) {
      idsByText_.emplace(std::string_view(storage_[i].canonicalText), static_cast<TypeId>(i + 1));
    }
  }
}

void TypeTable::swap(TypeTable &other) noexcept {
  storage_.swap(other.storage_);
  idsByKey_.swap(other.idsByKey_);
  idsByText_.swap(other.idsByText_);
}

} // namespace primec
