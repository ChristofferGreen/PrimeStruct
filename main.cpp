#include <algorithm>
#include <atomic>
#include <bit>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <pthread.h>
#include <set>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

extern "C" {
int32_t tls_pending(int32_t);
int32_t net_listen(int32_t, int32_t, int32_t);
int32_t ps_os_log_line(const char *);
int64_t tls_send(int32_t, uint8_t *, uint64_t, int32_t);
int64_t net_send(int32_t, uint8_t *, uint64_t, int32_t);
int32_t net_accept(int32_t, int32_t);
int32_t net_close(int32_t);
int32_t net_port(int32_t);
int32_t tls_close(int32_t);
const char * ps_os_env_or(const char *, const char *);
int64_t ps_os_monotonic_ms(void);
int64_t ps_os_file_size(const char *);
int64_t ps_os_read_file(const char *, uint8_t *, uint64_t);
bool ps_os_stop_requested(void);
int32_t net_poll(uint8_t *, uint64_t, int32_t);
int64_t tls_recv(int32_t, uint8_t *, uint64_t, int32_t);
int64_t net_recv(int32_t, uint8_t *, uint64_t, int32_t);
int32_t tls_begin(int32_t, int32_t);
int32_t tls_handshake(int32_t, int32_t);
}

namespace {
class VmHeapCore { public: static constexpr uint64_t SlotBytes = 16; static constexpr uint64_t Tag = uint64_t{1} << 63; static constexpr unsigned GenerationShift = 48; static constexpr uint64_t GenerationMask = 0x7FFF; static constexpr uint64_t OffsetMask = (uint64_t{1} << GenerationShift) - 1; static constexpr unsigned ArenaShift = 41; static constexpr unsigned MaxArenas = 64; static constexpr uint64_t ArenaSpan = uint64_t{1} << ArenaShift; static constexpr uint64_t MaxSlots = ArenaSpan / SlotBytes; static constexpr uint16_t LiveBit = 0x8000; template <typename T> struct ZeroedAllocator { using value_type = T; ZeroedAllocator() = default; template <typename U> ZeroedAllocator(const ZeroedAllocator<U> &) {} static constexpr std::size_t MappedBytes = std::size_t{1} << 30; T *allocate(std::size_t count) { void *memory = nullptr; if (count >= MappedBytes / sizeof(T)) { memory = mmap(nullptr, count * sizeof(T), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0); if (memory == MAP_FAILED) { memory = nullptr; } } else { memory = std::calloc(count, sizeof(T)); } if (memory == nullptr) { throw std::bad_alloc(); } return static_cast<T *>(memory); } void deallocate(T *memory, std::size_t count) { if (count >= MappedBytes / sizeof(T)) { munmap(memory, count * sizeof(T)); } else { std::free(memory); } } template <typename U> void construct(U *) {} template <typename U, typename... Args> void construct(U *place, Args &&...args) { ::new (static_cast<void *>(place)) U(std::forward<Args>(args)...); } template <typename U> bool operator==(const ZeroedAllocator<U> &) const { return true; } template <typename U> bool operator!=(const ZeroedAllocator<U> &) const { return false; } }; std::vector<uint64_t, ZeroedAllocator<uint64_t>> slots; std::vector<uint16_t, ZeroedAllocator<uint16_t>> states; uint64_t *slotAt(uint64_t address) { const uint64_t index = (address & OffsetMask) / SlotBytes - slotBase_; if (index < slotBound_ && __atomic_load_n(states.data() + index, __ATOMIC_RELAXED) == static_cast<uint16_t>(address >> GenerationShift)) [[likely]] { uint64_t *slot = slots.data() + index; if (slot == nullptr) { __builtin_unreachable(); } return slot; } return slotAtRemote(address); } struct Guard { std::mutex *lock; explicit Guard(std::mutex *held) : lock(held) { if (lock != nullptr) { lock->lock(); } } ~Guard() { if (lock != nullptr) { lock->unlock(); } } Guard(const Guard &) = delete; Guard &operator=(const Guard &) = delete; }; bool shareAsArena(unsigned index, VmHeapCore **table, std::mutex *lock, void *companion, uint64_t slotCapacity, uint64_t byteCapacity, std::string & error) { if (index >= MaxArenas || (index != 0 && (!slots.empty() || !bytes.empty()))) { error = "invalid thread heap arena"; return false; } slotCapacity = std::min(slotCapacity, MaxSlots); byteCapacity = std::min(byteCapacity, ArenaSpan); try { slots.reserve(static_cast<size_t>(slotCapacity)); states.reserve(slots.capacity()); bytes.reserve(static_cast<size_t>(byteCapacity)); byteStates.reserve((bytes.capacity() + GranuleBytes - 1) >> GranuleShift); } catch (const std::bad_alloc &) { error = "cannot reserve address space for a thread heap"; return false; } arena_ = index; arenaBits_ = static_cast<uint64_t>(index) << ArenaShift; slotBase_ = arenaBits_ / SlotBytes; byteBase_ = arenaBits_; slotBound_ = std::min(slots.capacity(), states.capacity()); granuleBound_ = byteStates.capacity(); pinned_ = true; lock_ = lock; companion_ = companion; arenas_ = table; __atomic_store_n(table + index, this, __ATOMIC_RELEASE); return true; } unsigned arena() const { return arena_; } uint64_t slowByteReads() const { return __atomic_load_n(&slowByteReads_, __ATOMIC_RELAXED); } void *companion() const { return companion_; } bool isRemote(uint64_t address) const { return arenas_ != nullptr && (address & Tag) != 0 && ((address >> ArenaShift) & (MaxArenas - 1)) != arena_; } VmHeapCore *arenaOf(uint64_t address) const { return __atomic_load_n(arenas_ + ((address >> ArenaShift) & (MaxArenas - 1)), __ATOMIC_ACQUIRE); } bool releaseRemote(uint64_t address, bool text, std::string & error) { VmHeapCore *owner = arenaOf(address); if (owner == nullptr) { error = "invalid heap free address in IR: " + std::to_string(address); return false; } const Guard guard(owner->lock_); owner->remoteFrees_.emplace_back(address, text); __atomic_store_n(&owner->hasRemoteFrees_, true, __ATOMIC_RELAXED); return true; } bool threaded() const { return lock_ != nullptr; } bool hasRemoteFrees() const { return __atomic_load_n(&hasRemoteFrees_, __ATOMIC_RELAXED); } void takeRemoteFrees(std::vector<std::pair<uint64_t, bool>> & out) { const Guard guard(lock_); out.swap(remoteFrees_); __atomic_store_n(&hasRemoteFrees_, false, __ATOMIC_RELAXED); } bool allocate(uint64_t count, uint64_t & address, std::string & error) { if (lock_ == nullptr) [[likely]] { return allocateOwn(count, address, error); } const Guard guard(lock_); return allocateOwn(count, address, error); } bool allocateBytes(uint64_t count, uint64_t & address, std::string & error) { if (lock_ == nullptr) [[likely]] { return allocateBytesOwn(count, address, error); } const Guard guard(lock_); return allocateBytesOwn(count, address, error); } bool reallocateBytes(uint64_t address, uint64_t count, uint64_t & newAddress, std::string & error) { if (lock_ == nullptr) [[likely]] { return reallocateBytesOwn(address, count, newAddress, error); } if (isRemote(address)) { return reallocateRemote(address, count, newAddress, error); } const Guard guard(lock_); return reallocateBytesOwn(address, count, newAddress, error); } bool releaseBytes(uint64_t address, std::string & error) { if (lock_ == nullptr) [[likely]] { return releaseBytesOwn(address, error); } if (isRemote(address)) { return releaseRemote(address, false, error); } const Guard guard(lock_); return releaseBytesOwn(address, error); } bool release(uint64_t address, std::string & error) { if (lock_ == nullptr) [[likely]] { return releaseOwn(address, error); } if (isRemote(address)) { return releaseRemote(address, false, error); } const Guard guard(lock_); return releaseOwn(address, error); } bool reallocate(uint64_t address, uint64_t count, uint64_t & newAddress, std::string & error) { if (lock_ == nullptr) [[likely]] { return reallocateOwn(address, count, newAddress, error); } if (isRemote(address)) { return reallocateRemote(address, count, newAddress, error); } const Guard guard(lock_); return reallocateOwn(address, count, newAddress, error); } private: uint64_t slotBase_ = 0; uint64_t slotBound_ = 0; uint64_t byteBase_ = 0; uint64_t granuleBound_ = 0; uint64_t arenaBits_ = 0; VmHeapCore *remoteOwner_ = nullptr; uint64_t slowByteReads_ = 0; unsigned arena_ = 0; bool pinned_ = false; bool hasRemoteFrees_ = false; std::mutex *lock_ = nullptr; VmHeapCore **arenas_ = nullptr; void *companion_ = nullptr; std::vector<std::pair<uint64_t, bool>> remoteFrees_; [[gnu::noinline, gnu::cold, gnu::pure]] uint64_t *slotAtRemote(uint64_t address) const { if (arenas_ == nullptr || (address & Tag) == 0 || isByteAddress(address)) { return nullptr; } VmHeapCore *owner = arenaOf(address); if (owner == nullptr || owner == this) { return nullptr; } const uint64_t index = (address & OffsetMask) / SlotBytes - owner->slotBase_; if (index < owner->slotBound_ && __atomic_load_n(owner->states.data() + index, __ATOMIC_RELAXED) == static_cast<uint16_t>(address >> GenerationShift)) { return owner->slots.data() + index; } return nullptr; } VmHeapCore *ownerOf(uint64_t address) { return isRemote(address) ? arenaOf(address) : this; } const VmHeapCore *ownerOf(uint64_t address) const { return isRemote(address) ? arenaOf(address) : this; } bool reallocateRemote(uint64_t address, uint64_t count, uint64_t & newAddress, std::string & error) { VmHeapCore *owner = arenaOf(address); if (owner == nullptr) { error = "invalid heap realloc address in IR: " + std::to_string(address); return false; } const bool isBytes = isByteAddress(address); if (owner == this) { const Guard guard(lock_); return isBytes ? reallocateBytesOwn(address, count, newAddress, error) : reallocateOwn(address, count, newAddress, error); } if (count == 0) { const Guard guard(owner->lock_); const auto block = isBytes ? owner->liveByteRegionAt(address) : owner->liveAllocationAt(address); if (block == (isBytes ? owner->byteLive_.end() : owner->live_.end())) { error = "invalid heap realloc address in IR: " + std::to_string(address); return false; } newAddress = 0; owner->remoteFrees_.emplace_back(address, false); __atomic_store_n(&owner->hasRemoteFrees_, true, __ATOMIC_RELAXED); return true; } std::mutex *firstLock = lock_; std::mutex *secondLock = owner->lock_; if (firstLock == secondLock) { secondLock = nullptr; } else if (reinterpret_cast<std::uintptr_t>(secondLock) < reinterpret_cast<std::uintptr_t>(firstLock)) { std::swap(firstLock, secondLock); } const Guard firstGuard(firstLock); const Guard secondGuard(secondLock); const auto block = isBytes ? owner->liveByteRegionAt(address) : owner->liveAllocationAt(address); if (block == (isBytes ? owner->byteLive_.end() : owner->live_.end())) { error = "invalid heap realloc address in IR: " + std::to_string(address); return false; } const uint64_t oldBase = block->first; const uint64_t oldCount = block->second.first; newAddress = 0; if (!(isBytes ? allocateBytesOwn(count, newAddress, error) : allocateOwn(count, newAddress, error))) { return false; } const uint64_t copied = std::min(oldCount, count); if (isBytes) { std::copy(owner->bytes.data() + oldBase, owner->bytes.data() + oldBase + copied, bytes.data() + byteOffsetOf(newAddress)); } else { std::copy(owner->slots.data() + oldBase, owner->slots.data() + oldBase + copied, slots.data() + slotIndexOf(newAddress)); } owner->remoteFrees_.emplace_back(address, false); __atomic_store_n(&owner->hasRemoteFrees_, true, __ATOMIC_RELAXED); return true; } uint64_t slotIndexOf(uint64_t address) const { return (address & OffsetMask) / SlotBytes - slotBase_; } uint64_t byteOffsetOf(uint64_t address) const { return (address & ByteOffsetMask) - byteBase_; } bool allocateOwn(uint64_t count, uint64_t & address, std::string & error) { if (count == 0) { address = 0; return true; } uint64_t base = 0; uint64_t generation = 0; bool reused = false; const auto fit = freeBySize_.lower_bound(std::make_pair(count, uint64_t{0})); if (fit != freeBySize_.end()) { base = fit->second; takeFree(base, count); reused = true; } else { base = slots.size(); uint64_t tailFree = 0; if (!freeByBase_.empty()) { const auto last = std::prev(freeByBase_.end()); if (last->first + last->second == slots.size()) { base = last->first; tailFree = last->second; } } if (count > MaxSlots || base > MaxSlots - count || (pinned_ && base + count > slotBound_)) { error = "VM heap allocation overflow"; return false; } if (tailFree != 0) { takeFree(base, tailFree); reused = true; } growStorage(base + count); } if (reused) { for (uint64_t i = base; i < base + count; ++i) { generation = std::max<uint64_t>(generation, states[static_cast<size_t>(i)] & GenerationMask); } generation = (generation + 1) & GenerationMask; } fillStates(states.data() + base, count, static_cast<uint16_t>(LiveBit | generation)); live_[base] = std::make_pair(count, generation); address = Tag | (generation << GenerationShift) | arenaBits_ | (base * SlotBytes); return true; } public: static constexpr uint64_t ByteRegionBit = uint64_t{1} << 47; static constexpr uint64_t ByteOffsetMask = ByteRegionBit - 1; std::vector<uint8_t, ZeroedAllocator<uint8_t>> bytes; static constexpr unsigned GranuleShift = 6; static constexpr uint64_t GranuleBytes = uint64_t{1} << GranuleShift; static constexpr uint32_t GranuleStartBit = 0x80; static constexpr uint32_t GranuleRangeMask = 0x7F; static constexpr uint32_t FullGranule = static_cast<uint32_t>(GranuleBytes << 8); std::vector<uint32_t, ZeroedAllocator<uint32_t>> byteStates; static bool isByteAddress(uint64_t address) { return (address & Tag) != 0 && (address & ByteRegionBit) != 0; } uint8_t *byteAt(uint64_t address) { if (uint8_t *byte = byteAtGranule(address)) { return byte; } return byteAtBeyondGranule(address); } [[gnu::always_inline]] uint8_t *byteAtGranule(uint64_t address) { const uint64_t offset = (address & ByteOffsetMask) - byteBase_; const uint64_t granule = offset >> GranuleShift; if (granule < granuleBound_ && (__atomic_load_n(byteStates.data() + granule, __ATOMIC_RELAXED) | GranuleStartBit) == ((static_cast<uint32_t>(address >> 47) << 15) | FullGranule | GranuleStartBit)) { uint8_t *byte = bytes.data() + offset; if (byte == nullptr) { __builtin_unreachable(); } return byte; } return nullptr; } [[gnu::always_inline]] uint8_t *byteAtHit(uint64_t address) { if (uint8_t *byte = byteAtGranule(address)) [[likely]] { return byte; } return byteAtMiss(address); } [[gnu::noinline]] uint8_t *byteAtMiss(uint64_t address) { return byteAtBeyondGranule(address); } static constexpr uint64_t SpanGranuleCheckBytes = 128; uint8_t *byteSpan(uint64_t address, uint64_t count) { VmHeapCore *owner = arenas_ == nullptr ? this : ownerOf(address); return owner == nullptr ? nullptr : owner->byteSpanOwn(address, count); } const uint8_t *byteRegion(uint64_t address, uint64_t & remaining) const { remaining = 0; if (!isByteAddress(address)) { return nullptr; } const VmHeapCore *owner = arenas_ == nullptr ? this : ownerOf(address); return owner == nullptr ? nullptr : owner->byteRegionOwn(address, remaining); } private: template <typename State> void fillStates(State *first, uint64_t count, uint64_t bits) { const State value = static_cast<State>(bits); if (lock_ == nullptr) [[likely]] { std::fill(first, first + count, value); return; } for (uint64_t i = 0; i < count; ++i) { __atomic_store_n(first + i, value, __ATOMIC_RELAXED); } } uint32_t granuleState(uint64_t granule) const { return __atomic_load_n(byteStates.data() + granule, __ATOMIC_RELAXED); } uint8_t *byteSpanOwn(uint64_t address, uint64_t count) { const uint64_t offset = byteOffsetOf(address); if (count > 1 && count <= SpanGranuleCheckBytes) { const uint64_t last = offset + count - 1; const uint64_t first = offset >> GranuleShift; const uint64_t lastGranule = last >> GranuleShift; if (first <= lastGranule && lastGranule < granuleBound_) { const uint32_t key = static_cast<uint32_t>(address >> 47); const uint32_t full = (key << 15) | FullGranule; uint32_t state = granuleState(first); bool fits = (state >> 15) == key && (offset & (GranuleBytes - 1)) >= (state & GranuleRangeMask); if (fits && lastGranule != first) { fits = ((state >> 8) & GranuleRangeMask) == GranuleBytes; for (uint64_t g = first + 1; fits && g < lastGranule; ++g) { fits = granuleState(g) == full; } state = granuleState(lastGranule); fits = fits && (state >> 15) == key && (state & (GranuleStartBit | GranuleRangeMask)) == 0; } if (fits && (last & (GranuleBytes - 1)) < ((state >> 8) & GranuleRangeMask)) { return bytes.data() + offset; } } } uint8_t *byte = byteAtOwn(address); if (byte == nullptr || count <= 1) { return byte; } if (lock_ == nullptr) [[likely]] { return spanFits(offset, count) ? byte : nullptr; } const Guard guard(lock_); return spanFits(offset, count) ? byte : nullptr; } bool spanFits(uint64_t offset, uint64_t count) const { auto region = byteLive_.upper_bound(offset); if (region == byteLive_.begin()) { return false; } --region; return offset < region->first + region->second.first && count <= region->first + region->second.first - offset; } const uint8_t *byteRegionOwn(uint64_t address, uint64_t & remaining) const { const uint64_t offset = byteOffsetOf(address); const auto lookup = [&]() -> const uint8_t * { auto region = byteLive_.upper_bound(offset); if (region == byteLive_.begin()) { return nullptr; } --region; const uint64_t regionEnd = region->first + region->second.first; if (offset >= regionEnd || region->second.second != ((address >> GenerationShift) & GenerationMask)) { return nullptr; } remaining = regionEnd - offset; return bytes.data() + offset; }; if (lock_ == nullptr) [[likely]] { return lookup(); } const Guard guard(lock_); return lookup(); } public: uint64_t liveByteCount() const { const Guard guard(lock_); return liveBytes_; } uint64_t liveSlotAllocationCount() const { const Guard guard(lock_); return live_.size(); } void liveSlotBlocks(std::vector<std::pair<uint64_t, uint64_t>> & out) const { const Guard guard(lock_); for (const auto &block : live_) { out.emplace_back(Tag | (block.second.second << GenerationShift) | arenaBits_ | (block.first * SlotBytes), block.second.first); } } void liveByteBlocks(std::vector<std::pair<uint64_t, uint64_t>> & out) const { const Guard guard(lock_); for (const auto &block : byteLive_) { out.emplace_back(Tag | ByteRegionBit | (block.second.second << GenerationShift) | arenaBits_ | block.first, block.second.first); } } void freeSlotRuns(std::vector<std::pair<uint64_t, uint64_t>> & out) const { const Guard guard(lock_); for (const auto &run : freeByBase_) { out.emplace_back(Tag | arenaBits_ | (run.first * SlotBytes), run.second); } } void freeByteRuns(std::vector<std::pair<uint64_t, uint64_t>> & out) const { const Guard guard(lock_); for (const auto &run : byteFreeByBase_) { out.emplace_back(Tag | ByteRegionBit | arenaBits_ | run.first, run.second); } } private: bool allocateBytesOwn(uint64_t count, uint64_t & address, std::string & error) { if (count == 0) { address = 0; return true; } if (count > ArenaSpan) { error = "VM heap allocation overflow"; return false; } const uint64_t footprint = (count + 7) & ~uint64_t{7}; uint64_t base = 0; const auto fit = byteFreeBySize_.lower_bound(std::make_pair(footprint, uint64_t{0})); if (fit != byteFreeBySize_.end()) { base = fit->second; takeByteFree(base, footprint); } else { base = bytes.size(); uint64_t tailFree = 0; if (!byteFreeByBase_.empty()) { const auto last = std::prev(byteFreeByBase_.end()); if (last->first + last->second == bytes.size()) { base = last->first; tailFree = last->second; } } if (footprint > ArenaSpan || base > ArenaSpan - footprint || (pinned_ && base + footprint > bytes.capacity())) { error = "VM heap allocation overflow"; return false; } if (tailFree != 0) { takeByteFree(base, tailFree); } bytes.resize(static_cast<size_t>(base + footprint)); byteStates.resize(static_cast<size_t>((bytes.size() + GranuleBytes - 1) >> GranuleShift)); if (!pinned_) { granuleBound_ = byteStates.size(); } } byteGeneration_ = (byteGeneration_ + 1) & GenerationMask; byteLive_[base] = std::make_pair(count, byteGeneration_); liveBytes_ += count; address = Tag | ByteRegionBit | (byteGeneration_ << GenerationShift) | arenaBits_ | base; markGranules(base, count, static_cast<uint32_t>(address >> 47)); return true; } bool reallocateBytesOwn(uint64_t address, uint64_t count, uint64_t & newAddress, std::string & error) { if (count == 0) { if (!releaseBytesOwn(address, error)) { return false; } newAddress = 0; return true; } const auto found = liveByteRegionAt(address); if (found == byteLive_.end()) { error = "invalid heap realloc address in IR: " + std::to_string(address); return false; } const uint64_t oldBase = found->first; const uint64_t oldCount = found->second.first; if (!allocateBytesOwn(count, newAddress, error)) { return false; } const uint64_t newBase = byteOffsetOf(newAddress); const uint64_t copied = std::min(oldCount, count); for (uint64_t i = 0; i < copied; ++i) { bytes[static_cast<size_t>(newBase + i)] = bytes[static_cast<size_t>(oldBase + i)]; } releaseByteRegion(byteLive_.find(oldBase)); return true; } bool releaseBytesOwn(uint64_t address, std::string & error) { const auto found = liveByteRegionAt(address); if (found == byteLive_.end()) { error = "invalid heap free address in IR: " + std::to_string(address); return false; } releaseByteRegion(found); return true; } bool releaseOwn(uint64_t address, std::string & error) { if (address == 0) { return true; } if (isByteAddress(address)) { return releaseBytesOwn(address, error); } const auto found = liveAllocationAt(address); if (found == live_.end()) { error = "invalid heap free address in IR: " + std::to_string(address); return false; } releaseAllocation(found); return true; } bool reallocateOwn(uint64_t address, uint64_t count, uint64_t & newAddress, std::string & error) { if (address == 0) { return allocateOwn(count, newAddress, error); } if (isByteAddress(address)) { return reallocateBytesOwn(address, count, newAddress, error); } if (count == 0) { if (!releaseOwn(address, error)) { return false; } newAddress = 0; return true; } const auto found = liveAllocationAt(address); if (found == live_.end()) { error = "invalid heap realloc address in IR: " + std::to_string(address); return false; } const uint64_t oldBase = found->first; const uint64_t oldCount = found->second.first; if (count > oldCount && growInPlace(found, count, newAddress)) { return true; } if (!allocateOwn(count, newAddress, error)) { return false; } const uint64_t newBase = slotIndexOf(newAddress); const uint64_t copied = std::min(oldCount, count); for (uint64_t i = 0; i < copied; ++i) { slots[static_cast<size_t>(newBase + i)] = slots[static_cast<size_t>(oldBase + i)]; } releaseAllocation(live_.find(oldBase)); return true; } using LiveMap = std::map<uint64_t, std::pair<uint64_t, uint64_t>>; LiveMap live_; std::map<uint64_t, uint64_t> freeByBase_; std::set<std::pair<uint64_t, uint64_t>> freeBySize_; static constexpr uint64_t ReservedSlots = uint64_t{1} << 20; void growStorage(uint64_t size) { if (size > slots.capacity()) { const uint64_t reserved = std::max(std::max(size, static_cast<uint64_t>(slots.capacity()) * 2), ReservedSlots); slots.reserve(static_cast<size_t>(reserved)); states.reserve(static_cast<size_t>(reserved)); } slots.resize(static_cast<size_t>(size)); states.resize(static_cast<size_t>(size)); if (!pinned_) { slotBound_ = size; } } bool growInPlace(LiveMap::iterator allocation, uint64_t count, uint64_t & address) { const uint64_t base = allocation->first; const uint64_t end = base + allocation->second.first; const uint64_t extra = count - allocation->second.first; uint64_t runLength = 0; const auto run = freeByBase_.find(end); if (run != freeByBase_.end()) { runLength = run->second; } if (runLength < extra && end + runLength != slots.size()) { return false; } if (count > MaxSlots || base > MaxSlots - count || (pinned_ && base + count > slotBound_)) { return false; } if (runLength != 0) { takeFree(end, std::min(runLength, extra)); } if (base + count > slots.size()) { growStorage(base + count); } uint64_t generation = 0; for (uint64_t i = base; i < base + count; ++i) { generation = std::max<uint64_t>(generation, states[static_cast<size_t>(i)] & GenerationMask); } generation = (generation + 1) & GenerationMask; fillStates(states.data() + base, count, static_cast<uint16_t>(LiveBit | generation)); allocation->second = std::make_pair(count, generation); address = Tag | (generation << GenerationShift) | arenaBits_ | (base * SlotBytes); return true; } LiveMap::iterator liveAllocationAt(uint64_t address) { if ((address & Tag) == 0 || address % SlotBytes != 0) { return live_.end(); } const auto found = live_.find(slotIndexOf(address)); if (found == live_.end() || found->second.second != ((address >> GenerationShift) & GenerationMask)) { return live_.end(); } return found; } void releaseAllocation(LiveMap::iterator allocation) { uint64_t base = allocation->first; uint64_t count = allocation->second.first; const uint16_t generation = static_cast<uint16_t>(allocation->second.second); for (uint64_t i = base; i < base + count; ++i) { if (slots[static_cast<size_t>(i)] != 0) { slots[static_cast<size_t>(i)] = 0; } } fillStates(states.data() + base, count, generation); live_.erase(allocation); const auto next = freeByBase_.find(base + count); if (next != freeByBase_.end()) { count += next->second; freeBySize_.erase(std::make_pair(next->second, next->first)); freeByBase_.erase(next); } const auto after = freeByBase_.lower_bound(base); if (after != freeByBase_.begin()) { const auto previous = std::prev(after); if (previous->first + previous->second == base) { base = previous->first; count += previous->second; freeBySize_.erase(std::make_pair(previous->second, previous->first)); freeByBase_.erase(previous); } } freeByBase_[base] = count; freeBySize_.insert(std::make_pair(count, base)); } LiveMap byteLive_; std::map<uint64_t, uint64_t> byteFreeByBase_; std::set<std::pair<uint64_t, uint64_t>> byteFreeBySize_; uint64_t byteGeneration_ = 0; uint64_t liveBytes_ = 0; LiveMap::iterator liveByteRegionAt(uint64_t address) { if (!isByteAddress(address)) { return byteLive_.end(); } const auto found = byteLive_.find(byteOffsetOf(address)); if (found == byteLive_.end() || found->second.second != ((address >> GenerationShift) & GenerationMask)) { return byteLive_.end(); } return found; } [[gnu::always_inline]] uint8_t *byteAtBeyondGranule(uint64_t address) { if (VmHeapCore *remote = __atomic_load_n(&remoteOwner_, __ATOMIC_RELAXED); remote != nullptr) { const uint64_t remoteOffset = (address & ByteOffsetMask) - remote->byteBase_; const uint64_t remoteGranule = remoteOffset >> GranuleShift; if (remoteGranule < remote->granuleBound_ && (__atomic_load_n(remote->byteStates.data() + remoteGranule, __ATOMIC_RELAXED) | GranuleStartBit) == ((static_cast<uint32_t>(address >> 47) << 15) | FullGranule | GranuleStartBit)) { return remote->bytes.data() + remoteOffset; } } return byteAtEdge(address); } uint8_t *byteAtEdge(uint64_t address) { const uint64_t offset = byteOffsetOf(address); const uint64_t granule = offset >> GranuleShift; if (granule < granuleBound_) { const uint32_t state = granuleState(granule); const uint32_t within = static_cast<uint32_t>(address & (GranuleBytes - 1)); if ((state >> 15) == (address >> 47) && within - (state & GranuleRangeMask) < ((state >> 8) & GranuleRangeMask) - (state & GranuleRangeMask)) { return bytes.data() + offset; } } return byteAtSlow(address); } [[gnu::noinline]] uint8_t *byteAtSlow(uint64_t address) { __atomic_fetch_add(&slowByteReads_, 1, __ATOMIC_RELAXED); if (arenas_ == nullptr) { return byteAtOwn(address); } VmHeapCore *owner = ownerOf(address); if (owner != nullptr && owner != this && owner->pinned_) { __atomic_store_n(&remoteOwner_, owner, __ATOMIC_RELAXED); } return owner == nullptr ? nullptr : owner->byteAtOwn(address); } uint8_t *byteAtOwn(uint64_t address) { const uint64_t offset = byteOffsetOf(address); const uint64_t granule = offset >> GranuleShift; if (granule < granuleBound_) [[likely]] { const uint32_t state = granuleState(granule); const uint32_t within = static_cast<uint32_t>(address & (GranuleBytes - 1)); if ((state >> 15) == (address >> 47) && within - (state & GranuleRangeMask) < ((state >> 8) & GranuleRangeMask) - (state & GranuleRangeMask)) [[likely]] { return bytes.data() + offset; } } return byteAtMap(address, offset); } [[gnu::noinline]] uint8_t *byteAtMap(uint64_t address, uint64_t offset) { if (!isByteAddress(address)) { return nullptr; } const Guard guard(lock_); auto region = byteLive_.upper_bound(offset); if (region == byteLive_.begin()) { return nullptr; } --region; if (offset >= region->first + region->second.first || region->second.second != ((address >> GenerationShift) & GenerationMask)) { return nullptr; } return bytes.data() + offset; } void markGranules(uint64_t base, uint64_t count, uint32_t key) { const uint64_t first = base >> GranuleShift; const uint64_t lastGranule = (base + count - 1) >> GranuleShift; const uint32_t full = key == 0 ? 0 : (key << 15) | FullGranule; if (lastGranule > first + 1) { fillStates(byteStates.data() + first + 1, lastGranule - first - 1, full); } refreshGranule(first); if (lastGranule != first) { refreshGranule(lastGranule); } } void refreshGranule(uint64_t granule) { const uint64_t begin = granule << GranuleShift; const uint64_t end = begin + GranuleBytes; auto region = byteLive_.upper_bound(begin); if (region != byteLive_.begin() && std::prev(region)->first + std::prev(region)->second.first > begin) { --region; } uint32_t state = 0; if (region != byteLive_.end() && region->first < end) { const auto next = std::next(region); if (next == byteLive_.end() || next->first >= end) { const uint64_t regionEnd = region->first + region->second.first; const uint64_t lo = region->first > begin ? region->first - begin : 0; const uint64_t hi = (regionEnd < end ? regionEnd : end) - begin; const uint64_t key = (Tag | ByteRegionBit | (region->second.second << GenerationShift)) >> 47; state = static_cast<uint32_t>((key << 15) | (hi << 8) | lo) | (region->first >= begin ? GranuleStartBit : 0); } } fillStates(byteStates.data() + granule, 1, state); } void releaseByteRegion(LiveMap::iterator region) { uint64_t base = region->first; const uint64_t regionBytes = region->second.first; uint64_t count = (regionBytes + 7) & ~uint64_t{7}; for (uint64_t i = base; i < base + regionBytes; ++i) { bytes[static_cast<size_t>(i)] = 0; } liveBytes_ -= regionBytes; byteLive_.erase(region); markGranules(base, regionBytes, 0); const auto next = byteFreeByBase_.find(base + count); if (next != byteFreeByBase_.end()) { count += next->second; byteFreeBySize_.erase(std::make_pair(next->second, next->first)); byteFreeByBase_.erase(next); } const auto after = byteFreeByBase_.lower_bound(base); if (after != byteFreeByBase_.begin()) { const auto previous = std::prev(after); if (previous->first + previous->second == base) { base = previous->first; count += previous->second; byteFreeBySize_.erase(std::make_pair(previous->second, previous->first)); byteFreeByBase_.erase(previous); } } byteFreeByBase_[base] = count; byteFreeBySize_.insert(std::make_pair(count, base)); } void takeByteFree(uint64_t base, uint64_t count) { const auto run = byteFreeByBase_.find(base); const uint64_t length = run->second; byteFreeBySize_.erase(std::make_pair(length, base)); byteFreeByBase_.erase(run); if (length > count) { byteFreeByBase_[base + count] = length - count; byteFreeBySize_.insert(std::make_pair(length - count, base + count)); } } void takeFree(uint64_t base, uint64_t count) { const auto run = freeByBase_.find(base); const uint64_t length = run->second; freeBySize_.erase(std::make_pair(length, base)); freeByBase_.erase(run); if (length > count) { freeByBase_[base + count] = length - count; freeBySize_.insert(std::make_pair(length - count, base + count)); } } };
struct TextHeapStats { uint64_t chunks = 0; uint64_t bytesInUse = 0; uint64_t bytesFree = 0; uint64_t largeBlocks = 0; uint64_t largeBytes = 0; uint64_t allocations = 0; uint64_t chunkBytes = 0; uint64_t freeChunkBytes = 0; uint64_t chunkRegions = 0; uint64_t arenaDepth = 0; uint64_t arenaBytes = 0; }; class VmTextHeap { public: static constexpr uint64_t ChunkBytes = 256 * 1024; static constexpr uint64_t FirstChunkBytes = 4096; static constexpr uint64_t FreeChunkLimit = 4 * ChunkBytes; static constexpr uint64_t MinBlockBytes = 32; static constexpr uint64_t LargeThreshold = 64 * 1024; static uint64_t blockSizeFor(uint64_t size); bool allocate(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error) { if (lock_ == nullptr) [[likely]] { return allocateOwn(core, size, address, error); } return allocateShared(core, size, address, error); } bool release(VmHeapCore &core, uint64_t address, std::string &error) { if (lock_ == nullptr) [[likely]] { return releaseOwn(core, address, error); } return releaseShared(core, address, error); } bool blockSize(uint64_t address, uint64_t &size, std::string &error) const { if (lock_ == nullptr) [[likely]] { return blockSizeOwn(address, size, error); } const VmHeapCore::Guard guard(lock_); return blockSizeOwn(address, size, error); } TextHeapStats stats() const; void beginArena() { const VmHeapCore::Guard guard(lock_); if (arenasOff_) { ++arenasOffDepth_; } else { arenas_.emplace_back(); } } bool endArena(VmHeapCore &core, std::string &error); void setLock(std::mutex *lock) { lock_ = lock; } void disableArenas() { arenasOff_ = true; } bool literal(VmHeapCore &core, uint64_t index, uint64_t tableSize, const char *data, uint64_t size, uint64_t &address, std::string &error); void setLimit(uint64_t bytes) { limit_ = bytes; } uint64_t limit() const { return limit_; } private: struct Chunk { uint64_t base = 0; uint64_t blockBytes = 0; uint64_t blockCount = 0; std::vector<uint32_t> freeBlocks; std::vector<uint8_t> isFree; uint64_t bytes = ChunkBytes; bool arena = false; uint64_t bump = 0; }; struct Arena { std::vector<uint64_t> chunks; std::vector<uint64_t> large; std::map<uint64_t, uint64_t> current; std::map<uint64_t, uint64_t> nextBytes; uint64_t lastBlockBytes = 0; Chunk *lastChunk = nullptr; uint64_t bytes = 0; }; bool allocateOwn(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error); bool releaseOwn(VmHeapCore &core, uint64_t address, std::string &error); bool blockSizeOwn(uint64_t address, uint64_t &size, std::string &error) const; bool allocateShared(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error); bool releaseShared(VmHeapCore &core, uint64_t address, std::string &error); bool allocateInArena(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error); struct SizeClass { std::set<uint64_t> withFree; uint64_t heldBytes = 0; uint64_t freeChunk = 0; bool hasFreeChunk = false; }; uint64_t heldBytes() const { return chunkBytesHeld_ + largeBytes_; } bool roomFor(VmHeapCore &core, uint64_t bytes, std::string &error); bool returnChunk(VmHeapCore &core, std::map<uint64_t, Chunk>::iterator chunk, std::string &error); bool returnFreeChunk(VmHeapCore &core, std::map<uint64_t, Chunk>::iterator chunk, std::string &error); std::map<uint64_t, Chunk>::iterator largestFreeChunk(); std::map<uint64_t, Chunk>::iterator chunkContaining(uint64_t address); std::map<uint64_t, Chunk>::const_iterator chunkContaining(uint64_t address) const; static uint64_t offsetOf(uint64_t address) { return address & VmHeapCore::ByteOffsetMask; } std::map<uint64_t, Chunk> chunks_; std::map<uint64_t, SizeClass> classes_; uint64_t freeChunkBytes_ = 0; uint64_t chunkRegions_ = 0; std::map<uint64_t, uint64_t> large_; uint64_t largeBytes_ = 0; uint64_t allocations_ = 0; uint64_t chunkBytesHeld_ = 0; std::vector<Arena> arenas_; std::set<uint64_t> arenaLarge_; uint64_t bytesInUse_ = 0; uint64_t limit_ = 0; std::vector<uint64_t> literalAddresses_; std::mutex *lock_ = nullptr; bool arenasOff_ = false; uint64_t arenasOffDepth_ = 0; }; inline uint64_t VmTextHeap::blockSizeFor(uint64_t size) { if (size == 0) { return 0; } if (size > LargeThreshold) { return size; } if (size <= MinBlockBytes) { return MinBlockBytes; } uint64_t base = MinBlockBytes; while (base * 2 < size) { base *= 2; } const uint64_t step = base / 4; return base + (size - base + step - 1) / step * step; } inline std::map<uint64_t, VmTextHeap::Chunk>::iterator VmTextHeap::chunkContaining(uint64_t address) { const uint64_t offset = offsetOf(address); auto it = chunks_.upper_bound(offset); if (it == chunks_.begin()) { return chunks_.end(); } --it; return offset < it->first + it->second.bytes ? it : chunks_.end(); } inline std::map<uint64_t, VmTextHeap::Chunk>::const_iterator VmTextHeap::chunkContaining(uint64_t address) const { const uint64_t offset = offsetOf(address); auto it = chunks_.upper_bound(offset); if (it == chunks_.begin()) { return chunks_.end(); } --it; return offset < it->first + it->second.bytes ? it : chunks_.end(); } inline bool VmTextHeap::returnChunk(VmHeapCore &core, std::map<uint64_t, Chunk>::iterator chunk, std::string &error) { const uint64_t base = chunk->second.base; SizeClass &sizeClass = classes_.find(chunk->second.blockBytes)->second; sizeClass.withFree.erase(chunk->first); sizeClass.heldBytes -= chunk->second.bytes; chunkBytesHeld_ -= chunk->second.bytes; chunks_.erase(chunk); return core.releaseBytes(base, error); } inline bool VmTextHeap::returnFreeChunk(VmHeapCore &core, std::map<uint64_t, Chunk>::iterator chunk, std::string &error) { classes_.find(chunk->second.blockBytes)->second.hasFreeChunk = false; freeChunkBytes_ -= chunk->second.bytes; return returnChunk(core, chunk, error); } inline std::map<uint64_t, VmTextHeap::Chunk>::iterator VmTextHeap::largestFreeChunk() { auto largest = chunks_.end(); for (const auto &entry : classes_) { if (!entry.second.hasFreeChunk) { continue; } const auto chunk = chunks_.find(entry.second.freeChunk); if (largest == chunks_.end() || std::make_pair(largest->second.bytes, largest->first) < std::make_pair(chunk->second.bytes, chunk->first)) { largest = chunk; } } return largest; } inline bool VmTextHeap::roomFor(VmHeapCore &core, uint64_t bytes, std::string &error) { if (limit_ == 0 || heldBytes() + bytes <= limit_) { return true; } while (freeChunkBytes_ != 0) { if (!returnFreeChunk(core, largestFreeChunk(), error)) { return false; } if (heldBytes() + bytes <= limit_) { return true; } } error = "string memory limit exceeded"; return false; } inline bool VmTextHeap::allocateOwn(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error) { address = 0; if (size == 0) { return true; } ++allocations_; if (!arenas_.empty()) { return allocateInArena(core, size, address, error); } const uint64_t blockBytes = blockSizeFor(size); if (size > LargeThreshold) { if (!roomFor(core, blockBytes, error)) { return false; } uint64_t region = 0; if (!core.allocateBytes(blockBytes, region, error)) { return false; } large_[offsetOf(region)] = blockBytes; largeBytes_ += blockBytes; bytesInUse_ += blockBytes; address = region; return true; } SizeClass &sizeClass = classes_[blockBytes]; Chunk *chunk = nullptr; if (!sizeClass.withFree.empty()) { chunk = &chunks_.find(*sizeClass.withFree.begin())->second; if (chunk->freeBlocks.size() == chunk->blockCount) { sizeClass.hasFreeChunk = false; freeChunkBytes_ -= chunk->bytes; } } else { const uint64_t wanted = std::max<uint64_t>(std::max<uint64_t>(FirstChunkBytes, blockBytes), sizeClass.heldBytes); const uint64_t chunkBytes = std::min<uint64_t>(wanted, ChunkBytes); if (!roomFor(core, chunkBytes, error)) { return false; } uint64_t region = 0; if (!core.allocateBytes(chunkBytes, region, error)) { return false; } Chunk fresh; fresh.base = region; fresh.blockBytes = blockBytes; fresh.bytes = chunkBytes; fresh.blockCount = chunkBytes / blockBytes; fresh.freeBlocks.reserve(static_cast<size_t>(fresh.blockCount)); for (uint64_t i = fresh.blockCount; i > 0; --i) { fresh.freeBlocks.push_back(static_cast<uint32_t>(i - 1)); } fresh.isFree.assign(static_cast<size_t>(fresh.blockCount), uint8_t{1}); chunk = &(chunks_[offsetOf(region)] = std::move(fresh)); chunkBytesHeld_ += chunkBytes; sizeClass.heldBytes += chunkBytes; sizeClass.withFree.insert(offsetOf(region)); ++chunkRegions_; } const uint32_t index = chunk->freeBlocks.back(); chunk->freeBlocks.pop_back(); chunk->isFree[index] = 0; if (chunk->freeBlocks.empty()) { sizeClass.withFree.erase(offsetOf(chunk->base)); } bytesInUse_ += blockBytes; address = chunk->base + index * blockBytes; return true; } inline bool VmTextHeap::allocateInArena(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error) { Arena &arena = arenas_.back(); const uint64_t blockBytes = blockSizeFor(size); if (size > LargeThreshold) { if (!roomFor(core, blockBytes, error)) { return false; } uint64_t region = 0; if (!core.allocateBytes(blockBytes, region, error)) { return false; } large_[offsetOf(region)] = blockBytes; arenaLarge_.insert(offsetOf(region)); arena.large.push_back(region); largeBytes_ += blockBytes; bytesInUse_ += blockBytes; address = region; return true; } Chunk *chunk = nullptr; if (arena.lastChunk != nullptr && arena.lastBlockBytes == blockBytes && arena.lastChunk->bump + blockBytes <= arena.lastChunk->blockCount * blockBytes) { chunk = arena.lastChunk; } const auto current = chunk == nullptr ? arena.current.find(blockBytes) : arena.current.end(); if (current != arena.current.end()) { Chunk &candidate = chunks_.find(current->second)->second; if (candidate.bump + blockBytes <= candidate.blockCount * blockBytes) { chunk = &candidate; } } if (chunk == nullptr) { uint64_t chunkBytes = arena.nextBytes.count(blockBytes) > 0 ? arena.nextBytes[blockBytes] : 0; if (chunkBytes == 0) { chunkBytes = std::max<uint64_t>(4096, blockBytes * 4); } chunkBytes = std::min<uint64_t>(chunkBytes, ChunkBytes); arena.nextBytes[blockBytes] = std::min<uint64_t>(chunkBytes * 2, ChunkBytes); if (!roomFor(core, chunkBytes, error)) { return false; } uint64_t region = 0; if (!core.allocateBytes(chunkBytes, region, error)) { return false; } Chunk fresh; fresh.base = region; fresh.blockBytes = blockBytes; fresh.bytes = chunkBytes; fresh.blockCount = chunkBytes / blockBytes; fresh.arena = true; chunk = &(chunks_[offsetOf(region)] = std::move(fresh)); chunkBytesHeld_ += chunkBytes; arena.current[blockBytes] = offsetOf(region); arena.chunks.push_back(offsetOf(region)); } address = chunk->base + chunk->bump; chunk->bump += blockBytes; arena.lastBlockBytes = blockBytes; arena.lastChunk = chunk; bytesInUse_ += blockBytes; arena.bytes += blockBytes; return true; } inline bool VmTextHeap::endArena(VmHeapCore &core, std::string &error) { const VmHeapCore::Guard guard(lock_); if (arenasOff_ && arenasOffDepth_ != 0) { --arenasOffDepth_; return true; } if (arenas_.empty()) { error = "string arena ended without one being open"; return false; } Arena arena = std::move(arenas_.back()); arenas_.pop_back(); for (const uint64_t offset : arena.chunks) { const auto found = chunks_.find(offset); const uint64_t base = found->second.base; chunkBytesHeld_ -= found->second.bytes; chunks_.erase(found); if (!core.releaseBytes(base, error)) { return false; } } bytesInUse_ -= arena.bytes; for (const uint64_t address : arena.large) { const auto found = large_.find(offsetOf(address)); const uint64_t bytes = found->second; large_.erase(found); arenaLarge_.erase(offsetOf(address)); largeBytes_ -= bytes; bytesInUse_ -= bytes; if (!core.releaseBytes(address, error)) { return false; } } return true; } inline bool VmTextHeap::releaseOwn(VmHeapCore &core, uint64_t address, std::string &error) { if (address == 0) { return true; } if (!VmHeapCore::isByteAddress(address)) { error = "invalid string heap free address: " + std::to_string(address); return false; } const auto large = large_.find(offsetOf(address)); if (large != large_.end() && arenaLarge_.count(offsetOf(address)) > 0) { return true; } if (large != large_.end()) { const uint64_t bytes = large->second; if (!core.releaseBytes(address, error)) { return false; } large_.erase(large); largeBytes_ -= bytes; bytesInUse_ -= bytes; return true; } const auto found = chunkContaining(address); if (found == chunks_.end()) { error = "invalid string heap free address: " + std::to_string(address); return false; } Chunk &chunk = found->second; if (chunk.arena) { return true; } const uint64_t within = offsetOf(address) - found->first; if (within % chunk.blockBytes != 0 || ((address ^ chunk.base) >> VmHeapCore::GenerationShift) != 0) { error = "invalid string heap free address: " + std::to_string(address); return false; } const uint64_t blockIndex = within / chunk.blockBytes; if (blockIndex >= chunk.blockCount) { error = "invalid string heap free address: " + std::to_string(address); return false; } const uint32_t index = static_cast<uint32_t>(blockIndex); if (chunk.isFree[index] != 0) { error = "string heap block freed twice: " + std::to_string(address); return false; } uint8_t *first = core.byteAt(address); if (first == nullptr) { error = "invalid string heap free address: " + std::to_string(address); return false; } std::fill(first, first + chunk.blockBytes, uint8_t{0}); SizeClass &sizeClass = classes_.find(chunk.blockBytes)->second; if (chunk.freeBlocks.empty()) { sizeClass.withFree.insert(found->first); } chunk.freeBlocks.push_back(index); chunk.isFree[index] = 1; bytesInUse_ -= chunk.blockBytes; if (chunk.freeBlocks.size() != chunk.blockCount) { return true; } if (sizeClass.hasFreeChunk) { const auto other = chunks_.find(sizeClass.freeChunk); if (std::make_pair(other->second.bytes, other->first) < std::make_pair(chunk.bytes, found->first)) { return returnChunk(core, found, error); } if (!returnFreeChunk(core, other, error)) { return false; } } sizeClass.freeChunk = found->first; sizeClass.hasFreeChunk = true; freeChunkBytes_ += chunk.bytes; while (freeChunkBytes_ > FreeChunkLimit) { if (!returnFreeChunk(core, largestFreeChunk(), error)) { return false; } } return true; } inline bool VmTextHeap::blockSizeOwn(uint64_t address, uint64_t &size, std::string &error) const { size = 0; if (address == 0) { return true; } const auto large = large_.find(offsetOf(address)); if (large != large_.end()) { size = large->second; return true; } const auto found = chunkContaining(address); if (found == chunks_.end() || (offsetOf(address) - found->first) % found->second.blockBytes != 0) { error = "invalid string heap address: " + std::to_string(address); return false; } size = found->second.blockBytes; return true; } inline bool VmTextHeap::literal(VmHeapCore &core, uint64_t index, uint64_t tableSize, const char *data, uint64_t size, uint64_t &address, std::string &error) { address = 0; if (index >= tableSize) { error = "invalid string index in IR"; return false; } if (size == 0) { return true; } const VmHeapCore::Guard guard(lock_); if (literalAddresses_.size() < tableSize) { literalAddresses_.resize(static_cast<size_t>(tableSize), 0); } if (literalAddresses_[static_cast<size_t>(index)] == 0) { uint64_t region = 0; if (!core.allocateBytes(size + 1, region, error)) { return false; } std::copy(reinterpret_cast<const uint8_t *>(data), reinterpret_cast<const uint8_t *>(data) + size, core.byteAt(region)); literalAddresses_[static_cast<size_t>(index)] = region; } address = literalAddresses_[static_cast<size_t>(index)]; return true; } inline TextHeapStats VmTextHeap::stats() const { TextHeapStats out; const VmHeapCore::Guard guard(lock_); out.chunks = chunks_.size(); out.bytesInUse = bytesInUse_; for (const auto &entry : chunks_) { out.bytesFree += entry.second.freeBlocks.size() * entry.second.blockBytes; } out.largeBlocks = large_.size(); out.largeBytes = largeBytes_; out.allocations = allocations_; out.chunkBytes = chunkBytesHeld_; out.freeChunkBytes = freeChunkBytes_; out.chunkRegions = chunkRegions_; out.arenaDepth = arenas_.size(); for (const Arena &arena : arenas_) { out.arenaBytes += arena.bytes; } return out; } inline bool drainRemoteFrees(VmTextHeap &text, VmHeapCore &core, std::string &error) { std::vector<std::pair<uint64_t, bool>> pending; core.takeRemoteFrees(pending); for (const std::pair<uint64_t, bool> &entry : pending) { if (!(entry.second ? text.release(core, entry.first, error) : core.release(entry.first, error))) { return false; } } return true; } inline bool VmTextHeap::allocateShared(VmHeapCore &core, uint64_t size, uint64_t &address, std::string &error) { address = 0; if (core.hasRemoteFrees() && !drainRemoteFrees(*this, core, error)) { return false; } const VmHeapCore::Guard guard(lock_); return allocateOwn(core, size, address, error); } inline bool VmTextHeap::releaseShared(VmHeapCore &core, uint64_t address, std::string &error) { if (address != 0 && VmHeapCore::isByteAddress(address) && core.isRemote(address)) { return core.releaseRemote(address, true, error); } const VmHeapCore::Guard guard(lock_); return releaseOwn(core, address, error); } [[gnu::noinline]] inline bool textBlockSizeRemote(const VmHeapCore &core, uint64_t address, uint64_t &size, std::string &error) { const VmHeapCore *owner = core.arenaOf(address); if (owner == nullptr) { size = 0; error = "invalid string heap address: " + std::to_string(address); return false; } return static_cast<const VmTextHeap *>(owner->companion())->blockSize(address, size, error); } inline bool textBlockSize(const VmTextHeap &heap, const VmHeapCore &core, uint64_t address, uint64_t &size, std::string &error) { if (core.threaded() && core.isRemote(address)) [[unlikely]] { return textBlockSizeRemote(core, address, size, error); } return heap.blockSize(address, size, error); } inline bool callTextHostFunction(VmTextHeap &heap, VmHeapCore &core, std::string_view name, const uint64_t *args, uint64_t &result, bool &known, std::string &error) { known = true; result = 0; if (name == "__pstext_alloc") { return heap.allocate(core, args[0], result, error); } if (name == "__pstext_try_alloc") { if (core.threaded() && core.hasRemoteFrees() && !drainRemoteFrees(heap, core, error)) { return false; } std::string ignored; if (!heap.allocate(core, args[0], result, ignored)) { result = 0; } return true; } if (name == "__pstext_free") { return heap.release(core, args[0], error); } if (name == "__pstext_capacity") { return textBlockSize(heap, core, args[0], result, error); } if (name == "__pstext_length") { uint64_t size = 0; if (!textBlockSize(heap, core, args[0], size, error)) { return false; } const uint8_t *first = args[0] == 0 ? nullptr : core.byteAt(args[0]); while (first != nullptr && result < size && first[result] != 0) { ++result; } return true; } if (name == "__pstext_usable") { uint64_t size = 0; if (!textBlockSize(heap, core, args[0], size, error)) { return false; } result = size == 0 ? 0 : size - 1; return true; } if (name == "__pstext_stat") { const TextHeapStats stats = heap.stats(); switch (args[0]) { case 0: result = stats.chunks; return true; case 1: result = stats.bytesInUse; return true; case 2: result = stats.bytesFree; return true; case 3: result = stats.largeBlocks; return true; case 4: result = stats.largeBytes; return true; case 5: result = stats.allocations; return true; case 6: result = stats.arenaDepth; return true; case 7: result = stats.arenaBytes; return true; case 8: result = core.liveSlotAllocationCount(); return true; default: error = "unknown string heap statistic: " + std::to_string(args[0]); return false; } } if (name == "__pstext_arena_begin") { heap.beginArena(); return true; } if (name == "__pstext_arena_end") { return heap.endArena(core, error); } if (name == "__pstext_set_limit") { heap.setLimit(args[0]); return true; } if (name == "__pstext_hash") { const uint64_t length = args[1]; const uint8_t *data = length == 0 ? nullptr : core.byteSpan(args[0], length); if (length != 0 && data == nullptr) { error = "invalid text range: " + std::to_string(length) + " bytes at " + std::to_string(args[0]); return false; } const uint64_t key0 = args[2]; const uint64_t key1 = args[2] * 0x9E3779B97F4A7C15ULL + 0xD1B54A32D192ED03ULL; uint64_t v0 = key0 ^ 0x736f6d6570736575ULL; uint64_t v1 = key1 ^ 0x646f72616e646f6dULL; uint64_t v2 = key0 ^ 0x6c7967656e657261ULL; uint64_t v3 = key1 ^ 0x7465646279746573ULL; const auto rotl = [](uint64_t x, int b) { return (x << b) | (x >> (64 - b)); }; const auto round = [&]() { v0 += v1; v1 = rotl(v1, 13); v1 ^= v0; v0 = rotl(v0, 32); v2 += v3; v3 = rotl(v3, 16); v3 ^= v2; v0 += v3; v3 = rotl(v3, 21); v3 ^= v0; v2 += v1; v1 = rotl(v1, 17); v1 ^= v2; v2 = rotl(v2, 32); }; uint64_t at = 0; for (; at + 8 <= length; at += 8) { uint64_t word = 0; for (int k = 7; k >= 0; --k) { word = (word << 8) | data[at + static_cast<uint64_t>(k)]; } v3 ^= word; round(); v0 ^= word; } uint64_t last = length << 56; for (uint64_t k = 0; at + k < length; ++k) { last |= static_cast<uint64_t>(data[at + k]) << (8 * k); } v3 ^= last; round(); v0 ^= last; v2 ^= 0xff; round(); round(); round(); result = v0 ^ v1 ^ v2 ^ v3; return true; } if (name == "__pstext_format_f64") { double value = 0.0; std::copy(reinterpret_cast<const uint8_t *>(&args[0]), reinterpret_cast<const uint8_t *>(&args[0]) + sizeof(double), reinterpret_cast<uint8_t *>(&value)); const int32_t style = static_cast<int32_t>(args[1]); const int32_t precision = static_cast<int32_t>(args[2]); char buffer[1200]; std::to_chars_result made{buffer, std::errc::invalid_argument}; if (style == 0) { made = std::to_chars(buffer, buffer + sizeof(buffer), value); } else if (style == 3) { made = std::to_chars(buffer, buffer + sizeof(buffer), static_cast<float>(value)); } else if ((style == 1 || style == 2) && precision >= 0 && precision <= 700) { made = std::to_chars(buffer, buffer + sizeof(buffer), value, style == 1 ? std::chars_format::fixed : std::chars_format::scientific, precision); } if (made.ec != std::errc()) { result = ~uint64_t{0}; return true; } const uint64_t length = static_cast<uint64_t>(made.ptr - buffer); if (args[4] >= length && length != 0) { uint8_t *destination = core.byteSpan(args[3], length); if (destination == nullptr) { error = "invalid text range: " + std::to_string(length) + " bytes at " + std::to_string(args[3]); return false; } std::copy(reinterpret_cast<const uint8_t *>(buffer), reinterpret_cast<const uint8_t *>(buffer) + length, destination); } result = length; return true; } if (name == "__pstext_file_size" || name == "__pstext_file_read" || name == "__pstext_file_write") { const uint64_t pathCount = args[1]; std::string path; if (pathCount != 0) { const uint8_t *first = core.byteSpan(args[0], pathCount); if (first == nullptr) { error = "invalid text range: " + std::to_string(pathCount) + " bytes at " + std::to_string(args[0]); return false; } path.assign(reinterpret_cast<const char *>(first), static_cast<size_t>(pathCount)); } const auto failure = [&result](int code) { result = static_cast<uint64_t>(-static_cast<int64_t>(code)); }; errno = 0; if (name == "__pstext_file_size") { std::FILE *file = std::fopen(path.c_str(), "rb"); if (file == nullptr) { failure(errno != 0 ? errno : EIO); return true; } std::fseek(file, 0, SEEK_END); const long size = std::ftell(file); std::fclose(file); if (size < 0) { failure(errno != 0 ? errno : EIO); } else { result = static_cast<uint64_t>(size); } return true; } if (name == "__pstext_file_read") { const uint64_t capacity = args[3]; uint8_t *destination = capacity == 0 ? nullptr : core.byteSpan(args[2], capacity); if (capacity != 0 && destination == nullptr) { error = "invalid text range: " + std::to_string(capacity) + " bytes at " + std::to_string(args[2]); return false; } std::FILE *file = std::fopen(path.c_str(), "rb"); if (file == nullptr) { failure(errno != 0 ? errno : EIO); return true; } const size_t got = capacity == 0 ? 0 : std::fread(destination, 1, static_cast<size_t>(capacity), file); const bool failed = std::ferror(file) != 0; std::fclose(file); if (failed) { failure(errno != 0 ? errno : EIO); } else { result = static_cast<uint64_t>(got); } return true; } const uint64_t count = args[3]; const uint8_t *source = count == 0 ? nullptr : core.byteSpan(args[2], count); if (count != 0 && source == nullptr) { error = "invalid text range: " + std::to_string(count) + " bytes at " + std::to_string(args[2]); return false; } std::FILE *file = std::fopen(path.c_str(), args[4] != 0 ? "ab" : "wb"); if (file == nullptr) { failure(errno != 0 ? errno : EIO); return true; } const size_t wrote = count == 0 ? 0 : std::fwrite(source, 1, static_cast<size_t>(count), file); const bool failed = wrote != count || std::fflush(file) != 0; const int savedErrno = errno; std::fclose(file); if (failed) { failure(savedErrno != 0 ? savedErrno : EIO); } return true; } if (name == "__pstext_file_open") { const uint64_t pathCount = args[1]; std::string path; if (pathCount != 0) { const uint8_t *first = core.byteSpan(args[0], pathCount); if (first == nullptr) { error = "invalid text range: " + std::to_string(pathCount) + " bytes at " + std::to_string(args[0]); return false; } path.assign(reinterpret_cast<const char *>(first), static_cast<size_t>(pathCount)); } const int mode = static_cast<int>(static_cast<int32_t>(args[2])); const int flags = mode == 1 ? (O_WRONLY | O_CREAT | O_TRUNC) : mode == 2 ? (O_WRONLY | O_CREAT | O_APPEND) : O_RDONLY; errno = 0; const int fd = path.empty() ? -1 : ::open(path.c_str(), flags, 0644); if (fd < 0) { const int code = path.empty() ? ENOENT : (errno != 0 ? errno : EIO); result = static_cast<uint64_t>(static_cast<uint32_t>(code)) << 32; } else { result = static_cast<uint64_t>(static_cast<uint32_t>(fd)); } return true; } if (name == "__pstext_dir_list") { const uint64_t pathCount = args[1]; std::string path; if (pathCount != 0) { const uint8_t *first = core.byteSpan(args[0], pathCount); if (first == nullptr) { error = "invalid text range: " + std::to_string(pathCount) + " bytes at " + std::to_string(args[0]); return false; } path.assign(reinterpret_cast<const char *>(first), static_cast<size_t>(pathCount)); } errno = 0; DIR *directory = opendir(path.c_str()); if (directory == nullptr) { result = static_cast<uint64_t>(-static_cast<int64_t>(errno != 0 ? errno : EIO)); return true; } std::vector<std::string> names; while (const struct dirent *entry = readdir(directory)) { const std::string entryName = entry->d_name; if (entryName != "." && entryName != ".." && entryName.find('\n') == std::string::npos) { names.push_back(entryName); } } closedir(directory); std::sort(names.begin(), names.end()); const std::string prefix = path.empty() || path.back() == '/' ? path : path + "/"; std::string listing; for (const std::string &entryName : names) { struct stat info; char kind = 'O'; long long size = 0; long long seconds = 0; if (stat((prefix + entryName).c_str(), &info) == 0) { kind = S_ISREG(info.st_mode) ? 'F' : (S_ISDIR(info.st_mode) ? 'D' : 'O'); size = S_ISREG(info.st_mode) ? static_cast<long long>(info.st_size) : 0; seconds = static_cast<long long>(info.st_mtime); } listing += kind; listing += ' '; listing += std::to_string(size); listing += ' '; listing += std::to_string(seconds); listing += ' '; listing += entryName; listing += '\n'; } if (!listing.empty() && args[3] >= listing.size()) { uint8_t *destination = core.byteSpan(args[2], listing.size()); if (destination == nullptr) { error = "invalid text range: " + std::to_string(listing.size()) + " bytes at " + std::to_string(args[2]); return false; } std::copy(listing.begin(), listing.end(), reinterpret_cast<char *>(destination)); } result = listing.size(); return true; } if (name == "__pstext_stage_gate") { static uint32_t stageCalls = 0; const int32_t target = static_cast<int32_t>(args[0]); const uint32_t index = stageCalls++; result = target < 0 ? 2 : (static_cast<uint32_t>(target) == index ? 1 : 0); return true; } if (name == "__pstext_print") { const uint64_t length = args[1]; std::FILE *out = (args[2] & 2u) != 0 ? stderr : stdout; if (length != 0) { const uint8_t *first = core.byteSpan(args[0], length); if (first == nullptr) { error = "invalid text range: " + std::to_string(length) + " bytes at " + std::to_string(args[0]); return false; } std::fwrite(first, 1, static_cast<size_t>(length), out); } if ((args[2] & 1u) != 0) { std::fputc('\n', out); } return true; } if (name == "__pstext_stage_stop") { const uint64_t length = args[1]; if (length != 0) { const uint8_t *first = core.byteSpan(args[0], length); if (first == nullptr) { error = "invalid text range: " + std::to_string(length) + " bytes at " + std::to_string(args[0]); return false; } std::fwrite(first, 1, static_cast<size_t>(length), stdout); } std::fputc('\n', stdout); std::fflush(nullptr); std::_Exit(0); } if (name == "__pstext_f64_ok" || name == "__pstext_parse_f64") { const uint64_t length = args[1]; std::string digits; if (length != 0) { const uint8_t *first = core.byteSpan(args[0], length); if (first == nullptr) { error = "invalid text range: " + std::to_string(length) + " bytes at " + std::to_string(args[0]); return false; } digits.assign(reinterpret_cast<const char *>(first), static_cast<size_t>(length)); } char *end = nullptr; const double value = std::strtod(digits.c_str(), &end); const bool ok = !digits.empty() && end == digits.c_str() + digits.size() && value - value == 0.0; if (name == "__pstext_f64_ok") { result = ok ? 1 : 0; } else { static_assert(sizeof(double) == sizeof(uint64_t), "a double fits a slot"); std::copy(reinterpret_cast<const uint8_t *>(&value), reinterpret_cast<const uint8_t *>(&value) + sizeof(double), reinterpret_cast<uint8_t *>(&result)); } return true; } if (name == "__pstext_move" || name == "__pstext_fill" || name == "__pstext_compare" || name == "__pstext_find") { const bool isMove = name == "__pstext_move"; const bool isFill = name == "__pstext_fill"; const bool isFind = name == "__pstext_find"; const uint64_t count = isFind ? args[1] : args[2]; if (count == 0) { result = isFind ? ~uint64_t{0} : 0; return true; } uint8_t *first = core.byteSpan(args[0], count); const uint8_t *second = (isFill || isFind) ? first : core.byteSpan(args[1], count); if (first == nullptr || second == nullptr) { error = "invalid text range: " + std::to_string(count) + " bytes at " + std::to_string(args[0]); return false; } if (isMove) { if (first < second) { std::copy(second, second + count, first); } else if (first > second) { std::copy_backward(second, second + count, first + count); } } else if (isFill) { std::fill(first, first + count, static_cast<uint8_t>(args[1])); } else if (isFind) { const uint8_t *hit = std::find(first, first + count, static_cast<uint8_t>(args[2])); result = hit == first + count ? ~uint64_t{0} : static_cast<uint64_t>(hit - first); } else { const auto differs = std::mismatch(first, first + count, second); if (differs.first != first + count) { result = *differs.first < *differs.second ? ~uint64_t{0} : uint64_t{1}; } } return true; } known = false; return true; }
struct VmHeapArena { VmHeapCore core; VmTextHeap text; std::mutex lock; std::mutex textLock; unsigned index = 0; unsigned owners = 0; }; class VmHeapArenas { public: static constexpr uint64_t DefaultSlotCapacity = uint64_t{1} << 32; static constexpr uint64_t DefaultByteCapacity = uint64_t{1} << 36; explicit VmHeapArenas(uint64_t slotCapacity = DefaultSlotCapacity, uint64_t byteCapacity = DefaultByteCapacity, unsigned maxArenas = VmHeapCore::MaxArenas) : slotCapacity_(slotCapacity), byteCapacity_(byteCapacity), maxArenas_(std::min(std::max(maxArenas, 2u), VmHeapCore::MaxArenas)) { arenas_[0] = new VmHeapArena(); arenas_[0]->owners = 1; count_ = 1; } VmHeapArenas(const VmHeapArenas &) = delete; VmHeapArenas &operator=(const VmHeapArenas &) = delete; ~VmHeapArenas() { for (unsigned i = 0; i < count_; ++i) { delete arenas_[i]; } } VmHeapArena &main() { return *arenas_[0]; } VmHeapArena *acquire(std::string &error) { std::lock_guard<std::mutex> guard(mutex_); if (!shared_) { if (!share(*arenas_[0], 0, error)) { return nullptr; } shared_ = true; } for (unsigned i = 1; i < count_; ++i) { if (arenas_[i]->owners == 0) { arenas_[i]->owners = 1; return arenas_[i]; } } if (count_ < maxArenas_) { VmHeapArena *arena = new VmHeapArena(); if (!share(*arena, count_, error)) { delete arena; return nullptr; } if (count_ + 1 == maxArenas_) { arena->text.disableArenas(); } arena->owners = 1; arenas_[count_] = arena; ++count_; return arena; } ++arenas_[count_ - 1]->owners; return arenas_[count_ - 1]; } void release(VmHeapArena *arena) { std::lock_guard<std::mutex> guard(mutex_); --arena->owners; } unsigned arenaCount() { std::lock_guard<std::mutex> guard(mutex_); return count_; } private: bool share(VmHeapArena &arena, unsigned index, std::string &error) { arena.index = index; arena.text.setLock(&arena.textLock); return arena.core.shareAsArena(index, table_, &arena.lock, &arena.text, slotCapacity_, byteCapacity_, error); } std::mutex mutex_; uint64_t slotCapacity_; uint64_t byteCapacity_; unsigned maxArenas_; unsigned count_ = 0; bool shared_ = false; VmHeapArena *arenas_[VmHeapCore::MaxArenas] = {}; VmHeapCore *table_[VmHeapCore::MaxArenas] = {}; };

constexpr uint64_t PsHeapTag = uint64_t{1} << 63;
constexpr uint64_t PsSlotBytes = 16;
constexpr unsigned PsMaxCallDepth = 4096;
constexpr uint32_t PsFileReadEof = 65536u;

// A live frame that can be addressed: its first local in the one numbering of all live locals the VM uses (the
// caller's base plus the caller's local count) and its slots.
struct PsFrameRef {
  uint64_t base;
  uint64_t count;
  uint64_t *slots;
};

// The state of one thread: the main thread's lives in `main`, a task's on its own thread's stack.
struct Rt {
  int argc;
  char **argv;
  unsigned depth;
  // The heap and string heap of this thread's arena, and all the arenas of the program.
  VmHeapCore &heap;
  VmTextHeap &text;
  VmHeapArenas &arenas;
  // The base the next call's locals get, and the frames whose locals have addresses, innermost last.
  uint64_t localsTop = 0;
  unsigned frameCount = 0;
  PsFrameRef frames[PsMaxCallDepth + 1] = {};
};

// A fault ends the program from whichever thread it happens on. Only the first one reports (a thread that faults
// meanwhile waits for the exit), and it leaves through _Exit: exit would run static destructors and atexit
// handlers while the other threads still run.
[[noreturn]] void ps_fault(const char *message) {
  static std::atomic<bool> faulted{false};
  if (faulted.exchange(true)) {
    for (;;) {
      ::pause();
    }
  }
  std::fflush(stdout);
  std::fprintf(stderr, "VM error: %s\n", message);
  std::fflush(stderr);
  std::_Exit(3);
}

[[noreturn]] void ps_fault(const std::string &message) {
  ps_fault(message.c_str());
}

struct PsString {
  const char *data;
  size_t size;
};

inline float ps_f32(uint64_t raw) { return std::bit_cast<float>(static_cast<uint32_t>(raw)); }
inline uint64_t ps_slot_f32(float value) { return static_cast<uint64_t>(std::bit_cast<uint32_t>(value)); }
inline double ps_f64(uint64_t raw) { return std::bit_cast<double>(raw); }
inline uint64_t ps_slot_f64(double value) { return std::bit_cast<uint64_t>(value); }
inline int64_t ps_s64(uint64_t value) { return static_cast<int64_t>(value); }

// Float to integer as the VM does it (saturatingFloatToInt in IrPureSemantics.h): truncate, saturate, NaN is 0. A
// static_cast of an out of range float is undefined in C++, so the casts run only strictly inside the range.
template <typename Int, typename Float>
inline Int ps_float_to_int(Float value) {
  if (value != value) {
    return 0;
  }
  if constexpr (std::numeric_limits<Int>::is_signed) {
    if (value <= static_cast<Float>(std::numeric_limits<Int>::min())) {
      return std::numeric_limits<Int>::min();
    }
  } else if (value <= static_cast<Float>(0)) {
    return 0;
  }
  if (value >= static_cast<Float>(std::numeric_limits<Int>::max())) {
    return std::numeric_limits<Int>::max();
  }
  return static_cast<Int>(value);
}

inline uint64_t ps_div_s64(uint64_t lhs, uint64_t rhs) {
  const int64_t divisor = ps_s64(rhs);
  if (divisor == 0) {
    ps_fault("division by zero in IR");
  }
  if (divisor == -1) {
    return uint64_t{0} - lhs;
  }
  return static_cast<uint64_t>(ps_s64(lhs) / divisor);
}

inline uint64_t ps_div_u64(uint64_t lhs, uint64_t rhs) {
  if (rhs == 0) {
    ps_fault("division by zero in IR");
  }
  return lhs / rhs;
}

// A line goes out with its newline in one call (stdio locks the stream for a call), so lines printed by different
// threads never mix within a line.
[[gnu::noinline]] void ps_emit_line(const char *text, size_t size, FILE *out) {
  char small[512];
  if (size < sizeof(small)) {
    std::memcpy(small, text, size);
    small[size] = '\n';
    std::fwrite(small, 1, size + 1, out);
    return;
  }
  std::string line;
  line.reserve(size + 1);
  line.append(text, size);
  line.push_back('\n');
  std::fwrite(line.data(), 1, line.size(), out);
}

inline void ps_emit(const char *text, size_t size, uint64_t flags) {
  FILE *out = (flags & 2) != 0 ? stderr : stdout;
  if ((flags & 1) != 0) {
    ps_emit_line(text, size, out);
    return;
  }
  std::fwrite(text, 1, size, out);
}

inline void ps_emit(std::string &&text, uint64_t flags) {
  if ((flags & 1) != 0) {
    text.push_back('\n');
  }
  std::fwrite(text.data(), 1, text.size(), (flags & 2) != 0 ? stderr : stdout);
}

// ---- strings -------------------------------------------------------------

inline const PsString &ps_string(const PsString *table, size_t count, uint64_t index) {
  if (index >= count) {
    ps_fault("invalid string index in IR");
  }
  return table[static_cast<size_t>(index)];
}

// A static text argument of a host call: the module's NUL-terminated string.
inline const char *ps_host_text(const PsString *table, size_t count, uint64_t index) {
  return ps_string(table, count, index).data;
}

// ---- heap and indirect addressing ----------------------------------------

// Blocks of this thread's arena that other threads freed are freed before the next allocation.
inline void ps_heap_drain(Rt &rt) {
  if (rt.heap.threaded() && rt.heap.hasRemoteFrees()) [[unlikely]] {
    std::string error;
    if (!drainRemoteFrees(rt.text, rt.heap, error)) {
      ps_fault(error);
    }
  }
}

inline uint64_t ps_heap_alloc_bytes(Rt &rt, uint64_t count) {
  ps_heap_drain(rt);
  uint64_t address = 0;
  std::string error;
  if (!rt.heap.allocateBytes(count, address, error)) {
    ps_fault(error);
  }
  return address;
}

inline uint64_t ps_heap_alloc(Rt &rt, uint64_t count) {
  ps_heap_drain(rt);
  uint64_t address = 0;
  std::string error;
  if (!rt.heap.allocate(count, address, error)) {
    ps_fault(error);
  }
  return address;
}

inline void ps_heap_free(Rt &rt, uint64_t address) {
  std::string error;
  if (!rt.heap.release(address, error)) {
    ps_fault(error);
  }
}

inline uint64_t ps_heap_realloc(Rt &rt, uint64_t address, uint64_t count) {
  ps_heap_drain(rt);
  uint64_t fresh = 0;
  std::string error;
  if (!rt.heap.reallocate(address, count, fresh, error)) {
    ps_fault(error);
  }
  return fresh;
}

// The slot of local `index` (in the VM's numbering of all live locals) in an enclosing frame, or null.
// It only reads, and says so: see ps_resolve.
[[gnu::noinline, gnu::pure]] uint64_t *ps_resolve_outer(const Rt &rt, uint64_t index) {
  for (unsigned i = rt.frameCount; i-- > 0;) {
    const PsFrameRef &outer = rt.frames[i];
    if (index >= outer.base) {
      if (index - outer.base < outer.count) {
        return outer.slots + (index - outer.base);
      }
      break;
    }
  }
  return nullptr;
}

// Resolves a byte address to the slot it names: a tagged heap address, or a
// local of this frame (`base` is its first local) or of an enclosing one.
// The calls on its rare paths (a slot of another arena, a local of an enclosing frame) are of functions marked pure,
// so a loop need not read rt.heap again after one. Keep its five arguments: with a sixth, or with a local for the
// heap in every function, the compiler stopped inlining small functions and strings/append_chunks ran 19% more
// instructions.
inline uint64_t *ps_resolve(Rt &rt, uint64_t *frame, uint64_t base, size_t frameCount, uint64_t address) {
  if (VmHeapCore::isByteAddress(address)) {
    ps_fault("slot access to a byte region in IR: " + std::to_string(address));
  }
  if (address % PsSlotBytes != 0) {
    ps_fault("unaligned indirect address in IR: " + std::to_string(address));
  }
  if ((address & PsHeapTag) != 0) {
    uint64_t *slot = rt.heap.slotAt(address);
    if (slot == nullptr) {
      ps_fault("invalid indirect address in IR: " + std::to_string(address));
    }
    return slot;
  }
  // Local addresses start at the second slot; address 0 wraps the index and falls through to the fault.
  const uint64_t index = address / PsSlotBytes - 1;
  if (index - base < frameCount) {
    return &frame[static_cast<size_t>(index - base)];
  }
  uint64_t *slot = ps_resolve_outer(rt, index);
  if (slot == nullptr) {
    ps_fault("invalid indirect address in IR: " + std::to_string(address));
  }
  return slot;
}

// `count` slot copies, each `step` bytes after the one before (PS_COPY_FIELDS). Out of line: inlined at every copy
// run of a program, the two resolves of each copy cost the C++ compiler more than the call costs the program.
[[gnu::noinline]] void ps_copy_fields(Rt &rt, uint64_t *frame, uint64_t base, size_t frameCount, uint64_t dst,
                                      uint64_t src, uint64_t dstFirst, uint64_t srcFirst, uint64_t step,
                                      uint64_t count) {
  for (uint64_t i = 0; i < count; ++i) {
    *ps_resolve(rt, frame, base, frameCount, dst + dstFirst + i * step) =
        *ps_resolve(rt, frame, base, frameCount, src + srcFirst + i * step);
  }
}

[[noreturn]] void ps_byte_fault(uint64_t address) {
  if ((address & PsHeapTag) != 0 && !VmHeapCore::isByteAddress(address)) {
    ps_fault("byte access to a slot region in IR: " + std::to_string(address));
  }
  ps_fault("invalid byte address in IR: " + std::to_string(address));
}

// A byte address names a byte of a byte region; a slot address (a u8 local or slot field) names its
// slot's low byte.
// byteAt checks the tag bits itself, so a byte of a live region needs no other test.
// The check stays out of line: inlined into the byte loops of a large function, strings/append_chunks took
// 15% more CPU time. byteAtHit keeps a hit free of taken branches between the call and the return.
[[gnu::noinline]] uint8_t *ps_byte_at(Rt &rt, uint64_t address) {
  return rt.heap.byteAtHit(address);
}

inline uint64_t ps_load_u8(Rt &rt, uint64_t *frame, uint64_t base, size_t frameCount, uint64_t address) {
  if (const uint8_t *byte = ps_byte_at(rt, address)) {
    return *byte;
  }
  if (!VmHeapCore::isByteAddress(address)) {
    return *ps_resolve(rt, frame, base, frameCount, address) & UINT64_C(0xff);
  }
  ps_byte_fault(address);
}

inline uint64_t ps_store_u8(Rt &rt, uint64_t *frame, uint64_t base, size_t frameCount, uint64_t address,
                           uint64_t raw) {
  const uint8_t value = static_cast<uint8_t>(raw & UINT64_C(0xff));
  if (uint8_t *byte = ps_byte_at(rt, address)) {
    *byte = value;
    return value;
  }
  if (!VmHeapCore::isByteAddress(address)) {
    *ps_resolve(rt, frame, base, frameCount, address) = value;
    return value;
  }
  ps_byte_fault(address);
}

// ---- text across the host boundary ----------------------------------------

// A Text argument of a host call: the NUL-terminated bytes of a String's data block (0 is empty text) or
// a module-table literal.
inline const char *ps_host_text_arg(Rt &rt, const PsString *table, size_t count, uint64_t slot) {
  if (slot == 0) {
    return "";
  }
  if (VmHeapCore::isByteAddress(slot)) {
    const uint8_t *first = rt.heap.byteAt(slot);
    if (first == nullptr) {
      ps_fault("invalid text address passed to host function");
    }
    return reinterpret_cast<const char *>(first);
  }
  if ((slot & PsHeapTag) == 0 && slot < count) {
    return table[static_cast<size_t>(slot)].data;
  }
  ps_fault("invalid text passed to host function");
}

// A BytePointer argument: the `length` bytes at a byte-region address, all in one live region, or a fault (address 0
// with length 0 is null).
inline uint8_t *ps_host_bytes(Rt &rt, uint64_t address, uint64_t length) {
  if (address == 0 && length == 0) {
    return nullptr;
  }
  uint8_t *first = rt.heap.byteSpan(address, length);
  if (first == nullptr) {
    ps_fault("invalid byte pointer passed to host function");
  }
  return first;
}

// A Text result: the returned text copied into a fresh string-heap block the program owns (0 for empty).
inline uint64_t ps_host_text_result(Rt &rt, const char *text) {
  const size_t size = text == nullptr ? 0 : std::strlen(text);
  if (size == 0) {
    return 0;
  }
  uint64_t block = 0;
  std::string error;
  if (!rt.text.allocate(rt.heap, size + 1, block, error)) {
    ps_fault(error);
  }
  std::memcpy(rt.heap.byteAt(block), text, size);
  return block;
}

// The `__pstext_*` host functions the runtime answers itself.
inline uint64_t ps_text_call(Rt &rt, const char *name, const uint64_t *args) {
  uint64_t result = 0;
  bool known = false;
  std::string error;
  if (!callTextHostFunction(rt.text, rt.heap, name, args, result, known, error)) {
    ps_fault(error);
  }
  if (!known) {
    ps_fault(std::string("unknown text host function ") + name);
  }
  return result;
}

// `__pstext_alloc`, `__pstext_free` and `__pstext_capacity`, called directly where `ps_text_call` would compare the
// name against the host functions before them (callTextHostFunction answers the same way: the heap's own call).
inline uint64_t ps_text_alloc(Rt &rt, uint64_t size) {
  uint64_t block = 0;
  std::string error;
  if (!rt.text.allocate(rt.heap, size, block, error)) {
    ps_fault(error);
  }
  return block;
}

inline void ps_text_free(Rt &rt, uint64_t address) {
  std::string error;
  if (!rt.text.release(rt.heap, address, error)) {
    ps_fault(error);
  }
}

inline uint64_t ps_text_capacity(Rt &rt, uint64_t address) {
  uint64_t size = 0;
  std::string error;
  if (!textBlockSize(rt.text, rt.heap, address, size, error)) {
    ps_fault(error);
  }
  return size;
}

// `__pstext_move(destination, source, count)`: the bulk move of String.append and the byte containers, called
// directly where `ps_text_call` would compare the name against every host function before it (callTextHostFunction
// answers the same way: one range check, a count of 0 touches nothing, overlapping ranges are fine).
inline void ps_text_move(Rt &rt, uint64_t destination, uint64_t source, uint64_t count) {
  if (count == 0) {
    return;
  }
  uint8_t *first = rt.heap.byteSpan(destination, count);
  const uint8_t *second = rt.heap.byteSpan(source, count);
  if (first == nullptr || second == nullptr) {
    ps_fault("invalid text range: " + std::to_string(count) + " bytes at " + std::to_string(destination));
  }
  std::memmove(first, second, static_cast<size_t>(count));
}

// `__pstext_literal`: the address of a module string literal's bytes (a byte region made on first use).
inline uint64_t ps_text_literal(Rt &rt, const PsString *table, size_t count, uint64_t index) {
  const PsString &literal = ps_string(table, count, index);
  uint64_t address = 0;
  std::string error;
  if (!rt.text.literal(rt.heap, index, count, literal.data, literal.size, address, error)) {
    ps_fault(error);
  }
  return address;
}

// `__pstext_argument`: the entry argument at the index copied into a fresh string-heap block.
inline uint64_t ps_text_argument(Rt &rt, uint64_t raw) {
  const int64_t index = static_cast<int32_t>(raw);
  const char *argument = index >= 0 && index < rt.argc ? rt.argv[index] : "";
  return ps_host_text_result(rt, argument);
}

// ---- argv ----------------------------------------------------------------

inline void ps_print_argv(Rt &rt, uint64_t rawIndex, uint64_t flags, bool unsafe) {
  const int64_t index = ps_s64(rawIndex);
  if (index < 0 || index >= rt.argc) {
    if (unsafe) {
      return;
    }
    ps_fault("invalid argv index in IR");
  }
  const char *text = rt.argv[index];
  ps_emit(text, std::strlen(text), flags);
}

// ---- files ---------------------------------------------------------------

inline uint32_t ps_io_error() {
  return errno == 0 ? 1u : static_cast<uint32_t>(errno);
}

inline uint64_t ps_pack_handle(int fd) {
  if (fd < 0) {
    return static_cast<uint64_t>(ps_io_error()) << 32;
  }
  return static_cast<uint64_t>(static_cast<uint32_t>(fd));
}

inline int ps_handle_fd(uint64_t handle) {
  return static_cast<int>(handle & 0xffffffffu);
}

// mode: 0 read, 1 write (create, truncate), 2 append (create).
inline uint64_t ps_file_open(const PsString &path, int mode) {
  const int flags = mode == 1 ? (O_WRONLY | O_CREAT | O_TRUNC) : (mode == 2 ? (O_WRONLY | O_CREAT | O_APPEND) : O_RDONLY);
  const std::string text(path.data, path.size);
  return ps_pack_handle(::open(text.c_str(), flags, 0644));
}

inline uint64_t ps_file_close(uint64_t handle) {
  return ::close(ps_handle_fd(handle)) < 0 ? static_cast<uint64_t>(ps_io_error()) : 0u;
}

inline uint64_t ps_file_flush(uint64_t handle) {
  return ::fsync(ps_handle_fd(handle)) < 0 ? static_cast<uint64_t>(ps_io_error()) : 0u;
}

inline uint64_t ps_file_read_byte(uint64_t handle, uint64_t &local) {
  uint8_t value = 0;
  const ssize_t rc = ::read(ps_handle_fd(handle), &value, 1);
  if (rc < 0) {
    return ps_io_error();
  }
  if (rc == 0) {
    return PsFileReadEof;
  }
  local = static_cast<uint64_t>(value);
  return 0;
}

inline uint64_t ps_write_all(uint64_t handle, const void *data, size_t size) {
  const char *cursor = static_cast<const char *>(data);
  size_t remaining = size;
  while (remaining > 0) {
    const ssize_t wrote = ::write(ps_handle_fd(handle), cursor, remaining);
    if (wrote < 0) {
      return ps_io_error();
    }
    if (wrote == 0) {
      return static_cast<uint64_t>(EIO);
    }
    remaining -= static_cast<size_t>(wrote);
    cursor += wrote;
  }
  return 0;
}

inline uint64_t ps_file_write_text(uint64_t handle, const std::string &text) {
  return ps_write_all(handle, text.data(), text.size());
}

inline uint64_t ps_file_write_byte(uint64_t handle, uint64_t raw) {
  const uint8_t value = static_cast<uint8_t>(raw & 0xffu);
  return ps_write_all(handle, &value, 1);
}

inline uint64_t ps_file_write_newline(uint64_t handle) {
  const char newline = '\n';
  return ps_write_all(handle, &newline, 1);
}

} // namespace

namespace {

const PsString ps_strings[] = {{"PORT", 4}, {"8080", 4}, {"BIND", 4}, {"all", 3}, {"loopback", 8}, {"string index out of bounds", 26}, {"cannot listen: sockets are not permitted here", 45}, {"cannot listen: the port is in use", 33}, {"cannot serve HTTPS: the certificate or key was rejected", 55}, {"cannot serve HTTPS: this program was linked without tls_shim.cpp", 64}, {"cannot serve HTTPS: the certificate or key file was not found", 61}, {"cannot listen", 13}, {"/.well-known/acme-challenge/", 28}, {"application/octet-stream", 24}, {"/", 1}, {"\015\012", 2}, {": ", 2}, {"Location", 8}, {"Content-Length: ", 16}, {"Connection: keep-alive\015\012\015\012", 26}, {"Connection: close\015\012\015\012", 21}, {"HTTP/1.1 ", 9}, {" ", 1}, {"OK", 2}, {"Created", 7}, {"No Content", 10}, {"Moved Permanently", 17}, {"Found", 5}, {"See Other", 9}, {"Not Modified", 12}, {"Temporary Redirect", 18}, {"Permanent Redirect", 18}, {"Bad Request", 11}, {"Unauthorized", 12}, {"Forbidden", 9}, {"Not Found", 9}, {"Method Not Allowed", 18}, {"Request Timeout", 15}, {"Content Too Large", 17}, {"Internal Server Error", 21}, {"Not Implemented", 15}, {"Service Unavailable", 19}, {"HTTP Version Not Supported", 26}, {"", 0}, {",", 1}, {"*", 1}, {":", 1}, {"array index out of bounds", 25}, {"ms", 2}, {"vector reserve expects non-negative capacity", 44}, {"vector push allocation failed (out of memory)", 45}, {"Content-Length: 0\015\012Connection: close\015\012\015\012", 40}, {"/healthz", 8}, {"GET", 3}, {"/hello", 6}, {"/echo", 5}, {"POST", 4}, {"/static/*", 9}, {"Content-Type", 12}, {"ok\012", 3}, {"text/plain", 10}, {"listening on ", 13}, {"redirecting on ", 15}, {"HEAD", 4}, {"name", 4}, {"hello, ", 7}, {"world", 5}, {"\012", 1}, {"STATIC_DIR", 10}, {"public", 6}, {"\015\012\015\012", 4}, {"HTTP/1.1", 8}, {"HTTP/1.0", 8}, {"HTTP/", 5}, {"Transfer-Encoding", 17}, {"Content-Length", 14}, {"Host", 4}, {"https://", 8}, {"max-age=", 8}, {"Strict-Transport-Security", 25}, {"&", 1}, {"Connection", 10}, {"keep-alive", 10}, {"close", 5}, {".html", 5}, {".htm", 4}, {"text/html; charset=utf-8", 24}, {".css", 4}, {"text/css; charset=utf-8", 23}, {".js", 3}, {"text/javascript; charset=utf-8", 30}, {".json", 5}, {"application/json", 16}, {".png", 4}, {"image/png", 9}, {".jpg", 4}, {".jpeg", 5}, {"image/jpeg", 10}, {".svg", 4}, {"image/svg+xml", 13}, {".txt", 4}, {"text/plain; charset=utf-8", 25}, };
constexpr size_t PsStringCount = 102;

uint64_t ps_f0(Rt &rt);
uint64_t ps_f1(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f2(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f3(Rt &rt, uint64_t a0);
uint64_t ps_f4(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f5(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f6(Rt &rt, uint64_t a0);
uint64_t ps_f7(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f8(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f9(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f10(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f11(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f12(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f13(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f14(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f15(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f16(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f17(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f18(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f19(Rt &rt, uint64_t a0);
uint64_t ps_f20(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f21(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f22(Rt &rt, uint64_t a0);
uint64_t ps_f23(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f24(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f25(Rt &rt);
uint64_t ps_f26(Rt &rt);
uint64_t ps_f27(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f28(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f29(Rt &rt, uint64_t a0);
uint64_t ps_f30(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4);
uint64_t ps_f31(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f32(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f33(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f34(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f35(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f36(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f37(Rt &rt);
uint64_t ps_f38(Rt &rt, uint64_t a0);
uint64_t ps_f39(Rt &rt);
uint64_t ps_f40(Rt &rt, uint64_t a0);
uint64_t ps_f41(Rt &rt);
uint64_t ps_f42(Rt &rt, uint64_t a0);
uint64_t ps_f43(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f44(Rt &rt);
uint64_t ps_f45(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f46(Rt &rt);
uint64_t ps_f47(Rt &rt, uint64_t a0);
uint64_t ps_f48(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f49(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f50(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f51(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f52(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f53(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f54(Rt &rt, uint64_t a0);
uint64_t ps_f55(Rt &rt, uint64_t a0);
uint64_t ps_f56(Rt &rt, uint64_t a0);
uint64_t ps_f57(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f58(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f59(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f60(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f61(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f62(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f63(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f64(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f65(Rt &rt, uint64_t a0);
uint64_t ps_f66(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f67(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f68(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f69(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f70(Rt &rt, uint64_t a0);
uint64_t ps_f71(Rt &rt, uint64_t a0);
uint64_t ps_f72(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f73(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f74(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f75(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f76(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f77(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f78(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f79(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f80(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f81(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f82(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f83(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f84(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f85(Rt &rt, uint64_t a0);
uint64_t ps_f86(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f87(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4);
uint64_t ps_f88(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f89(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f90(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f91(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5);
uint64_t ps_f92(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f93(Rt &rt, uint64_t a0);
uint64_t ps_f94(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f95(Rt &rt, uint64_t a0);
uint64_t ps_f96(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f97(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f98(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f99(Rt &rt, uint64_t a0);
uint64_t ps_f100(Rt &rt, uint64_t a0);
uint64_t ps_f101(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f102(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f103(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f104(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f105(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f106(Rt &rt, uint64_t a0);
uint64_t ps_f107(Rt &rt, uint64_t a0);
uint64_t ps_f108(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f109(Rt &rt, uint64_t a0);
uint64_t ps_f110(Rt &rt, uint64_t a0);
uint64_t ps_f111(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f112(Rt &rt, uint64_t a0);
uint64_t ps_f113(Rt &rt, uint64_t a0);
uint64_t ps_f114(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f115(Rt &rt, uint64_t a0);
uint64_t ps_f116(Rt &rt, uint64_t a0);
uint64_t ps_f117(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f118(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f119(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f120(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f121(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5);
uint64_t ps_f122(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f123(Rt &rt, uint64_t a0);
uint64_t ps_f124(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f125(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f126(Rt &rt, uint64_t a0);
uint64_t ps_f127(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f128(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5);
uint64_t ps_f129(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f130(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f131(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f132(Rt &rt, uint64_t a0);
uint64_t ps_f133(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f134(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f135(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f136(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f137(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
uint64_t ps_f138(Rt &rt, uint64_t a0);
uint64_t ps_f139(Rt &rt, uint64_t a0);
uint64_t ps_f140(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f141(Rt &rt, uint64_t a0);
uint64_t ps_f142(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2);
uint64_t ps_f143(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f144(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f145(Rt &rt, uint64_t a0);
uint64_t ps_f146(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f147(Rt &rt, uint64_t a0);
uint64_t ps_f148(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f149(Rt &rt, uint64_t a0, uint64_t a1);
uint64_t ps_f150(Rt &rt, uint64_t a0);

const uint32_t ps_function_parameters[] = {0, 3, 3, 1, 2, 3, 1, 3, 2, 3, 3, 2, 4, 4, 2, 2, 2, 2, 2, 1, 2, 2, 1, 2, 2, 0, 0, 2, 3, 1, 5, 4, 4, 2, 2, 2, 2, 0, 1, 0, 1, 0, 1, 3, 0, 3, 0, 1, 2, 2, 3, 4, 2, 3, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 1, 2, 3, 2, 2, 1, 1, 2, 2, 2, 2, 2, 3, 2, 2, 4, 2, 4, 2, 2, 1, 2, 5, 2, 3, 4, 6, 2, 1, 2, 1, 2, 3, 3, 1, 1, 2, 2, 2, 4, 3, 1, 1, 3, 1, 1, 3, 1, 1, 3, 1, 1, 2, 3, 2, 2, 6, 4, 1, 3, 3, 1, 2, 6, 3, 4, 4, 1, 3, 2, 2, 4, 4, 1, 1, 2, 1, 3, 2, 2, 1, 2, 1, 2, 2, 1, };
const char *const ps_function_names[] = {"/main", "/std/acme/challenge_answer", "/std/acme/challenge_file", "/std/acme/challenge_token_valid", "/std/http/Request/hasHeader", "/std/http/Request/header", "/std/http/Request/headerCount", "/std/http/Request/headerLine", "/std/http/Response/appendHeaderText", "/std/http/Response/header", "/std/http/Response/redirect__ov3", "/std/http/Response/serialize", "/std/http/Response/serializeReply", "/std/http/Router/callRoute", "/std/http/append_status_line", "/std/http/header_line_name", "/std/http/header_line_value", "/std/http/header_list_has", "/std/http/incomplete_request", "/std/http/is_digits", "/std/http/pattern_matches", "/std/http/segment_end", "/std/http/server/bytes_waiting", "/std/http/server/close_connection", "/std/http/server/close_slot", "/std/http/server/drain_rounds", "/std/http/server/drain_wait_ms", "/std/http/server/listen_on", "/std/http/server/log_request", "/std/http/server/not_ready", "/std/http/server/open_slot", "/std/http/server/reject_slot", "/std/http/server/send_text", "/std/http/server/take_ready", "/std/http/server/watch_socket", "/std/http/statusResponse", "/std/net/accept", "/std/net/againCode", "/std/net/close", "/std/net/interruptedCode", "/std/net/localPort", "/std/net/timeoutCode", "/std/net/tls/tlsClose", "/std/os/envOr", "/std/os/monotonicMs", "/std/os/readFile", "/std/os/stopRequested", "/std/panic/panic", "/std/text/String/adoptBlock", "/std/text/String/append", "/std/text/String/appendBytes", "/std/text/String/appendDigits", "/std/text/String/appendI64", "/std/text/String/appendI64Radix", "/std/text/String/clear", "/std/text/String/count", "/std/text/String/empty", "/std/text/String/growFor", "/std/text/String/moveToBlock", "/std/text/String/pushByte", "/std/text/String/reserve", "/std/text/String/view", "/std/text/compareBytes", "/std/text/findByte", "/std/text/moveBytes", "/std/text/textBlockCapacity", "/std/text/textLoad", "/std/text/textStore", "/std/text/view/LiteralText/view", "/std/text/view/StringView/byteAt", "/std/text/view/StringView/count", "/std/text/view/StringView/empty", "/std/text/view/StringView/endsWith", "/std/text/view/StringView/equals", "/std/text/view/StringView/equalsIgnoreAsciiCase", "/std/text/view/StringView/indexOf", "/std/text/view/StringView/indexOfByte", "/std/text/view/StringView/indexOfFrom", "/std/text/view/StringView/isBoundary", "/std/text/view/StringView/parseI32Into", "/std/text/view/StringView/slice", "/std/text/view/StringView/splitCount", "/std/text/view/StringView/splitPart", "/std/text/view/StringView/startsWith", "/std/text/view/StringView/trim", "/std/text/view/isAsciiSpace", "/std/text/view/literalTextOf", "/std/text/view/textIndexOfFrom", "/std/text/view/textOf", "/std/text/view/textParseI64", "/std/text/view/textParseI64Radix", "/std/text/view/textParseInteger", "/std/text/view/utf8ErrorOffset", "/std/text/String/Destroy", "/std/text/view/StringView/parseI32Or", "/app_routes", "/__Function2__t35208bea3b09e0/Copy", "/std/http/server/serveUntil__t51606ddd99bf9e6b", "/std/http/Response/text", "/std/http/status_has_no_body", "/std/text/String/popByte", "/std/text/String/growTo", "/std/text/view/StringView/trimEnd", "/std/text/view/StringView/trimStart", "/std/text/view/twoWayFind", "/__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda0", "/__fn_clone__app_routes__lambda0", "/__fn_release__app_routes__lambda0", "/__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda1", "/__fn_clone__app_routes__lambda1", "/__fn_release__app_routes__lambda1", "/__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda2", "/__fn_clone__app_routes__lambda2", "/__fn_release__app_routes__lambda2", "/__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda3", "/__fn_clone__app_routes__lambda3", "/__fn_release__app_routes__lambda3", "/std/http/server/open_listeners", "/std/http/server/running_config", "/std/http/server/make_connections", "/std/http/server/wait_ready", "/std/http/server/read_slot__t887ead41aeb1fe79", "/std/http/server/drain_slot", "/std/http/server/has_free_slot", "/app_routes__lambda1/call", "/app_routes__lambda3/call", "/std/http/server/wants_redirect", "/std/text/String/Copy", "/std/http/server/advance_handshake", "/std/http/parseRequest", "/std/http/server/redirect_response", "/std/http/server/keeps_connection", "/std/http/Response/clear", "/std/http/server/RequestLog__te424f6147442cef6/call", "/std/http/server/finish_response", "/std/http/urlencoded_value", "/std/http/urlencoded_pair_at", "/std/http/files/serve_file", "/std/http/is_method_token", "/std/http/check_header_lines", "/std/http/server/host_name", "/std/http/Request/allowsReuse", "/std/http/Router/call", "/std/http/urlencoded_byte_at", "/std/http/urlencoded_equals", "/std/http/files/safe_relative_path", "/std/http/files/content_type_for", "/std/http/is_header_name", "/std/http/routeMethodMatch", "/std/http/percent_byte_at", "/std/http/hex_digit_value", };
[[noreturn]] void ps_indirect_call_fault(uint64_t address, uint64_t passed) {
  if (address == 0) {
    ps_fault("indirect call through a null function address");
  }
  if (address > 151) {
    ps_fault("indirect call through an invalid function address");
  }
  const size_t target = static_cast<size_t>(address - 1);
  ps_fault(std::string("indirect call passes ") + std::to_string(passed) + " parameters to " +
           ps_function_names[target] + ", which takes " +
           std::to_string(ps_function_parameters[target]));
}
uint64_t ps_call_indirect_1(Rt &rt, uint64_t address, uint64_t a0) {
  switch (address) {
  case 4: return ps_f3(rt, a0);
  case 7: return ps_f6(rt, a0);
  case 20: return ps_f19(rt, a0);
  case 23: return ps_f22(rt, a0);
  case 30: return ps_f29(rt, a0);
  case 39: return ps_f38(rt, a0);
  case 41: return ps_f40(rt, a0);
  case 43: return ps_f42(rt, a0);
  case 48: return ps_f47(rt, a0);
  case 55: return ps_f54(rt, a0);
  case 56: return ps_f55(rt, a0);
  case 57: return ps_f56(rt, a0);
  case 66: return ps_f65(rt, a0);
  case 71: return ps_f70(rt, a0);
  case 72: return ps_f71(rt, a0);
  case 86: return ps_f85(rt, a0);
  case 94: return ps_f93(rt, a0);
  case 96: return ps_f95(rt, a0);
  case 100: return ps_f99(rt, a0);
  case 101: return ps_f100(rt, a0);
  case 107: return ps_f106(rt, a0);
  case 108: return ps_f107(rt, a0);
  case 110: return ps_f109(rt, a0);
  case 111: return ps_f110(rt, a0);
  case 113: return ps_f112(rt, a0);
  case 114: return ps_f113(rt, a0);
  case 116: return ps_f115(rt, a0);
  case 117: return ps_f116(rt, a0);
  case 124: return ps_f123(rt, a0);
  case 127: return ps_f126(rt, a0);
  case 133: return ps_f132(rt, a0);
  case 139: return ps_f138(rt, a0);
  case 140: return ps_f139(rt, a0);
  case 142: return ps_f141(rt, a0);
  case 146: return ps_f145(rt, a0);
  case 148: return ps_f147(rt, a0);
  case 151: return ps_f150(rt, a0);
  default: ps_indirect_call_fault(address, 1);
  }
}
uint64_t ps_call_indirect_3(Rt &rt, uint64_t address, uint64_t a0, uint64_t a1, uint64_t a2) {
  switch (address) {
  case 2: return ps_f1(rt, a0, a1, a2);
  case 3: return ps_f2(rt, a0, a1, a2);
  case 6: return ps_f5(rt, a0, a1, a2);
  case 8: return ps_f7(rt, a0, a1, a2);
  case 10: return ps_f9(rt, a0, a1, a2);
  case 11: return ps_f10(rt, a0, a1, a2);
  case 29: return ps_f28(rt, a0, a1, a2);
  case 44: return ps_f43(rt, a0, a1, a2);
  case 46: return ps_f45(rt, a0, a1, a2);
  case 51: return ps_f50(rt, a0, a1, a2);
  case 54: return ps_f53(rt, a0, a1, a2);
  case 63: return ps_f62(rt, a0, a1, a2);
  case 64: return ps_f63(rt, a0, a1, a2);
  case 65: return ps_f64(rt, a0, a1, a2);
  case 68: return ps_f67(rt, a0, a1, a2);
  case 78: return ps_f77(rt, a0, a1, a2);
  case 90: return ps_f89(rt, a0, a1, a2);
  case 98: return ps_f97(rt, a0, a1, a2);
  case 99: return ps_f98(rt, a0, a1, a2);
  case 106: return ps_f105(rt, a0, a1, a2);
  case 109: return ps_f108(rt, a0, a1, a2);
  case 112: return ps_f111(rt, a0, a1, a2);
  case 115: return ps_f114(rt, a0, a1, a2);
  case 119: return ps_f118(rt, a0, a1, a2);
  case 125: return ps_f124(rt, a0, a1, a2);
  case 126: return ps_f125(rt, a0, a1, a2);
  case 130: return ps_f129(rt, a0, a1, a2);
  case 134: return ps_f133(rt, a0, a1, a2);
  case 143: return ps_f142(rt, a0, a1, a2);
  default: ps_indirect_call_fault(address, 3);
  }
}

#define PS_L(index) ((psBase + UINT64_C(index)) * PsSlotBytes)

#define PS_COPY_FIELDS(dst, src, dstFirst, srcFirst, step, count) \
  ps_copy_fields(rt, PS_FRAME_ARGS, (dst), (src), (dstFirst), (srcFirst), (step), (count))

uint64_t ps_f0(Rt &rt) {
  uint64_t frame[349] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 349, (address))
#define PS_FRAME_ARGS frame, psBase, 349
  uint64_t v12, v144, v271, v346, v478, v605, v674, v679, v700, v721, v726, v728, v732, v734, v736, v764;
  uint64_t v825, v992, v1260, v1375, v1398, v1406, v1409, v1420, v1423, v1539, v1542, v1553, v1562, v1569, v1574, v1593;
  uint64_t v1609, v1613, v1616, v1629, v1631, v1639, v1641, v1646, v1648, v1653;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 349;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 349, frame};
  frame[0] = 4u;
  frame[5] = PS_L(1);
  frame[8] = 4u;
  frame[7] = PS_L(9);
  frame[14] = 0u;
  frame[15] = 0u;
  frame[16] = 4u;
  frame[21] = PS_L(17);
  frame[17] = 0u;
  frame[18] = 0u;
  v12 = ps_text_alloc(rt, 0u);
  frame[19] = v12;
  frame[20] = 0u;
  frame[22] = 1u;
  frame[23] = frame[21];
  frame[24] = frame[14];
  ps_f49(rt, frame[23], frame[24]);
  frame[22] = 0u;
  frame[25] = 4u;
  frame[30] = PS_L(26);
  frame[31] = frame[21];
  frame[32] = PS_L(26);
  PS_COPY_FIELDS(frame[32], frame[31], 0u, 0u, 16u, 5u);
  frame[15] = frame[30];
  if (frame[22] == 0) {
    goto L3;
  }
  frame[22] = 0u;
  frame[33] = frame[21];
  ps_f93(rt, frame[33]);
L3:;
  frame[13] = frame[15];
  frame[34] = PS_L(9);
  PS_COPY_FIELDS(frame[34], frame[13], 0u, 0u, 16u, 5u);
  frame[36] = 4u;
  frame[35] = PS_L(37);
  frame[42] = 1u;
  frame[43] = 0u;
  frame[44] = 4u;
  frame[49] = PS_L(45);
  frame[45] = 0u;
  frame[46] = 0u;
  v144 = ps_text_alloc(rt, 0u);
  frame[47] = v144;
  frame[48] = 0u;
  frame[50] = 1u;
  frame[51] = frame[49];
  frame[52] = frame[42];
  ps_f49(rt, frame[51], frame[52]);
  frame[50] = 0u;
  frame[53] = 4u;
  frame[58] = PS_L(54);
  frame[59] = frame[49];
  frame[60] = PS_L(54);
  PS_COPY_FIELDS(frame[60], frame[59], 0u, 0u, 16u, 5u);
  frame[43] = frame[58];
  if (frame[50] == 0) {
    goto L6;
  }
  frame[50] = 0u;
  frame[61] = frame[49];
  ps_f93(rt, frame[61]);
L6:;
  frame[41] = frame[43];
  frame[62] = PS_L(37);
  PS_COPY_FIELDS(frame[62], frame[41], 0u, 0u, 16u, 5u);
  frame[63] = 1u;
  frame[64] = 1u;
  v271 = ps_f43(rt, frame[7], frame[35], PS_L(66));
  frame[70] = v271;
  if (frame[64] == 0) {
    goto L8;
  }
  frame[64] = 0u;
  frame[71] = frame[35];
  ps_f93(rt, frame[71]);
L8:;
  if (frame[63] == 0) {
    goto L10;
  }
  frame[63] = 0u;
  frame[72] = frame[7];
  ps_f93(rt, frame[72]);
L10:;
  frame[6] = frame[70];
  frame[73] = PS_L(1);
  PS_COPY_FIELDS(frame[73], frame[6], 0u, 0u, 16u, 5u);
  frame[74] = 1u;
  frame[75] = 4u;
  frame[80] = PS_L(76);
  frame[83] = 4u;
  frame[82] = PS_L(84);
  frame[89] = 2u;
  frame[90] = 0u;
  frame[91] = 4u;
  frame[96] = PS_L(92);
  frame[92] = 0u;
  frame[93] = 0u;
  v346 = ps_text_alloc(rt, 0u);
  frame[94] = v346;
  frame[95] = 0u;
  frame[97] = 1u;
  frame[98] = frame[96];
  frame[99] = frame[89];
  ps_f49(rt, frame[98], frame[99]);
  frame[97] = 0u;
  frame[100] = 4u;
  frame[105] = PS_L(101);
  frame[106] = frame[96];
  frame[107] = PS_L(101);
  PS_COPY_FIELDS(frame[107], frame[106], 0u, 0u, 16u, 5u);
  frame[90] = frame[105];
  if (frame[97] == 0) {
    goto L13;
  }
  frame[97] = 0u;
  frame[108] = frame[96];
  ps_f93(rt, frame[108]);
L13:;
  frame[88] = frame[90];
  frame[109] = PS_L(84);
  PS_COPY_FIELDS(frame[109], frame[88], 0u, 0u, 16u, 5u);
  frame[111] = 4u;
  frame[110] = PS_L(112);
  frame[117] = 3u;
  frame[118] = 0u;
  frame[119] = 4u;
  frame[124] = PS_L(120);
  frame[120] = 0u;
  frame[121] = 0u;
  v478 = ps_text_alloc(rt, 0u);
  frame[122] = v478;
  frame[123] = 0u;
  frame[125] = 1u;
  frame[126] = frame[124];
  frame[127] = frame[117];
  ps_f49(rt, frame[126], frame[127]);
  frame[125] = 0u;
  frame[128] = 4u;
  frame[133] = PS_L(129);
  frame[134] = frame[124];
  frame[135] = PS_L(129);
  PS_COPY_FIELDS(frame[135], frame[134], 0u, 0u, 16u, 5u);
  frame[118] = frame[133];
  if (frame[125] == 0) {
    goto L16;
  }
  frame[125] = 0u;
  frame[136] = frame[124];
  ps_f93(rt, frame[136]);
L16:;
  frame[116] = frame[118];
  frame[137] = PS_L(112);
  PS_COPY_FIELDS(frame[137], frame[116], 0u, 0u, 16u, 5u);
  frame[138] = 1u;
  frame[139] = 1u;
  v605 = ps_f43(rt, frame[82], frame[110], PS_L(141));
  frame[145] = v605;
  if (frame[139] == 0) {
    goto L18;
  }
  frame[139] = 0u;
  frame[146] = frame[110];
  ps_f93(rt, frame[146]);
L18:;
  if (frame[138] == 0) {
    goto L20;
  }
  frame[138] = 0u;
  frame[147] = frame[82];
  ps_f93(rt, frame[147]);
L20:;
  frame[81] = frame[145];
  frame[148] = PS_L(76);
  PS_COPY_FIELDS(frame[148], frame[81], 0u, 0u, 16u, 5u);
  frame[149] = 1u;
  frame[150] = 25u;
  frame[176] = PS_L(151);
  frame[178] = frame[5];
  v674 = ps_f61(rt, frame[178], PS_L(180));
  frame[182] = v674;
  frame[177] = frame[182];
  frame[183] = 8080u;
  v679 = ps_f94(rt, frame[177], frame[183]);
  frame[151] = v679;
  frame[152] = 64u;
  frame[153] = 65536u;
  frame[154] = 500u;
  frame[155] = 5000u;
  frame[156] = 5000u;
  frame[184] = frame[80];
  frame[185] = 4u;
  frame[186] = 0u;
  frame[187] = frame[184];
  if (static_cast<uint64_t>(8u != *PS_R((frame[187] + 16u))) == 0) {
    goto L22;
  }
  frame[186] = 0u;
  goto L32;
L22:;
  frame[188] = 0u;
L23:;
  v700 = frame[188];
  frame[189] = frame[184];
  if (static_cast<uint64_t>(ps_s64(v700) < ps_s64(*PS_R((frame[189] + 16u)))) == 0) {
    goto L31;
  }
  frame[191] = frame[184];
  frame[190] = *PS_R((frame[191] + 48u));
  frame[192] = frame[188];
  v721 = ps_f66(rt, frame[190], frame[192]);
  frame[193] = frame[188];
  if (static_cast<uint64_t>(ps_s64(frame[193]) < ps_s64(0u)) == 0) {
    v728 = v721;
    goto L26;
  }
  v726 = v721;
  ps_emit("string index out of bounds\012", 27, 2);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(3u)));
L26:;
  if (static_cast<uint64_t>(ps_s64(frame[193]) >= ps_s64(8u)) == 0) {
    v734 = v728;
    goto L28;
  }
  v732 = v728;
  ps_emit("string index out of bounds\012", 27, 2);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(3u)));
L28:;
  {
    const uint64_t position = frame[193];
    const PsString &text = ps_string(ps_strings, PsStringCount, 4);
    if (position >= text.size) {
    ps_fault("string index out of bounds in IR");
  }
    v736 = static_cast<uint64_t>(static_cast<uint8_t>(text.data[position]));
  }
  if (static_cast<uint64_t>(v734 != v736) == 0) {
    goto L30;
  }
  frame[186] = 0u;
  goto L32;
L30:;
  frame[188] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[188] + 1u))));
  goto L23;
L31:;
  frame[186] = 1u;
L32:;
  frame[157] = frame[186];
  frame[158] = 1u;
  frame[159] = 16u;
  frame[160] = 0u;
  frame[161] = 1u;
  frame[162] = 1000u;
  frame[163] = 5000u;
  frame[164] = 0u;
  frame[165] = 0u;
  frame[166] = 1u;
  frame[167] = UINT64_C(0xffffffffffffffff);
  frame[168] = 0u;
  frame[169] = UINT64_C(0xffffffffffffffff);
  frame[170] = UINT64_C(0xffffffffffffffff);
  frame[194] = 4u;
  frame[195] = 0u;
  frame[196] = 0u;
  v764 = ps_text_alloc(rt, 0u);
  frame[197] = v764;
  frame[198] = 0u;
  frame[199] = PS_L(195);
  frame[200] = PS_L(172);
  PS_COPY_FIELDS(frame[200], frame[199], 0u, 0u, 16u, 5u);
  frame[201] = PS_L(172);
  frame[202] = 1u;
  frame[203] = 5u;
  frame[209] = PS_L(204);
  v825 = ps_f95(rt, PS_L(212));
  frame[217] = v825;
  frame[210] = frame[217];
  frame[218] = PS_L(204);
  PS_COPY_FIELDS(frame[218], frame[210], 0u, 0u, 16u, 6u);
  frame[219] = 1u;
  frame[219] = 0u;
  frame[221] = frame[209];
  frame[222] = 1u;
  frame[223] = 0u;
  frame[224] = 6u;
  frame[231] = PS_L(225);
  frame[233] = 6u;
  frame[240] = frame[221];
  frame[241] = PS_L(235);
  PS_COPY_FIELDS(frame[241], frame[240], 0u, 0u, 16u, 6u);
  frame[242] = PS_L(235);
  frame[243] = (frame[242] + 16u);
  frame[244] = (frame[240] + 16u);
  frame[245] = *PS_R((frame[244] + 16u));
  frame[248] = *PS_R((frame[244] + 48u));
  frame[246] = (frame[245] + static_cast<uint64_t>(frame[245] == 0u));
  v992 = ps_heap_alloc(rt, (frame[246] * 12u));
  frame[249] = v992;
  frame[251] = 1u;
  *PS_R((frame[243] + 32u)) = frame[246];
  *PS_R((frame[243] + 48u)) = frame[249];
  *PS_R((frame[243] + 64u)) = frame[251];
  frame[247] = (frame[245] * 12u);
  frame[250] = 0u;
L33:;
  if (static_cast<uint64_t>(ps_s64(frame[250]) < ps_s64(frame[247])) == 0) {
    goto L35;
  }
  *PS_R((frame[249] + (frame[250] * 16u))) = *PS_R((frame[248] + (frame[250] * 16u)));
  frame[250] = (frame[250] + 1u);
  goto L33;
L35:;
  frame[250] = 0u;
L36:;
  if (static_cast<uint64_t>(ps_s64(frame[250]) < ps_s64(frame[245])) == 0) {
    goto L38;
  }
  frame[252] = (frame[249] + (frame[250] * 192u));
  frame[253] = (frame[248] + (frame[250] * 192u));
  frame[254] = (frame[252] + 112u);
  frame[255] = (frame[253] + 112u);
  frame[256] = frame[254];
  frame[257] = frame[255];
  ps_f96(rt, frame[256], frame[257]);
  frame[250] = (frame[250] + 1u);
  goto L36;
L38:;
  frame[258] = PS_L(235);
  frame[232] = PS_L(234);
  frame[259] = PS_L(225);
  PS_COPY_FIELDS(frame[259], frame[232], 0u, 0u, 16u, 7u);
  frame[223] = frame[231];
  if (frame[222] == 0) {
    goto L49;
  }
  frame[222] = 0u;
  frame[260] = (frame[221] + 16u);
  if (*PS_R((frame[260] + 64u)) == 0) {
    goto L49;
  }
  frame[261] = *PS_R((frame[260] + 48u));
  if (static_cast<uint64_t>(frame[261] != 0u) == 0) {
    goto L48;
  }
  frame[262] = *PS_R((frame[260] + 16u));
  frame[263] = 0u;
L43:;
  if (static_cast<uint64_t>(ps_s64(frame[263]) < ps_s64(frame[262])) == 0) {
    goto L47;
  }
  frame[264] = (frame[261] + (frame[263] * 192u));
  frame[265] = (frame[264] + 112u);
  frame[266] = frame[265];
  frame[267] = frame[266];
  if (static_cast<uint64_t>(*PS_R((frame[267] + 48u)) != 0u) == 0) {
    goto L46;
  }
  frame[269] = frame[266];
  frame[268] = *PS_R((frame[269] + 48u));
  frame[271] = frame[266];
  frame[270] = *PS_R((frame[271] + 64u));
  ps_call_indirect_1(rt, frame[268], frame[270]);
L46:;
  frame[263] = (frame[263] + 1u);
  goto L43;
L47:;
  ps_heap_free(rt, frame[261]);
L48:;
  *PS_R((frame[260] + 64u)) = 0u;
  *PS_R((frame[260] + 48u)) = 0u;
L49:;
  frame[220] = frame[223];
  frame[272] = frame[176];
  frame[273] = 1u;
  frame[274] = 0u;
  frame[275] = 0u;
  frame[276] = PS_L(276);
  frame[278] = 0u;
  frame[279] = 0u;
  frame[280] = PS_L(280);
  frame[282] = 0u;
  frame[281] = PS_L(283);
  frame[283] = PS_L(280);
  *PS_R(frame[283]) = *PS_R(frame[281]);
  frame[278] = frame[280];
  frame[277] = frame[278];
  frame[284] = PS_L(276);
  *PS_R(frame[284]) = *PS_R(frame[277]);
  frame[285] = frame[220];
  frame[286] = frame[272];
  frame[287] = frame[276];
  v1260 = ps_f97(rt, frame[285], frame[286], frame[287]);
  frame[274] = v1260;
  if (frame[273] == 0) {
    goto L61;
  }
  frame[273] = 0u;
  frame[288] = (frame[220] + 16u);
  frame[289] = (frame[288] + 16u);
  if (*PS_R((frame[289] + 64u)) == 0) {
    goto L61;
  }
  frame[290] = *PS_R((frame[289] + 48u));
  if (static_cast<uint64_t>(frame[290] != 0u) == 0) {
    goto L60;
  }
  frame[291] = *PS_R((frame[289] + 16u));
  frame[292] = 0u;
L55:;
  if (static_cast<uint64_t>(ps_s64(frame[292]) < ps_s64(frame[291])) == 0) {
    goto L59;
  }
  frame[293] = (frame[290] + (frame[292] * 192u));
  frame[294] = (frame[293] + 112u);
  frame[295] = frame[294];
  frame[296] = frame[295];
  if (static_cast<uint64_t>(*PS_R((frame[296] + 48u)) != 0u) == 0) {
    goto L58;
  }
  frame[298] = frame[295];
  frame[297] = *PS_R((frame[298] + 48u));
  frame[300] = frame[295];
  frame[299] = *PS_R((frame[300] + 64u));
  ps_call_indirect_1(rt, frame[297], frame[299]);
L58:;
  frame[292] = (frame[292] + 1u);
  goto L55;
L59:;
  ps_heap_free(rt, frame[290]);
L60:;
  *PS_R((frame[289] + 64u)) = 0u;
  *PS_R((frame[289] + 48u)) = 0u;
L61:;
  frame[301] = frame[274];
  frame[302] = frame[301];
  if (static_cast<uint64_t>(frame[302] == 0u) == 0) {
    goto L63;
  }
  v1539 = 0u;
  if (frame[219] == 0) {
    v1629 = 0u;
    goto L107;
  }
  v1542 = 0u;
  frame[219] = 0u;
  frame[333] = (frame[209] + 16u);
  if (*PS_R((frame[333] + 64u)) == 0) {
    v1629 = v1542;
    goto L107;
  }
  v1553 = v1542;
  frame[334] = *PS_R((frame[333] + 48u));
  if (static_cast<uint64_t>(frame[334] != 0u) == 0) {
    v1616 = v1553;
    goto L106;
  }
  v1562 = v1553;
  frame[335] = *PS_R((frame[333] + 16u));
  frame[336] = 0u;
  v1569 = v1562;
L101:;
  if (static_cast<uint64_t>(ps_s64(frame[336]) < ps_s64(frame[335])) == 0) {
    v1613 = v1569;
    goto L105;
  }
  v1574 = v1569;
  frame[337] = (frame[334] + (frame[336] * 192u));
  frame[338] = (frame[337] + 112u);
  frame[339] = frame[338];
  frame[340] = frame[339];
  if (static_cast<uint64_t>(*PS_R((frame[340] + 48u)) != 0u) == 0) {
    v1609 = v1574;
    goto L104;
  }
  v1593 = v1574;
  frame[342] = frame[339];
  frame[341] = *PS_R((frame[342] + 48u));
  frame[344] = frame[339];
  frame[343] = *PS_R((frame[344] + 64u));
  ps_call_indirect_1(rt, frame[341], frame[343]);
  v1609 = v1593;
L104:;
  frame[336] = (frame[336] + 1u);
  v1569 = v1609;
  goto L101;
L105:;
  ps_heap_free(rt, frame[334]);
  v1616 = v1613;
L106:;
  *PS_R((frame[333] + 64u)) = 0u;
  *PS_R((frame[333] + 48u)) = 0u;
  v1629 = v1616;
L107:;
  if (frame[202] == 0) {
    v1639 = v1629;
    goto L109;
  }
  v1631 = v1629;
  frame[202] = 0u;
  frame[345] = (frame[176] + 336u);
  frame[346] = frame[345];
  ps_f93(rt, frame[346]);
  v1639 = v1631;
L109:;
  if (frame[149] == 0) {
    v1646 = v1639;
    goto L111;
  }
  v1641 = v1639;
  frame[149] = 0u;
  frame[347] = frame[80];
  ps_f93(rt, frame[347]);
  v1646 = v1641;
L111:;
  if (frame[74] == 0) {
    v1653 = v1646;
    goto L113;
  }
  v1648 = v1646;
  frame[74] = 0u;
  frame[348] = frame[5];
  ps_f93(rt, frame[348]);
  v1653 = v1648;
L113:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v1653)));
L63:;
  frame[304] = 1u;
  frame[305] = frame[302];
  frame[303] = PS_L(305);
  frame[306] = frame[303];
  frame[307] = 0u;
  frame[308] = frame[306];
  if (static_cast<uint64_t>(*PS_R((frame[308] + 16u)) == UINT64_C(0xffffffffffffff9b)) != 0) {
    goto L66;
  }
  frame[309] = frame[306];
  v1375 = static_cast<uint64_t>(*PS_R((frame[309] + 16u)) == UINT64_C(0xffffffffffffff8f));
  if (v1375 == 0) {
    goto L67;
  }
L66:;
  frame[307] = 6u;
  goto L80;
L67:;
  frame[310] = frame[306];
  if (static_cast<uint64_t>(*PS_R((frame[310] + 16u)) == UINT64_C(0xffffffffffffff6c)) != 0) {
    goto L70;
  }
  frame[311] = frame[306];
  v1398 = static_cast<uint64_t>(*PS_R((frame[311] + 16u)) == UINT64_C(0xffffffffffffff3a));
  if (v1398 == 0) {
    goto L71;
  }
L70:;
  frame[307] = 7u;
  goto L80;
L71:;
  frame[312] = frame[306];
  v1406 = *PS_R((frame[312] + 16u));
  frame[313] = 0u;
  frame[313] = UINT64_C(0xfffffffffffffffa);
  v1409 = v1406;
  if (static_cast<uint64_t>(v1409 == frame[313]) == 0) {
    goto L74;
  }
  frame[307] = 8u;
  goto L80;
L74:;
  frame[314] = frame[306];
  v1420 = *PS_R((frame[314] + 16u));
  frame[315] = 0u;
  frame[315] = UINT64_C(0xfffffffffffffff9);
  v1423 = v1420;
  if (static_cast<uint64_t>(v1423 == frame[315]) == 0) {
    goto L77;
  }
  frame[307] = 9u;
  goto L80;
L77:;
  frame[316] = frame[306];
  if (static_cast<uint64_t>(*PS_R((frame[316] + 16u)) == UINT64_C(0xffffffffffffff9a)) == 0) {
    goto L79;
  }
  frame[307] = 10u;
  goto L80;
L79:;
  frame[307] = 11u;
L80:;
  {
    const PsString &text = ps_string(ps_strings, PsStringCount, frame[307]);
    ps_emit(text.data, text.size, 3);
  }
  if (frame[219] == 0) {
    goto L90;
  }
  frame[219] = 0u;
  frame[317] = (frame[209] + 16u);
  if (*PS_R((frame[317] + 64u)) == 0) {
    goto L90;
  }
  frame[318] = *PS_R((frame[317] + 48u));
  if (static_cast<uint64_t>(frame[318] != 0u) == 0) {
    goto L89;
  }
  frame[319] = *PS_R((frame[317] + 16u));
  frame[320] = 0u;
L84:;
  if (static_cast<uint64_t>(ps_s64(frame[320]) < ps_s64(frame[319])) == 0) {
    goto L88;
  }
  frame[321] = (frame[318] + (frame[320] * 192u));
  frame[322] = (frame[321] + 112u);
  frame[323] = frame[322];
  frame[324] = frame[323];
  if (static_cast<uint64_t>(*PS_R((frame[324] + 48u)) != 0u) == 0) {
    goto L87;
  }
  frame[326] = frame[323];
  frame[325] = *PS_R((frame[326] + 48u));
  frame[328] = frame[323];
  frame[327] = *PS_R((frame[328] + 64u));
  ps_call_indirect_1(rt, frame[325], frame[327]);
L87:;
  frame[320] = (frame[320] + 1u);
  goto L84;
L88:;
  ps_heap_free(rt, frame[318]);
L89:;
  *PS_R((frame[317] + 64u)) = 0u;
  *PS_R((frame[317] + 48u)) = 0u;
L90:;
  if (frame[202] == 0) {
    goto L92;
  }
  frame[202] = 0u;
  frame[329] = (frame[176] + 336u);
  frame[330] = frame[329];
  ps_f93(rt, frame[330]);
L92:;
  if (frame[149] == 0) {
    goto L94;
  }
  frame[149] = 0u;
  frame[331] = frame[80];
  ps_f93(rt, frame[331]);
L94:;
  if (frame[74] == 0) {
    goto L96;
  }
  frame[74] = 0u;
  frame[332] = frame[5];
  ps_f93(rt, frame[332]);
L96:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[302])));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /main");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f1(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[144] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 144, (address))
#define PS_FRAME_ARGS frame, psBase, 144
  uint64_t v10, v42, v49, v53, v59, v122, v126, v133, v169, v174, v184, v243, v253, v258, v318, v380;
  uint64_t v446, v481, v518;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 144;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 144, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 2u;
  frame[6] = PS_L(4);
  frame[9] = 0u;
  frame[9] = 12u;
  frame[8] = frame[9];
  v10 = ps_f88(rt, frame[8], PS_L(11));
  frame[13] = v10;
  frame[7] = frame[13];
  frame[14] = PS_L(4);
  PS_COPY_FIELDS(frame[14], frame[7], 0u, 0u, 16u, 3u);
  frame[15] = frame[0];
  v42 = ps_f71(rt, frame[15]);
  if (static_cast<uint64_t>(v42 != 0u) != 0) {
    goto L4;
  }
  frame[16] = frame[1];
  frame[17] = frame[6];
  v49 = ps_f83(rt, frame[16], frame[17]);
  v53 = static_cast<uint64_t>(v49 == 0u);
  if (v53 == 0) {
    goto L5;
  }
L4:;
  frame[19] = 4u;
  frame[20] = 0u;
  frame[21] = 0u;
  v59 = ps_text_alloc(rt, 0u);
  frame[22] = v59;
  frame[23] = 0u;
  frame[18] = PS_L(20);
  PS_COPY_FIELDS(frame[2], frame[18], 0u, 0u, 16u, 5u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L5:;
  frame[24] = 2u;
  frame[27] = PS_L(25);
  frame[29] = frame[1];
  frame[31] = frame[6];
  v122 = ps_f70(rt, frame[31]);
  frame[30] = v122;
  frame[33] = frame[1];
  v126 = ps_f70(rt, frame[33]);
  frame[32] = v126;
  v133 = ps_f80(rt, frame[29], frame[30], frame[32], PS_L(35));
  frame[37] = v133;
  frame[28] = frame[37];
  frame[38] = PS_L(25);
  PS_COPY_FIELDS(frame[38], frame[28], 0u, 0u, 16u, 3u);
  frame[39] = 4u;
  frame[44] = PS_L(40);
  frame[40] = 0u;
  frame[41] = 0u;
  v169 = ps_text_alloc(rt, 0u);
  frame[42] = v169;
  frame[43] = 0u;
  frame[45] = 1u;
  frame[46] = frame[27];
  v174 = ps_f3(rt, frame[46]);
  if (static_cast<uint64_t>(v174 == 0u) != 0) {
    goto L10;
  }
  frame[48] = 4u;
  frame[47] = PS_L(49);
  frame[54] = frame[0];
  frame[55] = frame[27];
  v184 = ps_f2(rt, frame[54], frame[55], PS_L(57));
  frame[61] = v184;
  frame[53] = frame[61];
  frame[62] = PS_L(49);
  PS_COPY_FIELDS(frame[62], frame[53], 0u, 0u, 16u, 5u);
  frame[63] = frame[44];
  frame[64] = 4096u;
  frame[65] = 1u;
  v243 = ps_f45(rt, frame[47], frame[63], frame[64]);
  frame[66] = v243;
  if (frame[65] == 0) {
    goto L8;
  }
  frame[65] = 0u;
  frame[67] = frame[47];
  ps_f93(rt, frame[67]);
L8:;
  v253 = static_cast<uint64_t>(frame[66] != 0u);
  if (v253 == 0) {
    goto L11;
  }
L10:;
  frame[69] = 404u;
  v258 = ps_f35(rt, frame[69], PS_L(71));
  frame[75] = v258;
  frame[68] = frame[75];
  PS_COPY_FIELDS(frame[2], frame[68], 0u, 0u, 16u, 5u);
  frame[76] = frame[2];
  goto L14;
L11:;
  frame[77] = 12u;
  frame[90] = PS_L(78);
  frame[78] = 200u;
  frame[91] = 4u;
  frame[92] = 0u;
  frame[93] = 0u;
  v318 = ps_text_alloc(rt, 0u);
  frame[94] = v318;
  frame[95] = 0u;
  frame[96] = PS_L(92);
  frame[97] = PS_L(80);
  PS_COPY_FIELDS(frame[97], frame[96], 0u, 0u, 16u, 5u);
  frame[98] = PS_L(80);
  frame[99] = 4u;
  frame[100] = 0u;
  frame[101] = 0u;
  v380 = ps_text_alloc(rt, 0u);
  frame[102] = v380;
  frame[103] = 0u;
  frame[104] = PS_L(100);
  frame[105] = PS_L(85);
  PS_COPY_FIELDS(frame[105], frame[104], 0u, 0u, 16u, 5u);
  frame[106] = PS_L(85);
  frame[89] = 0u;
  frame[107] = 1u;
  frame[108] = frame[90];
  frame[110] = 2u;
  frame[109] = PS_L(111);
  frame[114] = frame[44];
  v446 = ps_f61(rt, frame[114], PS_L(116));
  frame[118] = v446;
  frame[113] = frame[118];
  frame[119] = PS_L(111);
  PS_COPY_FIELDS(frame[119], frame[113], 0u, 0u, 16u, 3u);
  frame[121] = 2u;
  frame[120] = PS_L(122);
  frame[125] = 13u;
  v481 = ps_f88(rt, frame[125], PS_L(127));
  frame[129] = v481;
  frame[124] = frame[129];
  frame[130] = PS_L(122);
  PS_COPY_FIELDS(frame[130], frame[124], 0u, 0u, 16u, 3u);
  ps_f98(rt, frame[108], frame[109], frame[120]);
  frame[132] = frame[90];
  v518 = ps_f11(rt, frame[132], PS_L(134));
  frame[138] = v518;
  frame[131] = frame[138];
  PS_COPY_FIELDS(frame[2], frame[131], 0u, 0u, 16u, 5u);
  frame[76] = frame[2];
  if (frame[107] == 0) {
    goto L14;
  }
  frame[107] = 0u;
  frame[139] = (frame[90] + 112u);
  frame[140] = frame[139];
  ps_f93(rt, frame[140]);
  frame[141] = (frame[90] + 32u);
  frame[142] = frame[141];
  ps_f93(rt, frame[142]);
L14:;
  if (frame[45] == 0) {
    goto L16;
  }
  frame[45] = 0u;
  frame[143] = frame[44];
  ps_f93(rt, frame[143]);
L16:;
  {
    const uint64_t psResult = frame[76];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/acme/challenge_answer");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f2(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[24] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 24, (address))
#define PS_FRAME_ARGS frame, psBase, 24
  uint64_t v9, v21, v42, v101, v103, v108;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 24;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 24, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 4u;
  frame[8] = PS_L(4);
  frame[4] = 0u;
  frame[5] = 0u;
  v9 = ps_text_alloc(rt, 0u);
  frame[6] = v9;
  frame[7] = 0u;
  frame[9] = 1u;
  frame[10] = frame[8];
  frame[12] = frame[0];
  frame[11] = *PS_R((frame[12] + 16u));
  frame[14] = frame[0];
  v21 = ps_f70(rt, frame[14]);
  frame[13] = v21;
  ps_f50(rt, frame[10], frame[11], frame[13]);
  frame[15] = frame[8];
  frame[16] = 14u;
  ps_f49(rt, frame[15], frame[16]);
  frame[17] = frame[8];
  frame[19] = frame[1];
  frame[18] = *PS_R((frame[19] + 16u));
  frame[21] = frame[1];
  v42 = ps_f70(rt, frame[21]);
  frame[20] = v42;
  ps_f50(rt, frame[17], frame[18], frame[20]);
  frame[9] = 0u;
  frame[22] = frame[8];
  PS_COPY_FIELDS(frame[2], frame[22], 0u, 0u, 16u, 5u);
  v101 = frame[2];
  if (frame[9] == 0) {
    v108 = v101;
    goto L2;
  }
  v103 = v101;
  frame[9] = 0u;
  frame[23] = frame[8];
  ps_f93(rt, frame[23]);
  v108 = v103;
L2:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return v108;
  ps_fault("missing return in IR function /std/acme/challenge_file");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f3(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0;
  uint64_t v3, v8, v12, v15, v18, v24, v37, v54, v59, v75, v80, v88, v96;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 9;
  l0 = a0;
  v3 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v3) < ps_s64(1u)) != 0) {
    goto L3;
  }
  v8 = ps_f70(rt, l0);
  v12 = static_cast<uint64_t>(ps_s64(v8) > ps_s64(128u));
  if (v12 == 0) {
    goto L4;
  }
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L4:;
  l3 = 0u;
L5:;
  v15 = l3;
  v18 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v15) < ps_s64(v18)) == 0) {
    goto L30;
  }
  v24 = ps_f69(rt, l0, l3);
  l7 = v24;
  if (static_cast<uint64_t>(l7 >= 48u) == 0) {
    goto L8;
  }
  v37 = static_cast<uint64_t>(l7 <= 57u);
  goto L9;
L8:;
  v37 = 0u;
L9:;
  if (static_cast<uint64_t>(v37 != 0u) == 0) {
    goto L11;
  }
  v59 = 1u;
  goto L15;
L11:;
  if (static_cast<uint64_t>(l7 >= 65u) == 0) {
    goto L13;
  }
  v54 = static_cast<uint64_t>(l7 <= 90u);
  goto L14;
L13:;
  v54 = 0u;
L14:;
  v59 = static_cast<uint64_t>(v54 != 0u);
L15:;
  if (static_cast<uint64_t>(v59 != 0u) == 0) {
    goto L17;
  }
  v80 = 1u;
  goto L21;
L17:;
  if (static_cast<uint64_t>(l7 >= 97u) == 0) {
    goto L19;
  }
  v75 = static_cast<uint64_t>(l7 <= 122u);
  goto L20;
L19:;
  v75 = 0u;
L20:;
  v80 = static_cast<uint64_t>(v75 != 0u);
L21:;
  if (static_cast<uint64_t>(v80 != 0u) == 0) {
    goto L23;
  }
  v88 = 1u;
  goto L24;
L23:;
  v88 = static_cast<uint64_t>(l7 == 45u);
L24:;
  if (static_cast<uint64_t>(v88 != 0u) == 0) {
    goto L26;
  }
  v96 = 1u;
  goto L27;
L26:;
  v96 = static_cast<uint64_t>(l7 == 95u);
L27:;
  l8 = v96;
  if (static_cast<uint64_t>(l8 == 0u) == 0) {
    goto L29;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L29:;
  l3 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l3 + 1u))));
  goto L5;
L30:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/acme/challenge_token_valid");
}

uint64_t ps_f4(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[30] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 30, (address))
#define PS_FRAME_ARGS frame, psBase, 30
  uint64_t v6, v18, v53, v87;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 30;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 30, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = 0u;
  frame[3] = frame[0];
  v6 = ps_f6(rt, frame[3]);
  frame[4] = v6;
L1:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(frame[4])) == 0) {
    goto L5;
  }
  frame[5] = 2u;
  frame[8] = PS_L(6);
  frame[10] = frame[0];
  frame[11] = frame[2];
  v18 = ps_f7(rt, frame[10], frame[11], PS_L(13));
  frame[15] = v18;
  frame[9] = frame[15];
  frame[16] = PS_L(6);
  PS_COPY_FIELDS(frame[16], frame[9], 0u, 0u, 16u, 3u);
  frame[17] = 2u;
  frame[20] = PS_L(18);
  frame[22] = frame[8];
  v53 = ps_f15(rt, frame[22], PS_L(24));
  frame[26] = v53;
  frame[21] = frame[26];
  frame[27] = PS_L(18);
  PS_COPY_FIELDS(frame[27], frame[21], 0u, 0u, 16u, 3u);
  frame[28] = frame[20];
  frame[29] = frame[1];
  v87 = ps_f74(rt, frame[28], frame[29]);
  if (v87 == 0) {
    goto L4;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
L4:;
  frame[2] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[2] + 1u))));
  goto L1;
L5:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
  ps_fault("missing return in IR function /std/http/Request/hasHeader");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f5(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[41] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 41, (address))
#define PS_FRAME_ARGS frame, psBase, 41
  uint64_t v6, v17, v52, v86, v90, v128;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 41;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 41, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 0u;
  frame[4] = frame[0];
  v6 = ps_f6(rt, frame[4]);
  frame[5] = v6;
L1:;
  if (static_cast<uint64_t>(ps_s64(frame[3]) < ps_s64(frame[5])) == 0) {
    goto L5;
  }
  frame[6] = 2u;
  frame[9] = PS_L(7);
  frame[11] = frame[0];
  frame[12] = frame[3];
  v17 = ps_f7(rt, frame[11], frame[12], PS_L(14));
  frame[16] = v17;
  frame[10] = frame[16];
  frame[17] = PS_L(7);
  PS_COPY_FIELDS(frame[17], frame[10], 0u, 0u, 16u, 3u);
  frame[18] = 2u;
  frame[21] = PS_L(19);
  frame[23] = frame[9];
  v52 = ps_f15(rt, frame[23], PS_L(25));
  frame[27] = v52;
  frame[22] = frame[27];
  frame[28] = PS_L(19);
  PS_COPY_FIELDS(frame[28], frame[22], 0u, 0u, 16u, 3u);
  frame[29] = frame[21];
  frame[30] = frame[1];
  v86 = ps_f74(rt, frame[29], frame[30]);
  if (v86 == 0) {
    goto L4;
  }
  frame[32] = frame[9];
  v90 = ps_f16(rt, frame[32], PS_L(34));
  frame[36] = v90;
  frame[31] = frame[36];
  PS_COPY_FIELDS(frame[2], frame[31], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L4:;
  frame[3] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[3] + 1u))));
  goto L1;
L5:;
  frame[38] = 2u;
  v128 = ps_text_alloc(rt, 0u);
  frame[39] = v128;
  frame[40] = 0u;
  frame[37] = PS_L(39);
  PS_COPY_FIELDS(frame[2], frame[37], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/Request/header");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f6(Rt &rt, uint64_t a0) {
  uint64_t frame[16] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 16, (address))
#define PS_FRAME_ARGS frame, psBase, 16
  uint64_t v6, v17, v49;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 16;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 16, frame};
  frame[0] = a0;
  frame[2] = frame[0];
  frame[1] = (frame[2] + 256u);
  v6 = ps_f71(rt, frame[1]);
  if (v6 == 0) {
    goto L2;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[4] = frame[0];
  frame[3] = (frame[4] + 256u);
  frame[6] = 2u;
  frame[5] = PS_L(7);
  frame[10] = 15u;
  v17 = ps_f88(rt, frame[10], PS_L(12));
  frame[14] = v17;
  frame[9] = frame[14];
  frame[15] = PS_L(7);
  PS_COPY_FIELDS(frame[15], frame[9], 0u, 0u, 16u, 3u);
  v49 = ps_f81(rt, frame[3], frame[5]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v49)));
  ps_fault("missing return in IR function /std/http/Request/headerCount");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f7(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[22] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 22, (address))
#define PS_FRAME_ARGS frame, psBase, 22
  uint64_t v12, v48;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 22;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 22, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[5] = frame[0];
  frame[4] = (frame[5] + 256u);
  frame[7] = 2u;
  frame[6] = PS_L(8);
  frame[11] = 15u;
  v12 = ps_f88(rt, frame[11], PS_L(13));
  frame[15] = v12;
  frame[10] = frame[15];
  frame[16] = PS_L(8);
  PS_COPY_FIELDS(frame[16], frame[10], 0u, 0u, 16u, 3u);
  frame[17] = frame[1];
  v48 = ps_f82(rt, frame[4], frame[6], frame[17], PS_L(19));
  frame[21] = v48;
  frame[3] = frame[21];
  PS_COPY_FIELDS(frame[2], frame[3], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/Request/headerLine");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f8(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0;
  uint64_t v3, v5, v10, v17;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 8;
  l1 = a1;
  l0 = a0;
  l2 = 0u;
L1:;
  v3 = l2;
  v5 = ps_f70(rt, l1);
  if (static_cast<uint64_t>(ps_s64(v3) < ps_s64(v5)) == 0) {
    goto L7;
  }
  v10 = ps_f69(rt, l1, l2);
  l6 = v10;
  if (static_cast<uint64_t>(l6 != 13u) == 0) {
    goto L6;
  }
  v17 = static_cast<uint64_t>(l6 != 10u);
  if (v17 == 0) {
    goto L6;
  }
  l7 = (l0 + 112u);
  ps_f59(rt, l7, l6);
L6:;
  l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + 1u))));
  goto L1;
L7:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Response/appendHeaderText");
}

uint64_t ps_f9(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 13;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  ps_f8(rt, l0, l1);
  l5 = (l0 + 112u);
  l7 = 16u;
  ps_f49(rt, l5, l7);
  ps_f8(rt, l0, l2);
  l10 = (l0 + 112u);
  l12 = 15u;
  ps_f49(rt, l10, l12);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Response/header");
}

uint64_t ps_f10(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[21] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 21, (address))
#define PS_FRAME_ARGS frame, psBase, 21
  uint64_t v25;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 21;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 21, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = frame[0];
  frame[4] = (frame[3] + 16u);
  frame[5] = frame[1];
  *PS_R(frame[4]) = frame[5];
  frame[7] = frame[0];
  frame[6] = (frame[7] + 32u);
  ps_f54(rt, frame[6]);
  frame[8] = frame[0];
  frame[10] = 2u;
  frame[9] = PS_L(11);
  frame[14] = 17u;
  v25 = ps_f88(rt, frame[14], PS_L(16));
  frame[18] = v25;
  frame[13] = frame[18];
  frame[19] = PS_L(11);
  PS_COPY_FIELDS(frame[19], frame[13], 0u, 0u, 16u, 3u);
  frame[20] = frame[2];
  ps_f9(rt, frame[8], frame[9], frame[20]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Response/redirect__ov3");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f11(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[23] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 23, (address))
#define PS_FRAME_ARGS frame, psBase, 23
  uint64_t v16;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 23;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 23, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = frame[0];
  frame[4] = 0u;
  frame[5] = 0u;
  frame[6] = 4u;
  frame[11] = PS_L(7);
  frame[13] = frame[3];
  frame[14] = frame[4];
  frame[15] = 1u;
  v16 = ps_f12(rt, frame[13], frame[14], frame[15], PS_L(17));
  frame[21] = v16;
  frame[12] = frame[21];
  frame[22] = PS_L(7);
  PS_COPY_FIELDS(frame[22], frame[12], 0u, 0u, 16u, 5u);
  frame[5] = frame[11];
  frame[2] = frame[5];
  PS_COPY_FIELDS(frame[1], frame[2], 0u, 0u, 16u, 5u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/Response/serialize");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f12(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[45] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 45, (address))
#define PS_FRAME_ARGS frame, psBase, 45
  uint64_t v10, v37, v49, v64, v92, v108, v167, v169, v174;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 45;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 45, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = 4u;
  frame[9] = PS_L(5);
  frame[5] = 0u;
  frame[6] = 0u;
  v10 = ps_text_alloc(rt, 0u);
  frame[7] = v10;
  frame[8] = 0u;
  frame[10] = 1u;
  frame[11] = frame[9];
  frame[13] = frame[0];
  frame[12] = *PS_R((frame[13] + 16u));
  ps_f14(rt, frame[11], frame[12]);
  frame[14] = frame[9];
  frame[16] = frame[0];
  frame[17] = (frame[16] + 112u);
  frame[15] = *PS_R((frame[17] + 48u));
  frame[20] = frame[0];
  frame[19] = (frame[20] + 112u);
  v37 = ps_f55(rt, frame[19]);
  frame[18] = v37;
  ps_f50(rt, frame[14], frame[15], frame[18]);
  frame[22] = frame[0];
  frame[21] = *PS_R((frame[22] + 16u));
  v49 = ps_f99(rt, frame[21]);
  frame[23] = v49;
  if (static_cast<uint64_t>(frame[23] == 0u) == 0) {
    goto L2;
  }
  frame[24] = frame[9];
  frame[25] = 18u;
  ps_f49(rt, frame[24], frame[25]);
  frame[26] = frame[9];
  frame[29] = frame[0];
  frame[28] = (frame[29] + 32u);
  v64 = ps_f55(rt, frame[28]);
  frame[27] = v64;
  ps_f52(rt, frame[26], frame[27]);
  frame[30] = frame[9];
  frame[31] = 15u;
  ps_f49(rt, frame[30], frame[31]);
L2:;
  if (frame[1] == 0) {
    goto L4;
  }
  frame[32] = frame[9];
  frame[33] = 19u;
  ps_f49(rt, frame[32], frame[33]);
  goto L5;
L4:;
  frame[34] = frame[9];
  frame[35] = 20u;
  ps_f49(rt, frame[34], frame[35]);
L5:;
  if (static_cast<uint64_t>(frame[23] == 0u) == 0) {
    goto L9;
  }
  v92 = static_cast<uint64_t>(frame[2] != 0u);
  if (v92 == 0) {
    goto L9;
  }
  frame[36] = frame[9];
  frame[38] = frame[0];
  frame[39] = (frame[38] + 32u);
  frame[37] = *PS_R((frame[39] + 48u));
  frame[42] = frame[0];
  frame[41] = (frame[42] + 32u);
  v108 = ps_f55(rt, frame[41]);
  frame[40] = v108;
  ps_f50(rt, frame[36], frame[37], frame[40]);
L9:;
  frame[10] = 0u;
  frame[43] = frame[9];
  PS_COPY_FIELDS(frame[3], frame[43], 0u, 0u, 16u, 5u);
  v167 = frame[3];
  if (frame[10] == 0) {
    v174 = v167;
    goto L11;
  }
  v169 = v167;
  frame[10] = 0u;
  frame[44] = frame[9];
  ps_f93(rt, frame[44]);
  v174 = v169;
L11:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return v174;
  ps_fault("missing return in IR function /std/http/Response/serializeReply");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f13(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[118] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 118, (address))
#define PS_FRAME_ARGS frame, psBase, 118
  uint64_t v211, v220, v231, v244, v264, v278, v308, v317, v328, v341, v360, v390, v499, v508, v519, v532;
  uint64_t v552, v566, v596, v605, v616, v629, v648;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 118;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 118, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = 26u;
  frame[31] = PS_L(5);
  frame[32] = frame[2];
  frame[33] = PS_L(5);
  frame[34] = frame[33];
  frame[35] = frame[32];
  frame[36] = (frame[33] + 384u);
L1:;
  if (static_cast<uint64_t>(frame[34] != frame[36]) == 0) {
    goto L3;
  }
  PS_COPY_FIELDS(frame[34], frame[35], 0u, 0u, 16u, 8u);
  frame[34] = (frame[34] + 128u);
  frame[35] = (frame[35] + 128u);
  goto L1;
L3:;
  PS_COPY_FIELDS(frame[34], frame[35], 0u, 0u, 16u, 3u);
  frame[37] = frame[31];
  frame[38] = (frame[37] + 352u);
  frame[41] = 4u;
  frame[40] = PS_L(42);
  frame[47] = frame[0];
  frame[46] = (frame[47] + 16u);
  frame[48] = PS_L(42);
  PS_COPY_FIELDS(frame[48], frame[46], 0u, 0u, 16u, 5u);
  frame[49] = frame[1];
  frame[50] = 0u;
  frame[51] = frame[40];
  frame[52] = frame[49];
  frame[53] = frame[51];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[53] + 16u))) < ps_s64(0u)) == 0) {
    goto L5;
  }
  v211 = 1u;
  goto L6;
L5:;
  v211 = static_cast<uint64_t>(ps_s64(*PS_R((frame[53] + 32u))) < ps_s64(0u));
L6:;
  if (static_cast<uint64_t>(v211 != 0u) == 0) {
    goto L8;
  }
  v231 = 1u;
  goto L9;
L8:;
  v220 = *PS_R((frame[53] + 16u));
  v231 = static_cast<uint64_t>(ps_s64(v220) > ps_s64(*PS_R((frame[53] + 32u))));
L9:;
  if (static_cast<uint64_t>(v231 != 0u) != 0) {
    goto L12;
  }
  v244 = static_cast<uint64_t>(ps_s64(*PS_R((frame[53] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v244 == 0) {
    goto L13;
  }
L12:;
  frame[54] = 0u;
  ps_f47(rt, frame[54]);
L13:;
  if (static_cast<uint64_t>(ps_s64(frame[52]) < ps_s64(0u)) == 0) {
    goto L15;
  }
  v264 = 1u;
  goto L16;
L15:;
  v264 = static_cast<uint64_t>(ps_s64(frame[52]) >= ps_s64(*PS_R((frame[51] + 16u))));
L16:;
  if (static_cast<uint64_t>(v264 != 0u) != 0) {
    goto L19;
  }
  v278 = static_cast<uint64_t>(ps_s64(frame[52]) >= ps_s64(*PS_R((frame[51] + 32u))));
  if (v278 == 0) {
    goto L20;
  }
L19:;
  frame[55] = frame[52];
  ps_f47(rt, frame[55]);
L20:;
  frame[56] = frame[40];
  frame[57] = frame[49];
  frame[58] = 0u;
  frame[59] = frame[56];
  frame[60] = frame[57];
  frame[61] = 0u;
  frame[62] = frame[59];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[62] + 16u))) < ps_s64(0u)) == 0) {
    goto L22;
  }
  v308 = 1u;
  goto L23;
L22:;
  v308 = static_cast<uint64_t>(ps_s64(*PS_R((frame[62] + 32u))) < ps_s64(0u));
L23:;
  if (static_cast<uint64_t>(v308 != 0u) == 0) {
    goto L25;
  }
  v328 = 1u;
  goto L26;
L25:;
  v317 = *PS_R((frame[62] + 16u));
  v328 = static_cast<uint64_t>(ps_s64(v317) > ps_s64(*PS_R((frame[62] + 32u))));
L26:;
  if (static_cast<uint64_t>(v328 != 0u) != 0) {
    goto L29;
  }
  v341 = static_cast<uint64_t>(ps_s64(*PS_R((frame[62] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v341 == 0) {
    goto L30;
  }
L29:;
  frame[63] = 0u;
  ps_f47(rt, frame[63]);
L30:;
  if (static_cast<uint64_t>(ps_s64(frame[60]) < ps_s64(0u)) != 0) {
    goto L33;
  }
  v360 = static_cast<uint64_t>(ps_s64(frame[60]) >= ps_s64(*PS_R((frame[59] + 32u))));
  if (v360 == 0) {
    goto L34;
  }
L33:;
  frame[64] = frame[60];
  ps_f47(rt, frame[64]);
L34:;
  frame[66] = frame[59];
  frame[65] = *PS_R((frame[66] + 48u));
  frame[67] = frame[60];
  frame[68] = 0u;
  frame[68] = (frame[65] + (frame[67] * 192u));
  frame[61] = frame[68];
  frame[69] = frame[61];
  frame[70] = frame[69];
  frame[58] = frame[70];
  frame[50] = frame[58];
  frame[71] = frame[50];
  frame[39] = (frame[71] + 64u);
  v390 = ps_f68(rt, frame[39], PS_L(73));
  frame[75] = v390;
  frame[76] = frame[75];
  PS_COPY_FIELDS(frame[38], frame[76], 0u, 0u, 16u, 3u);
  frame[79] = 4u;
  frame[78] = PS_L(80);
  frame[85] = frame[0];
  frame[84] = (frame[85] + 16u);
  frame[86] = PS_L(80);
  PS_COPY_FIELDS(frame[86], frame[84], 0u, 0u, 16u, 5u);
  frame[87] = frame[1];
  frame[88] = 0u;
  frame[89] = frame[78];
  frame[90] = frame[87];
  frame[91] = frame[89];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[91] + 16u))) < ps_s64(0u)) == 0) {
    goto L40;
  }
  v499 = 1u;
  goto L41;
L40:;
  v499 = static_cast<uint64_t>(ps_s64(*PS_R((frame[91] + 32u))) < ps_s64(0u));
L41:;
  if (static_cast<uint64_t>(v499 != 0u) == 0) {
    goto L43;
  }
  v519 = 1u;
  goto L44;
L43:;
  v508 = *PS_R((frame[91] + 16u));
  v519 = static_cast<uint64_t>(ps_s64(v508) > ps_s64(*PS_R((frame[91] + 32u))));
L44:;
  if (static_cast<uint64_t>(v519 != 0u) != 0) {
    goto L47;
  }
  v532 = static_cast<uint64_t>(ps_s64(*PS_R((frame[91] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v532 == 0) {
    goto L48;
  }
L47:;
  frame[92] = 0u;
  ps_f47(rt, frame[92]);
L48:;
  if (static_cast<uint64_t>(ps_s64(frame[90]) < ps_s64(0u)) == 0) {
    goto L50;
  }
  v552 = 1u;
  goto L51;
L50:;
  v552 = static_cast<uint64_t>(ps_s64(frame[90]) >= ps_s64(*PS_R((frame[89] + 16u))));
L51:;
  if (static_cast<uint64_t>(v552 != 0u) != 0) {
    goto L54;
  }
  v566 = static_cast<uint64_t>(ps_s64(frame[90]) >= ps_s64(*PS_R((frame[89] + 32u))));
  if (v566 == 0) {
    goto L55;
  }
L54:;
  frame[93] = frame[90];
  ps_f47(rt, frame[93]);
L55:;
  frame[94] = frame[78];
  frame[95] = frame[87];
  frame[96] = 0u;
  frame[97] = frame[94];
  frame[98] = frame[95];
  frame[99] = 0u;
  frame[100] = frame[97];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[100] + 16u))) < ps_s64(0u)) == 0) {
    goto L57;
  }
  v596 = 1u;
  goto L58;
L57:;
  v596 = static_cast<uint64_t>(ps_s64(*PS_R((frame[100] + 32u))) < ps_s64(0u));
L58:;
  if (static_cast<uint64_t>(v596 != 0u) == 0) {
    goto L60;
  }
  v616 = 1u;
  goto L61;
L60:;
  v605 = *PS_R((frame[100] + 16u));
  v616 = static_cast<uint64_t>(ps_s64(v605) > ps_s64(*PS_R((frame[100] + 32u))));
L61:;
  if (static_cast<uint64_t>(v616 != 0u) != 0) {
    goto L64;
  }
  v629 = static_cast<uint64_t>(ps_s64(*PS_R((frame[100] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v629 == 0) {
    goto L65;
  }
L64:;
  frame[101] = 0u;
  ps_f47(rt, frame[101]);
L65:;
  if (static_cast<uint64_t>(ps_s64(frame[98]) < ps_s64(0u)) != 0) {
    goto L68;
  }
  v648 = static_cast<uint64_t>(ps_s64(frame[98]) >= ps_s64(*PS_R((frame[97] + 32u))));
  if (v648 == 0) {
    goto L69;
  }
L68:;
  frame[102] = frame[98];
  ps_f47(rt, frame[102]);
L69:;
  frame[104] = frame[97];
  frame[103] = *PS_R((frame[104] + 48u));
  frame[105] = frame[98];
  frame[106] = 0u;
  frame[106] = (frame[103] + (frame[105] * 192u));
  frame[99] = frame[106];
  frame[107] = frame[99];
  frame[108] = frame[107];
  frame[96] = frame[108];
  frame[88] = frame[96];
  frame[109] = frame[88];
  frame[77] = (frame[109] + 112u);
  frame[110] = frame[31];
  frame[111] = frame[3];
  frame[113] = frame[77];
  frame[112] = *PS_R((frame[113] + 16u));
  frame[115] = frame[77];
  frame[114] = *PS_R((frame[115] + 64u));
  frame[116] = frame[110];
  frame[117] = frame[111];
  ps_call_indirect_3(rt, frame[112], frame[114], frame[116], frame[117]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Router/callRoute");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f14(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0, l13 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 14;
  l1 = a1;
  l0 = a0;
  l3 = 21u;
  ps_f49(rt, l0, l3);
  ps_f52(rt, l0, l1);
  l7 = 22u;
  ps_f49(rt, l0, l7);
  if (static_cast<uint64_t>(l1 == 200u) == 0) {
    goto L2;
  }
  l11 = 23u;
  goto L41;
L2:;
  if (static_cast<uint64_t>(l1 == 201u) == 0) {
    goto L4;
  }
  l11 = 24u;
  goto L41;
L4:;
  if (static_cast<uint64_t>(l1 == 204u) == 0) {
    goto L6;
  }
  l11 = 25u;
  goto L41;
L6:;
  if (static_cast<uint64_t>(l1 == 301u) == 0) {
    goto L8;
  }
  l11 = 26u;
  goto L41;
L8:;
  if (static_cast<uint64_t>(l1 == 302u) == 0) {
    goto L10;
  }
  l11 = 27u;
  goto L41;
L10:;
  if (static_cast<uint64_t>(l1 == 303u) == 0) {
    goto L12;
  }
  l11 = 28u;
  goto L41;
L12:;
  if (static_cast<uint64_t>(l1 == 304u) == 0) {
    goto L14;
  }
  l11 = 29u;
  goto L41;
L14:;
  if (static_cast<uint64_t>(l1 == 307u) == 0) {
    goto L16;
  }
  l11 = 30u;
  goto L41;
L16:;
  if (static_cast<uint64_t>(l1 == 308u) == 0) {
    goto L18;
  }
  l11 = 31u;
  goto L41;
L18:;
  if (static_cast<uint64_t>(l1 == 400u) == 0) {
    goto L20;
  }
  l11 = 32u;
  goto L41;
L20:;
  if (static_cast<uint64_t>(l1 == 401u) == 0) {
    goto L22;
  }
  l11 = 33u;
  goto L41;
L22:;
  if (static_cast<uint64_t>(l1 == 403u) == 0) {
    goto L24;
  }
  l11 = 34u;
  goto L41;
L24:;
  if (static_cast<uint64_t>(l1 == 404u) == 0) {
    goto L26;
  }
  l11 = 35u;
  goto L41;
L26:;
  if (static_cast<uint64_t>(l1 == 405u) == 0) {
    goto L28;
  }
  l11 = 36u;
  goto L41;
L28:;
  if (static_cast<uint64_t>(l1 == 408u) == 0) {
    goto L30;
  }
  l11 = 37u;
  goto L41;
L30:;
  if (static_cast<uint64_t>(l1 == 413u) == 0) {
    goto L32;
  }
  l11 = 38u;
  goto L41;
L32:;
  if (static_cast<uint64_t>(l1 == 500u) == 0) {
    goto L34;
  }
  l11 = 39u;
  goto L41;
L34:;
  if (static_cast<uint64_t>(l1 == 501u) == 0) {
    goto L36;
  }
  l11 = 40u;
  goto L41;
L36:;
  if (static_cast<uint64_t>(l1 == 503u) == 0) {
    goto L38;
  }
  l11 = 41u;
  goto L41;
L38:;
  if (static_cast<uint64_t>(l1 == 505u) == 0) {
    goto L40;
  }
  l11 = 42u;
  goto L41;
L40:;
  l11 = 43u;
L41:;
  ps_f49(rt, l0, l11);
  l13 = 15u;
  ps_f49(rt, l0, l13);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/append_status_line");
}

uint64_t ps_f15(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[14] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 14, (address))
#define PS_FRAME_ARGS frame, psBase, 14
  uint64_t v7, v51;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 14;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 14, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  frame[3] = 58u;
  v7 = ps_f76(rt, frame[2], frame[3]);
  frame[4] = v7;
  if (static_cast<uint64_t>(ps_s64(frame[4]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[5] = frame[0];
  PS_COPY_FIELDS(frame[1], frame[5], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  frame[7] = frame[0];
  frame[8] = 0u;
  frame[9] = frame[4];
  v51 = ps_f80(rt, frame[7], frame[8], frame[9], PS_L(11));
  frame[13] = v51;
  frame[6] = frame[13];
  PS_COPY_FIELDS(frame[1], frame[6], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/header_line_name");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f16(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[23] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 23, (address))
#define PS_FRAME_ARGS frame, psBase, 23
  uint64_t v7, v14, v55, v62, v66;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 23;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 23, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  frame[3] = 58u;
  v7 = ps_f76(rt, frame[2], frame[3]);
  frame[4] = v7;
  if (static_cast<uint64_t>(ps_s64(frame[4]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[6] = 2u;
  v14 = ps_text_alloc(rt, 0u);
  frame[7] = v14;
  frame[8] = 0u;
  frame[5] = PS_L(7);
  PS_COPY_FIELDS(frame[1], frame[5], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  frame[11] = frame[0];
  frame[12] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[4] + 1u))));
  frame[14] = frame[0];
  v55 = ps_f70(rt, frame[14]);
  frame[13] = v55;
  v62 = ps_f80(rt, frame[11], frame[12], frame[13], PS_L(16));
  frame[18] = v62;
  frame[10] = frame[18];
  v66 = ps_f84(rt, frame[10], PS_L(20));
  frame[22] = v66;
  frame[9] = frame[22];
  PS_COPY_FIELDS(frame[1], frame[9], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/header_line_value");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f17(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[47] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 47, (address))
#define PS_FRAME_ARGS frame, psBase, 47
  uint64_t v5, v13, v46, v59, v96, v100, v134;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 47;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 47, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  v5 = ps_f71(rt, frame[2]);
  if (v5 == 0) {
    goto L2;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[3] = frame[0];
  frame[5] = 2u;
  frame[4] = PS_L(6);
  frame[9] = 44u;
  v13 = ps_f88(rt, frame[9], PS_L(11));
  frame[13] = v13;
  frame[8] = frame[13];
  frame[14] = PS_L(6);
  PS_COPY_FIELDS(frame[14], frame[8], 0u, 0u, 16u, 3u);
  v46 = ps_f81(rt, frame[3], frame[4]);
  frame[15] = v46;
  frame[16] = 0u;
L3:;
  if (static_cast<uint64_t>(ps_s64(frame[16]) < ps_s64(frame[15])) == 0) {
    goto L7;
  }
  frame[17] = 2u;
  frame[20] = PS_L(18);
  frame[23] = frame[0];
  frame[25] = 2u;
  frame[24] = PS_L(26);
  frame[29] = 44u;
  v59 = ps_f88(rt, frame[29], PS_L(31));
  frame[33] = v59;
  frame[28] = frame[33];
  frame[34] = PS_L(26);
  PS_COPY_FIELDS(frame[34], frame[28], 0u, 0u, 16u, 3u);
  frame[35] = frame[16];
  v96 = ps_f82(rt, frame[23], frame[24], frame[35], PS_L(37));
  frame[39] = v96;
  frame[22] = frame[39];
  v100 = ps_f84(rt, frame[22], PS_L(41));
  frame[43] = v100;
  frame[21] = frame[43];
  frame[44] = PS_L(18);
  PS_COPY_FIELDS(frame[44], frame[21], 0u, 0u, 16u, 3u);
  frame[45] = frame[20];
  frame[46] = frame[1];
  v134 = ps_f74(rt, frame[45], frame[46]);
  if (v134 == 0) {
    goto L6;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
L6:;
  frame[16] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[16] + 1u))));
  goto L3;
L7:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
  ps_fault("missing return in IR function /std/http/header_list_has");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f18(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[81] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 81, (address))
#define PS_FRAME_ARGS frame, psBase, 81
  uint64_t v6, v42, v78, v114, v150, v186, v222, v258;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 81;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 81, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 26u;
  frame[30] = 2u;
  v6 = ps_text_alloc(rt, 0u);
  frame[31] = v6;
  frame[32] = 0u;
  frame[33] = PS_L(31);
  frame[34] = PS_L(5);
  PS_COPY_FIELDS(frame[34], frame[33], 0u, 0u, 16u, 3u);
  frame[35] = PS_L(5);
  frame[36] = 2u;
  v42 = ps_text_alloc(rt, 0u);
  frame[37] = v42;
  frame[38] = 0u;
  frame[39] = PS_L(37);
  frame[40] = PS_L(8);
  PS_COPY_FIELDS(frame[40], frame[39], 0u, 0u, 16u, 3u);
  frame[41] = PS_L(8);
  frame[42] = 2u;
  v78 = ps_text_alloc(rt, 0u);
  frame[43] = v78;
  frame[44] = 0u;
  frame[45] = PS_L(43);
  frame[46] = PS_L(11);
  PS_COPY_FIELDS(frame[46], frame[45], 0u, 0u, 16u, 3u);
  frame[47] = PS_L(11);
  frame[48] = 2u;
  v114 = ps_text_alloc(rt, 0u);
  frame[49] = v114;
  frame[50] = 0u;
  frame[51] = PS_L(49);
  frame[52] = PS_L(14);
  PS_COPY_FIELDS(frame[52], frame[51], 0u, 0u, 16u, 3u);
  frame[53] = PS_L(14);
  frame[54] = 2u;
  v150 = ps_text_alloc(rt, 0u);
  frame[55] = v150;
  frame[56] = 0u;
  frame[57] = PS_L(55);
  frame[58] = PS_L(17);
  PS_COPY_FIELDS(frame[58], frame[57], 0u, 0u, 16u, 3u);
  frame[59] = PS_L(17);
  frame[60] = 2u;
  v186 = ps_text_alloc(rt, 0u);
  frame[61] = v186;
  frame[62] = 0u;
  frame[63] = PS_L(61);
  frame[64] = PS_L(20);
  PS_COPY_FIELDS(frame[64], frame[63], 0u, 0u, 16u, 3u);
  frame[65] = PS_L(20);
  frame[66] = 2u;
  v222 = ps_text_alloc(rt, 0u);
  frame[67] = v222;
  frame[68] = 0u;
  frame[69] = PS_L(67);
  frame[70] = PS_L(23);
  PS_COPY_FIELDS(frame[70], frame[69], 0u, 0u, 16u, 3u);
  frame[71] = PS_L(23);
  frame[72] = 2u;
  v258 = ps_text_alloc(rt, 0u);
  frame[73] = v258;
  frame[74] = 0u;
  frame[75] = PS_L(73);
  frame[76] = PS_L(26);
  PS_COPY_FIELDS(frame[76], frame[75], 0u, 0u, 16u, 3u);
  frame[77] = PS_L(26);
  frame[28] = frame[0];
  frame[29] = 0u;
  frame[2] = PS_L(4);
  frame[78] = frame[1];
  frame[79] = frame[2];
  frame[80] = (frame[1] + 384u);
L1:;
  if (static_cast<uint64_t>(frame[78] != frame[80]) == 0) {
    goto L3;
  }
  PS_COPY_FIELDS(frame[78], frame[79], 0u, 0u, 16u, 8u);
  frame[78] = (frame[78] + 128u);
  frame[79] = (frame[79] + 128u);
  goto L1;
L3:;
  PS_COPY_FIELDS(frame[78], frame[79], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/incomplete_request");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f19(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0;
  uint64_t v3, v6, v9, v15, v27;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 7;
  l0 = a0;
  v3 = ps_f71(rt, l0);
  if (v3 == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  l2 = 0u;
L3:;
  v6 = l2;
  v9 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v6) < ps_s64(v9)) == 0) {
    goto L9;
  }
  v15 = ps_f69(rt, l0, l2);
  l6 = v15;
  if (static_cast<uint64_t>(l6 < 48u) != 0) {
    goto L7;
  }
  v27 = static_cast<uint64_t>(l6 > 57u);
  if (v27 == 0) {
    goto L8;
  }
L7:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L8:;
  l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + 1u))));
  goto L3;
L9:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/http/is_digits");
}

uint64_t ps_f20(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[87] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 87, (address))
#define PS_FRAME_ARGS frame, psBase, 87
  uint64_t v8, v41, v49, v59, v93, v99, v107, v115, v121, v133, v174, v210, v242, v246, v253, v257;
  uint64_t v261, v263, v267, v270, v271, v275, v277, v281, v285;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 87;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 87, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  frame[4] = 2u;
  frame[3] = PS_L(5);
  frame[8] = 45u;
  v8 = ps_f88(rt, frame[8], PS_L(10));
  frame[12] = v8;
  frame[7] = frame[12];
  frame[13] = PS_L(5);
  PS_COPY_FIELDS(frame[13], frame[7], 0u, 0u, 16u, 3u);
  v41 = ps_f72(rt, frame[2], frame[3]);
  if (v41 == 0) {
    goto L2;
  }
  frame[14] = 2u;
  frame[17] = PS_L(15);
  frame[19] = frame[0];
  frame[20] = 0u;
  frame[22] = frame[0];
  v49 = ps_f70(rt, frame[22]);
  frame[21] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v49 - 1u))));
  v59 = ps_f80(rt, frame[19], frame[20], frame[21], PS_L(24));
  frame[26] = v59;
  frame[18] = frame[26];
  frame[27] = PS_L(15);
  PS_COPY_FIELDS(frame[27], frame[18], 0u, 0u, 16u, 3u);
  frame[28] = frame[1];
  frame[29] = frame[17];
  v93 = ps_f83(rt, frame[28], frame[29]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v93)));
L2:;
  frame[30] = frame[0];
  frame[31] = 58u;
  v99 = ps_f76(rt, frame[30], frame[31]);
  if (static_cast<uint64_t>(ps_s64(v99) < ps_s64(0u)) == 0) {
    goto L4;
  }
  frame[32] = frame[0];
  frame[33] = frame[1];
  v107 = ps_f73(rt, frame[32], frame[33]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v107)));
L4:;
  frame[34] = 0u;
  frame[35] = 0u;
L5:;
  frame[36] = frame[0];
  frame[37] = frame[34];
  v115 = ps_f21(rt, frame[36], frame[37]);
  frame[38] = v115;
  frame[39] = frame[1];
  frame[40] = frame[35];
  v121 = ps_f21(rt, frame[39], frame[40]);
  frame[41] = v121;
  frame[42] = 2u;
  frame[45] = PS_L(43);
  frame[47] = frame[0];
  frame[48] = frame[34];
  frame[49] = frame[38];
  v133 = ps_f80(rt, frame[47], frame[48], frame[49], PS_L(51));
  frame[53] = v133;
  frame[46] = frame[53];
  frame[54] = PS_L(43);
  PS_COPY_FIELDS(frame[54], frame[46], 0u, 0u, 16u, 3u);
  frame[55] = 2u;
  frame[58] = PS_L(56);
  frame[60] = frame[1];
  frame[61] = frame[35];
  frame[62] = frame[41];
  v174 = ps_f80(rt, frame[60], frame[61], frame[62], PS_L(64));
  frame[66] = v174;
  frame[59] = frame[66];
  frame[67] = PS_L(56);
  PS_COPY_FIELDS(frame[67], frame[59], 0u, 0u, 16u, 3u);
  frame[68] = frame[45];
  frame[70] = 2u;
  frame[69] = PS_L(71);
  frame[74] = 46u;
  v210 = ps_f88(rt, frame[74], PS_L(76));
  frame[78] = v210;
  frame[73] = frame[78];
  frame[79] = PS_L(71);
  PS_COPY_FIELDS(frame[79], frame[73], 0u, 0u, 16u, 3u);
  v242 = ps_f83(rt, frame[68], frame[69]);
  if (v242 == 0) {
    goto L8;
  }
  frame[80] = frame[58];
  v246 = ps_f71(rt, frame[80]);
  if (v246 == 0) {
    goto L10;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L8:;
  frame[81] = frame[45];
  frame[82] = frame[58];
  v253 = ps_f73(rt, frame[81], frame[82]);
  if (static_cast<uint64_t>(v253 == 0u) == 0) {
    goto L10;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L10:;
  v257 = frame[38];
  frame[83] = frame[0];
  v261 = ps_f70(rt, frame[83]);
  if (static_cast<uint64_t>(v257 == v261) != 0) {
    goto L13;
  }
  v263 = frame[41];
  frame[84] = frame[1];
  v267 = ps_f70(rt, frame[84]);
  v270 = static_cast<uint64_t>(v263 == v267);
  if (v270 == 0) {
    goto L17;
  }
L13:;
  v271 = frame[38];
  frame[85] = frame[0];
  v275 = ps_f70(rt, frame[85]);
  if (static_cast<uint64_t>(v271 == v275) == 0) {
    goto L15;
  }
  v277 = frame[41];
  frame[86] = frame[1];
  v281 = ps_f70(rt, frame[86]);
  v285 = static_cast<uint64_t>(v277 == v281);
  goto L16;
L15:;
  v285 = 0u;
L16:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v285)));
L17:;
  frame[34] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[38] + 1u))));
  frame[35] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[41] + 1u))));
  goto L5;
  ps_fault("missing return in IR function /std/http/pattern_matches");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f21(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[17] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 17, (address))
#define PS_FRAME_ARGS frame, psBase, 17
  uint64_t v8, v43, v49;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 17;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 17, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  frame[4] = 2u;
  frame[3] = PS_L(5);
  frame[8] = 14u;
  v8 = ps_f88(rt, frame[8], PS_L(10));
  frame[12] = v8;
  frame[7] = frame[12];
  frame[13] = PS_L(5);
  PS_COPY_FIELDS(frame[13], frame[7], 0u, 0u, 16u, 3u);
  frame[14] = frame[1];
  v43 = ps_f77(rt, frame[2], frame[3], frame[14]);
  frame[15] = v43;
  if (static_cast<uint64_t>(ps_s64(frame[15]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[16] = frame[0];
  v49 = ps_f70(rt, frame[16]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v49)));
L2:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[15])));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/segment_end");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f22(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0, l1 = 0, l2 = 0;
  uint64_t v7, v13;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 3;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l0) > ps_s64(0u)) == 0) {
    goto L3;
  }
  v7 = static_cast<uint64_t>(static_cast<int64_t>(::tls_pending(static_cast<int32_t>(l0))));
  l2 = v7;
  v13 = static_cast<uint64_t>(l2 != 0u);
  goto L4;
L3:;
  v13 = 0u;
L4:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v13)));
  ps_fault("missing return in IR function /std/http/server/bytes_waiting");
}

uint64_t ps_f23(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 2;
  l1 = a1;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l1) > ps_s64(0u)) == 0) {
    goto L2;
  }
  (void)(ps_f42(rt, l1));
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L2:;
  (void)(ps_f38(rt, l0));
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/close_connection");
}

uint64_t ps_f24(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[181] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v102, v112, v120, v135, v144, v156, v166, v174, v188, v238, v248, v256, v271, v280, v292, v302;
  uint64_t v310, v324, v374, v384, v392, v407, v416, v428, v438, v446, v460, v510, v520, v528, v543, v552;
  uint64_t v564, v574, v582, v596, v646, v656, v664, v679, v688, v700, v710, v718, v732;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 181;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = (frame[0] + 16u);
  frame[7] = *PS_R((frame[4] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L2:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[7])) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  frame[8] = *PS_R((frame[4] + 48u));
  frame[2] = *PS_R((frame[8] + (frame[1] * 16u)));
  frame[11] = (frame[0] + 416u);
  frame[14] = *PS_R((frame[11] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[14])) == 0) {
    goto L8;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  frame[15] = *PS_R((frame[11] + 48u));
  frame[9] = *PS_R((frame[15] + (frame[1] * 16u)));
  ps_f23(rt, frame[2], frame[9]);
  frame[23] = (frame[0] + 16u);
  (void)*PS_R(frame[23]);
  frame[19] = *PS_R((frame[23] + 16u));
  frame[20] = *PS_R((frame[23] + 32u));
  frame[21] = *PS_R((frame[23] + 48u));
  (void)*PS_R((frame[23] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[19]) < ps_s64(0u)) == 0) {
    goto L10;
  }
  v102 = 1u;
  goto L11;
L10:;
  v102 = static_cast<uint64_t>(ps_s64(frame[20]) < ps_s64(0u));
L11:;
  if (static_cast<uint64_t>(v102 != 0u) == 0) {
    goto L13;
  }
  v112 = 1u;
  goto L14;
L13:;
  v112 = static_cast<uint64_t>(ps_s64(frame[19]) > ps_s64(frame[20]));
L14:;
  if (static_cast<uint64_t>(v112 != 0u) != 0) {
    goto L17;
  }
  v120 = static_cast<uint64_t>(ps_s64(frame[20]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v120 == 0) {
    goto L18;
  }
L17:;
  frame[31] = 0u;
  ps_f47(rt, frame[31]);
L18:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L20;
  }
  v135 = 1u;
  goto L21;
L20:;
  v135 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[19]));
L21:;
  if (static_cast<uint64_t>(v135 != 0u) != 0) {
    goto L24;
  }
  v144 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[20]));
  if (v144 == 0) {
    goto L25;
  }
L24:;
  ps_f47(rt, frame[1]);
L25:;
  if (static_cast<uint64_t>(ps_s64(frame[19]) < ps_s64(0u)) == 0) {
    goto L27;
  }
  v156 = 1u;
  goto L28;
L27:;
  v156 = static_cast<uint64_t>(ps_s64(frame[20]) < ps_s64(0u));
L28:;
  if (static_cast<uint64_t>(v156 != 0u) == 0) {
    goto L30;
  }
  v166 = 1u;
  goto L31;
L30:;
  v166 = static_cast<uint64_t>(ps_s64(frame[19]) > ps_s64(frame[20]));
L31:;
  if (static_cast<uint64_t>(v166 != 0u) != 0) {
    goto L34;
  }
  v174 = static_cast<uint64_t>(ps_s64(frame[20]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v174 == 0) {
    goto L35;
  }
L34:;
  frame[40] = 0u;
  ps_f47(rt, frame[40]);
L35:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L38;
  }
  v188 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[20]));
  if (v188 == 0) {
    goto L39;
  }
L38:;
  ps_f47(rt, frame[1]);
L39:;
  frame[45] = (frame[21] + (frame[1] * 16u));
  frame[48] = UINT64_C(0xffffffffffffffff);
  *PS_R(frame[45]) = frame[48];
  frame[56] = (frame[0] + 96u);
  (void)*PS_R(frame[56]);
  frame[52] = *PS_R((frame[56] + 16u));
  frame[53] = *PS_R((frame[56] + 32u));
  frame[54] = *PS_R((frame[56] + 48u));
  (void)*PS_R((frame[56] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[52]) < ps_s64(0u)) == 0) {
    goto L42;
  }
  v238 = 1u;
  goto L43;
L42:;
  v238 = static_cast<uint64_t>(ps_s64(frame[53]) < ps_s64(0u));
L43:;
  if (static_cast<uint64_t>(v238 != 0u) == 0) {
    goto L45;
  }
  v248 = 1u;
  goto L46;
L45:;
  v248 = static_cast<uint64_t>(ps_s64(frame[52]) > ps_s64(frame[53]));
L46:;
  if (static_cast<uint64_t>(v248 != 0u) != 0) {
    goto L49;
  }
  v256 = static_cast<uint64_t>(ps_s64(frame[53]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v256 == 0) {
    goto L50;
  }
L49:;
  frame[64] = 0u;
  ps_f47(rt, frame[64]);
L50:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L52;
  }
  v271 = 1u;
  goto L53;
L52:;
  v271 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[52]));
L53:;
  if (static_cast<uint64_t>(v271 != 0u) != 0) {
    goto L56;
  }
  v280 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[53]));
  if (v280 == 0) {
    goto L57;
  }
L56:;
  ps_f47(rt, frame[1]);
L57:;
  if (static_cast<uint64_t>(ps_s64(frame[52]) < ps_s64(0u)) == 0) {
    goto L59;
  }
  v292 = 1u;
  goto L60;
L59:;
  v292 = static_cast<uint64_t>(ps_s64(frame[53]) < ps_s64(0u));
L60:;
  if (static_cast<uint64_t>(v292 != 0u) == 0) {
    goto L62;
  }
  v302 = 1u;
  goto L63;
L62:;
  v302 = static_cast<uint64_t>(ps_s64(frame[52]) > ps_s64(frame[53]));
L63:;
  if (static_cast<uint64_t>(v302 != 0u) != 0) {
    goto L66;
  }
  v310 = static_cast<uint64_t>(ps_s64(frame[53]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v310 == 0) {
    goto L67;
  }
L66:;
  frame[73] = 0u;
  ps_f47(rt, frame[73]);
L67:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L70;
  }
  v324 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[53]));
  if (v324 == 0) {
    goto L71;
  }
L70:;
  ps_f47(rt, frame[1]);
L71:;
  frame[78] = (frame[54] + (frame[1] * 16u));
  frame[81] = 0u;
  *PS_R(frame[78]) = frame[81];
  frame[89] = (frame[0] + 416u);
  (void)*PS_R(frame[89]);
  frame[85] = *PS_R((frame[89] + 16u));
  frame[86] = *PS_R((frame[89] + 32u));
  frame[87] = *PS_R((frame[89] + 48u));
  (void)*PS_R((frame[89] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[85]) < ps_s64(0u)) == 0) {
    goto L74;
  }
  v374 = 1u;
  goto L75;
L74:;
  v374 = static_cast<uint64_t>(ps_s64(frame[86]) < ps_s64(0u));
L75:;
  if (static_cast<uint64_t>(v374 != 0u) == 0) {
    goto L77;
  }
  v384 = 1u;
  goto L78;
L77:;
  v384 = static_cast<uint64_t>(ps_s64(frame[85]) > ps_s64(frame[86]));
L78:;
  if (static_cast<uint64_t>(v384 != 0u) != 0) {
    goto L81;
  }
  v392 = static_cast<uint64_t>(ps_s64(frame[86]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v392 == 0) {
    goto L82;
  }
L81:;
  frame[97] = 0u;
  ps_f47(rt, frame[97]);
L82:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L84;
  }
  v407 = 1u;
  goto L85;
L84:;
  v407 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[85]));
L85:;
  if (static_cast<uint64_t>(v407 != 0u) != 0) {
    goto L88;
  }
  v416 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[86]));
  if (v416 == 0) {
    goto L89;
  }
L88:;
  ps_f47(rt, frame[1]);
L89:;
  if (static_cast<uint64_t>(ps_s64(frame[85]) < ps_s64(0u)) == 0) {
    goto L91;
  }
  v428 = 1u;
  goto L92;
L91:;
  v428 = static_cast<uint64_t>(ps_s64(frame[86]) < ps_s64(0u));
L92:;
  if (static_cast<uint64_t>(v428 != 0u) == 0) {
    goto L94;
  }
  v438 = 1u;
  goto L95;
L94:;
  v438 = static_cast<uint64_t>(ps_s64(frame[85]) > ps_s64(frame[86]));
L95:;
  if (static_cast<uint64_t>(v438 != 0u) != 0) {
    goto L98;
  }
  v446 = static_cast<uint64_t>(ps_s64(frame[86]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v446 == 0) {
    goto L99;
  }
L98:;
  frame[106] = 0u;
  ps_f47(rt, frame[106]);
L99:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L102;
  }
  v460 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[86]));
  if (v460 == 0) {
    goto L103;
  }
L102:;
  ps_f47(rt, frame[1]);
L103:;
  frame[111] = (frame[87] + (frame[1] * 16u));
  frame[114] = 0u;
  *PS_R(frame[111]) = frame[114];
  frame[122] = (frame[0] + 496u);
  (void)*PS_R(frame[122]);
  frame[118] = *PS_R((frame[122] + 16u));
  frame[119] = *PS_R((frame[122] + 32u));
  frame[120] = *PS_R((frame[122] + 48u));
  (void)*PS_R((frame[122] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[118]) < ps_s64(0u)) == 0) {
    goto L106;
  }
  v510 = 1u;
  goto L107;
L106:;
  v510 = static_cast<uint64_t>(ps_s64(frame[119]) < ps_s64(0u));
L107:;
  if (static_cast<uint64_t>(v510 != 0u) == 0) {
    goto L109;
  }
  v520 = 1u;
  goto L110;
L109:;
  v520 = static_cast<uint64_t>(ps_s64(frame[118]) > ps_s64(frame[119]));
L110:;
  if (static_cast<uint64_t>(v520 != 0u) != 0) {
    goto L113;
  }
  v528 = static_cast<uint64_t>(ps_s64(frame[119]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v528 == 0) {
    goto L114;
  }
L113:;
  frame[130] = 0u;
  ps_f47(rt, frame[130]);
L114:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L116;
  }
  v543 = 1u;
  goto L117;
L116:;
  v543 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[118]));
L117:;
  if (static_cast<uint64_t>(v543 != 0u) != 0) {
    goto L120;
  }
  v552 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[119]));
  if (v552 == 0) {
    goto L121;
  }
L120:;
  ps_f47(rt, frame[1]);
L121:;
  if (static_cast<uint64_t>(ps_s64(frame[118]) < ps_s64(0u)) == 0) {
    goto L123;
  }
  v564 = 1u;
  goto L124;
L123:;
  v564 = static_cast<uint64_t>(ps_s64(frame[119]) < ps_s64(0u));
L124:;
  if (static_cast<uint64_t>(v564 != 0u) == 0) {
    goto L126;
  }
  v574 = 1u;
  goto L127;
L126:;
  v574 = static_cast<uint64_t>(ps_s64(frame[118]) > ps_s64(frame[119]));
L127:;
  if (static_cast<uint64_t>(v574 != 0u) != 0) {
    goto L130;
  }
  v582 = static_cast<uint64_t>(ps_s64(frame[119]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v582 == 0) {
    goto L131;
  }
L130:;
  frame[139] = 0u;
  ps_f47(rt, frame[139]);
L131:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L134;
  }
  v596 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[119]));
  if (v596 == 0) {
    goto L135;
  }
L134:;
  ps_f47(rt, frame[1]);
L135:;
  frame[144] = (frame[120] + (frame[1] * 16u));
  frame[147] = 0u;
  *PS_R(frame[144]) = frame[147];
  frame[155] = (frame[0] + 576u);
  (void)*PS_R(frame[155]);
  frame[151] = *PS_R((frame[155] + 16u));
  frame[152] = *PS_R((frame[155] + 32u));
  frame[153] = *PS_R((frame[155] + 48u));
  (void)*PS_R((frame[155] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[151]) < ps_s64(0u)) == 0) {
    goto L138;
  }
  v646 = 1u;
  goto L139;
L138:;
  v646 = static_cast<uint64_t>(ps_s64(frame[152]) < ps_s64(0u));
L139:;
  if (static_cast<uint64_t>(v646 != 0u) == 0) {
    goto L141;
  }
  v656 = 1u;
  goto L142;
L141:;
  v656 = static_cast<uint64_t>(ps_s64(frame[151]) > ps_s64(frame[152]));
L142:;
  if (static_cast<uint64_t>(v656 != 0u) != 0) {
    goto L145;
  }
  v664 = static_cast<uint64_t>(ps_s64(frame[152]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v664 == 0) {
    goto L146;
  }
L145:;
  frame[163] = 0u;
  ps_f47(rt, frame[163]);
L146:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L148;
  }
  v679 = 1u;
  goto L149;
L148:;
  v679 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[151]));
L149:;
  if (static_cast<uint64_t>(v679 != 0u) != 0) {
    goto L152;
  }
  v688 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[152]));
  if (v688 == 0) {
    goto L153;
  }
L152:;
  ps_f47(rt, frame[1]);
L153:;
  if (static_cast<uint64_t>(ps_s64(frame[151]) < ps_s64(0u)) == 0) {
    goto L155;
  }
  v700 = 1u;
  goto L156;
L155:;
  v700 = static_cast<uint64_t>(ps_s64(frame[152]) < ps_s64(0u));
L156:;
  if (static_cast<uint64_t>(v700 != 0u) == 0) {
    goto L158;
  }
  v710 = 1u;
  goto L159;
L158:;
  v710 = static_cast<uint64_t>(ps_s64(frame[151]) > ps_s64(frame[152]));
L159:;
  if (static_cast<uint64_t>(v710 != 0u) != 0) {
    goto L162;
  }
  v718 = static_cast<uint64_t>(ps_s64(frame[152]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v718 == 0) {
    goto L163;
  }
L162:;
  frame[172] = 0u;
  ps_f47(rt, frame[172]);
L163:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L166;
  }
  v732 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[152]));
  if (v732 == 0) {
    goto L167;
  }
L166:;
  ps_f47(rt, frame[1]);
L167:;
  frame[177] = (frame[153] + (frame[1] * 16u));
  frame[180] = 0u;
  *PS_R(frame[177]) = frame[180];
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/close_slot");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f25(Rt &rt) {
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(8u)));
  ps_fault("missing return in IR function /std/http/server/drain_rounds");
}

uint64_t ps_f26(Rt &rt) {
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  --rt.depth;
  return 50u;
  ps_fault("missing return in IR function /std/http/server/drain_wait_ms");
}

uint64_t ps_f27(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[11] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v17, v29, v31;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 11;
  frame[1] = a1;
  frame[0] = a0;
  if (*PS_R((frame[0] + 112u)) == 0) {
    goto L3;
  }
  frame[4] = *PS_R((frame[0] + 32u));
  v17 = static_cast<uint64_t>(static_cast<int64_t>(::net_listen(static_cast<int32_t>(frame[1]), static_cast<int32_t>(frame[4]), static_cast<int32_t>(1u))));
  frame[6] = v17;
  v31 = frame[6];
  goto L5;
L3:;
  frame[8] = *PS_R((frame[0] + 32u));
  v29 = static_cast<uint64_t>(static_cast<int64_t>(::net_listen(static_cast<int32_t>(frame[1]), static_cast<int32_t>(frame[8]), static_cast<int32_t>(0u))));
  frame[10] = v29;
  v31 = frame[10];
L5:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v31)));
  ps_fault("missing return in IR function /std/http/server/listen_on");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f28(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[41] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 41, (address))
#define PS_FRAME_ARGS frame, psBase, 41
  uint64_t v3, v12, v30, v55, v99;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 41;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 41, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  v3 = ps_f44(rt);
  frame[3] = (v3 - frame[2]);
  frame[4] = 4u;
  frame[9] = PS_L(5);
  frame[5] = 0u;
  frame[6] = 0u;
  v12 = ps_text_alloc(rt, 0u);
  frame[7] = v12;
  frame[8] = 0u;
  frame[10] = 1u;
  frame[11] = frame[9];
  frame[13] = frame[0];
  frame[14] = (frame[13] + 16u);
  frame[12] = *PS_R((frame[14] + 16u));
  frame[17] = frame[0];
  frame[16] = (frame[17] + 16u);
  v30 = ps_f70(rt, frame[16]);
  frame[15] = v30;
  ps_f50(rt, frame[11], frame[12], frame[15]);
  frame[18] = frame[9];
  frame[19] = 22u;
  ps_f49(rt, frame[18], frame[19]);
  frame[20] = frame[9];
  frame[22] = frame[0];
  frame[23] = (frame[22] + 64u);
  frame[21] = *PS_R((frame[23] + 16u));
  frame[26] = frame[0];
  frame[25] = (frame[26] + 64u);
  v55 = ps_f70(rt, frame[25]);
  frame[24] = v55;
  ps_f50(rt, frame[20], frame[21], frame[24]);
  frame[27] = frame[9];
  frame[28] = 22u;
  ps_f49(rt, frame[27], frame[28]);
  frame[29] = frame[9];
  frame[31] = frame[1];
  frame[30] = *PS_R((frame[31] + 16u));
  ps_f52(rt, frame[29], frame[30]);
  frame[32] = frame[9];
  frame[33] = 22u;
  ps_f49(rt, frame[32], frame[33]);
  frame[34] = frame[9];
  frame[35] = frame[3];
  ps_f52(rt, frame[34], frame[35]);
  frame[36] = frame[9];
  frame[37] = 48u;
  ps_f49(rt, frame[36], frame[37]);
  frame[38] = frame[9];
  frame[39] = 0u;
  v99 = static_cast<uint64_t>(static_cast<int64_t>(::ps_os_log_line(ps_host_text_arg(rt, ps_strings, PsStringCount, *PS_R((frame[38] + 48u))))));
  frame[39] = v99;
  if (frame[10] == 0) {
    goto L3;
  }
  frame[10] = 0u;
  frame[40] = frame[9];
  ps_f93(rt, frame[40]);
L3:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/log_request");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f29(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v1, v2, v6, v7, v11, v15, v16, v20;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  v1 = l0;
  v2 = ps_f41(rt);
  if (static_cast<uint64_t>(v1 == v2) == 0) {
    goto L2;
  }
  v11 = 1u;
  goto L3;
L2:;
  v6 = l0;
  v7 = ps_f37(rt);
  v11 = static_cast<uint64_t>(v6 == v7);
L3:;
  if (static_cast<uint64_t>(v11 != 0u) == 0) {
    goto L5;
  }
  v20 = 1u;
  goto L6;
L5:;
  v15 = l0;
  v16 = ps_f39(rt);
  v20 = static_cast<uint64_t>(v15 == v16);
L6:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v20)));
  ps_fault("missing return in IR function /std/http/server/not_ready");
}

uint64_t ps_f30(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4) {
  uint64_t frame[286] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v125, v203, v213, v221, v234, v242, v255, v265, v273, v285, v335, v345, v353, v366, v374, v387;
  uint64_t v397, v405, v417, v468, v478, v486, v499, v507, v520, v530, v538, v550, v601, v611, v619, v632;
  uint64_t v640, v653, v663, v671, v683, v734, v744, v752, v765, v773, v786, v796, v804, v816, v867, v877;
  uint64_t v885, v898, v906, v919, v929, v937, v949, v1000, v1010, v1018, v1031, v1039, v1052, v1062, v1070, v1082;
  uint64_t v1132, v1142, v1150, v1163, v1171, v1184, v1194, v1202, v1214, v1223;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 286;
  frame[4] = a4;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[5] = 0u;
L1:;
  frame[7] = (frame[0] + 96u);
  frame[10] = *PS_R((frame[7] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L3;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L3:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[10])) == 0) {
    goto L5;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L5:;
  frame[11] = *PS_R((frame[7] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[11] + (frame[5] * 16u))) != 0u) == 0) {
    goto L7;
  }
  frame[5] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[5] + 1u))));
  goto L1;
L7:;
  frame[13] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[5] + 1u)))) * *PS_R((frame[4] + 48u))))));
L8:;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[1] + 16u))) < ps_s64(frame[13])) == 0) {
    goto L25;
  }
  frame[15] = 0u;
  frame[16] = *PS_R((frame[1] + 16u));
  frame[17] = *PS_R((frame[1] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[16]) < ps_s64(0u)) == 0) {
    goto L11;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L11:;
  if (static_cast<uint64_t>(ps_s64(frame[17]) < ps_s64(0u)) == 0) {
    goto L13;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L13:;
  if (static_cast<uint64_t>(ps_s64(frame[16]) > ps_s64(frame[17])) == 0) {
    goto L15;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L15:;
  if (static_cast<uint64_t>(ps_s64(frame[17]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L17;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L17:;
  if (static_cast<uint64_t>(frame[16] == frame[17]) == 0) {
    goto L24;
  }
  if (static_cast<uint64_t>(ps_s64(frame[17]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L20;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L20:;
  if (static_cast<uint64_t>(frame[17] == 0u) == 0) {
    goto L22;
  }
  frame[18] = 1u;
  goto L23;
L22:;
  frame[18] = (frame[17] + frame[17]);
L23:;
  frame[19] = (frame[1] + 48u);
  v125 = ps_heap_realloc(rt, *PS_R((frame[1] + 48u)), frame[18]);
  frame[20] = v125;
  *PS_R(frame[19]) = frame[20];
  *PS_R((frame[1] + 32u)) = frame[18];
  frame[21] = 1u;
  *PS_R((frame[1] + 64u)) = frame[21];
L24:;
  (void)(ps_store_u8(rt, frame, 0, 0, (*PS_R((frame[1] + 48u)) + frame[16]), frame[15]));
  *PS_R((frame[1] + 16u)) = (frame[16] + 1u);
  goto L8;
L25:;
  frame[29] = (frame[0] + 16u);
  (void)*PS_R(frame[29]);
  frame[25] = *PS_R((frame[29] + 16u));
  frame[26] = *PS_R((frame[29] + 32u));
  frame[27] = *PS_R((frame[29] + 48u));
  (void)*PS_R((frame[29] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[25]) < ps_s64(0u)) == 0) {
    goto L27;
  }
  v203 = 1u;
  goto L28;
L27:;
  v203 = static_cast<uint64_t>(ps_s64(frame[26]) < ps_s64(0u));
L28:;
  if (static_cast<uint64_t>(v203 != 0u) == 0) {
    goto L30;
  }
  v213 = 1u;
  goto L31;
L30:;
  v213 = static_cast<uint64_t>(ps_s64(frame[25]) > ps_s64(frame[26]));
L31:;
  if (static_cast<uint64_t>(v213 != 0u) != 0) {
    goto L34;
  }
  v221 = static_cast<uint64_t>(ps_s64(frame[26]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v221 == 0) {
    goto L35;
  }
L34:;
  frame[37] = 0u;
  ps_f47(rt, frame[37]);
L35:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L37;
  }
  v234 = 1u;
  goto L38;
L37:;
  v234 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[25]));
L38:;
  if (static_cast<uint64_t>(v234 != 0u) != 0) {
    goto L41;
  }
  v242 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[26]));
  if (v242 == 0) {
    goto L42;
  }
L41:;
  ps_f47(rt, frame[5]);
L42:;
  if (static_cast<uint64_t>(ps_s64(frame[25]) < ps_s64(0u)) == 0) {
    goto L44;
  }
  v255 = 1u;
  goto L45;
L44:;
  v255 = static_cast<uint64_t>(ps_s64(frame[26]) < ps_s64(0u));
L45:;
  if (static_cast<uint64_t>(v255 != 0u) == 0) {
    goto L47;
  }
  v265 = 1u;
  goto L48;
L47:;
  v265 = static_cast<uint64_t>(ps_s64(frame[25]) > ps_s64(frame[26]));
L48:;
  if (static_cast<uint64_t>(v265 != 0u) != 0) {
    goto L51;
  }
  v273 = static_cast<uint64_t>(ps_s64(frame[26]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v273 == 0) {
    goto L52;
  }
L51:;
  frame[46] = 0u;
  ps_f47(rt, frame[46]);
L52:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L55;
  }
  v285 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[26]));
  if (v285 == 0) {
    goto L56;
  }
L55:;
  ps_f47(rt, frame[5]);
L56:;
  frame[51] = (frame[27] + (frame[5] * 16u));
  *PS_R(frame[51]) = frame[2];
  frame[62] = (frame[0] + 96u);
  (void)*PS_R(frame[62]);
  frame[58] = *PS_R((frame[62] + 16u));
  frame[59] = *PS_R((frame[62] + 32u));
  frame[60] = *PS_R((frame[62] + 48u));
  (void)*PS_R((frame[62] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[58]) < ps_s64(0u)) == 0) {
    goto L59;
  }
  v335 = 1u;
  goto L60;
L59:;
  v335 = static_cast<uint64_t>(ps_s64(frame[59]) < ps_s64(0u));
L60:;
  if (static_cast<uint64_t>(v335 != 0u) == 0) {
    goto L62;
  }
  v345 = 1u;
  goto L63;
L62:;
  v345 = static_cast<uint64_t>(ps_s64(frame[58]) > ps_s64(frame[59]));
L63:;
  if (static_cast<uint64_t>(v345 != 0u) != 0) {
    goto L66;
  }
  v353 = static_cast<uint64_t>(ps_s64(frame[59]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v353 == 0) {
    goto L67;
  }
L66:;
  frame[70] = 0u;
  ps_f47(rt, frame[70]);
L67:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L69;
  }
  v366 = 1u;
  goto L70;
L69:;
  v366 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[58]));
L70:;
  if (static_cast<uint64_t>(v366 != 0u) != 0) {
    goto L73;
  }
  v374 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[59]));
  if (v374 == 0) {
    goto L74;
  }
L73:;
  ps_f47(rt, frame[5]);
L74:;
  if (static_cast<uint64_t>(ps_s64(frame[58]) < ps_s64(0u)) == 0) {
    goto L76;
  }
  v387 = 1u;
  goto L77;
L76:;
  v387 = static_cast<uint64_t>(ps_s64(frame[59]) < ps_s64(0u));
L77:;
  if (static_cast<uint64_t>(v387 != 0u) == 0) {
    goto L79;
  }
  v397 = 1u;
  goto L80;
L79:;
  v397 = static_cast<uint64_t>(ps_s64(frame[58]) > ps_s64(frame[59]));
L80:;
  if (static_cast<uint64_t>(v397 != 0u) != 0) {
    goto L83;
  }
  v405 = static_cast<uint64_t>(ps_s64(frame[59]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v405 == 0) {
    goto L84;
  }
L83:;
  frame[79] = 0u;
  ps_f47(rt, frame[79]);
L84:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L87;
  }
  v417 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[59]));
  if (v417 == 0) {
    goto L88;
  }
L87:;
  ps_f47(rt, frame[5]);
L88:;
  frame[84] = (frame[60] + (frame[5] * 16u));
  frame[87] = 1u;
  *PS_R(frame[84]) = frame[87];
  frame[95] = (frame[0] + 256u);
  (void)*PS_R(frame[95]);
  frame[91] = *PS_R((frame[95] + 16u));
  frame[92] = *PS_R((frame[95] + 32u));
  frame[93] = *PS_R((frame[95] + 48u));
  (void)*PS_R((frame[95] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[91]) < ps_s64(0u)) == 0) {
    goto L91;
  }
  v468 = 1u;
  goto L92;
L91:;
  v468 = static_cast<uint64_t>(ps_s64(frame[92]) < ps_s64(0u));
L92:;
  if (static_cast<uint64_t>(v468 != 0u) == 0) {
    goto L94;
  }
  v478 = 1u;
  goto L95;
L94:;
  v478 = static_cast<uint64_t>(ps_s64(frame[91]) > ps_s64(frame[92]));
L95:;
  if (static_cast<uint64_t>(v478 != 0u) != 0) {
    goto L98;
  }
  v486 = static_cast<uint64_t>(ps_s64(frame[92]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v486 == 0) {
    goto L99;
  }
L98:;
  frame[103] = 0u;
  ps_f47(rt, frame[103]);
L99:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L101;
  }
  v499 = 1u;
  goto L102;
L101:;
  v499 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[91]));
L102:;
  if (static_cast<uint64_t>(v499 != 0u) != 0) {
    goto L105;
  }
  v507 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[92]));
  if (v507 == 0) {
    goto L106;
  }
L105:;
  ps_f47(rt, frame[5]);
L106:;
  if (static_cast<uint64_t>(ps_s64(frame[91]) < ps_s64(0u)) == 0) {
    goto L108;
  }
  v520 = 1u;
  goto L109;
L108:;
  v520 = static_cast<uint64_t>(ps_s64(frame[92]) < ps_s64(0u));
L109:;
  if (static_cast<uint64_t>(v520 != 0u) == 0) {
    goto L111;
  }
  v530 = 1u;
  goto L112;
L111:;
  v530 = static_cast<uint64_t>(ps_s64(frame[91]) > ps_s64(frame[92]));
L112:;
  if (static_cast<uint64_t>(v530 != 0u) != 0) {
    goto L115;
  }
  v538 = static_cast<uint64_t>(ps_s64(frame[92]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v538 == 0) {
    goto L116;
  }
L115:;
  frame[112] = 0u;
  ps_f47(rt, frame[112]);
L116:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L119;
  }
  v550 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[92]));
  if (v550 == 0) {
    goto L120;
  }
L119:;
  ps_f47(rt, frame[5]);
L120:;
  frame[117] = (frame[93] + (frame[5] * 16u));
  frame[120] = 0u;
  *PS_R(frame[117]) = frame[120];
  frame[128] = (frame[0] + 336u);
  (void)*PS_R(frame[128]);
  frame[124] = *PS_R((frame[128] + 16u));
  frame[125] = *PS_R((frame[128] + 32u));
  frame[126] = *PS_R((frame[128] + 48u));
  (void)*PS_R((frame[128] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[124]) < ps_s64(0u)) == 0) {
    goto L123;
  }
  v601 = 1u;
  goto L124;
L123:;
  v601 = static_cast<uint64_t>(ps_s64(frame[125]) < ps_s64(0u));
L124:;
  if (static_cast<uint64_t>(v601 != 0u) == 0) {
    goto L126;
  }
  v611 = 1u;
  goto L127;
L126:;
  v611 = static_cast<uint64_t>(ps_s64(frame[124]) > ps_s64(frame[125]));
L127:;
  if (static_cast<uint64_t>(v611 != 0u) != 0) {
    goto L130;
  }
  v619 = static_cast<uint64_t>(ps_s64(frame[125]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v619 == 0) {
    goto L131;
  }
L130:;
  frame[136] = 0u;
  ps_f47(rt, frame[136]);
L131:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L133;
  }
  v632 = 1u;
  goto L134;
L133:;
  v632 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[124]));
L134:;
  if (static_cast<uint64_t>(v632 != 0u) != 0) {
    goto L137;
  }
  v640 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[125]));
  if (v640 == 0) {
    goto L138;
  }
L137:;
  ps_f47(rt, frame[5]);
L138:;
  if (static_cast<uint64_t>(ps_s64(frame[124]) < ps_s64(0u)) == 0) {
    goto L140;
  }
  v653 = 1u;
  goto L141;
L140:;
  v653 = static_cast<uint64_t>(ps_s64(frame[125]) < ps_s64(0u));
L141:;
  if (static_cast<uint64_t>(v653 != 0u) == 0) {
    goto L143;
  }
  v663 = 1u;
  goto L144;
L143:;
  v663 = static_cast<uint64_t>(ps_s64(frame[124]) > ps_s64(frame[125]));
L144:;
  if (static_cast<uint64_t>(v663 != 0u) != 0) {
    goto L147;
  }
  v671 = static_cast<uint64_t>(ps_s64(frame[125]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v671 == 0) {
    goto L148;
  }
L147:;
  frame[145] = 0u;
  ps_f47(rt, frame[145]);
L148:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L151;
  }
  v683 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[125]));
  if (v683 == 0) {
    goto L152;
  }
L151:;
  ps_f47(rt, frame[5]);
L152:;
  frame[150] = (frame[126] + (frame[5] * 16u));
  frame[153] = 0u;
  *PS_R(frame[150]) = frame[153];
  frame[161] = (frame[0] + 416u);
  (void)*PS_R(frame[161]);
  frame[157] = *PS_R((frame[161] + 16u));
  frame[158] = *PS_R((frame[161] + 32u));
  frame[159] = *PS_R((frame[161] + 48u));
  (void)*PS_R((frame[161] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[157]) < ps_s64(0u)) == 0) {
    goto L155;
  }
  v734 = 1u;
  goto L156;
L155:;
  v734 = static_cast<uint64_t>(ps_s64(frame[158]) < ps_s64(0u));
L156:;
  if (static_cast<uint64_t>(v734 != 0u) == 0) {
    goto L158;
  }
  v744 = 1u;
  goto L159;
L158:;
  v744 = static_cast<uint64_t>(ps_s64(frame[157]) > ps_s64(frame[158]));
L159:;
  if (static_cast<uint64_t>(v744 != 0u) != 0) {
    goto L162;
  }
  v752 = static_cast<uint64_t>(ps_s64(frame[158]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v752 == 0) {
    goto L163;
  }
L162:;
  frame[169] = 0u;
  ps_f47(rt, frame[169]);
L163:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L165;
  }
  v765 = 1u;
  goto L166;
L165:;
  v765 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[157]));
L166:;
  if (static_cast<uint64_t>(v765 != 0u) != 0) {
    goto L169;
  }
  v773 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[158]));
  if (v773 == 0) {
    goto L170;
  }
L169:;
  ps_f47(rt, frame[5]);
L170:;
  if (static_cast<uint64_t>(ps_s64(frame[157]) < ps_s64(0u)) == 0) {
    goto L172;
  }
  v786 = 1u;
  goto L173;
L172:;
  v786 = static_cast<uint64_t>(ps_s64(frame[158]) < ps_s64(0u));
L173:;
  if (static_cast<uint64_t>(v786 != 0u) == 0) {
    goto L175;
  }
  v796 = 1u;
  goto L176;
L175:;
  v796 = static_cast<uint64_t>(ps_s64(frame[157]) > ps_s64(frame[158]));
L176:;
  if (static_cast<uint64_t>(v796 != 0u) != 0) {
    goto L179;
  }
  v804 = static_cast<uint64_t>(ps_s64(frame[158]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v804 == 0) {
    goto L180;
  }
L179:;
  frame[178] = 0u;
  ps_f47(rt, frame[178]);
L180:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L183;
  }
  v816 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[158]));
  if (v816 == 0) {
    goto L184;
  }
L183:;
  ps_f47(rt, frame[5]);
L184:;
  frame[183] = (frame[159] + (frame[5] * 16u));
  frame[186] = 0u;
  *PS_R(frame[183]) = frame[186];
  frame[194] = (frame[0] + 496u);
  (void)*PS_R(frame[194]);
  frame[190] = *PS_R((frame[194] + 16u));
  frame[191] = *PS_R((frame[194] + 32u));
  frame[192] = *PS_R((frame[194] + 48u));
  (void)*PS_R((frame[194] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[190]) < ps_s64(0u)) == 0) {
    goto L187;
  }
  v867 = 1u;
  goto L188;
L187:;
  v867 = static_cast<uint64_t>(ps_s64(frame[191]) < ps_s64(0u));
L188:;
  if (static_cast<uint64_t>(v867 != 0u) == 0) {
    goto L190;
  }
  v877 = 1u;
  goto L191;
L190:;
  v877 = static_cast<uint64_t>(ps_s64(frame[190]) > ps_s64(frame[191]));
L191:;
  if (static_cast<uint64_t>(v877 != 0u) != 0) {
    goto L194;
  }
  v885 = static_cast<uint64_t>(ps_s64(frame[191]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v885 == 0) {
    goto L195;
  }
L194:;
  frame[202] = 0u;
  ps_f47(rt, frame[202]);
L195:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L197;
  }
  v898 = 1u;
  goto L198;
L197:;
  v898 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[190]));
L198:;
  if (static_cast<uint64_t>(v898 != 0u) != 0) {
    goto L201;
  }
  v906 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[191]));
  if (v906 == 0) {
    goto L202;
  }
L201:;
  ps_f47(rt, frame[5]);
L202:;
  if (static_cast<uint64_t>(ps_s64(frame[190]) < ps_s64(0u)) == 0) {
    goto L204;
  }
  v919 = 1u;
  goto L205;
L204:;
  v919 = static_cast<uint64_t>(ps_s64(frame[191]) < ps_s64(0u));
L205:;
  if (static_cast<uint64_t>(v919 != 0u) == 0) {
    goto L207;
  }
  v929 = 1u;
  goto L208;
L207:;
  v929 = static_cast<uint64_t>(ps_s64(frame[190]) > ps_s64(frame[191]));
L208:;
  if (static_cast<uint64_t>(v929 != 0u) != 0) {
    goto L211;
  }
  v937 = static_cast<uint64_t>(ps_s64(frame[191]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v937 == 0) {
    goto L212;
  }
L211:;
  frame[211] = 0u;
  ps_f47(rt, frame[211]);
L212:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L215;
  }
  v949 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[191]));
  if (v949 == 0) {
    goto L216;
  }
L215:;
  ps_f47(rt, frame[5]);
L216:;
  frame[216] = (frame[192] + (frame[5] * 16u));
  frame[219] = 0u;
  *PS_R(frame[216]) = frame[219];
  frame[227] = (frame[0] + 576u);
  (void)*PS_R(frame[227]);
  frame[223] = *PS_R((frame[227] + 16u));
  frame[224] = *PS_R((frame[227] + 32u));
  frame[225] = *PS_R((frame[227] + 48u));
  (void)*PS_R((frame[227] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[223]) < ps_s64(0u)) == 0) {
    goto L219;
  }
  v1000 = 1u;
  goto L220;
L219:;
  v1000 = static_cast<uint64_t>(ps_s64(frame[224]) < ps_s64(0u));
L220:;
  if (static_cast<uint64_t>(v1000 != 0u) == 0) {
    goto L222;
  }
  v1010 = 1u;
  goto L223;
L222:;
  v1010 = static_cast<uint64_t>(ps_s64(frame[223]) > ps_s64(frame[224]));
L223:;
  if (static_cast<uint64_t>(v1010 != 0u) != 0) {
    goto L226;
  }
  v1018 = static_cast<uint64_t>(ps_s64(frame[224]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1018 == 0) {
    goto L227;
  }
L226:;
  frame[235] = 0u;
  ps_f47(rt, frame[235]);
L227:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L229;
  }
  v1031 = 1u;
  goto L230;
L229:;
  v1031 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[223]));
L230:;
  if (static_cast<uint64_t>(v1031 != 0u) != 0) {
    goto L233;
  }
  v1039 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[224]));
  if (v1039 == 0) {
    goto L234;
  }
L233:;
  ps_f47(rt, frame[5]);
L234:;
  if (static_cast<uint64_t>(ps_s64(frame[223]) < ps_s64(0u)) == 0) {
    goto L236;
  }
  v1052 = 1u;
  goto L237;
L236:;
  v1052 = static_cast<uint64_t>(ps_s64(frame[224]) < ps_s64(0u));
L237:;
  if (static_cast<uint64_t>(v1052 != 0u) == 0) {
    goto L239;
  }
  v1062 = 1u;
  goto L240;
L239:;
  v1062 = static_cast<uint64_t>(ps_s64(frame[223]) > ps_s64(frame[224]));
L240:;
  if (static_cast<uint64_t>(v1062 != 0u) != 0) {
    goto L243;
  }
  v1070 = static_cast<uint64_t>(ps_s64(frame[224]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1070 == 0) {
    goto L244;
  }
L243:;
  frame[244] = 0u;
  ps_f47(rt, frame[244]);
L244:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L247;
  }
  v1082 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[224]));
  if (v1082 == 0) {
    goto L248;
  }
L247:;
  ps_f47(rt, frame[5]);
L248:;
  frame[249] = (frame[225] + (frame[5] * 16u));
  *PS_R(frame[249]) = frame[3];
  frame[260] = (frame[0] + 176u);
  (void)*PS_R(frame[260]);
  frame[256] = *PS_R((frame[260] + 16u));
  frame[257] = *PS_R((frame[260] + 32u));
  frame[258] = *PS_R((frame[260] + 48u));
  (void)*PS_R((frame[260] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[256]) < ps_s64(0u)) == 0) {
    goto L251;
  }
  v1132 = 1u;
  goto L252;
L251:;
  v1132 = static_cast<uint64_t>(ps_s64(frame[257]) < ps_s64(0u));
L252:;
  if (static_cast<uint64_t>(v1132 != 0u) == 0) {
    goto L254;
  }
  v1142 = 1u;
  goto L255;
L254:;
  v1142 = static_cast<uint64_t>(ps_s64(frame[256]) > ps_s64(frame[257]));
L255:;
  if (static_cast<uint64_t>(v1142 != 0u) != 0) {
    goto L258;
  }
  v1150 = static_cast<uint64_t>(ps_s64(frame[257]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1150 == 0) {
    goto L259;
  }
L258:;
  frame[268] = 0u;
  ps_f47(rt, frame[268]);
L259:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L261;
  }
  v1163 = 1u;
  goto L262;
L261:;
  v1163 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[256]));
L262:;
  if (static_cast<uint64_t>(v1163 != 0u) != 0) {
    goto L265;
  }
  v1171 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[257]));
  if (v1171 == 0) {
    goto L266;
  }
L265:;
  ps_f47(rt, frame[5]);
L266:;
  if (static_cast<uint64_t>(ps_s64(frame[256]) < ps_s64(0u)) == 0) {
    goto L268;
  }
  v1184 = 1u;
  goto L269;
L268:;
  v1184 = static_cast<uint64_t>(ps_s64(frame[257]) < ps_s64(0u));
L269:;
  if (static_cast<uint64_t>(v1184 != 0u) == 0) {
    goto L271;
  }
  v1194 = 1u;
  goto L272;
L271:;
  v1194 = static_cast<uint64_t>(ps_s64(frame[256]) > ps_s64(frame[257]));
L272:;
  if (static_cast<uint64_t>(v1194 != 0u) != 0) {
    goto L275;
  }
  v1202 = static_cast<uint64_t>(ps_s64(frame[257]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1202 == 0) {
    goto L276;
  }
L275:;
  frame[277] = 0u;
  ps_f47(rt, frame[277]);
L276:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) != 0) {
    goto L279;
  }
  v1214 = static_cast<uint64_t>(ps_s64(frame[5]) >= ps_s64(frame[257]));
  if (v1214 == 0) {
    goto L280;
  }
L279:;
  ps_f47(rt, frame[5]);
L280:;
  frame[282] = (frame[258] + (frame[5] * 16u));
  v1223 = ps_f44(rt);
  frame[285] = (v1223 + *PS_R((frame[4] + 80u)));
  *PS_R(frame[282]) = frame[285];
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/open_slot");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f31(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[137] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 137, (address))
#define PS_FRAME_ARGS frame, psBase, 137
  uint64_t v9, v220, v229, v240, v253, v273, v287, v317, v326, v337, v350, v369, v480, v489, v500, v513;
  uint64_t v533, v547, v577, v586, v597, v610, v629, v740, v749, v760, v773, v793, v807, v837, v846, v857;
  uint64_t v870, v889, v914, v915;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 137;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 137, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = 4u;
  frame[9] = PS_L(5);
  frame[11] = frame[2];
  v9 = ps_f35(rt, frame[11], PS_L(13));
  frame[17] = v9;
  frame[10] = frame[17];
  frame[18] = PS_L(5);
  PS_COPY_FIELDS(frame[18], frame[10], 0u, 0u, 16u, 5u);
  frame[19] = 1u;
  frame[23] = frame[0];
  frame[22] = (frame[23] + 16u);
  frame[24] = frame[1];
  frame[25] = *PS_R((frame[22] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[24]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L2:;
  if (static_cast<uint64_t>(ps_s64(frame[24]) >= ps_s64(frame[25])) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  frame[26] = *PS_R((frame[22] + 48u));
  frame[20] = *PS_R((frame[26] + (frame[24] * 16u)));
  frame[30] = frame[0];
  frame[29] = (frame[30] + 416u);
  frame[31] = frame[1];
  frame[32] = *PS_R((frame[29] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[31]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[31]) >= ps_s64(frame[32])) == 0) {
    goto L8;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  frame[33] = *PS_R((frame[29] + 48u));
  frame[27] = *PS_R((frame[33] + (frame[31] * 16u)));
  frame[34] = frame[9];
  frame[36] = frame[3];
  frame[35] = *PS_R((frame[36] + 96u));
  ps_f32(rt, frame[20], frame[27], frame[34], frame[35]);
  frame[39] = 4u;
  frame[38] = PS_L(40);
  frame[45] = frame[0];
  frame[44] = (frame[45] + 96u);
  frame[46] = PS_L(40);
  PS_COPY_FIELDS(frame[46], frame[44], 0u, 0u, 16u, 5u);
  frame[47] = frame[1];
  frame[48] = 0u;
  frame[49] = frame[38];
  frame[50] = frame[47];
  frame[51] = frame[49];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[51] + 16u))) < ps_s64(0u)) == 0) {
    goto L10;
  }
  v220 = 1u;
  goto L11;
L10:;
  v220 = static_cast<uint64_t>(ps_s64(*PS_R((frame[51] + 32u))) < ps_s64(0u));
L11:;
  if (static_cast<uint64_t>(v220 != 0u) == 0) {
    goto L13;
  }
  v240 = 1u;
  goto L14;
L13:;
  v229 = *PS_R((frame[51] + 16u));
  v240 = static_cast<uint64_t>(ps_s64(v229) > ps_s64(*PS_R((frame[51] + 32u))));
L14:;
  if (static_cast<uint64_t>(v240 != 0u) != 0) {
    goto L17;
  }
  v253 = static_cast<uint64_t>(ps_s64(*PS_R((frame[51] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v253 == 0) {
    goto L18;
  }
L17:;
  frame[52] = 0u;
  ps_f47(rt, frame[52]);
L18:;
  if (static_cast<uint64_t>(ps_s64(frame[50]) < ps_s64(0u)) == 0) {
    goto L20;
  }
  v273 = 1u;
  goto L21;
L20:;
  v273 = static_cast<uint64_t>(ps_s64(frame[50]) >= ps_s64(*PS_R((frame[49] + 16u))));
L21:;
  if (static_cast<uint64_t>(v273 != 0u) != 0) {
    goto L24;
  }
  v287 = static_cast<uint64_t>(ps_s64(frame[50]) >= ps_s64(*PS_R((frame[49] + 32u))));
  if (v287 == 0) {
    goto L25;
  }
L24:;
  frame[53] = frame[50];
  ps_f47(rt, frame[53]);
L25:;
  frame[54] = frame[38];
  frame[55] = frame[47];
  frame[56] = 0u;
  frame[57] = frame[54];
  frame[58] = frame[55];
  frame[59] = 0u;
  frame[60] = frame[57];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[60] + 16u))) < ps_s64(0u)) == 0) {
    goto L27;
  }
  v317 = 1u;
  goto L28;
L27:;
  v317 = static_cast<uint64_t>(ps_s64(*PS_R((frame[60] + 32u))) < ps_s64(0u));
L28:;
  if (static_cast<uint64_t>(v317 != 0u) == 0) {
    goto L30;
  }
  v337 = 1u;
  goto L31;
L30:;
  v326 = *PS_R((frame[60] + 16u));
  v337 = static_cast<uint64_t>(ps_s64(v326) > ps_s64(*PS_R((frame[60] + 32u))));
L31:;
  if (static_cast<uint64_t>(v337 != 0u) != 0) {
    goto L34;
  }
  v350 = static_cast<uint64_t>(ps_s64(*PS_R((frame[60] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v350 == 0) {
    goto L35;
  }
L34:;
  frame[61] = 0u;
  ps_f47(rt, frame[61]);
L35:;
  if (static_cast<uint64_t>(ps_s64(frame[58]) < ps_s64(0u)) != 0) {
    goto L38;
  }
  v369 = static_cast<uint64_t>(ps_s64(frame[58]) >= ps_s64(*PS_R((frame[57] + 32u))));
  if (v369 == 0) {
    goto L39;
  }
L38:;
  frame[62] = frame[58];
  ps_f47(rt, frame[62]);
L39:;
  frame[64] = frame[57];
  frame[63] = *PS_R((frame[64] + 48u));
  frame[65] = frame[58];
  frame[66] = 0u;
  frame[66] = (frame[63] + (frame[65] * 16u));
  frame[59] = frame[66];
  frame[67] = frame[59];
  frame[68] = frame[67];
  frame[56] = frame[68];
  frame[48] = frame[56];
  frame[37] = frame[48];
  frame[69] = 2u;
  *PS_R(frame[37]) = frame[69];
  frame[72] = 4u;
  frame[71] = PS_L(73);
  frame[78] = frame[0];
  frame[77] = (frame[78] + 256u);
  frame[79] = PS_L(73);
  PS_COPY_FIELDS(frame[79], frame[77], 0u, 0u, 16u, 5u);
  frame[80] = frame[1];
  frame[81] = 0u;
  frame[82] = frame[71];
  frame[83] = frame[80];
  frame[84] = frame[82];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[84] + 16u))) < ps_s64(0u)) == 0) {
    goto L45;
  }
  v480 = 1u;
  goto L46;
L45:;
  v480 = static_cast<uint64_t>(ps_s64(*PS_R((frame[84] + 32u))) < ps_s64(0u));
L46:;
  if (static_cast<uint64_t>(v480 != 0u) == 0) {
    goto L48;
  }
  v500 = 1u;
  goto L49;
L48:;
  v489 = *PS_R((frame[84] + 16u));
  v500 = static_cast<uint64_t>(ps_s64(v489) > ps_s64(*PS_R((frame[84] + 32u))));
L49:;
  if (static_cast<uint64_t>(v500 != 0u) != 0) {
    goto L52;
  }
  v513 = static_cast<uint64_t>(ps_s64(*PS_R((frame[84] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v513 == 0) {
    goto L53;
  }
L52:;
  frame[85] = 0u;
  ps_f47(rt, frame[85]);
L53:;
  if (static_cast<uint64_t>(ps_s64(frame[83]) < ps_s64(0u)) == 0) {
    goto L55;
  }
  v533 = 1u;
  goto L56;
L55:;
  v533 = static_cast<uint64_t>(ps_s64(frame[83]) >= ps_s64(*PS_R((frame[82] + 16u))));
L56:;
  if (static_cast<uint64_t>(v533 != 0u) != 0) {
    goto L59;
  }
  v547 = static_cast<uint64_t>(ps_s64(frame[83]) >= ps_s64(*PS_R((frame[82] + 32u))));
  if (v547 == 0) {
    goto L60;
  }
L59:;
  frame[86] = frame[83];
  ps_f47(rt, frame[86]);
L60:;
  frame[87] = frame[71];
  frame[88] = frame[80];
  frame[89] = 0u;
  frame[90] = frame[87];
  frame[91] = frame[88];
  frame[92] = 0u;
  frame[93] = frame[90];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[93] + 16u))) < ps_s64(0u)) == 0) {
    goto L62;
  }
  v577 = 1u;
  goto L63;
L62:;
  v577 = static_cast<uint64_t>(ps_s64(*PS_R((frame[93] + 32u))) < ps_s64(0u));
L63:;
  if (static_cast<uint64_t>(v577 != 0u) == 0) {
    goto L65;
  }
  v597 = 1u;
  goto L66;
L65:;
  v586 = *PS_R((frame[93] + 16u));
  v597 = static_cast<uint64_t>(ps_s64(v586) > ps_s64(*PS_R((frame[93] + 32u))));
L66:;
  if (static_cast<uint64_t>(v597 != 0u) != 0) {
    goto L69;
  }
  v610 = static_cast<uint64_t>(ps_s64(*PS_R((frame[93] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v610 == 0) {
    goto L70;
  }
L69:;
  frame[94] = 0u;
  ps_f47(rt, frame[94]);
L70:;
  if (static_cast<uint64_t>(ps_s64(frame[91]) < ps_s64(0u)) != 0) {
    goto L73;
  }
  v629 = static_cast<uint64_t>(ps_s64(frame[91]) >= ps_s64(*PS_R((frame[90] + 32u))));
  if (v629 == 0) {
    goto L74;
  }
L73:;
  frame[95] = frame[91];
  ps_f47(rt, frame[95]);
L74:;
  frame[97] = frame[90];
  frame[96] = *PS_R((frame[97] + 48u));
  frame[98] = frame[91];
  frame[99] = 0u;
  frame[99] = (frame[96] + (frame[98] * 16u));
  frame[92] = frame[99];
  frame[100] = frame[92];
  frame[101] = frame[100];
  frame[89] = frame[101];
  frame[81] = frame[89];
  frame[70] = frame[81];
  frame[102] = 0u;
  *PS_R(frame[70]) = frame[102];
  frame[105] = 4u;
  frame[104] = PS_L(106);
  frame[111] = frame[0];
  frame[110] = (frame[111] + 176u);
  frame[112] = PS_L(106);
  PS_COPY_FIELDS(frame[112], frame[110], 0u, 0u, 16u, 5u);
  frame[113] = frame[1];
  frame[114] = 0u;
  frame[115] = frame[104];
  frame[116] = frame[113];
  frame[117] = frame[115];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[117] + 16u))) < ps_s64(0u)) == 0) {
    goto L80;
  }
  v740 = 1u;
  goto L81;
L80:;
  v740 = static_cast<uint64_t>(ps_s64(*PS_R((frame[117] + 32u))) < ps_s64(0u));
L81:;
  if (static_cast<uint64_t>(v740 != 0u) == 0) {
    goto L83;
  }
  v760 = 1u;
  goto L84;
L83:;
  v749 = *PS_R((frame[117] + 16u));
  v760 = static_cast<uint64_t>(ps_s64(v749) > ps_s64(*PS_R((frame[117] + 32u))));
L84:;
  if (static_cast<uint64_t>(v760 != 0u) != 0) {
    goto L87;
  }
  v773 = static_cast<uint64_t>(ps_s64(*PS_R((frame[117] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v773 == 0) {
    goto L88;
  }
L87:;
  frame[118] = 0u;
  ps_f47(rt, frame[118]);
L88:;
  if (static_cast<uint64_t>(ps_s64(frame[116]) < ps_s64(0u)) == 0) {
    goto L90;
  }
  v793 = 1u;
  goto L91;
L90:;
  v793 = static_cast<uint64_t>(ps_s64(frame[116]) >= ps_s64(*PS_R((frame[115] + 16u))));
L91:;
  if (static_cast<uint64_t>(v793 != 0u) != 0) {
    goto L94;
  }
  v807 = static_cast<uint64_t>(ps_s64(frame[116]) >= ps_s64(*PS_R((frame[115] + 32u))));
  if (v807 == 0) {
    goto L95;
  }
L94:;
  frame[119] = frame[116];
  ps_f47(rt, frame[119]);
L95:;
  frame[120] = frame[104];
  frame[121] = frame[113];
  frame[122] = 0u;
  frame[123] = frame[120];
  frame[124] = frame[121];
  frame[125] = 0u;
  frame[126] = frame[123];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[126] + 16u))) < ps_s64(0u)) == 0) {
    goto L97;
  }
  v837 = 1u;
  goto L98;
L97:;
  v837 = static_cast<uint64_t>(ps_s64(*PS_R((frame[126] + 32u))) < ps_s64(0u));
L98:;
  if (static_cast<uint64_t>(v837 != 0u) == 0) {
    goto L100;
  }
  v857 = 1u;
  goto L101;
L100:;
  v846 = *PS_R((frame[126] + 16u));
  v857 = static_cast<uint64_t>(ps_s64(v846) > ps_s64(*PS_R((frame[126] + 32u))));
L101:;
  if (static_cast<uint64_t>(v857 != 0u) != 0) {
    goto L104;
  }
  v870 = static_cast<uint64_t>(ps_s64(*PS_R((frame[126] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v870 == 0) {
    goto L105;
  }
L104:;
  frame[127] = 0u;
  ps_f47(rt, frame[127]);
L105:;
  if (static_cast<uint64_t>(ps_s64(frame[124]) < ps_s64(0u)) != 0) {
    goto L108;
  }
  v889 = static_cast<uint64_t>(ps_s64(frame[124]) >= ps_s64(*PS_R((frame[123] + 32u))));
  if (v889 == 0) {
    goto L109;
  }
L108:;
  frame[128] = frame[124];
  ps_f47(rt, frame[128]);
L109:;
  frame[130] = frame[123];
  frame[129] = *PS_R((frame[130] + 48u));
  frame[131] = frame[124];
  frame[132] = 0u;
  frame[132] = (frame[129] + (frame[131] * 16u));
  frame[125] = frame[132];
  frame[133] = frame[125];
  frame[134] = frame[133];
  frame[122] = frame[134];
  frame[114] = frame[122];
  frame[103] = frame[114];
  v914 = ps_f44(rt);
  v915 = ps_f26(rt);
  frame[135] = (v914 + v915);
  *PS_R(frame[103]) = frame[135];
  if (frame[19] == 0) {
    goto L115;
  }
  frame[19] = 0u;
  frame[136] = frame[9];
  ps_f93(rt, frame[136]);
L115:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/reject_slot");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f32(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[53] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 53, (address))
#define PS_FRAME_ARGS frame, psBase, 53
  uint64_t v15, v130, v140, v141, v151, v152, v159, v171, v182;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 53;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 53, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) > ps_s64(0u)) == 0) {
    goto L7;
  }
  frame[4] = frame[1];
  frame[6] = 2u;
  frame[5] = PS_L(7);
  frame[11] = frame[2];
  v15 = ps_f61(rt, frame[11], PS_L(13));
  frame[15] = v15;
  frame[10] = frame[15];
  frame[16] = 0u;
  frame[17] = 2u;
  frame[20] = PS_L(18);
  frame[23] = frame[10];
  frame[22] = *PS_R((frame[23] + 16u));
  frame[25] = frame[10];
  frame[24] = *PS_R((frame[25] + 32u));
  frame[26] = 0u;
  frame[27] = 2u;
  frame[30] = PS_L(28);
  frame[32] = 2u;
  frame[33] = frame[22];
  frame[34] = frame[24];
  frame[31] = PS_L(33);
  frame[35] = PS_L(28);
  PS_COPY_FIELDS(frame[35], frame[31], 0u, 0u, 16u, 3u);
  frame[26] = frame[30];
  frame[21] = frame[26];
  frame[36] = PS_L(18);
  PS_COPY_FIELDS(frame[36], frame[21], 0u, 0u, 16u, 3u);
  frame[16] = frame[20];
  frame[9] = frame[16];
  frame[37] = PS_L(7);
  PS_COPY_FIELDS(frame[37], frame[9], 0u, 0u, 16u, 3u);
  frame[38] = frame[3];
  frame[39] = 0u;
  v130 = frame[4];
  frame[40] = frame[5];
  frame[41] = 0u;
  frame[42] = frame[40];
  frame[41] = *PS_R((frame[42] + 16u));
  v140 = v130;
  v141 = frame[41];
  frame[43] = frame[5];
  frame[44] = 0u;
  frame[45] = frame[43];
  frame[44] = *PS_R((frame[45] + 32u));
  v151 = v140;
  v152 = v141;
  {
    const uint64_t h0 = v151, h1 = v152, h2 = frame[44], h3 = frame[38];
    v159 = static_cast<uint64_t>(::tls_send(static_cast<int32_t>(h0), ps_host_bytes(rt, h1, h2), h2, static_cast<int32_t>(h3)));
  }
  frame[39] = v159;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L7:;
  frame[46] = frame[0];
  frame[48] = frame[2];
  frame[47] = *PS_R((frame[48] + 48u));
  frame[50] = frame[2];
  v171 = ps_f55(rt, frame[50]);
  frame[49] = v171;
  frame[51] = frame[3];
  frame[52] = 0u;
  {
    const uint64_t h0 = frame[46], h1 = frame[47], h2 = frame[49], h3 = frame[51];
    v182 = static_cast<uint64_t>(::net_send(static_cast<int32_t>(h0), ps_host_bytes(rt, h1, h2), h2, static_cast<int32_t>(h3)));
  }
  frame[52] = v182;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/send_text");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f33(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[32] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v17, v66, v74, v84, v96, v115, v128, v148, v156, v166, v178, v196;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 32;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v17 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 16u))));
  if (v17 == 0) {
    goto L4;
  }
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L4:;
  frame[4] = *PS_R((frame[0] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[4])) == 0) {
    goto L8;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  frame[5] = *PS_R((frame[0] + 48u));
  frame[6] = static_cast<uint64_t>(ps_load_u8(rt, frame, 0, 0, (frame[5] + frame[1])) == 2u);
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) < ps_s64(0u)) == 0) {
    goto L10;
  }
  v66 = 1u;
  goto L11;
L10:;
  v66 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) < ps_s64(0u));
L11:;
  if (static_cast<uint64_t>(v66 != 0u) == 0) {
    goto L13;
  }
  v84 = 1u;
  goto L14;
L13:;
  v74 = *PS_R((frame[0] + 16u));
  v84 = static_cast<uint64_t>(ps_s64(v74) > ps_s64(*PS_R((frame[0] + 32u))));
L14:;
  if (static_cast<uint64_t>(v84 != 0u) != 0) {
    goto L17;
  }
  v96 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v96 == 0) {
    goto L18;
  }
L17:;
  frame[14] = 0u;
  ps_f47(rt, frame[14]);
L18:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L20;
  }
  v115 = 1u;
  goto L21;
L20:;
  v115 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 16u))));
L21:;
  if (static_cast<uint64_t>(v115 != 0u) != 0) {
    goto L24;
  }
  v128 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 32u))));
  if (v128 == 0) {
    goto L25;
  }
L24:;
  ps_f47(rt, frame[1]);
L25:;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) < ps_s64(0u)) == 0) {
    goto L27;
  }
  v148 = 1u;
  goto L28;
L27:;
  v148 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) < ps_s64(0u));
L28:;
  if (static_cast<uint64_t>(v148 != 0u) == 0) {
    goto L30;
  }
  v166 = 1u;
  goto L31;
L30:;
  v156 = *PS_R((frame[0] + 16u));
  v166 = static_cast<uint64_t>(ps_s64(v156) > ps_s64(*PS_R((frame[0] + 32u))));
L31:;
  if (static_cast<uint64_t>(v166 != 0u) != 0) {
    goto L34;
  }
  v178 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v178 == 0) {
    goto L35;
  }
L34:;
  frame[23] = 0u;
  ps_f47(rt, frame[23]);
L35:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L38;
  }
  v196 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 32u))));
  if (v196 == 0) {
    goto L39;
  }
L38:;
  ps_f47(rt, frame[1]);
L39:;
  frame[25] = *PS_R((frame[0] + 48u));
  frame[28] = (frame[25] + frame[1]);
  frame[31] = 0u;
  (void)(ps_store_u8(rt, frame, 0, 0, frame[28], frame[31]));
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[6])));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/server/take_ready");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f34(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[35] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v73, v132, v140, v150, v162, v181, v194, v214, v222, v232, v244, v262;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 35;
  frame[1] = a1;
  frame[0] = a0;
L1:;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) <= ps_s64(frame[1])) == 0) {
    goto L18;
  }
  frame[3] = 0u;
  frame[4] = *PS_R((frame[0] + 16u));
  frame[5] = *PS_R((frame[0] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[4]) < ps_s64(0u)) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[4]) > ps_s64(frame[5])) == 0) {
    goto L8;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  if (static_cast<uint64_t>(ps_s64(frame[5]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L10;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L10:;
  if (static_cast<uint64_t>(frame[4] == frame[5]) == 0) {
    goto L17;
  }
  if (static_cast<uint64_t>(ps_s64(frame[5]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L13;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L13:;
  if (static_cast<uint64_t>(frame[5] == 0u) == 0) {
    goto L15;
  }
  frame[6] = 1u;
  goto L16;
L15:;
  frame[6] = (frame[5] + frame[5]);
L16:;
  frame[7] = (frame[0] + 48u);
  v73 = ps_heap_realloc(rt, *PS_R((frame[0] + 48u)), frame[6]);
  frame[8] = v73;
  *PS_R(frame[7]) = frame[8];
  *PS_R((frame[0] + 32u)) = frame[6];
  frame[9] = 1u;
  *PS_R((frame[0] + 64u)) = frame[9];
L17:;
  (void)(ps_store_u8(rt, frame, 0, 0, (*PS_R((frame[0] + 48u)) + frame[4]), frame[3]));
  *PS_R((frame[0] + 16u)) = (frame[4] + 1u);
  goto L1;
L18:;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) < ps_s64(0u)) == 0) {
    goto L20;
  }
  v132 = 1u;
  goto L21;
L20:;
  v132 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) < ps_s64(0u));
L21:;
  if (static_cast<uint64_t>(v132 != 0u) == 0) {
    goto L23;
  }
  v150 = 1u;
  goto L24;
L23:;
  v140 = *PS_R((frame[0] + 16u));
  v150 = static_cast<uint64_t>(ps_s64(v140) > ps_s64(*PS_R((frame[0] + 32u))));
L24:;
  if (static_cast<uint64_t>(v150 != 0u) != 0) {
    goto L27;
  }
  v162 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v162 == 0) {
    goto L28;
  }
L27:;
  frame[17] = 0u;
  ps_f47(rt, frame[17]);
L28:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L30;
  }
  v181 = 1u;
  goto L31;
L30:;
  v181 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 16u))));
L31:;
  if (static_cast<uint64_t>(v181 != 0u) != 0) {
    goto L34;
  }
  v194 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 32u))));
  if (v194 == 0) {
    goto L35;
  }
L34:;
  ps_f47(rt, frame[1]);
L35:;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) < ps_s64(0u)) == 0) {
    goto L37;
  }
  v214 = 1u;
  goto L38;
L37:;
  v214 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) < ps_s64(0u));
L38:;
  if (static_cast<uint64_t>(v214 != 0u) == 0) {
    goto L40;
  }
  v232 = 1u;
  goto L41;
L40:;
  v222 = *PS_R((frame[0] + 16u));
  v232 = static_cast<uint64_t>(ps_s64(v222) > ps_s64(*PS_R((frame[0] + 32u))));
L41:;
  if (static_cast<uint64_t>(v232 != 0u) != 0) {
    goto L44;
  }
  v244 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v244 == 0) {
    goto L45;
  }
L44:;
  frame[26] = 0u;
  ps_f47(rt, frame[26]);
L45:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L48;
  }
  v262 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 32u))));
  if (v262 == 0) {
    goto L49;
  }
L48:;
  ps_f47(rt, frame[1]);
L49:;
  frame[28] = *PS_R((frame[0] + 48u));
  frame[31] = (frame[28] + frame[1]);
  frame[34] = 1u;
  (void)(ps_store_u8(rt, frame, 0, 0, frame[31], frame[34]));
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/watch_socket");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f35(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[15] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 15, (address))
#define PS_FRAME_ARGS frame, psBase, 15
  uint64_t v8, v74, v76, v81;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 15;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 15, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = 4u;
  frame[7] = PS_L(3);
  frame[3] = 0u;
  frame[4] = 0u;
  v8 = ps_text_alloc(rt, 0u);
  frame[5] = v8;
  frame[6] = 0u;
  frame[8] = 1u;
  frame[9] = frame[7];
  frame[10] = frame[0];
  ps_f14(rt, frame[9], frame[10]);
  frame[11] = frame[7];
  frame[12] = 51u;
  ps_f49(rt, frame[11], frame[12]);
  frame[8] = 0u;
  frame[13] = frame[7];
  PS_COPY_FIELDS(frame[1], frame[13], 0u, 0u, 16u, 5u);
  v74 = frame[1];
  if (frame[8] == 0) {
    v81 = v74;
    goto L2;
  }
  v76 = v74;
  frame[8] = 0u;
  frame[14] = frame[7];
  ps_f93(rt, frame[14]);
  v81 = v76;
L2:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return v81;
  ps_fault("missing return in IR function /std/http/statusResponse");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f36(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0;
  uint64_t v5;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 2;
  l1 = a1;
  l0 = a0;
  v5 = static_cast<uint64_t>(static_cast<int64_t>(::net_accept(static_cast<int32_t>(l0), static_cast<int32_t>(l1))));
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v5)));
  ps_fault("missing return in IR function /std/net/accept");
}

uint64_t ps_f37(Rt &rt) {
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xfffffffffffffffd))));
  ps_fault("missing return in IR function /std/net/againCode");
}

uint64_t ps_f38(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v3;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  v3 = static_cast<uint64_t>(static_cast<int64_t>(::net_close(static_cast<int32_t>(l0))));
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v3)));
  ps_fault("missing return in IR function /std/net/close");
}

uint64_t ps_f39(Rt &rt) {
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xfffffffffffffffc))));
  ps_fault("missing return in IR function /std/net/interruptedCode");
}

uint64_t ps_f40(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v3;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  v3 = static_cast<uint64_t>(static_cast<int64_t>(::net_port(static_cast<int32_t>(l0))));
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v3)));
  ps_fault("missing return in IR function /std/net/localPort");
}

uint64_t ps_f41(Rt &rt) {
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
  ps_fault("missing return in IR function /std/net/timeoutCode");
}

uint64_t ps_f42(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v3;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  v3 = static_cast<uint64_t>(static_cast<int64_t>(::tls_close(static_cast<int32_t>(l0))));
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v3)));
  ps_fault("missing return in IR function /std/net/tls/tlsClose");
}

uint64_t ps_f43(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[10] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v8, v17, v21, v24;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 10;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  v8 = *PS_R((frame[0] + 48u));
  v17 = ps_host_text_result(rt, ::ps_os_env_or(ps_host_text_arg(rt, ps_strings, PsStringCount, v8), ps_host_text_arg(rt, ps_strings, PsStringCount, *PS_R((frame[1] + 48u)))));
  frame[4] = v17;
  frame[5] = 4u;
  {
    const uint64_t targs[] = {0, frame[4]};
    v21 = ps_text_call(rt, "__pstext_length", targs + 1);
  }
  frame[6] = v21;
  {
    const uint64_t targs[] = {0, frame[4]};
    v24 = ps_text_call(rt, "__pstext_usable", targs + 1);
  }
  frame[7] = v24;
  frame[9] = static_cast<uint64_t>(frame[4] != 0u);
  *PS_R(frame[2]) = frame[5];
  *PS_R((frame[2] + 16u)) = frame[6];
  *PS_R((frame[2] + 32u)) = frame[7];
  *PS_R((frame[2] + 48u)) = frame[4];
  *PS_R((frame[2] + 64u)) = frame[9];
  {
    const uint64_t psResult = frame[2];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/os/envOr");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f44(Rt &rt) {
  uint64_t v0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  v0 = static_cast<uint64_t>(::ps_os_monotonic_ms());
  --rt.depth;
  return v0;
  ps_fault("missing return in IR function /std/os/monotonicMs");
}

uint64_t ps_f45(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[15] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v10, v30, v40;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 15;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  v10 = static_cast<uint64_t>(::ps_os_file_size(ps_host_text_arg(rt, ps_strings, PsStringCount, *PS_R((frame[0] + 48u)))));
  frame[3] = v10;
  if (static_cast<uint64_t>(ps_s64(frame[3]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[3]))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  if (static_cast<uint64_t>(ps_s64(frame[3]) > ps_s64(frame[2])) == 0) {
    goto L4;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xfffffffffffffffe))));
L4:;
  frame[4] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[3])));
  ps_f54(rt, frame[1]);
  ps_f60(rt, frame[1], frame[4]);
  v30 = *PS_R((frame[0] + 48u));
  {
    const uint64_t h0 = v30, h1 = *PS_R((frame[1] + 48u)), h2 = frame[4];
    v40 = static_cast<uint64_t>(::ps_os_read_file(ps_host_text_arg(rt, ps_strings, PsStringCount, h0), ps_host_bytes(rt, h1, h2), h2));
  }
  frame[9] = v40;
  if (static_cast<uint64_t>(ps_s64(frame[9]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[9]))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[11] = (frame[1] + 16u);
  frame[12] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[9])));
  *PS_R(frame[11]) = frame[12];
  frame[14] = 0u;
  ps_f59(rt, frame[1], frame[14]);
  ps_f100(rt, frame[1]);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
  ps_fault("missing return in IR function /std/os/readFile");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f46(Rt &rt) {
  uint64_t v0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  v0 = (::ps_os_stop_requested()) ? 1u : 0u;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v0)));
  ps_fault("missing return in IR function /std/os/stopRequested");
}

uint64_t ps_f47(Rt &rt, uint64_t a0) {
  uint64_t frame[6] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 6, (address))
#define PS_FRAME_ARGS frame, psBase, 6
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 6, frame};
  frame[0] = a0;
  frame[1] = 0u;
  frame[2] = PS_L(2);
  frame[3] = frame[2];
  frame[4] = frame[0];
  frame[5] = *PS_R(frame[3]);
  if (static_cast<uint64_t>(ps_s64(frame[4]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L2:;
  if (static_cast<uint64_t>(ps_s64(frame[4]) >= ps_s64(frame[5])) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  (void)*PS_R((frame[3] + ((frame[4] + 1u) * 16u)));
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/panic/panic");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f48(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[17] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v15, v46;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 17;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) > ps_s64(0u)) == 0) {
    goto L2;
  }
  v15 = *PS_R((frame[0] + 48u));
  ps_text_move(rt, frame[1], v15, *PS_R((frame[0] + 16u)));
L2:;
  if (*PS_R((frame[0] + 64u)) == 0) {
    goto L4;
  }
  ps_text_free(rt, *PS_R((frame[0] + 48u)));
L4:;
  frame[8] = (frame[0] + 48u);
  *PS_R(frame[8]) = frame[1];
  frame[11] = (frame[0] + 32u);
  v46 = ps_f65(rt, frame[1]);
  frame[12] = v46;
  *PS_R(frame[11]) = frame[12];
  frame[15] = (frame[0] + 64u);
  frame[16] = 1u;
  *PS_R(frame[15]) = frame[16];
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/adoptBlock");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f49(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[19] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v3, v23, v26;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 19;
  frame[1] = a1;
  frame[0] = a0;
  v3 = static_cast<uint64_t>(ps_string(ps_strings, PsStringCount, frame[1]).size);
  frame[2] = v3;
  if (static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(0u)) == 0) {
    goto L3;
  }
  ps_f57(rt, frame[0], frame[2]);
  frame[5] = *PS_R((frame[0] + 48u));
  frame[7] = *PS_R((frame[0] + 16u));
  frame[9] = (frame[5] + frame[7]);
  v23 = frame[9];
  v26 = ps_text_literal(rt, ps_strings, PsStringCount, frame[1]);
  ps_text_move(rt, v23, v26, frame[2]);
  frame[11] = (frame[0] + 16u);
  frame[12] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) + frame[2]))));
  *PS_R(frame[11]) = frame[12];
  frame[14] = *PS_R((frame[0] + 48u));
  frame[16] = *PS_R((frame[0] + 16u));
  frame[18] = 0u;
  ps_f67(rt, frame[14], frame[16], frame[18]);
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/append");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f50(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[22] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 22;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(0u)) == 0) {
    goto L3;
  }
  ps_f57(rt, frame[0], frame[2]);
  frame[6] = *PS_R((frame[0] + 48u));
  frame[8] = *PS_R((frame[0] + 16u));
  frame[10] = (frame[6] + frame[8]);
  ps_f64(rt, frame[10], frame[1], frame[2]);
  frame[14] = (frame[0] + 16u);
  frame[15] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) + frame[2]))));
  *PS_R(frame[14]) = frame[15];
  frame[17] = *PS_R((frame[0] + 48u));
  frame[19] = *PS_R((frame[0] + 16u));
  frame[21] = 0u;
  ps_f67(rt, frame[17], frame[19], frame[21]);
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/appendBytes");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f51(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[33] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v13, v36, v112;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 33;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(2u)) != 0) {
    goto L3;
  }
  v13 = static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(36u));
  if (v13 == 0) {
    goto L4;
  }
L3:;
  ps_f47(rt, frame[2]);
L4:;
  frame[6] = 1u;
  frame[7] = ps_div_u64(frame[1], frame[2]);
L5:;
  if (static_cast<uint64_t>(frame[7] != 0u) == 0) {
    goto L7;
  }
  frame[6] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[6] + 1u))));
  frame[7] = ps_div_u64(frame[7], frame[2]);
  goto L5;
L7:;
  if (frame[3] == 0) {
    goto L9;
  }
  v36 = 1u;
  goto L10;
L9:;
  v36 = 0u;
L10:;
  frame[8] = v36;
  frame[10] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[6] + frame[8]))));
  ps_f57(rt, frame[0], frame[10]);
  if (frame[3] == 0) {
    goto L12;
  }
  frame[11] = *PS_R((frame[0] + 48u));
  frame[13] = *PS_R((frame[0] + 16u));
  frame[15] = 45u;
  ps_f67(rt, frame[11], frame[13], frame[15]);
L12:;
  frame[16] = frame[1];
  frame[17] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[6] - 1u))));
L13:;
  if (static_cast<uint64_t>(ps_s64(frame[17]) >= ps_s64(0u)) == 0) {
    goto L18;
  }
  frame[18] = (frame[16] - (ps_div_u64(frame[16], frame[2]) * frame[2]));
  frame[16] = ps_div_u64(frame[16], frame[2]);
  frame[19] = *PS_R((frame[0] + 48u));
  frame[21] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) + frame[8])))) + frame[17]))));
  if (static_cast<uint64_t>(frame[18] < 10u) == 0) {
    goto L16;
  }
  v112 = ((48u + frame[18]) & UINT64_C(0xff));
  goto L17;
L16:;
  v112 = ((87u + frame[18]) & UINT64_C(0xff));
L17:;
  frame[23] = v112;
  ps_f67(rt, frame[19], frame[21], frame[23]);
  frame[17] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[17] - 1u))));
  goto L13;
L18:;
  frame[25] = (frame[0] + 16u);
  frame[26] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) + frame[6])))) + frame[8]))));
  *PS_R(frame[25]) = frame[26];
  frame[28] = *PS_R((frame[0] + 48u));
  frame[30] = *PS_R((frame[0] + 16u));
  frame[32] = 0u;
  ps_f67(rt, frame[28], frame[30], frame[32]);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/appendDigits");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f52(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  l1 = a1;
  l0 = a0;
  l4 = 10u;
  ps_f53(rt, l0, l1, l4);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/appendI64");
}

uint64_t ps_f53(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0;
  uint64_t v11;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  l3 = static_cast<uint64_t>(ps_s64(l1) < ps_s64(0u));
  if (l3 == 0) {
    goto L2;
  }
  v11 = (0u - l1);
  goto L3;
L2:;
  v11 = l1;
L3:;
  l5 = v11;
  ps_f51(rt, l0, l5, l2, l3);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/appendI64Radix");
}

uint64_t ps_f54(Rt &rt, uint64_t a0) {
  uint64_t frame[9] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 9;
  frame[0] = a0;
  frame[2] = (frame[0] + 16u);
  frame[3] = 0u;
  *PS_R(frame[2]) = frame[3];
  if (*PS_R((frame[0] + 64u)) == 0) {
    goto L2;
  }
  frame[5] = *PS_R((frame[0] + 48u));
  frame[7] = 0u;
  frame[8] = 0u;
  ps_f67(rt, frame[5], frame[7], frame[8]);
L2:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/clear");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f55(Rt &rt, uint64_t a0) {
  uint64_t frame[1] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  frame[0] = a0;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(*PS_R((frame[0] + 16u)))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/String/count");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f56(Rt &rt, uint64_t a0) {
  uint64_t frame[1] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  frame[0] = a0;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(*PS_R((frame[0] + 16u)) == 0u))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/String/empty");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f57(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[2] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v11, v24;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v11 = *PS_R((frame[0] + 32u));
  v24 = static_cast<uint64_t>(ps_s64(frame[1]) > ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v11 - *PS_R((frame[0] + 16u))))))));
  if (v24 == 0) {
    goto L4;
  }
L3:;
  ps_f101(rt, frame[0], frame[1]);
L4:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/growFor");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f58(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0;
  uint64_t v6;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 4;
  l1 = a1;
  l0 = a0;
  v6 = ps_text_alloc(rt, (l1 + 1u));
  l3 = v6;
  ps_f48(rt, l0, l3);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/moveToBlock");
}

uint64_t ps_f59(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[18] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 18;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 1u;
  ps_f57(rt, frame[0], frame[3]);
  frame[4] = *PS_R((frame[0] + 48u));
  frame[6] = *PS_R((frame[0] + 16u));
  ps_f67(rt, frame[4], frame[6], frame[1]);
  frame[10] = (frame[0] + 16u);
  frame[11] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) + 1u))));
  *PS_R(frame[10]) = frame[11];
  frame[13] = *PS_R((frame[0] + 48u));
  frame[15] = *PS_R((frame[0] + 16u));
  frame[17] = 0u;
  ps_f67(rt, frame[13], frame[15], frame[17]);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/pushByte");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f60(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[2] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v9;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v9 = static_cast<uint64_t>(ps_s64(frame[1]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v9 == 0) {
    goto L4;
  }
L3:;
  ps_f47(rt, frame[1]);
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) > ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L6;
  }
  ps_f58(rt, frame[0], frame[1]);
L6:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/reserve");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f61(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[6] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 2u;
  frame[4] = *PS_R((frame[0] + 48u));
  frame[5] = *PS_R((frame[0] + 16u));
  *PS_R(frame[1]) = frame[3];
  *PS_R((frame[1] + 16u)) = frame[4];
  *PS_R((frame[1] + 32u)) = frame[5];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/String/view");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f62(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0;
  uint64_t v14;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l2) <= ps_s64(0u)) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  {
    const uint64_t targs[] = {0, l0, l1, l2};
    v14 = ps_text_call(rt, "__pstext_compare", targs + 1);
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v14)));
  ps_fault("missing return in IR function /std/text/compareBytes");
}

uint64_t ps_f63(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0;
  uint64_t v14;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l1) <= ps_s64(0u)) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
L2:;
  {
    const uint64_t targs[] = {0, l0, l1, l2};
    v14 = ps_text_call(rt, "__pstext_find", targs + 1);
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v14)));
  ps_fault("missing return in IR function /std/text/findByte");
}

uint64_t ps_f64(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l2) > ps_s64(0u)) == 0) {
    goto L2;
  }
  ps_text_move(rt, l0, l1, l2);
L2:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/moveBytes");
}

uint64_t ps_f65(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v3;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  v3 = ps_text_capacity(rt, l0);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v3))) - 1u)))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/textBlockCapacity");
}

uint64_t ps_f66(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[2] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 2;
  frame[1] = a1;
  frame[0] = a0;
  {
    const uint64_t psResult = ps_load_u8(rt, frame, 0, 0, (frame[0] + frame[1]));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/textLoad");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f67(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[4] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 4;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = (frame[0] + frame[1]);
  (void)(ps_store_u8(rt, frame, 0, 0, frame[3], frame[2]));
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/textStore");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f68(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[6] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 2u;
  frame[4] = *PS_R((frame[0] + 16u));
  frame[5] = *PS_R((frame[0] + 32u));
  *PS_R(frame[1]) = frame[3];
  *PS_R((frame[1] + 16u)) = frame[4];
  *PS_R((frame[1] + 32u)) = frame[5];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/LiteralText/view");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f69(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[5] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v16, v25;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v16 = static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(*PS_R((frame[0] + 32u))));
  if (v16 == 0) {
    goto L4;
  }
L3:;
  ps_f47(rt, frame[1]);
L4:;
  frame[4] = *PS_R((frame[0] + 16u));
  v25 = ps_f66(rt, frame[4], frame[1]);
  rt.localsTop = psBase;
  --rt.depth;
  return v25;
  ps_fault("missing return in IR function /std/text/view/StringView/byteAt");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f70(Rt &rt, uint64_t a0) {
  uint64_t frame[1] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  frame[0] = a0;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(*PS_R((frame[0] + 32u)))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/count");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f71(Rt &rt, uint64_t a0) {
  uint64_t frame[1] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  frame[0] = a0;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(*PS_R((frame[0] + 32u)) == 0u))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/empty");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f72(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[14] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v7, v26, v56;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 14;
  frame[1] = a1;
  frame[0] = a0;
  v7 = *PS_R((frame[1] + 32u));
  if (static_cast<uint64_t>(ps_s64(v7) > ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[5] = *PS_R((frame[0] + 16u));
  v26 = *PS_R((frame[0] + 32u));
  frame[7] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v26 - *PS_R((frame[1] + 32u))))));
  frame[10] = (frame[5] + frame[7]);
  frame[11] = *PS_R((frame[1] + 16u));
  frame[13] = *PS_R((frame[1] + 32u));
  v56 = ps_f62(rt, frame[10], frame[11], frame[13]);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(v56 == 0u))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/endsWith");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f73(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[9] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v6, v34;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 9;
  frame[1] = a1;
  frame[0] = a0;
  v6 = *PS_R((frame[1] + 32u));
  if (static_cast<uint64_t>(v6 != *PS_R((frame[0] + 32u))) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[4] = *PS_R((frame[0] + 16u));
  frame[6] = *PS_R((frame[1] + 16u));
  frame[8] = *PS_R((frame[0] + 32u));
  v34 = ps_f62(rt, frame[4], frame[6], frame[8]);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(v34 == 0u))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/equals");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f74(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[14] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v6, v36, v45, v56, v71;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 14;
  frame[1] = a1;
  frame[0] = a0;
  v6 = *PS_R((frame[1] + 32u));
  if (static_cast<uint64_t>(v6 != *PS_R((frame[0] + 32u))) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[4] = 0u;
L3:;
  if (static_cast<uint64_t>(ps_s64(frame[4]) < ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L15;
  }
  frame[6] = *PS_R((frame[0] + 16u));
  v36 = ps_f66(rt, frame[6], frame[4]);
  frame[9] = v36;
  frame[10] = *PS_R((frame[1] + 16u));
  v45 = ps_f66(rt, frame[10], frame[4]);
  frame[13] = v45;
  if (static_cast<uint64_t>(frame[9] >= 65u) == 0) {
    goto L8;
  }
  v56 = static_cast<uint64_t>(frame[9] <= 90u);
  if (v56 == 0) {
    goto L8;
  }
  frame[9] = ((frame[9] + 32u) & UINT64_C(0xff));
L8:;
  if (static_cast<uint64_t>(frame[13] >= 65u) == 0) {
    goto L12;
  }
  v71 = static_cast<uint64_t>(frame[13] <= 90u);
  if (v71 == 0) {
    goto L12;
  }
  frame[13] = ((frame[13] + 32u) & UINT64_C(0xff));
L12:;
  if (static_cast<uint64_t>(frame[9] != frame[13]) == 0) {
    goto L14;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L14:;
  frame[4] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[4] + 1u))));
  goto L3;
L15:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/text/view/StringView/equalsIgnoreAsciiCase");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f75(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[11] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v31;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 11;
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = *PS_R((frame[0] + 16u));
  frame[4] = *PS_R((frame[0] + 32u));
  frame[6] = *PS_R((frame[1] + 16u));
  frame[8] = *PS_R((frame[1] + 32u));
  frame[10] = 0u;
  v31 = ps_f87(rt, frame[2], frame[4], frame[6], frame[8], frame[10]);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v31)));
  ps_fault("missing return in IR function /std/text/view/StringView/indexOf");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f76(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[5] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v15;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = *PS_R((frame[0] + 16u));
  frame[4] = *PS_R((frame[0] + 32u));
  v15 = ps_f63(rt, frame[2], frame[4], frame[1]);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v15)));
  ps_fault("missing return in IR function /std/text/view/StringView/indexOfByte");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f77(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[10] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v28;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 10;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = *PS_R((frame[0] + 16u));
  frame[5] = *PS_R((frame[0] + 32u));
  frame[7] = *PS_R((frame[1] + 16u));
  frame[9] = *PS_R((frame[1] + 32u));
  v28 = ps_f87(rt, frame[3], frame[5], frame[7], frame[9], frame[2]);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v28)));
  ps_fault("missing return in IR function /std/text/view/StringView/indexOfFrom");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f78(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[5] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v16, v32, v41;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v16 = static_cast<uint64_t>(ps_s64(frame[1]) > ps_s64(*PS_R((frame[0] + 32u))));
  if (v16 == 0) {
    goto L4;
  }
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L4:;
  if (static_cast<uint64_t>(frame[1] == 0u) != 0) {
    goto L7;
  }
  v32 = static_cast<uint64_t>(frame[1] == *PS_R((frame[0] + 32u)));
  if (v32 == 0) {
    goto L8;
  }
L7:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
L8:;
  frame[4] = *PS_R((frame[0] + 16u));
  v41 = ps_f66(rt, frame[4], frame[1]);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(ps_div_s64(v41, 64u)))) != 2u))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/isBoundary");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f79(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[10] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 10, (address))
#define PS_FRAME_ARGS frame, psBase, 10
  uint64_t v19, v30;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 10;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 10, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = 0u;
  frame[4] = frame[0];
  frame[3] = *PS_R((frame[4] + 16u));
  frame[6] = frame[0];
  frame[5] = *PS_R((frame[6] + 32u));
  frame[7] = PS_L(3);
  v19 = ps_f89(rt, frame[3], frame[5], frame[7]);
  if (static_cast<uint64_t>(v19 == 0u) == 0) {
    goto L2;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(UINT64_C(0xffffffff80000000))) != 0) {
    goto L5;
  }
  v30 = static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(UINT64_C(0x7fffffff)));
  if (v30 == 0) {
    goto L6;
  }
L5:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L6:;
  frame[8] = frame[1];
  frame[9] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[2])));
  *PS_R(frame[8]) = frame[9];
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/text/view/StringView/parseI32Into");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f80(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[19] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v13, v26, v32, v37, v41;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 19;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  v13 = 1u;
  goto L3;
L2:;
  v13 = static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(frame[1]));
L3:;
  if (static_cast<uint64_t>(v13 != 0u) != 0) {
    goto L6;
  }
  v26 = static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(*PS_R((frame[0] + 32u))));
  if (v26 == 0) {
    goto L7;
  }
L6:;
  ps_f47(rt, frame[1]);
L7:;
  v32 = ps_f78(rt, frame[0], frame[1]);
  if (static_cast<uint64_t>(v32 == 0u) != 0) {
    goto L10;
  }
  v37 = ps_f78(rt, frame[0], frame[2]);
  v41 = static_cast<uint64_t>(v37 == 0u);
  if (v41 == 0) {
    goto L11;
  }
L10:;
  ps_f47(rt, frame[1]);
L11:;
  frame[12] = 2u;
  frame[15] = *PS_R((frame[0] + 16u));
  frame[18] = (frame[15] + frame[1]);
  frame[14] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[2] - frame[1]))));
  *PS_R(frame[3]) = frame[12];
  *PS_R((frame[3] + 16u)) = frame[18];
  *PS_R((frame[3] + 32u)) = frame[14];
  {
    const uint64_t psResult = frame[3];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/slice");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f81(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[10] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v26;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 10;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(*PS_R((frame[1] + 32u)) == 0u) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
L2:;
  frame[3] = 1u;
  frame[4] = 0u;
L3:;
  if (static_cast<uint64_t>(ps_s64(frame[4]) <= ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L7;
  }
  v26 = ps_f77(rt, frame[0], frame[1], frame[4]);
  frame[9] = v26;
  if (static_cast<uint64_t>(ps_s64(frame[9]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[3])));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[3] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[3] + 1u))));
  frame[4] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[9] + *PS_R((frame[1] + 32u))))));
  goto L3;
L7:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[3])));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/splitCount");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f82(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[37] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 37, (address))
#define PS_FRAME_ARGS frame, psBase, 37
  uint64_t v39, v82, v88, v110, v123, v128;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 37;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 37, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[4] = frame[2];
  ps_f47(rt, frame[4]);
L2:;
  frame[5] = 0u;
  frame[6] = frame[1];
  if (static_cast<uint64_t>(*PS_R((frame[6] + 32u)) == 0u) == 0) {
    goto L6;
  }
  if (static_cast<uint64_t>(frame[2] != 0u) == 0) {
    goto L5;
  }
  frame[7] = frame[2];
  ps_f47(rt, frame[7]);
L5:;
  frame[9] = frame[0];
  frame[10] = 0u;
  frame[12] = frame[0];
  frame[11] = *PS_R((frame[12] + 32u));
  v39 = ps_f80(rt, frame[9], frame[10], frame[11], PS_L(14));
  frame[16] = v39;
  frame[8] = frame[16];
  PS_COPY_FIELDS(frame[3], frame[8], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[3];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[17] = 0u;
L7:;
  if (static_cast<uint64_t>(ps_s64(frame[17]) < ps_s64(frame[2])) == 0) {
    goto L11;
  }
  frame[18] = frame[0];
  frame[19] = frame[1];
  frame[20] = frame[5];
  v82 = ps_f77(rt, frame[18], frame[19], frame[20]);
  frame[21] = v82;
  if (static_cast<uint64_t>(ps_s64(frame[21]) < ps_s64(0u)) == 0) {
    goto L10;
  }
  frame[22] = frame[2];
  ps_f47(rt, frame[22]);
L10:;
  v88 = frame[21];
  frame[23] = frame[1];
  frame[5] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v88 + *PS_R((frame[23] + 32u))))));
  frame[17] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[17] + 1u))));
  goto L7;
L11:;
  frame[24] = frame[0];
  frame[25] = frame[1];
  frame[26] = frame[5];
  v110 = ps_f77(rt, frame[24], frame[25], frame[26]);
  frame[27] = v110;
  frame[29] = frame[0];
  frame[30] = frame[5];
  if (static_cast<uint64_t>(ps_s64(frame[27]) < ps_s64(0u)) == 0) {
    goto L13;
  }
  frame[32] = frame[0];
  v123 = *PS_R((frame[32] + 32u));
  goto L14;
L13:;
  v123 = frame[27];
L14:;
  frame[31] = v123;
  v128 = ps_f80(rt, frame[29], frame[30], frame[31], PS_L(34));
  frame[36] = v128;
  frame[28] = frame[36];
  PS_COPY_FIELDS(frame[3], frame[28], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[3];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/splitPart");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f83(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[9] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v7, v37;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 9;
  frame[1] = a1;
  frame[0] = a0;
  v7 = *PS_R((frame[1] + 32u));
  if (static_cast<uint64_t>(ps_s64(v7) > ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[4] = *PS_R((frame[0] + 16u));
  frame[6] = *PS_R((frame[1] + 16u));
  frame[8] = *PS_R((frame[1] + 32u));
  v37 = ps_f62(rt, frame[4], frame[6], frame[8]);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(v37 == 0u))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/startsWith");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f84(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[13] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 13, (address))
#define PS_FRAME_ARGS frame, psBase, 13
  uint64_t v5, v9;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 13;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 13, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = frame[0];
  v5 = ps_f103(rt, frame[4], PS_L(6));
  frame[8] = v5;
  frame[3] = frame[8];
  v9 = ps_f102(rt, frame[3], PS_L(10));
  frame[12] = v9;
  frame[2] = frame[12];
  PS_COPY_FIELDS(frame[1], frame[2], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/trim");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f85(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v17, v22;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  if (static_cast<uint64_t>(l0 == 32u) == 0) {
    goto L2;
  }
  v22 = 1u;
  goto L6;
L2:;
  if (static_cast<uint64_t>(l0 >= 9u) == 0) {
    goto L4;
  }
  v17 = static_cast<uint64_t>(l0 <= 13u);
  goto L5;
L4:;
  v17 = 0u;
L5:;
  v22 = static_cast<uint64_t>(v17 != 0u);
L6:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v22)));
  ps_fault("missing return in IR function /std/text/view/isAsciiSpace");
}

uint64_t ps_f86(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[6] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v5, v7;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 2u;
  v5 = ps_text_literal(rt, ps_strings, PsStringCount, frame[0]);
  frame[4] = v5;
  v7 = static_cast<uint64_t>(ps_string(ps_strings, PsStringCount, frame[0]).size);
  frame[5] = v7;
  *PS_R(frame[1]) = frame[3];
  *PS_R((frame[1] + 16u)) = frame[4];
  *PS_R((frame[1] + 32u)) = frame[5];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/literalTextOf");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f87(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0;
  uint64_t v15, v30;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 13;
  l4 = a4;
  l3 = a3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l4) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v15 = static_cast<uint64_t>(ps_s64(l4) > ps_s64(l1));
  if (v15 == 0) {
    goto L4;
  }
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
L4:;
  l8 = (l0 + l4);
  l9 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l1 - l4))));
  v30 = ps_f104(rt, l8, l9, l2, l3);
  l12 = v30;
  if (static_cast<uint64_t>(ps_s64(l12) < ps_s64(0u)) == 0) {
    goto L7;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
L7:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l4 + l12)))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/textIndexOfFrom");
}

uint64_t ps_f88(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[6] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v5, v7;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 2u;
  v5 = ps_text_literal(rt, ps_strings, PsStringCount, frame[0]);
  frame[4] = v5;
  v7 = static_cast<uint64_t>(ps_string(ps_strings, PsStringCount, frame[0]).size);
  frame[5] = v7;
  *PS_R(frame[1]) = frame[3];
  *PS_R((frame[1] + 16u)) = frame[4];
  *PS_R((frame[1] + 32u)) = frame[5];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/textOf");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f89(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0;
  uint64_t v8;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 6;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  l5 = 10u;
  v8 = ps_f90(rt, l0, l1, l5, l2);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v8)));
  ps_fault("missing return in IR function /std/text/view/textParseI64");
}

uint64_t ps_f90(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[15] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 15, (address))
#define PS_FRAME_ARGS frame, psBase, 15
  uint64_t v18;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 15;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 15, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = 0u;
  frame[5] = 0u;
  frame[6] = frame[0];
  frame[7] = frame[1];
  frame[8] = frame[2];
  frame[9] = 1u;
  frame[10] = PS_L(5);
  frame[11] = PS_L(6);
  v18 = ps_f91(rt, frame[6], frame[7], frame[8], frame[9], frame[10], frame[11]);
  if (static_cast<uint64_t>(v18 == 0u) == 0) {
    goto L2;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[12] = frame[4];
  if (frame[5] == 0) {
    goto L4;
  }
  frame[12] = (0u - frame[12]);
L4:;
  frame[13] = frame[3];
  frame[14] = frame[12];
  *PS_R(frame[13]) = frame[14];
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/text/view/textParseI64Radix");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f91(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) {
  uint64_t frame[19] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v16, v24, v34, v39, v52, v56, v59, v71, v80, v92, v107, v122;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 19;
  frame[5] = a5;
  frame[4] = a4;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(frame[1] == 0u) == 0) {
    goto L2;
  }
  v16 = 1u;
  goto L3;
L2:;
  v16 = static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(2u));
L3:;
  if (static_cast<uint64_t>(v16 != 0u) != 0) {
    goto L6;
  }
  v24 = static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(36u));
  if (v24 == 0) {
    goto L7;
  }
L6:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L7:;
  frame[6] = 0u;
  if (static_cast<uint64_t>(frame[3] != 0u) == 0) {
    goto L9;
  }
  frame[8] = 0u;
  v34 = ps_f66(rt, frame[0], frame[8]);
  v39 = static_cast<uint64_t>(v34 == 45u);
  goto L10;
L9:;
  v39 = 0u;
L10:;
  frame[9] = v39;
  if (static_cast<uint64_t>(frame[3] != 0u) == 0) {
    goto L17;
  }
  if (static_cast<uint64_t>(frame[9] != 0u) == 0) {
    goto L13;
  }
  v56 = 1u;
  goto L14;
L13:;
  frame[11] = 0u;
  v52 = ps_f66(rt, frame[0], frame[11]);
  v56 = static_cast<uint64_t>(v52 == 43u);
L14:;
  v59 = static_cast<uint64_t>(v56 != 0u);
  if (v59 == 0) {
    goto L17;
  }
  frame[6] = 1u;
L17:;
  if (static_cast<uint64_t>(frame[6] == frame[1]) == 0) {
    goto L19;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L19:;
  if (frame[3] == 0) {
    goto L23;
  }
  if (frame[9] == 0) {
    goto L22;
  }
  v71 = UINT64_C(0x8000000000000000);
  goto L24;
L22:;
  v71 = UINT64_C(0x7fffffffffffffff);
  goto L24;
L23:;
  v71 = UINT64_C(0xffffffffffffffff);
L24:;
  frame[13] = v71;
  frame[14] = 0u;
L25:;
  if (static_cast<uint64_t>(ps_s64(frame[6]) < ps_s64(frame[1])) == 0) {
    goto L43;
  }
  v80 = ps_f66(rt, frame[0], frame[6]);
  frame[17] = v80;
  frame[18] = 99u;
  if (static_cast<uint64_t>(frame[17] >= 48u) == 0) {
    goto L30;
  }
  v92 = static_cast<uint64_t>(frame[17] <= 57u);
  if (v92 == 0) {
    goto L30;
  }
  frame[18] = ((frame[17] - 48u) & UINT64_C(0xff));
L30:;
  if (static_cast<uint64_t>(frame[17] >= 97u) == 0) {
    goto L34;
  }
  v107 = static_cast<uint64_t>(frame[17] <= 122u);
  if (v107 == 0) {
    goto L34;
  }
  frame[18] = ((frame[17] - 87u) & UINT64_C(0xff));
L34:;
  if (static_cast<uint64_t>(frame[17] >= 65u) == 0) {
    goto L38;
  }
  v122 = static_cast<uint64_t>(frame[17] <= 90u);
  if (v122 == 0) {
    goto L38;
  }
  frame[18] = ((frame[17] - 55u) & UINT64_C(0xff));
L38:;
  if (static_cast<uint64_t>(frame[18] >= frame[2]) == 0) {
    goto L40;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L40:;
  if (static_cast<uint64_t>(frame[14] > ps_div_u64((frame[13] - frame[18]), frame[2])) == 0) {
    goto L42;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L42:;
  frame[14] = ((frame[14] * frame[2]) + frame[18]);
  frame[6] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[6] + 1u))));
  goto L25;
L43:;
  *PS_R(frame[4]) = frame[14];
  *PS_R(frame[5]) = frame[9];
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/text/view/textParseInteger");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f92(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0, l13 = 0, l14 = 0, l15 = 0;
  uint64_t v10, v26, v37, v58, v86, v99, v105, v111, v121;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 16;
  l1 = a1;
  l0 = a0;
  l2 = 0u;
L1:;
  if (static_cast<uint64_t>(ps_s64(l2) < ps_s64(l1)) == 0) {
    goto L40;
  }
  v10 = ps_f66(rt, l0, l2);
  l5 = v10;
  l6 = 0u;
  l7 = 128u;
  l8 = 191u;
  l9 = static_cast<uint64_t>(ps_s64(l5) < ps_s64(128u));
  if (static_cast<uint64_t>(ps_s64(l5) >= ps_s64(194u)) == 0) {
    goto L6;
  }
  v26 = static_cast<uint64_t>(ps_s64(l5) <= ps_s64(223u));
  if (v26 == 0) {
    goto L6;
  }
  l6 = 1u;
  l9 = 1u;
L6:;
  if (static_cast<uint64_t>(ps_s64(l5) >= ps_s64(224u)) == 0) {
    goto L13;
  }
  v37 = static_cast<uint64_t>(ps_s64(l5) <= ps_s64(239u));
  if (v37 == 0) {
    goto L13;
  }
  l6 = 2u;
  l9 = 1u;
  if (static_cast<uint64_t>(l5 == 224u) == 0) {
    goto L11;
  }
  l7 = 160u;
L11:;
  if (static_cast<uint64_t>(l5 == 237u) == 0) {
    goto L13;
  }
  l8 = 159u;
L13:;
  if (static_cast<uint64_t>(ps_s64(l5) >= ps_s64(240u)) == 0) {
    goto L20;
  }
  v58 = static_cast<uint64_t>(ps_s64(l5) <= ps_s64(244u));
  if (v58 == 0) {
    goto L20;
  }
  l6 = 3u;
  l9 = 1u;
  if (static_cast<uint64_t>(l5 == 240u) == 0) {
    goto L18;
  }
  l7 = 144u;
L18:;
  if (static_cast<uint64_t>(l5 == 244u) == 0) {
    goto L20;
  }
  l8 = 143u;
L20:;
  if (static_cast<uint64_t>(l9 == 0u) == 0) {
    goto L22;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(l2)));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L22:;
  if (static_cast<uint64_t>(ps_s64(l6) > ps_s64(0u)) == 0) {
    goto L26;
  }
  v86 = static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + l6))))) >= ps_s64(l1));
  if (v86 == 0) {
    goto L26;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(l2)));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L26:;
  l10 = 1u;
L27:;
  if (static_cast<uint64_t>(ps_s64(l10) <= ps_s64(l6)) == 0) {
    goto L39;
  }
  l12 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + l10))));
  v99 = ps_f66(rt, l0, l12);
  l13 = v99;
  if (static_cast<uint64_t>(l10 == 1u) == 0) {
    goto L30;
  }
  v105 = l7;
  goto L31;
L30:;
  v105 = 128u;
L31:;
  l14 = v105;
  if (static_cast<uint64_t>(l10 == 1u) == 0) {
    goto L33;
  }
  v111 = l8;
  goto L34;
L33:;
  v111 = 191u;
L34:;
  l15 = v111;
  if (static_cast<uint64_t>(ps_s64(l13) < ps_s64(l14)) != 0) {
    goto L37;
  }
  v121 = static_cast<uint64_t>(ps_s64(l13) > ps_s64(l15));
  if (v121 == 0) {
    goto L38;
  }
L37:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(l2)));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L38:;
  l10 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l10 + 1u))));
  goto L27;
L39:;
  l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + l6)))) + 1u))));
  goto L1;
L40:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
  ps_fault("missing return in IR function /std/text/view/utf8ErrorOffset");
}

uint64_t ps_f93(Rt &rt, uint64_t a0) {
  uint64_t frame[12] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 12;
  frame[0] = a0;
  if (*PS_R((frame[0] + 64u)) == 0) {
    goto L2;
  }
  ps_text_free(rt, *PS_R((frame[0] + 48u)));
  frame[4] = (frame[0] + 64u);
  frame[5] = 0u;
  *PS_R(frame[4]) = frame[5];
  frame[7] = (frame[0] + 16u);
  frame[8] = 0u;
  *PS_R(frame[7]) = frame[8];
  frame[10] = (frame[0] + 32u);
  frame[11] = 0u;
  *PS_R(frame[10]) = frame[11];
L2:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/Destroy");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f94(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[5] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 5, (address))
#define PS_FRAME_ARGS frame, psBase, 5
  uint64_t v7;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 5, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[1];
  frame[3] = frame[0];
  frame[4] = PS_L(3);
  v7 = ps_f79(rt, frame[3], frame[4]);
  if (v7 == 0) {
    goto L2;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[2])));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[1])));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/parseI32Or");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f95(Rt &rt, uint64_t a0) {
  uint64_t frame[398] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 398, (address))
#define PS_FRAME_ARGS frame, psBase, 398
  uint64_t v93, v172, v206, v363, v630, v709, v743, v900, v1167, v1246, v1280, v1437, v1704, v1783, v1817, v1974;
  uint64_t v2277, v2279, v2290, v2299, v2306, v2311, v2330, v2346, v2350, v2353, v2366;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 398;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 398, frame};
  frame[0] = a0;
  frame[1] = 5u;
  frame[7] = PS_L(2);
  frame[9] = 0u;
  frame[10] = 0u;
  frame[11] = 0u;
  frame[12] = 0u;
  frame[13] = PS_L(9);
  frame[14] = PS_L(3);
  PS_COPY_FIELDS(frame[14], frame[13], 0u, 0u, 16u, 5u);
  frame[15] = PS_L(3);
  frame[16] = 1u;
  frame[17] = frame[7];
  frame[18] = 52u;
  frame[20] = 4u;
  frame[19] = PS_L(21);
  frame[26] = 4u;
  frame[27] = 106u;
  frame[28] = 107u;
  frame[29] = 108u;
  frame[32] = 0u;
  frame[31] = PS_L(33);
  frame[34] = 0u;
  frame[35] = 0u;
  frame[36] = PS_L(36);
  frame[38] = 0u;
  frame[37] = PS_L(39);
  frame[39] = PS_L(36);
  *PS_R(frame[39]) = *PS_R(frame[37]);
  frame[34] = frame[36];
  frame[33] = frame[34];
  frame[40] = PS_L(33);
  *PS_R(frame[40]) = *PS_R(frame[33]);
  frame[41] = 0u;
  v93 = ps_heap_alloc(rt, 1u);
  frame[42] = v93;
  frame[43] = frame[42];
  frame[44] = frame[31];
  *PS_R(frame[43]) = *PS_R(frame[44]);
  frame[41] = frame[42];
  frame[30] = frame[41];
  frame[25] = PS_L(27);
  frame[45] = PS_L(21);
  PS_COPY_FIELDS(frame[45], frame[25], 0u, 0u, 16u, 5u);
  frame[46] = 1u;
  frame[47] = frame[17];
  frame[48] = 53u;
  frame[49] = frame[18];
  frame[46] = 0u;
  frame[50] = frame[19];
  frame[51] = 1u;
  frame[53] = frame[47];
  frame[52] = (frame[53] + 16u);
  frame[55] = 11u;
  frame[67] = frame[48];
  v172 = ps_f86(rt, frame[67], PS_L(69));
  frame[71] = v172;
  frame[72] = frame[71];
  frame[73] = PS_L(57);
  PS_COPY_FIELDS(frame[73], frame[72], 0u, 0u, 16u, 3u);
  frame[74] = PS_L(57);
  frame[75] = frame[49];
  v206 = ps_f86(rt, frame[75], PS_L(77));
  frame[79] = v206;
  frame[80] = frame[79];
  frame[81] = PS_L(60);
  PS_COPY_FIELDS(frame[81], frame[80], 0u, 0u, 16u, 3u);
  frame[82] = PS_L(60);
  frame[83] = frame[50];
  frame[84] = PS_L(63);
  PS_COPY_FIELDS(frame[84], frame[83], 0u, 0u, 16u, 5u);
  frame[85] = PS_L(63);
  frame[86] = frame[85];
  frame[87] = frame[83];
  ps_f96(rt, frame[86], frame[87]);
  frame[88] = PS_L(63);
  frame[54] = PS_L(56);
  frame[89] = *PS_R((frame[52] + 16u));
  frame[90] = *PS_R((frame[52] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[89]) < ps_s64(0u)) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[90]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[89]) > ps_s64(frame[90])) == 0) {
    goto L8;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  if (static_cast<uint64_t>(ps_s64(frame[90]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L10;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L10:;
  if (static_cast<uint64_t>(frame[89] == frame[90]) == 0) {
    goto L19;
  }
  if (static_cast<uint64_t>(ps_s64(frame[90]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L13;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L13:;
  if (static_cast<uint64_t>(frame[90] == 0u) == 0) {
    goto L15;
  }
  frame[91] = 1u;
  goto L16;
L15:;
  frame[91] = (frame[90] + frame[90]);
L16:;
  frame[92] = *PS_R((frame[52] + 48u));
  frame[93] = (frame[52] + 48u);
  v363 = ps_heap_realloc(rt, *PS_R((frame[52] + 48u)), (frame[91] * 12u));
  frame[94] = v363;
  *PS_R(frame[93]) = frame[94];
  *PS_R((frame[52] + 32u)) = frame[91];
  frame[95] = 1u;
  *PS_R((frame[52] + 64u)) = frame[95];
  if (static_cast<uint64_t>(frame[54] >= frame[92]) == 0) {
    goto L19;
  }
  if (static_cast<uint64_t>(frame[54] < (frame[92] + (frame[89] * 192u))) == 0) {
    goto L19;
  }
  frame[54] = (*PS_R((frame[52] + 48u)) + (frame[54] - frame[92]));
L19:;
  frame[96] = (*PS_R((frame[52] + 48u)) + (frame[89] * 192u));
  PS_COPY_FIELDS(frame[96], frame[54], 0u, 0u, 16u, 12u);
  *PS_R((frame[52] + 16u)) = (frame[89] + 1u);
  if (frame[51] == 0) {
    goto L22;
  }
  frame[51] = 0u;
  frame[97] = frame[50];
  frame[98] = frame[97];
  if (static_cast<uint64_t>(*PS_R((frame[98] + 48u)) != 0u) == 0) {
    goto L22;
  }
  frame[100] = frame[97];
  frame[99] = *PS_R((frame[100] + 48u));
  frame[102] = frame[97];
  frame[101] = *PS_R((frame[102] + 64u));
  ps_call_indirect_1(rt, frame[99], frame[101]);
L22:;
  if (frame[46] == 0) {
    goto L25;
  }
  frame[46] = 0u;
  frame[103] = frame[19];
  frame[104] = frame[103];
  if (static_cast<uint64_t>(*PS_R((frame[104] + 48u)) != 0u) == 0) {
    goto L25;
  }
  frame[106] = frame[103];
  frame[105] = *PS_R((frame[106] + 48u));
  frame[108] = frame[103];
  frame[107] = *PS_R((frame[108] + 64u));
  ps_call_indirect_1(rt, frame[105], frame[107]);
L25:;
  frame[109] = frame[7];
  frame[110] = 54u;
  frame[112] = 4u;
  frame[111] = PS_L(113);
  frame[118] = 4u;
  frame[119] = 109u;
  frame[120] = 110u;
  frame[121] = 111u;
  frame[124] = 0u;
  frame[123] = PS_L(125);
  frame[126] = 0u;
  frame[127] = 0u;
  frame[128] = PS_L(128);
  frame[130] = 0u;
  frame[129] = PS_L(131);
  frame[131] = PS_L(128);
  *PS_R(frame[131]) = *PS_R(frame[129]);
  frame[126] = frame[128];
  frame[125] = frame[126];
  frame[132] = PS_L(125);
  *PS_R(frame[132]) = *PS_R(frame[125]);
  frame[133] = 0u;
  v630 = ps_heap_alloc(rt, 1u);
  frame[134] = v630;
  frame[135] = frame[134];
  frame[136] = frame[123];
  *PS_R(frame[135]) = *PS_R(frame[136]);
  frame[133] = frame[134];
  frame[122] = frame[133];
  frame[117] = PS_L(119);
  frame[137] = PS_L(113);
  PS_COPY_FIELDS(frame[137], frame[117], 0u, 0u, 16u, 5u);
  frame[138] = 1u;
  frame[139] = frame[109];
  frame[140] = 53u;
  frame[141] = frame[110];
  frame[138] = 0u;
  frame[142] = frame[111];
  frame[143] = 1u;
  frame[145] = frame[139];
  frame[144] = (frame[145] + 16u);
  frame[147] = 11u;
  frame[159] = frame[140];
  v709 = ps_f86(rt, frame[159], PS_L(161));
  frame[163] = v709;
  frame[164] = frame[163];
  frame[165] = PS_L(149);
  PS_COPY_FIELDS(frame[165], frame[164], 0u, 0u, 16u, 3u);
  frame[166] = PS_L(149);
  frame[167] = frame[141];
  v743 = ps_f86(rt, frame[167], PS_L(169));
  frame[171] = v743;
  frame[172] = frame[171];
  frame[173] = PS_L(152);
  PS_COPY_FIELDS(frame[173], frame[172], 0u, 0u, 16u, 3u);
  frame[174] = PS_L(152);
  frame[175] = frame[142];
  frame[176] = PS_L(155);
  PS_COPY_FIELDS(frame[176], frame[175], 0u, 0u, 16u, 5u);
  frame[177] = PS_L(155);
  frame[178] = frame[177];
  frame[179] = frame[175];
  ps_f96(rt, frame[178], frame[179]);
  frame[180] = PS_L(155);
  frame[146] = PS_L(148);
  frame[181] = *PS_R((frame[144] + 16u));
  frame[182] = *PS_R((frame[144] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[181]) < ps_s64(0u)) == 0) {
    goto L29;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L29:;
  if (static_cast<uint64_t>(ps_s64(frame[182]) < ps_s64(0u)) == 0) {
    goto L31;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L31:;
  if (static_cast<uint64_t>(ps_s64(frame[181]) > ps_s64(frame[182])) == 0) {
    goto L33;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L33:;
  if (static_cast<uint64_t>(ps_s64(frame[182]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L35;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L35:;
  if (static_cast<uint64_t>(frame[181] == frame[182]) == 0) {
    goto L44;
  }
  if (static_cast<uint64_t>(ps_s64(frame[182]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L38;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L38:;
  if (static_cast<uint64_t>(frame[182] == 0u) == 0) {
    goto L40;
  }
  frame[183] = 1u;
  goto L41;
L40:;
  frame[183] = (frame[182] + frame[182]);
L41:;
  frame[184] = *PS_R((frame[144] + 48u));
  frame[185] = (frame[144] + 48u);
  v900 = ps_heap_realloc(rt, *PS_R((frame[144] + 48u)), (frame[183] * 12u));
  frame[186] = v900;
  *PS_R(frame[185]) = frame[186];
  *PS_R((frame[144] + 32u)) = frame[183];
  frame[187] = 1u;
  *PS_R((frame[144] + 64u)) = frame[187];
  if (static_cast<uint64_t>(frame[146] >= frame[184]) == 0) {
    goto L44;
  }
  if (static_cast<uint64_t>(frame[146] < (frame[184] + (frame[181] * 192u))) == 0) {
    goto L44;
  }
  frame[146] = (*PS_R((frame[144] + 48u)) + (frame[146] - frame[184]));
L44:;
  frame[188] = (*PS_R((frame[144] + 48u)) + (frame[181] * 192u));
  PS_COPY_FIELDS(frame[188], frame[146], 0u, 0u, 16u, 12u);
  *PS_R((frame[144] + 16u)) = (frame[181] + 1u);
  if (frame[143] == 0) {
    goto L47;
  }
  frame[143] = 0u;
  frame[189] = frame[142];
  frame[190] = frame[189];
  if (static_cast<uint64_t>(*PS_R((frame[190] + 48u)) != 0u) == 0) {
    goto L47;
  }
  frame[192] = frame[189];
  frame[191] = *PS_R((frame[192] + 48u));
  frame[194] = frame[189];
  frame[193] = *PS_R((frame[194] + 64u));
  ps_call_indirect_1(rt, frame[191], frame[193]);
L47:;
  if (frame[138] == 0) {
    goto L50;
  }
  frame[138] = 0u;
  frame[195] = frame[111];
  frame[196] = frame[195];
  if (static_cast<uint64_t>(*PS_R((frame[196] + 48u)) != 0u) == 0) {
    goto L50;
  }
  frame[198] = frame[195];
  frame[197] = *PS_R((frame[198] + 48u));
  frame[200] = frame[195];
  frame[199] = *PS_R((frame[200] + 64u));
  ps_call_indirect_1(rt, frame[197], frame[199]);
L50:;
  frame[201] = frame[7];
  frame[202] = 55u;
  frame[204] = 4u;
  frame[203] = PS_L(205);
  frame[210] = 4u;
  frame[211] = 112u;
  frame[212] = 113u;
  frame[213] = 114u;
  frame[216] = 0u;
  frame[215] = PS_L(217);
  frame[218] = 0u;
  frame[219] = 0u;
  frame[220] = PS_L(220);
  frame[222] = 0u;
  frame[221] = PS_L(223);
  frame[223] = PS_L(220);
  *PS_R(frame[223]) = *PS_R(frame[221]);
  frame[218] = frame[220];
  frame[217] = frame[218];
  frame[224] = PS_L(217);
  *PS_R(frame[224]) = *PS_R(frame[217]);
  frame[225] = 0u;
  v1167 = ps_heap_alloc(rt, 1u);
  frame[226] = v1167;
  frame[227] = frame[226];
  frame[228] = frame[215];
  *PS_R(frame[227]) = *PS_R(frame[228]);
  frame[225] = frame[226];
  frame[214] = frame[225];
  frame[209] = PS_L(211);
  frame[229] = PS_L(205);
  PS_COPY_FIELDS(frame[229], frame[209], 0u, 0u, 16u, 5u);
  frame[230] = 1u;
  frame[231] = frame[201];
  frame[232] = 56u;
  frame[233] = frame[202];
  frame[230] = 0u;
  frame[234] = frame[203];
  frame[235] = 1u;
  frame[237] = frame[231];
  frame[236] = (frame[237] + 16u);
  frame[239] = 11u;
  frame[251] = frame[232];
  v1246 = ps_f86(rt, frame[251], PS_L(253));
  frame[255] = v1246;
  frame[256] = frame[255];
  frame[257] = PS_L(241);
  PS_COPY_FIELDS(frame[257], frame[256], 0u, 0u, 16u, 3u);
  frame[258] = PS_L(241);
  frame[259] = frame[233];
  v1280 = ps_f86(rt, frame[259], PS_L(261));
  frame[263] = v1280;
  frame[264] = frame[263];
  frame[265] = PS_L(244);
  PS_COPY_FIELDS(frame[265], frame[264], 0u, 0u, 16u, 3u);
  frame[266] = PS_L(244);
  frame[267] = frame[234];
  frame[268] = PS_L(247);
  PS_COPY_FIELDS(frame[268], frame[267], 0u, 0u, 16u, 5u);
  frame[269] = PS_L(247);
  frame[270] = frame[269];
  frame[271] = frame[267];
  ps_f96(rt, frame[270], frame[271]);
  frame[272] = PS_L(247);
  frame[238] = PS_L(240);
  frame[273] = *PS_R((frame[236] + 16u));
  frame[274] = *PS_R((frame[236] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[273]) < ps_s64(0u)) == 0) {
    goto L54;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L54:;
  if (static_cast<uint64_t>(ps_s64(frame[274]) < ps_s64(0u)) == 0) {
    goto L56;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L56:;
  if (static_cast<uint64_t>(ps_s64(frame[273]) > ps_s64(frame[274])) == 0) {
    goto L58;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L58:;
  if (static_cast<uint64_t>(ps_s64(frame[274]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L60;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L60:;
  if (static_cast<uint64_t>(frame[273] == frame[274]) == 0) {
    goto L69;
  }
  if (static_cast<uint64_t>(ps_s64(frame[274]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L63;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L63:;
  if (static_cast<uint64_t>(frame[274] == 0u) == 0) {
    goto L65;
  }
  frame[275] = 1u;
  goto L66;
L65:;
  frame[275] = (frame[274] + frame[274]);
L66:;
  frame[276] = *PS_R((frame[236] + 48u));
  frame[277] = (frame[236] + 48u);
  v1437 = ps_heap_realloc(rt, *PS_R((frame[236] + 48u)), (frame[275] * 12u));
  frame[278] = v1437;
  *PS_R(frame[277]) = frame[278];
  *PS_R((frame[236] + 32u)) = frame[275];
  frame[279] = 1u;
  *PS_R((frame[236] + 64u)) = frame[279];
  if (static_cast<uint64_t>(frame[238] >= frame[276]) == 0) {
    goto L69;
  }
  if (static_cast<uint64_t>(frame[238] < (frame[276] + (frame[273] * 192u))) == 0) {
    goto L69;
  }
  frame[238] = (*PS_R((frame[236] + 48u)) + (frame[238] - frame[276]));
L69:;
  frame[280] = (*PS_R((frame[236] + 48u)) + (frame[273] * 192u));
  PS_COPY_FIELDS(frame[280], frame[238], 0u, 0u, 16u, 12u);
  *PS_R((frame[236] + 16u)) = (frame[273] + 1u);
  if (frame[235] == 0) {
    goto L72;
  }
  frame[235] = 0u;
  frame[281] = frame[234];
  frame[282] = frame[281];
  if (static_cast<uint64_t>(*PS_R((frame[282] + 48u)) != 0u) == 0) {
    goto L72;
  }
  frame[284] = frame[281];
  frame[283] = *PS_R((frame[284] + 48u));
  frame[286] = frame[281];
  frame[285] = *PS_R((frame[286] + 64u));
  ps_call_indirect_1(rt, frame[283], frame[285]);
L72:;
  if (frame[230] == 0) {
    goto L75;
  }
  frame[230] = 0u;
  frame[287] = frame[203];
  frame[288] = frame[287];
  if (static_cast<uint64_t>(*PS_R((frame[288] + 48u)) != 0u) == 0) {
    goto L75;
  }
  frame[290] = frame[287];
  frame[289] = *PS_R((frame[290] + 48u));
  frame[292] = frame[287];
  frame[291] = *PS_R((frame[292] + 64u));
  ps_call_indirect_1(rt, frame[289], frame[291]);
L75:;
  frame[293] = frame[7];
  frame[294] = 57u;
  frame[296] = 4u;
  frame[295] = PS_L(297);
  frame[302] = 4u;
  frame[303] = 115u;
  frame[304] = 116u;
  frame[305] = 117u;
  frame[308] = 0u;
  frame[307] = PS_L(309);
  frame[310] = 0u;
  frame[311] = 0u;
  frame[312] = PS_L(312);
  frame[314] = 0u;
  frame[313] = PS_L(315);
  frame[315] = PS_L(312);
  *PS_R(frame[315]) = *PS_R(frame[313]);
  frame[310] = frame[312];
  frame[309] = frame[310];
  frame[316] = PS_L(309);
  *PS_R(frame[316]) = *PS_R(frame[309]);
  frame[317] = 0u;
  v1704 = ps_heap_alloc(rt, 1u);
  frame[318] = v1704;
  frame[319] = frame[318];
  frame[320] = frame[307];
  *PS_R(frame[319]) = *PS_R(frame[320]);
  frame[317] = frame[318];
  frame[306] = frame[317];
  frame[301] = PS_L(303);
  frame[321] = PS_L(297);
  PS_COPY_FIELDS(frame[321], frame[301], 0u, 0u, 16u, 5u);
  frame[322] = 1u;
  frame[323] = frame[293];
  frame[324] = 53u;
  frame[325] = frame[294];
  frame[322] = 0u;
  frame[326] = frame[295];
  frame[327] = 1u;
  frame[329] = frame[323];
  frame[328] = (frame[329] + 16u);
  frame[331] = 11u;
  frame[343] = frame[324];
  v1783 = ps_f86(rt, frame[343], PS_L(345));
  frame[347] = v1783;
  frame[348] = frame[347];
  frame[349] = PS_L(333);
  PS_COPY_FIELDS(frame[349], frame[348], 0u, 0u, 16u, 3u);
  frame[350] = PS_L(333);
  frame[351] = frame[325];
  v1817 = ps_f86(rt, frame[351], PS_L(353));
  frame[355] = v1817;
  frame[356] = frame[355];
  frame[357] = PS_L(336);
  PS_COPY_FIELDS(frame[357], frame[356], 0u, 0u, 16u, 3u);
  frame[358] = PS_L(336);
  frame[359] = frame[326];
  frame[360] = PS_L(339);
  PS_COPY_FIELDS(frame[360], frame[359], 0u, 0u, 16u, 5u);
  frame[361] = PS_L(339);
  frame[362] = frame[361];
  frame[363] = frame[359];
  ps_f96(rt, frame[362], frame[363]);
  frame[364] = PS_L(339);
  frame[330] = PS_L(332);
  frame[365] = *PS_R((frame[328] + 16u));
  frame[366] = *PS_R((frame[328] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[365]) < ps_s64(0u)) == 0) {
    goto L79;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L79:;
  if (static_cast<uint64_t>(ps_s64(frame[366]) < ps_s64(0u)) == 0) {
    goto L81;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L81:;
  if (static_cast<uint64_t>(ps_s64(frame[365]) > ps_s64(frame[366])) == 0) {
    goto L83;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L83:;
  if (static_cast<uint64_t>(ps_s64(frame[366]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L85;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L85:;
  if (static_cast<uint64_t>(frame[365] == frame[366]) == 0) {
    goto L94;
  }
  if (static_cast<uint64_t>(ps_s64(frame[366]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L88;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L88:;
  if (static_cast<uint64_t>(frame[366] == 0u) == 0) {
    goto L90;
  }
  frame[367] = 1u;
  goto L91;
L90:;
  frame[367] = (frame[366] + frame[366]);
L91:;
  frame[368] = *PS_R((frame[328] + 48u));
  frame[369] = (frame[328] + 48u);
  v1974 = ps_heap_realloc(rt, *PS_R((frame[328] + 48u)), (frame[367] * 12u));
  frame[370] = v1974;
  *PS_R(frame[369]) = frame[370];
  *PS_R((frame[328] + 32u)) = frame[367];
  frame[371] = 1u;
  *PS_R((frame[328] + 64u)) = frame[371];
  if (static_cast<uint64_t>(frame[330] >= frame[368]) == 0) {
    goto L94;
  }
  if (static_cast<uint64_t>(frame[330] < (frame[368] + (frame[365] * 192u))) == 0) {
    goto L94;
  }
  frame[330] = (*PS_R((frame[328] + 48u)) + (frame[330] - frame[368]));
L94:;
  frame[372] = (*PS_R((frame[328] + 48u)) + (frame[365] * 192u));
  PS_COPY_FIELDS(frame[372], frame[330], 0u, 0u, 16u, 12u);
  *PS_R((frame[328] + 16u)) = (frame[365] + 1u);
  if (frame[327] == 0) {
    goto L97;
  }
  frame[327] = 0u;
  frame[373] = frame[326];
  frame[374] = frame[373];
  if (static_cast<uint64_t>(*PS_R((frame[374] + 48u)) != 0u) == 0) {
    goto L97;
  }
  frame[376] = frame[373];
  frame[375] = *PS_R((frame[376] + 48u));
  frame[378] = frame[373];
  frame[377] = *PS_R((frame[378] + 64u));
  ps_call_indirect_1(rt, frame[375], frame[377]);
L97:;
  if (frame[322] == 0) {
    goto L100;
  }
  frame[322] = 0u;
  frame[379] = frame[295];
  frame[380] = frame[379];
  if (static_cast<uint64_t>(*PS_R((frame[380] + 48u)) != 0u) == 0) {
    goto L100;
  }
  frame[382] = frame[379];
  frame[381] = *PS_R((frame[382] + 48u));
  frame[384] = frame[379];
  frame[383] = *PS_R((frame[384] + 64u));
  ps_call_indirect_1(rt, frame[381], frame[383]);
L100:;
  frame[16] = 0u;
  frame[385] = frame[7];
  PS_COPY_FIELDS(frame[0], frame[385], 0u, 0u, 16u, 6u);
  v2277 = frame[0];
  if (frame[16] == 0) {
    v2366 = v2277;
    goto L110;
  }
  v2279 = v2277;
  frame[16] = 0u;
  frame[386] = (frame[7] + 16u);
  if (*PS_R((frame[386] + 64u)) == 0) {
    v2366 = v2279;
    goto L110;
  }
  v2290 = v2279;
  frame[387] = *PS_R((frame[386] + 48u));
  if (static_cast<uint64_t>(frame[387] != 0u) == 0) {
    v2353 = v2290;
    goto L109;
  }
  v2299 = v2290;
  frame[388] = *PS_R((frame[386] + 16u));
  frame[389] = 0u;
  v2306 = v2299;
L104:;
  if (static_cast<uint64_t>(ps_s64(frame[389]) < ps_s64(frame[388])) == 0) {
    v2350 = v2306;
    goto L108;
  }
  v2311 = v2306;
  frame[390] = (frame[387] + (frame[389] * 192u));
  frame[391] = (frame[390] + 112u);
  frame[392] = frame[391];
  frame[393] = frame[392];
  if (static_cast<uint64_t>(*PS_R((frame[393] + 48u)) != 0u) == 0) {
    v2346 = v2311;
    goto L107;
  }
  v2330 = v2311;
  frame[395] = frame[392];
  frame[394] = *PS_R((frame[395] + 48u));
  frame[397] = frame[392];
  frame[396] = *PS_R((frame[397] + 64u));
  ps_call_indirect_1(rt, frame[394], frame[396]);
  v2346 = v2330;
L107:;
  frame[389] = (frame[389] + 1u);
  v2306 = v2346;
  goto L104;
L108:;
  ps_heap_free(rt, frame[387]);
  v2353 = v2350;
L109:;
  *PS_R((frame[386] + 64u)) = 0u;
  *PS_R((frame[386] + 48u)) = 0u;
  v2366 = v2353;
L110:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return v2366;
  ps_fault("missing return in IR function /app_routes");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f96(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[25] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v73;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 25;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = (frame[0] + 16u);
  frame[4] = *PS_R((frame[1] + 16u));
  *PS_R(frame[3]) = frame[4];
  frame[7] = (frame[0] + 32u);
  frame[8] = *PS_R((frame[1] + 32u));
  *PS_R(frame[7]) = frame[8];
  frame[11] = (frame[0] + 48u);
  frame[12] = *PS_R((frame[1] + 48u));
  *PS_R(frame[11]) = frame[12];
  frame[15] = (frame[0] + 64u);
  frame[16] = *PS_R((frame[1] + 64u));
  *PS_R(frame[15]) = frame[16];
  if (static_cast<uint64_t>(*PS_R((frame[1] + 32u)) != 0u) == 0) {
    goto L2;
  }
  frame[20] = (frame[0] + 64u);
  frame[22] = *PS_R((frame[1] + 32u));
  frame[24] = *PS_R((frame[1] + 64u));
  v73 = ps_call_indirect_1(rt, frame[22], frame[24]);
  frame[21] = v73;
  *PS_R(frame[20]) = frame[21];
L2:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__Function2__t35208bea3b09e0/Copy");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f97(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[359] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 359, (address))
#define PS_FRAME_ARGS frame, psBase, 359
  uint64_t v6, v43, v173, v179, v284, v291, v303, v365, v451, v458, v462, v586, v594, v621, v695, v784;
  uint64_t v799, v800, v805, v806, v821, v840, v843, v848, v872, v880, v885, v891, v894, v899;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 359;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 359, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = frame[1];
  v6 = ps_f117(rt, frame[3], PS_L(5));
  frame[8] = v6;
  frame[9] = frame[8];
  frame[10] = frame[9];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[10] + 48u))) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[11] = frame[9];
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(*PS_R((frame[11] + 48u)))));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  frame[12] = frame[9];
  frame[13] = *PS_R((frame[12] + 16u));
  frame[14] = frame[9];
  frame[15] = *PS_R((frame[14] + 32u));
  frame[16] = 25u;
  frame[42] = PS_L(17);
  frame[44] = frame[1];
  frame[45] = frame[9];
  v43 = ps_f118(rt, frame[44], frame[45], PS_L(47));
  frame[72] = v43;
  frame[43] = frame[72];
  frame[73] = PS_L(17);
  frame[74] = frame[73];
  frame[75] = frame[43];
  frame[76] = (frame[73] + 384u);
L3:;
  if (static_cast<uint64_t>(frame[74] != frame[76]) == 0) {
    goto L5;
  }
  PS_COPY_FIELDS(frame[74], frame[75], 0u, 0u, 16u, 8u);
  frame[74] = (frame[74] + 128u);
  frame[75] = (frame[75] + 128u);
  goto L3;
L5:;
  PS_COPY_FIELDS(frame[74], frame[75], 0u, 0u, 16u, 2u);
  frame[77] = 1u;
  frame[78] = frame[42];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[78] + 144u))) > ps_s64(0u)) == 0) {
    goto L7;
  }
  frame[79] = frame[42];
  v173 = *PS_R((frame[79] + 144u));
  goto L8;
L7:;
  v173 = 1u;
L8:;
  frame[80] = v173;
  frame[81] = 40u;
  frame[122] = PS_L(82);
  frame[124] = frame[80];
  v179 = ps_f119(rt, frame[124], PS_L(126));
  frame[166] = v179;
  frame[123] = frame[166];
  frame[167] = PS_L(82);
  frame[168] = frame[167];
  frame[169] = frame[123];
  frame[170] = (frame[167] + 640u);
L9:;
  if (static_cast<uint64_t>(frame[168] != frame[170]) == 0) {
    goto L11;
  }
  PS_COPY_FIELDS(frame[168], frame[169], 0u, 0u, 16u, 8u);
  frame[168] = (frame[168] + 128u);
  frame[169] = (frame[169] + 128u);
  goto L9;
L11:;
  *PS_R(frame[168]) = *PS_R(frame[169]);
  frame[171] = 1u;
  frame[172] = 0u;
  frame[174] = 0u;
  frame[175] = 0u;
  v284 = ps_heap_alloc_bytes(rt, 1024u);
  frame[176] = v284;
  frame[177] = 1u;
  frame[178] = PS_L(174);
  frame[179] = 1u;
  frame[181] = 0u;
  frame[182] = 0u;
  v291 = ps_heap_alloc_bytes(rt, 1024u);
  frame[183] = v291;
  frame[184] = 1u;
  frame[185] = PS_L(181);
  frame[186] = 1u;
  frame[187] = 12u;
  frame[200] = PS_L(188);
  frame[188] = 200u;
  frame[201] = 4u;
  frame[202] = 0u;
  frame[203] = 0u;
  v303 = ps_text_alloc(rt, 0u);
  frame[204] = v303;
  frame[205] = 0u;
  frame[206] = PS_L(202);
  frame[207] = PS_L(190);
  PS_COPY_FIELDS(frame[207], frame[206], 0u, 0u, 16u, 5u);
  frame[208] = PS_L(190);
  frame[209] = 4u;
  frame[210] = 0u;
  frame[211] = 0u;
  v365 = ps_text_alloc(rt, 0u);
  frame[212] = v365;
  frame[213] = 0u;
  frame[214] = PS_L(210);
  frame[215] = PS_L(195);
  PS_COPY_FIELDS(frame[215], frame[214], 0u, 0u, 16u, 5u);
  frame[216] = PS_L(195);
  frame[199] = 0u;
  frame[217] = 1u;
  frame[218] = frame[200];
  frame[219] = (frame[218] + 192u);
  frame[221] = frame[42];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[221] + 224u))) > ps_s64(0u)) == 0) {
    goto L13;
  }
  frame[222] = frame[42];
  v451 = static_cast<uint64_t>(*PS_R((frame[222] + 256u)) != 0u);
  goto L14;
L13:;
  v451 = 0u;
L14:;
  frame[220] = v451;
  *PS_R(frame[219]) = frame[220];
L15:;
  frame[223] = frame[2];
  frame[224] = 0u;
  v458 = ps_f46(rt);
  frame[224] = v458;
  if (static_cast<uint64_t>(frame[224] == 0u) == 0) {
    goto L91;
  }
  v462 = ps_f44(rt);
  frame[225] = v462;
  frame[226] = frame[42];
  frame[227] = *PS_R((frame[226] + 64u));
  frame[228] = 0u;
  frame[172] = 0u;
L18:;
  if (static_cast<uint64_t>(ps_s64(frame[172]) < ps_s64(frame[80])) == 0) {
    goto L40;
  }
  frame[231] = frame[122];
  frame[230] = (frame[231] + 96u);
  frame[232] = frame[172];
  frame[233] = *PS_R((frame[230] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[232]) < ps_s64(0u)) == 0) {
    goto L21;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L21:;
  if (static_cast<uint64_t>(ps_s64(frame[232]) >= ps_s64(frame[233])) == 0) {
    goto L23;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L23:;
  frame[234] = *PS_R((frame[230] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[234] + (frame[232] * 16u))) != 0u) == 0) {
    goto L39;
  }
  frame[235] = frame[185];
  frame[239] = frame[122];
  frame[238] = (frame[239] + 16u);
  frame[240] = frame[172];
  frame[241] = *PS_R((frame[238] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[240]) < ps_s64(0u)) == 0) {
    goto L26;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L26:;
  if (static_cast<uint64_t>(ps_s64(frame[240]) >= ps_s64(frame[241])) == 0) {
    goto L28;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L28:;
  frame[242] = *PS_R((frame[238] + 48u));
  frame[236] = *PS_R((frame[242] + (frame[240] * 16u)));
  ps_f34(rt, frame[235], frame[236]);
  frame[228] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[228] + 1u))));
  frame[245] = frame[122];
  frame[244] = (frame[245] + 176u);
  frame[246] = frame[172];
  frame[247] = *PS_R((frame[244] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[246]) < ps_s64(0u)) == 0) {
    goto L30;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L30:;
  if (static_cast<uint64_t>(ps_s64(frame[246]) >= ps_s64(frame[247])) == 0) {
    goto L32;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L32:;
  frame[248] = *PS_R((frame[244] + 48u));
  frame[249] = (*PS_R((frame[248] + (frame[246] * 16u))) - frame[225]);
  if (static_cast<uint64_t>(ps_s64(frame[249]) > ps_s64(0u)) == 0) {
    goto L34;
  }
  v586 = frame[249];
  goto L35;
L34:;
  v586 = 0u;
L35:;
  frame[250] = v586;
  if (static_cast<uint64_t>(ps_s64(frame[227]) < ps_s64(0u)) != 0) {
    goto L38;
  }
  v594 = static_cast<uint64_t>(ps_s64(frame[250]) < ps_s64(frame[227]));
  if (v594 == 0) {
    goto L39;
  }
L38:;
  frame[227] = frame[250];
L39:;
  frame[172] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[172] + 1u))));
  goto L18;
L40:;
  frame[251] = static_cast<uint64_t>(ps_s64(frame[228]) < ps_s64(frame[80]));
  if (frame[251] == 0) {
    goto L43;
  }
  frame[252] = frame[185];
  frame[253] = frame[13];
  ps_f34(rt, frame[252], frame[253]);
  if (static_cast<uint64_t>(ps_s64(frame[15]) >= ps_s64(0u)) == 0) {
    goto L43;
  }
  frame[254] = frame[185];
  frame[255] = frame[15];
  ps_f34(rt, frame[254], frame[255]);
L43:;
  frame[256] = frame[185];
  frame[257] = frame[227];
  ps_f120(rt, frame[256], frame[257]);
  v621 = ps_f44(rt);
  frame[258] = v621;
  frame[172] = 0u;
L44:;
  if (static_cast<uint64_t>(ps_s64(frame[172]) < ps_s64(frame[80])) == 0) {
    goto L75;
  }
  frame[261] = frame[122];
  frame[260] = (frame[261] + 96u);
  frame[262] = frame[172];
  frame[263] = *PS_R((frame[260] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[262]) < ps_s64(0u)) == 0) {
    goto L47;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L47:;
  if (static_cast<uint64_t>(ps_s64(frame[262]) >= ps_s64(frame[263])) == 0) {
    goto L49;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L49:;
  frame[264] = *PS_R((frame[260] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[264] + (frame[262] * 16u))) != 0u) == 0) {
    goto L74;
  }
  frame[265] = frame[185];
  frame[269] = frame[122];
  frame[268] = (frame[269] + 16u);
  frame[270] = frame[172];
  frame[271] = *PS_R((frame[268] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[270]) < ps_s64(0u)) == 0) {
    goto L52;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L52:;
  if (static_cast<uint64_t>(ps_s64(frame[270]) >= ps_s64(frame[271])) == 0) {
    goto L54;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L54:;
  frame[272] = *PS_R((frame[268] + 48u));
  frame[266] = *PS_R((frame[272] + (frame[270] * 16u)));
  v695 = ps_f33(rt, frame[265], frame[266]);
  if (v695 == 0) {
    goto L62;
  }
  frame[275] = frame[122];
  frame[274] = (frame[275] + 96u);
  frame[276] = frame[172];
  frame[277] = *PS_R((frame[274] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[276]) < ps_s64(0u)) == 0) {
    goto L57;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L57:;
  if (static_cast<uint64_t>(ps_s64(frame[276]) >= ps_s64(frame[277])) == 0) {
    goto L59;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L59:;
  frame[278] = *PS_R((frame[274] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[278] + (frame[276] * 16u))) == 1u) == 0) {
    goto L61;
  }
  frame[279] = frame[0];
  frame[280] = frame[122];
  frame[281] = frame[178];
  frame[282] = frame[172];
  frame[283] = frame[42];
  frame[284] = frame[200];
  ps_f121(rt, frame[279], frame[280], frame[281], frame[282], frame[283], frame[284]);
  goto L62;
L61:;
  frame[285] = frame[122];
  frame[286] = frame[178];
  frame[287] = frame[172];
  frame[288] = frame[42];
  ps_f122(rt, frame[285], frame[286], frame[287], frame[288]);
L62:;
  frame[291] = frame[122];
  frame[290] = (frame[291] + 96u);
  frame[292] = frame[172];
  frame[293] = *PS_R((frame[290] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[292]) < ps_s64(0u)) == 0) {
    goto L64;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L64:;
  if (static_cast<uint64_t>(ps_s64(frame[292]) >= ps_s64(frame[293])) == 0) {
    goto L66;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L66:;
  frame[294] = *PS_R((frame[290] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[294] + (frame[292] * 16u))) != 0u) == 0) {
    goto L74;
  }
  v784 = frame[258];
  frame[297] = frame[122];
  frame[296] = (frame[297] + 176u);
  frame[298] = frame[172];
  frame[299] = *PS_R((frame[296] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[298]) < ps_s64(0u)) == 0) {
    v800 = v784;
    goto L69;
  }
  v799 = v784;
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L69:;
  if (static_cast<uint64_t>(ps_s64(frame[298]) >= ps_s64(frame[299])) == 0) {
    v806 = v800;
    goto L71;
  }
  v805 = v800;
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L71:;
  frame[300] = *PS_R((frame[296] + 48u));
  v821 = static_cast<uint64_t>(ps_s64(v806) >= ps_s64(*PS_R((frame[300] + (frame[298] * 16u)))));
  if (v821 == 0) {
    goto L74;
  }
  frame[301] = frame[122];
  frame[302] = frame[172];
  ps_f24(rt, frame[301], frame[302]);
L74:;
  frame[172] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[172] + 1u))));
  goto L44;
L75:;
  if (static_cast<uint64_t>(frame[251] != 0u) == 0) {
    goto L80;
  }
  frame[303] = frame[185];
  frame[304] = frame[13];
  v840 = ps_f33(rt, frame[303], frame[304]);
  v843 = static_cast<uint64_t>(v840 != 0u);
  if (v843 == 0) {
    goto L80;
  }
  frame[305] = frame[13];
  frame[306] = 0u;
  v848 = ps_f36(rt, frame[305], frame[306]);
  frame[307] = v848;
  if (static_cast<uint64_t>(ps_s64(frame[307]) >= ps_s64(0u)) == 0) {
    goto L80;
  }
  frame[308] = frame[122];
  frame[309] = frame[178];
  frame[310] = frame[307];
  frame[311] = 0u;
  frame[312] = frame[42];
  ps_f30(rt, frame[308], frame[309], frame[310], frame[311], frame[312]);
L80:;
  if (static_cast<uint64_t>(frame[251] != 0u) == 0) {
    goto L82;
  }
  v872 = static_cast<uint64_t>(ps_s64(frame[15]) >= ps_s64(0u));
  goto L83;
L82:;
  v872 = 0u;
L83:;
  if (static_cast<uint64_t>(v872 != 0u) == 0) {
    goto L85;
  }
  frame[313] = frame[185];
  frame[314] = frame[15];
  v880 = ps_f33(rt, frame[313], frame[314]);
  v885 = static_cast<uint64_t>(v880 != 0u);
  goto L86;
L85:;
  v885 = 0u;
L86:;
  if (static_cast<uint64_t>(v885 != 0u) == 0) {
    goto L15;
  }
  frame[315] = frame[122];
  v891 = ps_f123(rt, frame[315]);
  v894 = static_cast<uint64_t>(v891 != 0u);
  if (v894 == 0) {
    goto L15;
  }
  frame[316] = frame[15];
  frame[317] = 0u;
  v899 = ps_f36(rt, frame[316], frame[317]);
  frame[318] = v899;
  if (static_cast<uint64_t>(ps_s64(frame[318]) >= ps_s64(0u)) == 0) {
    goto L15;
  }
  frame[319] = frame[122];
  frame[320] = frame[178];
  frame[321] = frame[318];
  frame[322] = 1u;
  frame[323] = frame[42];
  ps_f30(rt, frame[319], frame[320], frame[321], frame[322], frame[323]);
  goto L15;
L91:;
  frame[172] = 0u;
L92:;
  if (static_cast<uint64_t>(ps_s64(frame[172]) < ps_s64(frame[80])) == 0) {
    goto L100;
  }
  frame[326] = frame[122];
  frame[325] = (frame[326] + 96u);
  frame[327] = frame[172];
  frame[328] = *PS_R((frame[325] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[327]) < ps_s64(0u)) == 0) {
    goto L95;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L95:;
  if (static_cast<uint64_t>(ps_s64(frame[327]) >= ps_s64(frame[328])) == 0) {
    goto L97;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L97:;
  frame[329] = *PS_R((frame[325] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[329] + (frame[327] * 16u))) != 0u) == 0) {
    goto L99;
  }
  frame[330] = frame[122];
  frame[331] = frame[172];
  ps_f24(rt, frame[330], frame[331]);
L99:;
  frame[172] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[172] + 1u))));
  goto L92;
L100:;
  frame[332] = frame[13];
  (void)(ps_f38(rt, frame[332]));
  if (static_cast<uint64_t>(ps_s64(frame[15]) >= ps_s64(0u)) == 0) {
    goto L102;
  }
  frame[333] = frame[15];
  (void)(ps_f38(rt, frame[333]));
L102:;
  frame[334] = 0u;
  if (frame[217] == 0) {
    goto L105;
  }
  frame[217] = 0u;
  frame[335] = (frame[200] + 112u);
  frame[336] = frame[335];
  ps_f93(rt, frame[336]);
  frame[337] = (frame[200] + 32u);
  frame[338] = frame[337];
  ps_f93(rt, frame[338]);
L105:;
  if (frame[186] == 0) {
    goto L108;
  }
  frame[186] = 0u;
  frame[339] = *PS_R((frame[185] + 48u));
  if (static_cast<uint64_t>(frame[339] == 0u) != 0) {
    goto L108;
  }
  ps_heap_free(rt, frame[339]);
L108:;
  if (frame[179] == 0) {
    goto L111;
  }
  frame[179] = 0u;
  frame[340] = *PS_R((frame[178] + 48u));
  if (static_cast<uint64_t>(frame[340] == 0u) != 0) {
    goto L111;
  }
  ps_heap_free(rt, frame[340]);
L111:;
  if (frame[171] == 0) {
    goto L144;
  }
  frame[171] = 0u;
  frame[341] = (frame[122] + 576u);
  if (*PS_R((frame[341] + 64u)) == 0) {
    goto L116;
  }
  frame[342] = *PS_R((frame[341] + 48u));
  if (static_cast<uint64_t>(frame[342] != 0u) == 0) {
    goto L115;
  }
  ps_heap_free(rt, frame[342]);
L115:;
  *PS_R((frame[341] + 64u)) = 0u;
  *PS_R((frame[341] + 48u)) = 0u;
L116:;
  frame[343] = (frame[122] + 496u);
  if (*PS_R((frame[343] + 64u)) == 0) {
    goto L120;
  }
  frame[344] = *PS_R((frame[343] + 48u));
  if (static_cast<uint64_t>(frame[344] != 0u) == 0) {
    goto L119;
  }
  ps_heap_free(rt, frame[344]);
L119:;
  *PS_R((frame[343] + 64u)) = 0u;
  *PS_R((frame[343] + 48u)) = 0u;
L120:;
  frame[345] = (frame[122] + 416u);
  if (*PS_R((frame[345] + 64u)) == 0) {
    goto L124;
  }
  frame[346] = *PS_R((frame[345] + 48u));
  if (static_cast<uint64_t>(frame[346] != 0u) == 0) {
    goto L123;
  }
  ps_heap_free(rt, frame[346]);
L123:;
  *PS_R((frame[345] + 64u)) = 0u;
  *PS_R((frame[345] + 48u)) = 0u;
L124:;
  frame[347] = (frame[122] + 336u);
  if (*PS_R((frame[347] + 64u)) == 0) {
    goto L128;
  }
  frame[348] = *PS_R((frame[347] + 48u));
  if (static_cast<uint64_t>(frame[348] != 0u) == 0) {
    goto L127;
  }
  ps_heap_free(rt, frame[348]);
L127:;
  *PS_R((frame[347] + 64u)) = 0u;
  *PS_R((frame[347] + 48u)) = 0u;
L128:;
  frame[349] = (frame[122] + 256u);
  if (*PS_R((frame[349] + 64u)) == 0) {
    goto L132;
  }
  frame[350] = *PS_R((frame[349] + 48u));
  if (static_cast<uint64_t>(frame[350] != 0u) == 0) {
    goto L131;
  }
  ps_heap_free(rt, frame[350]);
L131:;
  *PS_R((frame[349] + 64u)) = 0u;
  *PS_R((frame[349] + 48u)) = 0u;
L132:;
  frame[351] = (frame[122] + 176u);
  if (*PS_R((frame[351] + 64u)) == 0) {
    goto L136;
  }
  frame[352] = *PS_R((frame[351] + 48u));
  if (static_cast<uint64_t>(frame[352] != 0u) == 0) {
    goto L135;
  }
  ps_heap_free(rt, frame[352]);
L135:;
  *PS_R((frame[351] + 64u)) = 0u;
  *PS_R((frame[351] + 48u)) = 0u;
L136:;
  frame[353] = (frame[122] + 96u);
  if (*PS_R((frame[353] + 64u)) == 0) {
    goto L140;
  }
  frame[354] = *PS_R((frame[353] + 48u));
  if (static_cast<uint64_t>(frame[354] != 0u) == 0) {
    goto L139;
  }
  ps_heap_free(rt, frame[354]);
L139:;
  *PS_R((frame[353] + 64u)) = 0u;
  *PS_R((frame[353] + 48u)) = 0u;
L140:;
  frame[355] = (frame[122] + 16u);
  if (*PS_R((frame[355] + 64u)) == 0) {
    goto L144;
  }
  frame[356] = *PS_R((frame[355] + 48u));
  if (static_cast<uint64_t>(frame[356] != 0u) == 0) {
    goto L143;
  }
  ps_heap_free(rt, frame[356]);
L143:;
  *PS_R((frame[355] + 64u)) = 0u;
  *PS_R((frame[355] + 48u)) = 0u;
L144:;
  if (frame[77] == 0) {
    goto L146;
  }
  frame[77] = 0u;
  frame[357] = (frame[42] + 336u);
  frame[358] = frame[357];
  ps_f93(rt, frame[358]);
L146:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[334])));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/server/serveUntil__t51606ddd99bf9e6b");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f98(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[24] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 24, (address))
#define PS_FRAME_ARGS frame, psBase, 24
  uint64_t v22, v32;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 24;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 24, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = frame[0];
  frame[3] = (frame[4] + 32u);
  ps_f54(rt, frame[3]);
  frame[6] = frame[0];
  frame[5] = (frame[6] + 32u);
  frame[8] = frame[1];
  frame[7] = *PS_R((frame[8] + 16u));
  frame[10] = frame[1];
  v22 = ps_f70(rt, frame[10]);
  frame[9] = v22;
  ps_f50(rt, frame[5], frame[7], frame[9]);
  frame[11] = frame[0];
  frame[13] = 2u;
  frame[12] = PS_L(14);
  frame[17] = 58u;
  v32 = ps_f88(rt, frame[17], PS_L(19));
  frame[21] = v32;
  frame[16] = frame[21];
  frame[22] = PS_L(14);
  PS_COPY_FIELDS(frame[22], frame[16], 0u, 0u, 16u, 3u);
  frame[23] = frame[2];
  ps_f9(rt, frame[11], frame[12], frame[23]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Response/text");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f99(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v11, v21, v30;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  if (static_cast<uint64_t>(ps_s64(l0) >= ps_s64(100u)) == 0) {
    goto L2;
  }
  v11 = static_cast<uint64_t>(ps_s64(l0) < ps_s64(200u));
  goto L3;
L2:;
  v11 = 0u;
L3:;
  if (static_cast<uint64_t>(v11 != 0u) == 0) {
    goto L5;
  }
  v21 = 1u;
  goto L6;
L5:;
  v21 = static_cast<uint64_t>(l0 == 204u);
L6:;
  if (static_cast<uint64_t>(v21 != 0u) == 0) {
    goto L8;
  }
  v30 = 1u;
  goto L9;
L8:;
  v30 = static_cast<uint64_t>(l0 == 304u);
L9:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v30)));
  ps_fault("missing return in IR function /std/http/status_has_no_body");
}

uint64_t ps_f100(Rt &rt, uint64_t a0) {
  uint64_t frame[12] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 12;
  frame[0] = a0;
  if (static_cast<uint64_t>(*PS_R((frame[0] + 16u)) == 0u) == 0) {
    goto L2;
  }
  frame[2] = 0u;
  ps_f47(rt, frame[2]);
L2:;
  frame[4] = (frame[0] + 16u);
  frame[5] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) - 1u))));
  *PS_R(frame[4]) = frame[5];
  frame[7] = *PS_R((frame[0] + 48u));
  frame[9] = *PS_R((frame[0] + 16u));
  frame[11] = 0u;
  ps_f67(rt, frame[7], frame[9], frame[11]);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/popByte");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f101(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[9] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v19;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 9;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) != 0) {
    goto L3;
  }
  v19 = static_cast<uint64_t>(ps_s64(frame[1]) > ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((UINT64_C(0x3fffffff) - *PS_R((frame[0] + 16u))))))));
  if (v19 == 0) {
    goto L4;
  }
L3:;
  ps_f47(rt, frame[1]);
L4:;
  frame[5] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 16u)) + frame[1]))));
  if (static_cast<uint64_t>(ps_s64(frame[5]) > ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L10;
  }
  frame[8] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 32u)) * 2u))));
  if (static_cast<uint64_t>(ps_s64(frame[8]) < ps_s64(frame[5])) == 0) {
    goto L7;
  }
  frame[8] = frame[5];
L7:;
  if (static_cast<uint64_t>(ps_s64(frame[8]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L9;
  }
  frame[8] = UINT64_C(0x3fffffff);
L9:;
  ps_f58(rt, frame[0], frame[8]);
L10:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/growTo");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f102(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[11] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v24, v26, v29;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 11;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = *PS_R((frame[0] + 32u));
L1:;
  if (static_cast<uint64_t>(ps_s64(frame[3]) > ps_s64(0u)) == 0) {
    goto L5;
  }
  frame[5] = *PS_R((frame[0] + 16u));
  frame[7] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[3] - 1u))));
  v24 = ps_f66(rt, frame[5], frame[7]);
  frame[4] = v24;
  v26 = ps_f85(rt, frame[4]);
  v29 = static_cast<uint64_t>(v26 != 0u);
  if (v29 == 0) {
    goto L5;
  }
  frame[3] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[3] - 1u))));
  goto L1;
L5:;
  frame[9] = 2u;
  frame[10] = *PS_R((frame[0] + 16u));
  *PS_R(frame[1]) = frame[9];
  *PS_R((frame[1] + 16u)) = frame[10];
  *PS_R((frame[1] + 32u)) = frame[3];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/trimEnd");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f103(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[16] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v19, v21, v24;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 16;
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = 0u;
L1:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(*PS_R((frame[0] + 32u)))) == 0) {
    goto L5;
  }
  frame[5] = *PS_R((frame[0] + 16u));
  v19 = ps_f66(rt, frame[5], frame[2]);
  frame[4] = v19;
  v21 = ps_f85(rt, frame[4]);
  v24 = static_cast<uint64_t>(v21 != 0u);
  if (v24 == 0) {
    goto L5;
  }
  frame[2] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[2] + 1u))));
  goto L1;
L5:;
  frame[9] = 2u;
  frame[12] = *PS_R((frame[0] + 16u));
  frame[15] = (frame[12] + frame[2]);
  frame[11] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[0] + 32u)) - frame[2]))));
  *PS_R(frame[1]) = frame[9];
  *PS_R((frame[1] + 16u)) = frame[15];
  *PS_R((frame[1] + 32u)) = frame[11];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/text/view/StringView/trimStart");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f104(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0, l13 = 0, l14 = 0, l15 = 0, l16 = 0, l17 = 0, l18 = 0, l19 = 0, l20 = 0, l21 = 0, l22 = 0, l23 = 0, l24 = 0, l25 = 0, l26 = 0, l27 = 0, l28 = 0, l29 = 0, l30 = 0, l31 = 0, l32 = 0, l33 = 0, l34 = 0, l35 = 0, l36 = 0, l37 = 0, l38 = 0, l39 = 0, l40 = 0, l41 = 0, l42 = 0, l43 = 0, l44 = 0, l45 = 0, l46 = 0, l47 = 0, l48 = 0, l49 = 0, l50 = 0, l51 = 0, l52 = 0, l53 = 0, l54 = 0;
  uint64_t v22, v27, v46, v54, v110, v118, v183, v199, v207, v215, v217, v239, v247, v249, v297, v316;
  uint64_t v324, v326, v345, v353, v355;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 55;
  l3 = a3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  if (static_cast<uint64_t>(l3 == 0u) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  if (static_cast<uint64_t>(ps_s64(l3) > ps_s64(l1)) == 0) {
    goto L4;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
L4:;
  if (static_cast<uint64_t>(l3 == 1u) == 0) {
    goto L6;
  }
  l8 = 0u;
  v22 = ps_f66(rt, l2, l8);
  l6 = v22;
  v27 = ps_f63(rt, l0, l1, l6);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v27)));
L6:;
  l9 = 1u;
  l10 = UINT64_C(0xffffffffffffffff);
  l11 = 0u;
  l12 = 1u;
L7:;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l12))))) < ps_s64(l3)) == 0) {
    goto L15;
  }
  l14 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l12))));
  v46 = ps_f66(rt, l2, l14);
  l15 = v46;
  l17 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l10 + l12))));
  v54 = ps_f66(rt, l2, l17);
  l18 = v54;
  if (static_cast<uint64_t>(l15 < l18) == 0) {
    goto L10;
  }
  l11 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l12))));
  l12 = 1u;
  l9 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 - l10))));
  goto L7;
L10:;
  if (static_cast<uint64_t>(l15 == l18) == 0) {
    goto L14;
  }
  if (static_cast<uint64_t>(l12 != l9) == 0) {
    goto L13;
  }
  l12 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l12 + 1u))));
  goto L7;
L13:;
  l11 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l9))));
  l12 = 1u;
  goto L7;
L14:;
  l10 = l11;
  l11 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + 1u))));
  l12 = 1u;
  l9 = 1u;
  goto L7;
L15:;
  l19 = l9;
  l20 = UINT64_C(0xffffffffffffffff);
  l9 = 1u;
  l11 = 0u;
  l12 = 1u;
L16:;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l12))))) < ps_s64(l3)) == 0) {
    goto L24;
  }
  l22 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l12))));
  v110 = ps_f66(rt, l2, l22);
  l23 = v110;
  l25 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l20 + l12))));
  v118 = ps_f66(rt, l2, l25);
  l26 = v118;
  if (static_cast<uint64_t>(l26 < l23) == 0) {
    goto L19;
  }
  l11 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l12))));
  l12 = 1u;
  l9 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 - l20))));
  goto L16;
L19:;
  if (static_cast<uint64_t>(l23 == l26) == 0) {
    goto L23;
  }
  if (static_cast<uint64_t>(l12 != l9) == 0) {
    goto L22;
  }
  l12 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l12 + 1u))));
  goto L16;
L22:;
  l11 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + l9))));
  l12 = 1u;
  goto L16;
L23:;
  l20 = l11;
  l11 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l11 + 1u))));
  l12 = 1u;
  l9 = 1u;
  goto L16;
L24:;
  l27 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l20 + 1u))));
  l28 = l9;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l20 + 1u))))) < ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l10 + 1u)))))) == 0) {
    goto L26;
  }
  l27 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l10 + 1u))));
  l28 = l19;
L26:;
  l29 = 0u;
  l34 = (l2 + l28);
  v183 = ps_f62(rt, l2, l34, l27);
  if (static_cast<uint64_t>(v183 == 0u) == 0) {
    goto L48;
  }
  l36 = 0u;
L29:;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l3))))) <= ps_s64(l1)) == 0) {
    goto L68;
  }
  if (static_cast<uint64_t>(ps_s64(l27) > ps_s64(l36)) == 0) {
    goto L32;
  }
  v199 = l27;
  goto L33;
L32:;
  v199 = l36;
L33:;
  l37 = v199;
L34:;
  if (static_cast<uint64_t>(ps_s64(l37) < ps_s64(l3)) == 0) {
    goto L38;
  }
  v207 = ps_f66(rt, l2, l37);
  l41 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l37))));
  v215 = ps_f66(rt, l0, l41);
  v217 = static_cast<uint64_t>(v207 == v215);
  if (v217 == 0) {
    goto L38;
  }
  l37 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l37 + 1u))));
  goto L34;
L38:;
  if (static_cast<uint64_t>(ps_s64(l37) >= ps_s64(l3)) == 0) {
    goto L47;
  }
  l37 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l27 - 1u))));
L40:;
  if (static_cast<uint64_t>(ps_s64(l36) < ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l37 + 1u)))))) == 0) {
    goto L44;
  }
  v239 = ps_f66(rt, l2, l37);
  l45 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l37))));
  v247 = ps_f66(rt, l0, l45);
  v249 = static_cast<uint64_t>(v239 == v247);
  if (v249 == 0) {
    goto L44;
  }
  l37 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l37 - 1u))));
  goto L40;
L44:;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l37 + 1u))))) < ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l36 + 1u)))))) == 0) {
    goto L46;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(l29)));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L46:;
  l29 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l28))));
  l36 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l3 - l28))));
  goto L29;
L47:;
  l29 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l37)))) - l27)))) + 1u))));
  l36 = 0u;
  goto L29;
L48:;
  if (static_cast<uint64_t>(ps_s64(l27) > ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l3 - l27)))))) == 0) {
    goto L50;
  }
  v297 = l27;
  goto L51;
L50:;
  v297 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l3 - l27))));
L51:;
  l28 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v297 + 1u))));
L52:;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l3))))) <= ps_s64(l1)) == 0) {
    goto L68;
  }
  l46 = l27;
L54:;
  if (static_cast<uint64_t>(ps_s64(l46) < ps_s64(l3)) == 0) {
    goto L58;
  }
  v316 = ps_f66(rt, l2, l46);
  l50 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l46))));
  v324 = ps_f66(rt, l0, l50);
  v326 = static_cast<uint64_t>(v316 == v324);
  if (v326 == 0) {
    goto L58;
  }
  l46 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l46 + 1u))));
  goto L54;
L58:;
  if (static_cast<uint64_t>(ps_s64(l46) >= ps_s64(l3)) == 0) {
    goto L67;
  }
  l46 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l27 - 1u))));
L60:;
  if (static_cast<uint64_t>(ps_s64(l46) >= ps_s64(0u)) == 0) {
    goto L64;
  }
  v345 = ps_f66(rt, l2, l46);
  l54 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l46))));
  v353 = ps_f66(rt, l0, l54);
  v355 = static_cast<uint64_t>(v345 == v353);
  if (v355 == 0) {
    goto L64;
  }
  l46 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l46 - 1u))));
  goto L60;
L64:;
  if (static_cast<uint64_t>(ps_s64(l46) < ps_s64(0u)) == 0) {
    goto L66;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(l29)));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L66:;
  l29 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l28))));
  goto L52;
L67:;
  l29 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l29 + l46)))) - l27)))) + 1u))));
  goto L52;
L68:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
  ps_fault("missing return in IR function /std/text/view/twoWayFind");
}

uint64_t ps_f105(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[30] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 30, (address))
#define PS_FRAME_ARGS frame, psBase, 30
  uint64_t v13, v48;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 30;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 30, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = frame[0];
  frame[4] = frame[3];
  frame[5] = frame[1];
  frame[6] = frame[2];
  frame[7] = frame[6];
  frame[9] = 2u;
  frame[8] = PS_L(10);
  frame[13] = 59u;
  v13 = ps_f88(rt, frame[13], PS_L(15));
  frame[17] = v13;
  frame[12] = frame[17];
  frame[18] = PS_L(10);
  PS_COPY_FIELDS(frame[18], frame[12], 0u, 0u, 16u, 3u);
  frame[20] = 2u;
  frame[19] = PS_L(21);
  frame[24] = 60u;
  v48 = ps_f88(rt, frame[24], PS_L(26));
  frame[28] = v48;
  frame[23] = frame[28];
  frame[29] = PS_L(21);
  PS_COPY_FIELDS(frame[29], frame[23], 0u, 0u, 16u, 3u);
  ps_f98(rt, frame[7], frame[8], frame[19]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda0");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f106(Rt &rt, uint64_t a0) {
  uint64_t frame[4] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v2;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 4;
  frame[0] = a0;
  v2 = ps_heap_alloc(rt, 1u);
  frame[2] = v2;
  frame[3] = *PS_R(frame[0]);
  *PS_R(frame[2]) = frame[3];
  {
    const uint64_t psResult = frame[2];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /__fn_clone__app_routes__lambda0");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f107(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  ps_heap_free(rt, l0);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_release__app_routes__lambda0");
}

uint64_t ps_f108(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  ps_f124(rt, l0, l1, l2);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda1");
}

uint64_t ps_f109(Rt &rt, uint64_t a0) {
  uint64_t frame[4] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v2;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 4;
  frame[0] = a0;
  v2 = ps_heap_alloc(rt, 1u);
  frame[2] = v2;
  frame[3] = *PS_R(frame[0]);
  *PS_R(frame[2]) = frame[3];
  {
    const uint64_t psResult = frame[2];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /__fn_clone__app_routes__lambda1");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f110(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  ps_heap_free(rt, l0);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_release__app_routes__lambda1");
}

uint64_t ps_f111(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[26] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 26, (address))
#define PS_FRAME_ARGS frame, psBase, 26
  uint64_t v47;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 26;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 26, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = frame[0];
  frame[4] = frame[3];
  frame[5] = frame[1];
  frame[6] = frame[2];
  frame[7] = frame[6];
  frame[9] = 2u;
  frame[8] = PS_L(10);
  frame[13] = frame[5];
  frame[12] = (frame[13] + 304u);
  frame[14] = PS_L(10);
  PS_COPY_FIELDS(frame[14], frame[12], 0u, 0u, 16u, 3u);
  frame[16] = 2u;
  frame[15] = PS_L(17);
  frame[20] = 13u;
  v47 = ps_f88(rt, frame[20], PS_L(22));
  frame[24] = v47;
  frame[19] = frame[24];
  frame[25] = PS_L(17);
  PS_COPY_FIELDS(frame[25], frame[19], 0u, 0u, 16u, 3u);
  ps_f98(rt, frame[7], frame[8], frame[15]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda2");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f112(Rt &rt, uint64_t a0) {
  uint64_t frame[4] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v2;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 4;
  frame[0] = a0;
  v2 = ps_heap_alloc(rt, 1u);
  frame[2] = v2;
  frame[3] = *PS_R(frame[0]);
  *PS_R(frame[2]) = frame[3];
  {
    const uint64_t psResult = frame[2];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /__fn_clone__app_routes__lambda2");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f113(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  ps_heap_free(rt, l0);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_release__app_routes__lambda2");
}

uint64_t ps_f114(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 3;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  ps_f125(rt, l0, l1, l2);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_invoke___Function2__t35208bea3b09e0__app_routes__lambda3");
}

uint64_t ps_f115(Rt &rt, uint64_t a0) {
  uint64_t frame[4] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v2;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 4;
  frame[0] = a0;
  v2 = ps_heap_alloc(rt, 1u);
  frame[2] = v2;
  frame[3] = *PS_R(frame[0]);
  *PS_R(frame[2]) = frame[3];
  {
    const uint64_t psResult = frame[2];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /__fn_clone__app_routes__lambda3");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f116(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  ps_heap_free(rt, l0);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /__fn_release__app_routes__lambda3");
}

uint64_t ps_f117(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[41] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v60, v96, v113, v155, v162;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 41;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 224u))) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[4] = 3u;
  frame[5] = UINT64_C(0xffffffffffffffff);
  frame[6] = UINT64_C(0xffffffffffffffff);
  frame[7] = *PS_R((frame[0] + 224u));
  *PS_R(frame[1]) = frame[4];
  *PS_R((frame[1] + 16u)) = frame[5];
  *PS_R((frame[1] + 32u)) = frame[6];
  *PS_R((frame[1] + 48u)) = frame[7];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  frame[10] = *PS_R((frame[0] + 304u));
  if (static_cast<uint64_t>(ps_s64(frame[10]) < ps_s64(0u)) == 0) {
    goto L4;
  }
  frame[12] = *PS_R((frame[0] + 16u));
  v60 = ps_f27(rt, frame[0], frame[12]);
  frame[10] = v60;
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[10]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  frame[15] = 3u;
  frame[16] = UINT64_C(0xffffffffffffffff);
  frame[17] = UINT64_C(0xffffffffffffffff);
  *PS_R(frame[1]) = frame[15];
  *PS_R((frame[1] + 16u)) = frame[16];
  *PS_R((frame[1] + 32u)) = frame[17];
  *PS_R((frame[1] + 48u)) = frame[10];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[19] = UINT64_C(0xffffffffffffffff);
  v96 = ps_f126(rt, frame[0]);
  if (v96 == 0) {
    goto L11;
  }
  frame[19] = *PS_R((frame[0] + 320u));
  if (static_cast<uint64_t>(ps_s64(frame[19]) < ps_s64(0u)) == 0) {
    goto L9;
  }
  frame[23] = *PS_R((frame[0] + 272u));
  v113 = ps_f27(rt, frame[0], frame[23]);
  frame[19] = v113;
L9:;
  if (static_cast<uint64_t>(ps_s64(frame[19]) < ps_s64(0u)) == 0) {
    goto L11;
  }
  (void)(ps_f38(rt, frame[10]));
  frame[27] = 3u;
  frame[28] = UINT64_C(0xffffffffffffffff);
  frame[29] = UINT64_C(0xffffffffffffffff);
  *PS_R(frame[1]) = frame[27];
  *PS_R((frame[1] + 16u)) = frame[28];
  *PS_R((frame[1] + 32u)) = frame[29];
  *PS_R((frame[1] + 48u)) = frame[19];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L11:;
  if (*PS_R((frame[0] + 128u)) == 0) {
    goto L14;
  }
  v155 = ps_f40(rt, frame[10]);
  frame[33] = v155;
  ps_emit("listening on ", 13, 2);
  ps_emit(std::to_string(static_cast<int32_t>(frame[33])), 3);
  if (static_cast<uint64_t>(ps_s64(frame[19]) >= ps_s64(0u)) == 0) {
    goto L14;
  }
  v162 = ps_f40(rt, frame[19]);
  frame[35] = v162;
  ps_emit("redirecting on ", 15, 2);
  ps_emit(std::to_string(static_cast<int32_t>(frame[35])), 3);
L14:;
  frame[37] = 3u;
  frame[40] = 0u;
  *PS_R(frame[1]) = frame[37];
  *PS_R((frame[1] + 16u)) = frame[10];
  *PS_R((frame[1] + 32u)) = frame[19];
  *PS_R((frame[1] + 48u)) = frame[40];
  {
    const uint64_t psResult = frame[1];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/server/open_listeners");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f118(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[52] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 52, (address))
#define PS_FRAME_ARGS frame, psBase, 52
  uint64_t v147, v261, v263, v271;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 52;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 52, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 25u;
  frame[29] = PS_L(4);
  frame[30] = frame[0];
  frame[31] = PS_L(4);
  frame[32] = frame[31];
  frame[33] = frame[30];
  frame[34] = (frame[31] + 384u);
L1:;
  if (static_cast<uint64_t>(frame[32] != frame[34]) == 0) {
    goto L3;
  }
  PS_COPY_FIELDS(frame[32], frame[33], 0u, 0u, 16u, 8u);
  frame[32] = (frame[32] + 128u);
  frame[33] = (frame[33] + 128u);
  goto L1;
L3:;
  PS_COPY_FIELDS(frame[32], frame[33], 0u, 0u, 16u, 2u);
  frame[35] = (frame[29] + 336u);
  frame[36] = (frame[30] + 336u);
  frame[37] = frame[35];
  frame[38] = frame[36];
  ps_f127(rt, frame[37], frame[38]);
  frame[39] = 1u;
  frame[40] = frame[0];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[40] + 288u))) <= ps_s64(0u)) == 0) {
    goto L5;
  }
  frame[41] = frame[29];
  frame[42] = (frame[41] + 288u);
  frame[45] = frame[1];
  frame[44] = *PS_R((frame[45] + 16u));
  v147 = ps_f40(rt, frame[44]);
  frame[43] = v147;
  *PS_R(frame[42]) = frame[43];
L5:;
  frame[39] = 0u;
  frame[46] = frame[29];
  frame[47] = frame[2];
  frame[48] = frame[46];
  frame[49] = (frame[2] + 384u);
L6:;
  if (static_cast<uint64_t>(frame[47] != frame[49]) == 0) {
    goto L8;
  }
  PS_COPY_FIELDS(frame[47], frame[48], 0u, 0u, 16u, 8u);
  frame[47] = (frame[47] + 128u);
  frame[48] = (frame[48] + 128u);
  goto L6;
L8:;
  PS_COPY_FIELDS(frame[47], frame[48], 0u, 0u, 16u, 2u);
  v261 = frame[2];
  if (frame[39] == 0) {
    v271 = v261;
    goto L10;
  }
  v263 = v261;
  frame[39] = 0u;
  frame[50] = (frame[29] + 336u);
  frame[51] = frame[50];
  ps_f93(rt, frame[51]);
  v271 = v263;
L10:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return v271;
  ps_fault("missing return in IR function /std/http/server/running_config");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f119(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[202] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 202, (address))
#define PS_FRAME_ARGS frame, psBase, 202
  uint64_t v7, v67, v127, v187, v247, v307, v367, v427, v552, v655, v758, v861, v964, v1067, v1170, v1273;
  uint64_t v1417, v1419, v1430, v1439, v1442, v1455, v1465, v1474, v1477, v1490, v1500, v1509, v1512, v1525, v1535, v1544;
  uint64_t v1547, v1560, v1570, v1579, v1582, v1595, v1605, v1614, v1617, v1630, v1640, v1649, v1652, v1665, v1675, v1684;
  uint64_t v1687, v1700;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 202;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 202, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = 40u;
  frame[43] = PS_L(3);
  frame[45] = 0u;
  frame[46] = 0u;
  v7 = ps_heap_alloc(rt, 1024u);
  frame[47] = v7;
  frame[48] = 1u;
  frame[49] = PS_L(45);
  frame[50] = PS_L(4);
  PS_COPY_FIELDS(frame[50], frame[49], 0u, 0u, 16u, 5u);
  frame[51] = PS_L(4);
  frame[53] = 0u;
  frame[54] = 0u;
  v67 = ps_heap_alloc(rt, 1024u);
  frame[55] = v67;
  frame[56] = 1u;
  frame[57] = PS_L(53);
  frame[58] = PS_L(9);
  PS_COPY_FIELDS(frame[58], frame[57], 0u, 0u, 16u, 5u);
  frame[59] = PS_L(9);
  frame[61] = 0u;
  frame[62] = 0u;
  v127 = ps_heap_alloc(rt, 1024u);
  frame[63] = v127;
  frame[64] = 1u;
  frame[65] = PS_L(61);
  frame[66] = PS_L(14);
  PS_COPY_FIELDS(frame[66], frame[65], 0u, 0u, 16u, 5u);
  frame[67] = PS_L(14);
  frame[69] = 0u;
  frame[70] = 0u;
  v187 = ps_heap_alloc(rt, 1024u);
  frame[71] = v187;
  frame[72] = 1u;
  frame[73] = PS_L(69);
  frame[74] = PS_L(19);
  PS_COPY_FIELDS(frame[74], frame[73], 0u, 0u, 16u, 5u);
  frame[75] = PS_L(19);
  frame[77] = 0u;
  frame[78] = 0u;
  v247 = ps_heap_alloc(rt, 1024u);
  frame[79] = v247;
  frame[80] = 1u;
  frame[81] = PS_L(77);
  frame[82] = PS_L(24);
  PS_COPY_FIELDS(frame[82], frame[81], 0u, 0u, 16u, 5u);
  frame[83] = PS_L(24);
  frame[85] = 0u;
  frame[86] = 0u;
  v307 = ps_heap_alloc(rt, 1024u);
  frame[87] = v307;
  frame[88] = 1u;
  frame[89] = PS_L(85);
  frame[90] = PS_L(29);
  PS_COPY_FIELDS(frame[90], frame[89], 0u, 0u, 16u, 5u);
  frame[91] = PS_L(29);
  frame[93] = 0u;
  frame[94] = 0u;
  v367 = ps_heap_alloc(rt, 1024u);
  frame[95] = v367;
  frame[96] = 1u;
  frame[97] = PS_L(93);
  frame[98] = PS_L(34);
  PS_COPY_FIELDS(frame[98], frame[97], 0u, 0u, 16u, 5u);
  frame[99] = PS_L(34);
  frame[101] = 0u;
  frame[102] = 0u;
  v427 = ps_heap_alloc(rt, 1024u);
  frame[103] = v427;
  frame[104] = 1u;
  frame[105] = PS_L(101);
  frame[106] = PS_L(39);
  PS_COPY_FIELDS(frame[106], frame[105], 0u, 0u, 16u, 5u);
  frame[107] = PS_L(39);
  frame[108] = 1u;
  frame[109] = 0u;
L1:;
  if (static_cast<uint64_t>(ps_s64(frame[109]) < ps_s64(frame[0])) == 0) {
    goto L123;
  }
  frame[111] = frame[43];
  frame[110] = (frame[111] + 16u);
  frame[112] = UINT64_C(0xffffffffffffffff);
  frame[113] = *PS_R((frame[110] + 16u));
  frame[114] = *PS_R((frame[110] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[113]) < ps_s64(0u)) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[114]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[113]) > ps_s64(frame[114])) == 0) {
    goto L8;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  if (static_cast<uint64_t>(ps_s64(frame[114]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L10;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L10:;
  if (static_cast<uint64_t>(frame[113] == frame[114]) == 0) {
    goto L17;
  }
  if (static_cast<uint64_t>(ps_s64(frame[114]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L13;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L13:;
  if (static_cast<uint64_t>(frame[114] == 0u) == 0) {
    goto L15;
  }
  frame[115] = 1u;
  goto L16;
L15:;
  frame[115] = (frame[114] + frame[114]);
L16:;
  frame[116] = (frame[110] + 48u);
  v552 = ps_heap_realloc(rt, *PS_R((frame[110] + 48u)), frame[115]);
  frame[117] = v552;
  *PS_R(frame[116]) = frame[117];
  *PS_R((frame[110] + 32u)) = frame[115];
  frame[118] = 1u;
  *PS_R((frame[110] + 64u)) = frame[118];
L17:;
  *PS_R((*PS_R((frame[110] + 48u)) + (frame[113] * 16u))) = frame[112];
  *PS_R((frame[110] + 16u)) = (frame[113] + 1u);
  frame[120] = frame[43];
  frame[119] = (frame[120] + 96u);
  frame[121] = 0u;
  frame[122] = *PS_R((frame[119] + 16u));
  frame[123] = *PS_R((frame[119] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[122]) < ps_s64(0u)) == 0) {
    goto L19;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L19:;
  if (static_cast<uint64_t>(ps_s64(frame[123]) < ps_s64(0u)) == 0) {
    goto L21;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L21:;
  if (static_cast<uint64_t>(ps_s64(frame[122]) > ps_s64(frame[123])) == 0) {
    goto L23;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L23:;
  if (static_cast<uint64_t>(ps_s64(frame[123]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L25;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L25:;
  if (static_cast<uint64_t>(frame[122] == frame[123]) == 0) {
    goto L32;
  }
  if (static_cast<uint64_t>(ps_s64(frame[123]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L28;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L28:;
  if (static_cast<uint64_t>(frame[123] == 0u) == 0) {
    goto L30;
  }
  frame[124] = 1u;
  goto L31;
L30:;
  frame[124] = (frame[123] + frame[123]);
L31:;
  frame[125] = (frame[119] + 48u);
  v655 = ps_heap_realloc(rt, *PS_R((frame[119] + 48u)), frame[124]);
  frame[126] = v655;
  *PS_R(frame[125]) = frame[126];
  *PS_R((frame[119] + 32u)) = frame[124];
  frame[127] = 1u;
  *PS_R((frame[119] + 64u)) = frame[127];
L32:;
  *PS_R((*PS_R((frame[119] + 48u)) + (frame[122] * 16u))) = frame[121];
  *PS_R((frame[119] + 16u)) = (frame[122] + 1u);
  frame[129] = frame[43];
  frame[128] = (frame[129] + 176u);
  frame[130] = 0u;
  frame[131] = *PS_R((frame[128] + 16u));
  frame[132] = *PS_R((frame[128] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[131]) < ps_s64(0u)) == 0) {
    goto L34;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L34:;
  if (static_cast<uint64_t>(ps_s64(frame[132]) < ps_s64(0u)) == 0) {
    goto L36;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L36:;
  if (static_cast<uint64_t>(ps_s64(frame[131]) > ps_s64(frame[132])) == 0) {
    goto L38;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L38:;
  if (static_cast<uint64_t>(ps_s64(frame[132]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L40;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L40:;
  if (static_cast<uint64_t>(frame[131] == frame[132]) == 0) {
    goto L47;
  }
  if (static_cast<uint64_t>(ps_s64(frame[132]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L43;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L43:;
  if (static_cast<uint64_t>(frame[132] == 0u) == 0) {
    goto L45;
  }
  frame[133] = 1u;
  goto L46;
L45:;
  frame[133] = (frame[132] + frame[132]);
L46:;
  frame[134] = (frame[128] + 48u);
  v758 = ps_heap_realloc(rt, *PS_R((frame[128] + 48u)), frame[133]);
  frame[135] = v758;
  *PS_R(frame[134]) = frame[135];
  *PS_R((frame[128] + 32u)) = frame[133];
  frame[136] = 1u;
  *PS_R((frame[128] + 64u)) = frame[136];
L47:;
  *PS_R((*PS_R((frame[128] + 48u)) + (frame[131] * 16u))) = frame[130];
  *PS_R((frame[128] + 16u)) = (frame[131] + 1u);
  frame[138] = frame[43];
  frame[137] = (frame[138] + 256u);
  frame[139] = 0u;
  frame[140] = *PS_R((frame[137] + 16u));
  frame[141] = *PS_R((frame[137] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[140]) < ps_s64(0u)) == 0) {
    goto L49;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L49:;
  if (static_cast<uint64_t>(ps_s64(frame[141]) < ps_s64(0u)) == 0) {
    goto L51;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L51:;
  if (static_cast<uint64_t>(ps_s64(frame[140]) > ps_s64(frame[141])) == 0) {
    goto L53;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L53:;
  if (static_cast<uint64_t>(ps_s64(frame[141]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L55;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L55:;
  if (static_cast<uint64_t>(frame[140] == frame[141]) == 0) {
    goto L62;
  }
  if (static_cast<uint64_t>(ps_s64(frame[141]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L58;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L58:;
  if (static_cast<uint64_t>(frame[141] == 0u) == 0) {
    goto L60;
  }
  frame[142] = 1u;
  goto L61;
L60:;
  frame[142] = (frame[141] + frame[141]);
L61:;
  frame[143] = (frame[137] + 48u);
  v861 = ps_heap_realloc(rt, *PS_R((frame[137] + 48u)), frame[142]);
  frame[144] = v861;
  *PS_R(frame[143]) = frame[144];
  *PS_R((frame[137] + 32u)) = frame[142];
  frame[145] = 1u;
  *PS_R((frame[137] + 64u)) = frame[145];
L62:;
  *PS_R((*PS_R((frame[137] + 48u)) + (frame[140] * 16u))) = frame[139];
  *PS_R((frame[137] + 16u)) = (frame[140] + 1u);
  frame[147] = frame[43];
  frame[146] = (frame[147] + 336u);
  frame[148] = 0u;
  frame[149] = *PS_R((frame[146] + 16u));
  frame[150] = *PS_R((frame[146] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[149]) < ps_s64(0u)) == 0) {
    goto L64;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L64:;
  if (static_cast<uint64_t>(ps_s64(frame[150]) < ps_s64(0u)) == 0) {
    goto L66;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L66:;
  if (static_cast<uint64_t>(ps_s64(frame[149]) > ps_s64(frame[150])) == 0) {
    goto L68;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L68:;
  if (static_cast<uint64_t>(ps_s64(frame[150]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L70;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L70:;
  if (static_cast<uint64_t>(frame[149] == frame[150]) == 0) {
    goto L77;
  }
  if (static_cast<uint64_t>(ps_s64(frame[150]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L73;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L73:;
  if (static_cast<uint64_t>(frame[150] == 0u) == 0) {
    goto L75;
  }
  frame[151] = 1u;
  goto L76;
L75:;
  frame[151] = (frame[150] + frame[150]);
L76:;
  frame[152] = (frame[146] + 48u);
  v964 = ps_heap_realloc(rt, *PS_R((frame[146] + 48u)), frame[151]);
  frame[153] = v964;
  *PS_R(frame[152]) = frame[153];
  *PS_R((frame[146] + 32u)) = frame[151];
  frame[154] = 1u;
  *PS_R((frame[146] + 64u)) = frame[154];
L77:;
  *PS_R((*PS_R((frame[146] + 48u)) + (frame[149] * 16u))) = frame[148];
  *PS_R((frame[146] + 16u)) = (frame[149] + 1u);
  frame[156] = frame[43];
  frame[155] = (frame[156] + 416u);
  frame[157] = 0u;
  frame[158] = *PS_R((frame[155] + 16u));
  frame[159] = *PS_R((frame[155] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[158]) < ps_s64(0u)) == 0) {
    goto L79;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L79:;
  if (static_cast<uint64_t>(ps_s64(frame[159]) < ps_s64(0u)) == 0) {
    goto L81;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L81:;
  if (static_cast<uint64_t>(ps_s64(frame[158]) > ps_s64(frame[159])) == 0) {
    goto L83;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L83:;
  if (static_cast<uint64_t>(ps_s64(frame[159]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L85;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L85:;
  if (static_cast<uint64_t>(frame[158] == frame[159]) == 0) {
    goto L92;
  }
  if (static_cast<uint64_t>(ps_s64(frame[159]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L88;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L88:;
  if (static_cast<uint64_t>(frame[159] == 0u) == 0) {
    goto L90;
  }
  frame[160] = 1u;
  goto L91;
L90:;
  frame[160] = (frame[159] + frame[159]);
L91:;
  frame[161] = (frame[155] + 48u);
  v1067 = ps_heap_realloc(rt, *PS_R((frame[155] + 48u)), frame[160]);
  frame[162] = v1067;
  *PS_R(frame[161]) = frame[162];
  *PS_R((frame[155] + 32u)) = frame[160];
  frame[163] = 1u;
  *PS_R((frame[155] + 64u)) = frame[163];
L92:;
  *PS_R((*PS_R((frame[155] + 48u)) + (frame[158] * 16u))) = frame[157];
  *PS_R((frame[155] + 16u)) = (frame[158] + 1u);
  frame[165] = frame[43];
  frame[164] = (frame[165] + 496u);
  frame[166] = 0u;
  frame[167] = *PS_R((frame[164] + 16u));
  frame[168] = *PS_R((frame[164] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[167]) < ps_s64(0u)) == 0) {
    goto L94;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L94:;
  if (static_cast<uint64_t>(ps_s64(frame[168]) < ps_s64(0u)) == 0) {
    goto L96;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L96:;
  if (static_cast<uint64_t>(ps_s64(frame[167]) > ps_s64(frame[168])) == 0) {
    goto L98;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L98:;
  if (static_cast<uint64_t>(ps_s64(frame[168]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L100;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L100:;
  if (static_cast<uint64_t>(frame[167] == frame[168]) == 0) {
    goto L107;
  }
  if (static_cast<uint64_t>(ps_s64(frame[168]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L103;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L103:;
  if (static_cast<uint64_t>(frame[168] == 0u) == 0) {
    goto L105;
  }
  frame[169] = 1u;
  goto L106;
L105:;
  frame[169] = (frame[168] + frame[168]);
L106:;
  frame[170] = (frame[164] + 48u);
  v1170 = ps_heap_realloc(rt, *PS_R((frame[164] + 48u)), frame[169]);
  frame[171] = v1170;
  *PS_R(frame[170]) = frame[171];
  *PS_R((frame[164] + 32u)) = frame[169];
  frame[172] = 1u;
  *PS_R((frame[164] + 64u)) = frame[172];
L107:;
  *PS_R((*PS_R((frame[164] + 48u)) + (frame[167] * 16u))) = frame[166];
  *PS_R((frame[164] + 16u)) = (frame[167] + 1u);
  frame[174] = frame[43];
  frame[173] = (frame[174] + 576u);
  frame[175] = 0u;
  frame[176] = *PS_R((frame[173] + 16u));
  frame[177] = *PS_R((frame[173] + 32u));
  if (static_cast<uint64_t>(ps_s64(frame[176]) < ps_s64(0u)) == 0) {
    goto L109;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L109:;
  if (static_cast<uint64_t>(ps_s64(frame[177]) < ps_s64(0u)) == 0) {
    goto L111;
  }
  ps_emit("vector reserve expects non-negative capacity\012", 45, 2);
  std::fflush(stdout);
  std::exit(3);
L111:;
  if (static_cast<uint64_t>(ps_s64(frame[176]) > ps_s64(frame[177])) == 0) {
    goto L113;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L113:;
  if (static_cast<uint64_t>(ps_s64(frame[177]) > ps_s64(UINT64_C(0x3fffffff))) == 0) {
    goto L115;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L115:;
  if (static_cast<uint64_t>(frame[176] == frame[177]) == 0) {
    goto L122;
  }
  if (static_cast<uint64_t>(ps_s64(frame[177]) > ps_s64(UINT64_C(0x1fffffff))) == 0) {
    goto L118;
  }
  ps_emit("vector push allocation failed (out of memory)\012", 46, 2);
  std::fflush(stdout);
  std::exit(3);
L118:;
  if (static_cast<uint64_t>(frame[177] == 0u) == 0) {
    goto L120;
  }
  frame[178] = 1u;
  goto L121;
L120:;
  frame[178] = (frame[177] + frame[177]);
L121:;
  frame[179] = (frame[173] + 48u);
  v1273 = ps_heap_realloc(rt, *PS_R((frame[173] + 48u)), frame[178]);
  frame[180] = v1273;
  *PS_R(frame[179]) = frame[180];
  *PS_R((frame[173] + 32u)) = frame[178];
  frame[181] = 1u;
  *PS_R((frame[173] + 64u)) = frame[181];
L122:;
  *PS_R((*PS_R((frame[173] + 48u)) + (frame[176] * 16u))) = frame[175];
  *PS_R((frame[173] + 16u)) = (frame[176] + 1u);
  frame[109] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[109] + 1u))));
  goto L1;
L123:;
  frame[108] = 0u;
  frame[182] = frame[43];
  frame[183] = frame[1];
  frame[184] = frame[182];
  frame[185] = (frame[1] + 640u);
L124:;
  if (static_cast<uint64_t>(frame[183] != frame[185]) == 0) {
    goto L126;
  }
  PS_COPY_FIELDS(frame[183], frame[184], 0u, 0u, 16u, 8u);
  frame[183] = (frame[183] + 128u);
  frame[184] = (frame[184] + 128u);
  goto L124;
L126:;
  *PS_R(frame[183]) = *PS_R(frame[184]);
  v1417 = frame[1];
  if (frame[108] == 0) {
    v1700 = v1417;
    goto L159;
  }
  v1419 = v1417;
  frame[108] = 0u;
  frame[186] = (frame[43] + 576u);
  if (*PS_R((frame[186] + 64u)) == 0) {
    v1455 = v1419;
    goto L131;
  }
  v1430 = v1419;
  frame[187] = *PS_R((frame[186] + 48u));
  if (static_cast<uint64_t>(frame[187] != 0u) == 0) {
    v1442 = v1430;
    goto L130;
  }
  v1439 = v1430;
  ps_heap_free(rt, frame[187]);
  v1442 = v1439;
L130:;
  *PS_R((frame[186] + 64u)) = 0u;
  *PS_R((frame[186] + 48u)) = 0u;
  v1455 = v1442;
L131:;
  frame[188] = (frame[43] + 496u);
  if (*PS_R((frame[188] + 64u)) == 0) {
    v1490 = v1455;
    goto L135;
  }
  v1465 = v1455;
  frame[189] = *PS_R((frame[188] + 48u));
  if (static_cast<uint64_t>(frame[189] != 0u) == 0) {
    v1477 = v1465;
    goto L134;
  }
  v1474 = v1465;
  ps_heap_free(rt, frame[189]);
  v1477 = v1474;
L134:;
  *PS_R((frame[188] + 64u)) = 0u;
  *PS_R((frame[188] + 48u)) = 0u;
  v1490 = v1477;
L135:;
  frame[190] = (frame[43] + 416u);
  if (*PS_R((frame[190] + 64u)) == 0) {
    v1525 = v1490;
    goto L139;
  }
  v1500 = v1490;
  frame[191] = *PS_R((frame[190] + 48u));
  if (static_cast<uint64_t>(frame[191] != 0u) == 0) {
    v1512 = v1500;
    goto L138;
  }
  v1509 = v1500;
  ps_heap_free(rt, frame[191]);
  v1512 = v1509;
L138:;
  *PS_R((frame[190] + 64u)) = 0u;
  *PS_R((frame[190] + 48u)) = 0u;
  v1525 = v1512;
L139:;
  frame[192] = (frame[43] + 336u);
  if (*PS_R((frame[192] + 64u)) == 0) {
    v1560 = v1525;
    goto L143;
  }
  v1535 = v1525;
  frame[193] = *PS_R((frame[192] + 48u));
  if (static_cast<uint64_t>(frame[193] != 0u) == 0) {
    v1547 = v1535;
    goto L142;
  }
  v1544 = v1535;
  ps_heap_free(rt, frame[193]);
  v1547 = v1544;
L142:;
  *PS_R((frame[192] + 64u)) = 0u;
  *PS_R((frame[192] + 48u)) = 0u;
  v1560 = v1547;
L143:;
  frame[194] = (frame[43] + 256u);
  if (*PS_R((frame[194] + 64u)) == 0) {
    v1595 = v1560;
    goto L147;
  }
  v1570 = v1560;
  frame[195] = *PS_R((frame[194] + 48u));
  if (static_cast<uint64_t>(frame[195] != 0u) == 0) {
    v1582 = v1570;
    goto L146;
  }
  v1579 = v1570;
  ps_heap_free(rt, frame[195]);
  v1582 = v1579;
L146:;
  *PS_R((frame[194] + 64u)) = 0u;
  *PS_R((frame[194] + 48u)) = 0u;
  v1595 = v1582;
L147:;
  frame[196] = (frame[43] + 176u);
  if (*PS_R((frame[196] + 64u)) == 0) {
    v1630 = v1595;
    goto L151;
  }
  v1605 = v1595;
  frame[197] = *PS_R((frame[196] + 48u));
  if (static_cast<uint64_t>(frame[197] != 0u) == 0) {
    v1617 = v1605;
    goto L150;
  }
  v1614 = v1605;
  ps_heap_free(rt, frame[197]);
  v1617 = v1614;
L150:;
  *PS_R((frame[196] + 64u)) = 0u;
  *PS_R((frame[196] + 48u)) = 0u;
  v1630 = v1617;
L151:;
  frame[198] = (frame[43] + 96u);
  if (*PS_R((frame[198] + 64u)) == 0) {
    v1665 = v1630;
    goto L155;
  }
  v1640 = v1630;
  frame[199] = *PS_R((frame[198] + 48u));
  if (static_cast<uint64_t>(frame[199] != 0u) == 0) {
    v1652 = v1640;
    goto L154;
  }
  v1649 = v1640;
  ps_heap_free(rt, frame[199]);
  v1652 = v1649;
L154:;
  *PS_R((frame[198] + 64u)) = 0u;
  *PS_R((frame[198] + 48u)) = 0u;
  v1665 = v1652;
L155:;
  frame[200] = (frame[43] + 16u);
  if (*PS_R((frame[200] + 64u)) == 0) {
    v1700 = v1665;
    goto L159;
  }
  v1675 = v1665;
  frame[201] = *PS_R((frame[200] + 48u));
  if (static_cast<uint64_t>(frame[201] != 0u) == 0) {
    v1687 = v1675;
    goto L158;
  }
  v1684 = v1675;
  ps_heap_free(rt, frame[201]);
  v1687 = v1684;
L158:;
  *PS_R((frame[200] + 64u)) = 0u;
  *PS_R((frame[200] + 48u)) = 0u;
  v1700 = v1687;
L159:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return v1700;
  ps_fault("missing return in IR function /std/http/server/make_connections");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f120(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[55] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v27, v35, v45, v57, v70, v83, v103;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 55;
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = *PS_R((frame[0] + 16u));
  frame[9] = 0u;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 16u))) < ps_s64(0u)) == 0) {
    goto L2;
  }
  v27 = 1u;
  goto L3;
L2:;
  v27 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) < ps_s64(0u));
L3:;
  if (static_cast<uint64_t>(v27 != 0u) == 0) {
    goto L5;
  }
  v45 = 1u;
  goto L6;
L5:;
  v35 = *PS_R((frame[0] + 16u));
  v45 = static_cast<uint64_t>(ps_s64(v35) > ps_s64(*PS_R((frame[0] + 32u))));
L6:;
  if (static_cast<uint64_t>(v45 != 0u) != 0) {
    goto L9;
  }
  v57 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v57 == 0) {
    goto L10;
  }
L9:;
  frame[22] = 0u;
  ps_f47(rt, frame[22]);
L10:;
  if (static_cast<uint64_t>(ps_s64(frame[9]) < ps_s64(0u)) == 0) {
    goto L12;
  }
  v70 = 1u;
  goto L13;
L12:;
  v70 = static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(frame[9]));
L13:;
  if (static_cast<uint64_t>(v70 != 0u) != 0) {
    goto L16;
  }
  v83 = static_cast<uint64_t>(ps_s64(frame[2]) > ps_s64(*PS_R((frame[0] + 16u))));
  if (v83 == 0) {
    goto L17;
  }
L16:;
  ps_f47(rt, frame[9]);
L17:;
  frame[34] = *PS_R((frame[0] + 48u));
  frame[38] = (frame[34] + frame[9]);
  frame[39] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[2] - frame[9]))));
  frame[54] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[1])));
  v103 = frame[38];
  {
    const uint64_t h0 = v103, h1 = frame[39], h2 = frame[54];
  ::net_poll(ps_host_bytes(rt, h0, h1), h1, static_cast<int32_t>(h2));
  }
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/wait_ready");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f121(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) {
  uint64_t frame[1049] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 1049, (address))
#define PS_FRAME_ARGS frame, psBase, 1049
  uint64_t v151, v244, v253, v264, v277, v297, v311, v341, v350, v361, v374, v393, v505, v514, v525, v538;
  uint64_t v558, v572, v602, v611, v622, v635, v654, v766, v775, v786, v799, v819, v833, v863, v872, v883;
  uint64_t v896, v915, v1027, v1036, v1047, v1060, v1080, v1094, v1124, v1133, v1144, v1157, v1176, v1288, v1297, v1308;
  uint64_t v1321, v1341, v1355, v1385, v1394, v1405, v1418, v1437, v1554, v1563, v1574, v1587, v1607, v1621, v1651, v1660;
  uint64_t v1671, v1684, v1703, v1825, v1833, v1843, v1855, v1867, v1879, v2047, v2057, v2058, v2068, v2069, v2075, v2081;
  uint64_t v2091, v2092, v2102, v2103, v2109, v2114, v2212, v2221, v2232, v2245, v2265, v2279, v2309, v2318, v2329, v2342;
  uint64_t v2361, v2429, v2512, v2521, v2532, v2545, v2565, v2579, v2609, v2618, v2629, v2642, v2661, v2686, v2735, v2743;
  uint64_t v2753, v2765, v2777, v2789, v2990, v3012, v3056, v3059, v3071, v3344, v3484, v3619, v3745, v4105, v4139, v4252;
  uint64_t v4257, v4262, v4296, v4328, v4339, v4489, v4498, v4509, v4522, v4542, v4556, v4586, v4595, v4606, v4619, v4638;
  uint64_t v4784, v4793, v4804, v4817, v4837, v4851, v4881, v4890, v4901, v4914, v4933, v5045, v5054, v5065, v5078, v5098;
  uint64_t v5112, v5142, v5151, v5162, v5175, v5194, v5219, v5271;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1049;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 1049, frame};
  frame[5] = a5;
  frame[4] = a4;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[6] = frame[4];
  frame[7] = *PS_R((frame[6] + 48u));
  frame[8] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[3] * frame[7]))));
  frame[11] = frame[1];
  frame[10] = (frame[11] + 16u);
  frame[12] = frame[3];
  frame[13] = *PS_R((frame[10] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[12]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L2:;
  if (static_cast<uint64_t>(ps_s64(frame[12]) >= ps_s64(frame[13])) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  frame[14] = *PS_R((frame[10] + 48u));
  frame[15] = *PS_R((frame[14] + (frame[12] * 16u)));
  frame[16] = frame[4];
  frame[17] = frame[15];
  frame[21] = frame[1];
  frame[20] = (frame[21] + 416u);
  frame[22] = frame[3];
  frame[23] = *PS_R((frame[20] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[22]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  if (static_cast<uint64_t>(ps_s64(frame[22]) >= ps_s64(frame[23])) == 0) {
    goto L8;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L8:;
  frame[24] = *PS_R((frame[20] + 48u));
  frame[18] = *PS_R((frame[24] + (frame[22] * 16u)));
  frame[28] = frame[1];
  frame[27] = (frame[28] + 496u);
  frame[29] = frame[3];
  frame[30] = *PS_R((frame[27] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[29]) < ps_s64(0u)) == 0) {
    goto L10;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L10:;
  if (static_cast<uint64_t>(ps_s64(frame[29]) >= ps_s64(frame[30])) == 0) {
    goto L12;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L12:;
  frame[31] = *PS_R((frame[27] + 48u));
  frame[25] = *PS_R((frame[31] + (frame[29] * 16u)));
  frame[35] = frame[1];
  frame[34] = (frame[35] + 576u);
  frame[36] = frame[3];
  frame[37] = *PS_R((frame[34] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[36]) < ps_s64(0u)) == 0) {
    goto L14;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L14:;
  if (static_cast<uint64_t>(ps_s64(frame[36]) >= ps_s64(frame[37])) == 0) {
    goto L16;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L16:;
  frame[38] = *PS_R((frame[34] + 48u));
  frame[32] = *PS_R((frame[38] + (frame[36] * 16u)));
  v151 = ps_f128(rt, frame[16], frame[17], frame[18], frame[25], frame[32], PS_L(40));
  frame[42] = v151;
  frame[43] = frame[42];
  frame[44] = frame[43];
  if (static_cast<uint64_t>(*PS_R((frame[44] + 32u)) == 2u) == 0) {
    goto L158;
  }
  frame[47] = 4u;
  frame[46] = PS_L(48);
  frame[53] = frame[1];
  frame[52] = (frame[53] + 16u);
  frame[54] = PS_L(48);
  PS_COPY_FIELDS(frame[54], frame[52], 0u, 0u, 16u, 5u);
  frame[55] = frame[3];
  frame[56] = 0u;
  frame[57] = frame[46];
  frame[58] = frame[55];
  frame[59] = frame[57];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[59] + 16u))) < ps_s64(0u)) == 0) {
    goto L19;
  }
  v244 = 1u;
  goto L20;
L19:;
  v244 = static_cast<uint64_t>(ps_s64(*PS_R((frame[59] + 32u))) < ps_s64(0u));
L20:;
  if (static_cast<uint64_t>(v244 != 0u) == 0) {
    goto L22;
  }
  v264 = 1u;
  goto L23;
L22:;
  v253 = *PS_R((frame[59] + 16u));
  v264 = static_cast<uint64_t>(ps_s64(v253) > ps_s64(*PS_R((frame[59] + 32u))));
L23:;
  if (static_cast<uint64_t>(v264 != 0u) != 0) {
    goto L26;
  }
  v277 = static_cast<uint64_t>(ps_s64(*PS_R((frame[59] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v277 == 0) {
    goto L27;
  }
L26:;
  frame[60] = 0u;
  ps_f47(rt, frame[60]);
L27:;
  if (static_cast<uint64_t>(ps_s64(frame[58]) < ps_s64(0u)) == 0) {
    goto L29;
  }
  v297 = 1u;
  goto L30;
L29:;
  v297 = static_cast<uint64_t>(ps_s64(frame[58]) >= ps_s64(*PS_R((frame[57] + 16u))));
L30:;
  if (static_cast<uint64_t>(v297 != 0u) != 0) {
    goto L33;
  }
  v311 = static_cast<uint64_t>(ps_s64(frame[58]) >= ps_s64(*PS_R((frame[57] + 32u))));
  if (v311 == 0) {
    goto L34;
  }
L33:;
  frame[61] = frame[58];
  ps_f47(rt, frame[61]);
L34:;
  frame[62] = frame[46];
  frame[63] = frame[55];
  frame[64] = 0u;
  frame[65] = frame[62];
  frame[66] = frame[63];
  frame[67] = 0u;
  frame[68] = frame[65];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[68] + 16u))) < ps_s64(0u)) == 0) {
    goto L36;
  }
  v341 = 1u;
  goto L37;
L36:;
  v341 = static_cast<uint64_t>(ps_s64(*PS_R((frame[68] + 32u))) < ps_s64(0u));
L37:;
  if (static_cast<uint64_t>(v341 != 0u) == 0) {
    goto L39;
  }
  v361 = 1u;
  goto L40;
L39:;
  v350 = *PS_R((frame[68] + 16u));
  v361 = static_cast<uint64_t>(ps_s64(v350) > ps_s64(*PS_R((frame[68] + 32u))));
L40:;
  if (static_cast<uint64_t>(v361 != 0u) != 0) {
    goto L43;
  }
  v374 = static_cast<uint64_t>(ps_s64(*PS_R((frame[68] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v374 == 0) {
    goto L44;
  }
L43:;
  frame[69] = 0u;
  ps_f47(rt, frame[69]);
L44:;
  if (static_cast<uint64_t>(ps_s64(frame[66]) < ps_s64(0u)) != 0) {
    goto L47;
  }
  v393 = static_cast<uint64_t>(ps_s64(frame[66]) >= ps_s64(*PS_R((frame[65] + 32u))));
  if (v393 == 0) {
    goto L48;
  }
L47:;
  frame[70] = frame[66];
  ps_f47(rt, frame[70]);
L48:;
  frame[72] = frame[65];
  frame[71] = *PS_R((frame[72] + 48u));
  frame[73] = frame[66];
  frame[74] = 0u;
  frame[74] = (frame[71] + (frame[73] * 16u));
  frame[67] = frame[74];
  frame[75] = frame[67];
  frame[76] = frame[75];
  frame[64] = frame[76];
  frame[56] = frame[64];
  frame[45] = frame[56];
  frame[77] = UINT64_C(0xffffffffffffffff);
  *PS_R(frame[45]) = frame[77];
  frame[80] = 4u;
  frame[79] = PS_L(81);
  frame[86] = frame[1];
  frame[85] = (frame[86] + 96u);
  frame[87] = PS_L(81);
  PS_COPY_FIELDS(frame[87], frame[85], 0u, 0u, 16u, 5u);
  frame[88] = frame[3];
  frame[89] = 0u;
  frame[90] = frame[79];
  frame[91] = frame[88];
  frame[92] = frame[90];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[92] + 16u))) < ps_s64(0u)) == 0) {
    goto L54;
  }
  v505 = 1u;
  goto L55;
L54:;
  v505 = static_cast<uint64_t>(ps_s64(*PS_R((frame[92] + 32u))) < ps_s64(0u));
L55:;
  if (static_cast<uint64_t>(v505 != 0u) == 0) {
    goto L57;
  }
  v525 = 1u;
  goto L58;
L57:;
  v514 = *PS_R((frame[92] + 16u));
  v525 = static_cast<uint64_t>(ps_s64(v514) > ps_s64(*PS_R((frame[92] + 32u))));
L58:;
  if (static_cast<uint64_t>(v525 != 0u) != 0) {
    goto L61;
  }
  v538 = static_cast<uint64_t>(ps_s64(*PS_R((frame[92] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v538 == 0) {
    goto L62;
  }
L61:;
  frame[93] = 0u;
  ps_f47(rt, frame[93]);
L62:;
  if (static_cast<uint64_t>(ps_s64(frame[91]) < ps_s64(0u)) == 0) {
    goto L64;
  }
  v558 = 1u;
  goto L65;
L64:;
  v558 = static_cast<uint64_t>(ps_s64(frame[91]) >= ps_s64(*PS_R((frame[90] + 16u))));
L65:;
  if (static_cast<uint64_t>(v558 != 0u) != 0) {
    goto L68;
  }
  v572 = static_cast<uint64_t>(ps_s64(frame[91]) >= ps_s64(*PS_R((frame[90] + 32u))));
  if (v572 == 0) {
    goto L69;
  }
L68:;
  frame[94] = frame[91];
  ps_f47(rt, frame[94]);
L69:;
  frame[95] = frame[79];
  frame[96] = frame[88];
  frame[97] = 0u;
  frame[98] = frame[95];
  frame[99] = frame[96];
  frame[100] = 0u;
  frame[101] = frame[98];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[101] + 16u))) < ps_s64(0u)) == 0) {
    goto L71;
  }
  v602 = 1u;
  goto L72;
L71:;
  v602 = static_cast<uint64_t>(ps_s64(*PS_R((frame[101] + 32u))) < ps_s64(0u));
L72:;
  if (static_cast<uint64_t>(v602 != 0u) == 0) {
    goto L74;
  }
  v622 = 1u;
  goto L75;
L74:;
  v611 = *PS_R((frame[101] + 16u));
  v622 = static_cast<uint64_t>(ps_s64(v611) > ps_s64(*PS_R((frame[101] + 32u))));
L75:;
  if (static_cast<uint64_t>(v622 != 0u) != 0) {
    goto L78;
  }
  v635 = static_cast<uint64_t>(ps_s64(*PS_R((frame[101] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v635 == 0) {
    goto L79;
  }
L78:;
  frame[102] = 0u;
  ps_f47(rt, frame[102]);
L79:;
  if (static_cast<uint64_t>(ps_s64(frame[99]) < ps_s64(0u)) != 0) {
    goto L82;
  }
  v654 = static_cast<uint64_t>(ps_s64(frame[99]) >= ps_s64(*PS_R((frame[98] + 32u))));
  if (v654 == 0) {
    goto L83;
  }
L82:;
  frame[103] = frame[99];
  ps_f47(rt, frame[103]);
L83:;
  frame[105] = frame[98];
  frame[104] = *PS_R((frame[105] + 48u));
  frame[106] = frame[99];
  frame[107] = 0u;
  frame[107] = (frame[104] + (frame[106] * 16u));
  frame[100] = frame[107];
  frame[108] = frame[100];
  frame[109] = frame[108];
  frame[97] = frame[109];
  frame[89] = frame[97];
  frame[78] = frame[89];
  frame[110] = 0u;
  *PS_R(frame[78]) = frame[110];
  frame[113] = 4u;
  frame[112] = PS_L(114);
  frame[119] = frame[1];
  frame[118] = (frame[119] + 416u);
  frame[120] = PS_L(114);
  PS_COPY_FIELDS(frame[120], frame[118], 0u, 0u, 16u, 5u);
  frame[121] = frame[3];
  frame[122] = 0u;
  frame[123] = frame[112];
  frame[124] = frame[121];
  frame[125] = frame[123];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[125] + 16u))) < ps_s64(0u)) == 0) {
    goto L89;
  }
  v766 = 1u;
  goto L90;
L89:;
  v766 = static_cast<uint64_t>(ps_s64(*PS_R((frame[125] + 32u))) < ps_s64(0u));
L90:;
  if (static_cast<uint64_t>(v766 != 0u) == 0) {
    goto L92;
  }
  v786 = 1u;
  goto L93;
L92:;
  v775 = *PS_R((frame[125] + 16u));
  v786 = static_cast<uint64_t>(ps_s64(v775) > ps_s64(*PS_R((frame[125] + 32u))));
L93:;
  if (static_cast<uint64_t>(v786 != 0u) != 0) {
    goto L96;
  }
  v799 = static_cast<uint64_t>(ps_s64(*PS_R((frame[125] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v799 == 0) {
    goto L97;
  }
L96:;
  frame[126] = 0u;
  ps_f47(rt, frame[126]);
L97:;
  if (static_cast<uint64_t>(ps_s64(frame[124]) < ps_s64(0u)) == 0) {
    goto L99;
  }
  v819 = 1u;
  goto L100;
L99:;
  v819 = static_cast<uint64_t>(ps_s64(frame[124]) >= ps_s64(*PS_R((frame[123] + 16u))));
L100:;
  if (static_cast<uint64_t>(v819 != 0u) != 0) {
    goto L103;
  }
  v833 = static_cast<uint64_t>(ps_s64(frame[124]) >= ps_s64(*PS_R((frame[123] + 32u))));
  if (v833 == 0) {
    goto L104;
  }
L103:;
  frame[127] = frame[124];
  ps_f47(rt, frame[127]);
L104:;
  frame[128] = frame[112];
  frame[129] = frame[121];
  frame[130] = 0u;
  frame[131] = frame[128];
  frame[132] = frame[129];
  frame[133] = 0u;
  frame[134] = frame[131];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[134] + 16u))) < ps_s64(0u)) == 0) {
    goto L106;
  }
  v863 = 1u;
  goto L107;
L106:;
  v863 = static_cast<uint64_t>(ps_s64(*PS_R((frame[134] + 32u))) < ps_s64(0u));
L107:;
  if (static_cast<uint64_t>(v863 != 0u) == 0) {
    goto L109;
  }
  v883 = 1u;
  goto L110;
L109:;
  v872 = *PS_R((frame[134] + 16u));
  v883 = static_cast<uint64_t>(ps_s64(v872) > ps_s64(*PS_R((frame[134] + 32u))));
L110:;
  if (static_cast<uint64_t>(v883 != 0u) != 0) {
    goto L113;
  }
  v896 = static_cast<uint64_t>(ps_s64(*PS_R((frame[134] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v896 == 0) {
    goto L114;
  }
L113:;
  frame[135] = 0u;
  ps_f47(rt, frame[135]);
L114:;
  if (static_cast<uint64_t>(ps_s64(frame[132]) < ps_s64(0u)) != 0) {
    goto L117;
  }
  v915 = static_cast<uint64_t>(ps_s64(frame[132]) >= ps_s64(*PS_R((frame[131] + 32u))));
  if (v915 == 0) {
    goto L118;
  }
L117:;
  frame[136] = frame[132];
  ps_f47(rt, frame[136]);
L118:;
  frame[138] = frame[131];
  frame[137] = *PS_R((frame[138] + 48u));
  frame[139] = frame[132];
  frame[140] = 0u;
  frame[140] = (frame[137] + (frame[139] * 16u));
  frame[133] = frame[140];
  frame[141] = frame[133];
  frame[142] = frame[141];
  frame[130] = frame[142];
  frame[122] = frame[130];
  frame[111] = frame[122];
  frame[143] = 0u;
  *PS_R(frame[111]) = frame[143];
  frame[146] = 4u;
  frame[145] = PS_L(147);
  frame[152] = frame[1];
  frame[151] = (frame[152] + 496u);
  frame[153] = PS_L(147);
  PS_COPY_FIELDS(frame[153], frame[151], 0u, 0u, 16u, 5u);
  frame[154] = frame[3];
  frame[155] = 0u;
  frame[156] = frame[145];
  frame[157] = frame[154];
  frame[158] = frame[156];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[158] + 16u))) < ps_s64(0u)) == 0) {
    goto L124;
  }
  v1027 = 1u;
  goto L125;
L124:;
  v1027 = static_cast<uint64_t>(ps_s64(*PS_R((frame[158] + 32u))) < ps_s64(0u));
L125:;
  if (static_cast<uint64_t>(v1027 != 0u) == 0) {
    goto L127;
  }
  v1047 = 1u;
  goto L128;
L127:;
  v1036 = *PS_R((frame[158] + 16u));
  v1047 = static_cast<uint64_t>(ps_s64(v1036) > ps_s64(*PS_R((frame[158] + 32u))));
L128:;
  if (static_cast<uint64_t>(v1047 != 0u) != 0) {
    goto L131;
  }
  v1060 = static_cast<uint64_t>(ps_s64(*PS_R((frame[158] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1060 == 0) {
    goto L132;
  }
L131:;
  frame[159] = 0u;
  ps_f47(rt, frame[159]);
L132:;
  if (static_cast<uint64_t>(ps_s64(frame[157]) < ps_s64(0u)) == 0) {
    goto L134;
  }
  v1080 = 1u;
  goto L135;
L134:;
  v1080 = static_cast<uint64_t>(ps_s64(frame[157]) >= ps_s64(*PS_R((frame[156] + 16u))));
L135:;
  if (static_cast<uint64_t>(v1080 != 0u) != 0) {
    goto L138;
  }
  v1094 = static_cast<uint64_t>(ps_s64(frame[157]) >= ps_s64(*PS_R((frame[156] + 32u))));
  if (v1094 == 0) {
    goto L139;
  }
L138:;
  frame[160] = frame[157];
  ps_f47(rt, frame[160]);
L139:;
  frame[161] = frame[145];
  frame[162] = frame[154];
  frame[163] = 0u;
  frame[164] = frame[161];
  frame[165] = frame[162];
  frame[166] = 0u;
  frame[167] = frame[164];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[167] + 16u))) < ps_s64(0u)) == 0) {
    goto L141;
  }
  v1124 = 1u;
  goto L142;
L141:;
  v1124 = static_cast<uint64_t>(ps_s64(*PS_R((frame[167] + 32u))) < ps_s64(0u));
L142:;
  if (static_cast<uint64_t>(v1124 != 0u) == 0) {
    goto L144;
  }
  v1144 = 1u;
  goto L145;
L144:;
  v1133 = *PS_R((frame[167] + 16u));
  v1144 = static_cast<uint64_t>(ps_s64(v1133) > ps_s64(*PS_R((frame[167] + 32u))));
L145:;
  if (static_cast<uint64_t>(v1144 != 0u) != 0) {
    goto L148;
  }
  v1157 = static_cast<uint64_t>(ps_s64(*PS_R((frame[167] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1157 == 0) {
    goto L149;
  }
L148:;
  frame[168] = 0u;
  ps_f47(rt, frame[168]);
L149:;
  if (static_cast<uint64_t>(ps_s64(frame[165]) < ps_s64(0u)) != 0) {
    goto L152;
  }
  v1176 = static_cast<uint64_t>(ps_s64(frame[165]) >= ps_s64(*PS_R((frame[164] + 32u))));
  if (v1176 == 0) {
    goto L153;
  }
L152:;
  frame[169] = frame[165];
  ps_f47(rt, frame[169]);
L153:;
  frame[171] = frame[164];
  frame[170] = *PS_R((frame[171] + 48u));
  frame[172] = frame[165];
  frame[173] = 0u;
  frame[173] = (frame[170] + (frame[172] * 16u));
  frame[166] = frame[173];
  frame[174] = frame[166];
  frame[175] = frame[174];
  frame[163] = frame[175];
  frame[155] = frame[163];
  frame[144] = frame[155];
  frame[176] = 0u;
  *PS_R(frame[144]) = frame[176];
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L158:;
  frame[179] = 4u;
  frame[178] = PS_L(180);
  frame[185] = frame[1];
  frame[184] = (frame[185] + 416u);
  frame[186] = PS_L(180);
  PS_COPY_FIELDS(frame[186], frame[184], 0u, 0u, 16u, 5u);
  frame[187] = frame[3];
  frame[188] = 0u;
  frame[189] = frame[178];
  frame[190] = frame[187];
  frame[191] = frame[189];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[191] + 16u))) < ps_s64(0u)) == 0) {
    goto L160;
  }
  v1288 = 1u;
  goto L161;
L160:;
  v1288 = static_cast<uint64_t>(ps_s64(*PS_R((frame[191] + 32u))) < ps_s64(0u));
L161:;
  if (static_cast<uint64_t>(v1288 != 0u) == 0) {
    goto L163;
  }
  v1308 = 1u;
  goto L164;
L163:;
  v1297 = *PS_R((frame[191] + 16u));
  v1308 = static_cast<uint64_t>(ps_s64(v1297) > ps_s64(*PS_R((frame[191] + 32u))));
L164:;
  if (static_cast<uint64_t>(v1308 != 0u) != 0) {
    goto L167;
  }
  v1321 = static_cast<uint64_t>(ps_s64(*PS_R((frame[191] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1321 == 0) {
    goto L168;
  }
L167:;
  frame[192] = 0u;
  ps_f47(rt, frame[192]);
L168:;
  if (static_cast<uint64_t>(ps_s64(frame[190]) < ps_s64(0u)) == 0) {
    goto L170;
  }
  v1341 = 1u;
  goto L171;
L170:;
  v1341 = static_cast<uint64_t>(ps_s64(frame[190]) >= ps_s64(*PS_R((frame[189] + 16u))));
L171:;
  if (static_cast<uint64_t>(v1341 != 0u) != 0) {
    goto L174;
  }
  v1355 = static_cast<uint64_t>(ps_s64(frame[190]) >= ps_s64(*PS_R((frame[189] + 32u))));
  if (v1355 == 0) {
    goto L175;
  }
L174:;
  frame[193] = frame[190];
  ps_f47(rt, frame[193]);
L175:;
  frame[194] = frame[178];
  frame[195] = frame[187];
  frame[196] = 0u;
  frame[197] = frame[194];
  frame[198] = frame[195];
  frame[199] = 0u;
  frame[200] = frame[197];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[200] + 16u))) < ps_s64(0u)) == 0) {
    goto L177;
  }
  v1385 = 1u;
  goto L178;
L177:;
  v1385 = static_cast<uint64_t>(ps_s64(*PS_R((frame[200] + 32u))) < ps_s64(0u));
L178:;
  if (static_cast<uint64_t>(v1385 != 0u) == 0) {
    goto L180;
  }
  v1405 = 1u;
  goto L181;
L180:;
  v1394 = *PS_R((frame[200] + 16u));
  v1405 = static_cast<uint64_t>(ps_s64(v1394) > ps_s64(*PS_R((frame[200] + 32u))));
L181:;
  if (static_cast<uint64_t>(v1405 != 0u) != 0) {
    goto L184;
  }
  v1418 = static_cast<uint64_t>(ps_s64(*PS_R((frame[200] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1418 == 0) {
    goto L185;
  }
L184:;
  frame[201] = 0u;
  ps_f47(rt, frame[201]);
L185:;
  if (static_cast<uint64_t>(ps_s64(frame[198]) < ps_s64(0u)) != 0) {
    goto L188;
  }
  v1437 = static_cast<uint64_t>(ps_s64(frame[198]) >= ps_s64(*PS_R((frame[197] + 32u))));
  if (v1437 == 0) {
    goto L189;
  }
L188:;
  frame[202] = frame[198];
  ps_f47(rt, frame[202]);
L189:;
  frame[204] = frame[197];
  frame[203] = *PS_R((frame[204] + 48u));
  frame[205] = frame[198];
  frame[206] = 0u;
  frame[206] = (frame[203] + (frame[205] * 16u));
  frame[199] = frame[206];
  frame[207] = frame[199];
  frame[208] = frame[207];
  frame[196] = frame[208];
  frame[188] = frame[196];
  frame[177] = frame[188];
  frame[210] = frame[43];
  frame[209] = *PS_R((frame[210] + 16u));
  *PS_R(frame[177]) = frame[209];
  frame[213] = 4u;
  frame[212] = PS_L(214);
  frame[219] = frame[1];
  frame[218] = (frame[219] + 496u);
  frame[220] = PS_L(214);
  PS_COPY_FIELDS(frame[220], frame[218], 0u, 0u, 16u, 5u);
  frame[221] = frame[3];
  frame[222] = 0u;
  frame[223] = frame[212];
  frame[224] = frame[221];
  frame[225] = frame[223];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[225] + 16u))) < ps_s64(0u)) == 0) {
    goto L195;
  }
  v1554 = 1u;
  goto L196;
L195:;
  v1554 = static_cast<uint64_t>(ps_s64(*PS_R((frame[225] + 32u))) < ps_s64(0u));
L196:;
  if (static_cast<uint64_t>(v1554 != 0u) == 0) {
    goto L198;
  }
  v1574 = 1u;
  goto L199;
L198:;
  v1563 = *PS_R((frame[225] + 16u));
  v1574 = static_cast<uint64_t>(ps_s64(v1563) > ps_s64(*PS_R((frame[225] + 32u))));
L199:;
  if (static_cast<uint64_t>(v1574 != 0u) != 0) {
    goto L202;
  }
  v1587 = static_cast<uint64_t>(ps_s64(*PS_R((frame[225] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1587 == 0) {
    goto L203;
  }
L202:;
  frame[226] = 0u;
  ps_f47(rt, frame[226]);
L203:;
  if (static_cast<uint64_t>(ps_s64(frame[224]) < ps_s64(0u)) == 0) {
    goto L205;
  }
  v1607 = 1u;
  goto L206;
L205:;
  v1607 = static_cast<uint64_t>(ps_s64(frame[224]) >= ps_s64(*PS_R((frame[223] + 16u))));
L206:;
  if (static_cast<uint64_t>(v1607 != 0u) != 0) {
    goto L209;
  }
  v1621 = static_cast<uint64_t>(ps_s64(frame[224]) >= ps_s64(*PS_R((frame[223] + 32u))));
  if (v1621 == 0) {
    goto L210;
  }
L209:;
  frame[227] = frame[224];
  ps_f47(rt, frame[227]);
L210:;
  frame[228] = frame[212];
  frame[229] = frame[221];
  frame[230] = 0u;
  frame[231] = frame[228];
  frame[232] = frame[229];
  frame[233] = 0u;
  frame[234] = frame[231];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[234] + 16u))) < ps_s64(0u)) == 0) {
    goto L212;
  }
  v1651 = 1u;
  goto L213;
L212:;
  v1651 = static_cast<uint64_t>(ps_s64(*PS_R((frame[234] + 32u))) < ps_s64(0u));
L213:;
  if (static_cast<uint64_t>(v1651 != 0u) == 0) {
    goto L215;
  }
  v1671 = 1u;
  goto L216;
L215:;
  v1660 = *PS_R((frame[234] + 16u));
  v1671 = static_cast<uint64_t>(ps_s64(v1660) > ps_s64(*PS_R((frame[234] + 32u))));
L216:;
  if (static_cast<uint64_t>(v1671 != 0u) != 0) {
    goto L219;
  }
  v1684 = static_cast<uint64_t>(ps_s64(*PS_R((frame[234] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1684 == 0) {
    goto L220;
  }
L219:;
  frame[235] = 0u;
  ps_f47(rt, frame[235]);
L220:;
  if (static_cast<uint64_t>(ps_s64(frame[232]) < ps_s64(0u)) != 0) {
    goto L223;
  }
  v1703 = static_cast<uint64_t>(ps_s64(frame[232]) >= ps_s64(*PS_R((frame[231] + 32u))));
  if (v1703 == 0) {
    goto L224;
  }
L223:;
  frame[236] = frame[232];
  ps_f47(rt, frame[236]);
L224:;
  frame[238] = frame[231];
  frame[237] = *PS_R((frame[238] + 48u));
  frame[239] = frame[232];
  frame[240] = 0u;
  frame[240] = (frame[237] + (frame[239] * 16u));
  frame[233] = frame[240];
  frame[241] = frame[233];
  frame[242] = frame[241];
  frame[230] = frame[242];
  frame[222] = frame[230];
  frame[211] = frame[222];
  frame[244] = frame[43];
  frame[243] = *PS_R((frame[244] + 32u));
  *PS_R(frame[211]) = frame[243];
  frame[245] = frame[43];
  if (static_cast<uint64_t>(*PS_R((frame[245] + 32u)) == 1u) == 0) {
    goto L230;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L230:;
  frame[246] = frame[43];
  frame[247] = *PS_R((frame[246] + 16u));
  frame[248] = 1u;
L231:;
  if (frame[248] == 0) {
    goto L558;
  }
  frame[251] = frame[1];
  frame[250] = (frame[251] + 256u);
  frame[252] = frame[3];
  frame[253] = *PS_R((frame[250] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[252]) < ps_s64(0u)) == 0) {
    goto L234;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L234:;
  if (static_cast<uint64_t>(ps_s64(frame[252]) >= ps_s64(frame[253])) == 0) {
    goto L236;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L236:;
  frame[254] = *PS_R((frame[250] + 48u));
  frame[255] = *PS_R((frame[254] + (frame[252] * 16u)));
  frame[256] = 2u;
  frame[259] = PS_L(257);
  frame[261] = frame[2];
  frame[262] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[8] + frame[255]))));
  frame[263] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[8] + frame[7]))));
  frame[264] = 0u;
  frame[265] = 2u;
  frame[268] = PS_L(266);
  frame[270] = frame[261];
  frame[271] = frame[262];
  frame[272] = frame[263];
  frame[273] = 0u;
  frame[274] = frame[270];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[274] + 16u))) < ps_s64(0u)) == 0) {
    goto L238;
  }
  v1825 = 1u;
  goto L239;
L238:;
  v1825 = static_cast<uint64_t>(ps_s64(*PS_R((frame[274] + 32u))) < ps_s64(0u));
L239:;
  if (static_cast<uint64_t>(v1825 != 0u) == 0) {
    goto L241;
  }
  v1843 = 1u;
  goto L242;
L241:;
  v1833 = *PS_R((frame[274] + 16u));
  v1843 = static_cast<uint64_t>(ps_s64(v1833) > ps_s64(*PS_R((frame[274] + 32u))));
L242:;
  if (static_cast<uint64_t>(v1843 != 0u) != 0) {
    goto L245;
  }
  v1855 = static_cast<uint64_t>(ps_s64(*PS_R((frame[274] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v1855 == 0) {
    goto L246;
  }
L245:;
  frame[275] = 0u;
  ps_f47(rt, frame[275]);
L246:;
  if (static_cast<uint64_t>(ps_s64(frame[271]) < ps_s64(0u)) == 0) {
    goto L248;
  }
  v1867 = 1u;
  goto L249;
L248:;
  v1867 = static_cast<uint64_t>(ps_s64(frame[272]) < ps_s64(frame[271]));
L249:;
  if (static_cast<uint64_t>(v1867 != 0u) != 0) {
    goto L252;
  }
  v1879 = static_cast<uint64_t>(ps_s64(frame[272]) > ps_s64(*PS_R((frame[270] + 16u))));
  if (v1879 == 0) {
    goto L253;
  }
L252:;
  frame[276] = frame[271];
  ps_f47(rt, frame[276]);
L253:;
  frame[277] = 2u;
  frame[280] = PS_L(278);
  frame[283] = frame[270];
  frame[284] = frame[271];
  frame[285] = 0u;
  frame[288] = frame[283];
  frame[287] = *PS_R((frame[288] + 48u));
  frame[289] = 0u;
  frame[289] = frame[287];
  frame[286] = frame[289];
  frame[290] = frame[284];
  frame[291] = 0u;
  frame[291] = (frame[286] + frame[290]);
  frame[285] = frame[291];
  frame[282] = frame[285];
  frame[292] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[272] - frame[271]))));
  frame[293] = 0u;
  frame[294] = 2u;
  frame[297] = PS_L(295);
  frame[299] = 2u;
  frame[300] = frame[282];
  frame[301] = frame[292];
  frame[298] = PS_L(300);
  frame[302] = PS_L(295);
  PS_COPY_FIELDS(frame[302], frame[298], 0u, 0u, 16u, 3u);
  frame[293] = frame[297];
  frame[281] = frame[293];
  frame[303] = PS_L(278);
  PS_COPY_FIELDS(frame[303], frame[281], 0u, 0u, 16u, 3u);
  frame[273] = frame[280];
  frame[269] = frame[273];
  frame[304] = PS_L(266);
  PS_COPY_FIELDS(frame[304], frame[269], 0u, 0u, 16u, 3u);
  frame[264] = frame[268];
  frame[260] = frame[264];
  frame[305] = PS_L(257);
  PS_COPY_FIELDS(frame[305], frame[260], 0u, 0u, 16u, 3u);
  frame[306] = frame[15];
  frame[307] = frame[247];
  frame[308] = frame[259];
  frame[309] = 0u;
  if (static_cast<uint64_t>(ps_s64(frame[307]) > ps_s64(0u)) == 0) {
    goto L264;
  }
  frame[310] = frame[307];
  frame[311] = frame[308];
  frame[312] = 0u;
  frame[313] = 0u;
  v2047 = frame[310];
  frame[314] = frame[311];
  frame[315] = 0u;
  frame[316] = frame[314];
  frame[315] = *PS_R((frame[316] + 16u));
  v2057 = v2047;
  v2058 = frame[315];
  frame[317] = frame[311];
  frame[318] = 0u;
  frame[319] = frame[317];
  frame[318] = *PS_R((frame[319] + 32u));
  v2068 = v2057;
  v2069 = v2058;
  {
    const uint64_t h0 = v2068, h1 = v2069, h2 = frame[318], h3 = frame[312];
    v2075 = static_cast<uint64_t>(::tls_recv(static_cast<int32_t>(h0), ps_host_bytes(rt, h1, h2), h2, static_cast<int32_t>(h3)));
  }
  frame[313] = v2075;
  frame[309] = frame[313];
  goto L268;
L264:;
  frame[320] = frame[306];
  frame[321] = frame[308];
  frame[322] = 0u;
  frame[323] = 0u;
  v2081 = frame[320];
  frame[324] = frame[321];
  frame[325] = 0u;
  frame[326] = frame[324];
  frame[325] = *PS_R((frame[326] + 16u));
  v2091 = v2081;
  v2092 = frame[325];
  frame[327] = frame[321];
  frame[328] = 0u;
  frame[329] = frame[327];
  frame[328] = *PS_R((frame[329] + 32u));
  v2102 = v2091;
  v2103 = v2092;
  {
    const uint64_t h0 = v2102, h1 = v2103, h2 = frame[328], h3 = frame[322];
    v2109 = static_cast<uint64_t>(::net_recv(static_cast<int32_t>(h0), ps_host_bytes(rt, h1, h2), h2, static_cast<int32_t>(h3)));
  }
  frame[323] = v2109;
  frame[309] = frame[323];
L268:;
  frame[330] = frame[309];
  frame[331] = frame[330];
  v2114 = ps_f29(rt, frame[331]);
  if (v2114 == 0) {
    goto L270;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L270:;
  if (static_cast<uint64_t>(ps_s64(frame[330]) <= ps_s64(0u)) == 0) {
    goto L272;
  }
  frame[332] = frame[1];
  frame[333] = frame[3];
  ps_f24(rt, frame[332], frame[333]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L272:;
  frame[334] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[255] + static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(frame[330])))))));
  frame[337] = 4u;
  frame[336] = PS_L(338);
  frame[343] = frame[1];
  frame[342] = (frame[343] + 256u);
  frame[344] = PS_L(338);
  PS_COPY_FIELDS(frame[344], frame[342], 0u, 0u, 16u, 5u);
  frame[345] = frame[3];
  frame[346] = 0u;
  frame[347] = frame[336];
  frame[348] = frame[345];
  frame[349] = frame[347];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[349] + 16u))) < ps_s64(0u)) == 0) {
    goto L274;
  }
  v2212 = 1u;
  goto L275;
L274:;
  v2212 = static_cast<uint64_t>(ps_s64(*PS_R((frame[349] + 32u))) < ps_s64(0u));
L275:;
  if (static_cast<uint64_t>(v2212 != 0u) == 0) {
    goto L277;
  }
  v2232 = 1u;
  goto L278;
L277:;
  v2221 = *PS_R((frame[349] + 16u));
  v2232 = static_cast<uint64_t>(ps_s64(v2221) > ps_s64(*PS_R((frame[349] + 32u))));
L278:;
  if (static_cast<uint64_t>(v2232 != 0u) != 0) {
    goto L281;
  }
  v2245 = static_cast<uint64_t>(ps_s64(*PS_R((frame[349] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v2245 == 0) {
    goto L282;
  }
L281:;
  frame[350] = 0u;
  ps_f47(rt, frame[350]);
L282:;
  if (static_cast<uint64_t>(ps_s64(frame[348]) < ps_s64(0u)) == 0) {
    goto L284;
  }
  v2265 = 1u;
  goto L285;
L284:;
  v2265 = static_cast<uint64_t>(ps_s64(frame[348]) >= ps_s64(*PS_R((frame[347] + 16u))));
L285:;
  if (static_cast<uint64_t>(v2265 != 0u) != 0) {
    goto L288;
  }
  v2279 = static_cast<uint64_t>(ps_s64(frame[348]) >= ps_s64(*PS_R((frame[347] + 32u))));
  if (v2279 == 0) {
    goto L289;
  }
L288:;
  frame[351] = frame[348];
  ps_f47(rt, frame[351]);
L289:;
  frame[352] = frame[336];
  frame[353] = frame[345];
  frame[354] = 0u;
  frame[355] = frame[352];
  frame[356] = frame[353];
  frame[357] = 0u;
  frame[358] = frame[355];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[358] + 16u))) < ps_s64(0u)) == 0) {
    goto L291;
  }
  v2309 = 1u;
  goto L292;
L291:;
  v2309 = static_cast<uint64_t>(ps_s64(*PS_R((frame[358] + 32u))) < ps_s64(0u));
L292:;
  if (static_cast<uint64_t>(v2309 != 0u) == 0) {
    goto L294;
  }
  v2329 = 1u;
  goto L295;
L294:;
  v2318 = *PS_R((frame[358] + 16u));
  v2329 = static_cast<uint64_t>(ps_s64(v2318) > ps_s64(*PS_R((frame[358] + 32u))));
L295:;
  if (static_cast<uint64_t>(v2329 != 0u) != 0) {
    goto L298;
  }
  v2342 = static_cast<uint64_t>(ps_s64(*PS_R((frame[358] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v2342 == 0) {
    goto L299;
  }
L298:;
  frame[359] = 0u;
  ps_f47(rt, frame[359]);
L299:;
  if (static_cast<uint64_t>(ps_s64(frame[356]) < ps_s64(0u)) != 0) {
    goto L302;
  }
  v2361 = static_cast<uint64_t>(ps_s64(frame[356]) >= ps_s64(*PS_R((frame[355] + 32u))));
  if (v2361 == 0) {
    goto L303;
  }
L302:;
  frame[360] = frame[356];
  ps_f47(rt, frame[360]);
L303:;
  frame[362] = frame[355];
  frame[361] = *PS_R((frame[362] + 48u));
  frame[363] = frame[356];
  frame[364] = 0u;
  frame[364] = (frame[361] + (frame[363] * 16u));
  frame[357] = frame[364];
  frame[365] = frame[357];
  frame[366] = frame[365];
  frame[354] = frame[366];
  frame[346] = frame[354];
  frame[335] = frame[346];
  frame[367] = frame[334];
  *PS_R(frame[335]) = frame[367];
  if (static_cast<uint64_t>(frame[255] == 0u) == 0) {
    goto L350;
  }
  frame[370] = frame[1];
  frame[369] = (frame[370] + 336u);
  frame[371] = frame[3];
  frame[372] = *PS_R((frame[369] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[371]) < ps_s64(0u)) == 0) {
    goto L310;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L310:;
  if (static_cast<uint64_t>(ps_s64(frame[371]) >= ps_s64(frame[372])) == 0) {
    goto L312;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L312:;
  frame[373] = *PS_R((frame[369] + 48u));
  v2429 = static_cast<uint64_t>(ps_s64(*PS_R((frame[373] + (frame[371] * 16u)))) > ps_s64(0u));
  if (v2429 == 0) {
    goto L350;
  }
  frame[376] = 4u;
  frame[375] = PS_L(377);
  frame[382] = frame[1];
  frame[381] = (frame[382] + 176u);
  frame[383] = PS_L(377);
  PS_COPY_FIELDS(frame[383], frame[381], 0u, 0u, 16u, 5u);
  frame[384] = frame[3];
  frame[385] = 0u;
  frame[386] = frame[375];
  frame[387] = frame[384];
  frame[388] = frame[386];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[388] + 16u))) < ps_s64(0u)) == 0) {
    goto L316;
  }
  v2512 = 1u;
  goto L317;
L316:;
  v2512 = static_cast<uint64_t>(ps_s64(*PS_R((frame[388] + 32u))) < ps_s64(0u));
L317:;
  if (static_cast<uint64_t>(v2512 != 0u) == 0) {
    goto L319;
  }
  v2532 = 1u;
  goto L320;
L319:;
  v2521 = *PS_R((frame[388] + 16u));
  v2532 = static_cast<uint64_t>(ps_s64(v2521) > ps_s64(*PS_R((frame[388] + 32u))));
L320:;
  if (static_cast<uint64_t>(v2532 != 0u) != 0) {
    goto L323;
  }
  v2545 = static_cast<uint64_t>(ps_s64(*PS_R((frame[388] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v2545 == 0) {
    goto L324;
  }
L323:;
  frame[389] = 0u;
  ps_f47(rt, frame[389]);
L324:;
  if (static_cast<uint64_t>(ps_s64(frame[387]) < ps_s64(0u)) == 0) {
    goto L326;
  }
  v2565 = 1u;
  goto L327;
L326:;
  v2565 = static_cast<uint64_t>(ps_s64(frame[387]) >= ps_s64(*PS_R((frame[386] + 16u))));
L327:;
  if (static_cast<uint64_t>(v2565 != 0u) != 0) {
    goto L330;
  }
  v2579 = static_cast<uint64_t>(ps_s64(frame[387]) >= ps_s64(*PS_R((frame[386] + 32u))));
  if (v2579 == 0) {
    goto L331;
  }
L330:;
  frame[390] = frame[387];
  ps_f47(rt, frame[390]);
L331:;
  frame[391] = frame[375];
  frame[392] = frame[384];
  frame[393] = 0u;
  frame[394] = frame[391];
  frame[395] = frame[392];
  frame[396] = 0u;
  frame[397] = frame[394];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[397] + 16u))) < ps_s64(0u)) == 0) {
    goto L333;
  }
  v2609 = 1u;
  goto L334;
L333:;
  v2609 = static_cast<uint64_t>(ps_s64(*PS_R((frame[397] + 32u))) < ps_s64(0u));
L334:;
  if (static_cast<uint64_t>(v2609 != 0u) == 0) {
    goto L336;
  }
  v2629 = 1u;
  goto L337;
L336:;
  v2618 = *PS_R((frame[397] + 16u));
  v2629 = static_cast<uint64_t>(ps_s64(v2618) > ps_s64(*PS_R((frame[397] + 32u))));
L337:;
  if (static_cast<uint64_t>(v2629 != 0u) != 0) {
    goto L340;
  }
  v2642 = static_cast<uint64_t>(ps_s64(*PS_R((frame[397] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v2642 == 0) {
    goto L341;
  }
L340:;
  frame[398] = 0u;
  ps_f47(rt, frame[398]);
L341:;
  if (static_cast<uint64_t>(ps_s64(frame[395]) < ps_s64(0u)) != 0) {
    goto L344;
  }
  v2661 = static_cast<uint64_t>(ps_s64(frame[395]) >= ps_s64(*PS_R((frame[394] + 32u))));
  if (v2661 == 0) {
    goto L345;
  }
L344:;
  frame[399] = frame[395];
  ps_f47(rt, frame[399]);
L345:;
  frame[401] = frame[394];
  frame[400] = *PS_R((frame[401] + 48u));
  frame[402] = frame[395];
  frame[403] = 0u;
  frame[403] = (frame[400] + (frame[402] * 16u));
  frame[396] = frame[403];
  frame[404] = frame[396];
  frame[405] = frame[404];
  frame[393] = frame[405];
  frame[385] = frame[393];
  frame[374] = frame[385];
  v2686 = ps_f44(rt);
  frame[407] = frame[4];
  frame[406] = (v2686 + *PS_R((frame[407] + 80u)));
  *PS_R(frame[374]) = frame[406];
L350:;
  frame[408] = 26u;
  frame[435] = PS_L(409);
  frame[438] = 2u;
  frame[437] = PS_L(439);
  frame[442] = frame[2];
  frame[443] = frame[8];
  frame[444] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[8] + frame[334]))));
  frame[445] = 0u;
  frame[446] = 2u;
  frame[449] = PS_L(447);
  frame[451] = frame[442];
  frame[452] = frame[443];
  frame[453] = frame[444];
  frame[454] = 0u;
  frame[455] = frame[451];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[455] + 16u))) < ps_s64(0u)) == 0) {
    goto L352;
  }
  v2735 = 1u;
  goto L353;
L352:;
  v2735 = static_cast<uint64_t>(ps_s64(*PS_R((frame[455] + 32u))) < ps_s64(0u));
L353:;
  if (static_cast<uint64_t>(v2735 != 0u) == 0) {
    goto L355;
  }
  v2753 = 1u;
  goto L356;
L355:;
  v2743 = *PS_R((frame[455] + 16u));
  v2753 = static_cast<uint64_t>(ps_s64(v2743) > ps_s64(*PS_R((frame[455] + 32u))));
L356:;
  if (static_cast<uint64_t>(v2753 != 0u) != 0) {
    goto L359;
  }
  v2765 = static_cast<uint64_t>(ps_s64(*PS_R((frame[455] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v2765 == 0) {
    goto L360;
  }
L359:;
  frame[456] = 0u;
  ps_f47(rt, frame[456]);
L360:;
  if (static_cast<uint64_t>(ps_s64(frame[452]) < ps_s64(0u)) == 0) {
    goto L362;
  }
  v2777 = 1u;
  goto L363;
L362:;
  v2777 = static_cast<uint64_t>(ps_s64(frame[453]) < ps_s64(frame[452]));
L363:;
  if (static_cast<uint64_t>(v2777 != 0u) != 0) {
    goto L366;
  }
  v2789 = static_cast<uint64_t>(ps_s64(frame[453]) > ps_s64(*PS_R((frame[451] + 16u))));
  if (v2789 == 0) {
    goto L367;
  }
L366:;
  frame[457] = frame[452];
  ps_f47(rt, frame[457]);
L367:;
  frame[458] = 2u;
  frame[461] = PS_L(459);
  frame[464] = frame[451];
  frame[465] = frame[452];
  frame[466] = 0u;
  frame[469] = frame[464];
  frame[468] = *PS_R((frame[469] + 48u));
  frame[470] = 0u;
  frame[470] = frame[468];
  frame[467] = frame[470];
  frame[471] = frame[465];
  frame[472] = 0u;
  frame[472] = (frame[467] + frame[471]);
  frame[466] = frame[472];
  frame[463] = frame[466];
  frame[473] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[453] - frame[452]))));
  frame[474] = 0u;
  frame[475] = 2u;
  frame[478] = PS_L(476);
  frame[480] = 2u;
  frame[481] = frame[463];
  frame[482] = frame[473];
  frame[479] = PS_L(481);
  frame[483] = PS_L(476);
  PS_COPY_FIELDS(frame[483], frame[479], 0u, 0u, 16u, 3u);
  frame[474] = frame[478];
  frame[462] = frame[474];
  frame[484] = PS_L(459);
  PS_COPY_FIELDS(frame[484], frame[462], 0u, 0u, 16u, 3u);
  frame[454] = frame[461];
  frame[450] = frame[454];
  frame[485] = PS_L(447);
  PS_COPY_FIELDS(frame[485], frame[450], 0u, 0u, 16u, 3u);
  frame[445] = frame[449];
  frame[441] = frame[445];
  frame[486] = PS_L(439);
  PS_COPY_FIELDS(frame[486], frame[441], 0u, 0u, 16u, 3u);
  frame[487] = frame[7];
  frame[488] = 0u;
  frame[489] = frame[437];
  frame[490] = 0u;
  frame[491] = frame[489];
  frame[490] = *PS_R((frame[491] + 32u));
  frame[492] = frame[490];
  frame[493] = UINT64_C(0xffffffffffffffff);
  frame[494] = 26u;
  frame[521] = PS_L(495);
  frame[524] = 2u;
  frame[523] = PS_L(525);
  frame[528] = frame[437];
  frame[529] = PS_L(494);
  frame[530] = 0u;
  frame[531] = frame[529];
  frame[533] = frame[528];
  frame[534] = 0u;
  frame[536] = frame[533];
  frame[537] = 0u;
  frame[538] = frame[536];
  frame[537] = *PS_R((frame[538] + 16u));
  frame[535] = frame[537];
  frame[540] = frame[533];
  frame[541] = 0u;
  frame[542] = frame[540];
  frame[541] = *PS_R((frame[542] + 32u));
  frame[539] = frame[541];
  v2990 = ps_f92(rt, frame[535], frame[539]);
  frame[534] = v2990;
  frame[532] = frame[534];
  *PS_R(frame[531]) = frame[532];
  if (static_cast<uint64_t>(ps_s64(*PS_R(frame[529])) < ps_s64(0u)) == 0) {
    goto L380;
  }
  frame[543] = frame[528];
  frame[544] = 0u;
  frame[545] = frame[543];
  frame[544] = *PS_R((frame[545] + 32u));
  v3012 = frame[544];
  goto L381;
L380:;
  v3012 = *PS_R(frame[529]);
L381:;
  frame[546] = v3012;
  frame[547] = 2u;
  frame[550] = PS_L(548);
  frame[553] = 2u;
  frame[552] = PS_L(554);
  frame[557] = frame[528];
  frame[558] = frame[546];
  frame[559] = 0u;
  frame[560] = 2u;
  frame[563] = PS_L(561);
  frame[565] = frame[557];
  frame[566] = 0u;
  frame[568] = frame[558];
  frame[570] = frame[557];
  frame[569] = *PS_R((frame[570] + 32u));
  frame[571] = 0u;
  if (static_cast<uint64_t>(ps_s64(frame[568]) < ps_s64(0u)) == 0) {
    goto L383;
  }
  frame[571] = 0u;
  goto L386;
L383:;
  if (static_cast<uint64_t>(ps_s64(frame[568]) > ps_s64(frame[569])) == 0) {
    goto L385;
  }
  frame[571] = frame[569];
  goto L386;
L385:;
  frame[571] = frame[568];
L386:;
  frame[567] = frame[571];
  frame[572] = 0u;
  if (static_cast<uint64_t>(ps_s64(frame[566]) < ps_s64(0u)) == 0) {
    goto L388;
  }
  v3056 = 1u;
  goto L389;
L388:;
  v3056 = static_cast<uint64_t>(ps_s64(frame[567]) < ps_s64(frame[566]));
L389:;
  if (static_cast<uint64_t>(v3056 != 0u) != 0) {
    goto L392;
  }
  v3059 = frame[567];
  frame[573] = frame[565];
  v3071 = static_cast<uint64_t>(ps_s64(v3059) > ps_s64(*PS_R((frame[573] + 32u))));
  if (v3071 == 0) {
    goto L393;
  }
L392:;
  frame[574] = frame[566];
  ps_f47(rt, frame[574]);
L393:;
  frame[575] = 2u;
  frame[578] = PS_L(576);
  frame[582] = frame[565];
  frame[581] = *PS_R((frame[582] + 16u));
  frame[583] = frame[566];
  frame[584] = 0u;
  frame[585] = frame[581];
  frame[586] = frame[583];
  frame[587] = 0u;
  frame[587] = (frame[585] + frame[586]);
  frame[584] = frame[587];
  frame[580] = frame[584];
  frame[588] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[567] - frame[566]))));
  frame[589] = 0u;
  frame[590] = 2u;
  frame[593] = PS_L(591);
  frame[595] = 2u;
  frame[596] = frame[580];
  frame[597] = frame[588];
  frame[594] = PS_L(596);
  frame[598] = PS_L(591);
  PS_COPY_FIELDS(frame[598], frame[594], 0u, 0u, 16u, 3u);
  frame[589] = frame[593];
  frame[579] = frame[589];
  frame[599] = PS_L(576);
  PS_COPY_FIELDS(frame[599], frame[579], 0u, 0u, 16u, 3u);
  frame[572] = frame[578];
  frame[564] = frame[572];
  frame[600] = PS_L(561);
  PS_COPY_FIELDS(frame[600], frame[564], 0u, 0u, 16u, 3u);
  frame[559] = frame[563];
  frame[556] = frame[559];
  frame[601] = PS_L(554);
  PS_COPY_FIELDS(frame[601], frame[556], 0u, 0u, 16u, 3u);
  frame[602] = 0u;
  frame[603] = 2u;
  frame[606] = PS_L(604);
  frame[608] = 2u;
  frame[611] = frame[552];
  frame[612] = 0u;
  frame[613] = frame[611];
  frame[612] = *PS_R((frame[613] + 16u));
  frame[609] = frame[612];
  frame[614] = frame[552];
  frame[615] = 0u;
  frame[616] = frame[614];
  frame[615] = *PS_R((frame[616] + 32u));
  frame[610] = frame[615];
  frame[607] = PS_L(609);
  frame[617] = PS_L(604);
  PS_COPY_FIELDS(frame[617], frame[607], 0u, 0u, 16u, 3u);
  frame[602] = frame[606];
  frame[551] = frame[602];
  frame[618] = PS_L(548);
  PS_COPY_FIELDS(frame[618], frame[551], 0u, 0u, 16u, 3u);
  frame[530] = frame[550];
  frame[527] = frame[530];
  frame[619] = PS_L(525);
  PS_COPY_FIELDS(frame[619], frame[527], 0u, 0u, 16u, 3u);
  frame[620] = frame[487];
  v3344 = ps_f129(rt, frame[523], frame[620], PS_L(622));
  frame[648] = v3344;
  frame[522] = frame[648];
  frame[649] = PS_L(495);
  frame[650] = frame[649];
  frame[651] = frame[522];
  frame[652] = (frame[649] + 384u);
L403:;
  if (static_cast<uint64_t>(frame[650] != frame[652]) == 0) {
    goto L405;
  }
  PS_COPY_FIELDS(frame[650], frame[651], 0u, 0u, 16u, 8u);
  frame[650] = (frame[650] + 128u);
  frame[651] = (frame[651] + 128u);
  goto L403;
L405:;
  PS_COPY_FIELDS(frame[650], frame[651], 0u, 0u, 16u, 3u);
  if (static_cast<uint64_t>(ps_s64(frame[493]) < ps_s64(0u)) != 0) {
    goto L409;
  }
  frame[653] = frame[521];
  frame[654] = 0u;
  frame[655] = frame[653];
  frame[654] = static_cast<uint64_t>(*PS_R((frame[655] + 400u)) == 1u);
  v3484 = static_cast<uint64_t>(frame[654] == 0u);
  if (v3484 == 0) {
    goto L413;
  }
L409:;
  frame[656] = 26u;
  frame[683] = PS_L(657);
  frame[684] = frame[521];
  frame[685] = PS_L(657);
  frame[686] = frame[685];
  frame[687] = frame[684];
  frame[688] = (frame[685] + 384u);
L410:;
  if (static_cast<uint64_t>(frame[686] != frame[688]) == 0) {
    goto L412;
  }
  PS_COPY_FIELDS(frame[686], frame[687], 0u, 0u, 16u, 8u);
  frame[686] = (frame[686] + 128u);
  frame[687] = (frame[687] + 128u);
  goto L410;
L412:;
  PS_COPY_FIELDS(frame[686], frame[687], 0u, 0u, 16u, 3u);
  frame[488] = frame[683];
  goto L422;
L413:;
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[492] - frame[493]))))) < ps_s64(4u)) == 0) {
    goto L418;
  }
  frame[689] = 26u;
  frame[716] = PS_L(690);
  frame[718] = 1u;
  v3619 = ps_f18(rt, frame[718], PS_L(720));
  frame[746] = v3619;
  frame[717] = frame[746];
  frame[747] = PS_L(690);
  frame[748] = frame[747];
  frame[749] = frame[717];
  frame[750] = (frame[747] + 384u);
L415:;
  if (static_cast<uint64_t>(frame[748] != frame[750]) == 0) {
    goto L417;
  }
  PS_COPY_FIELDS(frame[748], frame[749], 0u, 0u, 16u, 8u);
  frame[748] = (frame[748] + 128u);
  frame[749] = (frame[749] + 128u);
  goto L415;
L417:;
  PS_COPY_FIELDS(frame[748], frame[749], 0u, 0u, 16u, 3u);
  frame[488] = frame[716];
  goto L422;
L418:;
  frame[751] = 26u;
  frame[778] = PS_L(752);
  frame[780] = 400u;
  v3745 = ps_f18(rt, frame[780], PS_L(782));
  frame[808] = v3745;
  frame[779] = frame[808];
  frame[809] = PS_L(752);
  frame[810] = frame[809];
  frame[811] = frame[779];
  frame[812] = (frame[809] + 384u);
L419:;
  if (static_cast<uint64_t>(frame[810] != frame[812]) == 0) {
    goto L421;
  }
  PS_COPY_FIELDS(frame[810], frame[811], 0u, 0u, 16u, 8u);
  frame[810] = (frame[810] + 128u);
  frame[811] = (frame[811] + 128u);
  goto L419;
L421:;
  PS_COPY_FIELDS(frame[810], frame[811], 0u, 0u, 16u, 3u);
  frame[488] = frame[778];
L422:;
  frame[436] = frame[488];
  frame[813] = PS_L(409);
  frame[814] = frame[813];
  frame[815] = frame[436];
  frame[816] = (frame[813] + 384u);
L423:;
  if (static_cast<uint64_t>(frame[814] != frame[816]) == 0) {
    goto L425;
  }
  PS_COPY_FIELDS(frame[814], frame[815], 0u, 0u, 16u, 8u);
  frame[814] = (frame[814] + 128u);
  frame[815] = (frame[815] + 128u);
  goto L423;
L425:;
  PS_COPY_FIELDS(frame[814], frame[815], 0u, 0u, 16u, 3u);
  frame[817] = frame[435];
  frame[818] = 0u;
  frame[819] = frame[817];
  frame[818] = *PS_R((frame[819] + 400u));
  frame[820] = frame[818];
  if (static_cast<uint64_t>(frame[820] == 0u) == 0) {
    goto L553;
  }
  frame[823] = frame[1];
  frame[822] = (frame[823] + 576u);
  frame[824] = frame[3];
  frame[825] = *PS_R((frame[822] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[824]) < ps_s64(0u)) == 0) {
    goto L429;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L429:;
  if (static_cast<uint64_t>(ps_s64(frame[824]) >= ps_s64(frame[825])) == 0) {
    goto L431;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L431:;
  frame[826] = *PS_R((frame[822] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[826] + (frame[824] * 16u))) != 0u) == 0) {
    goto L433;
  }
  frame[827] = 4u;
  frame[832] = PS_L(828);
  frame[834] = frame[435];
  frame[836] = frame[4];
  frame[835] = *PS_R((frame[836] + 288u));
  frame[838] = 2u;
  frame[837] = PS_L(839);
  frame[843] = 4u;
  frame[842] = PS_L(844);
  frame[849] = frame[4];
  frame[848] = (frame[849] + 336u);
  frame[850] = PS_L(844);
  PS_COPY_FIELDS(frame[850], frame[848], 0u, 0u, 16u, 5u);
  v4105 = ps_f61(rt, frame[842], PS_L(852));
  frame[854] = v4105;
  frame[841] = frame[854];
  frame[855] = PS_L(839);
  PS_COPY_FIELDS(frame[855], frame[841], 0u, 0u, 16u, 3u);
  v4139 = ps_f130(rt, frame[834], frame[835], frame[837], PS_L(857));
  frame[861] = v4139;
  frame[833] = frame[861];
  frame[862] = PS_L(828);
  PS_COPY_FIELDS(frame[862], frame[833], 0u, 0u, 16u, 5u);
  frame[863] = 1u;
  frame[864] = frame[15];
  frame[865] = 0u;
  frame[866] = frame[832];
  frame[868] = frame[4];
  frame[867] = *PS_R((frame[868] + 96u));
  ps_f32(rt, frame[864], frame[865], frame[866], frame[867]);
  frame[869] = frame[1];
  frame[870] = frame[3];
  ps_f24(rt, frame[869], frame[870]);
  if (frame[863] == 0) {
    goto L563;
  }
  frame[863] = 0u;
  frame[1048] = frame[832];
  ps_f93(rt, frame[1048]);
  goto L563;
L433:;
  frame[872] = frame[435];
  frame[873] = frame[4];
  frame[877] = frame[1];
  frame[876] = (frame[877] + 336u);
  frame[878] = frame[3];
  frame[879] = *PS_R((frame[876] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[878]) < ps_s64(0u)) == 0) {
    goto L435;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L435:;
  if (static_cast<uint64_t>(ps_s64(frame[878]) >= ps_s64(frame[879])) == 0) {
    goto L437;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L437:;
  frame[880] = *PS_R((frame[876] + 48u));
  frame[874] = *PS_R((frame[880] + (frame[878] * 16u)));
  frame[881] = frame[334];
  v4252 = ps_f131(rt, frame[872], frame[873], frame[874], frame[881]);
  if (static_cast<uint64_t>(v4252 != 0u) == 0) {
    goto L439;
  }
  frame[882] = frame[247];
  v4257 = ps_f22(rt, frame[882]);
  v4262 = static_cast<uint64_t>(v4257 == 0u);
  goto L440;
L439:;
  v4262 = 0u;
L440:;
  frame[883] = v4262;
  frame[884] = frame[5];
  ps_f132(rt, frame[884]);
  frame[885] = frame[0];
  frame[886] = frame[435];
  frame[887] = frame[5];
  ps_f133(rt, frame[885], frame[886], frame[887]);
  frame[888] = frame[5];
  frame[889] = frame[4];
  ps_f134(rt, frame[888], frame[889]);
  frame[890] = 4u;
  frame[895] = PS_L(891);
  frame[897] = frame[5];
  frame[898] = frame[883];
  frame[901] = frame[435];
  frame[900] = (frame[901] + 16u);
  frame[902] = 63u;
  frame[903] = 0u;
  frame[904] = frame[900];
  frame[906] = 2u;
  frame[905] = PS_L(907);
  frame[910] = frame[902];
  v4296 = ps_f88(rt, frame[910], PS_L(912));
  frame[914] = v4296;
  frame[909] = frame[914];
  frame[915] = PS_L(907);
  PS_COPY_FIELDS(frame[915], frame[909], 0u, 0u, 16u, 3u);
  v4328 = ps_f73(rt, frame[904], frame[905]);
  frame[903] = v4328;
  frame[899] = static_cast<uint64_t>(frame[903] == 0u);
  v4339 = ps_f12(rt, frame[897], frame[898], frame[899], PS_L(917));
  frame[921] = v4339;
  frame[896] = frame[921];
  frame[922] = PS_L(891);
  PS_COPY_FIELDS(frame[922], frame[896], 0u, 0u, 16u, 5u);
  frame[923] = 1u;
  frame[924] = frame[15];
  frame[925] = frame[247];
  frame[926] = frame[895];
  frame[928] = frame[4];
  frame[927] = *PS_R((frame[928] + 96u));
  ps_f32(rt, frame[924], frame[925], frame[926], frame[927]);
  if (frame[883] == 0) {
    goto L552;
  }
  frame[931] = 4u;
  frame[930] = PS_L(932);
  frame[937] = frame[1];
  frame[936] = (frame[937] + 336u);
  frame[938] = PS_L(932);
  PS_COPY_FIELDS(frame[938], frame[936], 0u, 0u, 16u, 5u);
  frame[939] = frame[3];
  frame[940] = 0u;
  frame[941] = frame[930];
  frame[942] = frame[939];
  frame[943] = frame[941];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[943] + 16u))) < ps_s64(0u)) == 0) {
    goto L444;
  }
  v4489 = 1u;
  goto L445;
L444:;
  v4489 = static_cast<uint64_t>(ps_s64(*PS_R((frame[943] + 32u))) < ps_s64(0u));
L445:;
  if (static_cast<uint64_t>(v4489 != 0u) == 0) {
    goto L447;
  }
  v4509 = 1u;
  goto L448;
L447:;
  v4498 = *PS_R((frame[943] + 16u));
  v4509 = static_cast<uint64_t>(ps_s64(v4498) > ps_s64(*PS_R((frame[943] + 32u))));
L448:;
  if (static_cast<uint64_t>(v4509 != 0u) != 0) {
    goto L451;
  }
  v4522 = static_cast<uint64_t>(ps_s64(*PS_R((frame[943] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v4522 == 0) {
    goto L452;
  }
L451:;
  frame[944] = 0u;
  ps_f47(rt, frame[944]);
L452:;
  if (static_cast<uint64_t>(ps_s64(frame[942]) < ps_s64(0u)) == 0) {
    goto L454;
  }
  v4542 = 1u;
  goto L455;
L454:;
  v4542 = static_cast<uint64_t>(ps_s64(frame[942]) >= ps_s64(*PS_R((frame[941] + 16u))));
L455:;
  if (static_cast<uint64_t>(v4542 != 0u) != 0) {
    goto L458;
  }
  v4556 = static_cast<uint64_t>(ps_s64(frame[942]) >= ps_s64(*PS_R((frame[941] + 32u))));
  if (v4556 == 0) {
    goto L459;
  }
L458:;
  frame[945] = frame[942];
  ps_f47(rt, frame[945]);
L459:;
  frame[946] = frame[930];
  frame[947] = frame[939];
  frame[948] = 0u;
  frame[949] = frame[946];
  frame[950] = frame[947];
  frame[951] = 0u;
  frame[952] = frame[949];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[952] + 16u))) < ps_s64(0u)) == 0) {
    goto L461;
  }
  v4586 = 1u;
  goto L462;
L461:;
  v4586 = static_cast<uint64_t>(ps_s64(*PS_R((frame[952] + 32u))) < ps_s64(0u));
L462:;
  if (static_cast<uint64_t>(v4586 != 0u) == 0) {
    goto L464;
  }
  v4606 = 1u;
  goto L465;
L464:;
  v4595 = *PS_R((frame[952] + 16u));
  v4606 = static_cast<uint64_t>(ps_s64(v4595) > ps_s64(*PS_R((frame[952] + 32u))));
L465:;
  if (static_cast<uint64_t>(v4606 != 0u) != 0) {
    goto L468;
  }
  v4619 = static_cast<uint64_t>(ps_s64(*PS_R((frame[952] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v4619 == 0) {
    goto L469;
  }
L468:;
  frame[953] = 0u;
  ps_f47(rt, frame[953]);
L469:;
  if (static_cast<uint64_t>(ps_s64(frame[950]) < ps_s64(0u)) != 0) {
    goto L472;
  }
  v4638 = static_cast<uint64_t>(ps_s64(frame[950]) >= ps_s64(*PS_R((frame[949] + 32u))));
  if (v4638 == 0) {
    goto L473;
  }
L472:;
  frame[954] = frame[950];
  ps_f47(rt, frame[954]);
L473:;
  frame[956] = frame[949];
  frame[955] = *PS_R((frame[956] + 48u));
  frame[957] = frame[950];
  frame[958] = 0u;
  frame[958] = (frame[955] + (frame[957] * 16u));
  frame[951] = frame[958];
  frame[959] = frame[951];
  frame[960] = frame[959];
  frame[948] = frame[960];
  frame[940] = frame[948];
  frame[929] = frame[940];
  frame[964] = frame[1];
  frame[963] = (frame[964] + 336u);
  frame[965] = frame[3];
  frame[966] = *PS_R((frame[963] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[965]) < ps_s64(0u)) == 0) {
    goto L479;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L479:;
  if (static_cast<uint64_t>(ps_s64(frame[965]) >= ps_s64(frame[966])) == 0) {
    goto L481;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L481:;
  frame[967] = *PS_R((frame[963] + 48u));
  frame[961] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[967] + (frame[965] * 16u))) + 1u))));
  *PS_R(frame[929]) = frame[961];
  frame[970] = 4u;
  frame[969] = PS_L(971);
  frame[976] = frame[1];
  frame[975] = (frame[976] + 256u);
  frame[977] = PS_L(971);
  PS_COPY_FIELDS(frame[977], frame[975], 0u, 0u, 16u, 5u);
  frame[978] = frame[3];
  frame[979] = 0u;
  frame[980] = frame[969];
  frame[981] = frame[978];
  frame[982] = frame[980];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[982] + 16u))) < ps_s64(0u)) == 0) {
    goto L483;
  }
  v4784 = 1u;
  goto L484;
L483:;
  v4784 = static_cast<uint64_t>(ps_s64(*PS_R((frame[982] + 32u))) < ps_s64(0u));
L484:;
  if (static_cast<uint64_t>(v4784 != 0u) == 0) {
    goto L486;
  }
  v4804 = 1u;
  goto L487;
L486:;
  v4793 = *PS_R((frame[982] + 16u));
  v4804 = static_cast<uint64_t>(ps_s64(v4793) > ps_s64(*PS_R((frame[982] + 32u))));
L487:;
  if (static_cast<uint64_t>(v4804 != 0u) != 0) {
    goto L490;
  }
  v4817 = static_cast<uint64_t>(ps_s64(*PS_R((frame[982] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v4817 == 0) {
    goto L491;
  }
L490:;
  frame[983] = 0u;
  ps_f47(rt, frame[983]);
L491:;
  if (static_cast<uint64_t>(ps_s64(frame[981]) < ps_s64(0u)) == 0) {
    goto L493;
  }
  v4837 = 1u;
  goto L494;
L493:;
  v4837 = static_cast<uint64_t>(ps_s64(frame[981]) >= ps_s64(*PS_R((frame[980] + 16u))));
L494:;
  if (static_cast<uint64_t>(v4837 != 0u) != 0) {
    goto L497;
  }
  v4851 = static_cast<uint64_t>(ps_s64(frame[981]) >= ps_s64(*PS_R((frame[980] + 32u))));
  if (v4851 == 0) {
    goto L498;
  }
L497:;
  frame[984] = frame[981];
  ps_f47(rt, frame[984]);
L498:;
  frame[985] = frame[969];
  frame[986] = frame[978];
  frame[987] = 0u;
  frame[988] = frame[985];
  frame[989] = frame[986];
  frame[990] = 0u;
  frame[991] = frame[988];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[991] + 16u))) < ps_s64(0u)) == 0) {
    goto L500;
  }
  v4881 = 1u;
  goto L501;
L500:;
  v4881 = static_cast<uint64_t>(ps_s64(*PS_R((frame[991] + 32u))) < ps_s64(0u));
L501:;
  if (static_cast<uint64_t>(v4881 != 0u) == 0) {
    goto L503;
  }
  v4901 = 1u;
  goto L504;
L503:;
  v4890 = *PS_R((frame[991] + 16u));
  v4901 = static_cast<uint64_t>(ps_s64(v4890) > ps_s64(*PS_R((frame[991] + 32u))));
L504:;
  if (static_cast<uint64_t>(v4901 != 0u) != 0) {
    goto L507;
  }
  v4914 = static_cast<uint64_t>(ps_s64(*PS_R((frame[991] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v4914 == 0) {
    goto L508;
  }
L507:;
  frame[992] = 0u;
  ps_f47(rt, frame[992]);
L508:;
  if (static_cast<uint64_t>(ps_s64(frame[989]) < ps_s64(0u)) != 0) {
    goto L511;
  }
  v4933 = static_cast<uint64_t>(ps_s64(frame[989]) >= ps_s64(*PS_R((frame[988] + 32u))));
  if (v4933 == 0) {
    goto L512;
  }
L511:;
  frame[993] = frame[989];
  ps_f47(rt, frame[993]);
L512:;
  frame[995] = frame[988];
  frame[994] = *PS_R((frame[995] + 48u));
  frame[996] = frame[989];
  frame[997] = 0u;
  frame[997] = (frame[994] + (frame[996] * 16u));
  frame[990] = frame[997];
  frame[998] = frame[990];
  frame[999] = frame[998];
  frame[987] = frame[999];
  frame[979] = frame[987];
  frame[968] = frame[979];
  frame[1000] = 0u;
  *PS_R(frame[968]) = frame[1000];
  frame[1003] = 4u;
  frame[1002] = PS_L(1004);
  frame[1009] = frame[1];
  frame[1008] = (frame[1009] + 176u);
  frame[1010] = PS_L(1004);
  PS_COPY_FIELDS(frame[1010], frame[1008], 0u, 0u, 16u, 5u);
  frame[1011] = frame[3];
  frame[1012] = 0u;
  frame[1013] = frame[1002];
  frame[1014] = frame[1011];
  frame[1015] = frame[1013];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[1015] + 16u))) < ps_s64(0u)) == 0) {
    goto L518;
  }
  v5045 = 1u;
  goto L519;
L518:;
  v5045 = static_cast<uint64_t>(ps_s64(*PS_R((frame[1015] + 32u))) < ps_s64(0u));
L519:;
  if (static_cast<uint64_t>(v5045 != 0u) == 0) {
    goto L521;
  }
  v5065 = 1u;
  goto L522;
L521:;
  v5054 = *PS_R((frame[1015] + 16u));
  v5065 = static_cast<uint64_t>(ps_s64(v5054) > ps_s64(*PS_R((frame[1015] + 32u))));
L522:;
  if (static_cast<uint64_t>(v5065 != 0u) != 0) {
    goto L525;
  }
  v5078 = static_cast<uint64_t>(ps_s64(*PS_R((frame[1015] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v5078 == 0) {
    goto L526;
  }
L525:;
  frame[1016] = 0u;
  ps_f47(rt, frame[1016]);
L526:;
  if (static_cast<uint64_t>(ps_s64(frame[1014]) < ps_s64(0u)) == 0) {
    goto L528;
  }
  v5098 = 1u;
  goto L529;
L528:;
  v5098 = static_cast<uint64_t>(ps_s64(frame[1014]) >= ps_s64(*PS_R((frame[1013] + 16u))));
L529:;
  if (static_cast<uint64_t>(v5098 != 0u) != 0) {
    goto L532;
  }
  v5112 = static_cast<uint64_t>(ps_s64(frame[1014]) >= ps_s64(*PS_R((frame[1013] + 32u))));
  if (v5112 == 0) {
    goto L533;
  }
L532:;
  frame[1017] = frame[1014];
  ps_f47(rt, frame[1017]);
L533:;
  frame[1018] = frame[1002];
  frame[1019] = frame[1011];
  frame[1020] = 0u;
  frame[1021] = frame[1018];
  frame[1022] = frame[1019];
  frame[1023] = 0u;
  frame[1024] = frame[1021];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[1024] + 16u))) < ps_s64(0u)) == 0) {
    goto L535;
  }
  v5142 = 1u;
  goto L536;
L535:;
  v5142 = static_cast<uint64_t>(ps_s64(*PS_R((frame[1024] + 32u))) < ps_s64(0u));
L536:;
  if (static_cast<uint64_t>(v5142 != 0u) == 0) {
    goto L538;
  }
  v5162 = 1u;
  goto L539;
L538:;
  v5151 = *PS_R((frame[1024] + 16u));
  v5162 = static_cast<uint64_t>(ps_s64(v5151) > ps_s64(*PS_R((frame[1024] + 32u))));
L539:;
  if (static_cast<uint64_t>(v5162 != 0u) != 0) {
    goto L542;
  }
  v5175 = static_cast<uint64_t>(ps_s64(*PS_R((frame[1024] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v5175 == 0) {
    goto L543;
  }
L542:;
  frame[1025] = 0u;
  ps_f47(rt, frame[1025]);
L543:;
  if (static_cast<uint64_t>(ps_s64(frame[1022]) < ps_s64(0u)) != 0) {
    goto L546;
  }
  v5194 = static_cast<uint64_t>(ps_s64(frame[1022]) >= ps_s64(*PS_R((frame[1021] + 32u))));
  if (v5194 == 0) {
    goto L547;
  }
L546:;
  frame[1026] = frame[1022];
  ps_f47(rt, frame[1026]);
L547:;
  frame[1028] = frame[1021];
  frame[1027] = *PS_R((frame[1028] + 48u));
  frame[1029] = frame[1022];
  frame[1030] = 0u;
  frame[1030] = (frame[1027] + (frame[1029] * 16u));
  frame[1023] = frame[1030];
  frame[1031] = frame[1023];
  frame[1032] = frame[1031];
  frame[1020] = frame[1032];
  frame[1012] = frame[1020];
  frame[1001] = frame[1012];
  v5219 = ps_f44(rt);
  frame[1034] = frame[4];
  frame[1033] = (v5219 + *PS_R((frame[1034] + 208u)));
  *PS_R(frame[1001]) = frame[1033];
  goto L559;
L552:;
  frame[1035] = frame[1];
  frame[1036] = frame[3];
  ps_f24(rt, frame[1035], frame[1036]);
L559:;
  if (frame[923] == 0) {
    goto L563;
  }
  frame[923] = 0u;
  frame[1047] = frame[895];
  ps_f93(rt, frame[1047]);
L563:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L553:;
  if (static_cast<uint64_t>(ps_s64(frame[820]) >= ps_s64(400u)) == 0) {
    goto L555;
  }
  frame[1038] = frame[1];
  frame[1039] = frame[3];
  frame[1040] = frame[820];
  frame[1041] = frame[4];
  ps_f31(rt, frame[1038], frame[1039], frame[1040], frame[1041]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L555:;
  if (static_cast<uint64_t>(ps_s64(frame[334]) >= ps_s64(frame[7])) == 0) {
    goto L557;
  }
  frame[1042] = frame[1];
  frame[1043] = frame[3];
  frame[1044] = 413u;
  frame[1045] = frame[4];
  ps_f31(rt, frame[1042], frame[1043], frame[1044], frame[1045]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L557:;
  frame[1046] = frame[247];
  v5271 = ps_f22(rt, frame[1046]);
  frame[248] = v5271;
  goto L231;
L558:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/read_slot__t887ead41aeb1fe79");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f122(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[170] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v38, v46, v56, v68, v80, v92, v172, v174, v175, v181, v185, v187, v188, v194, v198, v235;
  uint64_t v236, v239, v281, v291, v299, v314, v323, v335, v345, v353, v367, v417, v427, v435, v450, v459;
  uint64_t v471, v481, v489, v503, v512, v513;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 170;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[5] = *PS_R((frame[3] + 48u));
  frame[6] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[2] * frame[5]))));
  frame[14] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[6] + frame[5]))));
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[1] + 16u))) < ps_s64(0u)) == 0) {
    goto L2;
  }
  v38 = 1u;
  goto L3;
L2:;
  v38 = static_cast<uint64_t>(ps_s64(*PS_R((frame[1] + 32u))) < ps_s64(0u));
L3:;
  if (static_cast<uint64_t>(v38 != 0u) == 0) {
    goto L5;
  }
  v56 = 1u;
  goto L6;
L5:;
  v46 = *PS_R((frame[1] + 16u));
  v56 = static_cast<uint64_t>(ps_s64(v46) > ps_s64(*PS_R((frame[1] + 32u))));
L6:;
  if (static_cast<uint64_t>(v56 != 0u) != 0) {
    goto L9;
  }
  v68 = static_cast<uint64_t>(ps_s64(*PS_R((frame[1] + 32u))) > ps_s64(UINT64_C(0x3fffffff)));
  if (v68 == 0) {
    goto L10;
  }
L9:;
  frame[26] = 0u;
  ps_f47(rt, frame[26]);
L10:;
  if (static_cast<uint64_t>(ps_s64(frame[6]) < ps_s64(0u)) == 0) {
    goto L12;
  }
  v80 = 1u;
  goto L13;
L12:;
  v80 = static_cast<uint64_t>(ps_s64(frame[14]) < ps_s64(frame[6]));
L13:;
  if (static_cast<uint64_t>(v80 != 0u) != 0) {
    goto L16;
  }
  v92 = static_cast<uint64_t>(ps_s64(frame[14]) > ps_s64(*PS_R((frame[1] + 16u))));
  if (v92 == 0) {
    goto L17;
  }
L16:;
  ps_f47(rt, frame[6]);
L17:;
  frame[38] = *PS_R((frame[1] + 48u));
  frame[42] = (frame[38] + frame[6]);
  frame[43] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[14] - frame[6]))));
  frame[59] = (frame[0] + 16u);
  frame[62] = *PS_R((frame[59] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L22;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L22:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[62])) == 0) {
    goto L24;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L24:;
  frame[63] = *PS_R((frame[59] + 48u));
  frame[57] = *PS_R((frame[63] + (frame[2] * 16u)));
  frame[66] = (frame[0] + 416u);
  frame[69] = *PS_R((frame[66] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L26;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L26:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[69])) == 0) {
    goto L28;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L28:;
  frame[70] = *PS_R((frame[66] + 48u));
  frame[64] = *PS_R((frame[70] + (frame[2] * 16u)));
  if (static_cast<uint64_t>(ps_s64(frame[64]) > ps_s64(0u)) == 0) {
    goto L33;
  }
  frame[75] = 0u;
  v172 = frame[64];
  v174 = v172;
  v175 = frame[42];
  {
    const uint64_t h0 = v174, h1 = v175, h2 = frame[43], h3 = frame[75];
    v181 = static_cast<uint64_t>(::tls_recv(static_cast<int32_t>(h0), ps_host_bytes(rt, h1, h2), h2, static_cast<int32_t>(h3)));
  }
  frame[76] = v181;
  frame[72] = frame[76];
  goto L37;
L33:;
  frame[85] = 0u;
  v185 = frame[57];
  v187 = v185;
  v188 = frame[42];
  {
    const uint64_t h0 = v187, h1 = v188, h2 = frame[43], h3 = frame[85];
    v194 = static_cast<uint64_t>(::net_recv(static_cast<int32_t>(h0), ps_host_bytes(rt, h1, h2), h2, static_cast<int32_t>(h3)));
  }
  frame[86] = v194;
  frame[72] = frame[86];
L37:;
  frame[93] = frame[72];
  v198 = ps_f29(rt, frame[72]);
  if (v198 == 0) {
    goto L39;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L39:;
  frame[96] = (frame[0] + 256u);
  frame[99] = *PS_R((frame[96] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L41;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L41:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[99])) == 0) {
    goto L43;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L43:;
  frame[100] = *PS_R((frame[96] + 48u));
  frame[101] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((*PS_R((frame[100] + (frame[2] * 16u))) + 1u))));
  if (static_cast<uint64_t>(ps_s64(frame[93]) <= ps_s64(0u)) != 0) {
    goto L46;
  }
  v235 = frame[101];
  v236 = ps_f25(rt);
  v239 = static_cast<uint64_t>(ps_s64(v235) >= ps_s64(v236));
  if (v239 == 0) {
    goto L47;
  }
L46:;
  ps_f24(rt, frame[0], frame[2]);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L47:;
  frame[111] = (frame[0] + 256u);
  (void)*PS_R(frame[111]);
  frame[107] = *PS_R((frame[111] + 16u));
  frame[108] = *PS_R((frame[111] + 32u));
  frame[109] = *PS_R((frame[111] + 48u));
  (void)*PS_R((frame[111] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[107]) < ps_s64(0u)) == 0) {
    goto L49;
  }
  v281 = 1u;
  goto L50;
L49:;
  v281 = static_cast<uint64_t>(ps_s64(frame[108]) < ps_s64(0u));
L50:;
  if (static_cast<uint64_t>(v281 != 0u) == 0) {
    goto L52;
  }
  v291 = 1u;
  goto L53;
L52:;
  v291 = static_cast<uint64_t>(ps_s64(frame[107]) > ps_s64(frame[108]));
L53:;
  if (static_cast<uint64_t>(v291 != 0u) != 0) {
    goto L56;
  }
  v299 = static_cast<uint64_t>(ps_s64(frame[108]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v299 == 0) {
    goto L57;
  }
L56:;
  frame[119] = 0u;
  ps_f47(rt, frame[119]);
L57:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L59;
  }
  v314 = 1u;
  goto L60;
L59:;
  v314 = static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[107]));
L60:;
  if (static_cast<uint64_t>(v314 != 0u) != 0) {
    goto L63;
  }
  v323 = static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[108]));
  if (v323 == 0) {
    goto L64;
  }
L63:;
  ps_f47(rt, frame[2]);
L64:;
  if (static_cast<uint64_t>(ps_s64(frame[107]) < ps_s64(0u)) == 0) {
    goto L66;
  }
  v335 = 1u;
  goto L67;
L66:;
  v335 = static_cast<uint64_t>(ps_s64(frame[108]) < ps_s64(0u));
L67:;
  if (static_cast<uint64_t>(v335 != 0u) == 0) {
    goto L69;
  }
  v345 = 1u;
  goto L70;
L69:;
  v345 = static_cast<uint64_t>(ps_s64(frame[107]) > ps_s64(frame[108]));
L70:;
  if (static_cast<uint64_t>(v345 != 0u) != 0) {
    goto L73;
  }
  v353 = static_cast<uint64_t>(ps_s64(frame[108]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v353 == 0) {
    goto L74;
  }
L73:;
  frame[128] = 0u;
  ps_f47(rt, frame[128]);
L74:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) != 0) {
    goto L77;
  }
  v367 = static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[108]));
  if (v367 == 0) {
    goto L78;
  }
L77:;
  ps_f47(rt, frame[2]);
L78:;
  frame[133] = (frame[109] + (frame[2] * 16u));
  *PS_R(frame[133]) = frame[101];
  frame[144] = (frame[0] + 176u);
  (void)*PS_R(frame[144]);
  frame[140] = *PS_R((frame[144] + 16u));
  frame[141] = *PS_R((frame[144] + 32u));
  frame[142] = *PS_R((frame[144] + 48u));
  (void)*PS_R((frame[144] + 64u));
  if (static_cast<uint64_t>(ps_s64(frame[140]) < ps_s64(0u)) == 0) {
    goto L81;
  }
  v417 = 1u;
  goto L82;
L81:;
  v417 = static_cast<uint64_t>(ps_s64(frame[141]) < ps_s64(0u));
L82:;
  if (static_cast<uint64_t>(v417 != 0u) == 0) {
    goto L84;
  }
  v427 = 1u;
  goto L85;
L84:;
  v427 = static_cast<uint64_t>(ps_s64(frame[140]) > ps_s64(frame[141]));
L85:;
  if (static_cast<uint64_t>(v427 != 0u) != 0) {
    goto L88;
  }
  v435 = static_cast<uint64_t>(ps_s64(frame[141]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v435 == 0) {
    goto L89;
  }
L88:;
  frame[152] = 0u;
  ps_f47(rt, frame[152]);
L89:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L91;
  }
  v450 = 1u;
  goto L92;
L91:;
  v450 = static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[140]));
L92:;
  if (static_cast<uint64_t>(v450 != 0u) != 0) {
    goto L95;
  }
  v459 = static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[141]));
  if (v459 == 0) {
    goto L96;
  }
L95:;
  ps_f47(rt, frame[2]);
L96:;
  if (static_cast<uint64_t>(ps_s64(frame[140]) < ps_s64(0u)) == 0) {
    goto L98;
  }
  v471 = 1u;
  goto L99;
L98:;
  v471 = static_cast<uint64_t>(ps_s64(frame[141]) < ps_s64(0u));
L99:;
  if (static_cast<uint64_t>(v471 != 0u) == 0) {
    goto L101;
  }
  v481 = 1u;
  goto L102;
L101:;
  v481 = static_cast<uint64_t>(ps_s64(frame[140]) > ps_s64(frame[141]));
L102:;
  if (static_cast<uint64_t>(v481 != 0u) != 0) {
    goto L105;
  }
  v489 = static_cast<uint64_t>(ps_s64(frame[141]) > ps_s64(UINT64_C(0x3fffffff)));
  if (v489 == 0) {
    goto L106;
  }
L105:;
  frame[161] = 0u;
  ps_f47(rt, frame[161]);
L106:;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) != 0) {
    goto L109;
  }
  v503 = static_cast<uint64_t>(ps_s64(frame[2]) >= ps_s64(frame[141]));
  if (v503 == 0) {
    goto L110;
  }
L109:;
  ps_f47(rt, frame[2]);
L110:;
  frame[166] = (frame[142] + (frame[2] * 16u));
  v512 = ps_f44(rt);
  v513 = ps_f26(rt);
  frame[169] = (v512 + v513);
  *PS_R(frame[166]) = frame[169];
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/drain_slot");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f123(Rt &rt, uint64_t a0) {
  uint64_t frame[10] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 10;
  frame[0] = a0;
  frame[1] = 0u;
L1:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(*PS_R(((frame[0] + 96u) + 16u)))) == 0) {
    goto L9;
  }
  frame[5] = (frame[0] + 96u);
  frame[8] = *PS_R((frame[5] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[1]) < ps_s64(0u)) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[1]) >= ps_s64(frame[8])) == 0) {
    goto L6;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  frame[9] = *PS_R((frame[5] + 48u));
  if (static_cast<uint64_t>(*PS_R((frame[9] + (frame[1] * 16u))) == 0u) == 0) {
    goto L8;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
L8:;
  frame[1] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[1] + 1u))));
  goto L1;
L9:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
  ps_fault("missing return in IR function /std/http/server/has_free_slot");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f124(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[107] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 107, (address))
#define PS_FRAME_ARGS frame, psBase, 107
  uint64_t v11, v91, v153, v267, v289, v306, v341;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 107;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 107, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 4u;
  frame[8] = PS_L(4);
  frame[10] = frame[1];
  frame[12] = 2u;
  frame[11] = PS_L(13);
  frame[16] = 64u;
  v11 = ps_f88(rt, frame[16], PS_L(18));
  frame[20] = v11;
  frame[15] = frame[20];
  frame[21] = PS_L(13);
  PS_COPY_FIELDS(frame[21], frame[15], 0u, 0u, 16u, 3u);
  frame[22] = 0u;
  frame[23] = 4u;
  frame[28] = PS_L(24);
  frame[31] = 2u;
  frame[30] = PS_L(32);
  frame[36] = 2u;
  frame[35] = PS_L(37);
  frame[40] = frame[10];
  frame[39] = (frame[40] + 160u);
  frame[41] = PS_L(37);
  PS_COPY_FIELDS(frame[41], frame[39], 0u, 0u, 16u, 3u);
  frame[42] = frame[11];
  frame[43] = 0u;
  frame[44] = 2u;
  frame[47] = PS_L(45);
  frame[49] = frame[35];
  frame[50] = frame[42];
  frame[51] = 0u;
  v91 = ps_f136(rt, frame[49], frame[50], frame[51], PS_L(53));
  frame[55] = v91;
  frame[48] = frame[55];
  frame[56] = PS_L(45);
  PS_COPY_FIELDS(frame[56], frame[48], 0u, 0u, 16u, 3u);
  frame[43] = frame[47];
  frame[34] = frame[43];
  frame[57] = PS_L(32);
  PS_COPY_FIELDS(frame[57], frame[34], 0u, 0u, 16u, 3u);
  v153 = ps_f135(rt, frame[30], PS_L(59));
  frame[63] = v153;
  frame[29] = frame[63];
  frame[64] = PS_L(24);
  PS_COPY_FIELDS(frame[64], frame[29], 0u, 0u, 16u, 5u);
  frame[22] = frame[28];
  frame[9] = frame[22];
  frame[65] = PS_L(4);
  PS_COPY_FIELDS(frame[65], frame[9], 0u, 0u, 16u, 5u);
  frame[66] = 1u;
  frame[68] = frame[2];
  frame[67] = (frame[68] + 32u);
  frame[69] = 65u;
  ps_f49(rt, frame[67], frame[69]);
  frame[70] = frame[8];
  v267 = ps_f56(rt, frame[70]);
  if (v267 == 0) {
    goto L4;
  }
  frame[72] = frame[2];
  frame[71] = (frame[72] + 32u);
  frame[73] = 66u;
  ps_f49(rt, frame[71], frame[73]);
  goto L5;
L4:;
  frame[75] = frame[2];
  frame[74] = (frame[75] + 32u);
  frame[77] = frame[8];
  frame[76] = *PS_R((frame[77] + 48u));
  frame[79] = frame[8];
  v289 = ps_f55(rt, frame[79]);
  frame[78] = v289;
  ps_f50(rt, frame[74], frame[76], frame[78]);
L5:;
  frame[81] = frame[2];
  frame[80] = (frame[81] + 32u);
  frame[82] = 67u;
  ps_f49(rt, frame[80], frame[82]);
  frame[83] = frame[2];
  frame[85] = 2u;
  frame[84] = PS_L(86);
  frame[89] = 58u;
  v306 = ps_f88(rt, frame[89], PS_L(91));
  frame[93] = v306;
  frame[88] = frame[93];
  frame[94] = PS_L(86);
  PS_COPY_FIELDS(frame[94], frame[88], 0u, 0u, 16u, 3u);
  frame[96] = 2u;
  frame[95] = PS_L(97);
  frame[100] = 60u;
  v341 = ps_f88(rt, frame[100], PS_L(102));
  frame[104] = v341;
  frame[99] = frame[104];
  frame[105] = PS_L(97);
  PS_COPY_FIELDS(frame[105], frame[99], 0u, 0u, 16u, 3u);
  ps_f9(rt, frame[83], frame[84], frame[95]);
  if (frame[66] == 0) {
    goto L7;
  }
  frame[66] = 0u;
  frame[106] = frame[8];
  ps_f93(rt, frame[106]);
L7:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /app_routes__lambda1/call");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f125(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[108] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 108, (address))
#define PS_FRAME_ARGS frame, psBase, 108
  uint64_t v15, v147, v274, v344, v386, v392;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 108;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 108, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 4u;
  frame[8] = PS_L(4);
  frame[11] = 4u;
  frame[10] = PS_L(12);
  frame[17] = 68u;
  frame[18] = 0u;
  frame[19] = 4u;
  frame[24] = PS_L(20);
  frame[20] = 0u;
  frame[21] = 0u;
  v15 = ps_text_alloc(rt, 0u);
  frame[22] = v15;
  frame[23] = 0u;
  frame[25] = 1u;
  frame[26] = frame[24];
  frame[27] = frame[17];
  ps_f49(rt, frame[26], frame[27]);
  frame[25] = 0u;
  frame[28] = 4u;
  frame[33] = PS_L(29);
  frame[34] = frame[24];
  frame[35] = PS_L(29);
  PS_COPY_FIELDS(frame[35], frame[34], 0u, 0u, 16u, 5u);
  frame[18] = frame[33];
  if (frame[25] == 0) {
    goto L3;
  }
  frame[25] = 0u;
  frame[36] = frame[24];
  ps_f93(rt, frame[36]);
L3:;
  frame[16] = frame[18];
  frame[37] = PS_L(12);
  PS_COPY_FIELDS(frame[37], frame[16], 0u, 0u, 16u, 5u);
  frame[39] = 4u;
  frame[38] = PS_L(40);
  frame[45] = 69u;
  frame[46] = 0u;
  frame[47] = 4u;
  frame[52] = PS_L(48);
  frame[48] = 0u;
  frame[49] = 0u;
  v147 = ps_text_alloc(rt, 0u);
  frame[50] = v147;
  frame[51] = 0u;
  frame[53] = 1u;
  frame[54] = frame[52];
  frame[55] = frame[45];
  ps_f49(rt, frame[54], frame[55]);
  frame[53] = 0u;
  frame[56] = 4u;
  frame[61] = PS_L(57);
  frame[62] = frame[52];
  frame[63] = PS_L(57);
  PS_COPY_FIELDS(frame[63], frame[62], 0u, 0u, 16u, 5u);
  frame[46] = frame[61];
  if (frame[53] == 0) {
    goto L6;
  }
  frame[53] = 0u;
  frame[64] = frame[52];
  ps_f93(rt, frame[64]);
L6:;
  frame[44] = frame[46];
  frame[65] = PS_L(40);
  PS_COPY_FIELDS(frame[65], frame[44], 0u, 0u, 16u, 5u);
  frame[66] = 1u;
  frame[67] = 1u;
  v274 = ps_f43(rt, frame[10], frame[38], PS_L(69));
  frame[73] = v274;
  if (frame[67] == 0) {
    goto L8;
  }
  frame[67] = 0u;
  frame[74] = frame[38];
  ps_f93(rt, frame[74]);
L8:;
  if (frame[66] == 0) {
    goto L10;
  }
  frame[66] = 0u;
  frame[75] = frame[10];
  ps_f93(rt, frame[75]);
L10:;
  frame[9] = frame[73];
  frame[76] = PS_L(4);
  PS_COPY_FIELDS(frame[76], frame[9], 0u, 0u, 16u, 5u);
  frame[77] = 1u;
  frame[78] = frame[2];
  frame[80] = 2u;
  frame[79] = PS_L(81);
  frame[84] = frame[8];
  v344 = ps_f61(rt, frame[84], PS_L(86));
  frame[88] = v344;
  frame[83] = frame[88];
  frame[89] = PS_L(81);
  PS_COPY_FIELDS(frame[89], frame[83], 0u, 0u, 16u, 3u);
  frame[91] = 2u;
  frame[90] = PS_L(92);
  frame[96] = frame[1];
  frame[95] = (frame[96] + 112u);
  frame[97] = 8u;
  frame[100] = frame[1];
  frame[99] = (frame[100] + 112u);
  v386 = ps_f70(rt, frame[99]);
  frame[98] = v386;
  v392 = ps_f80(rt, frame[95], frame[97], frame[98], PS_L(102));
  frame[104] = v392;
  frame[94] = frame[104];
  frame[105] = PS_L(92);
  PS_COPY_FIELDS(frame[105], frame[94], 0u, 0u, 16u, 3u);
  frame[106] = UINT64_C(0x100000);
  ps_f137(rt, frame[78], frame[79], frame[90], frame[106]);
  if (frame[77] == 0) {
    goto L12;
  }
  frame[77] = 0u;
  frame[107] = frame[8];
  ps_f93(rt, frame[107]);
L12:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /app_routes__lambda3/call");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f126(Rt &rt, uint64_t a0) {
  uint64_t frame[1] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v27, v32;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 224u))) > ps_s64(0u)) == 0) {
    goto L5;
  }
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 272u))) >= ps_s64(0u)) == 0) {
    goto L3;
  }
  v27 = 1u;
  goto L4;
L3:;
  v27 = static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 320u))) >= ps_s64(0u));
L4:;
  v32 = static_cast<uint64_t>(v27 != 0u);
  goto L6;
L5:;
  v32 = 0u;
L6:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v32)));
  ps_fault("missing return in IR function /std/http/server/wants_redirect");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f127(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[28] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v27, v48, v70;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 28;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = *PS_R((frame[1] + 16u));
  frame[5] = (frame[0] + 16u);
  *PS_R(frame[5]) = frame[3];
  frame[8] = (frame[0] + 32u);
  frame[9] = 0u;
  *PS_R(frame[8]) = frame[9];
  frame[11] = (frame[0] + 48u);
  v27 = ps_text_alloc(rt, 0u);
  frame[12] = v27;
  *PS_R(frame[11]) = frame[12];
  frame[14] = (frame[0] + 64u);
  frame[15] = 0u;
  *PS_R(frame[14]) = frame[15];
  if (static_cast<uint64_t>(ps_s64(frame[3]) > ps_s64(0u)) == 0) {
    goto L2;
  }
  v48 = ps_text_alloc(rt, (frame[3] + 1u));
  frame[16] = v48;
  ps_text_move(rt, frame[16], *PS_R((frame[1] + 48u)), frame[3]);
  frame[19] = (frame[0] + 48u);
  *PS_R(frame[19]) = frame[16];
  frame[22] = (frame[0] + 32u);
  v70 = ps_f65(rt, frame[16]);
  frame[23] = v70;
  *PS_R(frame[22]) = frame[23];
  frame[26] = (frame[0] + 64u);
  frame[27] = 1u;
  *PS_R(frame[26]) = frame[27];
L2:;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/text/String/Copy");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f128(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) {
  uint64_t frame[43] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v19, v57, v117, v142, v143, v146, v147, v150, v153, v154, v157;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 43;
  frame[5] = a5;
  frame[4] = a4;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[0] + 224u))) <= ps_s64(0u)) != 0) {
    goto L3;
  }
  v19 = static_cast<uint64_t>(frame[4] != 0u);
  if (v19 == 0) {
    goto L4;
  }
L3:;
  frame[8] = 2u;
  frame[9] = 0u;
  frame[10] = 0u;
  *PS_R(frame[5]) = frame[8];
  *PS_R((frame[5] + 16u)) = frame[9];
  *PS_R((frame[5] + 32u)) = frame[10];
  {
    const uint64_t psResult = frame[5];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L4:;
  frame[11] = frame[2];
  frame[12] = frame[3];
  if (static_cast<uint64_t>(ps_s64(frame[2]) <= ps_s64(0u)) == 0) {
    goto L9;
  }
  frame[13] = *PS_R((frame[0] + 224u));
  v57 = static_cast<uint64_t>(static_cast<int64_t>(::tls_begin(static_cast<int32_t>(frame[13]), static_cast<int32_t>(frame[1]))));
  frame[16] = v57;
  frame[11] = frame[16];
  if (static_cast<uint64_t>(ps_s64(frame[16]) <= ps_s64(0u)) == 0) {
    goto L8;
  }
  (void)(ps_f38(rt, frame[1]));
  frame[19] = 2u;
  frame[20] = 0u;
  frame[21] = 2u;
  *PS_R(frame[5]) = frame[19];
  *PS_R((frame[5] + 16u)) = frame[20];
  *PS_R((frame[5] + 32u)) = frame[21];
  {
    const uint64_t psResult = frame[5];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L8:;
  frame[12] = 1u;
L9:;
  if (static_cast<uint64_t>(frame[12] == 0u) == 0) {
    goto L11;
  }
  frame[23] = 2u;
  frame[25] = 0u;
  *PS_R(frame[5]) = frame[23];
  *PS_R((frame[5] + 16u)) = frame[11];
  *PS_R((frame[5] + 32u)) = frame[25];
  {
    const uint64_t psResult = frame[5];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L11:;
  frame[27] = 0u;
  v117 = static_cast<uint64_t>(static_cast<int64_t>(::tls_handshake(static_cast<int32_t>(frame[11]), static_cast<int32_t>(frame[27]))));
  frame[28] = v117;
  if (static_cast<uint64_t>(frame[28] == 0u) == 0) {
    goto L14;
  }
  frame[31] = 2u;
  frame[33] = 0u;
  *PS_R(frame[5]) = frame[31];
  *PS_R((frame[5] + 16u)) = frame[11];
  *PS_R((frame[5] + 32u)) = frame[33];
  {
    const uint64_t psResult = frame[5];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L14:;
  v142 = frame[28];
  v143 = ps_f41(rt);
  if (static_cast<uint64_t>(v142 == v143) == 0) {
    goto L16;
  }
  v150 = 1u;
  goto L17;
L16:;
  v146 = frame[28];
  v147 = ps_f37(rt);
  v150 = static_cast<uint64_t>(v146 == v147);
L17:;
  if (static_cast<uint64_t>(v150 != 0u) != 0) {
    goto L20;
  }
  v153 = frame[28];
  v154 = ps_f39(rt);
  v157 = static_cast<uint64_t>(v153 == v154);
  if (v157 == 0) {
    goto L21;
  }
L20:;
  frame[35] = 2u;
  frame[37] = 1u;
  *PS_R(frame[5]) = frame[35];
  *PS_R((frame[5] + 16u)) = frame[11];
  *PS_R((frame[5] + 32u)) = frame[37];
  {
    const uint64_t psResult = frame[5];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L21:;
  (void)(ps_f42(rt, frame[11]));
  frame[40] = 2u;
  frame[41] = 0u;
  frame[42] = 2u;
  *PS_R(frame[5]) = frame[40];
  *PS_R((frame[5] + 16u)) = frame[41];
  *PS_R((frame[5] + 32u)) = frame[42];
  {
    const uint64_t psResult = frame[5];
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/server/advance_handshake");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f129(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[815] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 815, (address))
#define PS_FRAME_ARGS frame, psBase, 815
  uint64_t v9, v41, v48, v80, v90, v222, v257, v264, v396, v436, v443, v478, v484, v488, v492, v624;
  uint64_t v664, v671, v707, v715, v719, v723, v853, v886, v899, v932, v936, v943, v975, v979, v1103, v1230;
  uint64_t v1368, v1373, v1377, v1408, v1415, v1541, v1577, v1613, v1649, v1685, v1753, v1789, v1830, v1862, v1866, v1994;
  uint64_t v2026, v2035, v2069, v2101, v2107, v2111, v2114, v2118, v2242, v2376, v2504, v2513, v2639, v2647, v2648, v2659;
  uint64_t v2660, v2735, v2771, v2778, v2885, v2919;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 815;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 815, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = frame[0];
  frame[5] = 2u;
  frame[4] = PS_L(6);
  frame[9] = 70u;
  v9 = ps_f88(rt, frame[9], PS_L(11));
  frame[13] = v9;
  frame[8] = frame[13];
  frame[14] = PS_L(6);
  PS_COPY_FIELDS(frame[14], frame[8], 0u, 0u, 16u, 3u);
  v41 = ps_f75(rt, frame[3], frame[4]);
  frame[15] = v41;
  frame[16] = frame[0];
  frame[18] = 2u;
  frame[17] = PS_L(19);
  frame[22] = 15u;
  v48 = ps_f88(rt, frame[22], PS_L(24));
  frame[26] = v48;
  frame[21] = frame[26];
  frame[27] = PS_L(19);
  PS_COPY_FIELDS(frame[27], frame[21], 0u, 0u, 16u, 3u);
  v80 = ps_f75(rt, frame[16], frame[17]);
  frame[28] = v80;
  if (static_cast<uint64_t>(ps_s64(frame[15]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  if (static_cast<uint64_t>(ps_s64(frame[28]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  frame[30] = 1u;
  v90 = ps_f18(rt, frame[30], PS_L(32));
  frame[58] = v90;
  frame[29] = frame[58];
  frame[59] = frame[2];
  frame[60] = frame[29];
  frame[61] = (frame[2] + 384u);
L3:;
  if (static_cast<uint64_t>(frame[59] != frame[61]) == 0) {
    goto L5;
  }
  PS_COPY_FIELDS(frame[59], frame[60], 0u, 0u, 16u, 8u);
  frame[59] = (frame[59] + 128u);
  frame[60] = (frame[60] + 128u);
  goto L3;
L5:;
  PS_COPY_FIELDS(frame[59], frame[60], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[62] = 2u;
  frame[65] = PS_L(63);
  frame[67] = frame[0];
  frame[68] = 0u;
  frame[69] = frame[28];
  v222 = ps_f80(rt, frame[67], frame[68], frame[69], PS_L(71));
  frame[73] = v222;
  frame[66] = frame[73];
  frame[74] = PS_L(63);
  PS_COPY_FIELDS(frame[74], frame[66], 0u, 0u, 16u, 3u);
  frame[75] = frame[65];
  frame[76] = 32u;
  v257 = ps_f76(rt, frame[75], frame[76]);
  frame[77] = v257;
  if (static_cast<uint64_t>(ps_s64(frame[77]) <= ps_s64(0u)) == 0) {
    goto L11;
  }
  frame[79] = 400u;
  v264 = ps_f18(rt, frame[79], PS_L(81));
  frame[107] = v264;
  frame[78] = frame[107];
  frame[108] = frame[2];
  frame[109] = frame[78];
  frame[110] = (frame[2] + 384u);
L8:;
  if (static_cast<uint64_t>(frame[108] != frame[110]) == 0) {
    goto L10;
  }
  PS_COPY_FIELDS(frame[108], frame[109], 0u, 0u, 16u, 8u);
  frame[108] = (frame[108] + 128u);
  frame[109] = (frame[109] + 128u);
  goto L8;
L10:;
  PS_COPY_FIELDS(frame[108], frame[109], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L11:;
  frame[111] = 2u;
  frame[114] = PS_L(112);
  frame[116] = frame[65];
  frame[117] = 0u;
  frame[118] = frame[77];
  v396 = ps_f80(rt, frame[116], frame[117], frame[118], PS_L(120));
  frame[122] = v396;
  frame[115] = frame[122];
  frame[123] = PS_L(112);
  PS_COPY_FIELDS(frame[123], frame[115], 0u, 0u, 16u, 3u);
  frame[124] = 2u;
  frame[127] = PS_L(125);
  frame[129] = frame[65];
  frame[130] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[77] + 1u))));
  frame[132] = frame[65];
  v436 = ps_f70(rt, frame[132]);
  frame[131] = v436;
  v443 = ps_f80(rt, frame[129], frame[130], frame[131], PS_L(134));
  frame[136] = v443;
  frame[128] = frame[136];
  frame[137] = PS_L(125);
  PS_COPY_FIELDS(frame[137], frame[128], 0u, 0u, 16u, 3u);
  frame[138] = frame[127];
  frame[139] = 32u;
  v478 = ps_f76(rt, frame[138], frame[139]);
  frame[140] = v478;
  if (static_cast<uint64_t>(ps_s64(frame[140]) <= ps_s64(0u)) != 0) {
    goto L14;
  }
  frame[141] = frame[114];
  v484 = ps_f138(rt, frame[141]);
  v488 = static_cast<uint64_t>(v484 == 0u);
  if (v488 == 0) {
    goto L18;
  }
L14:;
  frame[143] = 400u;
  v492 = ps_f18(rt, frame[143], PS_L(145));
  frame[171] = v492;
  frame[142] = frame[171];
  frame[172] = frame[2];
  frame[173] = frame[142];
  frame[174] = (frame[2] + 384u);
L15:;
  if (static_cast<uint64_t>(frame[172] != frame[174]) == 0) {
    goto L17;
  }
  PS_COPY_FIELDS(frame[172], frame[173], 0u, 0u, 16u, 8u);
  frame[172] = (frame[172] + 128u);
  frame[173] = (frame[173] + 128u);
  goto L15;
L17:;
  PS_COPY_FIELDS(frame[172], frame[173], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L18:;
  frame[175] = 2u;
  frame[178] = PS_L(176);
  frame[180] = frame[127];
  frame[181] = 0u;
  frame[182] = frame[140];
  v624 = ps_f80(rt, frame[180], frame[181], frame[182], PS_L(184));
  frame[186] = v624;
  frame[179] = frame[186];
  frame[187] = PS_L(176);
  PS_COPY_FIELDS(frame[187], frame[179], 0u, 0u, 16u, 3u);
  frame[188] = 2u;
  frame[191] = PS_L(189);
  frame[193] = frame[127];
  frame[194] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[140] + 1u))));
  frame[196] = frame[127];
  v664 = ps_f70(rt, frame[196]);
  frame[195] = v664;
  v671 = ps_f80(rt, frame[193], frame[194], frame[195], PS_L(198));
  frame[200] = v671;
  frame[192] = frame[200];
  frame[201] = PS_L(189);
  PS_COPY_FIELDS(frame[201], frame[192], 0u, 0u, 16u, 3u);
  frame[202] = frame[178];
  frame[203] = 0u;
  v707 = ps_f69(rt, frame[202], frame[203]);
  if (static_cast<uint64_t>(v707 != 47u) != 0) {
    goto L21;
  }
  frame[204] = frame[191];
  frame[205] = 32u;
  v715 = ps_f76(rt, frame[204], frame[205]);
  v719 = static_cast<uint64_t>(ps_s64(v715) >= ps_s64(0u));
  if (v719 == 0) {
    goto L25;
  }
L21:;
  frame[207] = 400u;
  v723 = ps_f18(rt, frame[207], PS_L(209));
  frame[235] = v723;
  frame[206] = frame[235];
  frame[236] = frame[2];
  frame[237] = frame[206];
  frame[238] = (frame[2] + 384u);
L22:;
  if (static_cast<uint64_t>(frame[236] != frame[238]) == 0) {
    goto L24;
  }
  PS_COPY_FIELDS(frame[236], frame[237], 0u, 0u, 16u, 8u);
  frame[236] = (frame[236] + 128u);
  frame[237] = (frame[237] + 128u);
  goto L22;
L24:;
  PS_COPY_FIELDS(frame[236], frame[237], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L25:;
  frame[239] = frame[191];
  frame[240] = 71u;
  frame[241] = 0u;
  frame[242] = frame[239];
  frame[244] = 2u;
  frame[243] = PS_L(245);
  frame[248] = frame[240];
  v853 = ps_f88(rt, frame[248], PS_L(250));
  frame[252] = v853;
  frame[247] = frame[252];
  frame[253] = PS_L(245);
  PS_COPY_FIELDS(frame[253], frame[247], 0u, 0u, 16u, 3u);
  v886 = ps_f73(rt, frame[242], frame[243]);
  frame[241] = v886;
  if (static_cast<uint64_t>(frame[241] == 0u) == 0) {
    goto L39;
  }
  frame[254] = frame[191];
  frame[255] = 72u;
  frame[256] = 0u;
  frame[257] = frame[254];
  frame[259] = 2u;
  frame[258] = PS_L(260);
  frame[263] = frame[255];
  v899 = ps_f88(rt, frame[263], PS_L(265));
  frame[267] = v899;
  frame[262] = frame[267];
  frame[268] = PS_L(260);
  PS_COPY_FIELDS(frame[268], frame[262], 0u, 0u, 16u, 3u);
  v932 = ps_f73(rt, frame[257], frame[258]);
  frame[256] = v932;
  v936 = static_cast<uint64_t>(frame[256] == 0u);
  if (v936 == 0) {
    goto L39;
  }
  frame[269] = frame[191];
  frame[271] = 2u;
  frame[270] = PS_L(272);
  frame[275] = 73u;
  v943 = ps_f88(rt, frame[275], PS_L(277));
  frame[279] = v943;
  frame[274] = frame[279];
  frame[280] = PS_L(272);
  PS_COPY_FIELDS(frame[280], frame[274], 0u, 0u, 16u, 3u);
  v975 = ps_f83(rt, frame[269], frame[270]);
  if (v975 == 0) {
    goto L35;
  }
  frame[282] = 505u;
  v979 = ps_f18(rt, frame[282], PS_L(284));
  frame[310] = v979;
  frame[281] = frame[310];
  frame[311] = frame[2];
  frame[312] = frame[281];
  frame[313] = (frame[2] + 384u);
L32:;
  if (static_cast<uint64_t>(frame[311] != frame[313]) == 0) {
    goto L34;
  }
  PS_COPY_FIELDS(frame[311], frame[312], 0u, 0u, 16u, 8u);
  frame[311] = (frame[311] + 128u);
  frame[312] = (frame[312] + 128u);
  goto L32;
L34:;
  PS_COPY_FIELDS(frame[311], frame[312], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L35:;
  frame[315] = 400u;
  v1103 = ps_f18(rt, frame[315], PS_L(317));
  frame[343] = v1103;
  frame[314] = frame[343];
  frame[344] = frame[2];
  frame[345] = frame[314];
  frame[346] = (frame[2] + 384u);
L36:;
  if (static_cast<uint64_t>(frame[344] != frame[346]) == 0) {
    goto L38;
  }
  PS_COPY_FIELDS(frame[344], frame[345], 0u, 0u, 16u, 8u);
  frame[344] = (frame[344] + 128u);
  frame[345] = (frame[345] + 128u);
  goto L36;
L38:;
  PS_COPY_FIELDS(frame[344], frame[345], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L39:;
  if (static_cast<uint64_t>(ps_s64(frame[15]) < ps_s64(0u)) == 0) {
    goto L44;
  }
  frame[348] = 1u;
  v1230 = ps_f18(rt, frame[348], PS_L(350));
  frame[376] = v1230;
  frame[347] = frame[376];
  frame[377] = frame[2];
  frame[378] = frame[347];
  frame[379] = (frame[2] + 384u);
L41:;
  if (static_cast<uint64_t>(frame[377] != frame[379]) == 0) {
    goto L43;
  }
  PS_COPY_FIELDS(frame[377], frame[378], 0u, 0u, 16u, 8u);
  frame[377] = (frame[377] + 128u);
  frame[378] = (frame[378] + 128u);
  goto L41;
L43:;
  PS_COPY_FIELDS(frame[377], frame[378], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L44:;
  frame[380] = 2u;
  frame[383] = PS_L(381);
  if (static_cast<uint64_t>(ps_s64(frame[15]) > ps_s64(frame[28])) == 0) {
    goto L46;
  }
  frame[385] = frame[0];
  frame[386] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[28] + 2u))));
  frame[387] = frame[15];
  v1368 = ps_f80(rt, frame[385], frame[386], frame[387], PS_L(389));
  frame[391] = v1368;
  v1377 = frame[391];
  goto L47;
L46:;
  frame[392] = 2u;
  v1373 = ps_text_alloc(rt, 0u);
  frame[393] = v1373;
  frame[394] = 0u;
  v1377 = PS_L(393);
L47:;
  frame[384] = v1377;
  frame[395] = PS_L(381);
  PS_COPY_FIELDS(frame[395], frame[384], 0u, 0u, 16u, 3u);
  frame[396] = frame[383];
  v1408 = ps_f139(rt, frame[396]);
  frame[397] = v1408;
  if (static_cast<uint64_t>(frame[397] != 0u) == 0) {
    goto L52;
  }
  frame[399] = frame[397];
  v1415 = ps_f18(rt, frame[399], PS_L(401));
  frame[427] = v1415;
  frame[398] = frame[427];
  frame[428] = frame[2];
  frame[429] = frame[398];
  frame[430] = (frame[2] + 384u);
L49:;
  if (static_cast<uint64_t>(frame[428] != frame[430]) == 0) {
    goto L51;
  }
  PS_COPY_FIELDS(frame[428], frame[429], 0u, 0u, 16u, 8u);
  frame[428] = (frame[428] + 128u);
  frame[429] = (frame[429] + 128u);
  goto L49;
L51:;
  PS_COPY_FIELDS(frame[428], frame[429], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L52:;
  frame[431] = 26u;
  frame[458] = PS_L(432);
  frame[459] = 2u;
  v1541 = ps_text_alloc(rt, 0u);
  frame[460] = v1541;
  frame[461] = 0u;
  frame[462] = PS_L(460);
  frame[463] = PS_L(433);
  PS_COPY_FIELDS(frame[463], frame[462], 0u, 0u, 16u, 3u);
  frame[464] = PS_L(433);
  frame[465] = 2u;
  v1577 = ps_text_alloc(rt, 0u);
  frame[466] = v1577;
  frame[467] = 0u;
  frame[468] = PS_L(466);
  frame[469] = PS_L(436);
  PS_COPY_FIELDS(frame[469], frame[468], 0u, 0u, 16u, 3u);
  frame[470] = PS_L(436);
  frame[471] = 2u;
  v1613 = ps_text_alloc(rt, 0u);
  frame[472] = v1613;
  frame[473] = 0u;
  frame[474] = PS_L(472);
  frame[475] = PS_L(439);
  PS_COPY_FIELDS(frame[475], frame[474], 0u, 0u, 16u, 3u);
  frame[476] = PS_L(439);
  frame[477] = 2u;
  v1649 = ps_text_alloc(rt, 0u);
  frame[478] = v1649;
  frame[479] = 0u;
  frame[480] = PS_L(478);
  frame[481] = PS_L(442);
  PS_COPY_FIELDS(frame[481], frame[480], 0u, 0u, 16u, 3u);
  frame[482] = PS_L(442);
  frame[483] = 2u;
  v1685 = ps_text_alloc(rt, 0u);
  frame[484] = v1685;
  frame[485] = 0u;
  frame[486] = PS_L(484);
  frame[487] = PS_L(445);
  PS_COPY_FIELDS(frame[487], frame[486], 0u, 0u, 16u, 3u);
  frame[488] = PS_L(445);
  frame[489] = frame[383];
  frame[490] = PS_L(448);
  PS_COPY_FIELDS(frame[490], frame[489], 0u, 0u, 16u, 3u);
  frame[491] = PS_L(448);
  frame[492] = PS_L(448);
  frame[493] = 2u;
  v1753 = ps_text_alloc(rt, 0u);
  frame[494] = v1753;
  frame[495] = 0u;
  frame[496] = PS_L(494);
  frame[497] = PS_L(451);
  PS_COPY_FIELDS(frame[497], frame[496], 0u, 0u, 16u, 3u);
  frame[498] = PS_L(451);
  frame[499] = 2u;
  v1789 = ps_text_alloc(rt, 0u);
  frame[500] = v1789;
  frame[501] = 0u;
  frame[502] = PS_L(500);
  frame[503] = PS_L(454);
  PS_COPY_FIELDS(frame[503], frame[502], 0u, 0u, 16u, 3u);
  frame[504] = PS_L(454);
  frame[456] = 1u;
  frame[457] = 0u;
  frame[505] = frame[458];
  frame[507] = 2u;
  frame[506] = PS_L(508);
  frame[511] = 74u;
  v1830 = ps_f88(rt, frame[511], PS_L(513));
  frame[515] = v1830;
  frame[510] = frame[515];
  frame[516] = PS_L(508);
  PS_COPY_FIELDS(frame[516], frame[510], 0u, 0u, 16u, 3u);
  v1862 = ps_f4(rt, frame[505], frame[506]);
  if (v1862 == 0) {
    goto L57;
  }
  frame[518] = 501u;
  v1866 = ps_f18(rt, frame[518], PS_L(520));
  frame[546] = v1866;
  frame[517] = frame[546];
  frame[547] = frame[2];
  frame[548] = frame[517];
  frame[549] = (frame[2] + 384u);
L54:;
  if (static_cast<uint64_t>(frame[547] != frame[549]) == 0) {
    goto L56;
  }
  PS_COPY_FIELDS(frame[547], frame[548], 0u, 0u, 16u, 8u);
  frame[547] = (frame[547] + 128u);
  frame[548] = (frame[548] + 128u);
  goto L54;
L56:;
  PS_COPY_FIELDS(frame[547], frame[548], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L57:;
  frame[550] = 0u;
  frame[551] = frame[458];
  frame[553] = 2u;
  frame[552] = PS_L(554);
  frame[557] = 75u;
  v1994 = ps_f88(rt, frame[557], PS_L(559));
  frame[561] = v1994;
  frame[556] = frame[561];
  frame[562] = PS_L(554);
  PS_COPY_FIELDS(frame[562], frame[556], 0u, 0u, 16u, 3u);
  v2026 = ps_f4(rt, frame[551], frame[552]);
  if (v2026 == 0) {
    goto L71;
  }
  frame[563] = 2u;
  frame[566] = PS_L(564);
  frame[568] = frame[458];
  frame[570] = 2u;
  frame[569] = PS_L(571);
  frame[574] = 75u;
  v2035 = ps_f88(rt, frame[574], PS_L(576));
  frame[578] = v2035;
  frame[573] = frame[578];
  frame[579] = PS_L(571);
  PS_COPY_FIELDS(frame[579], frame[573], 0u, 0u, 16u, 3u);
  v2069 = ps_f5(rt, frame[568], frame[569], PS_L(581));
  frame[583] = v2069;
  frame[567] = frame[583];
  frame[584] = PS_L(564);
  PS_COPY_FIELDS(frame[584], frame[567], 0u, 0u, 16u, 3u);
  frame[585] = frame[566];
  v2101 = ps_f19(rt, frame[585]);
  if (static_cast<uint64_t>(v2101 == 0u) != 0) {
    goto L61;
  }
  frame[586] = frame[566];
  v2107 = ps_f70(rt, frame[586]);
  v2111 = static_cast<uint64_t>(ps_s64(v2107) > ps_s64(9u));
  if (v2111 == 0) {
    goto L70;
  }
L61:;
  frame[587] = frame[566];
  v2114 = ps_f19(rt, frame[587]);
  if (v2114 == 0) {
    goto L66;
  }
  frame[589] = 413u;
  v2118 = ps_f18(rt, frame[589], PS_L(591));
  frame[617] = v2118;
  frame[588] = frame[617];
  frame[618] = frame[2];
  frame[619] = frame[588];
  frame[620] = (frame[2] + 384u);
L63:;
  if (static_cast<uint64_t>(frame[618] != frame[620]) == 0) {
    goto L65;
  }
  PS_COPY_FIELDS(frame[618], frame[619], 0u, 0u, 16u, 8u);
  frame[618] = (frame[618] + 128u);
  frame[619] = (frame[619] + 128u);
  goto L63;
L65:;
  PS_COPY_FIELDS(frame[618], frame[619], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L66:;
  frame[622] = 400u;
  v2242 = ps_f18(rt, frame[622], PS_L(624));
  frame[650] = v2242;
  frame[621] = frame[650];
  frame[651] = frame[2];
  frame[652] = frame[621];
  frame[653] = (frame[2] + 384u);
L67:;
  if (static_cast<uint64_t>(frame[651] != frame[653]) == 0) {
    goto L69;
  }
  PS_COPY_FIELDS(frame[651], frame[652], 0u, 0u, 16u, 8u);
  frame[651] = (frame[651] + 128u);
  frame[652] = (frame[652] + 128u);
  goto L67;
L69:;
  PS_COPY_FIELDS(frame[651], frame[652], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L70:;
  frame[654] = frame[566];
  frame[655] = PS_L(551);
  (void)(ps_f79(rt, frame[654], frame[655]));
L71:;
  if (static_cast<uint64_t>(ps_s64(frame[550]) > ps_s64(frame[1])) == 0) {
    goto L76;
  }
  frame[657] = 413u;
  v2376 = ps_f18(rt, frame[657], PS_L(659));
  frame[685] = v2376;
  frame[656] = frame[685];
  frame[686] = frame[2];
  frame[687] = frame[656];
  frame[688] = (frame[2] + 384u);
L73:;
  if (static_cast<uint64_t>(frame[686] != frame[688]) == 0) {
    goto L75;
  }
  PS_COPY_FIELDS(frame[686], frame[687], 0u, 0u, 16u, 8u);
  frame[686] = (frame[686] + 128u);
  frame[687] = (frame[687] + 128u);
  goto L73;
L75:;
  PS_COPY_FIELDS(frame[686], frame[687], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L76:;
  frame[689] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[15] + 4u))));
  frame[690] = frame[0];
  v2504 = ps_f70(rt, frame[690]);
  if (static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v2504 - frame[689]))))) < ps_s64(frame[550])) == 0) {
    goto L81;
  }
  frame[692] = 1u;
  v2513 = ps_f18(rt, frame[692], PS_L(694));
  frame[720] = v2513;
  frame[691] = frame[720];
  frame[721] = frame[2];
  frame[722] = frame[691];
  frame[723] = (frame[2] + 384u);
L78:;
  if (static_cast<uint64_t>(frame[721] != frame[723]) == 0) {
    goto L80;
  }
  PS_COPY_FIELDS(frame[721], frame[722], 0u, 0u, 16u, 8u);
  frame[721] = (frame[721] + 128u);
  frame[722] = (frame[722] + 128u);
  goto L78;
L80:;
  PS_COPY_FIELDS(frame[721], frame[722], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L81:;
  frame[724] = frame[178];
  frame[725] = 63u;
  v2639 = ps_f76(rt, frame[724], frame[725]);
  frame[726] = v2639;
  if (static_cast<uint64_t>(ps_s64(frame[726]) >= ps_s64(0u)) == 0) {
    goto L83;
  }
  v2648 = frame[726];
  goto L84;
L83:;
  frame[727] = frame[178];
  v2647 = ps_f70(rt, frame[727]);
  v2648 = v2647;
L84:;
  frame[728] = v2648;
  if (static_cast<uint64_t>(ps_s64(frame[726]) >= ps_s64(0u)) == 0) {
    goto L86;
  }
  v2660 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[726] + 1u))));
  goto L87;
L86:;
  frame[729] = frame[178];
  v2659 = ps_f70(rt, frame[729]);
  v2660 = v2659;
L87:;
  frame[730] = v2660;
  frame[732] = 26u;
  frame[759] = frame[114];
  frame[760] = PS_L(734);
  PS_COPY_FIELDS(frame[760], frame[759], 0u, 0u, 16u, 3u);
  frame[761] = PS_L(734);
  frame[762] = PS_L(734);
  frame[763] = frame[178];
  frame[764] = PS_L(737);
  PS_COPY_FIELDS(frame[764], frame[763], 0u, 0u, 16u, 3u);
  frame[765] = PS_L(737);
  frame[766] = PS_L(737);
  frame[767] = frame[178];
  frame[768] = 0u;
  frame[769] = frame[728];
  v2735 = ps_f80(rt, frame[767], frame[768], frame[769], PS_L(771));
  frame[773] = v2735;
  frame[774] = frame[773];
  frame[775] = PS_L(740);
  PS_COPY_FIELDS(frame[775], frame[774], 0u, 0u, 16u, 3u);
  frame[776] = PS_L(740);
  frame[777] = frame[178];
  frame[778] = frame[730];
  frame[780] = frame[178];
  v2771 = ps_f70(rt, frame[780]);
  frame[779] = v2771;
  v2778 = ps_f80(rt, frame[777], frame[778], frame[779], PS_L(782));
  frame[784] = v2778;
  frame[785] = frame[784];
  frame[786] = PS_L(743);
  PS_COPY_FIELDS(frame[786], frame[785], 0u, 0u, 16u, 3u);
  frame[787] = PS_L(743);
  frame[788] = frame[191];
  frame[789] = PS_L(746);
  PS_COPY_FIELDS(frame[789], frame[788], 0u, 0u, 16u, 3u);
  frame[790] = PS_L(746);
  frame[791] = PS_L(746);
  frame[792] = frame[383];
  frame[793] = PS_L(749);
  PS_COPY_FIELDS(frame[793], frame[792], 0u, 0u, 16u, 3u);
  frame[794] = PS_L(749);
  frame[795] = PS_L(749);
  frame[796] = frame[0];
  frame[797] = frame[689];
  frame[798] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[689] + frame[550]))));
  v2885 = ps_f80(rt, frame[796], frame[797], frame[798], PS_L(800));
  frame[802] = v2885;
  frame[803] = frame[802];
  frame[804] = PS_L(752);
  PS_COPY_FIELDS(frame[804], frame[803], 0u, 0u, 16u, 3u);
  frame[805] = PS_L(752);
  frame[806] = 2u;
  v2919 = ps_text_alloc(rt, 0u);
  frame[807] = v2919;
  frame[808] = 0u;
  frame[809] = PS_L(807);
  frame[810] = PS_L(755);
  PS_COPY_FIELDS(frame[810], frame[809], 0u, 0u, 16u, 3u);
  frame[811] = PS_L(755);
  frame[757] = 0u;
  frame[758] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[689] + frame[550]))));
  frame[731] = PS_L(733);
  frame[812] = frame[2];
  frame[813] = frame[731];
  frame[814] = (frame[2] + 384u);
L88:;
  if (static_cast<uint64_t>(frame[812] != frame[814]) == 0) {
    goto L90;
  }
  PS_COPY_FIELDS(frame[812], frame[813], 0u, 0u, 16u, 8u);
  frame[812] = (frame[812] + 128u);
  frame[813] = (frame[813] + 128u);
  goto L88;
L90:;
  PS_COPY_FIELDS(frame[812], frame[813], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[2];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/parseRequest");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f130(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[174] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 174, (address))
#define PS_FRAME_ARGS frame, psBase, 174
  uint64_t v45, v100, v168, v202, v234, v267, v272, v334, v468, v504, v517, v579, v646, v682;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 174;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 174, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = 4u;
  frame[9] = PS_L(5);
  frame[11] = frame[2];
  frame[13] = 2u;
  frame[12] = PS_L(14);
  frame[17] = frame[0];
  frame[16] = (frame[17] + 64u);
  frame[18] = PS_L(14);
  PS_COPY_FIELDS(frame[18], frame[16], 0u, 0u, 16u, 3u);
  v45 = ps_f1(rt, frame[11], frame[12], PS_L(20));
  frame[24] = v45;
  frame[10] = frame[24];
  frame[25] = PS_L(5);
  PS_COPY_FIELDS(frame[25], frame[10], 0u, 0u, 16u, 5u);
  frame[26] = 1u;
  frame[27] = frame[9];
  v100 = ps_f56(rt, frame[27]);
  if (static_cast<uint64_t>(v100 == 0u) == 0) {
    goto L2;
  }
  frame[26] = 0u;
  frame[28] = frame[9];
  PS_COPY_FIELDS(frame[3], frame[28], 0u, 0u, 16u, 5u);
  frame[29] = frame[3];
  goto L14;
L2:;
  frame[30] = 2u;
  frame[33] = PS_L(31);
  frame[36] = 2u;
  frame[35] = PS_L(37);
  frame[40] = frame[0];
  frame[42] = 2u;
  frame[41] = PS_L(43);
  frame[46] = 76u;
  v168 = ps_f88(rt, frame[46], PS_L(48));
  frame[50] = v168;
  frame[45] = frame[50];
  frame[51] = PS_L(43);
  PS_COPY_FIELDS(frame[51], frame[45], 0u, 0u, 16u, 3u);
  v202 = ps_f5(rt, frame[40], frame[41], PS_L(53));
  frame[55] = v202;
  frame[39] = frame[55];
  frame[56] = PS_L(37);
  PS_COPY_FIELDS(frame[56], frame[39], 0u, 0u, 16u, 3u);
  v234 = ps_f140(rt, frame[35], PS_L(58));
  frame[60] = v234;
  frame[34] = frame[60];
  frame[61] = PS_L(31);
  PS_COPY_FIELDS(frame[61], frame[34], 0u, 0u, 16u, 3u);
  frame[62] = frame[33];
  v267 = ps_f71(rt, frame[62]);
  if (v267 == 0) {
    goto L4;
  }
  frame[64] = 400u;
  v272 = ps_f35(rt, frame[64], PS_L(66));
  frame[70] = v272;
  frame[63] = frame[70];
  PS_COPY_FIELDS(frame[3], frame[63], 0u, 0u, 16u, 5u);
  frame[29] = frame[3];
  goto L14;
L4:;
  frame[71] = 4u;
  frame[76] = PS_L(72);
  frame[78] = 77u;
  frame[79] = 0u;
  frame[80] = 4u;
  frame[85] = PS_L(81);
  frame[81] = 0u;
  frame[82] = 0u;
  v334 = ps_text_alloc(rt, 0u);
  frame[83] = v334;
  frame[84] = 0u;
  frame[86] = 1u;
  frame[87] = frame[85];
  frame[88] = frame[78];
  ps_f49(rt, frame[87], frame[88]);
  frame[86] = 0u;
  frame[89] = 4u;
  frame[94] = PS_L(90);
  frame[95] = frame[85];
  frame[96] = PS_L(90);
  PS_COPY_FIELDS(frame[96], frame[95], 0u, 0u, 16u, 5u);
  frame[79] = frame[94];
  if (frame[86] == 0) {
    goto L7;
  }
  frame[86] = 0u;
  frame[97] = frame[85];
  ps_f93(rt, frame[97]);
L7:;
  frame[77] = frame[79];
  frame[98] = PS_L(72);
  PS_COPY_FIELDS(frame[98], frame[77], 0u, 0u, 16u, 5u);
  frame[99] = 1u;
  frame[100] = frame[76];
  frame[102] = frame[33];
  frame[101] = *PS_R((frame[102] + 16u));
  frame[104] = frame[33];
  v468 = ps_f70(rt, frame[104]);
  frame[103] = v468;
  ps_f50(rt, frame[100], frame[101], frame[103]);
  if (static_cast<uint64_t>(frame[1] != 443u) == 0) {
    goto L9;
  }
  frame[105] = frame[76];
  frame[106] = 46u;
  ps_f49(rt, frame[105], frame[106]);
  frame[107] = frame[76];
  frame[108] = frame[1];
  ps_f52(rt, frame[107], frame[108]);
L9:;
  frame[109] = frame[76];
  frame[111] = frame[0];
  frame[112] = (frame[111] + 64u);
  frame[110] = *PS_R((frame[112] + 16u));
  frame[115] = frame[0];
  frame[114] = (frame[115] + 64u);
  v504 = ps_f70(rt, frame[114]);
  frame[113] = v504;
  ps_f50(rt, frame[109], frame[110], frame[113]);
  frame[116] = 12u;
  frame[129] = PS_L(117);
  frame[117] = 200u;
  frame[130] = 4u;
  frame[131] = 0u;
  frame[132] = 0u;
  v517 = ps_text_alloc(rt, 0u);
  frame[133] = v517;
  frame[134] = 0u;
  frame[135] = PS_L(131);
  frame[136] = PS_L(119);
  PS_COPY_FIELDS(frame[136], frame[135], 0u, 0u, 16u, 5u);
  frame[137] = PS_L(119);
  frame[138] = 4u;
  frame[139] = 0u;
  frame[140] = 0u;
  v579 = ps_text_alloc(rt, 0u);
  frame[141] = v579;
  frame[142] = 0u;
  frame[143] = PS_L(139);
  frame[144] = PS_L(124);
  PS_COPY_FIELDS(frame[144], frame[143], 0u, 0u, 16u, 5u);
  frame[145] = PS_L(124);
  frame[128] = 0u;
  frame[146] = 1u;
  frame[147] = frame[129];
  frame[148] = 301u;
  frame[150] = 2u;
  frame[149] = PS_L(151);
  frame[154] = frame[76];
  v646 = ps_f61(rt, frame[154], PS_L(156));
  frame[158] = v646;
  frame[153] = frame[158];
  frame[159] = PS_L(151);
  PS_COPY_FIELDS(frame[159], frame[153], 0u, 0u, 16u, 3u);
  ps_f10(rt, frame[147], frame[148], frame[149]);
  frame[161] = frame[129];
  v682 = ps_f11(rt, frame[161], PS_L(163));
  frame[167] = v682;
  frame[160] = frame[167];
  PS_COPY_FIELDS(frame[3], frame[160], 0u, 0u, 16u, 5u);
  frame[29] = frame[3];
  if (frame[146] == 0) {
    goto L12;
  }
  frame[146] = 0u;
  frame[168] = (frame[129] + 112u);
  frame[169] = frame[168];
  ps_f93(rt, frame[169]);
  frame[170] = (frame[129] + 32u);
  frame[171] = frame[170];
  ps_f93(rt, frame[171]);
L12:;
  if (frame[99] == 0) {
    goto L14;
  }
  frame[99] = 0u;
  frame[172] = frame[76];
  ps_f93(rt, frame[172]);
L14:;
  if (frame[26] == 0) {
    goto L16;
  }
  frame[26] = 0u;
  frame[173] = frame[9];
  ps_f93(rt, frame[173]);
L16:;
  {
    const uint64_t psResult = frame[29];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/server/redirect_response");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f131(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[8] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  uint64_t v14, v18, v52;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 8;
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(*PS_R((frame[1] + 176u)) == 0u) != 0) {
    goto L3;
  }
  v14 = ps_f141(rt, frame[0]);
  v18 = static_cast<uint64_t>(v14 == 0u);
  if (v18 == 0) {
    goto L4;
  }
L3:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L4:;
  frame[7] = *PS_R((frame[0] + 416u));
  if (static_cast<uint64_t>(ps_s64(frame[7]) < ps_s64(frame[3])) == 0) {
    goto L7;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L7:;
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[1] + 192u))) <= ps_s64(0u)) == 0) {
    goto L9;
  }
  v52 = 1u;
  goto L10;
L9:;
  v52 = static_cast<uint64_t>(ps_s64(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[2] + 1u))))) < ps_s64(*PS_R((frame[1] + 192u))));
L10:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v52)));
  ps_fault("missing return in IR function /std/http/server/keeps_connection");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f132(Rt &rt, uint64_t a0) {
  uint64_t frame[7] = {};
#define PS_R(address) ps_resolve(rt, frame, 0, 0, (address))
#define PS_FRAME_ARGS frame, 0, 0
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 7;
  frame[0] = a0;
  frame[2] = (frame[0] + 16u);
  frame[3] = 200u;
  *PS_R(frame[2]) = frame[3];
  frame[4] = (frame[0] + 32u);
  ps_f54(rt, frame[4]);
  frame[6] = (frame[0] + 112u);
  ps_f54(rt, frame[6]);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Response/clear");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f133(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0;
  uint64_t v3;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  l2 = a2;
  l1 = a1;
  l0 = a0;
  v3 = ps_f44(rt);
  l3 = v3;
  l4 = (l0 + 16u);
  ps_f142(rt, l4, l1, l2);
  ps_f28(rt, l1, l2, l3);
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/RequestLog__te424f6147442cef6/call");
}

uint64_t ps_f134(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[60] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 60, (address))
#define PS_FRAME_ARGS frame, psBase, 60
  uint64_t v20, v31, v170, v206;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 60;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 60, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[1];
  if (static_cast<uint64_t>(ps_s64(*PS_R((frame[2] + 224u))) > ps_s64(0u)) == 0) {
    goto L8;
  }
  frame[3] = frame[1];
  v20 = static_cast<uint64_t>(ps_s64(*PS_R((frame[3] + 240u))) > ps_s64(0u));
  if (v20 == 0) {
    goto L8;
  }
  frame[4] = 4u;
  frame[9] = PS_L(5);
  frame[11] = 78u;
  frame[12] = 0u;
  frame[13] = 4u;
  frame[18] = PS_L(14);
  frame[14] = 0u;
  frame[15] = 0u;
  v31 = ps_text_alloc(rt, 0u);
  frame[16] = v31;
  frame[17] = 0u;
  frame[19] = 1u;
  frame[20] = frame[18];
  frame[21] = frame[11];
  ps_f49(rt, frame[20], frame[21]);
  frame[19] = 0u;
  frame[22] = 4u;
  frame[27] = PS_L(23);
  frame[28] = frame[18];
  frame[29] = PS_L(23);
  PS_COPY_FIELDS(frame[29], frame[28], 0u, 0u, 16u, 5u);
  frame[12] = frame[27];
  if (frame[19] == 0) {
    goto L6;
  }
  frame[19] = 0u;
  frame[30] = frame[18];
  ps_f93(rt, frame[30]);
L6:;
  frame[10] = frame[12];
  frame[31] = PS_L(5);
  PS_COPY_FIELDS(frame[31], frame[10], 0u, 0u, 16u, 5u);
  frame[32] = 1u;
  frame[33] = frame[9];
  frame[35] = frame[1];
  frame[34] = *PS_R((frame[35] + 240u));
  ps_f52(rt, frame[33], frame[34]);
  frame[36] = frame[0];
  frame[38] = 2u;
  frame[37] = PS_L(39);
  frame[42] = 79u;
  v170 = ps_f88(rt, frame[42], PS_L(44));
  frame[46] = v170;
  frame[41] = frame[46];
  frame[47] = PS_L(39);
  PS_COPY_FIELDS(frame[47], frame[41], 0u, 0u, 16u, 3u);
  frame[49] = 2u;
  frame[48] = PS_L(50);
  frame[53] = frame[9];
  v206 = ps_f61(rt, frame[53], PS_L(55));
  frame[57] = v206;
  frame[52] = frame[57];
  frame[58] = PS_L(50);
  PS_COPY_FIELDS(frame[58], frame[52], 0u, 0u, 16u, 3u);
  ps_f9(rt, frame[36], frame[37], frame[48]);
  if (frame[32] == 0) {
    goto L8;
  }
  frame[32] = 0u;
  frame[59] = frame[9];
  ps_f93(rt, frame[59]);
L8:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/server/finish_response");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f135(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[44] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 44, (address))
#define PS_FRAME_ARGS frame, psBase, 44
  uint64_t v8, v16, v79, v83, v90, v99, v162, v172, v175, v177, v179, v193, v197, v205;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 44;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 44, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = 4u;
  frame[7] = PS_L(3);
  frame[3] = 0u;
  frame[4] = 0u;
  v8 = ps_text_alloc(rt, 0u);
  frame[5] = v8;
  frame[6] = 0u;
  frame[8] = 1u;
  frame[9] = frame[0];
  frame[10] = 61u;
  v16 = ps_f76(rt, frame[9], frame[10]);
  frame[11] = v16;
  if (static_cast<uint64_t>(ps_s64(frame[11]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[8] = 0u;
  frame[12] = frame[7];
  PS_COPY_FIELDS(frame[1], frame[12], 0u, 0u, 16u, 5u);
  frame[13] = frame[1];
  goto L13;
L2:;
  frame[14] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[11] + 1u))));
L3:;
  v79 = frame[14];
  frame[15] = frame[0];
  v83 = ps_f70(rt, frame[15]);
  if (static_cast<uint64_t>(ps_s64(v79) < ps_s64(v83)) == 0) {
    goto L10;
  }
  frame[16] = frame[0];
  frame[17] = frame[14];
  v90 = ps_f143(rt, frame[16], frame[17]);
  frame[18] = v90;
  if (static_cast<uint64_t>(ps_s64(frame[18]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  frame[20] = 4u;
  frame[21] = 0u;
  frame[22] = 0u;
  v99 = ps_text_alloc(rt, 0u);
  frame[23] = v99;
  frame[24] = 0u;
  frame[19] = PS_L(21);
  PS_COPY_FIELDS(frame[1], frame[19], 0u, 0u, 16u, 5u);
  frame[13] = frame[1];
  goto L13;
L6:;
  frame[25] = frame[7];
  frame[26] = (frame[18] & UINT64_C(0xff));
  ps_f59(rt, frame[25], frame[26]);
  v162 = frame[14];
  frame[27] = frame[0];
  frame[28] = frame[14];
  frame[29] = 0u;
  frame[30] = frame[27];
  frame[31] = frame[28];
  v172 = ps_f69(rt, frame[30], frame[31]);
  if (static_cast<uint64_t>(v172 == 37u) == 0) {
    v177 = v162;
    goto L8;
  }
  v175 = v162;
  frame[29] = 3u;
  v179 = v175;
  goto L9;
L8:;
  frame[29] = 1u;
  v179 = v177;
L9:;
  frame[14] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v179 + frame[29]))));
  goto L3;
L10:;
  frame[33] = frame[7];
  frame[32] = *PS_R((frame[33] + 48u));
  frame[35] = frame[7];
  v193 = ps_f55(rt, frame[35]);
  frame[34] = v193;
  v197 = ps_f92(rt, frame[32], frame[34]);
  if (static_cast<uint64_t>(ps_s64(v197) >= ps_s64(0u)) == 0) {
    goto L12;
  }
  frame[37] = 4u;
  frame[38] = 0u;
  frame[39] = 0u;
  v205 = ps_text_alloc(rt, 0u);
  frame[40] = v205;
  frame[41] = 0u;
  frame[36] = PS_L(38);
  PS_COPY_FIELDS(frame[1], frame[36], 0u, 0u, 16u, 5u);
  frame[13] = frame[1];
  goto L13;
L12:;
  frame[8] = 0u;
  frame[42] = frame[7];
  PS_COPY_FIELDS(frame[1], frame[42], 0u, 0u, 16u, 5u);
  frame[13] = frame[1];
L13:;
  if (frame[8] == 0) {
    goto L15;
  }
  frame[8] = 0u;
  frame[43] = frame[7];
  ps_f93(rt, frame[43]);
L15:;
  {
    const uint64_t psResult = frame[13];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/urlencoded_value");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f136(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[66] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 66, (address))
#define PS_FRAME_ARGS frame, psBase, 66
  uint64_t v10, v45, v49, v57, v93, v100, v102, v114, v147, v155, v162, v164, v176, v210, v256;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 66;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 66, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  if (static_cast<uint64_t>(ps_s64(frame[2]) < ps_s64(0u)) == 0) {
    goto L2;
  }
  frame[5] = 2u;
  v10 = ps_text_alloc(rt, 0u);
  frame[6] = v10;
  frame[7] = 0u;
  frame[4] = PS_L(6);
  PS_COPY_FIELDS(frame[3], frame[4], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[3];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  frame[8] = 0u;
  frame[9] = 0u;
L3:;
  v45 = frame[8];
  frame[10] = frame[0];
  v49 = ps_f70(rt, frame[10]);
  if (static_cast<uint64_t>(ps_s64(v45) < ps_s64(v49)) == 0) {
    goto L16;
  }
  frame[11] = frame[0];
  frame[13] = 2u;
  frame[12] = PS_L(14);
  frame[17] = 80u;
  v57 = ps_f88(rt, frame[17], PS_L(19));
  frame[21] = v57;
  frame[16] = frame[21];
  frame[22] = PS_L(14);
  PS_COPY_FIELDS(frame[22], frame[16], 0u, 0u, 16u, 3u);
  frame[23] = frame[8];
  v93 = ps_f77(rt, frame[11], frame[12], frame[23]);
  frame[24] = v93;
  if (static_cast<uint64_t>(ps_s64(frame[24]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  frame[25] = frame[0];
  v100 = ps_f70(rt, frame[25]);
  v102 = v100;
  goto L7;
L6:;
  v102 = frame[24];
L7:;
  frame[26] = v102;
  frame[27] = 2u;
  frame[30] = PS_L(28);
  frame[32] = frame[0];
  frame[33] = frame[8];
  frame[34] = frame[26];
  v114 = ps_f80(rt, frame[32], frame[33], frame[34], PS_L(36));
  frame[38] = v114;
  frame[31] = frame[38];
  frame[39] = PS_L(28);
  PS_COPY_FIELDS(frame[39], frame[31], 0u, 0u, 16u, 3u);
  frame[40] = frame[30];
  v147 = ps_f71(rt, frame[40]);
  if (static_cast<uint64_t>(v147 == 0u) == 0) {
    goto L15;
  }
  frame[41] = frame[30];
  frame[42] = 61u;
  v155 = ps_f76(rt, frame[41], frame[42]);
  frame[43] = v155;
  if (static_cast<uint64_t>(ps_s64(frame[43]) < ps_s64(0u)) == 0) {
    goto L10;
  }
  frame[44] = frame[30];
  v162 = ps_f70(rt, frame[44]);
  v164 = v162;
  goto L11;
L10:;
  v164 = frame[43];
L11:;
  frame[45] = v164;
  frame[46] = 2u;
  frame[49] = PS_L(47);
  frame[51] = frame[30];
  frame[52] = 0u;
  frame[53] = frame[45];
  v176 = ps_f80(rt, frame[51], frame[52], frame[53], PS_L(55));
  frame[57] = v176;
  frame[50] = frame[57];
  frame[58] = PS_L(47);
  PS_COPY_FIELDS(frame[58], frame[50], 0u, 0u, 16u, 3u);
  frame[59] = frame[49];
  frame[60] = frame[1];
  v210 = ps_f144(rt, frame[59], frame[60]);
  if (v210 == 0) {
    goto L15;
  }
  if (static_cast<uint64_t>(frame[9] == frame[2]) == 0) {
    goto L14;
  }
  frame[61] = frame[30];
  PS_COPY_FIELDS(frame[3], frame[61], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[3];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L14:;
  frame[9] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[9] + 1u))));
L15:;
  frame[8] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[26] + 1u))));
  goto L3;
L16:;
  frame[63] = 2u;
  v256 = ps_text_alloc(rt, 0u);
  frame[64] = v256;
  frame[65] = 0u;
  frame[62] = PS_L(64);
  PS_COPY_FIELDS(frame[3], frame[62], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[3];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/urlencoded_pair_at");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f137(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
  uint64_t frame[63] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 63, (address))
#define PS_FRAME_ARGS frame, psBase, 63
  uint64_t v6, v24, v38, v59, v73, v109, v144;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 63;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 63, frame};
  frame[3] = a3;
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[4] = frame[2];
  v6 = ps_f145(rt, frame[4]);
  if (static_cast<uint64_t>(v6 == 0u) == 0) {
    goto L2;
  }
  frame[5] = frame[0];
  frame[6] = (frame[5] + 16u);
  frame[7] = 403u;
  *PS_R(frame[6]) = frame[7];
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L2:;
  frame[8] = 4u;
  frame[13] = PS_L(9);
  frame[9] = 0u;
  frame[10] = 0u;
  v24 = ps_text_alloc(rt, 0u);
  frame[11] = v24;
  frame[12] = 0u;
  frame[14] = 1u;
  frame[15] = frame[13];
  frame[17] = frame[1];
  frame[16] = *PS_R((frame[17] + 16u));
  frame[19] = frame[1];
  v38 = ps_f70(rt, frame[19]);
  frame[18] = v38;
  ps_f50(rt, frame[15], frame[16], frame[18]);
  frame[20] = frame[13];
  frame[21] = 14u;
  ps_f49(rt, frame[20], frame[21]);
  frame[22] = frame[13];
  frame[24] = frame[2];
  frame[23] = *PS_R((frame[24] + 16u));
  frame[26] = frame[2];
  v59 = ps_f70(rt, frame[26]);
  frame[25] = v59;
  ps_f50(rt, frame[22], frame[23], frame[25]);
  frame[27] = frame[13];
  frame[29] = frame[0];
  frame[28] = (frame[29] + 32u);
  frame[30] = frame[3];
  v73 = ps_f45(rt, frame[27], frame[28], frame[30]);
  frame[31] = v73;
  if (static_cast<uint64_t>(frame[31] == UINT64_C(0xfffffffffffffffe)) == 0) {
    goto L4;
  }
  frame[32] = frame[0];
  frame[33] = (frame[32] + 16u);
  frame[34] = 413u;
  *PS_R(frame[33]) = frame[34];
  goto L9;
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[31]) < ps_s64(0u)) == 0) {
    goto L6;
  }
  frame[35] = frame[0];
  frame[36] = (frame[35] + 16u);
  frame[37] = 404u;
  *PS_R(frame[36]) = frame[37];
L9:;
  if (frame[14] == 0) {
    goto L11;
  }
  frame[14] = 0u;
  frame[62] = frame[13];
  ps_f93(rt, frame[62]);
L11:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L6:;
  frame[38] = frame[0];
  frame[40] = 2u;
  frame[39] = PS_L(41);
  frame[44] = 58u;
  v109 = ps_f88(rt, frame[44], PS_L(46));
  frame[48] = v109;
  frame[43] = frame[48];
  frame[49] = PS_L(41);
  PS_COPY_FIELDS(frame[49], frame[43], 0u, 0u, 16u, 3u);
  frame[51] = 2u;
  frame[50] = PS_L(52);
  frame[55] = frame[2];
  v144 = ps_f146(rt, frame[55], PS_L(57));
  frame[59] = v144;
  frame[54] = frame[59];
  frame[60] = PS_L(52);
  PS_COPY_FIELDS(frame[60], frame[54], 0u, 0u, 16u, 3u);
  ps_f9(rt, frame[38], frame[39], frame[50]);
  if (frame[14] == 0) {
    goto L8;
  }
  frame[14] = 0u;
  frame[61] = frame[13];
  ps_f93(rt, frame[61]);
L8:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/files/serve_file");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f138(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0;
  uint64_t v3, v6, v9, v15, v27;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 7;
  l0 = a0;
  v3 = ps_f71(rt, l0);
  if (v3 == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  l2 = 0u;
L3:;
  v6 = l2;
  v9 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v6) < ps_s64(v9)) == 0) {
    goto L9;
  }
  v15 = ps_f69(rt, l0, l2);
  l6 = v15;
  if (static_cast<uint64_t>(l6 < 65u) != 0) {
    goto L7;
  }
  v27 = static_cast<uint64_t>(l6 > 90u);
  if (v27 == 0) {
    goto L8;
  }
L7:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L8:;
  l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + 1u))));
  goto L3;
L9:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/http/is_method_token");
}

uint64_t ps_f139(Rt &rt, uint64_t a0) {
  uint64_t frame[56] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 56, (address))
#define PS_FRAME_ARGS frame, psBase, 56
  uint64_t v4, v12, v45, v58, v95, v130, v146, v178;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 56;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 56, frame};
  frame[0] = a0;
  frame[1] = frame[0];
  v4 = ps_f71(rt, frame[1]);
  if (v4 == 0) {
    goto L2;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  frame[2] = frame[0];
  frame[4] = 2u;
  frame[3] = PS_L(5);
  frame[8] = 15u;
  v12 = ps_f88(rt, frame[8], PS_L(10));
  frame[12] = v12;
  frame[7] = frame[12];
  frame[13] = PS_L(5);
  PS_COPY_FIELDS(frame[13], frame[7], 0u, 0u, 16u, 3u);
  v45 = ps_f81(rt, frame[2], frame[3]);
  frame[14] = v45;
  frame[15] = 0u;
L3:;
  if (static_cast<uint64_t>(ps_s64(frame[15]) < ps_s64(frame[14])) == 0) {
    goto L9;
  }
  frame[16] = 2u;
  frame[19] = PS_L(17);
  frame[21] = frame[0];
  frame[23] = 2u;
  frame[22] = PS_L(24);
  frame[27] = 15u;
  v58 = ps_f88(rt, frame[27], PS_L(29));
  frame[31] = v58;
  frame[26] = frame[31];
  frame[32] = PS_L(24);
  PS_COPY_FIELDS(frame[32], frame[26], 0u, 0u, 16u, 3u);
  frame[33] = frame[15];
  v95 = ps_f82(rt, frame[21], frame[22], frame[33], PS_L(35));
  frame[37] = v95;
  frame[20] = frame[37];
  frame[38] = PS_L(17);
  PS_COPY_FIELDS(frame[38], frame[20], 0u, 0u, 16u, 3u);
  frame[39] = frame[19];
  frame[40] = 58u;
  v130 = ps_f76(rt, frame[39], frame[40]);
  frame[41] = v130;
  if (static_cast<uint64_t>(ps_s64(frame[41]) <= ps_s64(0u)) == 0) {
    goto L6;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(400u)));
L6:;
  frame[42] = 2u;
  frame[45] = PS_L(43);
  frame[47] = frame[19];
  frame[48] = 0u;
  frame[49] = frame[41];
  v146 = ps_f80(rt, frame[47], frame[48], frame[49], PS_L(51));
  frame[53] = v146;
  frame[46] = frame[53];
  frame[54] = PS_L(43);
  PS_COPY_FIELDS(frame[54], frame[46], 0u, 0u, 16u, 3u);
  frame[55] = frame[45];
  v178 = ps_f147(rt, frame[55]);
  if (static_cast<uint64_t>(v178 == 0u) == 0) {
    goto L8;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(400u)));
L8:;
  frame[15] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[15] + 1u))));
  goto L3;
L9:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
  ps_fault("missing return in IR function /std/http/check_header_lines");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f140(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[30] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 30, (address))
#define PS_FRAME_ARGS frame, psBase, 30
  uint64_t v5, v43, v51, v67, v134, v147;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 30;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 30, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  v5 = ps_f71(rt, frame[2]);
  if (v5 == 0) {
    goto L2;
  }
  frame[3] = frame[0];
  PS_COPY_FIELDS(frame[1], frame[3], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  frame[4] = frame[0];
  frame[5] = 0u;
  v43 = ps_f69(rt, frame[4], frame[5]);
  if (static_cast<uint64_t>(v43 == 91u) == 0) {
    goto L6;
  }
  frame[6] = frame[0];
  frame[7] = 93u;
  v51 = ps_f76(rt, frame[6], frame[7]);
  frame[8] = v51;
  if (static_cast<uint64_t>(ps_s64(frame[8]) >= ps_s64(0u)) == 0) {
    goto L5;
  }
  frame[10] = frame[0];
  frame[11] = 0u;
  frame[12] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[8] + 1u))));
  v67 = ps_f80(rt, frame[10], frame[11], frame[12], PS_L(14));
  frame[16] = v67;
  frame[9] = frame[16];
  PS_COPY_FIELDS(frame[1], frame[9], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L5:;
  frame[17] = frame[0];
  PS_COPY_FIELDS(frame[1], frame[17], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[18] = frame[0];
  frame[19] = 58u;
  v134 = ps_f76(rt, frame[18], frame[19]);
  frame[20] = v134;
  if (static_cast<uint64_t>(ps_s64(frame[20]) >= ps_s64(0u)) == 0) {
    goto L8;
  }
  frame[22] = frame[0];
  frame[23] = 0u;
  frame[24] = frame[20];
  v147 = ps_f80(rt, frame[22], frame[23], frame[24], PS_L(26));
  frame[28] = v147;
  frame[21] = frame[28];
  PS_COPY_FIELDS(frame[1], frame[21], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L8:;
  frame[29] = frame[0];
  PS_COPY_FIELDS(frame[1], frame[29], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/server/host_name");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f141(Rt &rt, uint64_t a0) {
  uint64_t frame[63] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 63, (address))
#define PS_FRAME_ARGS frame, psBase, 63
  uint64_t v9, v42, v84, v116, v124, v156, v163, v195;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 63;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 63, frame};
  frame[0] = a0;
  frame[1] = 2u;
  frame[4] = PS_L(2);
  frame[6] = frame[0];
  frame[8] = 2u;
  frame[7] = PS_L(9);
  frame[12] = 81u;
  v9 = ps_f88(rt, frame[12], PS_L(14));
  frame[16] = v9;
  frame[11] = frame[16];
  frame[17] = PS_L(9);
  PS_COPY_FIELDS(frame[17], frame[11], 0u, 0u, 16u, 3u);
  v42 = ps_f5(rt, frame[6], frame[7], PS_L(19));
  frame[21] = v42;
  frame[5] = frame[21];
  frame[22] = PS_L(2);
  PS_COPY_FIELDS(frame[22], frame[5], 0u, 0u, 16u, 3u);
  frame[24] = frame[0];
  frame[23] = (frame[24] + 208u);
  frame[25] = 72u;
  frame[26] = 0u;
  frame[27] = frame[23];
  frame[29] = 2u;
  frame[28] = PS_L(30);
  frame[33] = frame[25];
  v84 = ps_f88(rt, frame[33], PS_L(35));
  frame[37] = v84;
  frame[32] = frame[37];
  frame[38] = PS_L(30);
  PS_COPY_FIELDS(frame[38], frame[32], 0u, 0u, 16u, 3u);
  v116 = ps_f73(rt, frame[27], frame[28]);
  frame[26] = v116;
  if (frame[26] == 0) {
    goto L3;
  }
  frame[39] = frame[4];
  frame[41] = 2u;
  frame[40] = PS_L(42);
  frame[45] = 82u;
  v124 = ps_f88(rt, frame[45], PS_L(47));
  frame[49] = v124;
  frame[44] = frame[49];
  frame[50] = PS_L(42);
  PS_COPY_FIELDS(frame[50], frame[44], 0u, 0u, 16u, 3u);
  v156 = ps_f17(rt, frame[39], frame[40]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v156)));
L3:;
  frame[51] = frame[4];
  frame[53] = 2u;
  frame[52] = PS_L(54);
  frame[57] = 83u;
  v163 = ps_f88(rt, frame[57], PS_L(59));
  frame[61] = v163;
  frame[56] = frame[61];
  frame[62] = PS_L(54);
  PS_COPY_FIELDS(frame[62], frame[56], 0u, 0u, 16u, 3u);
  v195 = ps_f17(rt, frame[51], frame[52]);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(v195 == 0u))));
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/Request/allowsReuse");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f142(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {
  uint64_t frame[95] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 95, (address))
#define PS_FRAME_ARGS frame, psBase, 95
  uint64_t v6, v166, v233, v327, v393, v411, v436;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 95;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 95, frame};
  frame[2] = a2;
  frame[1] = a1;
  frame[0] = a0;
  frame[3] = 0u;
  frame[4] = UINT64_C(0xffffffffffffffff);
  frame[5] = 0u;
L1:;
  v6 = frame[5];
  frame[12] = frame[0];
  frame[13] = (frame[12] + 16u);
  frame[6] = 4u;
  frame[11] = PS_L(7);
  frame[14] = PS_L(7);
  PS_COPY_FIELDS(frame[14], frame[13], 0u, 0u, 16u, 5u);
  frame[15] = frame[0];
  if (static_cast<uint64_t>(ps_s64(v6) < ps_s64(*PS_R(((frame[15] + 16u) + 16u)))) == 0) {
    goto L19;
  }
  frame[16] = 2u;
  frame[19] = PS_L(17);
  frame[28] = frame[0];
  frame[29] = (frame[28] + 16u);
  frame[22] = 4u;
  frame[27] = PS_L(23);
  frame[30] = PS_L(23);
  PS_COPY_FIELDS(frame[30], frame[29], 0u, 0u, 16u, 5u);
  frame[32] = frame[0];
  frame[31] = (frame[32] + 16u);
  frame[33] = frame[5];
  frame[34] = *PS_R((frame[31] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[33]) < ps_s64(0u)) == 0) {
    goto L4;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L4:;
  if (static_cast<uint64_t>(ps_s64(frame[33]) >= ps_s64(frame[34])) == 0) {
    goto L6;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L6:;
  frame[35] = *PS_R((frame[31] + 48u));
  frame[36] = (frame[35] + ((frame[33] * 12u) * 16u));
  frame[21] = (frame[36] + 64u);
  v166 = ps_f68(rt, frame[21], PS_L(38));
  frame[40] = v166;
  frame[20] = frame[40];
  frame[41] = PS_L(17);
  PS_COPY_FIELDS(frame[41], frame[20], 0u, 0u, 16u, 3u);
  frame[42] = frame[19];
  frame[44] = 2u;
  frame[43] = PS_L(45);
  frame[48] = frame[1];
  frame[47] = (frame[48] + 112u);
  frame[49] = PS_L(45);
  PS_COPY_FIELDS(frame[49], frame[47], 0u, 0u, 16u, 3u);
  v233 = ps_f20(rt, frame[42], frame[43]);
  if (v233 == 0) {
    goto L18;
  }
  frame[51] = 2u;
  frame[50] = PS_L(52);
  frame[62] = frame[0];
  frame[63] = (frame[62] + 16u);
  frame[56] = 4u;
  frame[61] = PS_L(57);
  frame[64] = PS_L(57);
  PS_COPY_FIELDS(frame[64], frame[63], 0u, 0u, 16u, 5u);
  frame[66] = frame[0];
  frame[65] = (frame[66] + 16u);
  frame[67] = frame[5];
  frame[68] = *PS_R((frame[65] + 16u));
  if (static_cast<uint64_t>(ps_s64(frame[67]) < ps_s64(0u)) == 0) {
    goto L9;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L9:;
  if (static_cast<uint64_t>(ps_s64(frame[67]) >= ps_s64(frame[68])) == 0) {
    goto L11;
  }
  ps_emit("array index out of bounds\012", 26, 2);
  std::fflush(stdout);
  std::exit(3);
L11:;
  frame[69] = *PS_R((frame[65] + 48u));
  frame[70] = (frame[69] + ((frame[67] * 12u) * 16u));
  frame[55] = (frame[70] + 16u);
  v327 = ps_f68(rt, frame[55], PS_L(72));
  frame[74] = v327;
  frame[54] = frame[74];
  frame[75] = PS_L(52);
  PS_COPY_FIELDS(frame[75], frame[54], 0u, 0u, 16u, 3u);
  frame[77] = 2u;
  frame[76] = PS_L(78);
  frame[81] = frame[1];
  frame[80] = (frame[81] + 16u);
  frame[82] = PS_L(78);
  PS_COPY_FIELDS(frame[82], frame[80], 0u, 0u, 16u, 3u);
  v393 = ps_f148(rt, frame[50], frame[76]);
  frame[83] = v393;
  if (static_cast<uint64_t>(frame[83] == 2u) == 0) {
    goto L13;
  }
  frame[84] = frame[0];
  frame[85] = frame[5];
  frame[86] = frame[1];
  frame[87] = frame[2];
  ps_f13(rt, frame[84], frame[85], frame[86], frame[87]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L13:;
  if (static_cast<uint64_t>(frame[83] == 1u) == 0) {
    goto L17;
  }
  v411 = static_cast<uint64_t>(ps_s64(frame[4]) < ps_s64(0u));
  if (v411 == 0) {
    goto L17;
  }
  frame[4] = frame[5];
L17:;
  frame[3] = 1u;
L18:;
  frame[5] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((frame[5] + 1u))));
  goto L1;
L19:;
  if (static_cast<uint64_t>(ps_s64(frame[4]) >= ps_s64(0u)) == 0) {
    goto L21;
  }
  frame[88] = frame[0];
  frame[89] = frame[4];
  frame[90] = frame[1];
  frame[91] = frame[2];
  ps_f13(rt, frame[88], frame[89], frame[90], frame[91]);
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
L21:;
  frame[92] = frame[2];
  frame[93] = (frame[92] + 16u);
  if (frame[3] == 0) {
    goto L23;
  }
  v436 = 405u;
  goto L24;
L23:;
  v436 = 404u;
L24:;
  frame[94] = v436;
  *PS_R(frame[93]) = frame[94];
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return 0;
  ps_fault("missing return in IR function /std/http/Router/call");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f143(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0;
  uint64_t v5, v13;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 5;
  l1 = a1;
  l0 = a0;
  v5 = ps_f69(rt, l0, l1);
  l4 = v5;
  if (static_cast<uint64_t>(l4 == 43u) == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(32u)));
L2:;
  v13 = ps_f149(rt, l0, l1);
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(v13)));
  ps_fault("missing return in IR function /std/http/urlencoded_byte_at");
}

uint64_t ps_f144(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0, l13 = 0;
  uint64_t v4, v7, v12, v16, v18, v21, v26, v35, v39, v42, v44, v46, v50, v52;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 14;
  l1 = a1;
  l0 = a0;
  l2 = 0u;
  l3 = 0u;
L1:;
  v4 = l2;
  v7 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v4) < ps_s64(v7)) == 0) {
    goto L12;
  }
  v12 = ps_f143(rt, l0, l2);
  l7 = v12;
  if (static_cast<uint64_t>(ps_s64(l7) < ps_s64(0u)) != 0) {
    goto L5;
  }
  v16 = l3;
  v18 = ps_f70(rt, l1);
  v21 = static_cast<uint64_t>(ps_s64(v16) >= ps_s64(v18));
  if (v21 == 0) {
    goto L6;
  }
L5:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L6:;
  v26 = ps_f69(rt, l1, l3);
  if (static_cast<uint64_t>(v26 != l7) == 0) {
    goto L8;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L8:;
  l3 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l3 + 1u))));
  v35 = l2;
  v39 = ps_f69(rt, l0, l2);
  if (static_cast<uint64_t>(v39 == 37u) == 0) {
    v44 = v35;
    goto L10;
  }
  v42 = v35;
  l13 = 3u;
  v46 = v42;
  goto L11;
L10:;
  l13 = 1u;
  v46 = v44;
L11:;
  l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((v46 + l13))));
  goto L1;
L12:;
  v50 = l3;
  v52 = ps_f70(rt, l1);
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(v50 == v52))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/urlencoded_equals");
}

uint64_t ps_f145(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0, l13 = 0, l14 = 0, l15 = 0;
  uint64_t v2, v8, v14, v16, v18, v20, v27, v28, v36, v50, v55, v66, v69;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 16;
  l0 = a0;
  v2 = ps_f71(rt, l0);
  if (v2 == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  l3 = 0u;
  v8 = ps_f69(rt, l0, l3);
  if (static_cast<uint64_t>(v8 == 47u) == 0) {
    goto L4;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L4:;
  l4 = 0u;
  l5 = 0u;
L5:;
  v14 = l5;
  v16 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v14) <= ps_s64(v16)) == 0) {
    goto L23;
  }
  v18 = l5;
  v20 = ps_f70(rt, l0);
  l8 = static_cast<uint64_t>(v18 == v20);
  if (l8 == 0) {
    goto L8;
  }
  v28 = 47u;
  goto L9;
L8:;
  v27 = ps_f69(rt, l0, l5);
  v28 = v27;
L9:;
  l11 = v28;
  if (static_cast<uint64_t>(l11 == 0u) != 0) {
    goto L12;
  }
  v36 = static_cast<uint64_t>(l11 == 92u);
  if (v36 == 0) {
    goto L13;
  }
L12:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L13:;
  if (static_cast<uint64_t>(l11 == 47u) == 0) {
    goto L22;
  }
  if (static_cast<uint64_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l5 - l4)))) == 2u) == 0) {
    goto L16;
  }
  v50 = ps_f69(rt, l0, l4);
  v55 = static_cast<uint64_t>(v50 == 46u);
  goto L17;
L16:;
  v55 = 0u;
L17:;
  if (static_cast<uint64_t>(v55 != 0u) == 0) {
    goto L21;
  }
  l15 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l4 + 1u))));
  v66 = ps_f69(rt, l0, l15);
  v69 = static_cast<uint64_t>(v66 == 46u);
  if (v69 == 0) {
    goto L21;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L21:;
  l4 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l5 + 1u))));
L22:;
  l5 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l5 + 1u))));
  goto L5;
L23:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/http/files/safe_relative_path");
}

uint64_t ps_f146(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[176] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 176, (address))
#define PS_FRAME_ARGS frame, psBase, 176
  uint64_t v8, v40, v49, v81, v85, v89, v126, v158, v162, v199, v231, v235, v272, v304, v308, v345;
  uint64_t v377, v381, v418, v450, v459, v491, v495, v499, v536, v568, v572, v609, v641, v645, v679;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 176;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 176, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[0];
  frame[4] = 2u;
  frame[3] = PS_L(5);
  frame[8] = 84u;
  v8 = ps_f88(rt, frame[8], PS_L(10));
  frame[12] = v8;
  frame[7] = frame[12];
  frame[13] = PS_L(5);
  PS_COPY_FIELDS(frame[13], frame[7], 0u, 0u, 16u, 3u);
  v40 = ps_f72(rt, frame[2], frame[3]);
  if (static_cast<uint64_t>(v40 != 0u) != 0) {
    goto L3;
  }
  frame[14] = frame[0];
  frame[16] = 2u;
  frame[15] = PS_L(17);
  frame[20] = 85u;
  v49 = ps_f88(rt, frame[20], PS_L(22));
  frame[24] = v49;
  frame[19] = frame[24];
  frame[25] = PS_L(17);
  PS_COPY_FIELDS(frame[25], frame[19], 0u, 0u, 16u, 3u);
  v81 = ps_f72(rt, frame[14], frame[15]);
  v85 = static_cast<uint64_t>(v81 != 0u);
  if (v85 == 0) {
    goto L4;
  }
L3:;
  frame[27] = 86u;
  v89 = ps_f88(rt, frame[27], PS_L(29));
  frame[31] = v89;
  frame[26] = frame[31];
  PS_COPY_FIELDS(frame[1], frame[26], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L4:;
  frame[32] = frame[0];
  frame[34] = 2u;
  frame[33] = PS_L(35);
  frame[38] = 87u;
  v126 = ps_f88(rt, frame[38], PS_L(40));
  frame[42] = v126;
  frame[37] = frame[42];
  frame[43] = PS_L(35);
  PS_COPY_FIELDS(frame[43], frame[37], 0u, 0u, 16u, 3u);
  v158 = ps_f72(rt, frame[32], frame[33]);
  if (v158 == 0) {
    goto L6;
  }
  frame[45] = 88u;
  v162 = ps_f88(rt, frame[45], PS_L(47));
  frame[49] = v162;
  frame[44] = frame[49];
  PS_COPY_FIELDS(frame[1], frame[44], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L6:;
  frame[50] = frame[0];
  frame[52] = 2u;
  frame[51] = PS_L(53);
  frame[56] = 89u;
  v199 = ps_f88(rt, frame[56], PS_L(58));
  frame[60] = v199;
  frame[55] = frame[60];
  frame[61] = PS_L(53);
  PS_COPY_FIELDS(frame[61], frame[55], 0u, 0u, 16u, 3u);
  v231 = ps_f72(rt, frame[50], frame[51]);
  if (v231 == 0) {
    goto L8;
  }
  frame[63] = 90u;
  v235 = ps_f88(rt, frame[63], PS_L(65));
  frame[67] = v235;
  frame[62] = frame[67];
  PS_COPY_FIELDS(frame[1], frame[62], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L8:;
  frame[68] = frame[0];
  frame[70] = 2u;
  frame[69] = PS_L(71);
  frame[74] = 91u;
  v272 = ps_f88(rt, frame[74], PS_L(76));
  frame[78] = v272;
  frame[73] = frame[78];
  frame[79] = PS_L(71);
  PS_COPY_FIELDS(frame[79], frame[73], 0u, 0u, 16u, 3u);
  v304 = ps_f72(rt, frame[68], frame[69]);
  if (v304 == 0) {
    goto L10;
  }
  frame[81] = 92u;
  v308 = ps_f88(rt, frame[81], PS_L(83));
  frame[85] = v308;
  frame[80] = frame[85];
  PS_COPY_FIELDS(frame[1], frame[80], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L10:;
  frame[86] = frame[0];
  frame[88] = 2u;
  frame[87] = PS_L(89);
  frame[92] = 93u;
  v345 = ps_f88(rt, frame[92], PS_L(94));
  frame[96] = v345;
  frame[91] = frame[96];
  frame[97] = PS_L(89);
  PS_COPY_FIELDS(frame[97], frame[91], 0u, 0u, 16u, 3u);
  v377 = ps_f72(rt, frame[86], frame[87]);
  if (v377 == 0) {
    goto L12;
  }
  frame[99] = 94u;
  v381 = ps_f88(rt, frame[99], PS_L(101));
  frame[103] = v381;
  frame[98] = frame[103];
  PS_COPY_FIELDS(frame[1], frame[98], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L12:;
  frame[104] = frame[0];
  frame[106] = 2u;
  frame[105] = PS_L(107);
  frame[110] = 95u;
  v418 = ps_f88(rt, frame[110], PS_L(112));
  frame[114] = v418;
  frame[109] = frame[114];
  frame[115] = PS_L(107);
  PS_COPY_FIELDS(frame[115], frame[109], 0u, 0u, 16u, 3u);
  v450 = ps_f72(rt, frame[104], frame[105]);
  if (static_cast<uint64_t>(v450 != 0u) != 0) {
    goto L15;
  }
  frame[116] = frame[0];
  frame[118] = 2u;
  frame[117] = PS_L(119);
  frame[122] = 96u;
  v459 = ps_f88(rt, frame[122], PS_L(124));
  frame[126] = v459;
  frame[121] = frame[126];
  frame[127] = PS_L(119);
  PS_COPY_FIELDS(frame[127], frame[121], 0u, 0u, 16u, 3u);
  v491 = ps_f72(rt, frame[116], frame[117]);
  v495 = static_cast<uint64_t>(v491 != 0u);
  if (v495 == 0) {
    goto L16;
  }
L15:;
  frame[129] = 97u;
  v499 = ps_f88(rt, frame[129], PS_L(131));
  frame[133] = v499;
  frame[128] = frame[133];
  PS_COPY_FIELDS(frame[1], frame[128], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L16:;
  frame[134] = frame[0];
  frame[136] = 2u;
  frame[135] = PS_L(137);
  frame[140] = 98u;
  v536 = ps_f88(rt, frame[140], PS_L(142));
  frame[144] = v536;
  frame[139] = frame[144];
  frame[145] = PS_L(137);
  PS_COPY_FIELDS(frame[145], frame[139], 0u, 0u, 16u, 3u);
  v568 = ps_f72(rt, frame[134], frame[135]);
  if (v568 == 0) {
    goto L18;
  }
  frame[147] = 99u;
  v572 = ps_f88(rt, frame[147], PS_L(149));
  frame[151] = v572;
  frame[146] = frame[151];
  PS_COPY_FIELDS(frame[1], frame[146], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L18:;
  frame[152] = frame[0];
  frame[154] = 2u;
  frame[153] = PS_L(155);
  frame[158] = 100u;
  v609 = ps_f88(rt, frame[158], PS_L(160));
  frame[162] = v609;
  frame[157] = frame[162];
  frame[163] = PS_L(155);
  PS_COPY_FIELDS(frame[163], frame[157], 0u, 0u, 16u, 3u);
  v641 = ps_f72(rt, frame[152], frame[153]);
  if (v641 == 0) {
    goto L20;
  }
  frame[165] = 101u;
  v645 = ps_f88(rt, frame[165], PS_L(167));
  frame[169] = v645;
  frame[164] = frame[169];
  PS_COPY_FIELDS(frame[1], frame[164], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L20:;
  frame[171] = 13u;
  v679 = ps_f88(rt, frame[171], PS_L(173));
  frame[175] = v679;
  frame[170] = frame[175];
  PS_COPY_FIELDS(frame[1], frame[170], 0u, 0u, 16u, 3u);
  {
    const uint64_t psResult = frame[1];
    --rt.frameCount;
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/files/content_type_for");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f147(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0;
  uint64_t v3, v6, v9, v15, v28, v35;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 7;
  l0 = a0;
  v3 = ps_f71(rt, l0);
  if (v3 == 0) {
    goto L2;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L2:;
  l2 = 0u;
L3:;
  v6 = l2;
  v9 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v6) < ps_s64(v9)) == 0) {
    goto L12;
  }
  v15 = ps_f69(rt, l0, l2);
  l6 = v15;
  if (static_cast<uint64_t>(l6 <= 32u) == 0) {
    goto L6;
  }
  v28 = 1u;
  goto L7;
L6:;
  v28 = static_cast<uint64_t>(l6 >= 127u);
L7:;
  if (static_cast<uint64_t>(v28 != 0u) != 0) {
    goto L10;
  }
  v35 = static_cast<uint64_t>(l6 == 58u);
  if (v35 == 0) {
    goto L11;
  }
L10:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
L11:;
  l2 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l2 + 1u))));
  goto L3;
L12:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
  ps_fault("missing return in IR function /std/http/is_header_name");
}

uint64_t ps_f148(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t frame[34] = {};
#define PS_R(address) ps_resolve(rt, frame, psBase, 34, (address))
#define PS_FRAME_ARGS frame, psBase, 34
  uint64_t v7, v18, v51, v64, v97, v101;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 34;
  rt.frames[rt.frameCount++] = PsFrameRef{psBase, 34, frame};
  frame[1] = a1;
  frame[0] = a0;
  frame[2] = frame[1];
  frame[3] = frame[0];
  v7 = ps_f73(rt, frame[2], frame[3]);
  if (v7 == 0) {
    goto L2;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(2u)));
L2:;
  frame[4] = frame[1];
  frame[5] = 63u;
  frame[6] = 0u;
  frame[7] = frame[4];
  frame[9] = 2u;
  frame[8] = PS_L(10);
  frame[13] = frame[5];
  v18 = ps_f88(rt, frame[13], PS_L(15));
  frame[17] = v18;
  frame[12] = frame[17];
  frame[18] = PS_L(10);
  PS_COPY_FIELDS(frame[18], frame[12], 0u, 0u, 16u, 3u);
  v51 = ps_f73(rt, frame[7], frame[8]);
  frame[6] = v51;
  if (static_cast<uint64_t>(frame[6] != 0u) == 0) {
    goto L8;
  }
  frame[19] = frame[0];
  frame[20] = 53u;
  frame[21] = 0u;
  frame[22] = frame[19];
  frame[24] = 2u;
  frame[23] = PS_L(25);
  frame[28] = frame[20];
  v64 = ps_f88(rt, frame[28], PS_L(30));
  frame[32] = v64;
  frame[27] = frame[32];
  frame[33] = PS_L(25);
  PS_COPY_FIELDS(frame[33], frame[27], 0u, 0u, 16u, 3u);
  v97 = ps_f73(rt, frame[22], frame[23]);
  frame[21] = v97;
  v101 = static_cast<uint64_t>(frame[21] != 0u);
  if (v101 == 0) {
    goto L8;
  }
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(1u)));
L8:;
  --rt.frameCount;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0u)));
  ps_fault("missing return in IR function /std/http/routeMethodMatch");
#undef PS_R
#undef PS_FRAME_ARGS
}

uint64_t ps_f149(Rt &rt, uint64_t a0, uint64_t a1) {
  uint64_t l0 = 0, l1 = 0, l2 = 0, l3 = 0, l4 = 0, l5 = 0, l6 = 0, l7 = 0, l8 = 0, l9 = 0, l10 = 0, l11 = 0, l12 = 0, l13 = 0;
  uint64_t v4, v14, v16, v27, v29, v38, v40, v48;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 14;
  l1 = a1;
  l0 = a0;
  v4 = ps_f69(rt, l0, l1);
  l4 = v4;
  if (static_cast<uint64_t>(l4 != 37u) == 0) {
    goto L2;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(l4)));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L2:;
  v14 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l1 + 2u))));
  v16 = ps_f70(rt, l0);
  if (static_cast<uint64_t>(ps_s64(v14) >= ps_s64(v16)) == 0) {
    goto L4;
  }
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
L4:;
  l8 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l1 + 1u))));
  v27 = ps_f69(rt, l0, l8);
  l6 = v27;
  v29 = ps_f150(rt, l6);
  l9 = v29;
  l12 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l1 + 2u))));
  v38 = ps_f69(rt, l0, l12);
  l10 = v38;
  v40 = ps_f150(rt, l10);
  l13 = v40;
  if (static_cast<uint64_t>(ps_s64(l9) < ps_s64(0u)) != 0) {
    goto L7;
  }
  v48 = static_cast<uint64_t>(ps_s64(l13) < ps_s64(0u));
  if (v48 == 0) {
    goto L8;
  }
L7:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
L8:;
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l9 * 16u)))) + l13)))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
  ps_fault("missing return in IR function /std/http/percent_byte_at");
}

uint64_t ps_f150(Rt &rt, uint64_t a0) {
  uint64_t l0 = 0;
  uint64_t v11, v27, v43;
  if (rt.depth >= PsMaxCallDepth) {
    ps_fault("VM call stack overflow");
  }
  ++rt.depth;
  const uint64_t psBase = rt.localsTop;
  rt.localsTop = psBase + 1;
  l0 = a0;
  if (static_cast<uint64_t>(l0 >= 48u) == 0) {
    goto L4;
  }
  v11 = static_cast<uint64_t>(l0 <= 57u);
  if (v11 == 0) {
    goto L4;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l0 - 48u)))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L4:;
  if (static_cast<uint64_t>(l0 >= 65u) == 0) {
    goto L8;
  }
  v27 = static_cast<uint64_t>(l0 <= 70u);
  if (v27 == 0) {
    goto L8;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l0 - 55u)))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L8:;
  if (static_cast<uint64_t>(l0 >= 97u) == 0) {
    goto L12;
  }
  v43 = static_cast<uint64_t>(l0 <= 102u);
  if (v43 == 0) {
    goto L12;
  }
  {
    const uint64_t psResult = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>((l0 - 87u)))))));
    rt.localsTop = psBase;
    --rt.depth;
    return psResult;
  }
L12:;
  rt.localsTop = psBase;
  --rt.depth;
  return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(UINT64_C(0xffffffffffffffff))));
  ps_fault("missing return in IR function /std/http/hex_digit_value");
}

} // namespace

int main(int argc, char **argv) {
  VmHeapArenas &arenas = *new VmHeapArenas();
  Rt rt{argc, argv, 0, arenas.main().core, arenas.main().text, arenas};
  return static_cast<int>(static_cast<int32_t>(ps_f0(rt)));
}
