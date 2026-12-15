// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

use super::*;

// This struct represents a raw minitable pointer. We need it to be Send and Sync so that we can
// store it in a static OnceLock for lazy initialization of minitables. It should not be used for
// any other purpose.
pub struct MiniTableInitPtr(pub MiniTablePtr);
unsafe impl Send for MiniTableInitPtr {}
unsafe impl Sync for MiniTableInitPtr {}

// Same as above, but for enum minitables.
pub struct MiniTableEnumInitPtr(pub MiniTableEnumPtr);
unsafe impl Send for MiniTableEnumInitPtr {}
unsafe impl Sync for MiniTableEnumInitPtr {}

// Same as above, but for extension minitables.
#[derive(Clone, Copy)]
pub struct MiniTableExtensionInitPtr(pub MiniTableExtensionPtr);
unsafe impl Send for MiniTableExtensionInitPtr {}
unsafe impl Sync for MiniTableExtensionInitPtr {}

// Same as above, but for an extension registry.
#[derive(Clone, Copy)]
pub struct ExtensionRegistryInitPtr(pub ExtensionRegistryPtr);
unsafe impl Send for ExtensionRegistryInitPtr {}
unsafe impl Sync for ExtensionRegistryInitPtr {}

pub enum ExtensionSub {
    None,
    Message(MiniTablePtr),
    Enum(MiniTableEnumPtr),
}

/// # Safety
/// - `mini_descriptor` must be a valid MiniDescriptor.
pub unsafe fn build_mini_table(mini_descriptor: &'static str) -> MiniTablePtr {
    unsafe {
        MiniTablePtr::new(upb_MiniTable_Build(
            mini_descriptor.as_ptr(),
            mini_descriptor.len(),
            THREAD_LOCAL_ARENA.with(|a| a.raw()),
            std::ptr::null_mut(),
        ))
    }
}

/// # Safety
/// - `mini_descriptor` must be a valid enum MiniDescriptor.
pub unsafe fn build_enum_mini_table(mini_descriptor: &'static str) -> MiniTableEnumPtr {
    unsafe {
        MiniTableEnumPtr::new(upb_MiniTableEnum_Build(
            mini_descriptor.as_ptr(),
            mini_descriptor.len(),
            THREAD_LOCAL_ARENA.with(|a| a.raw()),
            std::ptr::null_mut(),
        ))
    }
}

/// # Safety
/// - `mini_descriptor` must be a valid extension MiniDescriptor.
pub unsafe fn build_extension_mini_table(
    mini_descriptor: &'static str,
    extendee: MiniTablePtr,
    sub: ExtensionSub,
) -> MiniTableExtensionPtr {
    unsafe {
        let ext = NonNull::new_unchecked(upb_MiniTableExtension_Build(
            mini_descriptor.as_ptr(),
            mini_descriptor.len(),
            extendee,
            THREAD_LOCAL_ARENA.with(|a| a.raw()),
            std::ptr::null_mut(),
        ));
        match sub {
            ExtensionSub::None => {}
            ExtensionSub::Message(m) => {
                assert!(upb_MiniTableExtension_SetSubMessage(ext, m));
            }
            ExtensionSub::Enum(m) => {
                assert!(upb_MiniTableExtension_SetSubEnum(ext, m));
            }
        }
        ext
    }
}

/// # Safety
/// - All arguments must point to valid MiniTables.
pub unsafe fn link_mini_table(
    mini_table: MiniTablePtr,
    submessages: &[MiniTablePtr],
    subenums: &[MiniTableEnumPtr],
) {
    unsafe {
        assert!(upb_MiniTable_Link(
            mini_table,
            submessages.as_ptr(),
            submessages.len(),
            subenums.as_ptr(),
            subenums.len()
        ));
    }
}

/// Returns the cached message [`MiniTablePtr`], initializing `cell` with `init`
/// on the first call.
///
/// The fast path checks `cell` inline to keep field accessors call-free, while
/// the cold initialization path takes a non-generic function pointer so
/// generated messages share one `OnceLock` initializer and vtable instead of
/// monomorphizing one per message type.
#[inline]
pub fn get_or_init_mini_table(
    cell: &OnceLock<MiniTableInitPtr>,
    init: fn() -> MiniTablePtr,
) -> MiniTablePtr {
    if let Some(ptr) = cell.get() {
        return ptr.0;
    }
    init_mini_table(cell, init)
}

#[cold]
#[inline(never)]
fn init_mini_table(cell: &OnceLock<MiniTableInitPtr>, init: fn() -> MiniTablePtr) -> MiniTablePtr {
    cell.get_or_init(|| MiniTableInitPtr(init())).0
}

/// Returns the cached enum [`MiniTableEnumPtr`], building it from
/// `mini_descriptor` on the first call.
///
/// Enum mini-tables are only fetched during one-time linking and registration,
/// so the entire helper stays out-of-line.
///
/// # Safety
/// - `mini_descriptor` must be a valid enum MiniDescriptor.
#[inline(never)]
pub unsafe fn get_or_init_enum_mini_table(
    cell: &OnceLock<MiniTableEnumInitPtr>,
    mini_descriptor: &'static str,
) -> MiniTableEnumPtr {
    cell.get_or_init(|| {
        // SAFETY: Caller guarantees `mini_descriptor` is a valid enum
        // MiniDescriptor.
        MiniTableEnumInitPtr(unsafe { build_enum_mini_table(mini_descriptor) })
    })
    .0
}

#[cfg(test)]
mod tests {
    use super::*;
    use googletest::prelude::*;
    use std::sync::atomic::{AtomicUsize, Ordering};

    #[gtest]
    fn get_or_init_mini_table_initializes_once() {
        // Use a static cell matching generated code so the `ManuallyDrop`
        // `THREAD_LOCAL_ARENA` block stays reachable under LeakSanitizer.
        static CELL: OnceLock<MiniTableInitPtr> = OnceLock::new();
        static CALL_COUNT: AtomicUsize = AtomicUsize::new(0);

        fn build_empty() -> MiniTablePtr {
            CALL_COUNT.fetch_add(1, Ordering::Relaxed);
            // SAFETY: The empty string is a valid MiniDescriptor for an empty
            // message.
            unsafe { build_mini_table("") }
        }

        fn must_not_run() -> MiniTablePtr {
            panic!("initializer must only run once");
        }

        let first = get_or_init_mini_table(&CELL, build_empty);
        let second = get_or_init_mini_table(&CELL, must_not_run);
        let contended = init_mini_table(&CELL, must_not_run);
        let cached = CELL.get().expect("cell should be initialized").0;
        // SAFETY: `MiniTablePtr` (`upb::RawMiniTable`) is `#[repr(transparent)]`
        // around `NonNull<upb_MiniTable>`, which has the same thin-pointer size
        // and alignment as `*const ()`. `upb::RawMiniTable` exposes neither
        // `PartialEq` nor a pointer accessor, so transmuting to `*const ()` is
        // the only way to compare cached addresses without modifying the `upb`
        // crate.
        let (first_ptr, second_ptr, contended_ptr, cached_ptr) = unsafe {
            (
                std::mem::transmute::<MiniTablePtr, *const ()>(first),
                std::mem::transmute::<MiniTablePtr, *const ()>(second),
                std::mem::transmute::<MiniTablePtr, *const ()>(contended),
                std::mem::transmute::<MiniTablePtr, *const ()>(cached),
            )
        };
        expect_that!(first_ptr, eq(cached_ptr));
        expect_that!(second_ptr, eq(first_ptr));
        expect_that!(contended_ptr, eq(first_ptr));
        expect_that!(CALL_COUNT.load(Ordering::Relaxed), eq(1));
    }

    #[gtest]
    fn get_or_init_enum_mini_table_initializes_once() {
        // Use a static cell matching generated code so the `ManuallyDrop`
        // `THREAD_LOCAL_ARENA` block stays reachable under LeakSanitizer.
        static CELL: OnceLock<MiniTableEnumInitPtr> = OnceLock::new();

        // SAFETY: The empty string is a valid MiniDescriptor for an empty enum.
        let first = unsafe { get_or_init_enum_mini_table(&CELL, "") };
        // SAFETY: Same valid MiniDescriptor; cell is already initialized.
        let second = unsafe { get_or_init_enum_mini_table(&CELL, "") };
        let cached = CELL.get().expect("cell should be initialized").0;
        // SAFETY: `MiniTableEnumPtr` (`upb::RawMiniTableEnum`) is
        // `#[repr(transparent)]` around `NonNull<upb_MiniTableEnum>`, which has
        // the same thin-pointer size and alignment as `*const ()`.
        // `upb::RawMiniTableEnum` exposes neither `PartialEq` nor a pointer
        // accessor, so transmuting to `*const ()` is the only way to compare
        // cached addresses without modifying the `upb` crate.
        let (first_ptr, second_ptr, cached_ptr) = unsafe {
            (
                std::mem::transmute::<MiniTableEnumPtr, *const ()>(first),
                std::mem::transmute::<MiniTableEnumPtr, *const ()>(second),
                std::mem::transmute::<MiniTableEnumPtr, *const ()>(cached),
            )
        };
        expect_that!(first_ptr, eq(cached_ptr));
        expect_that!(second_ptr, eq(first_ptr));
    }
}
