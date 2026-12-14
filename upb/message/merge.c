// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "upb/message/merge.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "upb/base/descriptor_constants.h"
#include "upb/base/error_handler.h"
#include "upb/base/string_view.h"
#include "upb/mem/arena.h"
#include "upb/message/accessors.h"
#include "upb/message/array.h"
#include "upb/message/internal/accessors.h"
#include "upb/message/internal/array.h"
#include "upb/message/internal/copy.h"
#include "upb/message/internal/extension.h"
#include "upb/message/internal/message.h"
#include "upb/message/internal/types.h"
#include "upb/message/map.h"
#include "upb/message/message.h"
#include "upb/message/unknown_fields.h"
#include "upb/mini_table/extension.h"
#include "upb/mini_table/field.h"
#include "upb/mini_table/internal/field.h"
#include "upb/mini_table/message.h"
#include "upb/wire/encode.h"
#include "upb/wire/encode_extension.h"
#include "upb/wire/internal/constants.h"

// Must be last.
#include "upb/port/def.inc"

typedef struct {
  upb_ErrorHandler* err;
  int options;
  upb_Arena* arena;
  int depth;
} upb_MergeCtx;

// Clones of submessages (and of arrays and maps, which may contain them) must
// respect the merge's depth limit. `ctx->depth` is the remaining number of
// nested submessage levels allowed beneath the current message (0 means no
// submessages are allowed), so a direct submessage of it may have at most
// `ctx->depth - 1` levels beneath it, and an array or map of it at most
// `ctx->depth` levels, counting its elements.
static void upb_Merge_ThrowIfFailed(upb_MergeCtx* ctx, const void* ret,
                                    upb_ErrorCode status) {
  if (!ret) upb_ErrorHandler_ThrowError(ctx->err, status);
}

static upb_Message* upb_Merge_CloneOrAliasSubMessage(
    upb_MergeCtx* ctx, const upb_Message* sub_msg,
    const upb_MiniTable* sub_mt) {
  if (sub_msg == NULL) return NULL;
  if (ctx->options & kUpb_MergeOption_Alias) {
    return (upb_Message*)sub_msg;
  }
  upb_ErrorCode status;
  upb_Message* ret = UPB_PRIVATE(_upb_Message_DeepCloneWithStatus)(
      sub_msg, sub_mt, ctx->arena, ctx->depth - 1, &status);
  upb_Merge_ThrowIfFailed(ctx, ret, status);
  return ret;
}

static upb_Array* upb_Merge_CloneOrAliasArray(upb_MergeCtx* ctx,
                                              const upb_Array* src_arr,
                                              upb_CType value_type,
                                              const upb_MiniTable* sub_mt) {
  if (src_arr == NULL) return NULL;
  if (ctx->options & kUpb_MergeOption_Alias) {
    return (upb_Array*)src_arr;
  }
  upb_ErrorCode status;
  upb_Array* ret = UPB_PRIVATE(_upb_Array_DeepCloneWithStatus)(
      src_arr, value_type, sub_mt, ctx->arena, ctx->depth, &status);
  upb_Merge_ThrowIfFailed(ctx, ret, status);
  return ret;
}

static const upb_Map* upb_Merge_CloneOrAliasMap(
    upb_MergeCtx* ctx, const upb_Map* src_map, upb_CType key_type,
    upb_CType value_type, const upb_MiniTable* map_entry_mt) {
  if (src_map == NULL) return NULL;
  if (ctx->options & kUpb_MergeOption_Alias) return src_map;
  upb_ErrorCode status;
  upb_Map* ret = UPB_PRIVATE(_upb_Map_DeepCloneWithStatus)(
      src_map, key_type, value_type, map_entry_mt, ctx->arena, ctx->depth,
      &status);
  upb_Merge_ThrowIfFailed(ctx, ret, status);
  return ret;
}

static upb_StringView upb_Merge_CloneOrAliasStringView(upb_MergeCtx* ctx,
                                                       upb_StringView str) {
  if (ctx->options & kUpb_MergeOption_Alias) return str;
  if (str.size == 0) return upb_StringView_FromDataAndSize(NULL, 0);

  void* cloned_data = upb_Arena_Malloc(ctx->arena, str.size);
  if (cloned_data == NULL) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
  }
  memcpy(cloned_data, str.data, str.size);
  return upb_StringView_FromDataAndSize(cloned_data, str.size);
}

static void upb_Merge_CloneOrAliasMessageValue(upb_MergeCtx* ctx,
                                               upb_MessageValue* value,
                                               upb_CType value_type,
                                               const upb_MiniTable* sub) {
  switch (value_type) {
    case kUpb_CType_Bool:
    case kUpb_CType_Float:
    case kUpb_CType_Int32:
    case kUpb_CType_UInt32:
    case kUpb_CType_Enum:
    case kUpb_CType_Double:
    case kUpb_CType_Int64:
    case kUpb_CType_UInt64:
      break;  // Scalar types are copied directly.
    case kUpb_CType_String:
    case kUpb_CType_Bytes:
      value->str_val = upb_Merge_CloneOrAliasStringView(ctx, value->str_val);
      break;
    case kUpb_CType_Message:
      value->msg_val =
          upb_Merge_CloneOrAliasSubMessage(ctx, value->msg_val, sub);
      break;
    default:
      UPB_UNREACHABLE();
  }
}

static void upb_Message_MergeFromInternal(upb_MergeCtx* ctx, upb_Message* dst,
                                          const upb_Message* src,
                                          const upb_MiniTable* mt);

static void upb_Message_MergeSubMessage(upb_MergeCtx* ctx, upb_Message* dst,
                                        const upb_Message* src,
                                        const upb_MiniTable* mt) {
  ctx->depth--;
  upb_Message_MergeFromInternal(ctx, dst, src, mt);
  ctx->depth++;
}

static bool upb_Array_Merge(upb_MergeCtx* ctx, upb_Array** dst_arr_ptr,
                            const upb_Array* src_arr,
                            const upb_MiniTableField* field,
                            const upb_MiniTable* sub_mt) {
  if (src_arr == NULL || upb_Array_Size(src_arr) == 0) return false;

  upb_Array* dst_arr = *dst_arr_ptr;
  if (dst_arr == src_arr) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_SelfMerge);
  }

  if (dst_arr == NULL) {
    // Array does not exist in destination message, so just clone/alias the
    // source array.
    *dst_arr_ptr = upb_Merge_CloneOrAliasArray(
        ctx, src_arr, upb_MiniTableField_CType(field), sub_mt);
    return true;  // Need to set the array in the destination message.
  }

  // Array already exists in destination message, so we need to append.
  upb_CType type = upb_MiniTableField_CType(field);
  const bool can_shallow_copy =
      (type != kUpb_CType_Message && type != kUpb_CType_String &&
       type != kUpb_CType_Bytes) ||
      (ctx->options & kUpb_MergeOption_Alias);
  if (can_shallow_copy) {
    if (!upb_Array_AppendAll(dst_arr, src_arr, ctx->arena)) {
      upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
    }
  } else {
    size_t src_size = upb_Array_Size(src_arr);
    size_t dst_size = upb_Array_Size(dst_arr);
    if (!upb_Array_Resize(dst_arr, dst_size + src_size, ctx->arena)) {
      upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
    }
    for (size_t i = 0; i < src_size; ++i) {
      upb_MessageValue val = upb_Array_Get(src_arr, i);
      upb_Merge_CloneOrAliasMessageValue(ctx, &val, type, sub_mt);
      upb_Array_Set(dst_arr, dst_size + i, val);
    }
  }

  return false;  // No need to set the array in the destination message.
}

// Merges a canonical extension value from the source message into the
// destination message, recursively merging into an existing destination value.
static void upb_Message_MergeExtension(upb_MergeCtx* ctx, upb_Message* dst,
                                       const upb_MiniTableExtension* ext_def,
                                       upb_MessageValue msg_ext_val) {
  const upb_MiniTableField* ext_field = &ext_def->UPB_PRIVATE(field);

  if (!upb_MiniTableField_IsScalar(ext_field)) {
    UPB_ASSERT(upb_MiniTableField_IsArray(ext_field));
    const upb_Array* src_arr = (const upb_Array*)msg_ext_val.array_val;
    if (src_arr == NULL || upb_Array_Size(src_arr) == 0) return;
  }

  upb_CType type = upb_MiniTableField_CType(ext_field);
  const upb_MiniTable* sub_mt = upb_MiniTableExtension_GetSubMessage(ext_def);
  upb_AuxField* dst_ext =
      (upb_AuxField*)UPB_PRIVATE(_upb_Message_Getext)(dst, ext_def);

  if (dst_ext) {
    // We might need to merge instead of just copying/aliasing.
    if (upb_MiniTableField_IsArray(ext_field)) {
      upb_Array* dst_arr = upb_Extension_GetMutableArray(dst_ext);
      if (upb_Array_Merge(ctx, &dst_arr, msg_ext_val.array_val, ext_field,
                          sub_mt)) {
        upb_Extension_SetArray(dst_ext, dst_arr);
      }
      return;
    } else if (type == kUpb_CType_Message) {
      upb_Message* dst_sub =
          (upb_Message*)upb_Extension_GetValue(dst_ext).msg_val;
      if (dst_sub) {
        if (msg_ext_val.msg_val != NULL) {
          upb_Message_MergeSubMessage(ctx, dst_sub, msg_ext_val.msg_val,
                                      sub_mt);
        }
        return;
      }
    }
  }

  // Simple copy/alias.
  dst_ext =
      UPB_PRIVATE(_upb_Message_GetOrCreateExtension)(dst, ext_def, ctx->arena);
  if (!dst_ext) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
  }

  if (upb_MiniTableField_IsArray(ext_field)) {
    upb_Extension_SetArray(
        dst_ext,
        upb_Merge_CloneOrAliasArray(ctx, msg_ext_val.array_val, type, sub_mt));
  } else {
    upb_MessageValue val = msg_ext_val;
    upb_Merge_CloneOrAliasMessageValue(ctx, &val, type, sub_mt);
    upb_Extension_SetValue(dst_ext, val);
  }
}

// Copies a non-canonical aux field (an unknown field in parsed form) from the
// source message into the destination message as unknown bytes.
//
// Like upb_Message_DeepClone(), we serialize it rather than copying the
// pointer: the aux field references a upb_MiniTableField (and possibly
// sub-message/enum tables) from a foreign schema that is not guaranteed to
// outlive the destination.
static void upb_Message_MergeUnknownAuxField(upb_MergeCtx* ctx,
                                             upb_Message* dst,
                                             const upb_AuxField* aux_field) {
  int encode_options = 0;
  const upb_MiniTableField* ext_field = upb_Extension_MiniTableField(aux_field);
  if (upb_MiniTableField_IsSubMessage(ext_field)) {
    bool has_submsg = false;
    if (upb_MiniTableField_IsArray(ext_field)) {
      const upb_Array* arr = upb_Extension_GetArray(aux_field);
      has_submsg = arr != NULL && upb_Array_Size(arr) > 0;
    } else {
      has_submsg = upb_Extension_GetValue(aux_field).msg_val != NULL;
    }
    if (has_submsg) {
      if (UPB_UNLIKELY(ctx->depth == 0)) {
        upb_ErrorHandler_ThrowError(ctx->err,
                                    kUpb_MergeStatus_MaxDepthExceeded);
      }
      UPB_ASSERT(ctx->depth > 0 && ctx->depth <= UINT16_MAX);
      encode_options = (int)upb_EncodeOptions_MaxDepth((uint16_t)ctx->depth);
    }
  }
  upb_StringView encoded;
  upb_EncodeStatus encode_status =
      upb_EncodeExtension(aux_field, ctx->arena, &encoded, encode_options);
  if (encode_status != kUpb_EncodeStatus_Ok) {
    upb_ErrorHandler_ThrowError(
        ctx->err, encode_status == kUpb_EncodeStatus_MaxDepthExceeded
                      ? kUpb_MergeStatus_MaxDepthExceeded
                      : kUpb_MergeStatus_OutOfMemory);
  }
  if (encoded.size != 0 &&
      !UPB_PRIVATE(_upb_Message_AddUnknown)(
          dst, encoded.data, encoded.size, ctx->arena, kUpb_AddUnknown_Alias)) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
  }
}

static bool upb_Map_Merge(upb_MergeCtx* ctx, upb_Map** dst_map_ptr,
                          const upb_Map* src_map,
                          const upb_MiniTableField* field,
                          const upb_MiniTable* sub_mt) {
  if (src_map == NULL || upb_Map_Size(src_map) == 0) return false;

  upb_Map* dst_map = *dst_map_ptr;
  const upb_MiniTable* map_entry_mt = sub_mt;
  const upb_MiniTableField* value_field = upb_MiniTable_MapValue(map_entry_mt);
  upb_CType value_type = upb_MiniTableField_CType(value_field);
  const upb_MiniTable* value_sub =
      value_type == kUpb_CType_Message
          ? upb_MiniTable_GetSubMessageTable(value_field)
          : NULL;

  // Self-merge is disallowed.
  if (*dst_map_ptr == src_map) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_SelfMerge);
  }

  if (*dst_map_ptr == NULL) {
    const upb_MiniTableField* key_field = upb_MiniTable_MapKey(map_entry_mt);
    // We pretend that the map is mutable so that we can alias it, but this is
    // subject to the warning in kUpb_MergeOption_Alias.
    *dst_map_ptr = (upb_Map*)upb_Merge_CloneOrAliasMap(
        ctx, src_map, upb_MiniTableField_CType(key_field), value_type,
        map_entry_mt);
    return true;  // Need to set the map in the destination message.
  }

  // Map entries from `src` replace any entry with the same key in `dst`; unlike
  // singular submessage fields, message values are not merged recursively.
  // This matches the proto merge semantics (and what parsing a serialized
  // `src` into `dst` would do).
  upb_MessageValue key, val;
  size_t iter = kUpb_Map_Begin;
  while (upb_Map_Next(src_map, &key, &val, &iter)) {
    upb_Merge_CloneOrAliasMessageValue(ctx, &val, value_type, value_sub);
    if (!upb_Map_Set(dst_map, key, val, ctx->arena)) {
      upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
    }
  }

  return false;  // No need to set the map in the destination message.
}

static void upb_Message_MergeField(upb_MergeCtx* ctx, upb_Message* dst,
                                   const upb_Message* src,
                                   const upb_MiniTableField* field) {
  upb_MessageValue dfl = {0};
  upb_MessageValue src_val = upb_Message_GetField(src, field, dfl);
  const upb_MiniTable* sub_mt = upb_MiniTable_SubMessage(field);

  switch (UPB_PRIVATE(_upb_MiniTableField_Mode)(field)) {
    case kUpb_FieldMode_Scalar: {
      if (upb_MiniTableField_CType(field) == kUpb_CType_Message) {
        if (!src_val.msg_val) break;
        upb_Message* dst_sub = upb_Message_GetMutableMessage(dst, field);
        if (dst_sub) {
          // Dst message exists, so recursively merge the submessage.
          upb_Message_MergeSubMessage(ctx, dst_sub, src_val.msg_val, sub_mt);
        } else {
          // Copy src value to dst.
          upb_Merge_CloneOrAliasMessageValue(ctx, &src_val, kUpb_CType_Message,
                                             sub_mt);
          upb_Message_SetBaseField(dst, field, &src_val);
        }
      } else {
        // Copy src value to dst.
        upb_Merge_CloneOrAliasMessageValue(
            ctx, &src_val, upb_MiniTableField_CType(field), sub_mt);
        upb_Message_SetBaseField(dst, field, &src_val);
      }
      break;
    }
    case kUpb_FieldMode_Array: {
      upb_Array* dst_arr = upb_Message_GetMutableArray(dst, field);
      if (upb_Array_Merge(ctx, &dst_arr, src_val.array_val, field, sub_mt)) {
        upb_Message_SetBaseFieldArray(dst, field, dst_arr, sub_mt);
      }
      break;
    }
    case kUpb_FieldMode_Map: {
      upb_Map* dst_map = upb_Message_GetMutableMap(dst, field);
      if (upb_Map_Merge(ctx, &dst_map, src_val.map_val, field, sub_mt)) {
        upb_Message_SetBaseFieldMap(dst, field, dst_map, sub_mt);
      }
      break;
    }
  }
}

static void upb_Message_MergeFromInternal(upb_MergeCtx* ctx, upb_Message* dst,
                                          const upb_Message* src,
                                          const upb_MiniTable* mt) {
  UPB_ASSERT(dst != NULL);
  UPB_ASSERT(!upb_Message_IsFrozen(dst));
  // Self-merge is disallowed.
  if (dst == src) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_SelfMerge);
  }
  // If src is NULL, we don't need to merge anything.
  if (src == NULL) return;
  if (ctx->depth < 0) {
    upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_MaxDepthExceeded);
  }

  const upb_MiniTableField* field = NULL;
  uintptr_t iter = kUpb_Message_SerializableFieldBegin;
  while (upb_Message_NextSerializableField(src, mt, &field, &iter)) {
    upb_Message_MergeField(ctx, dst, src, field);
  }

  // Merge extensions (canonical extensions only).
  const upb_MiniTableExtension* ext = NULL;
  upb_MessageValue ext_val;
  uintptr_t ext_iter = kUpb_Message_ExtensionBegin;
  while (upb_Message_NextExtension(src, &ext, &ext_val, &ext_iter)) {
    upb_Message_MergeExtension(ctx, dst, ext, ext_val);
  }

  // Merge unknown fields & non-canonical extensions.
  uintptr_t unknown_iter = kUpb_Message_UnknownBegin;
  upb_MessageUnknown unknown;
  upb_AddUnknownMode unknown_mode = (ctx->options & kUpb_MergeOption_Alias)
                                        ? kUpb_AddUnknown_Alias
                                        : kUpb_AddUnknown_Copy;
  while (upb_Message_NextUnknown2(src, &unknown, &unknown_iter)) {
    if (unknown.type == kUpb_MessageUnknownType_StringView) {
      upb_StringView data = unknown.value.bytes;
      if (!UPB_PRIVATE(_upb_Message_AddUnknown)(dst, data.data, data.size,
                                                ctx->arena, unknown_mode)) {
        upb_ErrorHandler_ThrowError(ctx->err, kUpb_MergeStatus_OutOfMemory);
      }
    } else {
      UPB_ASSERT(unknown.type == kUpb_MessageUnknownType_AuxField);
      upb_Message_MergeUnknownAuxField(ctx, dst, unknown.value.aux_field);
    }
  }
}

static upb_MergeStatus upb_Message_DoMerge(upb_MergeCtx* ctx, upb_Message* dst,
                                           const upb_Message* src,
                                           const upb_MiniTable* mt) {
  if (UPB_SETJMP(ctx->err->buf) == 0) {
    upb_Message_MergeFromInternal(ctx, dst, src, mt);
    UPB_ASSERT(ctx->err->code == kUpb_MergeStatus_Ok);
  } else {
    UPB_ASSERT(ctx->err->code != kUpb_MergeStatus_Ok);
  }
  return (upb_MergeStatus)ctx->err->code;
}

static uint16_t upb_MergeOptions_GetEffectiveMaxDepth(uint32_t options) {
  uint16_t max_depth = upb_MergeOptions_GetMaxDepth(options);
  return max_depth ? max_depth : kUpb_WireFormat_DefaultDepthLimit;
}

upb_MergeStatus upb_Message_MergeFrom(upb_Message* dst, const upb_Message* src,
                                      const upb_MiniTable* mt, int options,
                                      upb_Arena* arena) {
  upb_MergeCtx ctx = {
      .options = options,
      .arena = arena,
      .depth = upb_MergeOptions_GetEffectiveMaxDepth((uint32_t)options),
  };
  upb_ErrorHandler err;
  upb_ErrorHandler_Init(&err);
  ctx.err = &err;
  return upb_Message_DoMerge(&ctx, dst, src, mt);
}
