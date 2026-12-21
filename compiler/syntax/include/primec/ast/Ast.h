#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "primec/support/TransformPhase.h"

namespace primec {

template <typename T> class IndirectBox {
public:
  IndirectBox() = default;
  IndirectBox(const IndirectBox &other)
      : ptr_(other.ptr_ ? std::make_unique<T>(*other.ptr_) : nullptr) {
  }
  IndirectBox &operator=(const IndirectBox &other) {
    if (this == &other) {
      return *this;
    }
    if (!other.ptr_) {
      ptr_.reset();
    } else if (ptr_) {
      *ptr_ = *other.ptr_;
    } else {
      ptr_ = std::make_unique<T>(*other.ptr_);
    }
    return *this;
  }
  IndirectBox(IndirectBox &&) noexcept = default;
  IndirectBox &operator=(IndirectBox &&) noexcept = default;
  ~IndirectBox() = default;

  bool hasValue() const noexcept {
    return ptr_ != nullptr;
  }
  explicit operator bool() const noexcept {
    return ptr_ != nullptr;
  }
  const T *get() const noexcept {
    return ptr_.get();
  }
  T *get() noexcept {
    return ptr_.get();
  }
  T &ensure() {
    if (!ptr_) {
      ptr_ = std::make_unique<T>();
    }
    return *ptr_;
  }
  void reset() noexcept {
    ptr_.reset();
  }
  const T &operator*() const {
    return *ptr_;
  }
  T &operator*() {
    return *ptr_;
  }
  const T *operator->() const {
    return ptr_.get();
  }
  T *operator->() {
    return ptr_.get();
  }

private:
  std::unique_ptr<T> ptr_;
};

enum class TemplateArgumentKind { Type, Integer, Symbol, Unsupported };
enum class RequirementPredicateKind { Relation, PredicateCall, Unsupported };
enum class RequirementPredicateOperandKind {
  TypeFact,
  Value,
  CompileTimeSymbol,
  LiteralCompileTimeArgument,
  UnsupportedRuntimeOnlyExpression,
};
enum class RequirementPredicateEvaluationOutcome {
  Satisfied,
  Unsatisfied,
  InvalidEvaluation,
};

struct TemplateArgument {
  TemplateArgumentKind kind = TemplateArgumentKind::Type;
  std::string text;
  uint64_t integerValue = 0;
  // Where the argument starts in the source (0 when it was not parsed from source text): a diagnostic about the type
  // an argument names points at it.
  int sourceLine = 0;
  int sourceColumn = 0;

  static TemplateArgument type(std::string value) {
    TemplateArgument arg;
    arg.kind = TemplateArgumentKind::Type;
    arg.text = std::move(value);
    return arg;
  }

  static TemplateArgument integer(std::string value, uint64_t parsedValue) {
    TemplateArgument arg;
    arg.kind = TemplateArgumentKind::Integer;
    arg.text = std::move(value);
    arg.integerValue = parsedValue;
    return arg;
  }

  static TemplateArgument symbol(std::string value) {
    TemplateArgument arg;
    arg.kind = TemplateArgumentKind::Symbol;
    arg.text = std::move(value);
    return arg;
  }

  static TemplateArgument unsupported(std::string value) {
    TemplateArgument arg;
    arg.kind = TemplateArgumentKind::Unsupported;
    arg.text = std::move(value);
    return arg;
  }
};

inline TemplateArgument templateArgumentAt(const std::vector<std::string> &texts,
                                           const std::vector<TemplateArgument> &details,
                                           size_t index) {
  if (index < details.size()) {
    return details[index];
  }
  if (index < texts.size()) {
    return TemplateArgument::type(texts[index]);
  }
  return {};
}

struct Transform {
  std::string name;
  std::vector<std::string> templateArgs = {};
  std::vector<TemplateArgument> templateArgDetails = {};
  std::vector<std::string> arguments = {};
  struct RequirementPredicateOperand {
    RequirementPredicateOperandKind kind =
        RequirementPredicateOperandKind::UnsupportedRuntimeOnlyExpression;
    std::string text = {};
    std::string stableHandle = {};
    int sourceLine = 0;
    int sourceColumn = 0;
  };
  struct RequirementPredicate {
    RequirementPredicateKind kind = RequirementPredicateKind::Unsupported;
    std::string predicateName = {};
    std::string relationOperator = {};
    std::string sourceText = {};
    std::vector<RequirementPredicateOperand> operands = {};
    RequirementPredicateEvaluationOutcome evaluationOutcome =
        RequirementPredicateEvaluationOutcome::InvalidEvaluation;
    std::string evaluationDiagnostic = {};
    int sourceLine = 0;
    int sourceColumn = 0;
  };
  std::vector<RequirementPredicate> requirementPredicates = {};
  TransformPhase phase = TransformPhase::Auto;
  std::string resolvedPath = {};
  bool isAstTransformHook = false;
  bool isPackExpansion = false;
  int sourceLine = 0;
  int sourceColumn = 0;
};

struct Expr;
struct ExprCallColdPayload;
struct ExprCallPayload;

struct ExprLiteralPayload {
  uint64_t literalValue = 0;
};
struct ExprBoolPayload {};
struct ExprFloatPayload {
  std::string floatValue;
};
struct ExprStringPayload {
  std::string stringValue;
};
struct ExprNameColdPayload {
  std::string sourceName;
  std::vector<Transform> transforms;
};
struct ExprNamePayload {
  std::string name;
  std::string namespacePrefix;
  IndirectBox<ExprNameColdPayload> cold;
};

struct Expr {
  enum class Kind : uint8_t {
    Literal = 0,
    BoolLiteral = 1,
    FloatLiteral = 2,
    StringLiteral = 3,
    Call = 4,
    Name = 5
  };
  // A plain literal wider than `i32` keeps its value; it must be retyped by an expected `i64` or `u64`, or validation
  // reports `integer literal out of range`. BeyondI64 is a positive value above the `i64` maximum (`literalValue`
  // holds it unsigned). Only set together with `hasImplicitSuffix`; not printed in dumps.
  enum class WideLiteral : uint8_t { None = 0, BeyondI32 = 1, BeyondI64 = 2 };

  using LiteralPayload = ExprLiteralPayload;
  using BoolPayload = ExprBoolPayload;
  using FloatPayload = ExprFloatPayload;
  using StringPayload = ExprStringPayload;
  using NameColdPayload = ExprNameColdPayload;
  using NamePayload = ExprNamePayload;
  using CallColdPayload = ExprCallColdPayload;
  using CallPayload = ExprCallPayload;
  using Payload = std::variant<LiteralPayload,
                               BoolPayload,
                               FloatPayload,
                               StringPayload,
                               IndirectBox<CallPayload>,
                               NamePayload>;

  inline Expr();
  inline explicit Expr(Kind initialKind);
  inline Expr(const Expr &other);
  inline Expr &operator=(const Expr &other);
  inline Expr(Expr &&other) noexcept;
  inline Expr &operator=(Expr &&other) noexcept;
  inline ~Expr();

  Kind kind() const noexcept {
    return static_cast<Kind>(payload_.index());
  }
  bool isLiteral() const noexcept {
    return kind() == Kind::Literal;
  }
  bool isBoolLiteral() const noexcept {
    return kind() == Kind::BoolLiteral;
  }
  bool isFloatLiteral() const noexcept {
    return kind() == Kind::FloatLiteral;
  }
  bool isStringLiteral() const noexcept {
    return kind() == Kind::StringLiteral;
  }
  bool isCall() const noexcept {
    return kind() == Kind::Call;
  }
  bool isName() const noexcept {
    return kind() == Kind::Name;
  }

  inline Kind setKind(Kind nextKind);

  // Canonical type name of an integer literal: the signedness and `intWidth` (8, 16, 32 or 64) name it.
  const char *integerTypeName() const {
    if (isUnsigned) {
      switch (intWidth) {
      case 8:
        return "u8";
      case 16:
        return "u16";
      case 32:
        return "u32";
      default:
        return "u64";
      }
    }
    switch (intWidth) {
    case 8:
      return "i8";
    case 16:
      return "i16";
    case 64:
      return "i64";
    default:
      return "i32";
    }
  }

  uint64_t literalValue() const noexcept {
    if (const auto *lit = std::get_if<LiteralPayload>(&payload_)) {
      return lit->literalValue;
    }
    return 0;
  }
  uint64_t setLiteralValue(uint64_t value) noexcept {
    assert(isLiteral());
    if (auto *lit = std::get_if<LiteralPayload>(&payload_)) {
      lit->literalValue = value;
      return lit->literalValue;
    }
    return 0;
  }
  uint64_t &mutableLiteralValue() {
    assert(isLiteral());
    return std::get<LiteralPayload>(payload_).literalValue;
  }

  const std::string &floatValue() const noexcept {
    if (const auto *flt = std::get_if<FloatPayload>(&payload_)) {
      return flt->floatValue;
    }
    return emptyString();
  }
  const std::string &setFloatValue(std::string value) {
    assert(isFloatLiteral());
    auto &flt = std::get<FloatPayload>(payload_).floatValue;
    flt = std::move(value);
    return flt;
  }
  std::string &mutableFloatValue() {
    assert(isFloatLiteral());
    return std::get<FloatPayload>(payload_).floatValue;
  }

  const std::string &stringValue() const noexcept {
    if (const auto *str = std::get_if<StringPayload>(&payload_)) {
      return str->stringValue;
    }
    return emptyString();
  }
  const std::string &setStringValue(std::string value) {
    assert(isStringLiteral());
    auto &str = std::get<StringPayload>(payload_).stringValue;
    str = std::move(value);
    return str;
  }
  std::string &mutableStringValue() {
    assert(isStringLiteral());
    return std::get<StringPayload>(payload_).stringValue;
  }

  inline const std::string &name() const noexcept;
  inline const std::string &setName(std::string value);
  inline std::string &mutableName();

  inline const std::string &sourceName() const noexcept;
  inline const std::string &setSourceName(std::string value);
  inline std::string &mutableSourceName();

  inline const std::string &namespacePrefix() const noexcept;
  inline const std::string &setNamespacePrefix(std::string value);
  inline std::string &mutableNamespacePrefix();

  inline const std::string &resolvedCallPath() const noexcept;
  inline const std::string &setResolvedCallPath(std::string value);
  inline std::string &mutableResolvedCallPath();

  inline const std::vector<Expr> &args() const noexcept;
  inline std::vector<Expr> &mutableArgs();
  inline std::span<Expr> mutableArgsSpan() noexcept;

  inline const std::vector<std::optional<std::string>> &argNames() const noexcept;
  inline std::vector<std::optional<std::string>> &mutableArgNames();
  inline std::span<std::optional<std::string>> mutableArgNamesSpan() noexcept;

  inline const std::vector<Expr> &bodyArguments() const noexcept;
  inline std::vector<Expr> &mutableBodyArguments();
  inline std::span<Expr> mutableBodyArgumentsSpan() noexcept;

  inline const std::vector<std::string> &templateArgs() const noexcept;
  inline std::vector<std::string> &mutableTemplateArgs();
  inline std::span<std::string> mutableTemplateArgsSpan() noexcept;

  inline const std::vector<TemplateArgument> &templateArgDetails() const noexcept;
  inline std::vector<TemplateArgument> &mutableTemplateArgDetails();
  inline std::span<TemplateArgument> mutableTemplateArgDetailsSpan() noexcept;

  inline const std::vector<Transform> &transforms() const noexcept;
  inline std::vector<Transform> &mutableTransforms();
  inline std::span<Transform> mutableTransformsSpan() noexcept;

  inline const std::vector<std::string> &lambdaCaptures() const noexcept;
  inline std::vector<std::string> &mutableLambdaCaptures();
  inline std::span<std::string> mutableLambdaCapturesSpan() noexcept;

  inline const std::vector<Expr> &lambdaInitCaptures() const noexcept;
  inline std::vector<Expr> &mutableLambdaInitCaptures();
  inline std::span<Expr> mutableLambdaInitCapturesSpan() noexcept;

  const NamePayload *namePayloadPtr() const noexcept {
    return std::get_if<NamePayload>(&payload_);
  }
  const CallPayload *callPayloadPtr() const noexcept {
    if (const auto *box = std::get_if<IndirectBox<CallPayload>>(&payload_)) {
      return box->get();
    }
    return nullptr;
  }
  CallPayload *callPayloadPtr() noexcept {
    if (auto *box = std::get_if<IndirectBox<CallPayload>>(&payload_)) {
      return box->get();
    }
    return nullptr;
  }
  inline void releasePayloadStorage() noexcept;

  uint64_t semanticNodeId = 0;
  // Set on a call that a lowering rewrote from another call: the semantic node id of the call it replaces. A rewrite zeroes
  // `semanticNodeId` so that the facts a lookup by node id finds (the call target, the overload) are not the original's; the
  // typed HIR is read through `hirNodeId()`, which is the id of the original.
  uint64_t rewrittenFromNodeId = 0;
  // The id the typed HIR knows this call by: its own node id, else the id of the call it was rewritten from.
  uint64_t hirNodeId() const noexcept {
    return semanticNodeId != 0 ? semanticNodeId : rewrittenFromNodeId;
  }
  // Turns a copy of a call into the call a rewrite builds: the facts by node id no longer apply, the HIR answer stays.
  void markRewritten() noexcept {
    if (semanticNodeId != 0) {
      rewrittenFromNodeId = semanticNodeId;
    }
    semanticNodeId = 0;
  }
  int32_t sourceLine = 0;
  int32_t sourceColumn = 0;
  // 8 (u8, unsigned only), 32 (i32), or 64 (i64, u64).
  int intWidth = 32;
  int floatWidth = 32;
  WideLiteral wideLiteral = WideLiteral::None;
  bool isUnsigned = false;
  // The `i32` suffix of this integer literal was written by the `implicit-i32` text filter, not by the user, or this
  // float literal was written without a width suffix, so the literal takes the type an expected type asks for. Not
  // printed in dumps.
  bool hasImplicitSuffix = false;
  bool boolValue = false;
  bool sourceIsMethodCall = false;
  // True when `{ ... }` was present in the source, even if the list is empty.
  bool hasBodyArguments = false;
  bool isBinding = false;
  bool isBraceConstructor = false;
  // True when this call was written (or rewritten) as dot-call syntax,
  // `receiver.method(args)`, false for bare-call syntax, `method(receiver,
  // args)` - a spelling/call-form distinction, not "does this call resolve
  // to a method" (a bare-call-syntax call can still resolve to a method,
  // and vice versa). Easy to misread at a call site; see
  // SemanticsValidatorExprMethodTargetResolution.cpp's TODO-4724 history.
  bool isMethodCall = false;
  bool isFieldAccess = false;
  bool isLambda = false;
  bool isSpread = false;

private:
  bool sourceMatchesName_ = false;
  Payload payload_;

  inline CallPayload &ensureCallPayload();

  static const std::string &emptyString() noexcept {
    static const std::string Empty;
    return Empty;
  }
  static const std::vector<Expr> &emptyExprVector() noexcept {
    static const std::vector<Expr> Empty;
    return Empty;
  }
  static const std::vector<std::optional<std::string>> &emptyOptionalStringVector() noexcept {
    static const std::vector<std::optional<std::string>> Empty;
    return Empty;
  }
  static const std::vector<std::string> &emptyStringVector() noexcept {
    static const std::vector<std::string> Empty;
    return Empty;
  }
  static const std::vector<TemplateArgument> &emptyTemplateArgumentVector() noexcept {
    static const std::vector<TemplateArgument> Empty;
    return Empty;
  }
  static const std::vector<Transform> &emptyTransformVector() noexcept {
    static const std::vector<Transform> Empty;
    return Empty;
  }
};

struct ExprCallColdPayload {
  std::string sourceName;
  std::vector<Expr> bodyArguments;
  std::vector<std::string> templateArgs;
  std::vector<TemplateArgument> templateArgDetails;
  std::vector<std::string> lambdaCaptures;
  // Init captures (`[mut calls{0i32}]`): binding expressions whose single argument is the initializer, evaluated
  // where the lambda is written. The lambda-closure pass turns them into closure fields.
  std::vector<Expr> lambdaInitCaptures;
};

struct ExprCallPayload {
  std::string name;
  std::string namespacePrefix;
  // Fully-resolved internal definition path for this call, as decided once
  // by template monomorphization's resolveCalleePath/selectHelperOverloadPath.
  // Populated unconditionally for both direct and method calls, independent
  // of whether the call landed in a registered overload family. Downstream
  // consumers (validator, semantic-product publication, IR lowering) should
  // read this instead of re-deriving resolution from `name`/`__ov` string
  // conventions. Empty when this expression is not a resolvable call (e.g.
  // literals, bindings, compile-time predicate forms).
  std::string resolvedCallPath;
  std::vector<Expr> args;
  std::vector<std::optional<std::string>> argNames;
  std::vector<Transform> transforms;
  IndirectBox<ExprCallColdPayload> cold;
};

inline Expr::Expr() = default;
inline Expr::Expr(Kind initialKind) {
  setKind(initialKind);
}
inline Expr::Expr(const Expr &other) = default;
inline Expr &Expr::operator=(const Expr &other) = default;
inline Expr::Expr(Expr &&other) noexcept = default;
inline Expr &Expr::operator=(Expr &&other) noexcept = default;
inline Expr::~Expr() = default;

inline Expr::Kind Expr::setKind(Kind nextKind) {
  if (nextKind == kind()) {
    return nextKind;
  }
  if (nextKind == Kind::Call && isName()) {
    NamePayload prev = std::move(std::get<NamePayload>(payload_));
    const bool matchedSourceName = sourceMatchesName_;
    sourceMatchesName_ = false;
    auto &call = payload_.emplace<IndirectBox<CallPayload>>().ensure();
    call.name = std::move(prev.name);
    call.namespacePrefix = std::move(prev.namespacePrefix);
    if (prev.cold) {
      if (!matchedSourceName && !prev.cold->sourceName.empty()) {
        call.cold.ensure().sourceName = std::move(prev.cold->sourceName);
      }
      call.transforms = std::move(prev.cold->transforms);
    }
    sourceMatchesName_ = matchedSourceName;
    return nextKind;
  }
  sourceMatchesName_ = false;
  switch (nextKind) {
  case Kind::Literal:
    payload_.emplace<LiteralPayload>();
    break;
  case Kind::BoolLiteral:
    payload_.emplace<BoolPayload>();
    break;
  case Kind::FloatLiteral:
    payload_.emplace<FloatPayload>();
    break;
  case Kind::StringLiteral:
    payload_.emplace<StringPayload>();
    break;
  case Kind::Call:
    payload_.emplace<IndirectBox<CallPayload>>().ensure();
    break;
  case Kind::Name:
    payload_.emplace<NamePayload>();
    break;
  }
  return nextKind;
}

inline Expr::CallPayload &Expr::ensureCallPayload() {
  if (isLiteral() || isName()) {
    setKind(Kind::Call);
  }
  assert(isCall());
  return std::get<IndirectBox<CallPayload>>(payload_).ensure();
}

inline const std::string &Expr::name() const noexcept {
  if (const auto *nameData = std::get_if<NamePayload>(&payload_)) {
    return nameData->name;
  }
  if (const auto *callData = callPayloadPtr()) {
    return callData->name;
  }
  return emptyString();
}

inline const std::string &Expr::setName(std::string value) {
  if (isLiteral()) {
    setKind(Kind::Name);
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    if (sourceMatchesName_) {
      nameData->cold.ensure().sourceName = nameData->name;
      sourceMatchesName_ = false;
    }
    nameData->name = std::move(value);
    return nameData->name;
  }
  assert(isCall());
  auto &callData = ensureCallPayload();
  if (sourceMatchesName_) {
    callData.cold.ensure().sourceName = callData.name;
    sourceMatchesName_ = false;
  }
  callData.name = std::move(value);
  return callData.name;
}

inline std::string &Expr::mutableName() {
  if (isLiteral()) {
    setKind(Kind::Name);
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    if (sourceMatchesName_) {
      nameData->cold.ensure().sourceName = nameData->name;
      sourceMatchesName_ = false;
    }
    return nameData->name;
  }
  assert(isCall());
  auto &callData = ensureCallPayload();
  if (sourceMatchesName_) {
    callData.cold.ensure().sourceName = callData.name;
    sourceMatchesName_ = false;
  }
  return callData.name;
}

inline const std::string &Expr::sourceName() const noexcept {
  if (const auto *nameData = std::get_if<NamePayload>(&payload_)) {
    if (sourceMatchesName_) {
      return nameData->name;
    }
    if (nameData->cold) {
      return nameData->cold->sourceName;
    }
    return emptyString();
  }
  if (const auto *callData = callPayloadPtr()) {
    if (sourceMatchesName_) {
      return callData->name;
    }
    if (callData->cold) {
      return callData->cold->sourceName;
    }
    return emptyString();
  }
  return emptyString();
}

inline const std::string &Expr::setSourceName(std::string value) {
  if (isLiteral()) {
    setKind(Kind::Name);
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    if ((!nameData->cold || nameData->cold->sourceName.empty()) && value == nameData->name) {
      sourceMatchesName_ = true;
      return nameData->name;
    }
    sourceMatchesName_ = false;
    auto &src = nameData->cold.ensure().sourceName;
    src = std::move(value);
    return src;
  }
  if (isCall()) {
    auto &callData = ensureCallPayload();
    if ((!callData.cold || callData.cold->sourceName.empty()) && value == callData.name) {
      sourceMatchesName_ = true;
      return callData.name;
    }
    sourceMatchesName_ = false;
    auto &src = callData.cold.ensure().sourceName;
    src = std::move(value);
    return src;
  }
  return emptyString();
}

inline std::string &Expr::mutableSourceName() {
  if (isLiteral()) {
    setKind(Kind::Name);
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    if (sourceMatchesName_) {
      nameData->cold.ensure().sourceName = nameData->name;
      sourceMatchesName_ = false;
    }
    return nameData->cold.ensure().sourceName;
  }
  assert(isCall());
  auto &callData = ensureCallPayload();
  if (sourceMatchesName_) {
    callData.cold.ensure().sourceName = callData.name;
    sourceMatchesName_ = false;
  }
  return callData.cold.ensure().sourceName;
}

inline const std::string &Expr::namespacePrefix() const noexcept {
  if (const auto *nameData = std::get_if<NamePayload>(&payload_)) {
    return nameData->namespacePrefix;
  }
  if (const auto *callData = callPayloadPtr()) {
    return callData->namespacePrefix;
  }
  return emptyString();
}

inline const std::string &Expr::setNamespacePrefix(std::string value) {
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    nameData->namespacePrefix = std::move(value);
    return nameData->namespacePrefix;
  }
  if (isCall()) {
    auto &ns = ensureCallPayload().namespacePrefix;
    ns = std::move(value);
    return ns;
  }
  return emptyString();
}

inline std::string &Expr::mutableNamespacePrefix() {
  if (isLiteral()) {
    setKind(Kind::Name);
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    return nameData->namespacePrefix;
  }
  return ensureCallPayload().namespacePrefix;
}

inline const std::string &Expr::resolvedCallPath() const noexcept {
  if (const auto *callData = callPayloadPtr()) {
    return callData->resolvedCallPath;
  }
  return emptyString();
}

inline const std::string &Expr::setResolvedCallPath(std::string value) {
  if (isCall()) {
    auto &path = ensureCallPayload().resolvedCallPath;
    path = std::move(value);
    return path;
  }
  return emptyString();
}

inline std::string &Expr::mutableResolvedCallPath() {
  return ensureCallPayload().resolvedCallPath;
}

inline const std::vector<Expr> &Expr::args() const noexcept {
  if (const auto *callData = callPayloadPtr()) {
    return callData->args;
  }
  return emptyExprVector();
}

inline std::vector<Expr> &Expr::mutableArgs() {
  return ensureCallPayload().args;
}

inline std::span<Expr> Expr::mutableArgsSpan() noexcept {
  if (auto *callData = callPayloadPtr()) {
    return callData->args;
  }
  return {};
}

inline const std::vector<std::optional<std::string>> &Expr::argNames() const noexcept {
  if (const auto *callData = callPayloadPtr()) {
    return callData->argNames;
  }
  return emptyOptionalStringVector();
}

inline std::vector<std::optional<std::string>> &Expr::mutableArgNames() {
  return ensureCallPayload().argNames;
}

inline std::span<std::optional<std::string>> Expr::mutableArgNamesSpan() noexcept {
  if (auto *callData = callPayloadPtr()) {
    return callData->argNames;
  }
  return {};
}

inline const std::vector<Expr> &Expr::bodyArguments() const noexcept {
  if (const auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->bodyArguments;
  }
  return emptyExprVector();
}

inline std::vector<Expr> &Expr::mutableBodyArguments() {
  return ensureCallPayload().cold.ensure().bodyArguments;
}

inline std::span<Expr> Expr::mutableBodyArgumentsSpan() noexcept {
  if (auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->bodyArguments;
  }
  return {};
}

inline const std::vector<std::string> &Expr::templateArgs() const noexcept {
  if (const auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->templateArgs;
  }
  return emptyStringVector();
}

inline std::vector<std::string> &Expr::mutableTemplateArgs() {
  return ensureCallPayload().cold.ensure().templateArgs;
}

inline std::span<std::string> Expr::mutableTemplateArgsSpan() noexcept {
  if (auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->templateArgs;
  }
  return {};
}

inline const std::vector<TemplateArgument> &Expr::templateArgDetails() const noexcept {
  if (const auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->templateArgDetails;
  }
  return emptyTemplateArgumentVector();
}

inline std::vector<TemplateArgument> &Expr::mutableTemplateArgDetails() {
  return ensureCallPayload().cold.ensure().templateArgDetails;
}

inline std::span<TemplateArgument> Expr::mutableTemplateArgDetailsSpan() noexcept {
  if (auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->templateArgDetails;
  }
  return {};
}

inline const std::vector<Transform> &Expr::transforms() const noexcept {
  if (const auto *callData = callPayloadPtr()) {
    return callData->transforms;
  }
  if (const auto *nameData = std::get_if<NamePayload>(&payload_);
      nameData != nullptr && nameData->cold) {
    return nameData->cold->transforms;
  }
  return emptyTransformVector();
}

inline std::vector<Transform> &Expr::mutableTransforms() {
  if (isLiteral()) {
    setKind(Kind::Name);
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    return nameData->cold.ensure().transforms;
  }
  return ensureCallPayload().transforms;
}

inline std::span<Transform> Expr::mutableTransformsSpan() noexcept {
  if (auto *callData = callPayloadPtr()) {
    return callData->transforms;
  }
  if (auto *nameData = std::get_if<NamePayload>(&payload_); nameData != nullptr && nameData->cold) {
    return nameData->cold->transforms;
  }
  return {};
}

inline const std::vector<std::string> &Expr::lambdaCaptures() const noexcept {
  if (const auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->lambdaCaptures;
  }
  return emptyStringVector();
}

inline std::vector<std::string> &Expr::mutableLambdaCaptures() {
  return ensureCallPayload().cold.ensure().lambdaCaptures;
}

inline std::span<std::string> Expr::mutableLambdaCapturesSpan() noexcept {
  if (auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->lambdaCaptures;
  }
  return {};
}

inline const std::vector<Expr> &Expr::lambdaInitCaptures() const noexcept {
  if (const auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->lambdaInitCaptures;
  }
  return emptyExprVector();
}

inline std::vector<Expr> &Expr::mutableLambdaInitCaptures() {
  return ensureCallPayload().cold.ensure().lambdaInitCaptures;
}

inline std::span<Expr> Expr::mutableLambdaInitCapturesSpan() noexcept {
  if (auto *callData = callPayloadPtr(); callData != nullptr && callData->cold) {
    return callData->cold->lambdaInitCaptures;
  }
  return {};
}

inline void Expr::releasePayloadStorage() noexcept {
  sourceMatchesName_ = false;
  if (auto *box = std::get_if<IndirectBox<CallPayload>>(&payload_)) {
    box->reset();
  } else if (auto *nameData = std::get_if<NamePayload>(&payload_)) {
    nameData->cold.reset();
  }
  hasBodyArguments = false;
}

static_assert(sizeof(Expr) < 128, "Expr must remain compact (< 128 bytes)");

struct SumVariant {
  std::string name;
  bool hasPayload = true;
  std::string payloadType;
  std::vector<std::string> payloadTemplateArgs;
  std::string payloadTypeText;
  std::size_t variantIndex = 0;
  int sourceLine = 0;
  int sourceColumn = 0;
  uint64_t semanticNodeId = 0;
};

struct TemplatePackBinding {
  std::string parameterName;
  std::vector<std::string> arguments;
};

// A `require(...)` or `ensure(...)` clause that is a full `bool` expression (it holds `forall`, `exists` or `->`).
// Semantics moves it into the body of a generated function `checkPath` that takes the parameters of the definition
// (and `result`, for `ensure`) and has no effects; the lowerer calls it where the clause is checked. Comparison clauses
// stay text in `Transform::arguments`.
struct ContractClause {
  bool postcondition = false;
  std::string text;
  std::string checkPath;
  std::vector<std::string> argumentNames;
  int sourceLine = 0;
  int sourceColumn = 0;
};

struct Definition {
  std::string name;
  std::string fullPath;
  std::string namespacePrefix;
  std::vector<Transform> transforms;
  std::vector<ContractClause> contractClauses;
  std::vector<std::string> templateArgs;
  std::vector<bool> templateArgIsPack;
  std::vector<TemplatePackBinding> templatePackBindings;
  std::vector<Expr> parameters;
  std::vector<Expr> statements;
  std::vector<SumVariant> sumVariants;
  std::optional<Expr> returnExpr;
  bool hasReturnStatement = false;
  bool isNested = false;
  bool isGeneratedLambdaClosure = false;
  // The `call` method of a closure whose lambda states its own `effects(...)` instead of taking the effects of the
  // definition it is written in.
  bool lambdaDeclaresEffects = false;
  bool isGeneratedFunctionCall = false;
  // On the `call` of a generated `Function` instance: the effects stated by the lambdas converted to it, which a call
  // through the `Function` needs in the caller.
  std::vector<std::string> functionStatedEffects;
  bool isGeneratedFunctionForwarder = false;
  bool isGeneratedFunctionBox = false;
  int sourceLine = 0;
  int sourceColumn = 0;
  // The position of the `}` that closes the definition's body; 0 for a definition the compiler wrote.
  int sourceEndLine = 0;
  int sourceEndColumn = 0;
  uint64_t semanticNodeId = 0;
  // Set on a template instance by monomorphization, for diagnostics: the template it instantiates
  // (`/consume`), the resolved template arguments, and the definition that first requested it.
  std::string instanceOfTemplate;
  std::vector<std::string> instanceTemplateArgs;
  std::string instanceRequestedBy;
};

// The purity of one definition (Program::purity).
struct DefinitionPurity {
  int level = 0;
  std::string cause;
};

struct Execution {
  std::string name;
  std::string fullPath;
  std::string namespacePrefix;
  std::vector<Transform> transforms;
  std::vector<std::string> templateArgs;
  std::vector<TemplateArgument> templateArgDetails;
  std::vector<bool> templateArgIsPack;
  std::vector<Expr> arguments;
  std::vector<std::optional<std::string>> argumentNames;
  std::vector<Expr> bodyArguments;
  // True when `{ ... }` was present in the source, even if the list is empty.
  bool hasBodyArguments = false;
  int sourceLine = 0;
  int sourceColumn = 0;
  uint64_t semanticNodeId = 0;
};

// One proof construct a definition carries (`docs/architecture/FormalVerificationPlan.md`, section 3): `prove`,
// `bounded` (the `N` of `prove(bounded(N))`), `invariant`, `decreases`, `assert`, `assume` and `ghost`. Semantics
// records each one when it lowers the proof syntax and erases the construct from the AST before codegen, so this list
// is what a prover reads; `text` is the predicate or expression in canonical call form (the bound for `bounded`, the
// binding name for `ghost`) and `reason` the string of an `assume`.
struct ProofAnnotation {
  std::string kind;
  std::string definitionPath;
  std::string text;
  std::string reason;
  int sourceLine = 0;
  int sourceColumn = 0;
};

struct Program {
  std::vector<std::string> sourceImports;
  std::vector<std::string> imports;
  std::vector<Definition> definitions;
  std::vector<Execution> executions;
  // Public template definitions that monomorphization dropped for lack of an instantiation. An import of a module
  // that holds only templates is valid with nothing instantiated, so the import check reads these paths.
  std::vector<std::string> templateDefinitionPaths;
  // The `/std/math` operator helpers (`/std/math/vec2_add_internal`) the typed operator sites of the program lower
  // to, sorted and without repeats; the validator fills it. The lazy stdlib import takes the ones not yet defined.
  std::vector<std::string> operatorRewriteDemand;
  // The effects each validated definition demands through its own body and the definitions it calls (a definition
  // with an explicit `[effects]` answers its declared set), keyed by definition path, each set sorted. Analysis only:
  // the validator fills it and no diagnostic reads it.
  std::map<std::string, std::vector<std::string>> inferredEffects;
  // The purity level of each validated definition and the path of the definition responsible for it
  // (compiler/sema/src/PurityAnalysis.h): `level` counts 0 pure, 1 allocates, 2 mutates arguments, 3 mutates global state,
  // 4 touches the world. Analysis only, like `inferredEffects`.
  std::map<std::string, DefinitionPurity> purity;
  // The proof constructs of the program, in definition and source order (compiler/sema/src/rewrites/
  // SemanticsProofConstructs.h); published in the semantic product as `proofAnnotations`.
  std::vector<ProofAnnotation> proofAnnotations;
};

} // namespace primec
