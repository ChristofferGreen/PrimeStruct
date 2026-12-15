#include "third_party/doctest.h"

#include "tests/support/semantics/CStructLayout.h"

#include <string>
#include <vector>

using namespace primec::semantics;

TEST_SUITE_BEGIN("primestruct.semantics.c_struct_layout");

namespace {

CStructLayout layoutOf(const std::vector<CLayoutField> &fields, CStructLayoutOptions options = {}) {
  CStructLayout layout;
  std::string error;
  CHECK(computeCStructLayout(fields, options, layout, error));
  CHECK(error.empty());
  return layout;
}

} // namespace

TEST_CASE("scalars are aligned to their size and the size to the widest field") {
  // struct { i8 a; i32 b; i16 c; } pads 3 bytes before b and 2 at the end.
  const auto layout = layoutOf({cScalarField("a", CScalar::I8), cScalarField("b", CScalar::I32),
                                cScalarField("c", CScalar::I16)});
  CHECK(layout.fieldOffsets == std::vector<uint32_t>{0, 4, 8});
  CHECK(layout.alignmentBytes == 4);
  CHECK(layout.sizeBytes == 12);
}

TEST_CASE("field order changes the padding") {
  // struct { i32 b; i16 c; i8 a; } needs only 1 byte of tail padding.
  const auto layout = layoutOf({cScalarField("b", CScalar::I32), cScalarField("c", CScalar::I16),
                                cScalarField("a", CScalar::I8)});
  CHECK(layout.fieldOffsets == std::vector<uint32_t>{0, 4, 6});
  CHECK(layout.sizeBytes == 8);
}

TEST_CASE("every scalar kind has its LP64 size") {
  CHECK(cScalarSizeBytes(CScalar::I8) == 1);
  CHECK(cScalarSizeBytes(CScalar::U8) == 1);
  CHECK(cScalarSizeBytes(CScalar::Bool) == 1);
  CHECK(cScalarSizeBytes(CScalar::I16) == 2);
  CHECK(cScalarSizeBytes(CScalar::U16) == 2);
  CHECK(cScalarSizeBytes(CScalar::I32) == 4);
  CHECK(cScalarSizeBytes(CScalar::U32) == 4);
  CHECK(cScalarSizeBytes(CScalar::F32) == 4);
  CHECK(cScalarSizeBytes(CScalar::I64) == 8);
  CHECK(cScalarSizeBytes(CScalar::U64) == 8);
  CHECK(cScalarSizeBytes(CScalar::F64) == 8);
  CHECK(cScalarSizeBytes(CScalar::Pointer) == 8);
}

TEST_CASE("a pointer is eight bytes aligned to eight") {
  // struct { u8 tag; void *p; u32 n; } : p at 8, n at 16, size 24.
  const auto layout = layoutOf({cScalarField("tag", CScalar::U8), cScalarField("p", CScalar::Pointer),
                                cScalarField("n", CScalar::U32)});
  CHECK(layout.fieldOffsets == std::vector<uint32_t>{0, 8, 16});
  CHECK(layout.alignmentBytes == 8);
  CHECK(layout.sizeBytes == 24);
}

TEST_CASE("a nested struct keeps its own size and alignment") {
  const auto inner = layoutOf({cScalarField("x", CScalar::I32), cScalarField("y", CScalar::I8)});
  CHECK(inner.sizeBytes == 8);
  // struct { i8 flag; Inner in; f64 d; } : in at 4 (alignment 4), d at 16.
  const auto outer = layoutOf({cScalarField("flag", CScalar::I8), cNestedField("in", inner),
                               cScalarField("d", CScalar::F64)});
  CHECK(outer.fieldOffsets == std::vector<uint32_t>{0, 4, 16});
  CHECK(outer.alignmentBytes == 8);
  CHECK(outer.sizeBytes == 24);
}

TEST_CASE("an empty struct has size zero and alignment one") {
  const auto layout = layoutOf({});
  CHECK(layout.sizeBytes == 0);
  CHECK(layout.alignmentBytes == 1);
  CHECK(layout.fieldOffsets.empty());
}

TEST_CASE("packed removes padding and lowers the alignment to one") {
  CStructLayoutOptions options;
  options.packed = true;
  const auto layout = layoutOf({cScalarField("a", CScalar::I8), cScalarField("b", CScalar::I32),
                                cScalarField("c", CScalar::I16)},
                               options);
  CHECK(layout.fieldOffsets == std::vector<uint32_t>{0, 1, 5});
  CHECK(layout.alignmentBytes == 1);
  CHECK(layout.sizeBytes == 7);
}

TEST_CASE("align raises the struct alignment and rounds the size up") {
  CStructLayoutOptions options;
  options.alignBytes = 16;
  const auto layout = layoutOf({cScalarField("a", CScalar::I32), cScalarField("b", CScalar::I32)}, options);
  CHECK(layout.fieldOffsets == std::vector<uint32_t>{0, 4});
  CHECK(layout.alignmentBytes == 16);
  CHECK(layout.sizeBytes == 16);
}

TEST_CASE("align below the natural alignment keeps the natural alignment") {
  CStructLayoutOptions options;
  options.alignBytes = 2;
  const auto layout = layoutOf({cScalarField("a", CScalar::I64)}, options);
  CHECK(layout.alignmentBytes == 8);
  CHECK(layout.sizeBytes == 8);
}

TEST_CASE("packed with align keeps packed offsets and the requested alignment") {
  CStructLayoutOptions options;
  options.packed = true;
  options.alignBytes = 8;
  const auto layout = layoutOf({cScalarField("a", CScalar::I8), cScalarField("b", CScalar::I32)}, options);
  CHECK(layout.fieldOffsets == std::vector<uint32_t>{0, 1});
  CHECK(layout.alignmentBytes == 8);
  CHECK(layout.sizeBytes == 8);
}

TEST_CASE("an align that is not a power of two is rejected") {
  CStructLayout layout;
  std::string error;
  CStructLayoutOptions options;
  options.alignBytes = 3;
  CHECK_FALSE(computeCStructLayout({cScalarField("a", CScalar::I8)}, options, layout, error));
  CHECK(error == "align(3) must be a power of two");
}

TEST_SUITE_END();
