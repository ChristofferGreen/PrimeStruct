#include "access/IrLowererCountAccessClassifiers.h"
#include "core/IrLowererHirExprView.h"

#include <string_view>

#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"

namespace primec::ir_lowerer::count_access_detail {

namespace {

bool hasInferredTypedWrappedKeyValue(const LocalInfo &info, LocalInfo::Kind kind) {
  return (kind == LocalInfo::Kind::Reference || kind == LocalInfo::Kind::Pointer) &&
         info.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         info.keyValueValueKind != LocalInfo::ValueKind::Unknown;
}

bool isVectorTargetImpl(const HirExprView &target, const LocalMap &localsIn);

std::string unrootedSoaCollectionPath(std::string_view folderName) {
  std::string path = soa_paths::collectionPath(folderName);
  if (!path.empty() && path.front() == '/') {
    path.erase(path.begin());
  }
  return path;
}

std::string soaConversionHelperName() {
  return collection_helpers::kToAos;
}

bool getArrayVectorAccessClassifierName(const HirExprView &expr, std::string &accessNameOut) {
  if (getBuiltinArrayAccessName(expr, accessNameOut)) {
    return true;
  }
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || !expr.namespacePrefix().empty() ||
      expr.name().find('/') != std::string::npos || expr.args().size() != 2) {
    return false;
  }
  if (expr.name() != "at" && expr.name() != "at_unsafe") {
    return false;
  }
  accessNameOut = expr.name();
  return true;
}

bool isSoaVectorTargetImpl(const HirExprView &target, const LocalMap &localsIn) {
  auto isWrappedSoaVectorLocal = [&](const HirExprView &candidate, bool fromArgsPack) {
    if (candidate.kind() != HirExprKind::Name) {
      return false;
    }
    auto it = localsIn.find(candidate.name());
    if (it == localsIn.end() || !it->second.isSoaVector) {
      return false;
    }
    const LocalInfo::Kind kind = fromArgsPack ? it->second.argsPackElementKind : it->second.kind;
    return (kind == LocalInfo::Kind::Reference && it->second.referenceToVector) ||
           (kind == LocalInfo::Kind::Pointer && it->second.pointerToVector);
  };
  if (target.kind() == HirExprKind::Name) {
    auto it = localsIn.find(target.name());
    return it != localsIn.end() && it->second.isSoaVector;
  }
  if (target.kind() == HirExprKind::Call) {
    std::string collection;
    if (getBuiltinCollectionName(target, collection) &&
        collection == soa_paths::legacySoaFolder()) {
      return target.templateArgs().size() == 1;
    }
    if (!target.isMethodCall && isSimpleCallName(target, "to_soa") && target.args().size() == 1) {
      return isVectorTargetImpl(target.args().front(), localsIn);
    }
    if (isSimpleCallName(target, "dereference") && target.args().size() == 1) {
      const HirExprView derefTarget = target.args().front();
      if (isWrappedSoaVectorLocal(derefTarget, false)) {
        return true;
      }
      std::string accessName;
      if (getArrayVectorAccessClassifierName(derefTarget, accessName) &&
          derefTarget.args().size() == 2 &&
          isWrappedSoaVectorLocal(derefTarget.args().front(), true)) {
        return true;
      }
    }
  }
  return false;
}

bool isPublicOrCompatibilitySoaToAosCall(const HirExprView &target) {
  const std::string helperName = soaConversionHelperName();
  return isCanonicalCollectionHelperCall(
             target, unrootedSoaCollectionPath(soa_paths::publicSoaFolder()), helperName, 1) ||
         isCanonicalCollectionHelperCall(
             target, unrootedSoaCollectionPath(soa_paths::legacySoaFolder()), helperName, 1);
}

bool isVectorTargetImpl(const HirExprView &target, const LocalMap &localsIn) {
  if (target.kind() == HirExprKind::Name) {
    auto it = localsIn.find(target.name());
    return it != localsIn.end() && !it->second.isSoaVector &&
           (it->second.kind == LocalInfo::Kind::Vector ||
            (it->second.kind == LocalInfo::Kind::Value &&
             isCollectionVectorRecordPath(it->second.structTypeName)) ||
            (it->second.kind == LocalInfo::Kind::Reference && it->second.referenceToVector) ||
            (it->second.kind == LocalInfo::Kind::Pointer && it->second.pointerToVector));
  }
  if (target.kind() == HirExprKind::Call) {
    std::string collection;
    if (getBuiltinCollectionName(target, collection) && collection == "vector") {
      return target.templateArgs().size() == 1;
    }
    if (isPublicOrCompatibilitySoaToAosCall(target)) {
      return isSoaVectorTargetImpl(target.args().front(), localsIn);
    }
  }
  return false;
}

} // namespace

bool isExplicitArrayCountName(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || expr.name().empty()) {
    return false;
  }
  std::string normalized = expr.name();
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return normalized == "array/count";
}

bool isVectorCountTarget(const HirExprView &target, const LocalMap &localsIn) {
  return isVectorTargetImpl(target, localsIn);
}

bool isDereferencedCollectionCountTarget(const HirExprView &,
                                         const HirExprView &target,
                                         const LocalMap &localsIn) {
  if (!(target.kind() == HirExprKind::Call && isSimpleCallName(target, "dereference") &&
        target.args().size() == 1)) {
    return false;
  }

  auto isSupportedDereferenceTarget = [&](const LocalInfo &info, bool fromArgsPack) {
    const LocalInfo::Kind kind = fromArgsPack ? info.argsPackElementKind : info.kind;
    const bool isArrayTarget = (kind == LocalInfo::Kind::Reference && info.referenceToArray) ||
                               (kind == LocalInfo::Kind::Pointer && info.pointerToArray);
    const bool isVectorTarget =
        !info.isSoaVector && ((kind == LocalInfo::Kind::Reference && info.referenceToVector) ||
                              (kind == LocalInfo::Kind::Pointer && info.pointerToVector));
    const bool isSoaVectorTarget =
        info.isSoaVector && ((kind == LocalInfo::Kind::Reference && info.referenceToVector) ||
                             (kind == LocalInfo::Kind::Pointer && info.pointerToVector));
    const bool isBufferTarget = (kind == LocalInfo::Kind::Reference && info.referenceToBuffer) ||
                                (kind == LocalInfo::Kind::Pointer && info.pointerToBuffer);
    const bool isKeyValueTarget = hasInferredTypedWrappedKeyValue(info, kind);
    if (!isArrayTarget && !isVectorTarget && !isSoaVectorTarget && !isBufferTarget &&
        !isKeyValueTarget) {
      return false;
    }
    return true;
  };

  const HirExprView derefTarget = target.args().front();
  if (derefTarget.kind() == HirExprKind::Name) {
    auto it = localsIn.find(derefTarget.name());
    return it != localsIn.end() && isSupportedDereferenceTarget(it->second, false);
  }

  std::string accessName;
  if (derefTarget.kind() == HirExprKind::Call &&
      getArrayVectorAccessClassifierName(derefTarget, accessName) &&
      derefTarget.args().size() == 2 && derefTarget.args().front().kind() == HirExprKind::Name) {
    auto it = localsIn.find(derefTarget.args().front().name());
    return it != localsIn.end() && it->second.isArgsPack &&
           isSupportedDereferenceTarget(it->second, true);
  }

  return false;
}

bool resolveVectorHelperAliasName(const HirExprView &expr, std::string &helperNameOut) {
  return primec::ir_lowerer::resolveVectorHelperAliasName(expr, helperNameOut);
}

bool resolveKeyValueHelperAliasName(const HirExprView &expr, std::string &helperNameOut) {
  (void)expr;
  helperNameOut.clear();
  return false;
}

bool isUnqualifiedCollectionBuiltinName(const HirExprView &expr, const char *name) {
  if (expr.kind() != HirExprKind::Call || name == nullptr || expr.name() != name) {
    return false;
  }
  if (expr.name().find('/') != std::string::npos) {
    return false;
  }
  if (expr.namespacePrefix().empty()) {
    return true;
  }
  // TODO-5247: `expr.namespacePrefix` reflects the *enclosing definition's*
  // namespace context (populated for every call parsed inside any
  // `namespace` block, see ParserExpr.cpp), not whether the user wrote an
  // explicitly-qualified call at this call site. Rejecting unconditionally
  // on a non-empty namespacePrefix misclassified a genuinely bare
  // `count(arrayParam)`/`capacity(arrayParam)` call made from inside a
  // `namespace` block as "qualified", silently falling through to a broken
  // fallback that crashed the VM ("unaligned indirect address in IR")
  // instead of the correct builtin handling.
  //
  // However, a blanket relaxation (accepting any non-empty namespacePrefix)
  // was tried and reverted: it also matched calls like `count(self.field)`
  // - a struct-field-access receiver, not a plain local/parameter - and
  // those rely on a *different*, already-correct code path elsewhere
  // (struct-field-aware count resolution) that this early classification
  // must not shadow; doing so corrupted real stdlib UI/scene output
  // (zeroed-out layout geometry) rather than just failing to build.
  //
  // So: only treat the namespace-context prefix as irrelevant when the
  // receiver is a single, bare `Name` argument (a plain local or
  // parameter, e.g. `count(values)`) - never for a field access, method
  // receiver, or any other expression shape, which must keep going through
  // their own dedicated classification paths unchanged.
  return expr.args().size() == 1 && expr.args().front().kind() == HirExprKind::Name;
}

namespace {

std::optional<std::string_view> internalSoaMetadataLeaf(std::string_view path) {
  if (path.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                              collection_paths::kSoaColumnTypeName),
                 0) != 0 &&
      path.rfind(
          collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, "SoaFieldView"),
          0) != 0) {
    return std::nullopt;
  }
  const size_t slash = path.find_last_of('/');
  std::string_view leaf = slash == std::string_view::npos ? path : path.substr(slash + 1);
  const size_t suffix = leaf.find("__");
  return suffix == std::string_view::npos ? leaf : leaf.substr(0, suffix);
}

} // namespace

bool isInternalSoaMetadataInlineHelper(std::string_view path, std::string_view fieldName) {
  const auto leaf = internalSoaMetadataLeaf(path);
  return leaf.has_value() && *leaf == fieldName;
}

bool isInternalSoaMetadataOwner(std::string_view path) {
  const auto leaf = internalSoaMetadataLeaf(path);
  return leaf.has_value() && (*leaf == "SoaColumn" || *leaf == "SoaFieldView");
}

bool isCollectionVectorConstructor(std::string_view path) {
  std::string_view leaf;
  const std::string vectorModulePrefix =
      collection_paths::modulePrefix(collection_paths::kVectorFolder);
  const std::string experimentalVectorRoot = vectorBackingMemberRoot();
  for (std::string_view prefix :
       {std::string_view(vectorModulePrefix), std::string_view(experimentalVectorRoot)}) {
    if (path.rfind(prefix, 0) == 0) {
      leaf = path.substr(prefix.size());
      break;
    }
  }
  if (leaf.empty()) {
    return false;
  }
  const size_t suffix = leaf.find("__");
  if (suffix != std::string_view::npos) {
    leaf = leaf.substr(0, suffix);
  }
  const std::string newConstructor = std::string(collection_paths::kVectorFolder) + "New";
  for (std::string_view candidate : {collection_paths::kVectorFolder,
                                     std::string_view(newConstructor),
                                     std::string_view("vectorSingle"),
                                     std::string_view("vectorPair"),
                                     std::string_view("vectorTriple"),
                                     std::string_view("vectorQuad"),
                                     std::string_view("vectorQuint"),
                                     std::string_view("vectorSext"),
                                     std::string_view("vectorSept"),
                                     std::string_view("vectorOct")}) {
    if (leaf == candidate) {
      return true;
    }
  }
  return false;
}

} // namespace primec::ir_lowerer::count_access_detail
