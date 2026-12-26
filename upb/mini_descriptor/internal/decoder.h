// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef UPB_MINI_DESCRIPTOR_INTERNAL_DECODER_H_
#define UPB_MINI_DESCRIPTOR_INTERNAL_DECODER_H_

#include <stdbool.h>

#include "upb/base/status.h"
#include "upb/mini_descriptor/internal/base92.h"
#include "upb/mini_descriptor/internal/cursor.h"

// Must be last.
#include "upb/port/def.inc"

// upb_MdDecoder: used internally for decoding MiniDescriptors for messages,
// extensions, and enums.
typedef struct {
  // Bounded cursor over the MiniDescriptor being decoded. Replaces the raw
  // `end` pointer and the loose `const char* ptr` that decoders used to thread
  // through every helper.
  upb_MdCursor cursor;
  upb_Status* status;
  jmp_buf err;
} upb_MdDecoder;

UPB_PRINTF(2, 3)
UPB_NORETURN UPB_INLINE void upb_MdDecoder_ErrorJmp(upb_MdDecoder* d,
                                                    const char* fmt, ...) {
  if (d->status) {
    va_list argp;
    upb_Status_SetErrorMessage(d->status, "Error building mini table: ");
    va_start(argp, fmt);
    upb_Status_VAppendErrorFormat(d->status, fmt, argp);
    va_end(argp);
  }
  UPB_LONGJMP(d->err, 1);
}

UPB_INLINE void upb_MdDecoder_CheckOutOfMemory(upb_MdDecoder* d,
                                               const void* ptr) {
  if (!ptr) upb_MdDecoder_ErrorJmp(d, "Out of memory");
}

// Decodes a Base92 varint whose first character |first_ch| has already been
// consumed from the cursor, advancing the cursor past the remaining digits.
// Fails closed (longjmps) on an overlong varint. The Base92 decoder only ever
// returns a position within [cursor.ptr, cursor.end], so the cursor invariant
// is preserved.
UPB_INLINE void upb_MdDecoder_DecodeBase92Varint(upb_MdDecoder* d,
                                                 char first_ch, uint8_t min,
                                                 uint8_t max,
                                                 uint32_t* out_val) {
  const char* next = _upb_Base92_DecodeVarint(d->cursor.ptr, d->cursor.end,
                                              first_ch, min, max, out_val);
  if (!next) upb_MdDecoder_ErrorJmp(d, "Overlong varint");
  d->cursor.ptr = next;
}

// Reads the next byte of the MiniDescriptor into |*out|. Returns false if the
// input is exhausted.
UPB_INLINE bool upb_MdDecoder_Read(upb_MdDecoder* d, char* out) {
  return upb_MdCursor_Read(&d->cursor, out);
}

// Initializes the decoder's cursor over [data, data + len), failing closed if
// the range is invalid.
UPB_INLINE void upb_MdDecoder_InitCursor(upb_MdDecoder* d, const char* data,
                                         size_t len) {
  if (!upb_MdCursor_Init(&d->cursor, data, len)) {
    upb_MdDecoder_ErrorJmp(d, "Invalid MiniDescriptor buffer");
  }
}

#include "upb/port/undef.inc"

#endif  // UPB_MINI_DESCRIPTOR_INTERNAL_DECODER_H_
