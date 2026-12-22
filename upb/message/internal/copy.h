// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef UPB_MESSAGE_INTERNAL_COPY_H_
#define UPB_MESSAGE_INTERNAL_COPY_H_

#include "upb/base/descriptor_constants.h"
#include "upb/base/error_handler.h"
#include "upb/mem/arena.h"
#include "upb/message/array.h"
#include "upb/message/map.h"
#include "upb/message/message.h"
#include "upb/mini_table/message.h"

// Must be last.
#include "upb/port/def.inc"

// Depth-limited deep clones that report why they failed, for use within this
// library (currently by upb_Message_MergeFrom()). They may move to the public
// API (copy.h) later.
//
// On success, they return the clone and set `*status` to kUpb_ErrorCode_Ok. On
// failure, they return NULL and set `*status` to
// kUpb_ErrorCode_MaxDepthExceeded or kUpb_ErrorCode_OutOfMemory. Any partial
// allocations remain in `arena`.

#ifdef __cplusplus
extern "C" {
#endif

// Like upb_Message_DeepCloneWithMaxDepth(): `msg` itself is at depth 0, and at
// most `max_depth` levels of nested submessages may appear beneath it. A
// negative `max_depth` fails with kUpb_ErrorCode_MaxDepthExceeded.
UPB_NODISCARD upb_Message* UPB_PRIVATE(_upb_Message_DeepCloneWithStatus)(
    const upb_Message* msg, const upb_MiniTable* m, upb_Arena* arena,
    int max_depth, upb_ErrorCode* status);

// Like upb_Array_DeepClone() and upb_Map_DeepClone(), but at most `max_depth`
// levels of submessages may appear in the clone, where message elements (or
// map values) are at depth 1. So a `max_depth` of 0 allows no message elements
// at all, while any number of scalar elements. `max_depth` must not be
// negative.
UPB_NODISCARD upb_Array* UPB_PRIVATE(_upb_Array_DeepCloneWithStatus)(
    const upb_Array* array, upb_CType value_type, const upb_MiniTable* sub,
    upb_Arena* arena, int max_depth, upb_ErrorCode* status);

UPB_NODISCARD upb_Map* UPB_PRIVATE(_upb_Map_DeepCloneWithStatus)(
    const upb_Map* map, upb_CType key_type, upb_CType value_type,
    const upb_MiniTable* map_entry_table, upb_Arena* arena, int max_depth,
    upb_ErrorCode* status);

#ifdef __cplusplus
} /* extern "C" */
#endif

#include "upb/port/undef.inc"

#endif  // UPB_MESSAGE_INTERNAL_COPY_H_
