// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

use googletest::prelude::*;
use protobuf::prelude::*;
use protobuf::Repeated;
use std::panic::{catch_unwind, AssertUnwindSafe};
use unittest_rust_proto::test_all_types::NestedMessage;

unsafe extern "C" {
    fn upb_AllocationCount_IsAvailable() -> bool;
    fn upb_AllocationCount_Get() -> usize;
    fn upb_AllocationCount_Reset();
    fn upb_AllocationCount_FailOn(n: usize);
}

/// Runs `f` with this thread's `n`th upb allocation, counting from zero, failing. Returns whether
/// `f` panicked.
fn panics_when_alloc_fails(n: usize, f: impl FnOnce()) -> bool {
    // SAFETY: these functions only access thread-local counters.
    unsafe {
        upb_AllocationCount_Reset();
        upb_AllocationCount_FailOn(n);
    }
    let result = catch_unwind(AssertUnwindSafe(f));
    // SAFETY: as above.
    unsafe { upb_AllocationCount_Reset() };
    result.is_err()
}

/// upb compiles allocation failure injection out when `NDEBUG` is defined.
fn can_fail_allocs() -> bool {
    // SAFETY: always sound to call.
    unsafe { upb_AllocationCount_IsAvailable() }
}

#[gtest]
fn push_panics_when_array_cannot_grow() {
    if !can_fail_allocs() {
        return;
    }
    let mut repeated = Repeated::<i64>::new();
    for i in 0..10_000 {
        let panicked = panics_when_alloc_fails(0, || repeated.as_mut().push(i));
        assert_that!(repeated.as_view().len(), eq(i as usize + !panicked as usize));
        if panicked {
            return;
        }
    }
    fail!("the array never needed an allocation to grow").unwrap();
}

#[gtest]
fn push_default_panics_when_array_cannot_grow() {
    if !can_fail_allocs() {
        return;
    }
    let mut repeated = Repeated::<NestedMessage>::new();
    // The first message also allocates its minitable.
    repeated.as_mut().push_default().set_bb(0);

    // Every push allocates the new message. Growing the array is the allocation after that.
    // SAFETY: this function only accesses thread-local counters.
    unsafe { upb_AllocationCount_Reset() };
    repeated.as_mut().push_default().set_bb(1);
    // SAFETY: as above.
    let growth_alloc = unsafe { upb_AllocationCount_Get() };

    for i in 2..10_000 {
        let panicked =
            panics_when_alloc_fails(growth_alloc, || repeated.as_mut().push_default().set_bb(i));
        assert_that!(repeated.as_view().len(), eq(i as usize + !panicked as usize));
        if panicked {
            return;
        }
    }
    fail!("the array never needed an allocation to grow").unwrap();
}
