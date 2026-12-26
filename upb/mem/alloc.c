// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "upb/mem/alloc.h"

#include <stdint.h>
#include <stdlib.h>

#ifdef __ANDROID_NDK__
#include <android/ndk-version.h>
#endif

// Must be last.
#include "upb/port/def.inc"

#ifdef __STDC_VERSION_STDLIB_H__
#if __STDC_VERSION_STDLIB_H__ >= 202311L
#define UPB_FREE_SIZED(ptr, size) free_sized(ptr, size)
#else
#endif
#endif

#if !defined(UPB_FREE_SIZED) && defined(__ANDROID_NDK__)
#if __NDK_MAJOR__ >= 30
#if __ANDROID_MIN_SDK_VERSION__ >= 37
#define UPB_FREE_SIZED(ptr, size) free_sized(ptr, size)
#elif defined(__ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__)
static void upb_available_free_sized(void* ptr, size_t size) {
  if (__builtin_available(android 37, *)) {
    free_sized(ptr, size);
  } else {
    free(ptr);
  }
}
#define UPB_FREE_SIZED(ptr, size) upb_available_free_sized(ptr, size)
#endif
#endif
#endif

#if !defined(UPB_FREE_SIZED)
#define UPB_FREE_SIZED(ptr, size) free(ptr);
#endif

static void* upb_global_allocfunc(upb_alloc* alloc, void* ptr, size_t oldsize,
                                  size_t size, size_t* actual_size) {
  UPB_UNUSED(alloc);
  UPB_UNUSED(actual_size);
  if (size == 0) {
    if (oldsize != 0) {
      UPB_FREE_SIZED(ptr, oldsize);
    } else {
      free(ptr);
    }
    return NULL;
  } else if (oldsize == 0) {
    return malloc(size);
  } else {
    return realloc(ptr, size);
  }
}

#ifdef UPB_ALLOCATION_COUNT
#if (defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L) && \
     !defined(__STDC_NO_THREADS__)) ||                             \
    UPB_HAS_EXTENSION(c_thread_local)
#define UPB_THREAD_LOCAL _Thread_local
#elif defined(_MSC_VER)
#define UPB_THREAD_LOCAL __declspec(thread)
#elif defined(__GNUC__) || defined(__clang__)
#define UPB_THREAD_LOCAL __thread
#else
#define UPB_THREAD_LOCAL
#endif

UPB_THREAD_LOCAL size_t upb_arena_alloc_count = 0;
UPB_THREAD_LOCAL size_t upb_arena_alloc_fail_on = SIZE_MAX;

#undef UPB_THREAD_LOCAL
#endif

UPB_NODISCARD bool upb_AllocationCount_IsAvailable(void) {
#ifdef UPB_ALLOCATION_COUNT
  return true;
#else
  return false;
#endif
}

UPB_NODISCARD size_t upb_AllocationCount_Get(void) {
#ifdef UPB_ALLOCATION_COUNT
  return upb_arena_alloc_count;
#else
  return 0;
#endif
}

void upb_AllocationCount_Reset(void) {
#ifdef UPB_ALLOCATION_COUNT
  upb_arena_alloc_count = 0;
  upb_arena_alloc_fail_on = SIZE_MAX;
#endif
}

void upb_AllocationCount_FailOn(size_t n) {
#ifdef UPB_ALLOCATION_COUNT
  upb_arena_alloc_fail_on = n;
#endif
}

upb_alloc upb_alloc_global = {&upb_global_allocfunc, NULL};
