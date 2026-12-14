#pragma once

#include "primec/support/TypeText.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

constexpr const char *kGpuGlobalIdXName = "__gpu_global_id_x";
constexpr const char *kGpuGlobalIdYName = "__gpu_global_id_y";
constexpr const char *kGpuGlobalIdZName = "__gpu_global_id_z";
constexpr int32_t kVectorLocalDynamicCapacityLimit = 1024;
std::string vectorLocalCapacityLimitExceededMessage();
std::string vectorReserveExceedsLocalCapacityLimitMessage();
std::string collectionLiteralExceedsLocalCapacityLimitMessage();
std::string vectorPushAllocationFailedMessage();
std::string vectorReserveAllocationFailedMessage();
std::string specializedCollectionVectorRecordPathForElementType(
    const std::string &elementTypeText);
// The struct path of `soa<T>` for the element type text `T`: the stdlib specialization of the program being lowered
// (see ScopedSoaVectorSpecializations), else a path hashed from the text alone.
std::string specializedExperimentalSoaVectorStructPathForElementType(
    const std::string &elementTypeText);

// The `soa<T>` specializations of one program, installed for the duration of its lowering (lowerer-scoped, per
// thread): a `soa<Particle>` local, parameter and field then name the record the stdlib helpers take and destroy.
// The template arguments of a specialization are spelled as semantics resolved them (`Particle` at the root,
// `/geo/Particle` for a `Particle` named inside `geo`); a bare name the lowerer sees without its namespace matches
// the one specialization whose element leaf it is.
struct ScopedSoaVectorSpecializations {
  explicit ScopedSoaVectorSpecializations(const Program &program);
  ~ScopedSoaVectorSpecializations();
  ScopedSoaVectorSpecializations(const ScopedSoaVectorSpecializations &) = delete;
  ScopedSoaVectorSpecializations &operator=(const ScopedSoaVectorSpecializations &) = delete;

private:
  std::vector<std::pair<std::string, std::string>> previous_;
};

// How the lowerer resolves a struct name to its path (name, namespace prefix, resolved path), installed for the
// duration of one lowering (per thread): the record path of a `vector<T>` is hashed from the element spelled as the
// resolved path, so `vector<String>` and `vector</std/text/String>` name one record.
using VectorElementResolveFn =
    std::function<bool(const std::string &, const std::string &, std::string &)>;
void setVectorElementStructResolver(VectorElementResolveFn resolver);
struct ScopedVectorElementResolver {
  ScopedVectorElementResolver();
  ~ScopedVectorElementResolver();
  ScopedVectorElementResolver(const ScopedVectorElementResolver &) = delete;
  ScopedVectorElementResolver &operator=(const ScopedVectorElementResolver &) = delete;
};

bool isSimpleCallName(const Expr &expr, const char *nameToMatch);
// TODO-5288: single shared implementation for this stage - see
// IrLowererBuiltinNameHelpers.cpp for the definition and its guard notes.
bool resolvesKeyValueHelperSurfacePath(std::string_view path);
bool isBuiltinClassifiedMethodCallTarget(const std::string &semanticTarget, const Expr &callExpr);
bool isFileHandleCall(const Expr &expr);
bool isReturnCall(const Expr &expr);
bool isIfCall(const Expr &expr);
bool isMatchCall(const Expr &expr);
bool isLoopCall(const Expr &expr);
bool isWhileCall(const Expr &expr);
bool isForCall(const Expr &expr);
bool isRepeatCall(const Expr &expr);
bool isBlockCall(const Expr &expr);

bool hasNamedArguments(const std::vector<std::optional<std::string>> &argNames);

bool lowerMatchToIf(const Expr &expr, Expr &out, std::string &error);

enum class PrintTarget { Out, Err };

struct PrintBuiltin {
  PrintTarget target = PrintTarget::Out;
  bool newline = false;
  std::string name;
};

struct PathSpaceBuiltin {
  std::string name;
  size_t argumentCount = 0;
};

bool getPrintBuiltin(const Expr &expr, PrintBuiltin &out);
bool getPathSpaceBuiltin(const Expr &expr, PathSpaceBuiltin &out);

bool getBuiltinOperatorName(const Expr &expr, std::string &out);
bool getBuiltinComparisonName(const Expr &expr, std::string &out);
bool getBuiltinClampName(const Expr &expr, bool allowBare);
bool getBuiltinMinMaxName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinLerpName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinFmaName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinHypotName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinCopysignName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinAngleName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinTrigName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinTrig2Name(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinArcTrigName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinHyperbolicName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinArcHyperbolicName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinExpName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinLogName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinAbsSignName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinSaturateName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinPowName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinMathPredicateName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinRoundingName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinRootName(const Expr &expr, std::string &out, bool allowBare);
bool getBuiltinConvertName(const Expr &expr);
bool getBuiltinMemoryName(const Expr &expr, std::string &out);
bool getBuiltinGpuName(const Expr &expr, std::string &out);
bool getBuiltinArrayAccessName(const Expr &expr, std::string &out);
bool getBuiltinPointerName(const Expr &expr, std::string &out);
bool getBuiltinCollectionName(const Expr &expr, std::string &out);
bool getExperimentalVectorConstructorElementTypeAlias(const Expr &expr,
                                                      std::string &out);
bool getExperimentalVectorConstructorElementTypeAliasFromPath(
    std::string path,
    std::string &out);
// `primec::splitTemplateTypeName` with the cases that can never split answered without its memo lookup: no `<`, a
// leading `<` or a text that does not end in `>` fail there too and leave the whole text as the base.
inline bool splitTemplateTypeName(const std::string &text, std::string &base, std::string &arg) {
  const std::size_t open = text.find('<');
  if (open == std::string::npos || open == 0 || text.back() != '>') {
    base = text;
    arg.clear();
    return false;
  }
  return primec::splitTemplateTypeName(text, base, arg);
}

} // namespace primec::ir_lowerer
