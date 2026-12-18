// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "python/free_threading/access_guard.h"

#include <stdint.h>

#include "upb/port/atomic.h"

// Must be last.
#include "upb/port/def.inc"

#if defined(Py_GIL_DISABLED) && defined(UPB_TSAN)
// Disabled by default under TSan so that AccessGuard's release/acquire atomic
// operations do not create artificial happens-before edges that hide user
// thread-safety bugs from TSan. Enabled explicitly in AccessGuard tests.
UPB_ATOMIC(int32_t) pyupb_access_guard_enabled_in_tsan = 0;
#endif

void PyUpb_AccessGuard_SetEnabledInTsanForTesting(bool enabled) {
#if defined(Py_GIL_DISABLED) && defined(UPB_TSAN)
  upb_Atomic_Store(&pyupb_access_guard_enabled_in_tsan, enabled ? 1 : 0,
                   memory_order_relaxed);
#else
  (void)enabled;
#endif
}

void PyUpb_AccessGuard_ReportConcurrentAccess(void) {
  PyErr_SetString(PyExc_RuntimeError, "Concurrent message access detected");
}

#include "upb/port/undef.inc"
