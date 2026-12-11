#include "soa/SemanticsSoaFieldReceivers.h"

#include "soa/SemanticsValidateBuiltinSoaMetadata.h"
#include "soa/SemanticsValidateSoaBindingExtraction.h"

#include <utility>
#include <vector>

namespace primec {

namespace {

bool isSoaFieldBinding(const semantics::BindingInfo &binding) {
  return (semantics::normalizeBindingTypeName(binding.typeName) == "soa" &&
          !binding.typeTemplateArg.empty()) ||
         isExperimentalSoaVectorBinding(binding);
}

std::string namespaceOf(const std::string &path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string::npos || slash == 0 ? std::string{} : path.substr(0, slash);
}

} // namespace

SoaFieldReceivers::SoaFieldReceivers(const Program &program,
                                     const std::unordered_set<std::string> &structPaths)
    : structPaths_(structPaths) {
  struct StructField {
    std::string name;
    semantics::BindingInfo binding;
    std::string nestedStructPath;
  };
  std::unordered_map<std::string, std::vector<StructField>> fieldsByStruct;
  for (const Definition &def : program.definitions) {
    if (structPaths.count(def.fullPath) == 0) {
      continue;
    }
    std::vector<StructField> fields;
    for (const Expr &stmt : def.statements) {
      if (!stmt.isBinding) {
        continue;
      }
      auto binding = extractParsedBindingInfo(stmt, &structPaths);
      if (!binding.has_value()) {
        continue;
      }
      StructField field{stmt.name(), *binding, {}};
      if (!isSoaFieldBinding(*binding) && binding->typeTemplateArg.empty()) {
        field.nestedStructPath = semantics::resolveStructTypePath(
            binding->typeName, namespaceOf(def.fullPath), structPaths);
      }
      if (isSoaFieldBinding(*binding) || !field.nestedStructPath.empty()) {
        fields.push_back(std::move(field));
      }
    }
    if (!fields.empty()) {
      fieldsByStruct.emplace(def.fullPath, std::move(fields));
    }
  }
  // A struct holds a SoA vector when one of its fields is one, or is a struct that holds one.
  bool changed = true;
  while (changed) {
    changed = false;
    for (const auto &[structPath, fields] : fieldsByStruct) {
      if (holderFields_.count(structPath) > 0) {
        continue;
      }
      for (const StructField &field : fields) {
        if (isSoaFieldBinding(field.binding) || holderFields_.count(field.nestedStructPath) > 0) {
          holderFields_[structPath];
          changed = true;
          break;
        }
      }
    }
  }
  for (auto &[structPath, holderFields] : holderFields_) {
    for (const StructField &field : fieldsByStruct[structPath]) {
      if (isSoaFieldBinding(field.binding)) {
        holderFields[field.name] = field.binding;
      } else if (holderFields_.count(field.nestedStructPath) > 0) {
        semantics::BindingInfo nested;
        nested.typeName = field.nestedStructPath;
        holderFields[field.name] = std::move(nested);
      }
    }
  }
}

void SoaFieldReceivers::trackHolder(const Expr &binding,
                                    const std::string &definitionNamespace,
                                    BindingMap &holders) const {
  if (holderFields_.empty()) {
    return;
  }
  if (auto parsed = extractParsedBindingInfo(binding, &structPaths_); parsed.has_value()) {
    std::string structPath =
        resolveStructReceiverPathFromBinding(*parsed, definitionNamespace, structPaths_);
    if (holderFields_.count(structPath) > 0) {
      semantics::BindingInfo holder;
      holder.typeName = std::move(structPath);
      holders[binding.name()] = std::move(holder);
      return;
    }
  }
  holders.erase(binding.name());
}

void SoaFieldReceivers::trackThis(const std::string &definitionNamespace,
                                  BindingMap &holders) const {
  if (holderFields_.count(definitionNamespace) > 0) {
    semantics::BindingInfo holder;
    holder.typeName = definitionNamespace;
    holders["this"] = std::move(holder);
  }
}

std::string SoaFieldReceivers::holderStructPath(const Expr &receiver,
                                                const BindingMap &holders) const {
  if (receiver.kind() == Expr::Kind::Name) {
    auto holderIt = holders.find(receiver.name());
    return holderIt == holders.end() ? std::string{} : holderIt->second.typeName;
  }
  if (receiver.kind() != Expr::Kind::Call || !receiver.isFieldAccess ||
      receiver.args().size() != 1) {
    return {};
  }
  auto holderIt = holderFields_.find(holderStructPath(receiver.args().front(), holders));
  if (holderIt == holderFields_.end()) {
    return {};
  }
  auto fieldIt = holderIt->second.find(receiver.name());
  if (fieldIt == holderIt->second.end() || isSoaFieldBinding(fieldIt->second)) {
    return {};
  }
  return fieldIt->second.typeName;
}

std::optional<semantics::BindingInfo>
SoaFieldReceivers::findSoaField(const Expr &receiver, const BindingMap &holders) const {
  if (holderFields_.empty() || receiver.kind() != Expr::Kind::Call || !receiver.isFieldAccess ||
      receiver.args().size() != 1) {
    return std::nullopt;
  }
  auto holderIt = holderFields_.find(holderStructPath(receiver.args().front(), holders));
  if (holderIt == holderFields_.end()) {
    return std::nullopt;
  }
  auto fieldIt = holderIt->second.find(receiver.name());
  if (fieldIt == holderIt->second.end() || !isSoaFieldBinding(fieldIt->second)) {
    return std::nullopt;
  }
  return fieldIt->second;
}

} // namespace primec
