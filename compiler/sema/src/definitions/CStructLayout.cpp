#include "definitions/CStructLayout.h"

#include <algorithm>

namespace primec::semantics {
namespace {

uint32_t alignUp(uint32_t value, uint32_t alignment) {
  const uint32_t remainder = value % alignment;
  return remainder == 0 ? value : value + (alignment - remainder);
}

} // namespace

uint32_t cScalarSizeBytes(CScalar scalar) {
  switch (scalar) {
  case CScalar::I8:
  case CScalar::U8:
  case CScalar::Bool:
    return 1;
  case CScalar::I16:
  case CScalar::U16:
    return 2;
  case CScalar::I32:
  case CScalar::U32:
  case CScalar::F32:
    return 4;
  case CScalar::I64:
  case CScalar::U64:
  case CScalar::F64:
  case CScalar::Pointer:
    return 8;
  }
  return 0;
}

CLayoutField cScalarField(std::string name, CScalar scalar) {
  const uint32_t size = cScalarSizeBytes(scalar);
  return CLayoutField{std::move(name), size, size};
}

CLayoutField cNestedField(std::string name, const CStructLayout &layout) {
  return CLayoutField{std::move(name), layout.sizeBytes, layout.alignmentBytes};
}

bool computeCStructLayout(const std::vector<CLayoutField> &fields,
                          const CStructLayoutOptions &options,
                          CStructLayout &out,
                          std::string &error) {
  if (options.alignBytes != 0 && (options.alignBytes & (options.alignBytes - 1)) != 0) {
    error = "align(" + std::to_string(options.alignBytes) + ") must be a power of two";
    return false;
  }
  out = CStructLayout{};
  uint32_t offset = 0;
  uint32_t alignment = 1;
  out.fieldOffsets.reserve(fields.size());
  for (const auto &field : fields) {
    const uint32_t fieldAlignment = options.packed ? 1 : std::max<uint32_t>(field.alignmentBytes, 1);
    offset = alignUp(offset, fieldAlignment);
    out.fieldOffsets.push_back(offset);
    offset += field.sizeBytes;
    alignment = std::max(alignment, fieldAlignment);
  }
  alignment = std::max(alignment, options.alignBytes);
  out.alignmentBytes = alignment;
  out.sizeBytes = alignUp(offset, alignment);
  return true;
}

} // namespace primec::semantics
