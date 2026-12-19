#pragma once

#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"
#include "inference/IrLowererLowerInferenceBaseKindHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirBindingTypes.h"
#include "results/IrLowererResultHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include <vector>

namespace primec::ir_lowerer {

// The binding type text of the name `expr` in the product's spelling (see IrLowererHirBindingTypes.h), found by node id
// and, for a node without one, by name, line and column.
inline bool findInferenceSemanticBindingTypeText(const HirExprView &expr,
                                                 std::string &typeTextOut) {
  typeTextOut.clear();
  if (!hasHirPublishedFacts()) {
    return false;
  }
  return findHirBindingFactTypeTextOrAtPosition(expr, typeTextOut);
}

inline bool isInferenceFileErrorTypeText(const std::string &typeText) {
  std::string normalized = trimTemplateTypeText(typeText);
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return normalized == "FileError" || normalized == "std/file/FileError";
}

inline bool isInferenceFileHandleTypeText(const std::string &typeText) {
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return false;
  }
  base = trimTemplateTypeText(base);
  if (!base.empty() && base.front() == '/') {
    base.erase(base.begin());
  }
  return base == "File" || base == "std/file/File";
}

inline std::string resolveInferenceSemanticFactTypeText(const std::string &typeText,
                                                        SymbolId typeTextId) {
  if (typeTextId != InvalidSymbolId) {
    std::string resolvedTypeText = std::string(hirString(typeTextId));
    if (!resolvedTypeText.empty()) {
      return trimTemplateTypeText(resolvedTypeText);
    }
  }
  return trimTemplateTypeText(typeText);
}

inline bool isInferenceFileHandleMethodName(const std::string &methodName) {
  return methodName == "write" || methodName == "write_line" || methodName == "write_byte" ||
         methodName == "read_byte" || methodName == "write_bytes" || methodName == "flush" ||
         methodName == "close";
}

inline bool resolveInferenceSemanticReceiverTypeText(const HirExprView &receiver,
                                                     std::string &typeTextOut) {
  typeTextOut.clear();
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || receiver.semanticNodeId == 0) {
    return false;
  }
  if (const auto *queryFact = findHirQueryFact(receiver)) {
    typeTextOut =
        resolveInferenceSemanticFactTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
    if (typeTextOut.empty()) {
      typeTextOut = resolveInferenceSemanticFactTypeText(queryFact->bindingTypeText,
                                                         queryFact->bindingTypeTextId);
    }
    return true;
  }
  if (findHirBindingFactTypeText(receiver, typeTextOut)) {
    return true;
  }
  if (findHirLocalAutoTypeText(receiver, typeTextOut)) {
    return true;
  }
  return false;
}

inline bool inferInferenceResultValueKindFromValueTypeText(const std::string &valueTypeText,
                                                           LocalInfo::ValueKind &kindOut) {
  const std::string trimmedValueType = trimTemplateTypeText(valueTypeText);
  if (trimmedValueType.empty()) {
    return false;
  }
  kindOut = valueKindFromTypeName(trimmedValueType);
  if (kindOut == LocalInfo::ValueKind::Unknown) {
    kindOut = LocalInfo::ValueKind::Int64;
  }
  return true;
}

inline bool inferInferenceResultValueKindFromResultTypeText(const std::string &typeText,
                                                            LocalInfo::ValueKind &kindOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  bool resultHasValue = false;
  LocalInfo::ValueKind resultValueKind = LocalInfo::ValueKind::Unknown;
  std::string resultErrorType;
  const std::string trimmedType = trimTemplateTypeText(typeText);
  if (!parseResultTypeName(trimmedType, resultHasValue, resultValueKind, resultErrorType)) {
    return false;
  }
  if (!resultHasValue) {
    kindOut = LocalInfo::ValueKind::Int32;
    return true;
  }
  if (resultValueKind != LocalInfo::ValueKind::Unknown) {
    kindOut = resultValueKind;
    return true;
  }
  std::string base;
  std::string argText;
  std::vector<std::string> resultArgs;
  if (!splitTemplateTypeName(trimmedType, base, argText) ||
      !splitTemplateArgs(argText, resultArgs) || resultArgs.size() != 2) {
    return false;
  }
  return inferInferenceResultValueKindFromValueTypeText(resultArgs.front(), kindOut);
}

inline bool inferInferenceSemanticFileErrorWhyKind(const HirExprView &receiver,
                                                   LocalInfo::ValueKind &kindOut,
                                                   bool &hasSemanticReceiverOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticReceiverOut = false;
  std::string receiverType;
  if (!resolveInferenceSemanticReceiverTypeText(receiver, receiverType)) {
    return false;
  }
  hasSemanticReceiverOut = true;
  if (!isInferenceFileErrorTypeText(receiverType)) {
    return false;
  }
  kindOut = LocalInfo::ValueKind::String;
  return true;
}

inline bool inferInferenceSemanticFileHandleCallKind(const HirExprView &expr,
                                                     LocalInfo::ValueKind &kindOut,
                                                     bool &hasSemanticCallOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticCallOut = false;
  if (!isFileHandleCall(expr) || !hasHirPublishedFacts() || !hasHirPublishedFacts() ||
      expr.semanticNodeId == 0) {
    return false;
  }
  const auto *queryFact = findHirQueryFact(expr);
  if (queryFact == nullptr) {
    return false;
  }
  hasSemanticCallOut = true;
  std::string callType =
      resolveInferenceSemanticFactTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
  if (callType.empty()) {
    callType = resolveInferenceSemanticFactTypeText(queryFact->bindingTypeText,
                                                    queryFact->bindingTypeTextId);
  }
  if (!isInferenceFileHandleTypeText(callType)) {
    return false;
  }
  kindOut = LocalInfo::ValueKind::Int64;
  return true;
}

inline bool inferInferenceSemanticFileHandleMethodKind(const HirExprView &receiver,
                                                       const std::string &methodName,
                                                       LocalInfo::ValueKind &kindOut,
                                                       bool &hasSemanticReceiverOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticReceiverOut = false;
  if (!isInferenceFileHandleMethodName(methodName)) {
    return false;
  }
  std::string receiverType;
  if (!resolveInferenceSemanticReceiverTypeText(receiver, receiverType)) {
    return false;
  }
  hasSemanticReceiverOut = true;
  if (!isInferenceFileHandleTypeText(receiverType)) {
    return false;
  }
  kindOut = LocalInfo::ValueKind::Int32;
  return true;
}

inline bool inferInferenceSemanticTryOperandResultKind(const HirExprView &operand,
                                                       LocalInfo::ValueKind &kindOut,
                                                       bool &hasSemanticOperandOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticOperandOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || operand.semanticNodeId == 0) {
    return false;
  }
  if (const auto *queryFact = findHirQueryFact(operand)) {
    hasSemanticOperandOut = true;
    if (queryFact->hasResultType) {
      if (!queryFact->resultTypeHasValue) {
        kindOut = LocalInfo::ValueKind::Int32;
        return true;
      }
      return inferInferenceResultValueKindFromValueTypeText(
          resolveInferenceSemanticFactTypeText(queryFact->resultValueType,
                                               queryFact->resultValueTypeId),
          kindOut);
    }
    std::string queryType =
        resolveInferenceSemanticFactTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId);
    if (queryType.empty()) {
      queryType = resolveInferenceSemanticFactTypeText(queryFact->bindingTypeText,
                                                       queryFact->bindingTypeTextId);
    }
    return inferInferenceResultValueKindFromResultTypeText(queryType, kindOut);
  }
  std::string factTypeText;
  if (findHirBindingFactTypeText(operand, factTypeText) ||
      findHirLocalAutoTypeText(operand, factTypeText)) {
    hasSemanticOperandOut = true;
    return inferInferenceResultValueKindFromResultTypeText(factTypeText, kindOut);
  }
  return false;
}

inline bool inferInferenceSemanticDereferencedFileErrorWhyKind(const HirExprView &receiver,
                                                               LocalInfo::ValueKind &kindOut,
                                                               bool &hasSemanticTargetOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticTargetOut = false;
  if (!isSimpleCallName(receiver, "dereference") || receiver.args().size() != 1) {
    return false;
  }

  bool hasSemanticTarget = false;
  if (inferInferenceSemanticFileErrorWhyKind(receiver.args().front(), kindOut, hasSemanticTarget)) {
    hasSemanticTargetOut = true;
    return true;
  }
  hasSemanticTargetOut = hasSemanticTarget;
  return false;
}

inline bool inferInferenceSemanticDereferencedFileHandleMethodKind(const HirExprView &receiver,
                                                                   const std::string &methodName,
                                                                   LocalInfo::ValueKind &kindOut,
                                                                   bool &hasSemanticTargetOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticTargetOut = false;
  if (!isSimpleCallName(receiver, "dereference") || receiver.args().size() != 1) {
    return false;
  }

  bool hasSemanticTarget = false;
  if (inferInferenceSemanticFileHandleMethodKind(receiver.args().front(),
                                                 methodName,
                                                 kindOut,
                                                 hasSemanticTarget)) {
    hasSemanticTargetOut = true;
    return true;
  }
  hasSemanticTargetOut = hasSemanticTarget;
  return false;
}

inline bool inferInferenceSemanticDereferencedTryOperandResultKind(const HirExprView &operand,
                                                                   LocalInfo::ValueKind &kindOut,
                                                                   bool &hasSemanticTargetOut) {
  kindOut = LocalInfo::ValueKind::Unknown;
  hasSemanticTargetOut = false;
  if (!isSimpleCallName(operand, "dereference") || operand.args().size() != 1) {
    return false;
  }

  bool hasSemanticTarget = false;
  if (inferInferenceSemanticTryOperandResultKind(
          operand.args().front(), kindOut, hasSemanticTarget)) {
    hasSemanticTargetOut = true;
    return true;
  }
  hasSemanticTargetOut = hasSemanticTarget;
  return false;
}

} // namespace primec::ir_lowerer
