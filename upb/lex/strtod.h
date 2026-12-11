// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef UPB_LEX_STRTOD_H_
#define UPB_LEX_STRTOD_H_

#include <stddef.h>

// Must be last.
#include "upb/port/def.inc"

#ifdef __cplusplus
extern "C" {
#endif

// The number of spare bytes upb_NoLocaleStrtod() and upb_NoLocaleStrtof() may
// need past the terminating NUL. One byte covers every separator in common
// use; the rest is headroom for locales whose separator is a multi-byte
// character (fa_IR uses U+066B, two bytes in UTF-8).
enum { kUpb_NoLocaleStrtodPadding = 8 };

// Locale-independent strtod() and strtof().
//
// strtod() and strtof() take the decimal separator from LC_NUMERIC, so in a
// locale that writes 1,5 they stop at the '.' and read "1.5" as 1. JSON and
// descriptor default values always write '.', so parsing them must not depend
// on the locale of the process upb happens to be linked into.
//
// Returns how many bytes of the number in `buf` were consumed. `buf` must be
// NUL-terminated and writable: the separator is rewritten in place while
// parsing and put back before returning, so `size`, the whole capacity of
// `buf`, must leave kUpb_NoLocaleStrtodPadding bytes spare past the NUL.
size_t upb_NoLocaleStrtod(char* buf, size_t size, double* val);
size_t upb_NoLocaleStrtof(char* buf, size_t size, float* val);

#ifdef __cplusplus
} /* extern "C" */
#endif

#include "upb/port/undef.inc"

#endif /* UPB_LEX_STRTOD_H_ */
