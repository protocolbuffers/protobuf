// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "upb/lex/strtod.h"

#include <locale.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// Must be last.
#include "upb/port/def.inc"

// Rewrites the '.' in `buf` as the separator LC_NUMERIC expects, so that
// strtod() and strtof() read the number the way our formats write it. Returns
// the size of the separator that was written and points `*radix` at it, or
// returns 1 and NULL when nothing had to change.
static size_t upb_LocalizeRadix(char* buf, size_t size, char** radix) {
  *radix = NULL;

  const char* sep = localeconv()->decimal_point;
  const size_t sep_size = strlen(sep);
  if (sep_size == 0 || (sep_size == 1 && sep[0] == '.')) return 1;

  char* dot = strchr(buf, '.');
  if (!dot) return 1;

  const size_t tail_size = strlen(dot + 1) + 1;  // Includes the NUL.
  const size_t size_needed = (dot - buf) + sep_size + tail_size;
  // Callers leave kUpb_NoLocaleStrtodPadding bytes spare for this; never grow
  // past the buffer if one did not.
  UPB_ASSERT(size_needed <= size);
  if (size_needed > size) return 1;

  memmove(dot + sep_size, dot + 1, tail_size);
  memcpy(dot, sep, sep_size);
  *radix = dot;
  return sep_size;
}

// Undoes upb_LocalizeRadix() so that the caller's number is unchanged, and
// returns how much of that number strtod()/strtof() consumed.
static size_t upb_DelocalizeRadix(const char* buf, const char* end, char* radix,
                                  size_t sep_size) {
  size_t consumed = end - buf;
  if (radix) {
    memmove(radix + 1, radix + sep_size, strlen(radix + sep_size) + 1);
    *radix = '.';
    if (end > radix) consumed -= sep_size - 1;
  }
  return consumed;
}

size_t upb_NoLocaleStrtod(char* buf, size_t size, double* val) {
  char* radix;
  const size_t sep_size = upb_LocalizeRadix(buf, size, &radix);
  char* end;
  *val = strtod(buf, &end);
  return upb_DelocalizeRadix(buf, end, radix, sep_size);
}

size_t upb_NoLocaleStrtof(char* buf, size_t size, float* val) {
  char* radix;
  const size_t sep_size = upb_LocalizeRadix(buf, size, &radix);
  char* end;
  *val = strtof(buf, &end);
  return upb_DelocalizeRadix(buf, end, radix, sep_size);
}
