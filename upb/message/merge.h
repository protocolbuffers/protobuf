// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_UPB_UPB_MESSAGE_MERGE_H__
#define GOOGLE_UPB_UPB_MESSAGE_MERGE_H__

#include <stdint.h>

#include "upb/base/error_handler.h"
#include "upb/mem/arena.h"
#include "upb/message/message.h"
#include "upb/mini_table/message.h"

// Must be last.
#include "upb/port/def.inc"

#ifdef __cplusplus
extern "C" {
#endif

enum {
  /* If set, string/bytes fields, submessages (when absent in destination),
   * repeated fields, maps, and unknown fields will alias source memory when
   * possible instead of deep-copying into the destination arena.
   *
   * - Repeated fields (arrays) and maps: If absent in destination, the
   *   container pointer directly aliases the source array/map. If already
   *   present in destination, new elements/entries are appended/inserted into
   *   a destination container allocated on `arena`, but string and submessage
   *   elements/values alias their source data pointers.
   * - Submessages: If absent in destination, the pointer aliases the source
   *   submessage directly. If already present, submessages are recursively
   *   merged.
   * - Strings, bytes, and unknown fields: String views and unknown fields
   *   alias the source memory buffer.
   *
   * IMPORTANT: If using this option, the caller is responsible for ensuring:
   * 1. The source message and its submessages remain valid (i.e. not freed
   *    or modified) for the lifetime of the destination message.
   * 2. The destination message is not mutated unless the source message is
   *    known to be safe to mutate.
   */
  kUpb_MergeOption_Alias = 1,
};

// Encodes a maximum submessage nesting depth in the upper 16 bits of `options`,
// using the same depth counting as `upb_EncodeOptions_MaxDepth()` (the root
// message is at depth 0, map entries do not add an extra wrapper level, and
// serialized unknown fields are copied opaquely). A depth of 0 (including when
// omitted) uses the default limit (100).
UPB_NODISCARD UPB_INLINE uint32_t upb_MergeOptions_MaxDepth(uint16_t depth) {
  return (uint32_t)depth << 16;
}

UPB_NODISCARD UPB_INLINE uint16_t
upb_MergeOptions_GetMaxDepth(uint32_t options) {
  return options >> 16;
}

// LINT.IfChange
typedef enum {
  kUpb_MergeStatus_Ok = kUpb_ErrorCode_Ok,
  kUpb_MergeStatus_OutOfMemory =
      kUpb_ErrorCode_OutOfMemory,  // Arena alloc failed
  kUpb_MergeStatus_MaxDepthExceeded = kUpb_ErrorCode_MaxDepthExceeded,

  kUpb_MergeStatus_SelfMerge = 10,
} upb_MergeStatus;
// LINT.ThenChange(rust/upb/sys/message/message.rs:merge_status)

// Merges the contents of the source message `src` into the destination
// message `dst`.
//
// In detail:
// - Normal fields and canonical extensions are merged according to the rules of
// proto merging.
// - Unknown fields and non-canonical extensions are copied directly to the
// destination without being parsed or promoted as normal fields or canonical
// extensions.
//
// Both `dst` and `src` must conform to the schema and layout defined by `mt`.
// If the messages are defined by different (but compatible) minitables,
// encode and then decode, or use `upb_Message_Convert()` to first convert the
// source message to the destination minitable if applicable.
//
// `options` is a bitmask of `kUpb_MergeOption_*` flags optionally combined
// with `upb_MergeOptions_MaxDepth()`.
//
// Self-merge is not supported and will return `kUpb_MergeStatus_SelfMerge`.
// This check guards against self-merging at any of the following levels:
// - The root messages (`dst` and `src` pointing to the same message)
// - Submessage fields recursively at any depth
// - Repeated fields (arrays)
// - Map fields
UPB_NODISCARD UPB_API upb_MergeStatus
upb_Message_MergeFrom(upb_Message* dst, const upb_Message* src,
                      const upb_MiniTable* mt, int options, upb_Arena* arena);

#ifdef __cplusplus
} /* extern "C" */
#endif

#include "upb/port/undef.inc"
#endif  // GOOGLE_UPB_UPB_MESSAGE_MERGE_H__
