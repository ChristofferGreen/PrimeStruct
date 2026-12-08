#include "SemanticsArrayCopyEffect.h"

#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

namespace {

std::string_view arrayTypeName() {
  return collection_helpers::formatCollectionFamily(collection_helpers::CollectionFamily::Array)
      .substr(1);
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

} // namespace primec::semantics
