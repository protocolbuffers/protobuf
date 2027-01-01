// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef UPB_MINI_DESCRIPTOR_INTERNAL_CURSOR_H_
#define UPB_MINI_DESCRIPTOR_INTERNAL_CURSOR_H_

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Must be last.
#include "upb/port/def.inc"

// upb_MdCursor: a fail-closed, bounds-checked view over a MiniDescriptor byte
// range. The MiniDescriptor decoders (messages, maps, message sets, extensions,
// and enums) advance only through this cursor instead of threading a raw
// `const char* ptr` and comparing it against an `end` pointer. The Base92
// varint helper still reads raw pointers, but only within the cursor's
// [ptr, end) bounds.
//
// Invariants, established by upb_MdCursor_Init() and preserved by every
// operation below:
//   begin <= ptr <= end
//   [begin, end) is exactly the caller-supplied range
// A NULL input pointer is only accepted for a zero-length range; a NULL
// pointer with a non-zero length is rejected instead of being dereferenced.
typedef struct {
  const char* begin;
  const char* ptr;
  const char* end;
} upb_MdCursor;

// Initializes |c| over the range [data, data + len). Returns false (and leaves
// |c| as an empty range) if the range is invalid: |data| is NULL and |len| is
// non-zero, |len| exceeds PTRDIFF_MAX, or [data, data + len) would wrap around
// the address space.
UPB_INLINE bool upb_MdCursor_Init(upb_MdCursor* c, const char* data,
                                  size_t len) {
  if (UPB_UNLIKELY((data == NULL && len != 0) || len > (size_t)PTRDIFF_MAX ||
                   (data != NULL && (uintptr_t)data > UINTPTR_MAX - len))) {
    c->begin = NULL;
    c->ptr = NULL;
    c->end = NULL;
    return false;
  }
  c->begin = data;
  c->ptr = data;
  c->end = UPB_PTRADD(data, len);
  return true;
}

UPB_INLINE size_t upb_MdCursor_Remaining(const upb_MdCursor* c) {
  // Avoid pointer subtraction on an empty (NULL, 0) range, which is undefined
  // behavior in C.
  return c->ptr == c->end ? 0 : (size_t)(c->end - c->ptr);
}

UPB_INLINE const char* upb_MdCursor_Ptr(const upb_MdCursor* c) {
  return c->ptr;
}

// Reads the next byte into |*out| and advances. Returns false and leaves the
// cursor unchanged if no bytes remain.
UPB_INLINE bool upb_MdCursor_Read(upb_MdCursor* c, char* out) {
  if (c->ptr == c->end) return false;
  *out = *c->ptr++;
  return true;
}

// Moves the cursor back by one byte. Returns false and leaves the cursor
// unchanged if it is already at the start of its range.
UPB_INLINE bool upb_MdCursor_Unread(upb_MdCursor* c) {
  if (c->ptr == c->begin) return false;
  c->ptr--;
  return true;
}

#include "upb/port/undef.inc"

#endif  // UPB_MINI_DESCRIPTOR_INTERNAL_CURSOR_H_
