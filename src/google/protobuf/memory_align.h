// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// `MemoryAlign` contains a single `align` data member and provides
// the below functions which operate on the given alignment.
//
//   Ceil(size_t n)      - rounds `n` up to the nearest `align` boundary.
//   Floor(size_t n)     - rounds `n` down to the nearest `align` boundary.
//   Padded(size_t n)    - returns the unaligned size to align 'n' bytes. (1)

//   Ceil(T* P)          - rounds `p` up to the nearest `align` boundary. (2)
//   IsAligned(size_t n) - returns true if `n` is aligned to `align`
//   IsAligned(T* p)     - returns true if `p` is aligned to `align`
//   CheckAligned(T* p)  - returns `p`. Checks alignment of `p` in debug.
//
// 1) `Padded(n)` returns the minimum size needed to align an object of size 'n'
//    into a memory area that is default aligned. For example, allocating 'n'
//    bytes aligned at 32 bytes requires a size of 'n + 32 - 8' to align at 32
//    bytes for any 8 byte boundary.
//
// 2) There is an optimized `CeilDefaultAligned(T*)` method which is equivalent
//    to `Ceil(ArenaAlignDefault{}.CheckAlign(p))` but more efficiently
//    implemented as a 'check only' for MemoryAlign.
//
// These classes allow for generic arena logic using 'alignment policies'.
//
// For example:
//
//  template <Align>
//  void* NaiveAlloc(size_t n, Align align) {
//    ABSL_DCHECK(align.IsAligned(n));
//    const size_t required = align.Padded(n);
//    if (required <= static_cast<size_t>(ptr_ - limit_)) {
//      uint8_t* ptr = align.CeilDefaultAligned(ptr_);
//      ptr_ = ptr + n;
//      return ptr;
//    }
//    return nullptr;
//  }
//
//  void CallSites() {
//    void *p1 = NaiveAlloc(n, ArenaAlignDefault());
//    void *p2 = NaiveAlloc(n, ArenaAlignAs(32));
//  }
//
#ifndef GOOGLE_PROTOBUF_MEMORY_ALIGN_H__
#define GOOGLE_PROTOBUF_MEMORY_ALIGN_H__

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "absl/log/absl_check.h"
#include "absl/numeric/bits.h"

namespace google {
namespace protobuf {
namespace internal {

template <typename AlignT>
struct MemoryAlignImpl {
  static constexpr size_t kMinArenaAlignment = 8;

  AlignT align_val;

  constexpr size_t align() const {
    if constexpr (std::is_integral_v<AlignT>) {
      return align_val;
    } else {
      return align_val.value;
    }
  }

  constexpr explicit MemoryAlignImpl(AlignT align_val) : align_val(align_val) {
    ABSL_DCHECK(absl::has_single_bit(align()))
        << "Alignment not a power of 2: " << align();
  }

  constexpr bool IsAligned(size_t n) const { return (n & (align() - 1)) == 0U; }

  template <typename T>
  bool IsAligned(T* ptr) const {
    return (reinterpret_cast<uintptr_t>(ptr) & (align() - 1)) == 0U;
  }

  constexpr size_t Ceil(size_t n) const {
    return (n + align() - 1) & ~(align() - 1);
  }
  constexpr size_t Floor(size_t n) const { return (n & ~(align() - 1)); }

  constexpr size_t Padded(size_t n) const;

  template <typename T>
  T* Ceil(T* ptr) const {
    uintptr_t intptr = reinterpret_cast<uintptr_t>(ptr);
    return reinterpret_cast<T*>((intptr + align() - 1) & ~(align() - 1));
  }

  template <typename T>
  T* Floor(T* ptr) const {
    return reinterpret_cast<T*>(Floor(reinterpret_cast<uintptr_t>(ptr)));
  }

  constexpr size_t CeilDefaultAligned(size_t n) const;

  template <typename T>
  T* CeilDefaultAligned(T* ptr) const;

  constexpr size_t ModDefaultAligned(size_t n) const;

  template <typename T>
  size_t ModDefaultAligned(T* ptr) const;

  // Returns the number of bytes that must be added to the default-aligned `n`
  // to make it aligned, i.e. `Ceil(n) - n`.
  constexpr size_t PaddingFor(size_t n) const {
    //   Ceil(n) - n
    // = Mod(-n)
    // = Mod(~n + 1).
    // Note: since `n` is default-aligned, so is `~n + 1`.
    return ModDefaultAligned(~n + 1);
  }

  template <typename T>
  size_t PaddingFor(T* ptr) const {
    return PaddingFor(reinterpret_cast<uintptr_t>(ptr));
  }

  // Rounds `ptr` up to the nearest `align` boundary, or returns `limit` if that
  // boundary is past `limit`. Unlike `std::min(Ceil(ptr), limit)`, this never
  // overflows. Requires `ptr <= limit`, and
  // `ArenaAlignDefault{}.IsAligned(ptr)`.
  template <typename T>
  T* CeilOrLimit(T* ptr, T* limit) const {
    ABSL_DCHECK_LE(ptr, limit);
    // Compute in bytes, whatever the type of `T`.
    const uintptr_t ptr_val = reinterpret_cast<uintptr_t>(ptr);
    const uintptr_t limit_val = reinterpret_cast<uintptr_t>(limit);
    const size_t padding = PaddingFor(ptr_val);
    return padding >= limit_val - ptr_val
               ? limit
               : reinterpret_cast<T*>(ptr_val + padding);
  }

  // Address sanitizer enabled alignment check
  template <typename T>
  T* CheckAligned(T* ptr) const {
    ABSL_DCHECK(IsAligned(ptr));
    return ptr;
  }
};

struct ArenaAlignDefault : MemoryAlignImpl<std::integral_constant<size_t, 8>> {
  static constexpr size_t kAlign = 8;
  constexpr ArenaAlignDefault() : MemoryAlignImpl{{}} {}

  constexpr size_t CeilDefaultAligned(size_t n) const {
    ABSL_DCHECK(IsAligned(n));
    return n;
  }

  template <typename T>
  constexpr T* CeilDefaultAligned(T* ptr) const {
    ABSL_DCHECK(IsAligned(ptr));
    return ptr;
  }

  constexpr size_t ModDefaultAligned(size_t n) const {
    ABSL_DCHECK(IsAligned(n));
    return 0;
  }

  template <typename T>
  constexpr size_t ModDefaultAligned(T* ptr) const {
    ABSL_DCHECK(IsAligned(ptr));
    return 0;
  }

  constexpr size_t PaddingFor(size_t n) const {
    ABSL_DCHECK(IsAligned(n));
    return 0;
  }

  template <typename T>
  constexpr size_t PaddingFor(T* ptr) const {
    ABSL_DCHECK(IsAligned(ptr));
    return 0;
  }
};

struct MemoryAlign : MemoryAlignImpl<size_t> {
  constexpr explicit MemoryAlign(size_t align) : MemoryAlignImpl{align} {}

  template <typename T>
  static constexpr MemoryAlign Of() {
    return MemoryAlign{alignof(T)};
  }
};

constexpr MemoryAlign ArenaAlignAs(size_t align) {
  ABSL_DCHECK_GE(align, MemoryAlign::kMinArenaAlignment)
      << "Alignment less than the minimum arena alignment";
  return MemoryAlign{align};
}

template <typename AlignT>
constexpr size_t MemoryAlignImpl<AlignT>::Padded(size_t n) const {
  ABSL_DCHECK(ArenaAlignDefault{}.IsAligned(align()))
      << "`Padded` is only meant to be used for arena allocations with an "
         "alignment >= `kMinArenaAlignment`.";
  ABSL_DCHECK(ArenaAlignDefault{}.IsAligned(n));
  return n + align() - ArenaAlignDefault{}.align();
}

template <typename AlignT>
constexpr size_t MemoryAlignImpl<AlignT>::CeilDefaultAligned(size_t n) const {
  ABSL_DCHECK(ArenaAlignDefault{}.IsAligned(n));
  return Ceil(n);
}

template <typename AlignT>
template <typename T>
inline T* MemoryAlignImpl<AlignT>::CeilDefaultAligned(T* ptr) const {
  ABSL_DCHECK(ArenaAlignDefault{}.IsAligned(ptr));
  return Ceil(ptr);
}

template <typename AlignT>
constexpr size_t MemoryAlignImpl<AlignT>::ModDefaultAligned(size_t n) const {
  ABSL_DCHECK(ArenaAlignDefault{}.IsAligned(n));
  return n & (align() - 1);
}

template <typename AlignT>
template <typename T>
inline size_t MemoryAlignImpl<AlignT>::ModDefaultAligned(T* ptr) const {
  return ModDefaultAligned(reinterpret_cast<uintptr_t>(ptr));
}

}  // namespace internal
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_MEMORY_ALIGN_H__
