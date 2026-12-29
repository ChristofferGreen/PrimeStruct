#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirFacts.h"
#include "primec/support/MathNames.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <string_view>

#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/BuiltinArrayAccessNameClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/BitwiseOperatorNames.h"

namespace primec::ir_lowerer {

const StdlibSurfaceMetadata *keyValueHelperSurfaceMetadata();
const StdlibSurfaceMetadata *keyValueConstructorSurfaceMetadata();

// TODO-5288: shared by every ir_lowerer-stage call site (declared in
// IrLowererHelpers.h) so the guard below lives in exactly one place for
// this stage; the semantics-stage twin (resolveKeyValueHelperMemberNameLocal,
// SemanticsBuiltinPathHelpers.cpp) has a different signature/metadata lookup
// and is tracked separately - see TODO-5293.
bool resolvesKeyValueHelperSurfacePath(std::string_view path) {
  // TODO-4760: a bare, unrooted name (no '/' at all - e.g. plain "at")
  // is not a *path* into the key-value surface, it is just a call name
  // that may collide with one by spelling alone (args-pack positional
  // indexing uses the same "at"/"at_unsafe" names). The sibling
  // semantics-stage implementation
  // (resolveKeyValueHelperMemberNameLocal, SemanticsBuiltinPathHelpers.cpp)
  // already guards this exact case (`if (rawPath.find('/') ==
  // std::string::npos) return false;`); this copy lacked the same guard,
  // which made getBuiltinArrayAccessName wrongly treat any bare "at"-named
  // call as a key-value helper regardless of receiver, blocking positional
  // pack-index lowering for it. See
  // docs/ReceiverTargetResolutionConsolidation.md.
  if (path.find('/') == std::string_view::npos) {
    return false;
  }
  const auto *metadata =
      keyValueHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return false;
  }
  if (!resolveStdlibSurfaceMemberName(*metadata, path).empty()) {
    return true;
  }
  if (!path.empty() && path.front() != '/') {
    const std::string rootedPath = "/" + std::string(path);
    return !resolveStdlibSurfaceMemberName(*metadata, rootedPath).empty();
  }
  return false;
}

namespace {
std::string keyValueConstructorAliasToken() {
  const auto *metadata =
      keyValueConstructorSurfaceMetadata();
  if (metadata == nullptr) {
    return {};
  }
  for (std::string_view alias : metadata->importAliasSpellings) {
    if (!alias.empty() && alias.find('/') == std::string_view::npos) {
      return std::string(alias);
    }
  }
  return {};
}

std::string stripGeneratedSuffix(std::string alias) {
  const size_t suffix = alias.find("__");
  if (suffix != std::string::npos) {
    alias.erase(suffix);
  }
  return alias;
}

std::string resolveScopedExprName(const HirExprView &expr) {
  if (expr.name().find('/') != std::string::npos || expr.namespacePrefix().empty()) {
    return expr.name();
  }
  if (expr.namespacePrefix() == "/") {
    return "/" + expr.name();
  }
  return expr.namespacePrefix() + "/" + expr.name();
}

std::string resolveMathExprName(const HirExprView &expr) {
  return resolveScopedExprName(expr);
}

bool isNamespacedStdlibBuiltinAlias(const std::string &alias) {
  const std::string keyValueAlias = keyValueConstructorAliasToken();
  for (const auto &metadata : stdlibSurfaceRegistry()) {
    if (metadata.domain == StdlibSurfaceDomain::Collections &&
        isStdlibSurfaceMemberName(metadata.id, alias)) {
      return true;
    }
  }
  return alias == "assign" || alias == "if" || alias == "while" || alias == "take" ||
         alias == "borrow" || alias == "init" || alias == "drop" || alias == "increment" ||
         alias == "decrement" || alias == "return" || alias == "then" || alias == "else" ||
         alias == "do" || alias == "block" || alias == "loop" || alias == "for" ||
         alias == "repeat" || alias == "try" || alias == "location" || alias == "dereference" ||
         alias == "move" || alias == "negate" || alias == "plus" || alias == "minus" ||
         isBitwiseOperatorName(alias) || alias == "multiply" || alias == "divide" ||
         alias == "greater_than" || alias == "less_than" || alias == "equal" ||
         alias == "not_equal" || alias == "greater_equal" || alias == "less_equal" ||
         alias == "and" || alias == "or" || alias == "not" || alias == "array" ||
         alias == "vector" || (!keyValueAlias.empty() && alias == keyValueAlias) ||
         alias == "convert" || alias == "clamp" || alias == "min" || alias == "max" ||
         alias == "lerp" || alias == "fma" || alias == "hypot" || alias == "copysign" ||
         alias == "radians" || alias == "degrees" || alias == "sin" || alias == "cos" ||
         alias == "tan" || alias == "atan2" || alias == "asin" || alias == "acos" ||
         alias == "atan" || alias == "sinh" || alias == "cosh" || alias == "tanh" ||
         alias == "asinh" || alias == "acosh" || alias == "atanh" || alias == "exp" ||
         alias == "exp2" || alias == "log" || alias == "log2" || alias == "log10" ||
         alias == "abs" || alias == "sign" || alias == "saturate" || alias == "pow" ||
         alias == "is_nan" || alias == "is_inf" || alias == "is_finite" || alias == "floor" ||
         alias == "ceil" || alias == "round" || alias == "trunc" || alias == "fract" ||
         alias == "sqrt" || alias == "cbrt";
}

bool shouldStripBuiltinPrefix(const std::string &prefix,
                              const std::string &alias) {
  if (prefix == "std/image/" || prefix == "std/ui/") {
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
      "std/collections/ContainerError/",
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
  const std::string experimentalVectorPrefix =
      collection_paths::modulePrefixBare(collection_paths::kExperimentalVectorFolder);
  if (name.rfind(experimentalVectorPrefix, 0) == 0) {
    std::string alias = name.substr(experimentalVectorPrefix.size());
    const size_t slash = alias.find_last_of('/');
    if (slash != std::string::npos) {
      alias = alias.substr(slash + 1);
    }
    alias = stripGeneratedSuffix(std::move(alias));
    return alias;
  }
  return name;
}

bool classifyMathName(const HirExprView &expr,
                      std::string &out,
                      bool allowBare,
                      MathFamily family) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  if (primec::classifyMathName(normalizeInternalSoaStorageBuiltinAlias(resolveMathExprName(expr)),
                               out,
                               {allowBare},
                               family)) {
    return true;
  }
  // A bare call inside a struct or namespace carries that scope as its prefix. When the scope has no
  // definition of that name, the call means the builtin, as it does in a free function.
  if (!expr.namespacePrefix().empty() && expr.name().find('/') == std::string::npos &&
      findHirDefinition(resolveScopedExprName(expr)) == nullptr) {
    return primec::classifyMathName(expr.name(), out, {allowBare}, family);
  }
  return false;
}

} // namespace

bool getBuiltinClampName(const HirExprView &expr, bool allowBare) {
  std::string name;
  return classifyMathName(expr, name, allowBare, MathFamily::Clamp);
}

bool getBuiltinMinMaxName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::MinMax);
}

bool getBuiltinLerpName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Lerp);
}

bool getBuiltinFmaName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Fma);
}

bool getBuiltinHypotName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Hypot);
}

bool getBuiltinCopysignName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Copysign);
}

bool getBuiltinAngleName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Angle);
}

bool getBuiltinTrigName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Trig);
}

bool getBuiltinTrig2Name(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Trig2);
}

bool getBuiltinArcTrigName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::ArcTrig);
}

bool getBuiltinHyperbolicName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Hyperbolic);
}

bool getBuiltinArcHyperbolicName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::ArcHyperbolic);
}

bool getBuiltinExpName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Exp);
}

bool getBuiltinLogName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Log);
}

bool getBuiltinAbsSignName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::AbsSign);
}

bool getBuiltinSaturateName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Saturate);
}

bool getBuiltinPowName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Pow);
}

bool getBuiltinMathPredicateName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Predicate);
}

bool getBuiltinRoundingName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Rounding);
}

bool getBuiltinRootName(const HirExprView &expr, std::string &out, bool allowBare) {
  return classifyMathName(expr, out, allowBare, MathFamily::Root);
}

bool getBuiltinConvertName(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string name =
      normalizeInternalSoaStorageBuiltinAlias(resolveScopedExprName(expr));
  if (!name.empty() && name[0] == '/') {
    name.erase(0, 1);
  }
  if (name.find('/') != std::string::npos) {
    const size_t slash = name.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= name.size()) {
      return false;
    }
    name = name.substr(slash + 1);
  }
  return name == "convert";
}

bool getBuiltinMemoryName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string normalized = resolveScopedExprName(expr);
  if (!normalized.empty() && normalized[0] == '/') {
    normalized.erase(0, 1);
  }
  if (normalized.rfind("std/intrinsics/memory/", 0) != 0) {
    return false;
  }
  normalized = normalized.substr(22);
  if (normalized.find('/') != std::string::npos) {
    return false;
  }
  if (normalized == "alloc" || normalized == "free" || normalized == "realloc" ||
      normalized == "at" || normalized == "at_unsafe" || normalized == "reinterpret" ||
      normalized == "size_of") {
    out = normalized;
    return true;
  }
  return false;
}

bool getBuiltinGpuName(const HirExprView &expr, std::string &out) {
  if (expr.name().empty()) {
    return false;
  }
  std::string normalized = resolveScopedExprName(expr);
  if (!normalized.empty() && normalized[0] == '/') {
    normalized.erase(0, 1);
  }
  if (normalized.rfind("std/gpu/", 0) != 0) {
    return false;
  }
  normalized = normalized.substr(8);
  if (normalized.find('/') != std::string::npos) {
    return false;
  }
  if (normalized == "global_id_x" || normalized == "global_id_y" || normalized == "global_id_z") {
    out = normalized;
    return true;
  }
  return false;
}

namespace {

// TODO-5293 Step (7) (docs/ReceiverTargetResolutionConsolidation.md):
// production key-value-helper lookup callback for the shared
// primec::BuiltinArrayAccessNameClassifier composition below. Reproduces
// ir_lowerer's real branch-5 shape (resolvesKeyValueHelperSurfacePath as an
// unconditional rejection, never an acceptance - see the header's design
// notes) - previously used only by the now-retired diff-audit harness
// (TODO-5293 Step (5)), now the real production delegate.
primec::BuiltinArrayAccessAliasResult irLowererKeyValueLookup(std::string_view scopedName) {
  if (resolvesKeyValueHelperSurfacePath(scopedName)) {
    return primec::BuiltinArrayAccessAliasResult{primec::BuiltinArrayAccessAliasOutcome::kReject, {}};
  }
  return {};
}

}  // namespace

// TODO-5293 Step (7): migrated onto the shared
// primec::BuiltinArrayAccessNameClassifier module
// (classifyBuiltinArrayAccessNameForIrLowerer) after 7 rounds of
// characterization, unit-testing, and dynamic zero-divergence proof
// against real 3-suite test traffic via the (now-retired)
// PRIMESTRUCT_RECEIVER_TARGET_DIFF_AUDIT harness (Step (5)). This
// function's own inline logic previously duplicated the classifier's
// `classifyBuiltinArrayAccessNameForIrLowerer` composition bit-for-bit
// (branches 3/4's receiver-base/SOA-column disambiguation included); the
// two are no longer separately maintained. Branch 1's `Expr::Kind::Call`
// gate is deliberately kept here rather than inside the shared module (see
// the header's design notes - the module operates on strings, not `Expr`).
bool getBuiltinArrayAccessName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string scopedName = resolveScopedExprName(expr);
  if (!scopedName.empty() && scopedName[0] == '/') {
    scopedName.erase(0, 1);
  }
  std::string rawName = expr.name();
  if (!rawName.empty() && rawName[0] == '/') {
    rawName.erase(0, 1);
  }
  auto unrootedStdlibVectorHelperPath = [](std::string_view helperName) {
    std::string path = stdlibSurfaceCanonicalHelperPath(
        StdlibSurfaceId::CollectionsManifestSurface0, helperName);
    if (!path.empty() && path.front() == '/') {
      path.erase(path.begin());
    }
    return path;
  };
  auto resolveInternalSoaStorageFallbackAlias =
      [](const std::string &name) -> std::optional<std::string> {
    return normalizeInternalSoaStorageBuiltinAlias(name);
  };
  return primec::classifyBuiltinArrayAccessNameForIrLowerer(
      scopedName,
      rawName,
      stdCollectionsRoot(false) + "/",
      collectionMemberRoot("vector", false),
      collection_paths::modulePrefixBare(collection_paths::kExperimentalVectorFolder),
      collection_paths::modulePrefixBare(collection_paths::kVectorFolder),
      collection_paths::modulePrefixBare(collection_paths::kInternalSoaStorageFolder),
      unrootedStdlibVectorHelperPath("at"),
      unrootedStdlibVectorHelperPath("at_unsafe"),
      irLowererKeyValueLookup,
      resolveInternalSoaStorageFallbackAlias,
      out);
}

bool getBuiltinPointerName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string scopedName = resolveScopedExprName(expr);
  if (!scopedName.empty() && scopedName[0] == '/') {
    scopedName.erase(0, 1);
  }
  std::string rawName = expr.name();
  if (!rawName.empty() && rawName[0] == '/') {
    rawName.erase(0, 1);
  }
  const std::string helperName =
      normalizeInternalSoaStorageBuiltinAlias(scopedName);
  if (helperName != scopedName) {
    if (helperName == "dereference" || helperName == "location") {
      out = helperName;
      return true;
    }
    return false;
  }
  if (rawName.find('/') != std::string::npos) {
    return false;
  }
  if (rawName == "dereference" || rawName == "location") {
    out = rawName;
    return true;
  }
  return false;
}

bool getBuiltinCollectionName(const HirExprView &expr, std::string &out) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string scopedName = resolveScopedExprName(expr);
  if (!scopedName.empty() && scopedName[0] == '/') {
    scopedName.erase(scopedName.begin());
  }
  std::string rawName = expr.name();
  if (!rawName.empty() && rawName[0] == '/') {
    rawName.erase(rawName.begin());
  }
  if (scopedName.rfind(collectionMemberRoot("vector", false), 0) == 0) {
    std::string alias = scopedName.substr(collectionMemberRoot("vector", false).size());
    const size_t generatedSuffix = alias.find("__");
    if (generatedSuffix != std::string::npos) {
      alias.erase(generatedSuffix);
    }
    if (alias == "vector" || alias == "array") {
      out = alias;
      return true;
    }
    return false;
  }
  if (scopedName.rfind(collection_paths::modulePrefixBare(collection_paths::kInternalSoaStorageFolder), 0) == 0) {
    std::string alias = normalizeInternalSoaStorageBuiltinAlias(scopedName);
    if (alias == "array" || alias == "soa") {
      out = alias;
      return true;
    }
    return false;
  }
  if (scopedName.rfind(collection_paths::modulePrefixBare(collection_paths::kSoaFolder), 0) == 0) {
    std::string alias = normalizeInternalSoaStorageBuiltinAlias(scopedName);
    if (alias == "soa") {
      out = alias;
      return true;
    }
  }
  if (rawName.find('/') != std::string::npos) {
    return false;
  }
  const std::string keyValueAlias = keyValueConstructorAliasToken();
  if (rawName == "array" || rawName == "vector" ||
      (!keyValueAlias.empty() && rawName == keyValueAlias) ||
      rawName == "soa") {
    out = rawName;
    return true;
  }
  return false;
}

bool getExperimentalVectorConstructorElementTypeAlias(const HirExprView &expr, std::string &out) {
  out.clear();
  if (expr.kind() != HirExprKind::Call || expr.name().empty() || expr.isMethodCall ||
      !expr.templateArgs().empty()) {
    return false;
  }
  std::string scopedName = resolveScopedExprName(expr);
  return getExperimentalVectorConstructorElementTypeAliasFromPath(scopedName,
                                                                  out);
}

bool getExperimentalVectorConstructorElementTypeAliasFromPath(
    std::string path,
    std::string &out) {
  out.clear();
  if (!path.empty() && path.front() == '/') {
    path.erase(path.begin());
  }
  const std::string prefix =
      collection_paths::modulePrefixBare(collection_paths::kExperimentalVectorFolder);
  if (path.rfind(prefix, 0) != 0) {
    return false;
  }
  std::string alias = path.substr(prefix.size());
  if (alias.empty() || alias.find('/') != std::string::npos ||
      alias.find("__") != std::string::npos) {
    return false;
  }
  const std::array<std::string, 33> reservedVectorAliases = {{
      "Vector",
      "vector",
      collectionWrapperAlias("vector", "New"),
      collectionWrapperAlias("vector", "Single"),
      collectionWrapperAlias("vector", "Pair"),
      collectionWrapperAlias("vector", "Triple"),
      collectionWrapperAlias("vector", "Quad"),
      collectionWrapperAlias("vector", "Quint"),
      collectionWrapperAlias("vector", "Sext"),
      collectionWrapperAlias("vector", "Sept"),
      collectionWrapperAlias("vector", "Oct"),
      collectionWrapperAlias("vector", "Alloc"),
      collectionWrapperAlias("vector", "SlotUnsafe"),
      collectionWrapperAlias("vector", "DataPtr"),
      collectionWrapperAlias("vector", "InitSlot"),
      collectionWrapperAlias("vector", "DropSlot"),
      collectionWrapperAlias("vector", "TakeSlot"),
      collectionWrapperAlias("vector", "BorrowSlot"),
      collectionWrapperAlias("vector", "DropRange"),
      collectionWrapperAlias("vector", "MovePrefixToBuffer"),
      collectionWrapperAlias("vector", "CheckShape"),
      collectionWrapperAlias("vector", "CheckIndex"),
      collectionWrapperAlias("vector", "ReserveInternal"),
      collectionWrapperAlias("vector", "Count"),
      collectionWrapperAlias("vector", "Capacity"),
      collectionWrapperAlias("vector", "Push"),
      collectionWrapperAlias("vector", "Pop"),
      collectionWrapperAlias("vector", "Reserve"),
      collectionWrapperAlias("vector", "Clear"),
      collectionWrapperAlias("vector", "RemoveAt"),
      collectionWrapperAlias("vector", "RemoveSwap"),
      collectionWrapperAlias("vector", "At"),
      collectionWrapperAlias("vector", "AtUnsafe"),
  }};
  if (std::find(reservedVectorAliases.begin(), reservedVectorAliases.end(), alias) !=
      reservedVectorAliases.end()) {
    return false;
  }
  const char *const reservedAliases[] = {
      "and",
      "array",
      "assign",
      "at",
      "count",
      "do",
      "else",
      "equal",
      "greater_than",
      "if",
      "increment",
      "less_than",
      "not",
      "not_equal",
      "or",
      "plus",
      "return",
      "then",
      "while",
  };
  for (const char *reserved : reservedAliases) {
    if (alias == reserved) {
      return false;
    }
  }
  out = std::move(alias);
  return true;
}

} // namespace primec::ir_lowerer
