// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/arena.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "absl/base/attributes.h"
#include "absl/base/dynamic_annotations.h"
#include "absl/base/optimization.h"
#include "absl/base/prefetch.h"
#include "absl/container/internal/layout.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/numeric/bits.h"
#include "absl/synchronization/mutex.h"
#include "absl/types/span.h"
#include "google/protobuf/arena_alloc_result.h"
#include "google/protobuf/arena_allocation_policy.h"
#include "google/protobuf/arena_cleanup.h"
#include "google/protobuf/arena_seed.h"
#include "google/protobuf/arenaz_sampler.h"
#include "google/protobuf/memory_align.h"
#include "google/protobuf/port.h"
#include "google/protobuf/serial_arena.h"
#include "google/protobuf/string_block.h"
#include "google/protobuf/thread_safe_arena.h"


// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace internal {
namespace {

// kSentryArenaBlock is used for arenas which can be referenced pre-main. So,
// constexpr is required.
constexpr ArenaBlock kSentryArenaBlock;

ArenaBlock* SentryArenaBlock() {
  // const_cast<> is okay as kSentryArenaBlock will never be mutated.
  return const_cast<ArenaBlock*>(&kSentryArenaBlock);
}

struct SeededArenaPointerResult {
  SizedPtr mem;
  std::optional<uint32_t> alignment;
};

// If `kEnableArenaSeeding` is true, and `mem` is aligned to at least
// `kMinArenaSeedAlignment`, then the arena pointer is seeded at the beginning
// of `mem`, and we return the remainder of the block along with the alignment.
// Otherwise, we return the original `mem` and an alignment of `std::nullopt`.
SeededArenaPointerResult MaybeSeedArenaPointer(SizedPtr mem,
                                               ThreadSafeArena* parent) {
  char* block_ptr = static_cast<char*>(mem.p);
  size_t block_size = mem.n;
  std::optional<uint32_t> arena_alignment;
  if constexpr (ArenaSeedPolicy::kEnableArenaSeeding) {
    if (ArenaSeedPolicy::kMinArenaSeedAlignment.IsAligned(block_ptr)) {
      // The block may have a higher alignment than `kMinArenaSeedAlignment`.
      uint32_t alignment = EncodedArenaAlignment::AddressAlignment(
          reinterpret_cast<uintptr_t>(block_ptr));
      ABSL_DCHECK_GE(alignment, ArenaSeedPolicy::kMinArenaSeedAlignmentValue);

      std::memcpy(block_ptr, &parent, sizeof(Arena*));
      block_ptr += ArenaSeedPolicy::kArenaPtrSize;
      block_size -= ArenaSeedPolicy::kArenaPtrSize;

      arena_alignment = alignment;
    }
  }

  return SeededArenaPointerResult{{block_ptr, block_size}, arena_alignment};
}

inline size_t AllocationSize(size_t last_size, size_t start_size,
                             size_t max_size) {
  if (last_size == 0) return start_size;
  // Double the current block size, up to a limit.
  return std::min(2 * last_size, max_size);
}

template <typename Align, typename Cleanup, typename Offset>
inline size_t MinBlockSizeForAllocation(size_t n, Align align, Cleanup cleanup,
                                        Offset offset) {
  // Note that `Offset::MaxIncurredPadding()` and alignment padding conflict.
  // However, no over-aligned allocations have an internal offset, so this
  // interaction is never exercised.
  static_assert(!std::is_same_v<Align, MemoryAlign> ||
                !std::is_same_v<Offset, SerialArena::WithInternalOffset>);

  // We have no idea what the alignment of the next block will be, so we add the
  // maximum possible padding we'd need to guarantee that `n` will fit at the
  // proper alignment, irrespective of the alignment of the next block.
  n = align.Padded(n) + offset.MaxIncurredPadding();
  return n + Cleanup::MaxSize();
}

[[noreturn]]
PROTOBUF_PRESERVE_ALL PROTOBUF_NOINLINE void
MemoryAllocationFailure() noexcept {
  ABSL_LOG(FATAL) << "Failed to allocate memory.";
}

static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ >= ArenaAlignDefault{}.align(),
              "operator new does not guarantee the arena's block alignment");

SizedPtr AllocateMemory(const AllocationPolicy& policy, size_t size) {
  auto result = policy.block_alloc == nullptr
                    ? AllocateAtLeast(size)
                    : SizedPtr{policy.block_alloc(size), size};
  if (ABSL_PREDICT_FALSE(result.p == nullptr)) {
    MemoryAllocationFailure();
  }
  ABSL_DCHECK(ArenaAlignDefault{}.IsAligned(result.p));
  return result;
}

SizedPtr AllocateBlock(const AllocationPolicy* policy_ptr, size_t last_size,
                       size_t min_bytes) {
  // When arena seeding is enabled, conservatively include the size of the
  // initial arena seed, which may be added if the allocation is aligned to at
  // least `kMinArenaSeedAlignment`.
  static constexpr size_t kHeaderSize =
      ArenaSeedPolicy::kArenaPtrSize + SerialArena::kBlockHeaderSize;

  AllocationPolicy policy =
      policy_ptr != nullptr ? *policy_ptr : AllocationPolicy{};
  size_t size =
      AllocationSize(last_size, policy.start_block_size, policy.max_block_size);
  // Verify that min_bytes + kBlockHeaderSize won't overflow.
  ABSL_CHECK_LE(min_bytes, std::numeric_limits<size_t>::max() - kHeaderSize);
  size = std::max(size, kHeaderSize + min_bytes);

  return AllocateMemory(policy, size);
}

SizedPtr AllocateCleanupChunk(const AllocationPolicy* policy_ptr,
                              size_t last_size) {
  constexpr size_t kStartSize = 64;
  constexpr size_t kMaxSize = 4 << 10;
  static_assert(kStartSize % sizeof(cleanup::CleanupNode) == 0, "");

  const size_t size = AllocationSize(last_size, kStartSize, kMaxSize);
  if (policy_ptr == nullptr) return AllocateAtLeast(size);
  return AllocateMemory(*policy_ptr, size);
}

class GetDeallocator {
 public:
  explicit GetDeallocator(const AllocationPolicy* policy)
      : dealloc_(policy ? policy->block_dealloc : nullptr) {}

  void operator()(SizedPtr mem) const {
    if (dealloc_) {
      dealloc_(mem.p, mem.n);
    } else {
      internal::SizedDelete(mem.p, mem.n);
    }
  }

 private:
  void (*dealloc_)(void*, size_t);
};

size_t SerialArenaHeaderSize(const AllocationPolicy* policy) {
  // When arena seeding is enabled, conservatively include the size of the
  // initial arena seed, which may be added if the allocation is aligned to at
  // least `kMinArenaSeedAlignment`.
  return ArenaSeedPolicy::kArenaPtrSize + ThreadSafeArena::kBlockHeaderSize +
         (policy == nullptr ? 0 : ThreadSafeArena::kAllocPolicySize);
}

}  // namespace

namespace cleanup {
struct ChunkList::Chunk {
  CleanupNode* First() { return reinterpret_cast<CleanupNode*>(this + 1); }
  CleanupNode* Last() { return First() + Capacity() - 1; }
  static size_t Capacity(size_t size) {
    return (size - sizeof(Chunk)) / sizeof(CleanupNode);
  }
  size_t Capacity() const { return Capacity(size); }

  Chunk* next;
  size_t size;
  // Cleanup nodes follow.
};

void ChunkList::AddFallback(
    void* PROTOBUF_NONNULL elem,
    void (*PROTOBUF_NONNULL destructor)(void* PROTOBUF_NONNULL),
    SerialArena& arena) {
  ABSL_DCHECK_EQ(next_, limit_);
  SizedPtr mem = AllocateCleanupChunk(arena.parent_.AllocPolicy(),
                                      head_ == nullptr ? 0 : head_->size);
  arena.AddSpaceAllocated(mem.n);
  head_ = new (mem.p) Chunk{head_, mem.n};
  next_ = head_->First();
  prefetch_ptr_ = reinterpret_cast<char*>(next_);
  limit_ = next_ + Chunk::Capacity(mem.n);
  AddFromExisting(elem, destructor);
}

void ChunkList::Cleanup(const SerialArena& arena) {
  Chunk* c = head_;
  if (c == nullptr) return;
  GetDeallocator deallocator(arena.parent_.AllocPolicy());

  // Iterate backwards in order to destroy in the right order.
  CleanupNode* it = next_ - 1;
  while (true) {
    CleanupNode* first = c->First();
    // A prefetch distance of 8 here was chosen arbitrarily.
    constexpr int kPrefetchDistance = 8;
    CleanupNode* prefetch = it;
    // Prefetch the first kPrefetchDistance nodes.
    for (int i = 0; prefetch >= first && i < kPrefetchDistance;
         --prefetch, ++i) {
      prefetch->Prefetch();
    }
    // For the middle nodes, run destructor and prefetch the node
    // kPrefetchDistance after the current one.
    for (; prefetch >= first; --it, --prefetch) {
      it->Destroy();
      prefetch->Prefetch();
    }
    // Note: we could consider prefetching `next` chunk earlier.
    absl::PrefetchToLocalCacheNta(c->next);
    // Destroy the rest without prefetching.
    for (; it >= first; --it) {
      it->Destroy();
    }
    Chunk* next = c->next;
    deallocator({c, c->size});
    if (next == nullptr) return;
    c = next;
    it = c->Last();
  };
}

std::vector<void*> ChunkList::PeekForTesting() {
  std::vector<void*> ret;
  Chunk* c = head_;
  if (c == nullptr) return ret;
  // Iterate backwards to match destruction order.
  CleanupNode* it = next_ - 1;
  while (true) {
    CleanupNode* first = c->First();
    for (; it >= first; --it) {
      ret.push_back(it->elem);
    }
    c = c->next;
    if (c == nullptr) return ret;
    it = c->Last();
  };
}
}  // namespace cleanup

constexpr size_t SerialArena::NoCleanup::MaxSize() { return 0; }

constexpr size_t SerialArena::WithCleanup::MaxSize() {
  return ThreadSafeArena::kMaxCleanupNodeSize;
}

// It is guaranteed that this is constructed in `b`. IOW, this is not the first
// arena and `b` cannot be sentry.
SerialArena::SerialArena(ArenaBlock* b, ThreadSafeArena& parent,
                         std::optional<uint32_t> arena_alignment)
    : prefetch_ptr_(
          b->Pointer(kBlockHeaderSize + ThreadSafeArena::kSerialArenaSize)),
      head_{b},
      ptr_{b->Pointer(kBlockHeaderSize + ThreadSafeArena::kSerialArenaSize)},
      limit_{b->Limit()},
      space_allocated_{b->allocation_size()},
      parent_{parent} {
  ABSL_DCHECK(!b->IsSentry());
  UpdateCachedAlignments(ptr(), arena_alignment);
}

SerialArena::SerialArena(FirstSerialArena, SizedPtr mem,
                         const AllocationPolicy* policy,
                         ThreadSafeArena& parent)
    : head_{SentryArenaBlock()}, parent_(parent) {
  ABSL_DCHECK(mem.p == nullptr || ArenaAlignDefault{}.IsAligned(mem.p));
  ABSL_DCHECK(policy == nullptr || !policy->IsDefault());

  // If the user-provided block is no larger than the header, it is not suitable
  // for use as an arena block. Throw it away and allocate a block below.
  if (mem.p != nullptr && mem.n <= SerialArenaHeaderSize(policy)) {
    mem.p = nullptr;
    mem.n = 0;
  }

  // If we won't be using a user-provided block and we don't have a custom
  // allocation policy, we can delay allocation of the first block.
  if (mem.p == nullptr && policy == nullptr) {
    Init(SentryArenaBlock(), /*offset=*/0, /*allocation_size=*/0,
         /*arena_alignment=*/std::nullopt);
    return;
  }

  if (mem.p == nullptr) {
    mem = AllocateBlock(policy, 0, ThreadSafeArena::kAllocPolicySize);
  } else {
    // Set the user-owned bit in the `ThreadSafeArena`'s allocation policy.
    // Note that `TaggedAllocationPolicyPtr::set_policy` called below preserves
    // this bit.
    parent.alloc_policy_.set_is_user_owned_initial_block(true);

    if constexpr (internal::PerformDebugChecks()) {
      // Touch the user-owned block to verify that it is addressable.
      static_cast<char*>(mem.p)[0] = 0;
      static_cast<char*>(mem.p)[mem.n - 1] = 0;
    }
  }

  auto [block, arena_alignment] = MaybeSeedArenaPointer(mem, &parent_);

  ABSL_ANNOTATE_MEMORY_IS_UNINITIALIZED(block.p, block.n);
  ArenaBlock* head = new (block.p) ArenaBlock{
      nullptr, block.n, /*is_arena_seeded=*/arena_alignment.has_value()};

  // A custom allocation policy is stored immediately after the block header,
  // where `ThreadSafeArena::Reset()` expects to find it. We ensured above that
  // the block has room for it.
  size_t offset = kBlockHeaderSize;
  if (policy != nullptr) {
    void* policy_mem = head->Pointer(kBlockHeaderSize);
    ABSL_DCHECK(MemoryAlign::Of<AllocationPolicy>().IsAligned(policy_mem));
    parent.alloc_policy_.set_policy(new (policy_mem) AllocationPolicy{*policy});
    offset += ThreadSafeArena::kAllocPolicySize;
  }

  head_.store(head, std::memory_order_relaxed);
  space_allocated_.store(mem.n, std::memory_order_relaxed);
  set_range(head->Pointer(offset), head->Limit(), arena_alignment);
}

std::vector<void*> SerialArena::PeekCleanupListForTesting() {
  return cleanup_list_.PeekForTesting();
}

std::vector<void*> ThreadSafeArena::PeekCleanupListForTesting() {
  return GetSerialArena()->PeekCleanupListForTesting();
}

void SerialArena::Init(ArenaBlock* b, size_t offset, size_t allocation_size,
                       std::optional<uint32_t> arena_alignment) {
  set_range(b->Pointer(offset), b->Limit(), arena_alignment);
  head_.store(b, std::memory_order_relaxed);
  space_used_.store(0, std::memory_order_relaxed);
  space_allocated_.store(allocation_size, std::memory_order_relaxed);
  cached_block_length_ = 0;
  cached_blocks_ = nullptr;
  string_block_.store(nullptr, std::memory_order_relaxed);
  string_block_unused_.store(0, std::memory_order_relaxed);
}

SerialArena* SerialArena::New(SizedPtr mem, ThreadSafeArena& parent) {
  ThreadSafeArenaStats::RecordAllocateStats(parent.arena_stats_.MutableStats(),
                                            /*used=*/0, /*allocated=*/mem.n,
                                            /*wasted=*/0);

  auto [block, arena_alignment] = MaybeSeedArenaPointer(mem, &parent);
  ABSL_DCHECK_LE(kBlockHeaderSize + ThreadSafeArena::kSerialArenaSize, block.n);

  auto b = new (block.p) ArenaBlock{
      nullptr, block.n, /*is_arena_seeded=*/arena_alignment.has_value()};
  return new (b->Pointer(kBlockHeaderSize))
      SerialArena(b, parent, arena_alignment);
}

template <typename Deallocator>
SizedPtr SerialArena::Free(Deallocator deallocator) {
  FreeStringBlocks();

  ArenaBlock* b = head();
  SizedPtr mem = b->MemPtr();
  while (b->next) {
    b = b->next;  // We must first advance before deleting this block
    deallocator(mem);
    mem = b->MemPtr();
  }
  return mem;
}

#if defined(PROTOBUF_SMALLER_MESSAGE_LITE)

inline char* SerialArena::SeedArena(char* ptr) {
  internal::UnpoisonMemoryRegion(ptr, ArenaSeedPolicy::kArenaPtrSize);

  ThreadSafeArena* parent = &parent_;
  std::memcpy(ptr, &parent, sizeof(Arena*));
  ptr += ArenaSeedPolicy::kArenaPtrSize;
  return ptr;
}

template <bool needs_arena_ptr, typename Align, typename Cleanup,
          typename Offset>
PROTOBUF_ALWAYS_INLINE SerialArena::AllocResult<needs_arena_ptr>
SerialArena::AllocateFallback(const size_t n, const AllocationMode mode,
                              Align align, Cleanup cleanup, Offset offset) {
  switch (mode) {
    case AllocationMode::kDefault:
      return AllocateFallbackImpl<needs_arena_ptr>(n, align, cleanup, offset);
    case AllocationMode::kNoFallback:
      if constexpr (needs_arena_ptr) {
        return {nullptr, EncodedArenaAlignment::NoArena()};
      } else {
        return {nullptr};
      }
    case AllocationMode::kUnchecked:
      Unreachable();
  }
}

template <typename Align, typename Cleanup>
AllocationResult SerialArena::AllocateSlowNonMessage(const size_t n,
                                                     const AllocationMode mode,
                                                     Align align,
                                                     Cleanup cleanup) {
  char* ptr = this->ptr();

  // Non-message allocations never need an arena seed, only alignment padding.
  const size_t align_padding = align.PaddingFor(ptr);
  const size_t remainder = static_cast<size_t>(limit_ - ptr);
  // We want to check `n + align_padding <= remainder` but `n + align_padding`
  // may overflow. So we check in pieces.
  if (ABSL_PREDICT_FALSE(n > remainder || align_padding > remainder - n)) {
    return AllocateFallback</*needs_arena_ptr=*/false>(n, mode, align, cleanup,
                                                       NoInternalOffset{});
  }

  ptr += align_padding;
  ABSL_DCHECK(align.IsAligned(ptr));

  // This allocation likely crosses an alignment boundary, covering the arena
  // seed slot.
  UpdateCachedAlignments(ptr + n, /*arena_alignment=*/std::nullopt);

  Commit(ptr, n, cleanup);
  return {ptr};
}

template PROTOBUF_EXPORT_TEMPLATE_DEFINE AllocationResult
SerialArena::AllocateSlowNonMessage(size_t, AllocationMode, ArenaAlignDefault,
                                    NoCleanup);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE AllocationResult
SerialArena::AllocateSlowNonMessage(size_t, AllocationMode, MemoryAlign,
                                    NoCleanup);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE AllocationResult
SerialArena::AllocateSlowNonMessage(size_t, AllocationMode, ArenaAlignDefault,
                                    WithCleanup);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE AllocationResult
SerialArena::AllocateSlowNonMessage(size_t, AllocationMode, MemoryAlign,
                                    WithCleanup);

template <typename Offset>
MessageAllocationResult SerialArena::AllocateSlowMessage(
    const size_t n, const AllocationMode mode, Offset offset) {
  char* ptr = this->ptr();

  // True if we have an internal offset, and either we don't have an arena seed,
  // or that offset would place the internal message past the alignment limit
  // of the current arena seed.
  const bool offset_past_alignment_limit =
      offset.value() != 0 &&
      static_cast<ptrdiff_t>(offset.value()) > alignment_limit_ - ptr;

  // If we have an internal offset and are not covered by the current arena
  // seed, this is the padding required to align a new arena seed for the
  // allocation.
  const size_t offset_padding =
      offset_past_alignment_limit * offset.AlignForOffset().PaddingFor(ptr);

  // We need to place an arena seed before the allocation only if we're
  // currently in an unseeded region, or if we are allocating a message with an
  // internal offset which would cross the alignment limit. Otherwise, even
  // though this allocation is crossing an alignment boundary, it starts in a
  // seeded region.
  const bool needs_arena_seed =
      encoded_arena_alignment_.is_unseeded() || offset_past_alignment_limit;
  const size_t seed_bytes = needs_arena_seed * ArenaSeedPolicy::kArenaPtrSize;

  const size_t remainder = static_cast<size_t>(limit_ - ptr);
  // Check if n + offset_padding + seed_bytes <= remainder. However, n +
  // offset_padding + seed_bytes may overflow. So we check in pieces.
  if (ABSL_PREDICT_FALSE(n > remainder ||
                         offset_padding + seed_bytes > remainder - n)) {
    return AllocateFallback</*needs_arena_ptr=*/true>(
        n, mode, ArenaAlignDefault{}, NoCleanup{}, offset);
  }

  // Since we passed the limit check, the following pointer arithmetic can't
  // overflow.
  ptr += offset_padding;
  if (needs_arena_seed) {
    ptr = SeedArena(ptr);
  }

  // If we were in an unseeded region, we just placed an arena pointer before
  // `ptr`, and
  // `encoded_arena_alignment_ == EncodedArenaAlignment::ArenaPrefix()`, which
  // points us to that Arena* we just placed. Otherwise, if we had an arena
  // seed, then `encoded_arena_alignment_` points us to the previous seed.
  EncodedArenaAlignment alignment = encoded_arena_alignment_;

  // If we have an internal offset, the arena alignment when we don't have an
  // arena seed is the required alignment for the offset (which is larger than
  // ArenaPrefix()).
  if (offset.value() != 0 && needs_arena_seed) {
    alignment = EncodedArenaAlignment::FromAlignment(
        std::align_val_t{offset.AlignForOffset().align()});
  }

  // This allocation likely crosses an alignment boundary, covering the arena
  // seed slot.
  UpdateCachedAlignments(ptr + n, /*arena_alignment=*/std::nullopt);

  Commit(ptr, n, NoCleanup{});
  return {ptr, alignment};
}

template PROTOBUF_EXPORT_TEMPLATE_DEFINE MessageAllocationResult
SerialArena::AllocateSlowMessage(size_t, AllocationMode, NoInternalOffset);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE MessageAllocationResult
SerialArena::AllocateSlowMessage(size_t, AllocationMode, WithInternalOffset);

#endif  // PROTOBUF_SMALLER_MESSAGE_LITE

template <bool needs_arena_ptr, typename Align, typename Cleanup,
          typename Offset>
PROTOBUF_NOINLINE SerialArena::AllocResult<needs_arena_ptr>
SerialArena::AllocateFallbackImpl(size_t n, Align align, Cleanup cleanup,
                                  Offset offset) {
  static_assert(ArenaSeedPolicy::kEnableArenaSeeding || !needs_arena_ptr);
  static_assert(std::is_same_v<Align, ArenaAlignDefault> ||
                std::is_same_v<Align, MemoryAlign>);
  static_assert(std::is_same_v<Cleanup, NoCleanup> ||
                std::is_same_v<Cleanup, WithCleanup>);

  ABSL_DCHECK(align.IsAligned(n));
  AllocateNewBlock(MinBlockSizeForAllocation(n, align, cleanup, offset));
#if defined(PROTOBUF_SMALLER_MESSAGE_LITE)
  auto res = AllocateImpl<AllocationMode::kUnchecked, needs_arena_ptr>(
      n, align, cleanup, offset);
  if constexpr (needs_arena_ptr) {
    ABSL_DCHECK_EQ(res.encoded_arena_alignment.FindArena(
                       static_cast<const char*>(res.ptr) + offset.value()),
                   parent());
  }
  return res;
#else
  return AllocateImpl<AllocationMode::kUnchecked>(n, align, cleanup);
#endif
}

template PROTOBUF_EXPORT_TEMPLATE_DEFINE SerialArena::AllocResult<false>
SerialArena::AllocateFallbackImpl<false>(size_t, ArenaAlignDefault, NoCleanup,
                                         NoInternalOffset);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE SerialArena::AllocResult<false>
SerialArena::AllocateFallbackImpl<false>(size_t, MemoryAlign, NoCleanup,
                                         NoInternalOffset);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE SerialArena::AllocResult<false>
SerialArena::AllocateFallbackImpl<false>(size_t, ArenaAlignDefault, WithCleanup,
                                         NoInternalOffset);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE SerialArena::AllocResult<false>
SerialArena::AllocateFallbackImpl<false>(size_t, MemoryAlign, WithCleanup,
                                         NoInternalOffset);
#if defined(PROTOBUF_SMALLER_MESSAGE_LITE)
template PROTOBUF_EXPORT_TEMPLATE_DEFINE SerialArena::AllocResult<true>
SerialArena::AllocateFallbackImpl<true>(size_t, ArenaAlignDefault, NoCleanup,
                                        NoInternalOffset);
template PROTOBUF_EXPORT_TEMPLATE_DEFINE SerialArena::AllocResult<true>
SerialArena::AllocateFallbackImpl<true>(size_t, ArenaAlignDefault, NoCleanup,
                                        WithInternalOffset);
#endif

PROTOBUF_NOINLINE
AllocationResult SerialArena::AllocateFromStringBlockFallback() {
  ABSL_DCHECK_EQ(string_block_unused_.load(std::memory_order_relaxed), 0U);
  StringBlock* sb = string_block_.load(std::memory_order_relaxed);
  if (sb) {
    AddSpaceUsed(sb->effective_size());
  }

  StringBlock* new_sb;
  size_t size = StringBlock::NextSize(sb);
  auto res = AllocateNonMessageImpl<AllocationMode::kNoFallback>(size);
  if (res.ptr != nullptr) {
    // Correct space_used_ to avoid double counting
    AddSpaceUsed(-size);
    new_sb = StringBlock::Emplace(res.ptr, size, sb);
  } else {
    new_sb = StringBlock::New(sb);
    AddSpaceAllocated(new_sb->allocated_size());
  }
  string_block_.store(new_sb, std::memory_order_release);
  size_t unused = new_sb->effective_size() - sizeof(std::string);
  string_block_unused_.store(unused, std::memory_order_relaxed);
  return {new_sb->AtOffset(unused)};
}

void SerialArena::AllocateNewBlock(size_t n) {
  size_t used = 0;
  size_t wasted = 0;
  ArenaBlock* old_head = head();
  if (!old_head->IsSentry()) {
    // Record how much used in this block.
    used = static_cast<size_t>(ptr() - old_head->Pointer(kBlockHeaderSize));
    wasted = old_head->size - used - kBlockHeaderSize;
    AddSpaceUsed(used);
  }

  // TODO: Evaluate if pushing unused space into the cached blocks is a
  // win. In preliminary testing showed increased memory savings as expected,
  // but with a CPU regression. The regression might have been an artifact of
  // the microbenchmark.

  auto mem =
      AllocateBlock(parent_.AllocPolicy(), old_head->allocation_size(), n);
  AddSpaceAllocated(mem.n);
  ThreadSafeArenaStats::RecordAllocateStats(parent_.arena_stats_.MutableStats(),
                                            /*used=*/used,
                                            /*allocated=*/mem.n, wasted);
  auto [block, alignment] = MaybeSeedArenaPointer(mem, &parent_);
  ABSL_DCHECK_GE(block.n, kBlockHeaderSize + n);

  auto* new_head = new (block.p)
      ArenaBlock{old_head, block.n, /*is_arena_seeded=*/alignment.has_value()};
  set_range(new_head->Pointer(kBlockHeaderSize), new_head->Limit(), alignment);
  // Previous writes must take effect before writing new head.
  head_.store(new_head, std::memory_order_release);

  internal::PoisonMemoryRegion(ptr(), limit_ - ptr());
}

uint64_t SerialArena::SpaceUsed() const {
  // Note: the calculation below technically causes a race with
  // AllocateNewBlock when called from another thread (which happens in
  // ThreadSafeArena::SpaceUsed).  However, worst-case space_used_ will have
  // stale data and the calculation will incorrectly assume 100%
  // usage of the *current* block.
  // TODO Consider eliminating this race in exchange for a possible
  // performance hit on ARM (see cl/455186837).

  uint64_t space_used = 0;
  StringBlock* sb = string_block_.load(std::memory_order_acquire);
  if (sb) {
    size_t unused = string_block_unused_.load(std::memory_order_relaxed);
    space_used += sb->effective_size() - unused;
  }
  const ArenaBlock* h = head_.load(std::memory_order_acquire);
  if (h->IsSentry()) return space_used;

  const uint64_t current_block_size = h->allocation_size();
  space_used += std::min(
      static_cast<uint64_t>(
          ptr() - const_cast<ArenaBlock*>(h)->Pointer(kBlockHeaderSize)),
      current_block_size);
  return space_used + space_used_.load(std::memory_order_relaxed);
}

size_t SerialArena::FreeStringBlocks(StringBlock* string_block,
                                     size_t unused_bytes) {
  ABSL_DCHECK(string_block != nullptr);
  StringBlock* next = string_block->next();
  absl::PrefetchToLocalCacheNta(next);
  std::string* end = string_block->end();
  for (std::string* s = string_block->AtOffset(unused_bytes); s != end; ++s) {
    s->~basic_string();
  }
  size_t deallocated = StringBlock::Delete(string_block);

  while ((string_block = next) != nullptr) {
    next = string_block->next();
    absl::PrefetchToLocalCacheNta(next);
    for (std::string& s : *string_block) {
      s.~basic_string();
    }
    deallocated += StringBlock::Delete(string_block);
  }
  return deallocated;
}

// Stores arrays of void* and SerialArena* instead of linked list of
// SerialArena* to speed up traversing all SerialArena. The cost of walk is non
// trivial when there are many nodes. Separately storing "ids" minimizes cache
// footprints and more efficient when looking for matching arena.
//
// Uses absl::container_internal::Layout to emulate the following:
//
// struct SerialArenaChunk {
//   struct SerialArenaChunkHeader {
//     SerialArenaChunk* next_chunk;
//     uint32_t capacity;
//     std::atomic<uint32_t> size;
//   } header;
//   std::atomic<void*> ids[];
//   std::atomic<SerialArena*> arenas[];
// };
//
// where the size of "ids" and "arenas" is determined at runtime; hence the use
// of Layout.
struct SerialArenaChunkHeader {
  constexpr SerialArenaChunkHeader(uint32_t capacity, uint32_t size)
      : next_chunk(nullptr), capacity(capacity), size(size) {}

  ThreadSafeArena::SerialArenaChunk* next_chunk;
  uint32_t capacity;
  std::atomic<uint32_t> size;
};

class ThreadSafeArena::SerialArenaChunk {
 public:
  SerialArenaChunk(uint32_t capacity, void* me, SerialArena* serial) {
    // We use `layout`/`ids`/`arenas` local variables to avoid recomputing
    // offsets if we were to call id(i)/arena(i) repeatedly.
    const layout_type layout = Layout(capacity);
    new (layout.Pointer<kHeader>(ptr())) SerialArenaChunkHeader{capacity, 1};

    std::atomic<void*>* ids = layout.Pointer<kIds>(ptr());
    new (&ids[0]) std::atomic<void*>{me};
    for (uint32_t i = 1; i < capacity; ++i) {
      new (&ids[i]) std::atomic<void*>{nullptr};
    }

    std::atomic<SerialArena*>* arenas = layout.Pointer<kArenas>(ptr());
    new (&arenas[0]) std::atomic<SerialArena*>{serial};
    for (uint32_t i = 1; i < capacity; ++i) {
      new (&arenas[i]) std::atomic<SerialArena*>{nullptr};
    }
  }

  bool IsSentry() const { return capacity() == 0; }

  // next_chunk
  const SerialArenaChunk* next_chunk() const { return header().next_chunk; }
  SerialArenaChunk* next_chunk() { return header().next_chunk; }
  void set_next(SerialArenaChunk* next_chunk) {
    header().next_chunk = next_chunk;
  }

  // capacity
  uint32_t capacity() const { return header().capacity; }
  void set_capacity(uint32_t capacity) { header().capacity = capacity; }

  // ids: returns up to size().
  absl::Span<const std::atomic<void*>> ids() const {
    return Layout().Slice<kIds>(ptr()).first(safe_size());
  }
  absl::Span<std::atomic<void*>> ids() {
    return Layout().Slice<kIds>(ptr()).first(safe_size());
  }
  std::atomic<void*>& id(uint32_t i) {
    ABSL_DCHECK_LT(i, capacity());
    return Layout().Pointer<kIds>(ptr())[i];
  }

  // arenas: returns up to size().
  absl::Span<const std::atomic<SerialArena*>> arenas() const {
    return Layout().Slice<kArenas>(ptr()).first(safe_size());
  }
  absl::Span<std::atomic<SerialArena*>> arenas() {
    return Layout().Slice<kArenas>(ptr()).first(safe_size());
  }
  const std::atomic<SerialArena*>& arena(uint32_t i) const {
    ABSL_DCHECK_LT(i, capacity());
    return Layout().Pointer<kArenas>(ptr())[i];
  }
  std::atomic<SerialArena*>& arena(uint32_t i) {
    ABSL_DCHECK_LT(i, capacity());
    return Layout().Pointer<kArenas>(ptr())[i];
  }

  // Tries to insert {id, serial} to head chunk. Returns false if the head is
  // already full.
  //
  // Note that the updating "size", "id", "arena" is individually atomic but
  // those are not protected by a mutex. This is acceptable because concurrent
  // lookups from SpaceUsed or SpaceAllocated accept inaccuracy due to race. On
  // other paths, either race is not possible (GetSerialArenaFallback) or must
  // be prevented by users (CleanupList, Free).
  bool insert(void* me, SerialArena* serial) {
    uint32_t idx = size().fetch_add(1, std::memory_order_relaxed);
    // Bail out if this chunk is full.
    if (idx >= capacity()) {
      // Write old value back to avoid potential overflow.
      size().store(capacity(), std::memory_order_relaxed);
      return false;
    }

    id(idx).store(me, std::memory_order_relaxed);
    arena(idx).store(serial, std::memory_order_release);
    return true;
  }

  constexpr static size_t AllocSize(size_t n) { return Layout(n).AllocSize(); }

 private:
  constexpr static int kHeader = 0;
  constexpr static int kIds = 1;
  constexpr static int kArenas = 2;

  using layout_type = absl::container_internal::Layout<
      SerialArenaChunkHeader, std::atomic<void*>,
      std::atomic<SerialArena*>>::WithStaticSizes</*header*/ 1>;

  const char* ptr() const { return reinterpret_cast<const char*>(this); }
  char* ptr() { return reinterpret_cast<char*>(this); }

  SerialArenaChunkHeader& header() {
    return *layout_type::Partial().Pointer<kHeader>(ptr());
  }
  const SerialArenaChunkHeader& header() const {
    return *layout_type::Partial().Pointer<kHeader>(ptr());
  }

  std::atomic<uint32_t>& size() { return header().size; }
  const std::atomic<uint32_t>& size() const { return header().size; }

  // Returns the size capped by the capacity as fetch_add may result in a size
  // greater than capacity.
  uint32_t safe_size() const {
    return std::min(capacity(), size().load(std::memory_order_relaxed));
  }

  constexpr static layout_type Layout(size_t n) {
    return layout_type(/*ids*/ n, /*arenas*/ n);
  }
  layout_type Layout() const { return Layout(capacity()); }
};

constexpr SerialArenaChunkHeader kSentryArenaChunk = {0, 0};

ThreadSafeArena::SerialArenaChunk* ThreadSafeArena::SentrySerialArenaChunk() {
  // const_cast is okay because the sentry chunk is never mutated. Also,
  // reinterpret_cast is acceptable here as it should be identical to
  // SerialArenaChunk with zero payload. This is a necessary trick to
  // constexpr initialize kSentryArenaChunk.
  return reinterpret_cast<SerialArenaChunk*>(
      const_cast<SerialArenaChunkHeader*>(&kSentryArenaChunk));
}

alignas(kCacheAlignment) ABSL_CONST_INIT
    std::atomic<ThreadSafeArena::LifecycleId> ThreadSafeArena::lifecycle_id_{0};
#if defined(PROTOBUF_USE_DLLS) && defined(_WIN32)
ThreadSafeArena::ThreadCache& ThreadSafeArena::thread_cache() {
  static PROTOBUF_THREAD_LOCAL ThreadCache thread_cache;
  return thread_cache;
}
#else
PROTOBUF_CONSTINIT PROTOBUF_THREAD_LOCAL
    ThreadSafeArena::ThreadCache ThreadSafeArena::thread_cache_;
#endif

ThreadSafeArena::ThreadSafeArena()
    : first_arena_(FirstSerialArena{}, SizedPtr{nullptr, 0}, /*policy=*/nullptr,
                   *this) {
  Init();
}

ThreadSafeArena::ThreadSafeArena(char* mem, size_t size)
    : first_arena_(FirstSerialArena{}, SizedPtr{mem, size}, /*policy=*/nullptr,
                   *this) {
  Init();
}

ThreadSafeArena::ThreadSafeArena(void* mem, size_t size,
                                 const AllocationPolicy& policy)
    : first_arena_(FirstSerialArena{}, SizedPtr{mem, size},
                   policy.IsDefault() ? nullptr : &policy, *this) {
  Init();
}

uint64_t ThreadSafeArena::GetNextLifeCycleId() {
  ThreadCache& tc = thread_cache();
  uint64_t id = tc.next_lifecycle_id;
  constexpr uint64_t kInc = ThreadCache::kPerThreadIds;
  if (ABSL_PREDICT_FALSE((id & (kInc - 1)) == 0)) {
    // On platforms that don't support uint64_t atomics we can certainly not
    // afford to increment by large intervals and expect uniqueness due to
    // wrapping, hence we only add by 1.
    id = lifecycle_id_.fetch_add(1, std::memory_order_relaxed) * kInc;
  }
  tc.next_lifecycle_id = id + 1;
  return id;
}

// We assume that #threads / arena is bimodal; i.e. majority small ones are
// single threaded but some big ones are highly concurrent. To balance between
// memory overhead and minimum pointer chasing, we start with few entries and
// exponentially (4x) grow with a limit (255 entries). Note that parameters are
// picked for x64 architectures as hint and the actual size is calculated by
// Layout.
ThreadSafeArena::SerialArenaChunk* ThreadSafeArena::NewSerialArenaChunk(
    uint32_t prev_capacity, void* id, SerialArena* serial) {
  constexpr size_t kMaxBytes = 4096;  // Can hold up to 255 entries.
  constexpr size_t kGrowthFactor = 4;
  constexpr size_t kHeaderSize = SerialArenaChunk::AllocSize(0);
  constexpr size_t kEntrySize = SerialArenaChunk::AllocSize(1) - kHeaderSize;

  // On x64 arch: {4, 16, 64, 256, 256, ...} * 16.
  size_t prev_bytes = SerialArenaChunk::AllocSize(prev_capacity);
  size_t next_bytes = std::min(kMaxBytes, prev_bytes * kGrowthFactor);
  uint32_t next_capacity =
      static_cast<uint32_t>(next_bytes - kHeaderSize) / kEntrySize;
  // Growth based on bytes needs to be adjusted by AllocSize.
  next_bytes = SerialArenaChunk::AllocSize(next_capacity);

  // If we allocate bigger memory than requested, we should expand
  // size to use that extra space, and add extra entries permitted
  // by the extra space.
  SizedPtr mem = AllocateAtLeast(next_bytes);
  next_capacity = static_cast<uint32_t>(mem.n - kHeaderSize) / kEntrySize;
  ABSL_DCHECK_LE(SerialArenaChunk::AllocSize(next_capacity), mem.n);
  return new (mem.p) SerialArenaChunk{next_capacity, id, serial};
}

// Tries to reserve an entry by atomic fetch_add. If the head chunk is already
// full (size >= capacity), acquires the mutex and adds a new head.
void ThreadSafeArena::AddSerialArena(void* id, SerialArena* serial) {
  SerialArenaChunk* head = head_.load(std::memory_order_acquire);
  // Fast path without acquiring mutex.
  if (!head->IsSentry() && head->insert(id, serial)) {
    return;
  }

  // Slow path with acquiring mutex.
  absl::MutexLock lock(mutex_);

  // Refetch and if someone else installed a new head, try allocating on that!
  SerialArenaChunk* new_head = head_.load(std::memory_order_acquire);
  if (new_head != head) {
    if (new_head->insert(id, serial)) return;
    // Update head to link to the latest one.
    head = new_head;
  }

  new_head = NewSerialArenaChunk(head->capacity(), id, serial);
  new_head->set_next(head);

  // Use "std::memory_order_release" to make sure prior stores are visible after
  // this one.
  head_.store(new_head, std::memory_order_release);
}

void ThreadSafeArena::UnpoisonAllArenaBlocks() const {
  VisitSerialArena([](const SerialArena* serial) {
    for (const auto* b = serial->head(); b != nullptr && !b->IsSentry();
         b = b->next) {
      SizedPtr mem = const_cast<ArenaBlock*>(b)->MemPtr();
      internal::UnpoisonMemoryRegion(mem.p, mem.n);
    }
  });
}

void ThreadSafeArena::Init() {
  tag_and_id_ = GetNextLifeCycleId();
  arena_stats_ = Sample();
  head_.store(SentrySerialArenaChunk(), std::memory_order_relaxed);
  first_owner_ = &thread_cache();

  // Record allocation for the first block that was either user-provided or
  // newly allocated.
  ThreadSafeArenaStats::RecordAllocateStats(
      arena_stats_.MutableStats(),
      /*used=*/0,
      /*allocated=*/first_arena_.SpaceAllocated(),
      /*wasted=*/0);

  CacheSerialArena(&first_arena_);
}

ThreadSafeArena::~ThreadSafeArena() {
  // Have to do this in a first pass, because some of the destructors might
  // refer to memory in other blocks.
  CleanupList();

  auto mem = Free();
  if (alloc_policy_.is_user_owned_initial_block()) {
    // Unpoison the initial block, now that it's going back to the user.
    internal::UnpoisonMemoryRegion(mem.p, mem.n);
  } else if (mem.n > 0) {
    GetDeallocator(alloc_policy_.get())(mem);
  }
}

SizedPtr ThreadSafeArena::Free() {
  auto deallocator = GetDeallocator(alloc_policy_.get());

  WalkSerialArenaChunk([&](SerialArenaChunk* chunk) {
    absl::Span<std::atomic<SerialArena*>> span = chunk->arenas();
    // Walks arenas backward to handle the first serial arena the last. Freeing
    // in reverse-order to the order in which objects were created may not be
    // necessary to Free and we should revisit this. (b/247560530)
    for (auto it = span.rbegin(); it != span.rend(); ++it) {
      SerialArena* serial = it->load(std::memory_order_relaxed);
      ABSL_DCHECK_NE(serial, nullptr);
      // Always frees the first block of "serial" as it cannot be user-provided.
      SizedPtr mem = serial->Free(deallocator);
      ABSL_DCHECK_NE(mem.p, nullptr);
      deallocator(mem);
    }

    // Delete the chunk as we're done with it.
    internal::SizedDelete(chunk,
                          SerialArenaChunk::AllocSize(chunk->capacity()));
  });

  // The first block of the first arena is special and let the caller handle it.
  return first_arena_.Free(deallocator);
}

uint64_t ThreadSafeArena::Reset() {
  const size_t space_allocated = SpaceAllocated();

  // Have to do this in a first pass, because some of the destructors might
  // refer to memory in other blocks.
  CleanupList();
  // Reset the first arena's cleanup list.
  first_arena_.cleanup_list_ = cleanup::ChunkList();

  // Discard all blocks except the first one. Whether it is user-provided or
  // allocated, always reuse the first block for the first arena.
  auto mem = Free();

  // Reset the first arena with the first block. This avoids redundant
  // free / allocation and re-allocating for AllocationPolicy. Adjust offset if
  // we need to preserve alloc_policy_.
  if (alloc_policy_.is_user_owned_initial_block() ||
      alloc_policy_.get() != nullptr) {
    size_t offset = alloc_policy_.get() == nullptr
                        ? kBlockHeaderSize
                        : kBlockHeaderSize + kAllocPolicySize;
    auto [block, arena_alignment] = MaybeSeedArenaPointer(mem, this);
    ABSL_ANNOTATE_MEMORY_IS_UNINITIALIZED(static_cast<char*>(block.p) + offset,
                                          block.n - offset);
    auto* arena_block = new (block.p) ArenaBlock{
        nullptr, block.n, /*is_arena_seeded=*/arena_alignment.has_value()};
    first_arena_.Init(arena_block, offset, /*allocation_size=*/mem.n,
                      arena_alignment);
  } else {
    first_arena_.Init(SentryArenaBlock(), /*offset=*/0, /*allocation_size=*/0,
                      /*arena_alignment=*/std::nullopt);
  }

  // Since the first block and potential alloc_policy on the first block is
  // preserved, this can be initialized by Init().
  Init();

  return space_allocated;
}

AllocationResult ThreadSafeArena::AllocateAlignedWithCleanup(
    size_t n, size_t align, void (*destructor)(void*)) {
  ABSL_DCHECK_GE(align, internal::ArenaAlignDefault{}.align());
  ABSL_DCHECK(internal::ArenaAlignAs(align).IsAligned(n));

  SerialArena* arena;
  if (ABSL_PREDICT_TRUE(GetSerialArenaFast(&arena))) {
    return arena->AllocateNonMessageImpl<SerialArena::AllocationMode::kDefault>(
        n, ArenaAlignAs(align), SerialArena::WithCleanup{destructor});
  } else {
    return AllocateAlignedWithCleanupFallback(n, align, destructor);
  }
}

void ThreadSafeArena::AddCleanup(void* elem, void (*cleanup)(void*)) {
  GetSerialArena()->AddCleanup(elem, cleanup);
}

SerialArena* ThreadSafeArena::GetSerialArenaSlow() {
  return GetSerialArenaFallback(0);
}

PROTOBUF_NOINLINE
AllocationResult ThreadSafeArena::AllocateAlignedWithCleanupFallback(
    size_t n, size_t align, void (*destructor)(void*)) {
  size_t min_block_size = MinBlockSizeForAllocation(
      n, ArenaAlignAs(align), SerialArena::WithCleanup{destructor},
      SerialArena::NoInternalOffset{});
  return GetSerialArenaFallback(min_block_size)
      ->AllocateNonMessageImpl<SerialArena::AllocationMode::kDefault>(
          n, ArenaAlignAs(align), SerialArena::WithCleanup{destructor});
}

PROTOBUF_NOINLINE
AllocationResult ThreadSafeArena::AllocateFromStringBlock() {
  return GetSerialArena()->AllocateFromStringBlock();
}

template <typename Callback>
void ThreadSafeArena::WalkConstSerialArenaChunk(Callback fn) const {
  const SerialArenaChunk* chunk = head_.load(std::memory_order_acquire);

  for (; !chunk->IsSentry(); chunk = chunk->next_chunk()) {
    // Prefetch the next chunk.
    absl::PrefetchToLocalCache(chunk->next_chunk());
    fn(chunk);
  }
}

template <typename Callback>
void ThreadSafeArena::WalkSerialArenaChunk(Callback fn) {
  // By omitting an Acquire barrier we help the sanitizer that any user code
  // that doesn't properly synchronize Reset() or the destructor will throw a
  // TSAN warning.
  SerialArenaChunk* chunk = head_.load(std::memory_order_relaxed);

  while (!chunk->IsSentry()) {
    // Cache next chunk in case this chunk is destroyed.
    SerialArenaChunk* next_chunk = chunk->next_chunk();
    // Prefetch the next chunk.
    absl::PrefetchToLocalCache(next_chunk);
    fn(chunk);
    chunk = next_chunk;
  }
}

template <typename Callback>
void ThreadSafeArena::VisitSerialArena(Callback fn) const {
  // In most cases, arenas are single-threaded and "first_arena_" should be
  // sufficient.
  fn(&first_arena_);

  WalkConstSerialArenaChunk([&fn](const SerialArenaChunk* chunk) {
    for (const auto& each : chunk->arenas()) {
      const SerialArena* serial = each.load(std::memory_order_acquire);
      // It is possible that newly added SerialArena is not updated although
      // size was. This is acceptable for SpaceAllocated and SpaceUsed.
      if (serial == nullptr) continue;
      fn(serial);
    }
  });
}

uint64_t ThreadSafeArena::SpaceAllocated() const {
  uint64_t space_allocated = 0;
  VisitSerialArena([&space_allocated](const SerialArena* serial) {
    space_allocated += serial->SpaceAllocated();
  });
  return space_allocated;
}

uint64_t ThreadSafeArena::SpaceUsed() const {
  // `first_arena_` doesn't have kSerialArenaSize overhead, so adjust it here.
  uint64_t space_used = kSerialArenaSize;
  VisitSerialArena([&space_used](const SerialArena* serial) {
    // SerialArena on chunks directly allocated from the block and needs to be
    // subtracted from SpaceUsed.
    space_used += serial->SpaceUsed() - kSerialArenaSize;
  });
  return space_used - (alloc_policy_.get() ? sizeof(AllocationPolicy) : 0);
}

PROTOBUF_NOINLINE MessageAllocationResult
ThreadSafeArena::AllocateMessageFallback(size_t n) {
  size_t min_block_size = MinBlockSizeForAllocation(
      n, ArenaAlignDefault{}, SerialArena::NoCleanup{},
      SerialArena::NoInternalOffset{});
  return GetSerialArenaFallback(min_block_size)
      ->AllocateMessageImpl<SerialArena::AllocationMode::kDefault>(n);
}

PROTOBUF_NOINLINE MessageAllocationResult
ThreadSafeArena::AllocateWithInternalOffsetFallback(size_t n, uint32_t offset) {
  size_t min_block_size = MinBlockSizeForAllocation(
      n, ArenaAlignDefault{}, SerialArena::NoCleanup{},
      SerialArena::WithInternalOffset{offset});
  return GetSerialArenaFallback(min_block_size)
      ->AllocateMessageImpl<SerialArena::AllocationMode::kDefault>(
          n, SerialArena::WithInternalOffset{offset});
}

template <AllocationClient alloc_client>
PROTOBUF_NOINLINE AllocationResult
ThreadSafeArena::AllocateDefaultAlignedFallback(size_t n) {
  size_t min_block_size = MinBlockSizeForAllocation(
      n, ArenaAlignDefault{}, SerialArena::NoCleanup{},
      SerialArena::NoInternalOffset{});
  return GetSerialArenaFallback(min_block_size)
      ->AllocateDefaultAligned<alloc_client>(n);
}

template AllocationResult ThreadSafeArena::AllocateDefaultAlignedFallback<
    AllocationClient::kDefault>(size_t);
template AllocationResult ThreadSafeArena::AllocateDefaultAlignedFallback<
    AllocationClient::kArray>(size_t);

PROTOBUF_NOINLINE AllocationResult
ThreadSafeArena::AllocateOverAlignedFallback(size_t n, size_t align) {
  size_t min_block_size = MinBlockSizeForAllocation(
      n, ArenaAlignAs(align), SerialArena::NoCleanup{},
      SerialArena::NoInternalOffset{});
  return GetSerialArenaFallback(min_block_size)
      ->AllocateNonMessageImpl<SerialArena::AllocationMode::kDefault>(
          n, ArenaAlignAs(align));
}

void ThreadSafeArena::CleanupList() {
  if constexpr (HasMemoryPoisoning()) {
    UnpoisonAllArenaBlocks();
  }

  WalkSerialArenaChunk([](SerialArenaChunk* chunk) {
    absl::Span<std::atomic<SerialArena*>> span = chunk->arenas();
    // Walks arenas backward to handle the first serial arena the last.
    // Destroying in reverse-order to the construction is often assumed by users
    // and required not to break inter-object dependencies. (b/247560530)
    for (auto it = span.rbegin(); it != span.rend(); ++it) {
      SerialArena* serial = it->load(std::memory_order_relaxed);
      ABSL_DCHECK_NE(serial, nullptr);
      serial->CleanupList();
    }
  });
  // First arena must be cleaned up last. (b/247560530)
  first_arena_.CleanupList();
}

PROTOBUF_NOINLINE
SerialArena* ThreadSafeArena::GetSerialArenaFallback(size_t n) {
  void* const id = &thread_cache();
  if (id == first_owner_) {
    CacheSerialArena(&first_arena_);
    return &first_arena_;
  }

  // Search matching SerialArena.
  SerialArena* serial = nullptr;
  WalkConstSerialArenaChunk([&serial, id](const SerialArenaChunk* chunk) {
    absl::Span<const std::atomic<void*>> ids = chunk->ids();
    for (uint32_t i = 0; i < ids.size(); ++i) {
      if (ids[i].load(std::memory_order_relaxed) == id) {
        serial = chunk->arena(i).load(std::memory_order_relaxed);
        ABSL_DCHECK_NE(serial, nullptr);
        break;
      }
    }
  });

  if (!serial) {
    // This thread doesn't have any SerialArena, which also means it doesn't
    // have any blocks yet.  So we'll allocate its first block now. It must be
    // big enough to host SerialArena and the pending request.
    serial = SerialArena::New(
        AllocateBlock(alloc_policy_.get(), 0, n + kSerialArenaSize), *this);

    AddSerialArena(id, serial);
  }

  CacheSerialArena(serial);
  return serial;
}

}  // namespace internal

internal::MessageAllocationResult Arena::AllocateMessageImpl(size_t n) {
  return impl_.AllocateMessage(n);
}

internal::MessageAllocationResult Arena::AllocateWithInternalOffset(
    size_t n, uint32_t offset) {
  return impl_.AllocateWithInternalOffset(n, offset);
}

internal::AllocationResult Arena::AllocateDefaultAligned(size_t n) {
  return impl_.AllocateDefaultAligned(n);
}

internal::AllocationResult Arena::AllocateOverAligned(size_t n, size_t align) {
  ABSL_DCHECK(internal::ArenaAlignAs(align).IsAligned(n));
  return impl_.AllocateOverAligned(n, align);
}

internal::AllocationResult Arena::AllocateDefaultAlignedForArray(size_t n) {
  return impl_.AllocateDefaultAligned<internal::AllocationClient::kArray>(n);
}

internal::AllocationResult Arena::AllocateAlignedWithCleanup(
    size_t n, size_t align,
    void (*PROTOBUF_NONNULL destructor)(void* PROTOBUF_NONNULL)) {
  return impl_.AllocateAlignedWithCleanup(n, align, destructor);
}

std::vector<void*> Arena::PeekCleanupListForTesting() {
  return impl_.PeekCleanupListForTesting();
}

}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
