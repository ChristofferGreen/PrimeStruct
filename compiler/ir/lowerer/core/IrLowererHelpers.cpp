#include "primec/support/CallNames.h"
#include "core/IrLowererHirExprView.h"
#include "primec/support/CompileContext.h"
#include "primec/support/Hash.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirAstFacts.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string_view>

#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/BitwiseOperatorNames.h"

namespace primec::ir_lowerer {

namespace {

std::string resolveScopedExprName(const HirExprView &expr) {
  if (!expr.name().empty() && expr.name().front() == '/') {
    return expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    return expr.namespacePrefix() + "/" + expr.name();
  }
  return expr.name();
}

bool isScopedBuiltinControlAlias(const std::string &name) {
  return name == "return" || name == "then" || name == "else" ||
         name == "if" || name == "block" || name == "loop" ||
         name == "while" || name == "for" || name == "repeat" ||
         name == "do";
}

bool isNamespacedStdlibBuiltinAlias(const std::string &alias) {
  return alias == "assign" || alias == "if" || alias == "while" || alias == "take" ||
         alias == "borrow" || alias == "init" || alias == "drop" || alias == "increment" ||
         alias == "decrement" || alias == "return" || alias == "then" || alias == "else" ||
         alias == "do" || alias == "block" || alias == "loop" || alias == "for" ||
         alias == "repeat" || alias == "try" || alias == "location" || alias == "dereference" ||
         collection_helpers::isCountHelperName(alias) || alias == "capacity" ||
         collection_helpers::isToAosHelperName(alias) || alias == "push" || alias == "pop" ||
         alias == "reserve" || alias == "clear" || alias == "remove_at" || alias == "remove_swap" ||
         alias == "move" || alias == "negate" || alias == "plus" || alias == "minus" ||
         isBitwiseOperatorName(alias) || alias == "multiply" || alias == "divide" ||
         alias == "greater_than" || alias == "less_than" || alias == "equal" ||
         alias == "not_equal" || alias == "greater_equal" || alias == "less_equal" ||
         alias == "and" || alias == "or" || alias == "not" ||
         collection_helpers::isGetHelperName(alias) || collection_helpers::isRefHelperName(alias) ||
         alias == "at" || alias == "at_unsafe" || alias == "array" || alias == "vector" ||
         alias == "map" || alias == "convert" || alias == "clamp" || alias == "min" ||
         alias == "max" || alias == "lerp" || alias == "fma" || alias == "hypot" ||
         alias == "copysign" || alias == "radians" || alias == "degrees" || alias == "sin" ||
         alias == "cos" || alias == "tan" || alias == "atan2" || alias == "asin" ||
         alias == "acos" || alias == "atan" || alias == "sinh" || alias == "cosh" ||
         alias == "tanh" || alias == "asinh" || alias == "acosh" || alias == "atanh" ||
         alias == "exp" || alias == "exp2" || alias == "log" || alias == "log2" ||
         alias == "log10" || alias == "abs" || alias == "sign" || alias == "saturate" ||
         alias == "pow" || alias == "is_nan" || alias == "is_inf" || alias == "is_finite" ||
         alias == "floor" || alias == "ceil" || alias == "round" || alias == "trunc" ||
         alias == "fract" || alias == "sqrt" || alias == "cbrt";
}

// TODO-5288: this used to be an independent (textually-identical but
// separately drifting) copy of resolvesKeyValueHelperSurfacePath. It is
// now the single shared implementation declared in IrLowererHelpers.h and
// defined in IrLowererBuiltinNameHelpers.cpp, used unqualified via ADL from
// the enclosing primec::ir_lowerer namespace.

bool shouldStripBuiltinPrefix(const std::string &prefix,
                              const std::string &alias) {
  if (prefix == "std/file/" || prefix == "std/image/" ||
      prefix == "std/ui/") {
    return isNamespacedStdlibBuiltinAlias(alias);
  }
  return true;
}

std::string normalizeInternalSoaStorageBuiltinAlias(std::string name) {
  if (!name.empty() && name[0] == '/') {
    name.erase(0, 1);
  }
  const std::string builtinPrefixes[] = {
      collection_paths::modulePrefixBare(collection_paths::kInternalSoaStorageFolder),
      collection_paths::modulePrefixBare(collection_paths::kInternalBufferCheckedFolder),
      collection_paths::modulePrefixBare(collection_paths::kInternalBufferUncheckedFolder),
      collection_paths::modulePrefixBare(collection_paths::kExperimentalSoaVectorFolder),
      collection_paths::modulePrefixBare(collection_paths::kExperimentalSoaVectorConversionsFolder),
      collection_paths::modulePrefixBare(collection_paths::kExperimentalVectorFolder),
      "std/collections/ContainerError/",
      "std/file/",
      "std/image/",
      "std/ui/",
  };
  for (const std::string &prefixText : builtinPrefixes) {
    if (name.rfind(prefixText, 0) != 0) {
      continue;
    }
    std::string alias = name.substr(prefixText.size());
    const size_t slash = alias.find_last_of('/');
    if (slash != std::string::npos) {
      alias = alias.substr(slash + 1);
    }
    const size_t generatedSuffix = alias.find("__");
    if (generatedSuffix != std::string::npos) {
      alias.erase(generatedSuffix);
    }
    if (!shouldStripBuiltinPrefix(prefixText, alias)) {
      return name;
    }
    return alias;
  }
  std::string alias = name;
  const size_t slash = alias.find_last_of('/');
  if (slash != std::string::npos) {
    alias = alias.substr(slash + 1);
  }
  if (isScopedBuiltinControlAlias(alias)) {
    return alias;
  }
  return name;
}

} // namespace

std::string vectorLocalCapacityLimitExceededMessage() {
  return "vector local capacity limit exceeded (" + std::to_string(kVectorLocalDynamicCapacityLimit) + ")";
}

std::string vectorReserveExceedsLocalCapacityLimitMessage() {
  return "vector reserve exceeds local capacity limit (" + std::to_string(kVectorLocalDynamicCapacityLimit) + ")";
}

std::string collectionLiteralExceedsLocalCapacityLimitMessage() {
  return "collection literal exceeds local capacity limit (" +
         std::to_string(kVectorLocalDynamicCapacityLimit) + ")";
}

std::string vectorPushAllocationFailedMessage() {
  return "vector push allocation failed (out of memory)";
}

std::string vectorReserveAllocationFailedMessage() {
  return "vector reserve allocation failed (out of memory)";
}

namespace {

thread_local VectorElementResolveFn activeVectorElementResolver;

// The element text with every struct name replaced by its resolved path, template arguments included.
std::string resolvedVectorElementText(const std::string &text) {
  if (!activeVectorElementResolver || text.empty()) {
    return text;
  }
  std::string resolved;
  if (activeVectorElementResolver(text, "", resolved) && !resolved.empty()) {
    return resolved;
  }
  std::string base;
  std::string argText;
  std::vector<std::string> args;
  if (!splitTemplateTypeName(text, base, argText) || !splitTemplateArgs(argText, args)) {
    return text;
  }
  std::string rebuilt = trimTemplateTypeText(base) + "<";
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      rebuilt += ",";
    }
    rebuilt += resolvedVectorElementText(trimTemplateTypeText(args[i]));
  }
  return rebuilt + ">";
}

} // namespace

void setVectorElementStructResolver(VectorElementResolveFn resolver) {
  activeVectorElementResolver = std::move(resolver);
}

ScopedVectorElementResolver::ScopedVectorElementResolver() {
  activeVectorElementResolver = nullptr;
}

ScopedVectorElementResolver::~ScopedVectorElementResolver() {
  activeVectorElementResolver = nullptr;
}

std::string specializedCollectionVectorRecordPathForElementType(
    const std::string &elementTypeText) {
  std::string normalized = elementTypeText;
  while (!normalized.empty() &&
         std::isspace(static_cast<unsigned char>(normalized.front()))) {
    normalized.erase(normalized.begin());
  }
  while (!normalized.empty() &&
         std::isspace(static_cast<unsigned char>(normalized.back()))) {
    normalized.pop_back();
  }
  normalized = resolvedVectorElementText(normalized);
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  const uint64_t hash = nameHashSkippingWhitespace(normalized);
  std::ostringstream specializedPath;
  specializedPath << collection_paths::moduleRoot(collection_paths::kVectorFolder)
                  << "/Vector__t" << std::hex << hash;
  return specializedPath.str();
}

namespace {

// Element type text without whitespace or a leading `/`, the key of a soa specialization.
std::string soaElementKey(std::string_view text) {
  std::string key;
  key.reserve(text.size());
  for (const char c : text) {
    if (!std::isspace(static_cast<unsigned char>(c))) {
      key.push_back(c);
    }
  }
  if (!key.empty() && key.front() == '/') {
    key.erase(key.begin());
  }
  return key;
}

// (element key, struct path) of each `soa<T>` specialization of the program being lowered, sorted by key.
thread_local std::vector<std::pair<std::string, std::string>> activeSoaVectorSpecializations;

const std::string *findSoaVectorSpecialization(const std::string &key) {
  const auto &entries = activeSoaVectorSpecializations;
  const auto exact = std::lower_bound(
      entries.begin(), entries.end(), key, [](const auto &entry, const std::string &value) {
        return entry.first < value;
      });
  if (exact != entries.end() && exact->first == key) {
    return &exact->second;
  }
  if (key.find('/') != std::string::npos) {
    return nullptr;
  }
  const std::string *match = nullptr;
  for (const auto &[entryKey, path] : entries) {
    const size_t slash = entryKey.rfind('/');
    if (slash != std::string::npos && entryKey.compare(slash + 1, std::string::npos, key) == 0) {
      if (match != nullptr) {
        return nullptr;
      }
      match = &path;
    }
  }
  return match;
}

} // namespace

ScopedSoaVectorSpecializations::ScopedSoaVectorSpecializations()
    : previous_(std::move(activeSoaVectorSpecializations)) {
  const std::string templatePath = collection_paths::memberPath(
      collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName);
  std::vector<std::pair<std::string, std::string>> entries;
  if (const std::vector<HirAstCallable> *callables = hirAstCallables()) {
    for (const HirAstCallable &def : *callables) {
      if (!def.isExecution && def.instanceTemplateArgIds.size() == 1 &&
          hirAstText(def.instanceOfTemplateId) == templatePath) {
        entries.emplace_back(soaElementKey(hirAstString(def.instanceTemplateArgIds.front())),
                             hirAstString(def.fullPathId));
      }
    }
  }
  std::sort(entries.begin(), entries.end());
  activeSoaVectorSpecializations = std::move(entries);
}

ScopedSoaVectorSpecializations::~ScopedSoaVectorSpecializations() {
  activeSoaVectorSpecializations = std::move(previous_);
}

std::string
specializedExperimentalSoaVectorStructPathForElementType(const std::string &elementTypeText) {
  std::string normalized = soaElementKey(elementTypeText);
  if (const std::string *specialization = findSoaVectorSpecialization(normalized)) {
    return *specialization;
  }
  // No instance of the program names the element: the path the semantic analysis publishes for it, which hashes the
  // element as a `type:` template argument like every instantiated specialization.
  return collection_paths::memberPath(collection_paths::kSoaFolder,
                                      collection_paths::kSoaVectorTypeName) +
         mangleTemplateTypeArgsSuffix({normalized});
}

namespace {

// (key text, value text) of each `MapValue<K, V>` specialization of the program being lowered as `K,V` without
// whitespace or leading `/` on either type, with the struct path, sorted by that key.
thread_local std::vector<std::pair<std::string, std::string>> activeMapValueSpecializations;

std::string mapValueTypesKey(std::string_view keyText, std::string_view valueText) {
  return soaElementKey(keyText) + "," + soaElementKey(valueText);
}

const std::string *findMapValueSpecialization(const std::string &key) {
  const auto &entries = activeMapValueSpecializations;
  const auto exact = std::lower_bound(
      entries.begin(), entries.end(), key, [](const auto &entry, const std::string &value) {
        return entry.first < value;
      });
  if (exact != entries.end() && exact->first == key) {
    return &exact->second;
  }
  // A value spelled without its namespace matches the one specialization whose value ends with it.
  const size_t comma = key.find(',');
  if (comma == std::string::npos || key.find('/', comma) != std::string::npos) {
    return nullptr;
  }
  const std::string keyText = key.substr(0, comma);
  const std::string leaf = key.substr(comma + 1);
  const std::string *match = nullptr;
  for (const auto &[entryKey, path] : entries) {
    const size_t entryComma = entryKey.find(',');
    if (entryComma == std::string::npos || entryKey.compare(0, entryComma, keyText) != 0) {
      continue;
    }
    const size_t slash = entryKey.rfind('/');
    if (slash != std::string::npos && slash > entryComma &&
        entryKey.compare(slash + 1, std::string::npos, leaf) == 0) {
      if (match != nullptr) {
        return nullptr;
      }
      match = &path;
    }
  }
  return match;
}

} // namespace

ScopedMapValueSpecializations::ScopedMapValueSpecializations()
    : previous_(std::move(activeMapValueSpecializations)) {
  const std::string templatePath = collection_paths::memberPath(
      collection_paths::kMapFolder, collection_paths::kMapValueTypeName);
  std::vector<std::pair<std::string, std::string>> entries;
  if (const std::vector<HirAstCallable> *callables = hirAstCallables()) {
    for (const HirAstCallable &def : *callables) {
      if (!def.isExecution && def.instanceTemplateArgIds.size() == 2 &&
          hirAstText(def.instanceOfTemplateId) == templatePath) {
        entries.emplace_back(mapValueTypesKey(hirAstString(def.instanceTemplateArgIds[0]),
                                              hirAstString(def.instanceTemplateArgIds[1])),
                             hirAstString(def.fullPathId));
      }
    }
  }
  std::sort(entries.begin(), entries.end());
  activeMapValueSpecializations = std::move(entries);
}

ScopedMapValueSpecializations::~ScopedMapValueSpecializations() {
  activeMapValueSpecializations = std::move(previous_);
}

std::string specializedMapValueStructPathForTypes(const std::string &keyTypeText,
                                                  const std::string &valueTypeText) {
  if (const std::string *specialization =
          findMapValueSpecialization(mapValueTypesKey(keyTypeText, valueTypeText))) {
    return *specialization;
  }
  // No instance of the program names the types: the path the semantic analysis publishes for them, which hashes each
  // type as a `type:` template argument like every instantiated specialization.
  return collection_paths::memberPath(collection_paths::kMapFolder,
                                      collection_paths::kMapValueTypeName) +
         mangleTemplateTypeArgsSuffix(
             {trimTemplateTypeText(keyTypeText), trimTemplateTypeText(valueTypeText)});
}

static bool isInternalSoaStorageBareBuiltin(const std::string &name) {
  return name == "assign" || name == "if" || name == "while" || name == "take" ||
         name == "borrow" || name == "init" || name == "drop" || name == "increment" ||
         name == "decrement" || name == "return" || name == "then" || name == "else" ||
         name == "do" || name == "block" || name == "loop" || name == "for" || name == "repeat" ||
         name == "try" || name == "pick" || name == "wait" || name == "location" ||
         name == "dereference" || collection_helpers::isCountHelperName(name) ||
         name == "capacity" || collection_helpers::isToAosHelperName(name) || name == "push" ||
         name == "reserve" || name == "move" || name == "negate" || isBitwiseOperatorName(name) ||
         name == "plus" || name == "minus" || name == "multiply" || name == "divide" ||
         name == "greater_than" || name == "less_than" || name == "equal" || name == "not_equal" ||
         name == "greater_equal" || name == "less_equal" || name == "and" || name == "or" ||
         name == "not" || collection_helpers::isGetHelperName(name) ||
         collection_helpers::isRefHelperName(name);
}

// Lowerer policy row: namespace-joined names, vector collection aliases, internal SoA storage aliases and scoped
// builtin tails decide their own match.
static bool
decideLowererScopedBuiltin(const std::string &name, std::string &simpleName, bool &hasSimpleName) {
  const std::string vectorCollectionPrefix = std::string("std/collections/") + "vector" + "/";
  if (name.rfind(vectorCollectionPrefix, 0) == 0) {
    const std::string alias = name.substr(vectorCollectionPrefix.size());
    if (alias.find('/') == std::string::npos &&
        (alias == "count" || alias == "capacity" || alias == "at" || alias == "at_unsafe" || alias == "push" ||
         alias == "pop" || alias == "reserve" || alias == "clear" || alias == "remove_at" ||
         alias == "remove_swap")) {
      simpleName = alias;
      hasSimpleName = true;
      return true;
    }
  }
  const std::string internalSoaAlias = normalizeInternalSoaStorageBuiltinAlias(name);
  if (internalSoaAlias.find('/') == std::string::npos &&
      isInternalSoaStorageBareBuiltin(internalSoaAlias)) {
    simpleName = internalSoaAlias;
    hasSimpleName = true;
    return true;
  }
  if (name.find('/') == std::string::npos) {
    return false;
  }
  const size_t slash = name.find_last_of('/');
  const std::string tail = name.substr(slash + 1);
  if (isInternalSoaStorageBareBuiltin(tail)) {
    const bool removedScopedCollectionAlias = name.rfind(std::string("vector") + "/", 0) == 0 ||
                                              name.rfind("array/", 0) == 0 ||
                                              resolvesKeyValueHelperSurfacePath(name);
    if (!removedScopedCollectionAlias) {
      simpleName = tail;
      hasSimpleName = true;
    }
    return true;
  }
  return false;
}

bool isSimpleCallName(const HirExprView &expr, const char *nameToMatch) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  // The resolution is a pure function of (name, namespace prefix); see the semantics twin.
  static const SimpleCallPolicy policy{true, true, false, decideLowererScopedBuiltin};
  const SimpleCallResolution &resolution = CompileContext::memoizedSimpleCall(
      CompileContext::current().nameClassifiers.simpleCallNames,
      {std::string_view("l", 1), expr.name(), expr.namespacePrefix()},
      [&] { return resolveSimpleCallName(expr.name(), expr.namespacePrefix(), policy); });
  return resolution.hasSimpleName &&
         resolution.simpleName ==
             (nameToMatch == nullptr ? std::string_view() : std::string_view(nameToMatch));
}

namespace {

// TODO-4816: leaf helper name of a canonical
// `/std/collections/<folder>/<leaf>` semantic target, or empty when the
// target lies outside that folder. Collection-domain membership is decided
// by the shared CollectionSpellingClassifier, and the root/folder spellings
// come from collection_paths, so this file no longer repeats canonical
// helper path literals.
std::string_view canonicalCollectionHelperLeaf(std::string_view semanticTarget,
                                               std::string_view folder) {
  if (!isResolutionStageCollectionSpellingPrefix(semanticTarget)) {
    return {};
  }
  std::string_view rest = semanticTarget;
  const auto consume = [&rest](std::string_view piece) {
    if (rest.substr(0, piece.size()) != piece) {
      return false;
    }
    rest.remove_prefix(piece.size());
    return true;
  };
  if (!consume(collection_paths::kCollectionsRoot) || !consume("/") ||
      !consume(folder) || !consume("/")) {
    return {};
  }
  return rest;
}

} // namespace

bool isBuiltinClassifiedMethodCallTarget(const std::string &semanticTarget,
                                         const HirExprView &callExpr) {
  if (semanticTarget.empty()) {
    return false;
  }
  const std::string_view vectorLeaf =
      canonicalCollectionHelperLeaf(semanticTarget, collection_paths::kVectorFolder);
  const std::string_view soaLeaf =
      canonicalCollectionHelperLeaf(semanticTarget, collection_paths::kSoaFolder);
  if ((semanticTarget == collection_helpers::kRootedStringCount || vectorLeaf == "count") &&
      callExpr.args().size() == 1 && isSimpleCallName(callExpr, "count")) {
    return true;
  }
  if (vectorLeaf == "capacity" && callExpr.args().size() == 1 &&
      isSimpleCallName(callExpr, "capacity")) {
    return true;
  }
  if (soaLeaf == "count") {
    return true;
  }
  if ((vectorLeaf == "at" || vectorLeaf == "at_unsafe") && callExpr.args().size() == 2 &&
      (isSimpleCallName(callExpr, "at") || isSimpleCallName(callExpr, "at_unsafe"))) {
    return true;
  }
  // TODO-4800: semantics publishes `/array/at` / `/array/at_unsafe` as the
  // method-call target for `.at(N)` / `.at_unsafe(N)` on builtin array and
  // `args<T>` variadic-pack receivers. Neither has a lowered definition; the
  // access is emitted by the builtin indexed-access path, same as `pack[N]`.
  if ((semanticTarget == collection_helpers::kRootedArrayAt ||
       semanticTarget == collection_helpers::kRootedArrayAtUnsafe) &&
      callExpr.args().size() == 2 &&
      (isSimpleCallName(callExpr, "at") || isSimpleCallName(callExpr, "at_unsafe"))) {
    return true;
  }
  if (soaLeaf == "to_aos" && callExpr.args().size() == 1 && isSimpleCallName(callExpr, "to_aos")) {
    return true;
  }
  return false;
}

bool isFileHandleCall(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.isBinding ||
      expr.name().empty()) {
    return false;
  }

  std::string scopedName = expr.name();
  if (scopedName.find('/') == std::string::npos && !expr.namespacePrefix().empty()) {
    if (expr.namespacePrefix() == "/") {
      scopedName = "/" + scopedName;
    } else if (!expr.namespacePrefix().empty() && expr.namespacePrefix().back() == '/') {
      scopedName = expr.namespacePrefix() + scopedName;
    } else {
      scopedName = expr.namespacePrefix() + "/" + scopedName;
    }
  }

  return scopedName == "File" || scopedName == "/std/file/File";
}

bool isReturnCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::Return.data());
}

bool isIfCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::If.data());
}

bool isMatchCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::Match.data());
}

bool isLoopCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::Loop.data());
}

bool isWhileCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::While.data());
}

bool isForCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::For.data());
}

bool isRepeatCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::Repeat.data());
}

bool isBlockCall(const HirExprView &expr) {
  return isSimpleCallName(expr, call_names::Block.data());
}

bool hasNamedArguments(const HirExprLabels &argNames) {
  for (const auto &name : argNames) {
    if (name.has_value()) {
      return true;
    }
  }
  return false;
}

bool lowerMatchToIf(const HirExprView &expr, HirBuiltExpr &out, std::string &error) {
  if (!isMatchCall(expr)) {
    out = expr.toExpr();
    return true;
  }
  if (hasNamedArguments(expr.argNames())) {
    error = "named arguments not supported for builtin calls";
    return false;
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    error = "match does not accept trailing block arguments";
    return false;
  }
  if (expr.args().size() < 3) {
    error = "match requires value, cases, else";
    return false;
  }
  auto isBlockEnvelope = [&](const HirExprView &candidate, size_t expectedArgs) -> bool {
    if (candidate.kind() != HirExprKind::Call || candidate.isBinding || candidate.isMethodCall) {
      return false;
    }
    if (candidate.args().size() != expectedArgs) {
      return false;
    }
    if (!candidate.templateArgs().empty() || hasNamedArguments(candidate.argNames())) {
      return false;
    }
    if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
      return false;
    }
    return true;
  };
  auto wrapInBlockEnvelope = [&](const HirExprView &value) -> HirBuiltExpr {
    HirBuiltExpr block;
    block.setKind(HirExprKind::Call);
    block.setName("else");
    block.setNamespacePrefix(expr.namespacePrefix());
    block.hasBodyArguments = true;
    block.mutableBodyArguments() = {value.toExpr()};
    return block;
  };
  if (expr.args().size() == 3 && isBlockEnvelope(expr.args()[1], 0) &&
      isBlockEnvelope(expr.args()[2], 0)) {
    HirBuiltExpr ifCall;
    ifCall.setKind(HirExprKind::Call);
    ifCall.setName("if");
    ifCall.setNamespacePrefix(expr.namespacePrefix());
    ifCall.mutableTransforms() = expr.transforms().toVector();
    ifCall.mutableArgs() = {
        expr.args()[0].toExpr(), expr.args()[1].toExpr(), expr.args()[2].toExpr()};
    ifCall.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
    // The `if` answers for the match it replaces: the HIR knows the match under its node id.
    ifCall.rewrittenFromNodeId = expr.hirNodeId();
    out = std::move(ifCall);
    return true;
  }

  const HirExprView elseArg = expr.args().back();
  if (!isBlockEnvelope(elseArg, 0)) {
    error = "match requires final else block";
    return false;
  }
  for (size_t i = 1; i + 1 < expr.args().size(); ++i) {
    if (!isBlockEnvelope(expr.args()[i], 1)) {
      error = "match cases require pattern and block";
      return false;
    }
  }

  HirBuiltExpr currentElse = elseArg.toExpr();
  for (size_t i = expr.args().size() - 1; i-- > 1;) {
    const HirExprView caseExpr = expr.args()[i];
    HirBuiltExpr branch = caseExpr.toExpr();
    branch.mutableArgs().clear();
    branch.mutableArgNames().clear();
    HirBuiltExpr cond;
    cond.setKind(HirExprKind::Call);
    cond.setName("equal");
    cond.setNamespacePrefix(expr.namespacePrefix());
    cond.mutableArgs() = {expr.args()[0].toExpr(), caseExpr.args().front().toExpr()};
    cond.mutableArgNames() = {std::nullopt, std::nullopt};

    HirBuiltExpr ifCall;
    ifCall.setKind(HirExprKind::Call);
    ifCall.setName("if");
    ifCall.setNamespacePrefix(expr.namespacePrefix());
    HirBuiltExpr elseBranch = currentElse;
    if (!isBlockEnvelope(elseBranch, 0)) {
      elseBranch = wrapInBlockEnvelope(currentElse);
    }
    ifCall.mutableArgs() = {std::move(cond), std::move(branch), std::move(elseBranch)};
    ifCall.mutableArgNames() = {std::nullopt, std::nullopt, std::nullopt};
    ifCall.rewrittenFromNodeId = expr.hirNodeId();
    currentElse = std::move(ifCall);
  }
  currentElse.mutableTransforms() = expr.transforms().toVector();
  currentElse.setNamespacePrefix(expr.namespacePrefix());
  out = std::move(currentElse);
  return true;
}

bool getPrintBuiltin(const HirExprView &expr, PrintBuiltin &out) {
  // Monomorphized template bodies carry their enclosing namespace on every
  // expression, so a bare `print_line` there reads as `/ns/print_line`; the
  // bare spelling is still the builtin.
  auto isPrintName = [&](const char *name) {
    return isSimpleCallName(expr, name) ||
           (expr.kind() == HirExprKind::Call && !expr.isMethodCall && expr.name() == name);
  };
  if (isPrintName("print")) {
    out.target = PrintTarget::Out;
    out.newline = false;
    out.name = "print";
    return true;
  }
  if (isPrintName("print_line")) {
    out.target = PrintTarget::Out;
    out.newline = true;
    out.name = "print_line";
    return true;
  }
  if (isPrintName("print_error")) {
    out.target = PrintTarget::Err;
    out.newline = false;
    out.name = "print_error";
    return true;
  }
  if (isPrintName("print_line_error")) {
    out.target = PrintTarget::Err;
    out.newline = true;
    out.name = "print_line_error";
    return true;
  }
  return false;
}

bool getPathSpaceBuiltin(const HirExprView &expr, PathSpaceBuiltin &out) {
  if (isSimpleCallName(expr, "notify")) {
    out.name = "notify";
    out.argumentCount = 2;
    return true;
  }
  if (isSimpleCallName(expr, "insert")) {
    out.name = "insert";
    out.argumentCount = 2;
    return true;
  }
  if (isSimpleCallName(expr, "take")) {
    out.name = "take";
    out.argumentCount = 1;
    return true;
  }
  if (isSimpleCallName(expr, "bind")) {
    out.name = "bind";
    out.argumentCount = 2;
    return true;
  }
  if (isSimpleCallName(expr, "unbind")) {
    out.name = "unbind";
    out.argumentCount = 1;
    return true;
  }
  if (isSimpleCallName(expr, "schedule")) {
    out.name = "schedule";
    out.argumentCount = 2;
    return true;
  }
  return false;
}

bool getBuiltinOperatorName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string name =
      normalizeInternalSoaStorageBuiltinAlias(resolveScopedExprName(expr));
  if (name.find('/') != std::string::npos) {
    const size_t slash = name.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= name.size()) {
      return false;
    }
    name = name.substr(slash + 1);
  }
  if (name == "plus" || name == "minus" || name == "multiply" || name == "divide" ||
      name == "negate" || isBitwiseOperatorName(name)) {
    out = name;
    return true;
  }
  return false;
}

bool getBuiltinComparisonName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string name =
      normalizeInternalSoaStorageBuiltinAlias(resolveScopedExprName(expr));
  if (name.find('/') != std::string::npos) {
    const size_t slash = name.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= name.size()) {
      return false;
    }
    name = name.substr(slash + 1);
  }
  if (name == "greater_than" || name == "less_than" || name == "equal" || name == "not_equal" ||
      name == "greater_equal" || name == "less_equal" || name == "and" || name == "or" || name == "not") {
    out = name;
    return true;
  }
  return false;
}

} // namespace primec::ir_lowerer
