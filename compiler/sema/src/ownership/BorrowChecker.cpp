#include "ownership/BorrowChecker.h"

#include "helpers/SemanticsHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <cctype>

namespace primec::semantics {
namespace {

bool lambdaCaptureUsesName(const std::vector<std::string> &captures, const std::string &name) {
  for (const auto &capture : captures) {
    std::string token;
    std::vector<std::string> tokens;
    for (char c : capture) {
      if (std::isspace(static_cast<unsigned char>(c)) != 0) {
        if (!token.empty()) {
          tokens.push_back(token);
          token.clear();
        }
        continue;
      }
      token.push_back(c);
    }
    if (!token.empty()) {
      tokens.push_back(token);
    }
    if ((tokens.size() == 1 && tokens.front() == name) ||
        (tokens.size() == 2 && tokens.back() == name)) {
      return true;
    }
  }
  return false;
}

bool exprUsesNameImpl(const Expr &expr,
                      const std::string &name,
                      bool respectWriteTargets,
                      bool inWriteTarget,
                      const Expr *excludedExpr) {
  if (name.empty() || &expr == excludedExpr) {
    return false;
  }
  if (expr.kind() == Expr::Kind::Name && expr.name() == name) {
    return !respectWriteTargets || !inWriteTarget;
  }
  if (expr.isLambda) {
    if ((!respectWriteTargets || !inWriteTarget) &&
        lambdaCaptureUsesName(expr.lambdaCaptures(), name)) {
      return true;
    }
    for (const auto &param : expr.args()) {
      for (const auto &defaultArg : param.args()) {
        if (exprUsesNameImpl(defaultArg, name, respectWriteTargets, false, excludedExpr)) {
          return true;
        }
      }
    }
    for (const auto &bodyExpr : expr.bodyArguments()) {
      if (exprUsesNameImpl(bodyExpr, name, respectWriteTargets, false, excludedExpr)) {
        return true;
      }
      if (bodyExpr.isBinding && bodyExpr.name() == name) {
        break;
      }
    }
    return false;
  }
  if (respectWriteTargets && !expr.args().empty()) {
    std::string mutateName;
    if (isAssignCall(expr) || getBuiltinMutationName(expr, mutateName)) {
      if (exprUsesNameImpl(expr.args().front(), name, true, true, excludedExpr)) {
        return true;
      }
      for (size_t i = 1; i < expr.args().size(); ++i) {
        if (exprUsesNameImpl(expr.args()[i], name, true, false, excludedExpr)) {
          return true;
        }
      }
      for (const auto &bodyExpr : expr.bodyArguments()) {
        if (exprUsesNameImpl(bodyExpr, name, true, false, excludedExpr)) {
          return true;
        }
      }
      return false;
    }
  }
  for (const auto &arg : expr.args()) {
    if (exprUsesNameImpl(arg, name, respectWriteTargets, false, excludedExpr)) {
      return true;
    }
  }
  for (const auto &bodyExpr : expr.bodyArguments()) {
    if (exprUsesNameImpl(bodyExpr, name, respectWriteTargets, false, excludedExpr)) {
      return true;
    }
    // A binding of the same name inside this body shadows the outer one for the rest of the body.
    if (bodyExpr.isBinding && bodyExpr.name() == name) {
      break;
    }
  }
  return false;
}

bool templateArgsContainTypeName(const std::vector<std::string> *templateArgs,
                                 const std::string &typeName) {
  if (templateArgs == nullptr) {
    return false;
  }
  const std::string normalized = normalizeBindingTypeName(typeName);
  for (const auto &candidate : *templateArgs) {
    if (normalizeBindingTypeName(candidate) == normalized) {
      return true;
    }
  }
  return false;
}

std::string bindingTypeTextLocal(const BindingInfo &binding) {
  if (binding.typeTemplateArg.empty()) {
    return binding.typeName;
  }
  return binding.typeName + "<" + binding.typeTemplateArg + ">";
}

bool rangesUseName(const std::vector<BorrowLivenessRange> &ranges,
                   const std::string &name,
                   bool respectWriteTargets) {
  for (const BorrowLivenessRange &range : ranges) {
    if (range.statements == nullptr) {
      continue;
    }
    const std::vector<Expr> &candidates = *range.statements;
    const size_t startIndex = std::min(range.startIndex, candidates.size());
    for (size_t index = startIndex; index < candidates.size(); ++index) {
      if (exprUsesNameImpl(candidates[index], name, respectWriteTargets, false, nullptr)) {
        return true;
      }
    }
  }
  return false;
}

} // namespace

BorrowChecker::BorrowChecker(BorrowCheckerHost host) : host_(std::move(host)) {
}

bool BorrowChecker::isBorrowTrackedBindingType(const BindingInfo &binding) {
  return binding.typeName == "Reference" || isSoaFieldViewTypePath(binding.typeName) ||
         (binding.typeName == "auto" && !binding.referenceRoot.empty()) || binding.isContainerView;
}

std::string BorrowChecker::referenceRootForBorrowBinding(const std::string &bindingName,
                                                         const BindingInfo &binding) {
  if (!isBorrowTrackedBindingType(binding)) {
    return "";
  }
  if (!binding.referenceRoot.empty()) {
    return binding.referenceRoot;
  }
  return bindingName;
}

const Expr *BorrowChecker::containerPlaceRoot(const Expr &place) {
  // `dereference(r)` is the place `r` refers to, so a view or mutator of it is rooted at `r`.
  const Expr *root = &place;
  while (root->kind() == Expr::Kind::Call &&
         ((root->isFieldAccess && root->args().size() == 1) ||
          (!root->isFieldAccess && root->args().size() == 1 &&
           isSimpleCallName(*root, "dereference")) ||
          (!root->isFieldAccess && root->args().size() == 2 &&
           (isSimpleCallName(*root, "at") || isSimpleCallName(*root, "at_unsafe"))))) {
    root = &root->args().front();
  }
  return root;
}

void BorrowChecker::forgetMovedBinding(const std::string &name, BorrowCheckerState &state) {
  forgetMovedBindingInState(name, state);
}

void BorrowChecker::resetTransientState(BorrowCheckerState &state) {
  state.currentBorrowStatement = nullptr;
  state.moveArgumentSites.clear();
  state.tailLivenessRanges.clear();
}

bool BorrowChecker::exprUsesName(const Expr &expr, const std::string &name) const {
  return exprUsesNameImpl(expr, name, false, false, nullptr);
}

bool BorrowChecker::statementsUseNameFrom(const std::vector<Expr> &statements,
                                          size_t startIndex,
                                          const std::string &name) const {
  for (size_t index = startIndex; index < statements.size(); ++index) {
    if (exprUsesName(statements[index], name)) {
      return true;
    }
  }
  return false;
}

void BorrowChecker::expireReferenceBorrowsForRanges(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::vector<BorrowLivenessRange> &ranges,
    BorrowCheckerState &state) const {
  auto pointerAliasUsesReferenceRoot = [&](const std::string &referenceRoot) -> bool {
    if (referenceRoot.empty()) {
      return false;
    }
    auto pointerUsesRoot = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
      if (binding.typeName != "Pointer" || binding.referenceRoot != referenceRoot) {
        return false;
      }
      return rangesUseName(ranges, bindingName, true);
    };
    for (const auto &param : params) {
      if (pointerUsesRoot(param.name, param.binding)) {
        return true;
      }
    }
    for (const auto &entry : locals) {
      if (pointerUsesRoot(entry.first, entry.second)) {
        return true;
      }
    }
    return false;
  };
  auto updateName = [&](const std::string &bindingName, const BindingInfo &binding) {
    // A pointer rooted at a binding is a borrow of it until the pointer's last use (a move of the root checks it).
    if (binding.typeName == "Pointer" && !binding.referenceRoot.empty()) {
      if (rangesUseName(ranges, bindingName, false)) {
        state.endedReferenceBorrows.erase(bindingName);
      } else {
        state.endedReferenceBorrows.insert(bindingName);
      }
      return;
    }
    const std::string referenceRoot = referenceRootForBorrowBinding(bindingName, binding);
    if (referenceRoot.empty()) {
      return;
    }
    if (rangesUseName(ranges, bindingName, false) || pointerAliasUsesReferenceRoot(referenceRoot)) {
      state.endedReferenceBorrows.erase(bindingName);
      return;
    }
    state.endedReferenceBorrows.insert(bindingName);
  };
  for (const auto &param : params) {
    updateName(param.name, param.binding);
  }
  for (const auto &entry : locals) {
    updateName(entry.first, entry.second);
  }
}

void BorrowChecker::expireReferenceBorrowsForRemainder(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::vector<Expr> &statements,
    size_t nextIndex,
    BorrowCheckerState &state) const {
  const std::vector<BorrowLivenessRange> ranges = {
      BorrowLivenessRange{&statements, nextIndex},
  };
  expireReferenceBorrowsForRanges(params, locals, ranges, state);
}

bool BorrowChecker::hasActiveBorrowAfterCurrentPointerWrite(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &writeExpr,
    const std::string &rootName,
    const std::string &ignoreBorrowName,
    const BorrowReadContext &ctx) const {
  if (ctx.definitionIsUnsafe || rootName.empty() || ignoreBorrowName.empty()) {
    return true;
  }
  const BindingInfo *ignoredBinding = findParamBinding(params, ignoreBorrowName);
  if (ignoredBinding == nullptr) {
    if (const auto it = locals.find(ignoreBorrowName); it != locals.end()) {
      ignoredBinding = &it->second;
    }
  }
  if (ignoredBinding == nullptr ||
      normalizeBindingTypeName(ignoredBinding->typeName) != "Pointer") {
    return true;
  }
  const Expr *currentStatement = ctx.state.currentBorrowStatement;
  const auto &tailRanges = ctx.state.tailLivenessRanges;
  auto isBorrowToRoot = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
    if (bindingName == rootName || bindingName == ignoreBorrowName ||
        ctx.state.endedReferenceBorrows.count(bindingName) > 0) {
      return false;
    }
    std::string borrowRoot = referenceRootForBorrowBinding(bindingName, binding);
    if (binding.isContainerView && !borrowRoot.empty() && borrowRoot != rootName) {
      if (const auto aliasIt = locals.find(borrowRoot);
          aliasIt != locals.end() && !aliasIt->second.isContainerView &&
          aliasIt->second.referenceRoot == rootName &&
          normalizeBindingTypeName(aliasIt->second.typeName) == "Reference") {
        borrowRoot = rootName;
      }
    }
    return borrowRoot == rootName;
  };
  auto checkBorrow = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
    if (binding.typeName == "Pointer" && binding.referenceRoot == rootName) {
      const Expr *excluded = (bindingName == ignoreBorrowName) ? &writeExpr : nullptr;
      if (rangesUseName(tailRanges, bindingName, true)) {
        return true;
      }
      return currentStatement != nullptr &&
             exprUsesNameImpl(*currentStatement, bindingName, true, false, excluded);
    }
    if (!isBorrowToRoot(bindingName, binding)) {
      return false;
    }
    if (rangesUseName(tailRanges, bindingName, false)) {
      return true;
    }
    return currentStatement != nullptr &&
           exprUsesNameImpl(*currentStatement, bindingName, false, false, nullptr);
  };
  for (const auto &param : params) {
    if (checkBorrow(param.name, param.binding)) {
      return true;
    }
  }
  for (const auto &entry : locals) {
    if (checkBorrow(entry.first, entry.second)) {
      return true;
    }
  }
  return false;
}

std::string
BorrowChecker::activeBorrowSinkOf(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const std::string &name,
                                  const std::string &ignoreBorrowName,
                                  bool includePointers,
                                  const BorrowReadContext &ctx) const {
  if (ctx.definitionIsUnsafe) {
    return {};
  }
  std::string sink;
  auto considerBorrow = [&](const std::string &borrowName, const BindingInfo &binding) {
    if (borrowName == name || (!ignoreBorrowName.empty() && borrowName == ignoreBorrowName) ||
        ctx.state.endedReferenceBorrows.count(borrowName) > 0) {
      return;
    }
    std::string root = referenceRootForBorrowBinding(borrowName, binding);
    if (root.empty() && includePointers && binding.typeName == "Pointer") {
      root = binding.referenceRoot;
    }
    // A view of `dereference(r)` is rooted at the `Reference` local `r`, which aliases `name` when it was made from it
    // (`[Reference<vector<i32>>] r{location(v)}`): the view reads `name`'s storage even after `r`'s last use.
    if (binding.isContainerView && !root.empty() && root != name) {
      if (const auto aliasIt = locals.find(root);
          aliasIt != locals.end() && !aliasIt->second.isContainerView &&
          aliasIt->second.referenceRoot == name &&
          normalizeBindingTypeName(aliasIt->second.typeName) == "Reference") {
        root = name;
      }
    }
    // Several borrows can hold the root: report the smallest name so the diagnostic is stable.
    if (root == name && (sink.empty() || borrowName < sink)) {
      sink = borrowName;
    }
  };
  for (const auto &param : params) {
    considerBorrow(param.name, param.binding);
  }
  for (const auto &entry : locals) {
    considerBorrow(entry.first, entry.second);
  }
  return sink;
}

bool BorrowChecker::hasBorrowConflictForRoot(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::string &borrowRoot,
    bool requestMutable,
    const BorrowReadContext &ctx,
    std::string *conflictingBorrowOut) const {
  if (borrowRoot.empty() || ctx.definitionIsUnsafe) {
    return false;
  }
  bool sawMutableBorrow = false;
  bool sawImmutableBorrow = false;
  std::string mutableName;
  std::string immutableName;
  auto observeBorrow = [&](const std::string &bindingName, const BindingInfo &binding) {
    if (ctx.state.endedReferenceBorrows.count(bindingName) > 0) {
      return;
    }
    const std::string root = referenceRootForBorrowBinding(bindingName, binding);
    // `p` and `p.x` overlap; `p.x` and `p.y` do not.
    // A reference that is its own root (a `Reference` parameter, `this`) borrows a place the caller owns, not a
    // field path of itself: only an exact match counts for it.
    const bool overlaps = root == bindingName ? root == borrowRoot : placesOverlap(root, borrowRoot);
    if (root.empty() || !overlaps) {
      return;
    }
    std::string &name = binding.isMutable ? mutableName : immutableName;
    if (name.empty() || bindingName < name) {
      name = bindingName;
    }
    if (binding.isMutable) {
      sawMutableBorrow = true;
    } else {
      sawImmutableBorrow = true;
    }
  };
  for (const auto &param : params) {
    observeBorrow(param.name, param.binding);
  }
  for (const auto &entry : locals) {
    observeBorrow(entry.first, entry.second);
  }
  const bool conflict = requestMutable ? (sawMutableBorrow || sawImmutableBorrow) : sawMutableBorrow;
  if (conflict && conflictingBorrowOut != nullptr) {
    *conflictingBorrowOut = !mutableName.empty() ? mutableName : immutableName;
  }
  return conflict;
}

bool BorrowChecker::placesOverlap(const std::string &left, const std::string &right) {
  if (left.empty() || right.empty()) {
    return false;
  }
  auto inside = [](const std::string &outer, const std::string &inner) {
    return inner.size() > outer.size() && inner.compare(0, outer.size(), outer) == 0 &&
           inner[outer.size()] == '.';
  };
  return left == right || inside(left, right) || inside(right, left);
}

bool BorrowChecker::placePathOf(const Expr &expr, std::string &pathOut) {
  if (expr.kind() == Expr::Kind::Name) {
    pathOut = expr.name();
    return !pathOut.empty();
  }
  if (expr.kind() == Expr::Kind::Call && expr.isFieldAccess && expr.args().size() == 1) {
    std::string receiverPath;
    if (!placePathOf(expr.args().front(), receiverPath)) {
      return false;
    }
    pathOut = receiverPath + "." + expr.name();
    return true;
  }
  return false;
}

std::string BorrowChecker::liveMutableReferenceOverlapping(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::string &place,
    const BorrowReadContext &ctx) const {
  if (place.empty() || ctx.definitionIsUnsafe) {
    return {};
  }
  std::string sink;
  auto consider = [&](const std::string &name, const BindingInfo &binding) {
    if (!binding.isMutable || binding.isUnsafeReference || binding.referenceRoot.empty() ||
        binding.referenceRoot == name ||
        normalizeBindingTypeName(binding.typeName) != "Reference" ||
        ctx.state.endedReferenceBorrows.count(name) > 0 ||
        !placesOverlap(binding.referenceRoot, place)) {
      return;
    }
    if (sink.empty() || name < sink) {
      sink = name;
    }
  };
  for (const auto &param : params) {
    consider(param.name, param.binding);
  }
  for (const auto &entry : locals) {
    consider(entry.first, entry.second);
  }
  return sink;
}

bool BorrowChecker::hasActiveBorrowForRoot(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const std::string &borrowRoot,
    const std::string &ignoreBorrowName,
    const BorrowReadContext &ctx) const {
  if (borrowRoot.empty() || ctx.definitionIsUnsafe) {
    return false;
  }
  auto hasBorrowFrom = [&](const std::string &bindingName, const BindingInfo &binding) -> bool {
    if (!ignoreBorrowName.empty() && bindingName == ignoreBorrowName) {
      return false;
    }
    if (ctx.state.endedReferenceBorrows.count(bindingName) > 0) {
      return false;
    }
    const std::string root = referenceRootForBorrowBinding(bindingName, binding);
    return !root.empty() && root == borrowRoot;
  };
  for (const auto &param : params) {
    if (hasBorrowFrom(param.name, param.binding)) {
      return true;
    }
  }
  for (const auto &entry : locals) {
    if (hasBorrowFrom(entry.first, entry.second)) {
      return true;
    }
  }
  return false;
}

bool BorrowChecker::isOwningBorrowedParameter(const std::vector<ParameterInfo> &params,
                                              const Expr &expr,
                                              const std::string &namespacePrefix,
                                              const BorrowReadContext &ctx) const {
  if (expr.kind() != Expr::Kind::Name || expr.name() == "this" || ctx.definitionIsUnsafe) {
    return false;
  }
  const BindingInfo *paramBinding = findParamBinding(params, expr.name());
  if (paramBinding == nullptr || paramBinding->isCopy || paramBinding->isMove) {
    return false;
  }
  return bindingOwnsResources(*paramBinding, namespacePrefix, ctx.definitionPath);
}

PickPayloadOwner
BorrowChecker::pickPayloadOwner(const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &subject,
                                const BindingInfo &payloadBinding,
                                const std::string &namespacePrefix,
                                const BorrowReadContext &ctx) const {
  if (ctx.definitionIsUnsafe || payloadBinding.typeName == "vector") {
    return PickPayloadOwner::Untracked;
  }
  if (!bindingOwnsResources(payloadBinding, namespacePrefix, ctx.definitionPath)) {
    return PickPayloadOwner::Untracked;
  }
  if (subject.kind() == Expr::Kind::Name) {
    if (subject.name() == "this" || ctx.state.lentPickPayloadBinders.count(subject.name()) > 0) {
      return PickPayloadOwner::Lent;
    }
    if (const BindingInfo *paramBinding = findParamBinding(params, subject.name())) {
      return paramBinding->isCopy || paramBinding->isMove ? PickPayloadOwner::Binding
                                                          : PickPayloadOwner::Lent;
    }
    const auto localIt = locals.find(subject.name());
    if (localIt == locals.end()) {
      return PickPayloadOwner::Untracked;
    }
    return localIt->second.typeName == "Reference" || localIt->second.typeName == "Pointer"
               ? PickPayloadOwner::Lent
               : PickPayloadOwner::Binding;
  }
  if (subject.kind() == Expr::Kind::Call &&
      (subject.isFieldAccess || isSimpleCallName(subject, "at") ||
       isSimpleCallName(subject, "at_unsafe") || isSimpleCallName(subject, "dereference"))) {
    return PickPayloadOwner::Lent;
  }
  return PickPayloadOwner::Untracked;
}

void BorrowChecker::markContainerViewBinding(const std::vector<ParameterInfo> &params,
                                             std::unordered_map<std::string, BindingInfo> &locals,
                                             const Expr &bindingStmt,
                                             std::string_view definitionPath) const {
  if (!bindingStmt.isBinding || bindingStmt.args().size() != 1) {
    return;
  }
  auto bindingIt = locals.find(bindingStmt.name());
  if (bindingIt == locals.end()) {
    return;
  }
  BindingInfo &binding = bindingIt->second;
  if (binding.isMutable || !binding.referenceRoot.empty()) {
    return;
  }
  // Collection types (declared `collection_type` / `key_value_type`) bound from a place share the
  // place's storage.
  std::string namespacePrefix;
  if (const auto defIt = host_.defMap.find(std::string(definitionPath));
      defIt != host_.defMap.end() && defIt->second != nullptr) {
    namespacePrefix = defIt->second->namespacePrefix;
  }
  const std::string typeName = normalizeBindingTypeName(binding.typeName);
  const auto family = collection_helpers::parseCollectionFamily("/" + typeName);
  const bool isBuiltinCollection = family == collection_helpers::CollectionFamily::Vector ||
                                   family == collection_helpers::CollectionFamily::Map ||
                                   family == collection_helpers::CollectionFamily::Soa;
  const std::string structPath =
      resolveStructTypePath(typeName, namespacePrefix, host_.structNames);
  const auto structIt = host_.defMap.find(structPath);
  const bool isCollectionStruct = structIt != host_.defMap.end() && structIt->second != nullptr &&
                                  std::any_of(structIt->second->transforms.begin(),
                                              structIt->second->transforms.end(),
                                              [](const Transform &transform) {
                                                return transform.name == "collection_type" ||
                                                       transform.name == "key_value_type";
                                              });
  if (!isBuiltinCollection && !isCollectionStruct) {
    return;
  }
  // A view of a field or an element (`g.rows`, `a[i]`, `g.rows[i]`) borrows the root binding: an
  // element view reads the container's buffer, which a push may move.
  const Expr *source = containerPlaceRoot(bindingStmt.args().front());
  if (source->kind() != Expr::Kind::Name) {
    return;
  }
  const BindingInfo *sourceBinding = findParamBinding(params, source->name());
  if (sourceBinding == nullptr) {
    const auto sourceIt = locals.find(source->name());
    if (sourceIt == locals.end()) {
      return;
    }
    sourceBinding = &sourceIt->second;
  }
  binding.isContainerView = true;
  binding.referenceRoot = sourceBinding->isContainerView && !sourceBinding->referenceRoot.empty()
                              ? sourceBinding->referenceRoot
                              : source->name();
}

std::string
BorrowChecker::liveContainerViewOf(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const std::string &rootName,
                                   const BorrowReadContext &ctx) const {
  (void)params;
  if (rootName.empty() || ctx.definitionIsUnsafe) {
    return {};
  }
  // A view of `dereference(r)` is rooted at the `Reference` local `r`; `r` aliases the place it was made from
  // (`[Reference<vector<i32>>] r{location(v)}`), so the view also reads `rootName`'s storage when `r` aliases it.
  std::unordered_set<std::string> aliasNames;
  for (const auto &[name, binding] : locals) {
    if (!binding.isContainerView && !binding.referenceRoot.empty() &&
        binding.referenceRoot == rootName &&
        normalizeBindingTypeName(binding.typeName) == "Reference") {
      aliasNames.insert(name);
    }
  }
  std::string viewName;
  for (const auto &[name, binding] : locals) {
    if ((binding.isContainerView || binding.isElementReference) &&
        (binding.referenceRoot == rootName || aliasNames.count(binding.referenceRoot) > 0) &&
        ctx.state.endedReferenceBorrows.count(name) == 0 && (viewName.empty() || name < viewName)) {
      viewName = name;
    }
  }
  return viewName;
}

bool BorrowChecker::bindingOwnsResources(const BindingInfo &binding,
                                         const std::string &namespacePrefix,
                                         std::string_view definitionPath) const {
  const std::vector<std::string> *definitionTemplateArgs = nullptr;
  std::string definitionNamespacePrefix = namespacePrefix;
  if (const auto defIt = host_.defMap.find(std::string(definitionPath));
      defIt != host_.defMap.end() && defIt->second != nullptr) {
    definitionTemplateArgs = &defIt->second->templateArgs;
    if (definitionNamespacePrefix.empty()) {
      definitionNamespacePrefix = defIt->second->namespacePrefix;
    }
  }
  // A type owns resources when it is a container, defines `Destroy`, or holds such a type; values
  // of other types (scalars, strings, pointers, references, plain structs) copy safely.
  std::unordered_set<std::string> visitingStructs;
  std::function<bool(const std::string &, const std::string &, const std::vector<std::string> *)>
      ownsResources = [&](const std::string &typeName,
                          const std::string &typeNamespace,
                          const std::vector<std::string> *templateArgs) -> bool {
    if (templateArgsContainTypeName(templateArgs, typeName)) {
      return false;
    }
    const std::string normalizedType = normalizeBindingTypeName(typeName);
    std::string base = normalizedType;
    std::string argText;
    if (splitTemplateTypeName(normalizedType, base, argText)) {
      base = normalizeBindingTypeName(base);
      if (base == "Pointer" || base == "Reference") {
        return false;
      }
      if (base == "vector" || base == "map" || base == "soa" || base == "uninitialized" ||
          base == "Buffer") {
        return true;
      }
      if (base == "array") {
        std::vector<std::string> args;
        return splitTopLevelTemplateArgs(argText, args) && args.size() == 1 &&
               ownsResources(args.front(), typeNamespace, templateArgs);
      }
    }
    // A sum owns what its payloads own.
    if (const Definition *sumDef =
            host_.resolveSumDefinitionForTypeText(normalizedType, typeNamespace)) {
      if (!visitingStructs.insert(sumDef->fullPath).second) {
        return false;
      }
      for (const SumVariant &variant : sumDef->sumVariants) {
        if (!variant.hasPayload) {
          continue;
        }
        std::string payloadText = variant.payloadType;
        if (!variant.payloadTemplateArgs.empty()) {
          payloadText += "<" + joinTemplateArgs(variant.payloadTemplateArgs) + ">";
        }
        if (ownsResources(payloadText, sumDef->namespacePrefix, &sumDef->templateArgs)) {
          return true;
        }
      }
      return false;
    }
    std::string structPath = resolveStructTypePath(base, typeNamespace, host_.structNames);
    // A name the file imports (`String` of `import /std/text/*`) is a struct too.
    if (structPath.empty()) {
      if (const auto importIt = host_.importAliases.find(base);
          importIt != host_.importAliases.end()) {
        structPath = importIt->second;
      }
    }
    if (structPath.empty() || host_.structNames.count(structPath) == 0 ||
        !visitingStructs.insert(structPath).second) {
      return false;
    }
    if (host_.defMap.count(structPath + "/Destroy") > 0 ||
        host_.defMap.count(structPath + "/DestroyStack") > 0 ||
        host_.defMap.count(structPath + "/DestroyHeap") > 0 ||
        host_.defMap.count(structPath + "/DestroyBuffer") > 0) {
      return true;
    }
    const auto defIt = host_.defMap.find(structPath);
    if (defIt == host_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    const Definition &structDef = *defIt->second;
    for (const auto &fieldStmt : structDef.statements) {
      if (!fieldStmt.isBinding || isCompileTimeTypeBinding(fieldStmt) ||
          isUnstoredConstructionField(fieldStmt)) {
        continue;
      }
      BindingInfo fieldBinding;
      if (host_.resolveStructFieldBinding(structDef, fieldStmt, fieldBinding) &&
          ownsResources(bindingTypeTextLocal(fieldBinding),
                        structDef.namespacePrefix,
                        &structDef.templateArgs)) {
        return true;
      }
    }
    return false;
  };
  const std::string typeText = host_.expectedBindingTypeText(binding);
  return !typeText.empty() &&
         ownsResources(typeText, definitionNamespacePrefix, definitionTemplateArgs);
}

bool BorrowChecker::fieldChainOwnsContainer(const std::string &structTypeText,
                                            const std::string &namespacePrefix,
                                            const std::vector<std::string> &fields,
                                            std::string_view definitionPath) const {
  std::string typeText = structTypeText;
  std::string typeNamespace = namespacePrefix;
  for (size_t index = 0; index < fields.size(); ++index) {
    std::string base = normalizeBindingTypeName(typeText);
    std::string argText;
    if (splitTemplateTypeName(base, base, argText)) {
      base = normalizeBindingTypeName(base);
    }
    if (base == "Pointer" || base == "Reference") {
      return false; // assigning through one reaches a place this analysis does not follow
    }
    std::string structPath = resolveStructTypePath(base, typeNamespace, host_.structNames);
    if (structPath.empty()) {
      if (const auto importIt = host_.importAliases.find(base);
          importIt != host_.importAliases.end()) {
        structPath = importIt->second;
      } else if (!base.empty() && base.front() == '/') {
        structPath = base;
      }
    }
    if (structPath.empty() || host_.structNames.count(structPath) == 0) {
      return false;
    }
    const auto defIt = host_.defMap.find(structPath);
    if (defIt == host_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    const Definition &structDef = *defIt->second;
    const Expr *fieldStmt = nullptr;
    for (const Expr &statement : structDef.statements) {
      if (statement.isBinding && statement.name() == fields[index] &&
          !isCompileTimeTypeBinding(statement)) {
        fieldStmt = &statement;
        break;
      }
    }
    BindingInfo fieldBinding;
    if (fieldStmt == nullptr ||
        !host_.resolveStructFieldBinding(structDef, *fieldStmt, fieldBinding)) {
      return false;
    }
    if (index + 1 == fields.size()) {
      return bindingOwnsResources(fieldBinding, structDef.namespacePrefix, definitionPath);
    }
    typeText = host_.expectedBindingTypeText(fieldBinding);
    typeNamespace = structDef.namespacePrefix;
  }
  return false;
}

std::string
BorrowChecker::moveOnlyPlaceType(const Expr &value,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const BorrowReadContext &ctx) const {
  const bool isPlace =
      value.kind() == Expr::Kind::Name || (value.kind() == Expr::Kind::Call && value.isFieldAccess);
  if (!isPlace || ctx.definitionIsUnsafe) {
    return {};
  }
  // Generic code (every template instance) and the stdlib copy values of any type bitwise by design; the rule is for
  // concrete user code.
  if (ctx.definitionPath.rfind("/std/", 0) == 0 ||
      ctx.definitionPath.find("__t") != std::string_view::npos) {
    return {};
  }
  const std::string structPath = host_.inferStructReturnPath(value, params, locals);
  if (structPath.empty() || host_.structNames.count(structPath) == 0) {
    return {};
  }
  if (host_.defMap.count(structPath + "/Destroy") == 0 ||
      host_.defMap.count(structPath + "/Copy") != 0) {
    return {};
  }
  return structPath;
}

bool BorrowChecker::failIfMoveOnlyCopy(const Expr &diagnosticExpr,
                                       const Expr &value,
                                       const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const BorrowReadContext &ctx) const {
  const std::string moveOnlyType = moveOnlyPlaceType(value, params, locals, ctx);
  if (moveOnlyType.empty()) {
    return false;
  }
  (void)host_.failExprDiagnostic(
      diagnosticExpr,
      "move-only type " + moveOnlyType + " cannot be copied: use move(" +
          (value.kind() == Expr::Kind::Name ? value.name() : std::string("...")) + ")");
  return true;
}

std::string
BorrowChecker::useAfterMoveMessage(const std::string &name,
                                   const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const BorrowReadContext &ctx) const {
  std::string message = "use-after-move: " + name;
  const auto site = ctx.state.moveArgumentSites.find(name);
  if (site != ctx.state.moveArgumentSites.end() && site->second.line > 0) {
    message += " was moved at " + std::to_string(site->second.line) + ":" +
               std::to_string(site->second.column);
  } else {
    message += " was moved";
  }
  message += "; assign " + name + " a new value before using it again";
  const BindingInfo *binding = findParamBinding(params, name);
  if (binding == nullptr) {
    if (const auto it = locals.find(name); it != locals.end()) {
      binding = &it->second;
    }
  }
  Expr place;
  place.setKind(Expr::Kind::Name);
  place.setName(name);
  if (binding != nullptr && moveOnlyPlaceType(place, params, locals, ctx).empty()) {
    const std::string typeText = binding->typeTemplateArg.empty()
                                     ? binding->typeName
                                     : binding->typeName + "<" + binding->typeTemplateArg + ">";
    message += ", or keep a copy before the move: [" + typeText + " mut] kept{" + name + "}";
  }
  return message;
}

bool BorrowChecker::recordMovedBinding(const Expr &site,
                                       const std::string &name,
                                       BorrowCheckerState &state) const {
  state.movedBindings.insert(name);
  state.moveArgumentSites[name] = {&site, site.sourceLine, site.sourceColumn};
  return true;
}

bool BorrowChecker::movedAtOtherSite(const std::string &name,
                                     const Expr &site,
                                     const BorrowCheckerState &state) const {
  if (state.movedBindings.count(name) == 0) {
    return false;
  }
  const auto moved = state.moveArgumentSites.find(name);
  return moved == state.moveArgumentSites.end() || !moved->second.matches(site);
}

std::string BorrowChecker::stdlibVectorElementTypeText(const std::string &vectorStructPath) const {
  // The storage field of a specialization is `Pointer<uninitialized<T>>`.
  const auto defIt = host_.defMap.find(vectorStructPath);
  if (defIt == host_.defMap.end() || defIt->second == nullptr) {
    return {};
  }
  for (const Expr &field : defIt->second->statements) {
    BindingInfo binding;
    std::string wrapper;
    std::string element;
    if (!field.isBinding || field.name() != "data" || !host_.runWithPreservedDiagnostic([&]() {
          return host_.resolveStructFieldBinding(*defIt->second, field, binding);
        })) {
      continue;
    }
    if (splitTemplateTypeName(binding.typeTemplateArg, wrapper, element) &&
        normalizeBindingTypeName(wrapper) == "uninitialized") {
      return element;
    }
  }
  return {};
}

bool BorrowChecker::checkBuiltinVectorMutation(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const BorrowContext &ctx) const {
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.args().empty() ||
      expr.args().size() > 2) {
    return true;
  }
  for (const auto &argName : expr.argNames()) {
    if (argName.has_value()) {
      return true;
    }
  }
  const size_t leafStart = expr.name().rfind('/');
  const std::string leaf =
      leafStart == std::string::npos ? expr.name() : expr.name().substr(leafStart + 1);
  const bool storesArgument = leaf == "push" && expr.args().size() == 2;
  if (!storesArgument && leaf != "pop" && leaf != "clear" && leaf != "reserve" &&
      leaf != "remove_at" && leaf != "remove_swap") {
    return true;
  }
  // The vector that changes may be a field of an element of a stdlib `Vector` (`rows[i].tags.push(x)`): that
  // element is a place (SemanticsVectorElementPlaces.h).
  host_.noteVectorElementPlaces(ctx.definitionPath, expr.args().front(), true);
  std::string receiverTypeText;
  if (!host_.inferQueryExprTypeText(expr.args().front(), params, locals, receiverTypeText)) {
    return true;
  }
  // The builtin `vector<T>` and a specialization of the stdlib vector struct change alike.
  std::string receiverBase;
  std::string receiverArg;
  const bool receiverIsStdlibVector =
      isLegacyExperimentalVectorCompatibilityTypePath(receiverTypeText);
  if (!receiverIsStdlibVector &&
      (!splitTemplateTypeName(
           normalizeBindingTypeName(receiverTypeText), receiverBase, receiverArg) ||
       normalizeBindingTypeName(receiverBase) != "vector")) {
    return true;
  }
  // A user definition of that name (a same-path soa or rooted vector `push` helper) is an
  // ordinary call: its parameter modes say what it may change.
  std::string target;
  if (expr.isMethodCall) {
    bool isBuiltinTarget = false;
    host_.runWithPreservedDiagnostic([&]() {
      return host_.resolveMethodTarget(params,
                                       locals,
                                       expr.namespacePrefix(),
                                       expr.args().front(),
                                       expr.name(),
                                       target,
                                       isBuiltinTarget);
    });
  } else {
    target = host_.resolveCalleePath(expr);
  }
  if (const size_t suffix = target.find("__"); suffix != std::string::npos) {
    target.erase(suffix);
  }
  if (!target.empty() && target.rfind("/std/", 0) != 0 &&
      (host_.defMap.count(target) > 0 || host_.hasDefinitionFamilyPath(target))) {
    return true;
  }
  // `push` stores its argument as the element type: an argument of another type would be stored as that type
  // (a `string` as its index in the string table, an `i32` as the first slot of a struct element).
  if (storesArgument) {
    const std::string elementType =
        receiverIsStdlibVector ? stdlibVectorElementTypeText(receiverTypeText) : receiverArg;
    const std::string actualType =
        host_.valueTypeMismatch(params, locals, expr.args()[1], elementType);
    if (!actualType.empty()) {
      return host_.failExprDiagnostic(
          expr.args()[1],
          "argument type mismatch for " + std::string(collection_helpers::kCanonicalVectorPrefix) +
              leaf + " parameter value: expected " + elementType + " got " + actualType);
    }
  }
  if (ctx.definitionIsUnsafe) {
    return true;
  }
  // Changing the vector can move or free the storage a view of it (or of one of its elements)
  // reads, so it waits until the view's last use (docs/spec/value-lifecycle.md, Copies).
  if (const Expr *root = containerPlaceRoot(expr.args().front());
      root->kind() == Expr::Kind::Name) {
    // The vector, or the vector holding it, must be mutable: a read-only binding or a borrowed
    // parameter is a value its owner relies on staying unchanged (a `copy` or `move` parameter
    // owns its value).
    const BindingInfo *rootBinding = findParamBinding(params, root->name());
    if (rootBinding == nullptr) {
      if (const auto it = locals.find(root->name()); it != locals.end()) {
        rootBinding = &it->second;
      }
    }
    if (rootBinding != nullptr && !rootBinding->isMutable && !rootBinding->isCopy &&
        !rootBinding->isMove && root->name() != "this" && rootBinding->typeName != "args" &&
        rootBinding->typeName != "Reference" && rootBinding->typeName != "Pointer") {
      const std::string typeText =
          rootBinding->typeTemplateArg.empty()
              ? rootBinding->typeName
              : rootBinding->typeName + "<" + rootBinding->typeTemplateArg + ">";
      return host_.failExprDiagnostic(expr,
                                      leaf + " changes " + root->name() +
                                          ", which is not mutable: declare it [" + typeText +
                                          " mut] " + root->name());
    }
    const std::string view = liveContainerViewOf(params, locals, root->name(), ctx);
    if (!view.empty()) {
      const auto viewIt = locals.find(view);
      const bool viewIsElementReference =
          viewIt != locals.end() && viewIt->second.isElementReference;
      return host_.failExprDiagnostic(
          expr,
          "borrowed binding: " + root->name() + " (root: " + root->name() + ", sink: " + view +
              "); " + root->name() + " cannot change while " + view +
              (viewIsElementReference
                   ? " still refers to one of its elements"
                   : " still reads it: declare " + view + " `mut` to give it its own copy"));
    }
  }
  if (!storesArgument || expr.args()[1].kind() != Expr::Kind::Name) {
    return true;
  }
  // A named owner is moved into the vector, like a `move` argument; a borrowed parameter or a view
  // is copied (it owns nothing to hand over).
  const Expr &value = expr.args()[1];
  const BindingInfo *binding = findParamBinding(params, value.name());
  if (binding != nullptr) {
    if (!binding->isCopy && !binding->isMove) {
      return true;
    }
  } else if (const auto it = locals.find(value.name()); it != locals.end()) {
    binding = &it->second;
  }
  if (binding == nullptr || binding->isContainerView || binding->typeName == "Reference" ||
      !bindingOwnsResources(*binding, expr.namespacePrefix(), ctx.definitionPath)) {
    return true;
  }
  if (movedAtOtherSite(value.name(), value, ctx.state)) {
    return host_.failExprDiagnostic(value, useAfterMoveMessage(value.name(), params, locals, ctx));
  }
  return recordMovedBinding(value, value.name(), ctx.state);
}

} // namespace primec::semantics
