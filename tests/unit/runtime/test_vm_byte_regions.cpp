#include "primec/ir/Ir.h"
#include "primec/ir/IrSerializer.h"
#include "primec/ir/IrValidation.h"
#include "primec/runtime/Vm.h"
#include "primec/runtime/VmHeapCore.h"
#include "primec/runtime/VmHost.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using namespace primec;

TEST_SUITE_BEGIN("primestruct.runtime.byte_regions");

namespace {
IrModule moduleOf(std::vector<IrInstruction> instructions) {
  IrModule module;
  IrFunction main;
  main.name = "/main";
  main.instructions = std::move(instructions);
  module.functions.push_back(std::move(main));
  module.entryIndex = 0;
  return module;
}

struct Run {
  bool ok = false;
  int32_t value = 0;
  std::string error;
};

Run run(const IrModule &module) {
  Run result;
  uint64_t raw = 0;
  result.ok = Vm{}.execute(module, raw, result.error, std::vector<std::string_view>{"prog"});
  result.value = static_cast<int32_t>(raw);
  return result;
}

constexpr IrOpcode Alloc = IrOpcode::HeapAllocBytes;
} // namespace

TEST_CASE("bytes written to a byte region read back, zero extended, at any offset") {
  const Run result = run(moduleOf({
      {IrOpcode::PushI32, 16}, {Alloc, 0}, {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 3}, {IrOpcode::AddI64, 0},
      {IrOpcode::PushI32, 300}, {IrOpcode::StoreU8, 0}, {IrOpcode::Pop, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 3}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
      {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.value == 44); // 300 stores its low 8 bits
}

TEST_CASE("StoreU8 pushes the stored byte like StoreIndirect pushes its value") {
  const Run result = run(moduleOf({
      {IrOpcode::PushI32, 4}, {Alloc, 0}, {IrOpcode::PushI32, 0xFFFFFFFFull}, {IrOpcode::StoreU8, 0},
      {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.value == 255);
}

TEST_CASE("a new byte region is zeroed and bytes are independent") {
  const Run result = run(moduleOf({
      {IrOpcode::PushI32, 8}, {Alloc, 0}, {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 5}, {IrOpcode::AddI64, 0},
      {IrOpcode::PushI32, 9}, {IrOpcode::StoreU8, 0}, {IrOpcode::Pop, 0},
      // byte 4 + byte 6 are still zero, byte 5 is 9: 0 + 9 + 0
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 4}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 5}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
      {IrOpcode::AddI32, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 6}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
      {IrOpcode::AddI32, 0}, {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.value == 9);
}

TEST_CASE("realloc of a byte region keeps its bytes and zeroes the new ones") {
  const Run result = run(moduleOf({
      {IrOpcode::PushI32, 4}, {Alloc, 0}, {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 2}, {IrOpcode::AddI64, 0},
      {IrOpcode::PushI32, 7}, {IrOpcode::StoreU8, 0}, {IrOpcode::Pop, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 64}, {IrOpcode::HeapRealloc, 0}, {IrOpcode::StoreLocal, 1},
      {IrOpcode::LoadLocal, 1}, {IrOpcode::PushI32, 2}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
      {IrOpcode::LoadLocal, 1}, {IrOpcode::PushI32, 63}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
      {IrOpcode::AddI32, 0}, {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.value == 7);
}

TEST_CASE("realloc to zero frees the region and a stale address faults") {
  const Run result = run(moduleOf({
      {IrOpcode::PushI32, 4}, {Alloc, 0}, {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 0}, {IrOpcode::HeapRealloc, 0}, {IrOpcode::Pop, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::LoadU8, 0}, {IrOpcode::ReturnI32, 0}}));
  CHECK_FALSE(result.ok);
  CHECK(result.error.find("invalid byte address in IR") != std::string::npos);
}

TEST_CASE("reading past a region, before it, or after it was freed faults") {
  const std::vector<IrInstruction> prologue = {{IrOpcode::PushI32, 8}, {Alloc, 0}, {IrOpcode::StoreLocal, 0}};
  const auto withTail = [&](std::vector<IrInstruction> tail) {
    std::vector<IrInstruction> all = prologue;
    all.insert(all.end(), tail.begin(), tail.end());
    return run(moduleOf(std::move(all)));
  };
  // The last byte is fine, the one after it is not.
  CHECK(withTail({{IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 7}, {IrOpcode::AddI64, 0}, {IrOpcode::LoadU8, 0},
                  {IrOpcode::ReturnI32, 0}})
            .ok);
  const Run past = withTail({{IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 8}, {IrOpcode::AddI64, 0},
                             {IrOpcode::LoadU8, 0}, {IrOpcode::ReturnI32, 0}});
  CHECK_FALSE(past.ok);
  CHECK(past.error.find("invalid byte address in IR") != std::string::npos);
  const Run before = withTail({{IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 1}, {IrOpcode::SubI64, 0},
                               {IrOpcode::LoadU8, 0}, {IrOpcode::ReturnI32, 0}});
  CHECK_FALSE(before.ok);
  const Run freed = withTail({{IrOpcode::LoadLocal, 0}, {IrOpcode::HeapFree, 0}, {IrOpcode::LoadLocal, 0},
                              {IrOpcode::LoadU8, 0}, {IrOpcode::ReturnI32, 0}});
  CHECK_FALSE(freed.ok);
  CHECK(freed.error.find("invalid byte address in IR") != std::string::npos);
  const Run store = withTail({{IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 8}, {IrOpcode::AddI64, 0},
                              {IrOpcode::PushI32, 1}, {IrOpcode::StoreU8, 0}, {IrOpcode::ReturnI32, 0}});
  CHECK_FALSE(store.ok);
  CHECK(store.error.find("invalid byte address in IR") != std::string::npos);
}

TEST_CASE("a freed byte region is reused, and the old address stays invalid") {
  // The second allocation reuses the first one's bytes under a new generation.
  const Run result = run(moduleOf({
      {IrOpcode::PushI32, 8}, {Alloc, 0}, {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI32, 99}, {IrOpcode::StoreU8, 0}, {IrOpcode::Pop, 0},
      {IrOpcode::LoadLocal, 0}, {IrOpcode::HeapFree, 0},
      {IrOpcode::PushI32, 8}, {Alloc, 0}, {IrOpcode::StoreLocal, 1},
      {IrOpcode::LoadLocal, 1}, {IrOpcode::LoadU8, 0}, // zeroed again
      {IrOpcode::LoadLocal, 0}, {IrOpcode::LoadU8, 0}, // stale address: faults
      {IrOpcode::AddI32, 0}, {IrOpcode::ReturnI32, 0}}));
  CHECK_FALSE(result.ok);
  CHECK(result.error.find("invalid byte address in IR") != std::string::npos);
}

TEST_CASE("a byte access to an aligned slot reads and writes the slot's low byte") {
  // A pointer to a u8 local or slot field dereferences with LoadU8/StoreU8 like a byte-region pointer.
  const Run loadHeapSlot = run(moduleOf({{IrOpcode::PushI32, 2}, {IrOpcode::HeapAlloc, 0}, {IrOpcode::StoreLocal, 0},
                                         {IrOpcode::LoadLocal, 0}, {IrOpcode::PushI64, 0x1FF}, {IrOpcode::StoreIndirect, 0},
                                         {IrOpcode::Pop, 0}, {IrOpcode::LoadLocal, 0}, {IrOpcode::LoadU8, 0},
                                         {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(loadHeapSlot.ok, loadHeapSlot.error);
  CHECK(loadHeapSlot.value == 0xFF);
  const Run storeLocal = run(moduleOf({{IrOpcode::AddressOfLocal, 0}, {IrOpcode::PushI32, 300}, {IrOpcode::StoreU8, 0},
                                       {IrOpcode::Pop, 0}, {IrOpcode::LoadLocal, 0}, {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(storeLocal.ok, storeLocal.error);
  CHECK(storeLocal.value == 44);
  // An unaligned slot address is still a fault.
  const Run unaligned = run(moduleOf({{IrOpcode::AddressOfLocal, 0}, {IrOpcode::PushI64, 1}, {IrOpcode::AddI64, 0},
                                      {IrOpcode::LoadU8, 0}, {IrOpcode::ReturnI32, 0}}));
  CHECK_FALSE(unaligned.ok);
}

TEST_CASE("slot and byte memory cannot be mixed") {
  const Run slotOnByte = run(moduleOf({{IrOpcode::PushI32, 16}, {Alloc, 0}, {IrOpcode::LoadIndirect, 0},
                                       {IrOpcode::ReturnI32, 0}}));
  CHECK_FALSE(slotOnByte.ok);
  CHECK(slotOnByte.error.find("slot access to a byte region in IR") != std::string::npos);
  const Run storeSlotOnByte = run(moduleOf({{IrOpcode::PushI32, 16}, {Alloc, 0}, {IrOpcode::PushI32, 1},
                                            {IrOpcode::StoreIndirect, 0}, {IrOpcode::ReturnI32, 0}}));
  CHECK_FALSE(storeSlotOnByte.ok);
  // Freeing a slot region with a byte address of the same offset is not a free of that region.
  const Run freeWrongKind = run(moduleOf({{IrOpcode::PushI32, 1}, {IrOpcode::HeapAlloc, 0}, {IrOpcode::StoreLocal, 0},
                                          {IrOpcode::PushI32, 1}, {Alloc, 0}, {IrOpcode::HeapFree, 0},
                                          {IrOpcode::LoadLocal, 0}, {IrOpcode::LoadIndirect, 0}, {IrOpcode::ReturnI32, 0}}));
  CHECK(freeWrongKind.ok);
}

TEST_CASE("a zero byte allocation is the null address and freeing it is a no-op") {
  const Run result = run(moduleOf({{IrOpcode::PushI32, 0}, {Alloc, 0}, {IrOpcode::StoreLocal, 0},
                                   {IrOpcode::LoadLocal, 0}, {IrOpcode::HeapFree, 0},
                                   {IrOpcode::LoadLocal, 0}, {IrOpcode::ReturnI32, 0}}));
  REQUIRE_MESSAGE(result.ok, result.error);
  CHECK(result.value == 0);
}

TEST_CASE("ZextU8 keeps the low eight bits") {
  const auto zext = [](int32_t value) {
    return run(moduleOf({{IrOpcode::PushI32, static_cast<uint64_t>(static_cast<uint32_t>(value))}, {IrOpcode::ZextU8, 0},
                         {IrOpcode::ReturnI32, 0}}));
  };
  CHECK(zext(0).value == 0);
  CHECK(zext(200).value == 200);
  CHECK(zext(255).value == 255);
  CHECK(zext(256).value == 0);
  CHECK(zext(257).value == 1);
  CHECK(zext(-1).value == 255);
  const Run wide = run(moduleOf({{IrOpcode::PushI64, 0x123456789Aull}, {IrOpcode::ZextU8, 0}, {IrOpcode::ReturnI64, 0}}));
  REQUIRE_MESSAGE(wide.ok, wide.error);
  CHECK(wide.value == 0x9A);
  const Run underflow = run(moduleOf({{IrOpcode::ZextU8, 0}, {IrOpcode::ReturnI32, 0}}));
  CHECK_FALSE(underflow.ok);
}

TEST_CASE("byte opcodes underflow with a clear message") {
  CHECK(run(moduleOf({{Alloc, 0}, {IrOpcode::ReturnVoid, 0}})).error.find("IR stack underflow on heap alloc bytes") !=
        std::string::npos);
  CHECK(run(moduleOf({{IrOpcode::LoadU8, 0}, {IrOpcode::ReturnVoid, 0}})).error.find("IR stack underflow on load u8") !=
        std::string::npos);
  CHECK(run(moduleOf({{IrOpcode::PushI32, 1}, {IrOpcode::StoreU8, 0}, {IrOpcode::ReturnVoid, 0}}))
            .error.find("IR stack underflow on store u8") != std::string::npos);
}

TEST_CASE("the byte opcodes survive serialization") {
  IrModule module = moduleOf({{IrOpcode::PushI32, 4}, {Alloc, 0}, {IrOpcode::PushI32, 7}, {IrOpcode::StoreU8, 0},
                              {IrOpcode::ZextU8, 0}, {IrOpcode::ReturnI32, 0}});
  std::string error;
  REQUIRE_MESSAGE(validateIrModule(module, IrValidationTarget::Vm, error), error);
  std::vector<uint8_t> bytes;
  REQUIRE_MESSAGE(serializeIr(module, bytes, error), error);
  IrModule back;
  REQUIRE_MESSAGE(deserializeIr(bytes, back, error), error);
  REQUIRE(back.functions.size() == 1);
  REQUIRE(back.functions[0].instructions.size() == module.functions[0].instructions.size());
  for (size_t i = 0; i < module.functions[0].instructions.size(); ++i) {
    CHECK(back.functions[0].instructions[i].op == module.functions[0].instructions[i].op);
    CHECK(back.functions[0].instructions[i].imm == module.functions[0].instructions[i].imm);
  }
  CHECK(run(back).value == 7);
  CHECK(IrSchemaVersion >= 28u);
}

TEST_CASE(
    "only the VM, the optimized C++ emitters, arm64 native and Wasm accept the byte opcodes") {
  // The native emitter has byte memory on macOS/arm64 only.
  constexpr bool nativeHasBytes =
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
      true;
#else
      false;
#endif
  const IrModule module = moduleOf({{IrOpcode::PushI32, 4}, {Alloc, 0}, {IrOpcode::LoadU8, 0}, {IrOpcode::ReturnI32, 0}});
  std::string error;
  CHECK(validateIrModule(module, IrValidationTarget::Vm, error));
  CHECK(validateIrModule(module, IrValidationTarget::Serialized, error));
  CHECK(validateIrModule(module, IrValidationTarget::OptCpp, error));
  CHECK(validateIrModule(module, IrValidationTarget::Cpp, error));  // emitted by the optimized emitter
  CHECK(validateIrModule(module, IrValidationTarget::Native, error) == nativeHasBytes);
  // Wasm lowers byte regions and the u8 access of them (both profiles).
  CHECK(validateIrModule(module, IrValidationTarget::Wasm, error));
  CHECK(validateIrModule(module, IrValidationTarget::WasmBrowser, error));
  error.clear();
  CHECK_FALSE(validateIrModule(module, IrValidationTarget::Glsl, error));
  CHECK(error.find("only supported by the vm") != std::string::npos);
  const IrModule zext = moduleOf({{IrOpcode::PushI32, 4}, {IrOpcode::ZextU8, 0}, {IrOpcode::ReturnI32, 0}});
  CHECK(validateIrModule(zext, IrValidationTarget::Native, error) == nativeHasBytes);
  CHECK(validateIrModule(zext, IrValidationTarget::Wasm, error));
  CHECK_FALSE(validateIrModule(zext, IrValidationTarget::Glsl, error));
}

TEST_CASE("heap core reuses the smallest free run that fits and coalesces neighbours") {
  VmHeapCore heap;
  std::string error;
  uint64_t a = 0, b = 0, c = 0, d = 0;
  REQUIRE(heap.allocateBytes(16, a, error));
  REQUIRE(heap.allocateBytes(16, b, error));
  REQUIRE(heap.allocateBytes(16, c, error));
  CHECK(heap.liveByteCount() == 48);
  CHECK(VmHeapCore::isByteAddress(a));
  CHECK((b & VmHeapCore::ByteOffsetMask) == 16);
  REQUIRE(heap.release(a, error));
  REQUIRE(heap.release(b, error));
  CHECK(heap.liveByteCount() == 16);
  // The freed neighbours form one run of 32 bytes, so 24 bytes reuse it from the start.
  REQUIRE(heap.allocateBytes(24, d, error));
  CHECK((d & VmHeapCore::ByteOffsetMask) == 0);
  CHECK(heap.byteAt(a) == nullptr); // an earlier generation of those bytes
  CHECK(heap.byteAt(d + 23) != nullptr);
  CHECK(heap.byteAt(d + 24) == nullptr);
  CHECK(heap.byteAt(c) != nullptr);
  // The remaining eight bytes are still free: eight bytes fit exactly, nine extend the heap.
  uint64_t e = 0, f = 0;
  REQUIRE(heap.allocateBytes(8, e, error));
  CHECK((e & VmHeapCore::ByteOffsetMask) == 24);
  REQUIRE(heap.allocateBytes(9, f, error));
  CHECK((f & VmHeapCore::ByteOffsetMask) == 48);
  CHECK(heap.bytes.size() == 64);
}

// Every region starts at a multiple of 8 (a 64-bit value in a region, such as the owner count of a SharedString, is
// aligned for the atomic opcodes) and is exactly as long as it was asked to be: the bytes between its end and the next
// multiple of 8 belong to no region and are not addressable.
TEST_CASE("heap core starts every byte region at a multiple of 8 and keeps its exact length") {
  VmHeapCore heap;
  std::string error;
  uint64_t a = 0, b = 0, c = 0, d = 0;
  REQUIRE(heap.allocateBytes(1, a, error));
  REQUIRE(heap.allocateBytes(3, b, error));
  REQUIRE(heap.allocateBytes(10, c, error));
  REQUIRE(heap.allocateBytes(5, d, error));
  CHECK((a & VmHeapCore::ByteOffsetMask) == 0);
  CHECK((b & VmHeapCore::ByteOffsetMask) == 8);
  CHECK((c & VmHeapCore::ByteOffsetMask) == 16);
  CHECK((d & VmHeapCore::ByteOffsetMask) == 32);
  CHECK(heap.liveByteCount() == 19);
  CHECK(heap.byteAt(a) != nullptr);
  CHECK(heap.byteAt(a + 1) == nullptr);
  CHECK(heap.byteAt(b + 2) != nullptr);
  CHECK(heap.byteAt(b + 3) == nullptr);
  CHECK(heap.byteAt(c + 9) != nullptr);
  CHECK(heap.byteAt(c + 10) == nullptr);
  // A freed region frees its whole footprint: the next region of the same size reuses it.
  REQUIRE(heap.release(b, error));
  uint64_t again = 0;
  REQUIRE(heap.allocateBytes(7, again, error));
  CHECK((again & VmHeapCore::ByteOffsetMask) == 8);
  CHECK(heap.liveByteCount() == 23);
}

TEST_CASE("heap core extends a free run at the end of the heap") {
  VmHeapCore heap;
  std::string error;
  uint64_t a = 0, b = 0, c = 0;
  REQUIRE(heap.allocateBytes(8, a, error));
  REQUIRE(heap.allocateBytes(8, b, error));
  REQUIRE(heap.release(b, error));
  REQUIRE(heap.allocateBytes(24, c, error));
  CHECK((c & VmHeapCore::ByteOffsetMask) == 8); // the free tail run was extended, not skipped
  CHECK(heap.bytes.size() == 32);
  CHECK(heap.liveByteCount() == 32);
}

TEST_CASE("heap core realloc copies the leading bytes and frees the old region") {
  VmHeapCore heap;
  std::string error;
  uint64_t region = 0, grown = 0, shrunk = 0;
  REQUIRE(heap.allocateBytes(4, region, error));
  for (uint64_t i = 0; i < 4; ++i) {
    *heap.byteAt(region + i) = static_cast<uint8_t>(10 + i);
  }
  REQUIRE(heap.reallocate(region, 8, grown, error));
  CHECK(heap.byteAt(region) == nullptr);
  CHECK(*heap.byteAt(grown + 3) == 13);
  CHECK(*heap.byteAt(grown + 7) == 0);
  REQUIRE(heap.reallocate(grown, 2, shrunk, error));
  CHECK(*heap.byteAt(shrunk + 1) == 11);
  CHECK(heap.byteAt(shrunk + 2) == nullptr);
  CHECK(heap.liveByteCount() == 2);
  uint64_t none = 1;
  REQUIRE(heap.reallocate(shrunk, 0, none, error));
  CHECK(none == 0);
  CHECK(heap.liveByteCount() == 0);
  // Realloc of the null address allocates slots, as before; byte regions start with allocateBytes.
  uint64_t slots = 0;
  REQUIRE(heap.reallocate(0, 2, slots, error));
  CHECK_FALSE(VmHeapCore::isByteAddress(slots));
}

TEST_CASE("heap core rejects freeing an address it does not hold") {
  VmHeapCore heap;
  std::string error;
  uint64_t region = 0;
  REQUIRE(heap.allocateBytes(4, region, error));
  CHECK_FALSE(heap.release(region + 1, error)); // inside, but not the start
  CHECK(error.find("invalid heap free address in IR") != std::string::npos);
  REQUIRE(heap.release(region, error));
  CHECK_FALSE(heap.release(region, error)); // already freed
  uint64_t out = 0;
  CHECK_FALSE(heap.reallocate(region, 8, out, error));
}

TEST_CASE("heap core grows a slot allocation in place when the slots after it are free") {
  VmHeapCore heap;
  std::string error;
  uint64_t a = 0, b = 0, grown = 0;
  REQUIRE(heap.allocate(2, a, error));
  REQUIRE(heap.allocate(3, b, error));
  *heap.slotAt(a) = 11;
  *heap.slotAt(a + VmHeapCore::SlotBytes) = 12;
  REQUIRE(heap.release(b, error));
  // The free run after `a` holds the two new slots: same first slot, next generation, values kept.
  REQUIRE(heap.reallocate(a, 4, grown, error));
  CHECK((grown & VmHeapCore::OffsetMask) == (a & VmHeapCore::OffsetMask));
  CHECK(grown != a);
  CHECK(heap.slotAt(a) == nullptr);
  CHECK(*heap.slotAt(grown) == 11);
  CHECK(*heap.slotAt(grown + VmHeapCore::SlotBytes) == 12);
  CHECK(*heap.slotAt(grown + 3 * VmHeapCore::SlotBytes) == 0);
  CHECK(heap.slots.size() == 5); // one slot of the free run is left
  // At the end of the heap the storage grows under it.
  uint64_t tail = 0, tailGrown = 0;
  REQUIRE(heap.allocate(1, tail, error));
  CHECK((tail & VmHeapCore::OffsetMask) == 4 * VmHeapCore::SlotBytes);
  REQUIRE(heap.reallocate(tail, 100, tailGrown, error));
  CHECK((tailGrown & VmHeapCore::OffsetMask) == 4 * VmHeapCore::SlotBytes);
  CHECK(heap.slots.size() == 104);
  CHECK_FALSE(heap.release(tail, error)); // the address from before the realloc
  REQUIRE(heap.release(tailGrown, error));
}

TEST_CASE("heap core moves a growing allocation whose next slots are live") {
  VmHeapCore heap;
  std::string error;
  uint64_t a = 0, b = 0, grown = 0;
  REQUIRE(heap.allocate(2, a, error));
  REQUIRE(heap.allocate(2, b, error));
  *heap.slotAt(a) = 7;
  REQUIRE(heap.reallocate(a, 3, grown, error));
  CHECK((grown & VmHeapCore::OffsetMask) == 4 * VmHeapCore::SlotBytes);
  CHECK(*heap.slotAt(grown) == 7);
  CHECK(heap.slotAt(a) == nullptr);
  CHECK(*heap.slotAt(b) == 0);
  uint64_t again = 0;
  CHECK_FALSE(heap.reallocate(a, 8, again, error));
  CHECK(error.find("invalid heap realloc address in IR") != std::string::npos);
}

TEST_CASE("heap core reserves its slot storage ahead instead of copying it as it grows") {
  VmHeapCore heap;
  std::string error;
  uint64_t first = 0;
  REQUIRE(heap.allocate(1, first, error));
  const uint64_t *storage = heap.slots.data();
  CHECK(heap.slots.capacity() >= (size_t{1} << 20));
  CHECK(heap.states.capacity() >= (size_t{1} << 20));
  for (int i = 0; i < 1000; ++i) {
    uint64_t address = 0;
    REQUIRE(heap.allocate(64, address, error));
    CHECK(*heap.slotAt(address + 63 * VmHeapCore::SlotBytes) == 0);
  }
  CHECK(heap.slots.data() == storage);
  CHECK(heap.slots.size() == 64001);
}

TEST_CASE("heap core refuses a byte allocation that cannot be addressed") {
  VmHeapCore heap;
  std::string error;
  uint64_t address = 0;
  for (const uint64_t huge : {UINT64_MAX,
                              UINT64_MAX - 6,
                              UINT64_MAX - 7,
                              VmHeapCore::ArenaSpan + 1,
                              VmHeapCore::ByteOffsetMask + 1}) {
    error.clear();
    CHECK_FALSE(heap.allocateBytes(huge, address, error));
    CHECK(error == "VM heap allocation overflow");
    CHECK(heap.liveByteCount() == 0);
    CHECK(heap.bytes.empty());
    CHECK(heap.byteStates.empty());
  }

  // A pre-existing free run must not let a wrapped-around footprint match and overwrite byteStates.
  uint64_t recycled = 0;
  REQUIRE(heap.allocateBytes(16, recycled, error));
  REQUIRE(heap.release(recycled, error));
  for (const uint64_t huge : {UINT64_MAX, UINT64_MAX - 6, VmHeapCore::ArenaSpan + 1}) {
    error.clear();
    CHECK_FALSE(heap.allocateBytes(huge, address, error));
    CHECK(error == "VM heap allocation overflow");
    CHECK(heap.liveByteCount() == 0);
  }

  // Reallocating a live region to an oversized count also fails without disturbing the existing region.
  uint64_t live = 0;
  REQUIRE(heap.allocateBytes(4, live, error));
  *heap.byteAt(live) = 42;
  for (const uint64_t huge : {UINT64_MAX, UINT64_MAX - 6, VmHeapCore::ArenaSpan + 1}) {
    error.clear();
    uint64_t grown = 0;
    CHECK_FALSE(heap.reallocate(live, huge, grown, error));
    CHECK(error == "VM heap allocation overflow");
  }
  REQUIRE(heap.byteAt(live) != nullptr);
  CHECK(*heap.byteAt(live) == 42);

  // VM HeapAllocBytes fails cleanly on the same boundary sizes.
  for (const uint64_t huge : {UINT64_MAX, UINT64_MAX - 6, VmHeapCore::ArenaSpan + 1}) {
    const Run overflow =
        run(moduleOf({{IrOpcode::PushI64, huge}, {Alloc, 0}, {IrOpcode::ReturnI32, 0}}));
    CHECK_FALSE(overflow.ok);
    CHECK(overflow.error == "VM heap allocation overflow");
  }
}

TEST_CASE("heap core keeps every byte of three interleaved regions apart") {
  // Sizes that share 16-byte granules (37 bytes at 0, 5 at 37 and 50 at 42), accessed in turn on every byte
  // (TODO-5793).
  VmHeapCore heap;
  std::string error;
  const uint64_t sizes[3] = {37, 5, 50};
  uint64_t regions[3] = {0, 0, 0};
  for (int r = 0; r < 3; ++r) {
    REQUIRE(heap.allocateBytes(sizes[r], regions[r], error));
  }
  for (uint64_t i = 0; i < 50; ++i) {
    for (int r = 0; r < 3; ++r) {
      if (i < sizes[r]) {
        uint8_t *byte = heap.byteAt(regions[r] + i);
        REQUIRE(byte != nullptr);
        *byte = static_cast<uint8_t>(r * 64 + i);
      }
    }
  }
  for (uint64_t i = 0; i < 50; ++i) {
    for (int r = 0; r < 3; ++r) {
      if (i < sizes[r]) {
        CHECK(*heap.byteAt(regions[r] + i) == static_cast<uint8_t>(r * 64 + i));
      }
    }
  }
  for (int r = 0; r < 3; ++r) {
    CHECK(heap.byteAt(regions[r] + sizes[r]) ==
          nullptr); // the next region's first byte, or past the heap
    CHECK(heap.byteSpan(regions[r], sizes[r]) == heap.byteAt(regions[r]));
    CHECK(heap.byteSpan(regions[r], sizes[r] + 1) == nullptr);
    CHECK(heap.byteSpan(regions[r] + 1, sizes[r] - 1) == heap.byteAt(regions[r] + 1));
  }
  // Freeing the middle one leaves its neighbours' bytes and checks as they were.
  REQUIRE(heap.release(regions[1], error));
  CHECK(heap.byteAt(regions[1]) == nullptr);
  CHECK(heap.byteSpan(regions[1], 2) == nullptr);
  CHECK(*heap.byteAt(regions[0] + 36) == 36);
  CHECK(heap.byteAt(regions[0] + 37) == nullptr);
  CHECK(*heap.byteAt(regions[2]) == 128);
  CHECK(heap.byteSpan(regions[2], 50) != nullptr);
  CHECK_FALSE(heap.release(regions[1], error));
  CHECK(error == "invalid heap free address in IR: " + std::to_string(regions[1]));
}

TEST_CASE("byte accesses fault one past a region, after its free and after its reuse") {
  // Three adjacent 8-byte regions sharing granules, in locals 0, 1 and 2.
  const std::vector<IrInstruction> prologue = {{IrOpcode::PushI32, 8},
                                               {Alloc, 0},
                                               {IrOpcode::StoreLocal, 0},
                                               {IrOpcode::PushI32, 8},
                                               {Alloc, 0},
                                               {IrOpcode::StoreLocal, 1},
                                               {IrOpcode::PushI32, 8},
                                               {Alloc, 0},
                                               {IrOpcode::StoreLocal, 2}};
  const auto withTail = [&](std::vector<IrInstruction> tail) {
    std::vector<IrInstruction> all = prologue;
    all.insert(all.end(), tail.begin(), tail.end());
    return run(moduleOf(std::move(all)));
  };
  // One past the first region is the second region's first byte, under the first one's generation.
  const Run past = withTail({{IrOpcode::LoadLocal, 0},
                             {IrOpcode::PushI32, 8},
                             {IrOpcode::AddI64, 0},
                             {IrOpcode::LoadU8, 0},
                             {IrOpcode::ReturnI32, 0}});
  CHECK_FALSE(past.ok);
  CHECK(past.error.find("invalid byte address in IR: ") != std::string::npos);
  const Run freed = withTail({{IrOpcode::LoadLocal, 1},
                              {IrOpcode::HeapFree, 0},
                              {IrOpcode::LoadLocal, 1},
                              {IrOpcode::LoadU8, 0},
                              {IrOpcode::ReturnI32, 0}});
  CHECK_FALSE(freed.ok);
  CHECK(freed.error.find("invalid byte address in IR: ") != std::string::npos);
  // The middle region is freed and its bytes go to a new region (local 3): the new address works, the old one,
  // a different generation of the same bytes, faults.
  const std::vector<IrInstruction> reuse = {{IrOpcode::LoadLocal, 1},
                                            {IrOpcode::HeapFree, 0},
                                            {IrOpcode::PushI32, 8},
                                            {Alloc, 0},
                                            {IrOpcode::StoreLocal, 3},
                                            {IrOpcode::LoadLocal, 3},
                                            {IrOpcode::PushI32, 7},
                                            {IrOpcode::AddI64, 0},
                                            {IrOpcode::PushI32, 5},
                                            {IrOpcode::StoreU8, 0},
                                            {IrOpcode::Pop, 0}};
  std::vector<IrInstruction> fresh = reuse;
  fresh.insert(fresh.end(),
               {{IrOpcode::LoadLocal, 3},
                {IrOpcode::PushI32, 7},
                {IrOpcode::AddI64, 0},
                {IrOpcode::LoadU8, 0},
                {IrOpcode::ReturnI32, 0}});
  const Run reused = withTail(fresh);
  CHECK(reused.ok);
  CHECK(reused.value == 5);
  std::vector<IrInstruction> stale = reuse;
  stale.insert(stale.end(),
               {{IrOpcode::LoadLocal, 1},
                {IrOpcode::PushI32, 7},
                {IrOpcode::AddI64, 0},
                {IrOpcode::LoadU8, 0},
                {IrOpcode::ReturnI32, 0}});
  const Run old = withTail(stale);
  CHECK_FALSE(old.ok);
  CHECK(old.error.find("invalid byte address in IR: ") != std::string::npos);
}

TEST_CASE("byteAtHit answers every byte access exactly like byteAt") {
  // optexe's loads and stores ask byteAtHit: a block that fills whole granules, regions that share a granule, one
  // past a region, a freed region and a stale generation must get byteAt's answer.
  VmHeapCore heap;
  std::string error;
  uint64_t big = 0;
  uint64_t small = 0;
  uint64_t other = 0;
  REQUIRE(heap.allocateBytes(1000, big, error));
  REQUIRE(heap.allocateBytes(5, small, error));
  REQUIRE(heap.allocateBytes(9, other, error));
  for (uint64_t i = 0; i <= 1000; ++i) {
    CHECK(heap.byteAtHit(big + i) == heap.byteAt(big + i));
  }
  for (uint64_t i = 0; i <= 9; ++i) {
    CHECK(heap.byteAtHit(small + i) == heap.byteAt(small + i));
    CHECK(heap.byteAtHit(other + i) == heap.byteAt(other + i));
  }
  CHECK(heap.byteAtHit(big + 500) != nullptr);
  CHECK(heap.byteAtHit(small + 5) == nullptr);
  CHECK(heap.byteAtHit(0) == nullptr);
  REQUIRE(heap.releaseBytes(big, error));
  for (uint64_t i = 0; i < 1000; i += 37) {
    CHECK(heap.byteAtHit(big + i) == nullptr);
  }
  uint64_t reused = 0;
  REQUIRE(heap.allocateBytes(1000, reused, error));
  for (uint64_t i = 0; i < 1000; i += 37) {
    CHECK(heap.byteAtHit(reused + i) == heap.byteAt(reused + i));
    CHECK(heap.byteAtHit(big + i) == heap.byteAt(big + i));
  }
}

TEST_CASE("vm host-call Text marshaling bounds scan to the live byte region") {
  // Direct VmHeapCore::byteRegion checks: exact bounds and generation checks.
  {
    VmHeapCore heap;
    std::string error;
    uint64_t first = 0;
    uint64_t second = 0;
    uint64_t padded = 0;
    REQUIRE(heap.allocateBytes(8, first, error));
    REQUIRE(heap.allocateBytes(4, second, error));
    REQUIRE(heap.allocateBytes(5, padded, error));
    uint64_t remaining = 99;
    CHECK(heap.byteRegion(first, remaining) == heap.byteAt(first));
    CHECK(remaining == 8);
    CHECK(heap.byteRegion(first + 3, remaining) == heap.byteAt(first + 3));
    CHECK(remaining == 5);
    CHECK(heap.byteRegion(padded + 4, remaining) == heap.byteAt(padded + 4));
    CHECK(remaining == 1);
    CHECK(heap.byteRegion(padded + 5, remaining) == nullptr);
    CHECK(remaining == 0);
    REQUIRE(heap.releaseBytes(first, error));
    CHECK(heap.byteRegion(first, remaining) == nullptr);
    CHECK(remaining == 0);
  }

  // Helper to emit StoreU8 for each character of a non-NUL-terminated byte sequence at local `localIdx`.
  const auto emitFill =
      [](std::vector<IrInstruction> &code, uint64_t localIdx, std::string_view text) {
        for (size_t i = 0; i < text.size(); ++i) {
          code.push_back({IrOpcode::LoadLocal, localIdx});
          code.push_back({IrOpcode::PushI64, static_cast<uint64_t>(i)});
          code.push_back({IrOpcode::AddI64, 0});
          code.push_back({IrOpcode::PushI32, static_cast<uint64_t>(static_cast<uint8_t>(text[i]))});
          code.push_back({IrOpcode::StoreU8, 0});
          code.push_back({IrOpcode::Pop, 0});
        }
      };

  std::vector<std::string> observed;
  VmHostFunctions hosts;
  hosts.bind("inspect_text",
             VmHostBinding{{IrHostValueKind::Text},
                           IrHostValueKind::I32,
                           [&observed](const uint64_t *args, uint64_t &result, std::string &) {
                             const auto *view = reinterpret_cast<const std::string_view *>(
                                 static_cast<uintptr_t>(args[0]));
                             observed.emplace_back(*view);
                             result = static_cast<uint64_t>(view->size());
                             return true;
                           }});

  // Adjacent non-zero byte region immediately after an unterminated 8-byte region must not be read.
  {
    observed.clear();
    IrModule module;
    module.hostImports.push_back({"inspect_text", {IrHostValueKind::Text}, IrHostValueKind::I32});
    IrFunction main;
    main.name = "/main";
    auto &code = main.instructions;
    // local 0: 8-byte unterminated region "ABCDEFGH"
    code.push_back({IrOpcode::PushI32, 8});
    code.push_back({Alloc, 0});
    code.push_back({IrOpcode::StoreLocal, 0});
    emitFill(code, 0, "ABCDEFGH");
    // local 1: immediately adjacent 4-byte non-zero region "WXYZ"
    code.push_back({IrOpcode::PushI32, 4});
    code.push_back({Alloc, 0});
    code.push_back({IrOpcode::StoreLocal, 1});
    emitFill(code, 1, "WXYZ");
    // Call inspect_text(local 0) and inspect_text(local 0 + 3)
    code.push_back({IrOpcode::LoadLocal, 0});
    code.push_back({IrOpcode::CallHost, 0});
    code.push_back({IrOpcode::LoadLocal, 0});
    code.push_back({IrOpcode::PushI64, 3});
    code.push_back({IrOpcode::AddI64, 0});
    code.push_back({IrOpcode::CallHost, 0});
    code.push_back({IrOpcode::AddI32, 0});
    // Embedded NUL inside region still stops at NUL: overwrite byte 2 with 0 and pass local 0
    code.push_back({IrOpcode::LoadLocal, 0});
    code.push_back({IrOpcode::PushI64, 2});
    code.push_back({IrOpcode::AddI64, 0});
    code.push_back({IrOpcode::PushI32, 0});
    code.push_back({IrOpcode::StoreU8, 0});
    code.push_back({IrOpcode::Pop, 0});
    code.push_back({IrOpcode::LoadLocal, 0});
    code.push_back({IrOpcode::CallHost, 0});
    code.push_back({IrOpcode::AddI32, 0});
    code.push_back({IrOpcode::ReturnI32, 0});
    module.functions.push_back(std::move(main));
    module.entryIndex = 0;

    uint64_t raw = 0;
    std::string error;
    REQUIRE_MESSAGE(Vm{}.execute(module, raw, error, std::vector<std::string_view>{"prog"}, hosts),
                    error);
    CHECK(static_cast<int32_t>(raw) == 15);
    REQUIRE(observed.size() == 3);
    CHECK(observed[0] == "ABCDEFGH");
    CHECK(observed[1] == "DEFGH");
    CHECK(observed[2] == "AB");
  }

  // Adjacent VmTextHeap 32-byte blocks in the same chunk must stay bounded to the block size.
  {
    observed.clear();
    IrModule module;
    module.hostImports.push_back({"inspect_text", {IrHostValueKind::Text}, IrHostValueKind::I32});
    module.hostImports.push_back(
        {"std/text/__pstext_alloc", {IrHostValueKind::U64}, IrHostValueKind::U64});
    IrFunction main;
    main.name = "/main";
    auto &code = main.instructions;
    code.push_back({IrOpcode::PushI64, 32});
    code.push_back({IrOpcode::CallHost, 1});
    code.push_back({IrOpcode::StoreLocal, 0});
    const std::string full32 = "0123456789abcdefghijklmnopqrstuv";
    emitFill(code, 0, full32);
    code.push_back({IrOpcode::PushI64, 32});
    code.push_back({IrOpcode::CallHost, 1});
    code.push_back({IrOpcode::StoreLocal, 1});
    emitFill(code, 1, "NEXT");
    code.push_back({IrOpcode::LoadLocal, 0});
    code.push_back({IrOpcode::CallHost, 0});
    code.push_back({IrOpcode::ReturnI32, 0});
    module.functions.push_back(std::move(main));
    module.entryIndex = 0;

    uint64_t raw = 0;
    std::string error;
    REQUIRE_MESSAGE(Vm{}.execute(module, raw, error, std::vector<std::string_view>{"prog"}, hosts),
                    error);
    CHECK(static_cast<int32_t>(raw) == 32);
    REQUIRE(observed.size() == 1);
    CHECK(observed[0] == full32);
  }

  // Freed byte region passed as Text fails with invalid text address.
  {
    IrModule module;
    module.hostImports.push_back({"inspect_text", {IrHostValueKind::Text}, IrHostValueKind::I32});
    IrFunction main;
    main.name = "/main";
    main.instructions = {
        {IrOpcode::PushI32, 8},
        {Alloc, 0},
        {IrOpcode::StoreLocal, 0},
        {IrOpcode::LoadLocal, 0},
        {IrOpcode::HeapFree, 0},
        {IrOpcode::LoadLocal, 0},
        {IrOpcode::CallHost, 0},
        {IrOpcode::ReturnI32, 0},
    };
    module.functions.push_back(std::move(main));
    module.entryIndex = 0;

    uint64_t raw = 0;
    std::string error;
    CHECK_FALSE(Vm{}.execute(module, raw, error, std::vector<std::string_view>{"prog"}, hosts));
    CHECK(error.find("invalid text address passed to host function inspect_text") !=
          std::string::npos);
  }
}

// ---- foreign (borrowed) byte regions (TODO-7952) ----

TEST_CASE("a registered foreign region reads and writes through byteAt and byteSpan") {
  VmHeapCore heap;
  uint8_t memory[8] = {'p', 'r', 'i', 'm', 'e', 's', 't', 'r'};
  uint64_t address = 0;
  std::string error;
  REQUIRE(heap.registerForeign(memory, sizeof memory, false, address, error));
  CHECK(VmHeapCore::isForeignAddress(address));
  CHECK(VmHeapCore::isByteAddress(address));
  REQUIRE(heap.byteAt(address) == memory);
  REQUIRE(heap.byteAt(address + 7) == memory + 7);
  CHECK(heap.byteAt(address + 8) == nullptr);
  CHECK(heap.byteSpan(address + 2, 6) == memory + 2);
  CHECK(heap.byteSpan(address + 2, 7) == nullptr);
  uint64_t remaining = 0;
  CHECK(heap.byteRegion(address + 3, remaining) == memory + 3);
  CHECK(remaining == 5);
  CHECK(heap.byteAtStoreHit(address + 1) == memory + 1);
  CHECK(heap.foreignFault(address + 8, 1, false).find("access past the end of a foreign byte region") == 0);
  CHECK(heap.liveForeignCount() == 1);
  CHECK(heap.liveByteCount() == 0);
}

TEST_CASE("a read-only foreign region refuses stores and writable spans") {
  VmHeapCore heap;
  const uint8_t memory[4] = {1, 2, 3, 4};
  uint64_t address = 0;
  std::string error;
  REQUIRE(heap.registerForeign(memory, sizeof memory, true, address, error));
  CHECK(heap.byteAt(address) == memory);
  CHECK(heap.byteSpan(address, 4) == memory);
  CHECK(heap.byteAtStoreHit(address) == nullptr);
  CHECK(heap.byteSpan(address, 4, true) == nullptr);
  CHECK(heap.foreignFault(address, 1, true) == "store to a read-only foreign byte region");
}

TEST_CASE("a released foreign region faults, and its number is reused with a new generation") {
  VmHeapCore heap;
  uint8_t first[4] = {};
  uint8_t second[4] = {};
  uint64_t oldAddress = 0;
  uint64_t newAddress = 0;
  std::string error;
  REQUIRE(heap.registerForeign(first, sizeof first, false, oldAddress, error));
  REQUIRE(heap.releaseForeign(oldAddress, error));
  CHECK(heap.byteAt(oldAddress) == nullptr);
  CHECK(heap.byteSpan(oldAddress, 1) == nullptr);
  CHECK(heap.foreignFault(oldAddress, 1, false) == "foreign byte region was released");
  CHECK_FALSE(heap.releaseForeign(oldAddress, error));
  REQUIRE(heap.registerForeign(second, sizeof second, false, newAddress, error));
  CHECK(newAddress != oldAddress);
  CHECK(heap.byteAt(newAddress) == second);
  CHECK(heap.byteAt(oldAddress) == nullptr);
  CHECK(heap.liveForeignCount() == 1);
}

TEST_CASE("foreign regions are bounded and never alias managed byte regions") {
  VmHeapCore heap;
  uint8_t memory[1] = {};
  uint64_t managed = 0;
  std::string error;
  REQUIRE(heap.allocateBytes(16, managed, error));
  uint64_t address = 0;
  CHECK_FALSE(heap.registerForeign(nullptr, 4, false, address, error));
  CHECK_FALSE(heap.registerForeign(memory, VmHeapCore::ForeignMaxBytes, false, address, error));
  REQUIRE(heap.registerForeign(nullptr, 0, false, address, error));
  CHECK(address == 0);
  std::vector<uint64_t> addresses;
  for (uint64_t i = 0; i < VmHeapCore::ForeignMaxRegions; ++i) {
    REQUIRE(heap.registerForeign(memory, 1, false, address, error));
    addresses.push_back(address);
  }
  CHECK_FALSE(heap.registerForeign(memory, 1, false, address, error));
  CHECK(error == "too many foreign byte regions are registered");
  CHECK(heap.byteAt(managed) != nullptr);
  CHECK(heap.byteAt(managed + 16) == nullptr);
  CHECK(heap.byteAt(addresses.front()) == memory);
  CHECK(heap.byteAt(addresses.back()) == memory);
  for (const uint64_t held : addresses) {
    CHECK(held != managed);
  }
}
