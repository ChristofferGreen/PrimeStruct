#include "HirLowererInternal.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibCollectionPaths.h"

#include "primec/support/MathNames.h"
#include "primec/support/TypeText.h"

#include <algorithm>
#include <cctype>

namespace primec::hir_detail {

namespace {

bool isBindingQualifierOrMetaTransform(std::string_view name) {
  return name == "public" || name == "private" || name == "static" || name == "ctor_only" ||
         name == "mut" || name == "copy" || name == "move" || name == "restrict" ||
         name == "align_bytes" || name == "align_kbytes" || name == "effects" ||
         name == "capabilities" || name == "shared" || name == "placement" || name == "align" ||
         name == "packed" || name == "reflection" || name == "return" || name == "on_error" ||
         name == "struct" || name == "pod" || name == "handle" || name == "gpu_lane" ||
         name == "enum" || name == "sum" || name == "compute" || name == "unsafe" ||
         name == "imported" || name == "namespace" || name == "no_padding" ||
         name == "platform_independent_padding";
}

bool isWrapperTypeBase(std::string_view base) {
  if (!base.empty() && base.front() == '/') {
    base.remove_prefix(1);
  }
  return base == "Pointer" || base == "Reference" || base == "array" || base == "args" ||
         base == "Result" || base == "Buffer" || base == "File" || base == "uninitialized" ||
         base == "Function";
}

bool isNumericDigits(std::string_view text) {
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

// `splitTemplateTypeName` for a type text, answered from the semantic product's type table when it holds the text (the
// table spells it the same way), and without any lookup when the text can never split.
bool splitTypeTextWithTable(const TypeTable &table,
                            const std::string &text,
                            std::string &base,
                            std::string &args) {
  const std::size_t open = text.find('<');
  if (open == std::string::npos || open == 0 || text.back() != '>') {
    base = text;
    args.clear();
    return false;
  }
  if (const std::optional<TypeId> id = table.lookupByText(text)) {
    if (const CanonicalType *type = table.resolve(*id)) {
      std::string_view baseView;
      std::string_view argsView;
      if (splitCanonicalType(*type, baseView, argsView)) {
        base.assign(baseView);
        args.assign(argsView);
        return true;
      }
    }
  }
  return splitTemplateTypeName(text, base, args);
}

std::string normalizePrimitiveSpelling(std::string_view text) {
  if (text == "int") {
    return "i32";
  }
  if (text == "float") {
    return "f32";
  }
  return std::string(text);
}

std::string resolveScopedStructPath(const HirLowerContext &ctx,
                                    std::string_view rawName,
                                    std::string_view namespacePrefix) {
  const std::string name = trimTemplateTypeText(std::string(rawName));
  if (name.empty()) {
    return {};
  }
  if (name.front() == '/') {
    if (ctx.structPaths.count(name) > 0 || ctx.sumPaths.count(name) > 0 ||
        ctx.enumPaths.count(name) > 0) {
      return name;
    }
    return {};
  }
  const std::string rooted = "/" + name;
  if (name.find('/') != std::string::npos) {
    if (ctx.structPaths.count(rooted) > 0 || ctx.sumPaths.count(rooted) > 0 ||
        ctx.enumPaths.count(rooted) > 0) {
      return rooted;
    }
  }
  if (!namespacePrefix.empty()) {
    std::string scope(namespacePrefix);
    if (scope.front() != '/') {
      scope.insert(scope.begin(), '/');
    }
    while (!scope.empty()) {
      const std::string candidate = (scope == "/" ? std::string() : scope) + "/" + name;
      if (ctx.structPaths.count(candidate) > 0 || ctx.sumPaths.count(candidate) > 0 ||
          ctx.enumPaths.count(candidate) > 0) {
        return candidate;
      }
      if (scope == "/") {
        break;
      }
      const size_t slash = scope.find_last_of('/');
      scope = (slash == 0) ? "/" : scope.substr(0, slash);
    }
  }
  if (ctx.structPaths.count(rooted) > 0 || ctx.sumPaths.count(rooted) > 0 ||
      ctx.enumPaths.count(rooted) > 0) {
    return rooted;
  }
  if (const auto aliasIt = ctx.importAliases.find(name); aliasIt != ctx.importAliases.end()) {
    if (ctx.structPaths.count(aliasIt->second) > 0 || ctx.sumPaths.count(aliasIt->second) > 0 ||
        ctx.enumPaths.count(aliasIt->second) > 0) {
      return aliasIt->second;
    }
  }
  return {};
}

TypeId combineNumericTypeIds(const HirLowerContext &ctx,
                             TypeId leftId,
                             TypeId rightId,
                             const HirExpr *leftExpr,
                             const HirExpr *rightExpr) {
  auto unwrapRef = [&](TypeId id) -> TypeId {
    const CanonicalType *ct = ctx.module.resolveType(id);
    if (ct != nullptr && ct->kind == TypeKind::Reference && !ct->typeArgs.empty()) {
      return ct->typeArgs.front();
    }
    return id;
  };
  leftId = unwrapRef(leftId);
  rightId = unwrapRef(rightId);
  if (leftId == InvalidTypeId) {
    return rightId;
  }
  if (rightId == InvalidTypeId) {
    return leftId;
  }
  if (leftId == rightId) {
    return leftId;
  }
  const CanonicalType *leftType = ctx.module.resolveType(leftId);
  const CanonicalType *rightType = ctx.module.resolveType(rightId);
  if (leftType == nullptr || rightType == nullptr) {
    return leftId;
  }
  if (leftType->kind == TypeKind::Pointer) {
    return leftId;
  }
  if (rightType->kind == TypeKind::Pointer) {
    return rightId;
  }
  if (leftType->kind == TypeKind::Struct) {
    return leftId;
  }
  if (rightType->kind == TypeKind::Struct) {
    return rightId;
  }

  auto isImplicitInt = [](const HirExpr *expr) -> bool {
    if (expr == nullptr) {
      return false;
    }
    if (const auto *lit = std::get_if<HirIntLiteralExpr>(&expr->payload)) {
      return lit->hasImplicitSuffix;
    }
    return false;
  };
  if (isImplicitInt(leftExpr) && !isImplicitInt(rightExpr)) {
    return rightId;
  }
  if (isImplicitInt(rightExpr) && !isImplicitInt(leftExpr)) {
    return leftId;
  }

  auto rank = [](TypeKind kind) -> int {
    switch (kind) {
    case TypeKind::F64:
      return 60;
    case TypeKind::F32:
      return 50;
    case TypeKind::U64:
      return 40;
    case TypeKind::I64:
      return 30;
    case TypeKind::I32:
      return 20;
    case TypeKind::U8:
    case TypeKind::I8:
    case TypeKind::I16:
    case TypeKind::U16:
    case TypeKind::U32:
      return 10;
    default:
      return 0;
    }
  };
  return rank(rightType->kind) > rank(leftType->kind) ? rightId : leftId;
}

std::string simpleBuiltinLeaf(std::string_view spelling, bool allowBareMath) {
  std::string_view s = spelling;
  if (!s.empty() && s.front() == '/') {
    s.remove_prefix(1);
  }
  if (s.rfind("std/gpu/", 0) == 0) {
    s.remove_prefix(8);
  }
  std::string mathOut;
  if (parseMathName(spelling, mathOut, {allowBareMath})) {
    return mathOut;
  }
  const size_t slash = s.find_last_of('/');
  if (slash != std::string_view::npos) {
    return std::string(s.substr(slash + 1));
  }
  return std::string(s);
}

} // namespace

TypeId lookupSemanticResultTypeId(HirLowerContext &ctx,
                                  const std::string &typeText,
                                  TypeId spTypeId,
                                  std::string_view namespacePrefix) {
  if (spTypeId != InvalidTypeId) {
    const std::string_view spText = semanticProgramResolveTypeText(ctx.semanticProgram, spTypeId);
    if (!spText.empty() && spText != "unknown") {
      if (const TypeId tid = internResolvedTypeText(ctx, spText, namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
  }
  if (typeText.empty() || typeText == "unknown") {
    return InvalidTypeId;
  }
  return internResolvedTypeText(ctx, typeText, namespacePrefix);
}

bool initializeBuiltinTypeCache(HirLowerContext &ctx) {
  auto &b = ctx.builtins;
  auto &types = ctx.module.types;
  auto &syms = ctx.module.symbols;
  b.voidId = types.internBuiltin(TypeKind::Void, syms);
  b.neverId = types.internFromText("never", syms);
  b.boolId = types.internBuiltin(TypeKind::Bool, syms);
  b.i32Id = types.internBuiltin(TypeKind::I32, syms);
  b.i64Id = types.internBuiltin(TypeKind::I64, syms);
  b.u64Id = types.internBuiltin(TypeKind::U64, syms);
  b.u8Id = types.internBuiltin(TypeKind::U8, syms);
  b.f32Id = types.internBuiltin(TypeKind::F32, syms);
  b.f64Id = types.internBuiltin(TypeKind::F64, syms);
  b.stringId = types.internBuiltin(TypeKind::String, syms);
  return b.voidId != InvalidTypeId && b.boolId != InvalidTypeId && b.i32Id != InvalidTypeId &&
         b.f64Id != InvalidTypeId && b.stringId != InvalidTypeId;
}

std::string
resolveSemanticSymbol(const SemanticProgram &sp, const std::string &directText, SymbolId symbolId) {
  if (!directText.empty()) {
    return directText;
  }
  if (symbolId != InvalidSymbolId) {
    const std::string_view resolved = semanticProgramResolveCallTargetString(sp, symbolId);
    if (!resolved.empty()) {
      return std::string(resolved);
    }
  }
  return {};
}

bool hasTransformNamed(const std::vector<Transform> &transforms, std::string_view name) {
  for (const auto &transform : transforms) {
    if (transform.name == name) {
      return true;
    }
  }
  return false;
}

bool isStructLikeAstDefinition(const Definition &def, const SemanticProgram &semanticProgram) {
  if (hasTransformNamed(def.transforms, "namespace")) {
    return false;
  }
  if (const SemanticProgramTypeMetadata *meta =
          semanticProgramLookupTypeMetadata(semanticProgram, def.fullPath);
      meta != nullptr) {
    return meta->category == "struct" || meta->category == "pod" || meta->category == "handle" ||
           meta->category == "gpu_lane" || meta->category == "enum" || meta->category == "sum";
  }
  if (!def.sumVariants.empty()) {
    return true;
  }
  bool hasReturn = false;
  for (const auto &t : def.transforms) {
    if (t.name == "struct" || t.name == "pod" || t.name == "handle" || t.name == "gpu_lane" ||
        t.name == "enum" || t.name == "sum") {
      return true;
    }
    if (t.name == "return") {
      hasReturn = true;
    }
  }
  if (hasReturn || !def.parameters.empty() || def.hasReturnStatement ||
      def.returnExpr.has_value()) {
    return false;
  }
  if (!def.statements.empty()) {
    for (const auto &stmt : def.statements) {
      if (!stmt.isBinding) {
        return false;
      }
    }
    return true;
  }
  const size_t slash = def.fullPath.find_last_of('/');
  const std::string_view leaf = (slash == std::string_view::npos)
                                    ? std::string_view(def.fullPath)
                                    : std::string_view(def.fullPath).substr(slash + 1);
  return !leaf.empty() && std::isupper(static_cast<unsigned char>(leaf.front())) != 0;
}

uint32_t extractBindingAlignmentBytes(const std::vector<Transform> &transforms) {
  for (const auto &t : transforms) {
    if ((t.name == "align_bytes" || t.name == "align_kbytes") && t.arguments.size() == 1) {
      std::string digits = t.arguments.front();
      if (digits.size() > 3 && digits.compare(digits.size() - 3, 3, "i32") == 0) {
        digits.resize(digits.size() - 3);
      }
      if (!digits.empty() && isNumericDigits(digits)) {
        const uint64_t val = std::stoull(digits);
        return static_cast<uint32_t>(t.name == "align_kbytes" ? val * 1024ull : val);
      }
    }
  }
  return 0;
}

// Whether a binding spells a type: a transform that is not a qualifier, an effects or capabilities list, or an annotation
// with arguments, and not `auto`.
bool bindingSpellsType(const Expr &bindingExpr) {
  for (const auto &t : bindingExpr.transforms()) {
    if (t.name == "effects" || t.name == "capabilities" || t.name == "public" ||
        t.name == "private" || t.name == "static" || t.name == "ctor_only" || t.name == "mut" ||
        t.name == "copy" || t.name == "move" || t.name == "restrict" || t.name == "align_bytes" ||
        t.name == "align_kbytes" || !t.arguments.empty()) {
      continue;
    }
    return trimTemplateTypeText(t.name) != "auto";
  }
  return false;
}

void extractBindingModifiers(const Expr &bindingExpr, HirLocalDecl &declOut) {
  declOut.hasExplicitType = bindingSpellsType(bindingExpr);
  for (const auto &t : bindingExpr.transforms()) {
    if (t.name == "mut") {
      declOut.isMutable = true;
    } else if (t.name == "copy") {
      declOut.isCopy = true;
    } else if (t.name == "move") {
      declOut.isMove = true;
    } else if (t.name == "restrict") {
      declOut.isRestrict = true;
    } else if (t.name == "public") {
      declOut.isPublic = true;
    } else if (t.name == "private") {
      declOut.isPrivate = true;
    }
  }
  declOut.alignBytes = extractBindingAlignmentBytes(bindingExpr.transforms());
}

std::string resolveCanonicalTypeText(HirLowerContext &ctx,
                                     std::string_view rawTypeText,
                                     std::string_view namespacePrefix) {
  const std::string trimmed = trimTemplateTypeText(std::string(rawTypeText));
  if (trimmed.empty()) {
    return {};
  }
  const std::string prim = normalizePrimitiveSpelling(trimmed);
  if (prim != trimmed) {
    return prim;
  }

  std::string base;
  std::string argText;
  if (splitTypeTextWithTable(ctx.semanticProgram.typeTable, trimmed, base, argText)) {
    const std::string trimmedBase = trimTemplateTypeText(base);
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(argText, args)) {
      std::vector<std::string> canonicalArgs;
      canonicalArgs.reserve(args.size());
      const bool isFileType = (trimmedBase == "File" || trimmedBase == "/File");
      for (size_t i = 0; i < args.size(); ++i) {
        const std::string cleanArg = trimTemplateTypeText(args[i]);
        if (isFileType || isNumericDigits(cleanArg) || cleanArg == "mut") {
          canonicalArgs.push_back(cleanArg);
        } else {
          canonicalArgs.push_back(resolveCanonicalTypeText(ctx, cleanArg, namespacePrefix));
        }
      }
      std::string resolvedBase = trimmedBase;
      // The canonical spelling of a builtin collection (`/std/collections/map<K, V>`) is the builtin type itself.
      if (const std::string_view root = collection_paths::kCollectionsRoot;
          resolvedBase.size() > root.size() + 1 &&
          resolvedBase.compare(0, root.size(), root) == 0 && resolvedBase[root.size()] == '/' &&
          (resolvedBase.compare(root.size() + 1, std::string::npos, collection_paths::kMapFolder) ==
               0 ||
           resolvedBase.compare(
               root.size() + 1, std::string::npos, collection_paths::kVectorFolder) == 0)) {
        resolvedBase.erase(0, root.size() + 1);
      } else if (!isWrapperTypeBase(trimmedBase)) {
        const std::string structPath = resolveScopedStructPath(ctx, trimmedBase, namespacePrefix);
        if (!structPath.empty()) {
          resolvedBase = structPath;
        }
      } else if (!resolvedBase.empty() && resolvedBase.front() == '/') {
        resolvedBase.erase(resolvedBase.begin());
      }
      std::string out = resolvedBase + "<";
      for (size_t i = 0; i < canonicalArgs.size(); ++i) {
        if (i > 0) {
          out += ", ";
        }
        out += canonicalArgs[i];
      }
      out.push_back('>');
      return out;
    }
  }

  const std::string structPath = resolveScopedStructPath(ctx, trimmed, namespacePrefix);
  if (!structPath.empty()) {
    return structPath;
  }
  if (trimmed == "File" || trimmed == "/File") {
    return "File";
  }
  return trimmed;
}

TypeId internResolvedTypeText(HirLowerContext &ctx,
                              std::string_view rawTypeText,
                              std::string_view namespacePrefix) {
  const std::string canonical = resolveCanonicalTypeText(ctx, rawTypeText, namespacePrefix);
  if (canonical.empty()) {
    return InvalidTypeId;
  }
  return ctx.module.types.internFromText(canonical, ctx.module.symbols);
}

bool extractExplicitBindingTypeText(const Expr &expr, std::string &typeTextOut) {
  typeTextOut.clear();
  for (const auto &t : expr.transforms()) {
    if (isBindingQualifierOrMetaTransform(t.name) || !t.arguments.empty()) {
      continue;
    }
    if (t.name == "auto") {
      return false;
    }
    typeTextOut = t.name;
    if (!t.templateArgs.empty()) {
      typeTextOut += "<";
      for (size_t i = 0; i < t.templateArgs.size(); ++i) {
        if (i > 0) {
          typeTextOut += ", ";
        }
        typeTextOut += t.templateArgs[i];
      }
      typeTextOut += ">";
    }
    return true;
  }
  return false;
}

bool extractExplicitReturnTypeText(const Definition &def, std::string &typeTextOut) {
  typeTextOut.clear();
  for (const auto &t : def.transforms) {
    if (t.name == "return" && t.templateArgs.size() == 1) {
      if (t.templateArgs.front() == "auto") {
        return false;
      }
      typeTextOut = t.templateArgs.front();
      return !typeTextOut.empty();
    }
  }
  return false;
}

TypeId tryResolveExplicitOrFactBindingTypeId(HirLowerContext &ctx,
                                             const Expr &bindingExpr,
                                             std::string_view namespacePrefix) {
  if (bindingExpr.semanticNodeId != 0) {
    if (const auto autoIt = ctx.facts.localAutoByExprId.find(bindingExpr.semanticNodeId);
        autoIt != ctx.facts.localAutoByExprId.end() && autoIt->second != nullptr) {
      const SemanticProgramLocalAutoFact &autoFact = *autoIt->second;
      const std::string text = resolveSemanticSymbol(
          ctx.semanticProgram, autoFact.bindingTypeText, autoFact.bindingTypeTextId);
      if (const TypeId tid =
              lookupSemanticResultTypeId(ctx, text, autoFact.bindingTypeId, namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
      const std::string initText = resolveSemanticSymbol(ctx.semanticProgram,
                                                         autoFact.initializerBindingTypeText,
                                                         autoFact.initializerBindingTypeTextId);
      if (const TypeId tid = lookupSemanticResultTypeId(
              ctx, initText, autoFact.initializerBindingTypeId, namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
    if (const auto bindIt = ctx.facts.bindingByExprId.find(bindingExpr.semanticNodeId);
        bindIt != ctx.facts.bindingByExprId.end() && bindIt->second != nullptr) {
      const SemanticProgramBindingFact &fact = *bindIt->second;
      const std::string text =
          resolveSemanticSymbol(ctx.semanticProgram, fact.bindingTypeText, fact.bindingTypeTextId);
      if (text != "auto") {
        if (const TypeId tid =
                lookupSemanticResultTypeId(ctx, text, fact.bindingTypeId, namespacePrefix);
            tid != InvalidTypeId) {
          return tid;
        }
      }
    }
  }

  std::string explicitTypeText;
  if (extractExplicitBindingTypeText(bindingExpr, explicitTypeText)) {
    const TypeId tid = internResolvedTypeText(ctx, explicitTypeText, namespacePrefix);
    if (tid != InvalidTypeId) {
      return tid;
    }
  }
  return InvalidTypeId;
}

TypeId resolveBindingTypeId(HirLowerContext &ctx,
                            const Expr &bindingExpr,
                            std::string_view namespacePrefix,
                            const std::vector<HirExprId> &initArgIds) {
  if (const TypeId resolved = tryResolveExplicitOrFactBindingTypeId(ctx, bindingExpr, namespacePrefix);
      resolved != InvalidTypeId) {
    return resolved;
  }

  if (!initArgIds.empty()) {
    if (const HirExpr *initExpr = ctx.getExpr(initArgIds.front());
        initExpr != nullptr && initExpr->typeId != InvalidTypeId) {
      return initExpr->typeId;
    }
  }
  return ctx.builtins.i32Id;
}

TypeId resolveDefinitionReturnTypeId(HirLowerContext &ctx, const Definition &def) {
  std::string explicitReturnText;
  if (extractExplicitReturnTypeText(def, explicitReturnText)) {
    if (const TypeId tid = internResolvedTypeText(ctx, explicitReturnText, def.namespacePrefix);
        tid != InvalidTypeId) {
      if (const auto retIt = ctx.facts.returnFactByPath.find(def.fullPath);
          retIt != ctx.facts.returnFactByPath.end() && retIt->second != nullptr) {
        const SemanticProgramReturnFact &rf = *retIt->second;
        const std::string structText =
            resolveSemanticSymbol(ctx.semanticProgram, rf.structPath, rf.structPathId);
        if (!structText.empty() && ctx.structPaths.count(structText) > 0 &&
            extractStructPathFromTypeId(ctx, tid) != structText) {
          if (const TypeId stTid = internResolvedTypeText(ctx, structText, def.namespacePrefix);
              stTid != InvalidTypeId) {
            return stTid;
          }
        }
      }
      return tid;
    }
  }

  if (const auto retIt = ctx.facts.returnFactByPath.find(def.fullPath);
      retIt != ctx.facts.returnFactByPath.end() && retIt->second != nullptr) {
    const SemanticProgramReturnFact &rf = *retIt->second;
    const std::string bindingText =
        resolveSemanticSymbol(ctx.semanticProgram, rf.bindingTypeText, rf.bindingTypeTextId);
    const std::string structText =
        resolveSemanticSymbol(ctx.semanticProgram, rf.structPath, rf.structPathId);
    if (!bindingText.empty() && bindingText != "unknown" &&
        (structText.empty() || (bindingText != "struct" && bindingText != "array"))) {
      if (const TypeId tid = internResolvedTypeText(ctx, bindingText, def.namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
    if (!structText.empty() && structText != "unknown") {
      if (const TypeId tid = internResolvedTypeText(ctx, structText, def.namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
    const std::string returnKind =
        resolveSemanticSymbol(ctx.semanticProgram, rf.returnKind, rf.returnKindId);
    if (!returnKind.empty() && returnKind != "unknown") {
      if (const TypeId tid = internResolvedTypeText(ctx, returnKind, def.namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
  }

  if (const auto sumIt = ctx.facts.callableSummaryByPath.find(def.fullPath);
      sumIt != ctx.facts.callableSummaryByPath.end() && sumIt->second != nullptr) {
    const SemanticProgramCallableSummary &cs = *sumIt->second;
    if (cs.hasResultType) {
      if (cs.resultTypeHasValue) {
        const std::string valText =
            resolveSemanticSymbol(ctx.semanticProgram, cs.resultValueType, cs.resultValueTypeId);
        const std::string errText =
            resolveSemanticSymbol(ctx.semanticProgram, cs.resultErrorType, cs.resultErrorTypeId);
        if (!valText.empty() && !errText.empty()) {
          return internResolvedTypeText(
              ctx, "Result<" + valText + ", " + errText + ">", def.namespacePrefix);
        }
      } else {
        const std::string errText =
            resolveSemanticSymbol(ctx.semanticProgram, cs.resultErrorType, cs.resultErrorTypeId);
        if (!errText.empty()) {
          return internResolvedTypeText(ctx, "Result<" + errText + ">", def.namespacePrefix);
        }
      }
    }
    const std::string rk =
        resolveSemanticSymbol(ctx.semanticProgram, cs.returnKind, cs.returnKindId);
    if (!rk.empty() && rk != "unknown") {
      if (const TypeId tid = internResolvedTypeText(ctx, rk, def.namespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
  }

  return ctx.builtins.voidId;
}

TypeId unwrapTypeForFieldOrDeref(HirLowerContext &ctx, TypeId typeId, bool derefPointer) {
  TypeId current = typeId;
  for (int depth = 0; depth < 8 && current != InvalidTypeId; ++depth) {
    const CanonicalType *ct = ctx.module.resolveType(current);
    if (ct == nullptr) {
      break;
    }
    if (ct->kind == TypeKind::Uninitialized && !ct->typeArgs.empty()) {
      current = ct->typeArgs.front();
      continue;
    }
    if (ct->kind == TypeKind::Reference && !ct->typeArgs.empty()) {
      current = ct->typeArgs.front();
      continue;
    }
    if (derefPointer && ct->kind == TypeKind::Pointer && !ct->typeArgs.empty()) {
      current = ct->typeArgs.front();
      continue;
    }
    break;
  }
  return current;
}

std::string extractStructPathFromTypeId(const HirLowerContext &ctx, TypeId typeId) {
  if (typeId == InvalidTypeId) {
    return {};
  }
  const CanonicalType *ct = ctx.module.resolveType(typeId);
  if (ct == nullptr) {
    return {};
  }
  if ((ct->kind == TypeKind::Reference || ct->kind == TypeKind::Pointer ||
       ct->kind == TypeKind::Uninitialized) &&
      !ct->typeArgs.empty()) {
    return extractStructPathFromTypeId(ctx, ct->typeArgs.front());
  }
  const std::string_view base = ctx.module.resolveSymbol(ct->baseNameId);
  if (!base.empty()) {
    std::string candidate(base);
    if (ctx.structDefIdByPath.count(candidate) > 0) {
      return candidate;
    }
    if (candidate.front() != '/' && ctx.structDefIdByPath.count("/" + candidate) > 0) {
      return "/" + candidate;
    }
  }
  const std::string_view fullText = ctx.module.typeText(typeId);
  if (!fullText.empty()) {
    std::string candidate(fullText);
    if (ctx.structDefIdByPath.count(candidate) > 0) {
      return candidate;
    }
    if (candidate.front() != '/' && ctx.structDefIdByPath.count("/" + candidate) > 0) {
      return "/" + candidate;
    }
  }
  return {};
}

bool extractResultValueAndErrorTypes(const HirLowerContext &ctx,
                                     TypeId resultTypeId,
                                     TypeId &valueTypeOut,
                                     TypeId &errorTypeOut) {
  valueTypeOut = InvalidTypeId;
  errorTypeOut = InvalidTypeId;
  const TypeId unwrapped = unwrapTypeForFieldOrDeref(const_cast<HirLowerContext &>(ctx), resultTypeId, false);
  const CanonicalType *ct = ctx.module.resolveType(unwrapped);
  if (ct != nullptr && ct->kind == TypeKind::Result) {
    if (ct->hasValue && ct->typeArgs.size() >= 2) {
      valueTypeOut = ct->typeArgs[0];
      errorTypeOut = ct->typeArgs[1];
    } else if (!ct->typeArgs.empty()) {
      errorTypeOut = ct->typeArgs.back();
    }
    return true;
  }
  const std::string structPath = extractStructPathFromTypeId(ctx, unwrapped);
  if (structPath.empty()) {
    return false;
  }
  const auto stIt = ctx.structDefIdByPath.find(structPath);
  if (stIt == ctx.structDefIdByPath.end()) {
    return false;
  }
  const HirStruct *st = ctx.module.findStruct(stIt->second);
  if (st == nullptr || st->category != HirStructCategory::Sum) {
    return false;
  }
  bool sawOkOrError = false;
  for (const HirSumVariant &v : st->sumVariants) {
    const std::string_view vname = ctx.module.resolveSymbol(v.nameId);
    if (vname == "ok") {
      sawOkOrError = true;
      if (v.hasPayload) {
        valueTypeOut = v.payloadTypeId;
      }
    } else if (vname == "error") {
      sawOkOrError = true;
      if (v.hasPayload) {
        errorTypeOut = v.payloadTypeId;
      }
    }
  }
  return sawOkOrError;
}

TypeId makeResultTypeId(HirLowerContext &ctx,
                        TypeId valueTypeId,
                        TypeId errorTypeId,
                        bool hasValue) {
  const SymbolId resBase = ctx.intern("Result");
  if (errorTypeId == InvalidTypeId) {
    const std::string errPath = resolveScopedStructPath(ctx, "FileError", "/std/file");
    errorTypeId = internResolvedTypeText(
        ctx, errPath.empty() ? "FileError" : errPath, ctx.currentNamespacePrefix);
  }
  if (hasValue && valueTypeId != InvalidTypeId) {
    return ctx.module.types.intern(
        TypeKind::Result, resBase, {valueTypeId, errorTypeId}, {}, ctx.module.symbols, true);
  }
  return ctx.module.types.intern(
      TypeKind::Result, resBase, {errorTypeId}, {}, ctx.module.symbols, false);
}

HirBuiltinCategory classifyBuiltinCategory(const HirLowerContext &ctx,
                                           std::string_view resolvedName) {
  const std::string leaf = simpleBuiltinLeaf(resolvedName, ctx.hasMathImport);
  if (leaf == "plus" || leaf == "minus" || leaf == "multiply" || leaf == "divide" ||
      leaf == "negate" || leaf == "modulo" || leaf == "increment" || leaf == "decrement" ||
      leaf == "bit_and" || leaf == "bit_or" || leaf == "bit_xor" || leaf == "bit_not" ||
      leaf == "shl" || leaf == "shr") {
    return HirBuiltinCategory::Arithmetic;
  }
  if (leaf == "equal" || leaf == "not_equal" || leaf == "less_than" || leaf == "less_equal" ||
      leaf == "greater_than" || leaf == "greater_equal") {
    return HirBuiltinCategory::Comparison;
  }
  if (leaf == "and" || leaf == "or" || leaf == "not") {
    return HirBuiltinCategory::Logical;
  }
  if (leaf == "convert" || leaf == "reinterpret") {
    return HirBuiltinCategory::Conversion;
  }
  if (leaf == "assign" || leaf == "location" || leaf == "dereference" || leaf == "move" ||
      leaf == "take" || leaf == "borrow" || leaf == "alloc" || leaf == "free" ||
      leaf == "realloc" || leaf == "uninitialized" || leaf == "drop") {
    return HirBuiltinCategory::Memory;
  }
  if (leaf == "try" || leaf == "ok" || leaf == "why" || leaf == "error" || leaf == "status" ||
      leaf == "map" || leaf == "and_then" || resolvedName.rfind("/Result/", 0) == 0 ||
      resolvedName.rfind("/FileError/", 0) == 0) {
    return HirBuiltinCategory::Result;
  }
  if (leaf == "File" || leaf == "write" || leaf == "write_line" || leaf == "write_byte" ||
      leaf == "read_byte" || leaf == "close" || leaf == "flush" || leaf == "print" ||
      leaf == "print_line" || leaf == "print_error" || leaf == "print_line_error" ||
      resolvedName.rfind("/file/", 0) == 0 || resolvedName.rfind("/std/file/", 0) == 0) {
    return HirBuiltinCategory::FileIo;
  }
  if (leaf == "spawn" || leaf == "wait") {
    return HirBuiltinCategory::Concurrency;
  }
  std::string mathOut;
  if (parseMathName(resolvedName, mathOut, {ctx.hasMathImport}) &&
      (isMathFunctionName(mathOut) ||
       classifyMathName(resolvedName, mathOut, {ctx.hasMathImport}, MathFamily::Constant))) {
    return HirBuiltinCategory::Math;
  }
  if (resolvedName.rfind("/std/gpu/", 0) == 0 || leaf == "dispatch" || leaf == "buffer" ||
      leaf == "upload" || leaf == "readback" || leaf == "global_id_x" || leaf == "global_id_y" ||
      leaf == "global_id_z") {
    return HirBuiltinCategory::Gpu;
  }
  if (leaf == "at" || leaf == "at_unsafe" || leaf == "array" || leaf == "count" ||
      leaf == "capacity" || leaf == "contains" || leaf == "push" || leaf == "pop" ||
      leaf == "reserve" || leaf == "clear" || leaf == "remove_at" || leaf == "remove_swap" ||
      leaf == "insert" || leaf == "get" || leaf == "ref" || leaf == "tryAt") {
    return HirBuiltinCategory::Collection;
  }
  return HirBuiltinCategory::Intrinsic;
}

TypeId inferBuiltinCallTypeId(HirLowerContext &ctx,
                              const Expr &astExpr,
                              std::string_view resolvedName,
                              const std::vector<TypeId> &explicitTypeArgs,
                              const std::vector<HirExprId> &argIds) {
  const std::string rootedCallName = !resolvedName.empty() && resolvedName.front() == '/'
                                         ? std::string(resolvedName)
                                         : "/" + std::string(resolvedName);
  if (!astExpr.isMethodCall && explicitTypeArgs.size() == 1 &&
      collection_helpers::parseCollectionFamily(rootedCallName) ==
          collection_helpers::CollectionFamily::Soa) {
    // The construction `soa<T>(..)` is a `soa<T>`, whatever its first argument is.
    const TypeId soaTypeId = internResolvedTypeText(
        ctx,
        "soa<" + std::string(ctx.module.typeText(explicitTypeArgs.front())) + ">",
        ctx.currentNamespacePrefix);
    if (soaTypeId != InvalidTypeId) {
      return soaTypeId;
    }
  }
  if (astExpr.semanticNodeId != 0) {
    if (const auto tryIt = ctx.facts.tryByExprId.find(astExpr.semanticNodeId);
        tryIt != ctx.facts.tryByExprId.end() && tryIt->second != nullptr) {
      const auto &tf = *tryIt->second;
      const std::string text =
          resolveSemanticSymbol(ctx.semanticProgram, tf.valueType, tf.valueTypeId);
      if (const TypeId tid = lookupSemanticResultTypeId(
              ctx, text, tf.valueTypeIdTyped, ctx.currentNamespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
      return ctx.builtins.voidId;
    }
    if (const auto qIt = ctx.facts.queryByExprId.find(astExpr.semanticNodeId);
        qIt != ctx.facts.queryByExprId.end() && qIt->second != nullptr) {
      const auto &qf = *qIt->second;
      const std::string qText =
          resolveSemanticSymbol(ctx.semanticProgram, qf.queryTypeText, qf.queryTypeTextId);
      if (const TypeId tid =
              lookupSemanticResultTypeId(ctx, qText, qf.queryTypeId, ctx.currentNamespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
      const std::string bText =
          resolveSemanticSymbol(ctx.semanticProgram, qf.bindingTypeText, qf.bindingTypeTextId);
      if (const TypeId tid =
              lookupSemanticResultTypeId(ctx, bText, qf.bindingTypeId, ctx.currentNamespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
    if (const auto cIt = ctx.facts.collectionByExprId.find(astExpr.semanticNodeId);
        cIt != ctx.facts.collectionByExprId.end() && cIt->second != nullptr) {
      const auto &cf = *cIt->second;
      const std::string bText =
          resolveSemanticSymbol(ctx.semanticProgram, cf.bindingTypeText, cf.bindingTypeTextId);
      if (const TypeId tid =
              lookupSemanticResultTypeId(ctx, bText, cf.bindingTypeId, ctx.currentNamespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
    if (const auto bIt = ctx.facts.bindingByExprId.find(astExpr.semanticNodeId);
        bIt != ctx.facts.bindingByExprId.end() && bIt->second != nullptr) {
      const auto &bf = *bIt->second;
      const std::string bText =
          resolveSemanticSymbol(ctx.semanticProgram, bf.bindingTypeText, bf.bindingTypeTextId);
      if (const TypeId tid =
              lookupSemanticResultTypeId(ctx, bText, bf.bindingTypeId, ctx.currentNamespacePrefix);
          tid != InvalidTypeId) {
        return tid;
      }
    }
  }

  const std::string leaf = simpleBuiltinLeaf(resolvedName, ctx.hasMathImport);
  const HirExpr *arg0 = argIds.empty() ? nullptr : ctx.getExpr(argIds[0]);
  const HirExpr *arg1 = argIds.size() < 2 ? nullptr : ctx.getExpr(argIds[1]);
  const HirExpr *arg2 = argIds.size() < 3 ? nullptr : ctx.getExpr(argIds[2]);
  const TypeId type0 = arg0 != nullptr ? arg0->typeId : InvalidTypeId;
  const TypeId type1 = arg1 != nullptr ? arg1->typeId : InvalidTypeId;
  const TypeId type2 = arg2 != nullptr ? arg2->typeId : InvalidTypeId;

  if (leaf == "equal" || leaf == "not_equal" || leaf == "less_than" || leaf == "less_equal" ||
      leaf == "greater_than" || leaf == "greater_equal" || leaf == "and" || leaf == "or" ||
      leaf == "not" || leaf == "contains" || leaf == "is_nan" || leaf == "is_inf" ||
      leaf == "is_finite" || leaf == "eof" || leaf == "is_eof") {
    return ctx.builtins.boolId;
  }
  if (leaf == "free" || leaf == "drop" || leaf == "print" || leaf == "print_line" ||
      leaf == "print_error" || leaf == "print_line_error" || leaf == "push" || leaf == "pop" ||
      leaf == "reserve" || leaf == "clear" || leaf == "remove_at" || leaf == "remove_swap" ||
      leaf == "insert" || leaf == "dispatch" || leaf == "barrier" || leaf == "store" ||
      leaf == "close" || leaf == "flush" || leaf == "write" || leaf == "write_line" ||
      leaf == "write_byte") {
    return ctx.builtins.voidId;
  }
  if (leaf == "count" || leaf == "capacity" || leaf == "status" || leaf == "global_id_x" ||
      leaf == "global_id_y" || leaf == "global_id_z" || leaf == "local_id_x" ||
      leaf == "local_id_y" || leaf == "local_id_z" || leaf == "workgroup_id_x" ||
      leaf == "workgroup_id_y" || leaf == "workgroup_id_z") {
    return ctx.builtins.i32Id;
  }
  if (leaf == "why") {
    return ctx.builtins.stringId;
  }
  if (leaf == "convert" && !explicitTypeArgs.empty()) {
    return explicitTypeArgs.front();
  }
  if ((leaf == "alloc" || leaf == "reinterpret") && !explicitTypeArgs.empty()) {
    const SymbolId ptrBase = ctx.intern("Pointer");
    return ctx.module.types.intern(
        TypeKind::Pointer, ptrBase, {explicitTypeArgs.front()}, {}, ctx.module.symbols);
  }
  if (leaf == "location" && type0 != InvalidTypeId) {
    const TypeId target = unwrapTypeForFieldOrDeref(ctx, type0, false);
    const SymbolId ptrBase = ctx.intern("Pointer");
    return ctx.module.types.intern(TypeKind::Pointer, ptrBase, {target}, {}, ctx.module.symbols);
  }
  if (leaf == "dereference" && type0 != InvalidTypeId) {
    return unwrapTypeForFieldOrDeref(ctx, type0, true);
  }
  if (leaf == "move" || leaf == "take" || leaf == "borrow" || leaf == "realloc" ||
      leaf == "increment" || leaf == "decrement" || leaf == "negate" || leaf == "bit_not" ||
      leaf == "abs" || leaf == "sign" || leaf == "saturate") {
    return type0 != InvalidTypeId ? type0 : ctx.builtins.voidId;
  }
  if (leaf == "assign") {
    return type1 != InvalidTypeId ? type1 : (type0 != InvalidTypeId ? type0 : ctx.builtins.voidId);
  }
  if (leaf == "plus" || leaf == "minus" || leaf == "multiply" || leaf == "divide" ||
      leaf == "modulo" || leaf == "pow" || leaf == "min" || leaf == "max" || leaf == "bit_and" ||
      leaf == "bit_or" || leaf == "bit_xor" || leaf == "shl" || leaf == "shr") {
    return combineNumericTypeIds(ctx, type0, type1, arg0, arg1);
  }
  if (leaf == "clamp" || leaf == "lerp") {
    return combineNumericTypeIds(
        ctx, combineNumericTypeIds(ctx, type0, type1, arg0, arg1), type2, arg0, arg2);
  }
  if (leaf == "fma" && argIds.size() == 3) {
    return combineNumericTypeIds(
        ctx, combineNumericTypeIds(ctx, type0, type1, arg0, arg1), type2, arg0, arg2);
  }
  if (leaf == "array" && !explicitTypeArgs.empty()) {
    const SymbolId arrBase = ctx.intern("array");
    return ctx.module.types.intern(
        TypeKind::Array, arrBase, {explicitTypeArgs.front()}, {}, ctx.module.symbols);
  }
  if (leaf == "buffer" || leaf == "Buffer") {
    if (!explicitTypeArgs.empty()) {
      const SymbolId bufBase = ctx.intern("Buffer");
      return ctx.module.types.intern(
          TypeKind::Buffer, bufBase, {explicitTypeArgs.front()}, {}, ctx.module.symbols);
    }
  }
  if (leaf == "File" && !explicitTypeArgs.empty()) {
    const std::string modeText(ctx.module.typeText(explicitTypeArgs.front()));
    const TypeId fileTypeId =
        internResolvedTypeText(ctx, "File<" + modeText + ">", ctx.currentNamespacePrefix);
    const std::string errType = resolveScopedStructPath(ctx, "FileError", "/std/file");
    const TypeId errId = internResolvedTypeText(
        ctx, errType.empty() ? "FileError" : errType, ctx.currentNamespacePrefix);
    const SymbolId resBase = ctx.intern("Result");
    return ctx.module.types.intern(
        TypeKind::Result, resBase, {fileTypeId, errId}, {}, ctx.module.symbols, true);
  }
  if ((leaf == "at" || leaf == "at_unsafe" || leaf == "readback") && type0 != InvalidTypeId) {
    const TypeId unwrapped = unwrapTypeForFieldOrDeref(ctx, type0, false);
    if (const CanonicalType *ct = ctx.module.resolveType(unwrapped)) {
      if (ct->kind == TypeKind::String) {
        return ctx.builtins.i32Id;
      }
      if ((ct->kind == TypeKind::Array || ct->kind == TypeKind::ArgsPack ||
           ct->kind == TypeKind::Buffer) &&
          !ct->typeArgs.empty()) {
        if (leaf == "readback") {
          const SymbolId arrBase = ctx.intern("array");
          return ctx.module.types.intern(
              TypeKind::Array, arrBase, {ct->typeArgs.front()}, {}, ctx.module.symbols);
        }
        return ct->typeArgs.front();
      }
      if ((ct->kind == TypeKind::Struct || ct->kind == TypeKind::Named) && ct->typeArgs.empty()) {
        // The instance of the stdlib vector struct (the wait result of a vector task, say): its element is the
        // instance's template argument.
        if (const auto structIt =
                ctx.structDefIdByPath.find(extractStructPathFromTypeId(ctx, unwrapped));
            structIt != ctx.structDefIdByPath.end()) {
          const HirStruct *instance = ctx.module.findStruct(structIt->second);
          if (instance != nullptr && instance->specializationTypeArgs.size() == 1 &&
              ctx.module.resolveSymbol(instance->templateOriginPathId) ==
                  collection_paths::memberPath(collection_paths::kVectorFolder,
                                               collection_paths::kVectorTypeName)) {
            return instance->specializationTypeArgs.front();
          }
        }
      }
      if (ct->kind == TypeKind::Named && !ct->typeArgs.empty()) {
        const std::string_view baseName = ctx.module.resolveSymbol(ct->baseNameId);
        if (baseName == "vector") {
          return ct->typeArgs.front();
        }
        if ((baseName == "map" || baseName == "Map") && ct->typeArgs.size() >= 2) {
          return ct->typeArgs[1];
        }
      }
      if (ct->kind == TypeKind::Pointer && !ct->typeArgs.empty()) {
        return argIds.size() == 3 ? unwrapped : ct->typeArgs.front();
      }
    }
  }
  if (leaf == "try" && type0 != InvalidTypeId) {
    TypeId valType = InvalidTypeId;
    TypeId errType = InvalidTypeId;
    if (extractResultValueAndErrorTypes(ctx, type0, valType, errType)) {
      return valType != InvalidTypeId ? valType : ctx.builtins.voidId;
    }
  }
  if ((leaf == "map" || leaf == "map2") && argIds.size() >= 3) {
    const HirExpr *srcExpr = (arg0 != nullptr && std::holds_alternative<HirTypeRefExpr>(arg0->payload))
                                 ? arg1
                                 : arg0;
    const HirExpr *lambdaArg = ctx.getExpr(argIds.back());
    TypeId srcVal = InvalidTypeId;
    TypeId srcErr = InvalidTypeId;
    if (srcExpr != nullptr && extractResultValueAndErrorTypes(ctx, srcExpr->typeId, srcVal, srcErr) &&
        lambdaArg != nullptr) {
      if (const auto *lam = std::get_if<HirLambdaExpr>(&lambdaArg->payload)) {
        const bool hasVal = lam->resultTypeId != InvalidTypeId && lam->resultTypeId != ctx.builtins.voidId;
        return makeResultTypeId(ctx, lam->resultTypeId, srcErr, hasVal);
      }
    }
  }
  if (leaf == "and_then" && argIds.size() >= 3) {
    const HirExpr *srcExpr = (arg0 != nullptr && std::holds_alternative<HirTypeRefExpr>(arg0->payload))
                                 ? arg1
                                 : arg0;
    const HirExpr *lambdaArg = ctx.getExpr(argIds.back());
    TypeId srcVal = InvalidTypeId;
    TypeId srcErr = InvalidTypeId;
    if (srcExpr != nullptr && extractResultValueAndErrorTypes(ctx, srcExpr->typeId, srcVal, srcErr) &&
        lambdaArg != nullptr) {
      if (const auto *lam = std::get_if<HirLambdaExpr>(&lambdaArg->payload)) {
        TypeId lamVal = InvalidTypeId;
        TypeId lamErr = InvalidTypeId;
        if (extractResultValueAndErrorTypes(ctx, lam->resultTypeId, lamVal, lamErr)) {
          return makeResultTypeId(
              ctx, lamVal, lamErr != InvalidTypeId ? lamErr : srcErr, lamVal != InvalidTypeId);
        }
        if (lam->resultTypeId != InvalidTypeId) {
          return lam->resultTypeId;
        }
      }
    }
  }
  if ((leaf == "Result.ok" || leaf == "ok") && !argIds.empty() && type0 != InvalidTypeId) {
    const TypeId errId = internResolvedTypeText(ctx, "FileError", ctx.currentNamespacePrefix);
    const SymbolId resBase = ctx.intern("Result");
    return ctx.module.types.intern(
        TypeKind::Result, resBase, {type0, errId}, {}, ctx.module.symbols, true);
  }
  std::string mathOut;
  if (parseMathName(resolvedName, mathOut, {ctx.hasMathImport}) &&
      (isMathFunctionName(mathOut) || isMathFamilyName(MathFamily::Constant, mathOut))) {
    if (isMathFamilyName(MathFamily::Constant, mathOut)) {
      return ctx.builtins.f64Id;
    }
    if (type0 == ctx.builtins.f64Id) {
      return ctx.builtins.f64Id;
    }
    if (type0 == ctx.builtins.f32Id) {
      return ctx.builtins.f32Id;
    }
    return ctx.builtins.f64Id;
  }
  if (!explicitTypeArgs.empty()) {
    return explicitTypeArgs.front();
  }
  if (type0 != InvalidTypeId) {
    return type0;
  }
  return ctx.builtins.voidId;
}

} // namespace primec::hir_detail
