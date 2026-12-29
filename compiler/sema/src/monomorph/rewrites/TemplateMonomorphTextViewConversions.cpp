#include "monomorph/rewrites/TemplateMonomorphTextViewConversions.h"

#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"

#include "primec/semantics/ShaderDefinitions.h"
#include "primec/support/StdlibModuleDemand.h"

#include <cctype>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace primec {

namespace {

constexpr const char *StringViewPath = "/std/text/view/StringView";
constexpr const char *TextOfPath = "/std/text/view/textOf";
constexpr const char *StringPath = "/std/text/String";
constexpr const char *StringFromPath = "/std/text/stringFrom";

// The type name without its template arguments.
std::string baseTypeName(const std::string &typeName) {
  const std::string normalized = semantics::normalizeBindingTypeName(typeName);
  const size_t angle = normalized.find('<');
  return angle == std::string::npos ? normalized : normalized.substr(0, angle);
}

// Whether `typeName`, declared in `typeNamespace`, names the stdlib type at `path` whose short name is `leaf` (and not
// a user type of that name).
bool namesStdlibTextType(const std::string &typeName,
                         const std::string &typeNamespace,
                         const Context &ctx,
                         const char *path,
                         const char *leaf) {
  const std::string name = baseTypeName(typeName);
  if (name == path) {
    return true;
  }
  if (name != leaf) {
    return false;
  }
  // A type of that name in the declaring namespace or one around it comes first: a user's `/app/StringView`, or the
  // text module's own when one of its members names it by its short name.
  std::string scope = typeNamespace;
  while (!scope.empty()) {
    if (ctx.sourceDefs.count(scope + "/" + name) > 0) {
      return scope + "/" + name == path;
    }
    const size_t slash = scope.rfind('/');
    scope = slash == std::string::npos ? std::string() : scope.substr(0, slash);
  }
  // Otherwise the name comes from an import (`import /std/text/view/*`) or is a root type.
  return resolveStructLikeTypePathForTemplatedVectorFallback(name, typeNamespace, ctx) == path;
}

bool namesStringView(const std::string &typeName,
                     const std::string &typeNamespace,
                     const Context &ctx) {
  return namesStdlibTextType(typeName, typeNamespace, ctx, StringViewPath, "StringView");
}

bool isStringTyped(const semantics::BindingInfo &binding) {
  return binding.typeName == "string" && binding.typeTemplateArg.empty();
}

// The binding a name refers to, if it is a local or a parameter.
const semantics::BindingInfo *nameBinding(const Expr &arg, const ExpectedTypeScope &scope) {
  if (auto localIt = scope.locals.find(arg.name()); localIt != scope.locals.end()) {
    return &localIt->second;
  }
  for (const semantics::ParameterInfo &param : scope.params) {
    if (param.name == arg.name()) {
      return &param.binding;
    }
  }
  return nullptr;
}

// Whether `arg` is a `string`: a literal, a `string` local or parameter, or an expression whose type is `string`.
bool isStringValue(const Expr &arg, const ExpectedTypeScope &scope) {
  if (arg.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (arg.kind() == Expr::Kind::Name) {
    const semantics::BindingInfo *binding = nameBinding(arg, scope);
    return binding != nullptr && isStringTyped(*binding);
  }
  if (arg.kind() != Expr::Kind::Call || arg.isBinding || arg.isLambda || arg.isBraceConstructor ||
      arg.isSpread) {
    return false;
  }
  semantics::BindingInfo info;
  const bool inferred =
      inferBindingTypeForMonomorph(
          arg, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info) ||
      resolveIndexedElementBinding(arg,
                                   scope.params,
                                   scope.locals,
                                   scope.allowMathBare,
                                   scope.namespacePrefix,
                                   scope.ctx,
                                   info);
  return inferred && isStringTyped(info);
}

} // namespace

bool TextViewConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count(StringViewPath) > 0 && ctx.sourceDefs.count(TextOfPath) > 0;
}

bool TextViewConversion::mayBeTarget(const std::string &typeName) const {
  return expectedTypePathLeaf(baseTypeName(typeName)) == "StringView";
}

bool TextViewConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const {
  if (arg.isSpread) {
    return false;
  }
  if (arg.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (arg.kind() == Expr::Kind::Name) {
    const semantics::BindingInfo *binding = nameBinding(arg, scope);
    return binding != nullptr && isStringTyped(*binding);
  }
  // A call may return a `string`; its type is inferred once the callee is known to expect a StringView.
  return arg.kind() == Expr::Kind::Call && !arg.isBinding && !arg.isLambda &&
         !arg.isBraceConstructor;
}

bool TextViewConversion::convert(Expr &arg,
                                 const std::vector<const ExpectedType *> &expected,
                                 const ExpectedTypeScope &scope,
                                 std::string &) const {
  if (expected.empty()) {
    return true;
  }
  // Every candidate callee must be known. A same-arity overload that takes the `string` as it is keeps the argument
  // unconverted: the exact match wins, and overload selection, which cannot type a nested `textOf(...)` call by a
  // `string` parameter, is not changed. Otherwise the argument converts when some candidate takes a StringView
  // there, and the overloads that take another type drop out of the call.
  bool takesStringView = false;
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty()) {
      return true;
    }
    if (baseTypeName(type->type.name) == "string") {
      return true;
    }
    if (namesStringView(type->type.name, type->typeNamespace, scope.ctx)) {
      takesStringView = true;
    }
  }
  if (!takesStringView) {
    return true;
  }
  if (!isStringValue(arg, scope)) {
    return true;
  }
  Expr view;
  view.setKind(Expr::Kind::Call);
  view.setName(TextOfPath);
  view.setSourceName("textOf");
  view.setNamespacePrefix(scope.namespacePrefix);
  view.sourceLine = arg.sourceLine;
  view.sourceColumn = arg.sourceColumn;
  view.mutableArgs().push_back(std::move(arg));
  view.mutableArgNames().push_back(std::nullopt);
  arg = std::move(view);
  return true;
}

bool OwnedTextConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count(StringPath) > 0;
}

bool OwnedTextConversion::mayBeTarget(const std::string &typeName) const {
  return expectedTypePathLeaf(baseTypeName(typeName)) == "String";
}

bool OwnedTextConversion::skipsConstructor(const std::string &structName) const {
  return structName == StringPath;
}

bool OwnedTextConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const {
  return !arg.isSpread && (arg.kind() == Expr::Kind::StringLiteral ||
                           (arg.kind() == Expr::Kind::Name && nameBinding(arg, scope) != nullptr &&
                            isStringTyped(*nameBinding(arg, scope))));
}

bool OwnedTextConversion::convert(Expr &arg,
                                  const std::vector<const ExpectedType *> &expected,
                                  const ExpectedTypeScope &scope,
                                  std::string &error) const {
  if (expected.empty() || !mayConvert(arg, scope)) {
    return true;
  }
  // Every candidate must take a String there; an overload that takes the `string` as it is wins.
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty() ||
        !namesStdlibTextType(
            type->type.name, type->typeNamespace, scope.ctx, StringPath, "String")) {
      return true;
    }
  }
  if (scope.ctx.sourceDefs.count(StringFromPath) == 0) {
    requestStdlibModule(StringFromPath);
    error = "String from text needs " + std::string(StringFromPath) + "; import /std/text/*";
    return false;
  }
  Expr copy;
  copy.setKind(Expr::Kind::Call);
  copy.setName(StringFromPath);
  copy.setSourceName("stringFrom");
  copy.setNamespacePrefix(scope.namespacePrefix);
  copy.sourceLine = arg.sourceLine;
  copy.sourceColumn = arg.sourceColumn;
  copy.mutableArgs().push_back(std::move(arg));
  copy.mutableArgNames().push_back(std::nullopt);
  arg = std::move(copy);
  return true;
}

namespace {

constexpr const char *CStrPath = "/std/ffi/cStr";
constexpr const char *CStrOptPath = "/std/ffi/cStrOpt";
constexpr const char *CStrOptOfPath = "/std/ffi/cStrOptOf";

// The conversion function (`cPtrLen`, `cLenPtr`, ...) of a byte-slice parameter type, or empty.
std::string slicePairFunction(const std::string &leaf) {
  if (leaf == "c_ptr_len" || leaf == "CPtrLen") {
    return "cPtrLen";
  }
  if (leaf == "c_len_ptr" || leaf == "CLenPtr") {
    return "cLenPtr";
  }
  if (leaf == "c_ptr_len_int" || leaf == "CPtrLenInt") {
    return "cPtrLenInt";
  }
  if (leaf == "c_len_ptr_int" || leaf == "CLenPtrInt") {
    return "cLenPtrInt";
  }
  return "";
}

// "c_str" for the declared type names of `c_str` and `CStr`, "c_str_opt" for `c_str_opt` and `CStrOpt`, else empty.
std::string cStringTarget(const std::string &typeName) {
  const std::string leaf = expectedTypePathLeaf(baseTypeName(typeName));
  if (leaf == "c_str" || leaf == "CStr") {
    return "c_str";
  }
  if (leaf == "c_str_opt" || leaf == "CStrOpt") {
    return "c_str_opt";
  }
  return slicePairFunction(leaf);
}

Expr callOf(const char *path, const char *sourceName, Expr arg, const ExpectedTypeScope &scope) {
  Expr call;
  call.setKind(Expr::Kind::Call);
  call.setName(path);
  call.setSourceName(sourceName);
  call.setNamespacePrefix(scope.namespacePrefix);
  call.sourceLine = arg.sourceLine;
  call.sourceColumn = arg.sourceColumn;
  call.mutableArgs().push_back(std::move(arg));
  call.mutableArgNames().push_back(std::nullopt);
  return call;
}

} // namespace

bool CStringConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count(CStrPath) > 0 && ctx.sourceDefs.count(TextOfPath) > 0;
}

bool CStringConversion::mayBeTarget(const std::string &typeName) const {
  return !cStringTarget(typeName).empty();
}

bool CStringConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &) const {
  return !arg.isSpread && !arg.isLambda && !arg.isBinding;
}

bool CStringConversion::convert(Expr &arg,
                                const std::vector<const ExpectedType *> &expected,
                                const ExpectedTypeScope &scope,
                                std::string &) const {
  if (expected.size() != 1 || expected.front() == nullptr || !mayConvert(arg, scope)) {
    return true;
  }
  const std::string target = cStringTarget(expected.front()->type.name);
  if (target.empty()) {
    return true;
  }
  // Already converted by hand.
  if (arg.kind() == Expr::Kind::Call && !arg.isMethodCall &&
      (expectedTypePathLeaf(arg.name()) == "cStr" ||
       expectedTypePathLeaf(arg.name()) == "cStrOpt")) {
    return true;
  }
  if (target.find("Ptr") == std::string::npos && isStringValue(arg, scope)) {
    Expr view = callOf(TextOfPath, "textOf", std::move(arg), scope);
    arg = callOf(target == "c_str" ? CStrPath : CStrOptOfPath,
                 target == "c_str" ? "cStr" : "cStrOptOf",
                 std::move(view),
                 scope);
    return true;
  }
  // A StringView value for c_str, a Maybe<StringView> value for c_str_opt; any other type is left to the type check.
  semantics::BindingInfo info;
  bool inferred = false;
  if (arg.kind() == Expr::Kind::Name) {
    if (const semantics::BindingInfo *binding = nameBinding(arg, scope)) {
      info = *binding;
      inferred = true;
    }
  } else if (arg.kind() == Expr::Kind::Call && !arg.isBraceConstructor) {
    inferred = inferBindingTypeForMonomorph(
        arg, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info);
  }
  if (!inferred && target == "c_str_opt" && arg.kind() == Expr::Kind::Call && !arg.isMethodCall) {
    // `none<StringView>()` and `some<StringView>(...)` are Maybes whose type inference does not reach.
    const std::string callee = expectedTypePathLeaf(arg.name());
    if ((callee == "none" || callee == "some") && !arg.templateArgs().empty()) {
      arg = callOf(CStrOptPath, "cStrOpt", std::move(arg), scope);
    }
    return true;
  }
  if (!inferred) {
    return true;
  }
  const std::string leaf = expectedTypePathLeaf(baseTypeName(info.typeName));
  // A monomorphized instance keeps its template name as a prefix (`ReadSlice__t...`).
  const bool readSlice = leaf == "ReadSlice" || leaf.rfind("ReadSlice__t", 0) == 0;
  const bool writeSlice = leaf == "WriteSlice" || leaf.rfind("WriteSlice__t", 0) == 0;
  if (target.rfind("c", 0) == 0 && target.find("Ptr") != std::string::npos &&
      (readSlice || writeSlice)) {
    const std::string function = target + (writeSlice ? "Mut" : "");
    arg = callOf(("/std/ffi/" + function).c_str(), function.c_str(), std::move(arg), scope);
  } else if (target == "c_str" && leaf == "StringView") {
    arg = callOf(CStrPath, "cStr", std::move(arg), scope);
  } else if (target == "c_str_opt" && leaf == "Maybe") {
    arg = callOf(CStrOptPath, "cStrOpt", std::move(arg), scope);
  }
  return true;
}

namespace {

// `CFn0` .. `CFn3`, as a declared name or a monomorphized instance of one.
bool isCFunctionTypeName(const std::string &typeName) {
  const std::string leaf = expectedTypePathLeaf(typeName);
  return leaf.size() >= 4 && leaf.compare(0, 3, "CFn") == 0 && leaf[3] >= '0' && leaf[3] <= '3';
}

} // namespace

bool CFunctionConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count("/std/ffi/CFn0") > 0;
}

bool CFunctionConversion::mayBeTarget(const std::string &typeName) const {
  return isCFunctionTypeName(typeName);
}

bool CFunctionConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &) const {
  return !arg.isSpread && !arg.isBinding;
}

bool CFunctionConversion::convert(Expr &arg,
                                  const std::vector<const ExpectedType *> &expected,
                                  const ExpectedTypeScope &scope,
                                  std::string &error) const {
  if (expected.size() != 1 || expected.front() == nullptr || !mayConvert(arg, scope) ||
      !isCFunctionTypeName(expected.front()->type.name)) {
    return true;
  }
  if (arg.isLambda) {
    error = arg.lambdaCaptures().empty()
                ? "a C callback cannot be a lambda: pass the address of a named function (a "
                  "[function_address(\"/name\")] definition)"
                : "a C callback cannot capture: it has no state to hold the captured values (a C "
                  "function pointer "
                  "is the address of a named function)";
    return false;
  }
  semantics::BindingInfo info;
  const bool inferred =
      arg.kind() == Expr::Kind::Name
          ? (nameBinding(arg, scope) != nullptr && ((info = *nameBinding(arg, scope)), true))
          : (arg.kind() == Expr::Kind::Call &&
             inferBindingTypeForMonomorph(
                 arg, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info));
  if ((inferred && info.typeName.find("__lambda") != std::string::npos) ||
      (arg.kind() == Expr::Kind::Call && arg.name().find("__lambda") != std::string::npos)) {
    error =
        "a C callback cannot be a lambda or closure: it has no state to hold its captures, and a C "
        "function "
        "pointer is the address of a named function (a [function_address(\"/name\")] definition)";
    return false;
  }
  if (arg.kind() != Expr::Kind::Call || arg.isBraceConstructor || arg.isMethodCall || !inferred ||
      info.typeName != "u64") {
    return true;
  }
  Expr construct;
  construct.setKind(Expr::Kind::Call);
  construct.isBraceConstructor = true;
  construct.setName(expected.front()->type.name);
  construct.setNamespacePrefix(scope.namespacePrefix);
  construct.sourceLine = arg.sourceLine;
  construct.sourceColumn = arg.sourceColumn;
  construct.mutableTemplateArgs() = expected.front()->type.templateArgs;
  construct.mutableArgs().push_back(std::move(arg));
  construct.mutableArgNames().push_back(std::string("address"));
  arg = std::move(construct);
  return true;
}

namespace {

bool isShaderHandleTypeName(const std::string &typeName, ShaderStageKind &stageOut) {
  const std::string normalized = baseTypeName(typeName);
  const std::string leaf = expectedTypePathLeaf(normalized);
  if (leaf == "VertexShader" &&
      (normalized == "VertexShader" || normalized == "/std/gfx/VertexShader")) {
    stageOut = ShaderStageKind::Vertex;
    return true;
  }
  if (leaf == "FragmentShader" &&
      (normalized == "FragmentShader" || normalized == "/std/gfx/FragmentShader")) {
    stageOut = ShaderStageKind::Fragment;
    return true;
  }
  return false;
}

std::string resolveShaderCandidatePath(const Expr &arg, const ExpectedTypeScope &scope) {
  const std::string &name = arg.name();
  if (name.empty()) {
    return {};
  }
  if (name.front() == '/') {
    return scope.ctx.sourceDefs.count(name) > 0 ? name : std::string{};
  }
  std::string prefix = scope.namespacePrefix;
  while (true) {
    const std::string candidate = prefix.empty() ? ("/" + name) : (prefix + "/" + name);
    if (scope.ctx.sourceDefs.count(candidate) > 0) {
      return candidate;
    }
    if (prefix.empty()) {
      break;
    }
    const std::size_t slash = prefix.find_last_of('/');
    prefix = (slash == std::string::npos || slash == 0) ? std::string{} : prefix.substr(0, slash);
  }
  auto aliasIt = scope.ctx.importAliases.find(name);
  if (aliasIt != scope.ctx.importAliases.end() && scope.ctx.sourceDefs.count(aliasIt->second) > 0) {
    return aliasIt->second;
  }
  return {};
}

std::string sanitizeShaderGetterSuffix(const std::string &path) {
  std::string out;
  out.reserve(path.size());
  for (char ch : path) {
    if (std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_') {
      out.push_back(ch);
    } else {
      out.push_back('_');
    }
  }
  return out;
}

} // namespace

bool ShaderConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count("/std/gfx/VertexShader") > 0 ||
         ctx.sourceDefs.count("/std/gfx/FragmentShader") > 0;
}

bool ShaderConversion::mayBeTarget(const std::string &typeName) const {
  ShaderStageKind stage = ShaderStageKind::None;
  return isShaderHandleTypeName(typeName, stage);
}

bool ShaderConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &) const {
  return !arg.isSpread && !arg.isBinding;
}

bool ShaderConversion::convert(Expr &arg,
                               const std::vector<const ExpectedType *> &expected,
                               const ExpectedTypeScope &scope,
                               std::string &error) const {
  ShaderStageKind wantStage = ShaderStageKind::None;
  if (expected.size() != 1 || expected.front() == nullptr || !mayConvert(arg, scope) ||
      !isShaderHandleTypeName(expected.front()->type.name, wantStage)) {
    return true;
  }
  if (arg.isLambda) {
    error = "a shader argument cannot be a lambda: pass a named [shader(vertex)] or "
            "[shader(fragment)] function";
    return false;
  }
  if (arg.kind() != Expr::Kind::Name) {
    return true;
  }
  if (nameBinding(arg, scope) != nullptr) {
    return true;
  }
  const std::string targetPath = resolveShaderCandidatePath(arg, scope);
  if (targetPath.empty()) {
    return true;
  }
  const Definition &targetDef = scope.ctx.sourceDefs.at(targetPath);
  const ShaderStageKind actualStage = shaderStageKind(targetDef);
  const std::string expectedLabel =
      wantStage == ShaderStageKind::Vertex ? "[shader(vertex)]" : "[shader(fragment)]";
  if (actualStage != wantStage) {
    error = "shader argument '" + targetPath + "' must be marked " + expectedLabel;
    return false;
  }
  const std::string getterName = "__ps_shader_addr_" + sanitizeShaderGetterSuffix(targetPath);
  const std::string getterPath = "/" + getterName;
  if (scope.ctx.outputPaths.count(getterPath) == 0) {
    Definition getter;
    getter.name = getterName;
    getter.fullPath = getterPath;
    getter.namespacePrefix = "";
    getter.sourceLine = arg.sourceLine;
    getter.sourceColumn = arg.sourceColumn;

    Transform addr;
    addr.name = "function_address";
    addr.arguments.push_back("\"" + targetPath + "\"utf8");
    getter.transforms.push_back(std::move(addr));

    Transform ret;
    ret.name = "return";
    ret.templateArgs.push_back("u64");
    getter.transforms.push_back(std::move(ret));

    Transform eff;
    eff.name = "effects";
    getter.transforms.push_back(std::move(eff));

    scope.ctx.outputPaths.insert(getterPath);
    scope.ctx.sourceDefs.emplace(getterPath, getter);
    scope.ctx.sourceDefsFamilyPathIndexValid = false;
    scope.ctx.outputDefs.push_back(std::move(getter));
  }

  Expr addrCall;
  addrCall.setKind(Expr::Kind::Call);
  addrCall.setName(getterPath);
  addrCall.setNamespacePrefix("");
  addrCall.sourceLine = arg.sourceLine;
  addrCall.sourceColumn = arg.sourceColumn;

  Expr construct;
  construct.setKind(Expr::Kind::Call);
  construct.isBraceConstructor = true;
  construct.setName(wantStage == ShaderStageKind::Vertex ? "/std/gfx/VertexShader"
                                                         : "/std/gfx/FragmentShader");
  construct.setNamespacePrefix("");
  construct.sourceLine = arg.sourceLine;
  construct.sourceColumn = arg.sourceColumn;
  construct.mutableArgs().push_back(std::move(addrCall));
  construct.mutableArgNames().push_back(std::string("handle"));
  arg = std::move(construct);
  return true;
}

} // namespace primec
