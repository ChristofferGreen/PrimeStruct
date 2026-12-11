#include "effects/SemanticsArrayCopyEffect.h"

#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <cctype>

namespace primec::semantics {

namespace {

std::string_view collectionTypeName(collection_helpers::CollectionFamily family) {
  return collection_helpers::formatCollectionFamily(family).substr(1);
}

std::string_view arrayTypeName() {
  return collectionTypeName(collection_helpers::CollectionFamily::Array);
}

std::string_view vectorTypeName() {
  return collectionTypeName(collection_helpers::CollectionFamily::Vector);
}

std::string withoutWhitespace(std::string text) {
  text.erase(std::remove_if(
                 text.begin(), text.end(), [](unsigned char ch) { return std::isspace(ch) != 0; }),
             text.end());
  return text;
}

} // namespace

bool isMutableArrayBinding(const BindingInfo &binding) {
  return binding.isMutable && normalizeBindingTypeName(binding.typeName) == arrayTypeName();
}

bool arrayValueCopiesIntoHeap(const Expr &value) {
  if (value.kind() != Expr::Kind::Call) {
    return true;
  }
  if (!value.isMethodCall && !value.isFieldAccess && isSimpleCallName(value, "move")) {
    return false;
  }
  std::string collectionName;
  return !(getBuiltinCollectionName(value, collectionName) && collectionName == arrayTypeName());
}

bool isMutableVectorBinding(const BindingInfo &binding) {
  return binding.isMutable && normalizeBindingTypeName(binding.typeName) == vectorTypeName();
}

bool vectorValueCopiesIntoHeap(const Expr &value) {
  if (value.kind() == Expr::Kind::Name) {
    return true;
  }
  if (value.kind() != Expr::Kind::Call || value.isBinding) {
    return false;
  }
  return value.isFieldAccess || isSimpleCallName(value, "at") ||
         isSimpleCallName(value, "at_unsafe");
}

bool isCopiedCollectionParameter(const BindingInfo &binding,
                                 const std::vector<std::string> &instanceTemplateArgs) {
  if (!binding.isCopy) {
    return false;
  }
  const std::string typeName = normalizeBindingTypeName(binding.typeName);
  if (typeName != arrayTypeName() && typeName != vectorTypeName()) {
    return false;
  }
  const std::string typeText =
      withoutWhitespace(binding.typeName + "<" + binding.typeTemplateArg + ">");
  return std::none_of(instanceTemplateArgs.begin(),
                      instanceTemplateArgs.end(),
                      [&](const std::string &arg) { return withoutWhitespace(arg) == typeText; });
}

} // namespace primec::semantics
