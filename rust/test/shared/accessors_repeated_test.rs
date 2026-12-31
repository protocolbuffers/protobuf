// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#[cfg(not(bzl))]
mod protos;
#[cfg(not(bzl))]
use protos::*;

use googletest::prelude::*;
use paste::paste;
use protobuf::{proto, AsMut, AsView, Repeated};
use unittest_rust_proto::test_all_types::{self, NestedMessage};
use unittest_rust_proto::{NestedTestAllTypes, TestAllTypes};

macro_rules! generate_repeated_numeric_test {
  ($(($t: ty, $field: ident)),*) => {
      paste! { $(
          #[gtest]
          fn [< test_repeated_ $field _accessors >]() {
              let mut msg = TestAllTypes::new();
              assert_that!(msg.[< repeated_ $field >](), is_empty());
              assert_that!(msg.[< repeated_ $field >]().len(), eq(0));
              assert_that!(msg.[<repeated_ $field >]().get(0), none());

              let mut mutator = msg.[<repeated_ $field _mut >]();
              mutator.push(1 as $t);
              assert_that!(mutator.len(), eq(1));
              assert_that!(mutator.iter().len(), eq(1));
              assert_that!(mutator.get(0), some(eq(1 as $t)));
              mutator.set(0, 2 as $t);
              assert_that!(mutator.get(0), some(eq(2 as $t)));
              mutator.push(1 as $t);

              mutator.push(3 as $t);
              mutator.set(2, 4 as $t);
              assert_that!(mutator.get(2), some(eq(4 as $t)));
              mutator.set(2, 0 as $t);

              assert_that!(
                mutator,
                elements_are![eq(2 as $t), eq(1 as $t), eq(0 as $t)]
              );
              assert_that!(
                mutator.as_view(),
                elements_are![eq(2 as $t), eq(1 as $t), eq(0 as $t)]
              );

              for i in 0..mutator.len() {
                  mutator.set(i, 0 as $t);
              }
              assert_that!(
                msg.[<repeated_ $field _mut >](),
                each(eq(0 as $t))
              );
          }

          #[gtest]
          fn [< test_repeated_ $field _set >]() {
              let mut msg = TestAllTypes::new();
              let mut msg2 = TestAllTypes::new();
              let mut mutator2 = msg2.[<repeated_ $field _mut>]();
              for i in 0..5 {
                  mutator2.push(i as $t);
              }

              msg.[<set_repeated_ $field >](mutator2.as_view());

              let view = msg.[<repeated_ $field>]();
              assert_that!(
                view.iter().collect::<Vec<_>>(),
                eq(&mutator2.iter().collect::<Vec<_>>())
              );
          }

          #[gtest]
          fn [< test_repeated_ $field _exact_size_iterator >]() {
            let mut msg = TestAllTypes::new();
            let mut mutator = msg.[<repeated_ $field _mut>]();
            for i in 0..5 {
                mutator.push(i as $t);
            }
            let mut iter = mutator.iter();
            // size_hint/len must indicate the _remaining_ items in the iterator.
            for i in 0..5 {
                assert_that!(iter.len(), eq(5 - i));
                assert_that!(iter.size_hint(), eq((5 - i, Some(5 - i))));
                assert_that!(iter.next(), eq(Some(i as $t)));
            }
            assert_that!(iter.size_hint(), eq((0, Some(0))));
            assert_that!(iter.len(), eq(0));
            assert_that!(iter.next(), eq(None));

            // Also check FusedIterator - calling `next` multiple times should return `None`.
            assert_that!(iter.next(), eq(None));
          }
      )* }
  };
}

generate_repeated_numeric_test!(
    (i32, int32),
    (u32, uint32),
    (i64, int64),
    (u64, uint64),
    (f32, float),
    (f64, double)
);

#[gtest]
fn test_repeated_bool_accessors() {
    let mut msg = TestAllTypes::new();
    assert_that!(msg.repeated_bool(), is_empty());
    assert_that!(msg.repeated_bool().len(), eq(0));
    assert_that!(msg.repeated_bool().get(0), none());

    let mut mutator = msg.repeated_bool_mut();
    mutator.push(true);
    assert_that!(mutator.len(), eq(1));
    assert_that!(mutator.get(0), some(eq(true)));
    mutator.set(0, false);
    assert_that!(mutator.get(0), some(eq(false)));
    mutator.push(true);

    mutator.push(false);
    mutator.set(2, true);
    assert_that!(mutator.get(2), some(eq(true)));
    mutator.set(2, false);
    assert_that!(mutator.get(2), some(eq(false)));

    assert_that!(mutator, elements_are![eq(false), eq(true), eq(false)]);
    assert_that!(mutator.as_view(), elements_are![eq(false), eq(true), eq(false)]);

    for i in 0..mutator.len() {
        mutator.set(i, false);
    }
    assert_that!(msg.repeated_bool(), each(eq(false)));
}

#[gtest]
fn test_repeated_enum_accessors() {
    use test_all_types::NestedEnum;

    let mut msg = TestAllTypes::new();
    assert_that!(msg.repeated_nested_enum(), is_empty());
    assert_that!(msg.repeated_nested_enum().len(), eq(0));
    assert_that!(msg.repeated_nested_enum().get(0), none());

    let mut mutator = msg.repeated_nested_enum_mut();
    mutator.push(NestedEnum::Foo);
    assert_that!(mutator.len(), eq(1));
    assert_that!(mutator.get(0), some(eq(NestedEnum::Foo)));
    mutator.set(0, NestedEnum::Bar);
    assert_that!(mutator.get(0), some(eq(NestedEnum::Bar)));
    mutator.push(NestedEnum::Baz);

    mutator.push(NestedEnum::Foo);
    mutator.set(2, NestedEnum::Neg);
    assert_that!(mutator.get(2), some(eq(NestedEnum::Neg)));
    mutator.set(2, NestedEnum::Foo);
    assert_that!(mutator.get(2), some(eq(NestedEnum::Foo)));

    assert_that!(
        mutator,
        elements_are![eq(NestedEnum::Bar), eq(NestedEnum::Baz), eq(NestedEnum::Foo)]
    );
    assert_that!(
        mutator.as_view(),
        elements_are![eq(NestedEnum::Bar), eq(NestedEnum::Baz), eq(NestedEnum::Foo)]
    );

    for i in 0..mutator.len() {
        mutator.set(i, NestedEnum::Foo);
    }
    assert_that!(msg.repeated_nested_enum(), each(eq(NestedEnum::Foo)));
}

#[gtest]
fn test_repeated_enum_set() {
    use test_all_types::NestedEnum;

    let mut msg = TestAllTypes::new();
    msg.set_repeated_nested_enum([NestedEnum::Foo, NestedEnum::Bar, NestedEnum::Baz].into_iter());
    assert_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar), eq(NestedEnum::Baz)]
    );
}

#[gtest]
fn test_repeated_bool_set() {
    let mut msg = TestAllTypes::new();
    let mut msg2 = TestAllTypes::new();
    let mut mutator2 = msg2.repeated_bool_mut();
    for _ in 0..5 {
        mutator2.push(true);
    }

    msg.set_repeated_bool(mutator2.as_view());

    let view = msg.repeated_bool();
    assert_that!(&view.iter().collect::<Vec<_>>(), eq(&mutator2.iter().collect::<Vec<_>>()));
}

#[gtest]
fn test_repeated_message() {
    let mut msg = TestAllTypes::new();
    assert_that!(msg.repeated_nested_message().len(), eq(0));
    let mut nested = NestedMessage::new();
    nested.set_bb(1);
    msg.repeated_nested_message_mut().push(nested);
    assert_that!(msg.repeated_nested_message().get(0).unwrap().bb(), eq(1));

    let mut msg2 = TestAllTypes::new();
    for _i in 0..2 {
        msg2.repeated_nested_message_mut().push(NestedMessage::new());
    }
    assert_that!(msg2.repeated_nested_message().len(), eq(2));

    msg2.repeated_nested_message_mut().copy_from(msg.repeated_nested_message());
    assert_that!(msg2.repeated_nested_message().len(), eq(1));
    assert_that!(msg2.repeated_nested_message().get(0).unwrap().bb(), eq(1));

    let mut nested2 = NestedMessage::new();
    nested2.set_bb(2);

    msg.repeated_nested_message_mut().set(0, nested2);
    assert_that!(msg.repeated_nested_message().get(0).unwrap().bb(), eq(2));

    assert_that!(
        msg.repeated_nested_message(),
        elements_are![predicate(|m: protobuf::View<NestedMessage>| m.bb() == 2)],
    );

    msg.repeated_nested_message_mut().get_mut(0).unwrap().set_bb(3);
    assert_that!(
        msg.repeated_nested_message(),
        elements_are![predicate(|m: protobuf::View<NestedMessage>| m.bb() == 3)],
    );

    drop(msg);

    assert_that!(msg2.repeated_nested_message().get(0).unwrap().bb(), eq(1));
    msg2.repeated_nested_message_mut().clear();
    assert_that!(msg2.repeated_nested_message().len(), eq(0));
}

#[gtest]
fn test_repeated_message_copy_from_empty() {
    let empty_src = TestAllTypes::new();
    let mut dst = TestAllTypes::new();
    dst.repeated_nested_message_mut().push_default().set_bb(42);
    dst.repeated_nested_message_mut().copy_from(empty_src.repeated_nested_message());
    expect_that!(dst.repeated_nested_message().len(), eq(0));

    dst.repeated_nested_message_mut().push_default().set_bb(42);
    dst.set_repeated_nested_message(empty_src.repeated_nested_message());
    expect_that!(dst.repeated_nested_message().len(), eq(0));

    struct EmptyWithSizeHint(usize);
    impl Iterator for EmptyWithSizeHint {
        type Item = NestedMessage;
        fn next(&mut self) -> Option<Self::Item> {
            None
        }
        fn size_hint(&self) -> (usize, Option<usize>) {
            (self.0, None)
        }
    }
    let mut reserved_src = TestAllTypes::new();
    reserved_src.repeated_nested_message_mut().extend(EmptyWithSizeHint(2));
    reserved_src.repeated_nested_message_mut().extend(EmptyWithSizeHint(16));
    dst.repeated_nested_message_mut().push_default().set_bb(123);
    dst.repeated_nested_message_mut().copy_from(reserved_src.repeated_nested_message());
    expect_that!(dst.repeated_nested_message().len(), eq(0));
}

#[gtest]
fn test_repeated_message_get_mut() {
    let mut msg = TestAllTypes::new();
    let mut nested0 = NestedMessage::new();
    nested0.set_bb(10);
    msg.repeated_nested_message_mut().push(nested0);
    let mut nested1 = NestedMessage::new();
    nested1.set_bb(20);
    msg.repeated_nested_message_mut().push(nested1);

    let mut rep = msg.repeated_nested_message_mut();
    rep.get_mut(0).unwrap().set_bb(11);
    rep.get_mut(1).unwrap().set_bb(21);
    assert_that!(rep.get_mut(2), none());

    assert_that!(rep.get(0).unwrap().bb(), eq(11));
    assert_that!(rep.get(1).unwrap().bb(), eq(21));
}

#[gtest]
fn test_repeated_message_iter_mut_empty() {
    let mut msg = TestAllTypes::new();
    let mut iter = msg.repeated_nested_message_mut().iter_mut();
    assert_that!(iter.next(), none());
}

#[gtest]
fn test_repeated_message_iter_mut_custom_next() {
    let mut msg = TestAllTypes::new();
    for i in 0..3 {
        let mut nested = NestedMessage::new();
        nested.set_bb(i);
        msg.repeated_nested_message_mut().push(nested);
    }

    let mut iter = msg.repeated_nested_message_mut().iter_mut();

    assert_that!(iter.len(), eq(3));

    while let Some(mut nested) = iter.next() {
        let bb = nested.bb();
        nested.set_bb(bb + 10);
    }

    assert_that!(iter.len(), eq(0));

    assert_that!(msg.repeated_nested_message().get(0).unwrap().bb(), eq(10));
    assert_that!(msg.repeated_nested_message().get(1).unwrap().bb(), eq(11));
    assert_that!(msg.repeated_nested_message().get(2).unwrap().bb(), eq(12));
}

#[gtest]
fn test_repeated_message_iter_mut_custom_next_back() {
    let mut msg = TestAllTypes::new();
    for i in 0..3 {
        let mut nested = NestedMessage::new();
        nested.set_bb(i);
        msg.repeated_nested_message_mut().push(nested);
    }

    let mut iter = msg.repeated_nested_message_mut().iter_mut();

    if let Some(mut nested) = iter.next_back() {
        nested.set_bb(200);
    }
    if let Some(mut nested) = iter.next_back() {
        nested.set_bb(100);
    }
    if let Some(mut nested) = iter.next_back() {
        nested.set_bb(0);
    }

    assert_that!(iter.next_back(), none());

    assert_that!(msg.repeated_nested_message().get(0).unwrap().bb(), eq(0));
    assert_that!(msg.repeated_nested_message().get(1).unwrap().bb(), eq(100));
    assert_that!(msg.repeated_nested_message().get(2).unwrap().bb(), eq(200));
}

#[gtest]
fn test_repeated_message_setter() {
    let mut msg = TestAllTypes::new();
    let mut nested = NestedMessage::new();
    nested.set_bb(1);
    msg.set_repeated_nested_message([nested].into_iter());
    assert_that!(msg.repeated_nested_message().get(0).unwrap().bb(), eq(1));
}

#[gtest]
fn test_repeated_message_push_default() {
    let mut msg = TestAllTypes::new();
    let mut repeated = msg.repeated_nested_message_mut();
    let mut nested = repeated.push_default();
    nested.set_bb(1);
    assert_that!(msg.repeated_nested_message().get(0).unwrap().bb(), eq(1));
}

#[gtest]
fn test_repeated_message_push_default_appends_default_elements() {
    let mut msg = TestAllTypes::new();
    msg.repeated_nested_message_mut().push(proto!(NestedMessage { bb: 1 }));

    let mut repeated = msg.repeated_nested_message_mut();
    let nested = repeated.push_default();
    expect_that!(nested.bb(), eq(0));
    expect_that!(nested.has_bb(), eq(false));
    repeated.push_default().set_bb(3);
    expect_that!(repeated.len(), eq(3));

    expect_that!(
        msg.repeated_nested_message(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 1),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 0 && !m.has_bb()),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 3),
        ]
    );
}

#[gtest]
fn test_repeated_message_push_default_nested_fields() {
    let mut msg = NestedTestAllTypes::new();
    let mut repeated = msg.repeated_child_mut();
    let mut child = repeated.push_default();
    expect_that!(child.has_payload(), eq(false));
    expect_that!(child.payload().optional_int32(), eq(0));
    expect_that!(child.payload().repeated_int32(), is_empty());
    expect_that!(child.has_child(), eq(false));
    expect_that!(child.repeated_child(), is_empty());

    child.payload_mut().set_optional_int32(7);
    child.payload_mut().repeated_int32_mut().push(8);
    child.payload_mut().repeated_nested_message_mut().push_default().set_bb(9);
    child.child_mut().repeated_child_mut().push_default().payload_mut().set_optional_int32(10);

    let child = msg.repeated_child().get(0).unwrap();
    expect_that!(child.has_payload(), eq(true));
    expect_that!(child.payload().optional_int32(), eq(7));
    expect_that!(child.payload().repeated_int32(), elements_are![eq(8)]);
    expect_that!(child.payload().repeated_nested_message().get(0).unwrap().bb(), eq(9));
    expect_that!(child.child().repeated_child().get(0).unwrap().payload().optional_int32(), eq(10));
}

#[gtest]
fn test_repeated_message_push_default_after_clear_and_truncate() {
    let mut msg = TestAllTypes::new();
    let mut repeated = msg.repeated_nested_message_mut();
    for i in 1..=3 {
        repeated.push_default().set_bb(i);
    }

    // The underlying container may reuse the storage of removed elements; each
    // reused element must still start out as a default message.
    repeated.truncate(1);
    let nested = repeated.push_default();
    expect_that!(nested.bb(), eq(0));
    expect_that!(nested.has_bb(), eq(false));
    repeated.push(proto!(NestedMessage { bb: 4 }));
    expect_that!(
        repeated,
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 1),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 0 && !m.has_bb()),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 4),
        ]
    );

    repeated.clear();
    let nested = repeated.push_default();
    expect_that!(nested.bb(), eq(0));
    expect_that!(nested.has_bb(), eq(false));
    expect_that!(repeated.len(), eq(1));
}

#[gtest]
fn test_repeated_message_push_default_after_clear_and_truncate_nested_fields() {
    fn fill(mut child: protobuf::Mut<NestedTestAllTypes>) {
        child.payload_mut().set_optional_int32(1);
        child.payload_mut().repeated_int32_mut().push(2);
        child.repeated_child_mut().push_default().payload_mut().set_optional_int32(3);
    }
    fn expect_default(child: protobuf::View<NestedTestAllTypes>) {
        expect_that!(child.has_payload(), eq(false));
        expect_that!(child.payload().optional_int32(), eq(0));
        expect_that!(child.payload().repeated_int32(), is_empty());
        expect_that!(child.repeated_child(), is_empty());
    }

    let mut msg = NestedTestAllTypes::new();
    let mut repeated = msg.repeated_child_mut();

    // Single-element reuse before the field has held more than one element
    // (covers the C++ kernel's single-element `RepeatedPtrFieldBase` reuse).
    fill(repeated.push_default());
    repeated.truncate(0);
    let reused = repeated.push_default();
    expect_default(reused.as_view());
    fill(reused);
    repeated.clear();
    expect_default(repeated.push_default().as_view());
    expect_that!(repeated.len(), eq(1));

    // Multi-element reuse (covers reuse of cleared elements in the array).
    fill(repeated.get_mut(0).unwrap());
    fill(repeated.push_default());

    // Elements that `truncate` and `clear` remove may be reused by later
    // pushes; their submessages and repeated fields must not leak through.
    repeated.truncate(1);
    expect_default(repeated.push_default().as_view());
    repeated.clear();
    expect_default(repeated.push_default().as_view());
    expect_that!(repeated.len(), eq(1));
}

#[gtest]
fn test_repeated_message_push_default_on_owned_repeated() {
    let mut repeated = Repeated::<NestedMessage>::new();
    repeated.as_mut().push_default().set_bb(5);
    repeated.as_mut().push_default();
    expect_that!(
        repeated.as_view(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 5),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 0 && !m.has_bb()),
        ]
    );
}

#[gtest]
fn test_repeated_message_reserve() {
    let mut msg = TestAllTypes::new();
    let mut repeated = msg.repeated_nested_message_mut();
    repeated.reserve(0);
    expect_that!(repeated.len(), eq(0));

    repeated.reserve(3);
    expect_that!(repeated.len(), eq(0));
    repeated.push_default().set_bb(1);
    repeated.push(proto!(NestedMessage { bb: 2 }));
    repeated.push_default();

    // Reserving on a non-empty field, including for fewer elements than it
    // already holds, keeps its elements.
    repeated.reserve(1);
    repeated.reserve(100);
    repeated.reserve(0);
    expect_that!(
        repeated,
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 1),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 2),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 0 && !m.has_bb()),
        ]
    );
    repeated.push_default().set_bb(4);
    expect_that!(repeated.len(), eq(4));
    expect_that!(msg.repeated_nested_message().get(3).unwrap().bb(), eq(4));
}

#[gtest]
fn test_repeated_scalar_and_string_reserve() {
    let mut msg = TestAllTypes::new();
    let mut ints = msg.repeated_int32_mut();
    ints.reserve(0);
    ints.reserve(2);
    ints.push(1);
    ints.reserve(10);
    ints.push(2);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2)]);

    let mut strings = msg.repeated_string_mut();
    strings.push("a");
    strings.reserve(0);
    strings.reserve(5);
    strings.push("b");
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b")]);

    msg.repeated_nested_enum_mut().reserve(2);
    msg.repeated_nested_enum_mut().push(test_all_types::NestedEnum::Bar);
    expect_that!(msg.repeated_nested_enum(), elements_are![eq(test_all_types::NestedEnum::Bar)]);
}

#[gtest]
#[should_panic(expected = "cannot reserve")]
fn test_repeated_message_reserve_past_max_len_panics() {
    let mut msg = TestAllTypes::new();
    let mut repeated = msg.repeated_nested_message_mut();
    repeated.push_default();
    repeated.reserve(i32::MAX as usize);
}

#[gtest]
#[should_panic(expected = "cannot reserve")]
fn test_repeated_string_reserve_past_max_len_panics() {
    let mut msg = TestAllTypes::new();
    let mut repeated = msg.repeated_string_mut();
    repeated.push("a");
    repeated.reserve(i32::MAX as usize);
}

#[gtest]
fn test_empty_repeated_message_drop() {
    let _ = Repeated::<TestAllTypes>::new();
}

#[gtest]
fn test_repeated_message_drop() {
    let mut repeated = Repeated::<TestAllTypes>::new();
    repeated.as_mut().push(TestAllTypes::new());

    {
        let v: Vec<TestAllTypes> = vec![proto!(TestAllTypes { optional_int32: 1 })];
        repeated.as_mut().extend(v.iter().cloned());
    }
}

#[gtest]
fn test_repeated_strings() {
    let mut older_msg = TestAllTypes::new();
    {
        let mut msg = TestAllTypes::new();
        assert_that!(msg.repeated_string(), is_empty());
        {
            let s = String::from("set from Mut");
            msg.repeated_string_mut().push(s);
        }
        msg.repeated_string_mut().push("second str");
        {
            let s2 = String::from("set second str");
            msg.repeated_string_mut().set(1, s2);
        }
        assert_that!(msg.repeated_string().len(), eq(2));
        assert_that!(msg.repeated_string().get(0).unwrap(), eq("set from Mut"));
        assert_that!(msg.repeated_string().get(1).unwrap(), eq("set second str"));
        assert_that!(
            msg.repeated_string(),
            elements_are![eq("set from Mut"), eq("set second str")]
        );
        older_msg.repeated_string_mut().copy_from(msg.repeated_string());
    }

    assert_that!(older_msg.repeated_string().len(), eq(2));
    assert_that!(
        older_msg.repeated_string(),
        elements_are![eq("set from Mut"), eq("set second str")]
    );

    older_msg.repeated_string_mut().clear();
    assert_that!(older_msg.repeated_string(), is_empty());
}

#[gtest]
fn test_repeated_bytes() {
    let mut older_msg = TestAllTypes::new();
    {
        let mut msg = TestAllTypes::new();
        assert_that!(msg.repeated_bytes(), is_empty());
        {
            let s = Vec::from(b"set from Mut");
            msg.repeated_bytes_mut().push(s);
        }
        msg.repeated_bytes_mut().push(b"second bytes");
        {
            let s2 = Vec::from(b"set second bytes");
            msg.repeated_bytes_mut().set(1, s2);
        }
        assert_that!(msg.repeated_bytes().len(), eq(2));
        assert_that!(msg.repeated_bytes().get(0).unwrap(), eq(b"set from Mut"));
        assert_that!(msg.repeated_bytes().get(1).unwrap(), eq(b"set second bytes"));
        assert_that!(
            msg.repeated_bytes().iter().collect::<Vec<_>>(),
            elements_are![eq(b"set from Mut"), eq(b"set second bytes")]
        );
        older_msg.repeated_bytes_mut().copy_from(msg.repeated_bytes());
    }

    assert_that!(older_msg.repeated_bytes().len(), eq(2));
    assert_that!(older_msg.repeated_bytes().get(0).unwrap(), eq(b"set from Mut"));
    assert_that!(older_msg.repeated_bytes().get(1).unwrap(), eq(b"set second bytes"));
    assert_that!(
        older_msg.repeated_bytes().iter().collect::<Vec<_>>(),
        elements_are![eq(b"set from Mut"), eq(b"set second bytes")]
    );

    older_msg.repeated_bytes_mut().clear();
    assert_that!(older_msg.repeated_bytes(), is_empty());
}

#[gtest]
fn test_repeated_numeric_first_last() {
    let mut msg = TestAllTypes::new();
    let mut mutator = msg.repeated_int32_mut();
    assert_that!(mutator.first(), none());
    assert_that!(mutator.last(), none());

    mutator.push(42);
    assert_that!(mutator.first(), some(eq(42)));
    assert_that!(mutator.last(), some(eq(42)));

    mutator.push(100);
    assert_that!(mutator.first(), some(eq(42)));
    assert_that!(mutator.last(), some(eq(100)));
}

#[gtest]
fn test_repeated_message_first_last_mut() {
    let mut msg = TestAllTypes::new();
    assert!(msg.repeated_nested_message_mut().first_mut().is_none());
    assert!(msg.repeated_nested_message_mut().last_mut().is_none());

    msg.repeated_nested_message_mut().push_default().set_bb(10);
    assert_that!(msg.repeated_nested_message_mut().first_mut().unwrap().bb(), eq(10));
    assert_that!(msg.repeated_nested_message_mut().last_mut().unwrap().bb(), eq(10));

    msg.repeated_nested_message_mut().push_default().set_bb(20);
    assert_that!(msg.repeated_nested_message_mut().first_mut().unwrap().bb(), eq(10));
    assert_that!(msg.repeated_nested_message_mut().last_mut().unwrap().bb(), eq(20));

    msg.repeated_nested_message_mut().last_mut().unwrap().set_bb(30);
    assert_that!(msg.repeated_nested_message().last().unwrap().bb(), eq(30));
}

#[gtest]
fn test_repeated_double_ended_iter() {
    let mut msg = TestAllTypes::new();
    let mut mutator = msg.repeated_int32_mut();
    mutator.push(1);
    mutator.push(2);
    mutator.push(3);

    let mut iter = mutator.as_view().into_iter();
    assert_that!(iter.next(), some(eq(1)));
    assert_that!(iter.next_back(), some(eq(3)));
    assert_that!(iter.next(), some(eq(2)));
    assert_that!(iter.next(), none());
    assert_that!(iter.next_back(), none());
}

#[gtest]
fn test_repeated_from_iter() {
    let r: Repeated<i32> = [10, 20, 30].into_iter().collect();
    assert_that!(r.as_view(), elements_are![eq(10), eq(20), eq(30)]);
}

#[gtest]
fn test_repeated_truncate() {
    use test_all_types::NestedEnum;

    let mut msg = TestAllTypes::new();

    msg.repeated_int32_mut().extend([1, 2, 3, 4]);
    msg.repeated_int32_mut().truncate(10);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2), eq(3), eq(4)]);
    msg.repeated_int32_mut().truncate(2);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2)]);
    msg.repeated_int32_mut().push(5);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2), eq(5)]);
    msg.repeated_int32_mut().truncate(0);
    expect_true!(msg.repeated_int32().is_empty());
    msg.repeated_int32_mut().push(6);
    expect_that!(msg.repeated_int32(), elements_are![eq(6)]);

    msg.repeated_bool_mut().extend([true, false, true]);
    msg.repeated_bool_mut().truncate(3);
    expect_that!(msg.repeated_bool(), elements_are![eq(true), eq(false), eq(true)]);
    msg.repeated_bool_mut().truncate(1);
    expect_that!(msg.repeated_bool(), elements_are![eq(true)]);
    msg.repeated_bool_mut().push(false);
    expect_that!(msg.repeated_bool(), elements_are![eq(true), eq(false)]);

    msg.repeated_nested_enum_mut().extend([NestedEnum::Foo, NestedEnum::Bar, NestedEnum::Baz]);
    msg.repeated_nested_enum_mut().truncate(5);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar), eq(NestedEnum::Baz)]
    );
    msg.repeated_nested_enum_mut().truncate(2);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar)]
    );
    msg.repeated_nested_enum_mut().push(NestedEnum::Neg);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar), eq(NestedEnum::Neg)]
    );
    msg.repeated_nested_enum_mut().truncate(0);
    expect_true!(msg.repeated_nested_enum().is_empty());
    msg.repeated_nested_enum_mut().push(NestedEnum::Baz);
    expect_that!(msg.repeated_nested_enum(), elements_are![eq(NestedEnum::Baz)]);

    msg.repeated_string_mut().push("a");
    msg.repeated_string_mut().push("b");
    msg.repeated_string_mut().push("c");
    msg.repeated_string_mut().truncate(4);
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b"), eq("c")]);
    msg.repeated_string_mut().truncate(2);
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b")]);
    msg.repeated_string_mut().push("d");
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b"), eq("d")]);
    msg.repeated_string_mut().truncate(0);
    expect_true!(msg.repeated_string().is_empty());
    msg.repeated_string_mut().push("e");
    expect_that!(msg.repeated_string(), elements_are![eq("e")]);

    msg.repeated_bytes_mut().push(b"x");
    msg.repeated_bytes_mut().push(b"y");
    msg.repeated_bytes_mut().push(b"z");
    msg.repeated_bytes_mut().truncate(2);
    expect_that!(
        msg.repeated_bytes().iter().collect::<Vec<_>>(),
        elements_are![eq(b"x"), eq(b"y")]
    );
    msg.repeated_bytes_mut().push(b"w");
    expect_that!(
        msg.repeated_bytes().iter().collect::<Vec<_>>(),
        elements_are![eq(b"x"), eq(b"y"), eq(b"w")]
    );
    msg.repeated_bytes_mut().truncate(0);
    expect_true!(msg.repeated_bytes().is_empty());
    msg.repeated_bytes_mut().push(b"v");
    expect_that!(msg.repeated_bytes().iter().collect::<Vec<_>>(), elements_are![eq(b"v")]);

    msg.repeated_nested_message_mut().push_default().set_bb(10);
    msg.repeated_nested_message_mut().push_default().set_bb(20);
    msg.repeated_nested_message_mut().push_default().set_bb(30);
    msg.repeated_nested_message_mut().truncate(5);
    expect_eq!(msg.repeated_nested_message().len(), 3);
    msg.repeated_nested_message_mut().truncate(2);
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 10),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 20),
        ]
    );
    msg.repeated_nested_message_mut().push_default().set_bb(40);
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 10),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 20),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 40),
        ]
    );
    msg.repeated_nested_message_mut().truncate(0);
    expect_true!(msg.repeated_nested_message().is_empty());
    msg.repeated_nested_message_mut().push_default().set_bb(50);
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![predicate(|m: protobuf::View<NestedMessage>| m.bb() == 50)]
    );
}

#[gtest]
fn test_repeated_resize() {
    use test_all_types::NestedEnum;

    let mut msg = TestAllTypes::new();

    msg.repeated_int32_mut().extend([1, 2, 3, 4]);
    msg.repeated_int32_mut().resize(4, 99);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2), eq(3), eq(4)]);
    msg.repeated_int32_mut().resize(6, 99);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2), eq(3), eq(4), eq(99), eq(99)]);
    msg.repeated_int32_mut().resize(2, 0);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2)]);
    msg.repeated_int32_mut().push(5);
    expect_that!(msg.repeated_int32(), elements_are![eq(1), eq(2), eq(5)]);
    msg.repeated_int32_mut().resize(0, 0);
    expect_true!(msg.repeated_int32().is_empty());
    msg.repeated_int32_mut().resize(2, 6);
    expect_that!(msg.repeated_int32(), elements_are![eq(6), eq(6)]);

    msg.repeated_bool_mut().extend([true, false, true]);
    msg.repeated_bool_mut().resize(3, false);
    expect_that!(msg.repeated_bool(), elements_are![eq(true), eq(false), eq(true)]);
    msg.repeated_bool_mut().resize(5, false);
    expect_that!(
        msg.repeated_bool(),
        elements_are![eq(true), eq(false), eq(true), eq(false), eq(false)]
    );
    msg.repeated_bool_mut().resize(1, false);
    expect_that!(msg.repeated_bool(), elements_are![eq(true)]);
    msg.repeated_bool_mut().push(false);
    expect_that!(msg.repeated_bool(), elements_are![eq(true), eq(false)]);

    msg.repeated_nested_enum_mut().extend([NestedEnum::Foo, NestedEnum::Bar, NestedEnum::Baz]);
    msg.repeated_nested_enum_mut().resize(3, NestedEnum::Neg);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar), eq(NestedEnum::Baz)]
    );
    msg.repeated_nested_enum_mut().resize(5, NestedEnum::Neg);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![
            eq(NestedEnum::Foo),
            eq(NestedEnum::Bar),
            eq(NestedEnum::Baz),
            eq(NestedEnum::Neg),
            eq(NestedEnum::Neg),
        ]
    );
    msg.repeated_nested_enum_mut().resize(2, NestedEnum::Foo);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar)]
    );
    msg.repeated_nested_enum_mut().push(NestedEnum::Neg);
    expect_that!(
        msg.repeated_nested_enum(),
        elements_are![eq(NestedEnum::Foo), eq(NestedEnum::Bar), eq(NestedEnum::Neg)]
    );
    msg.repeated_nested_enum_mut().resize(0, NestedEnum::Foo);
    expect_true!(msg.repeated_nested_enum().is_empty());
    msg.repeated_nested_enum_mut().resize(1, NestedEnum::Baz);
    expect_that!(msg.repeated_nested_enum(), elements_are![eq(NestedEnum::Baz)]);

    msg.repeated_string_mut().push("a");
    msg.repeated_string_mut().push("b");
    msg.repeated_string_mut().push("c");
    msg.repeated_string_mut().resize(3, "z");
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b"), eq("c")]);
    msg.repeated_string_mut().resize(5, "z");
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b"), eq("c"), eq("z"), eq("z")]);
    msg.repeated_string_mut().resize(2, "");
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b")]);
    msg.repeated_string_mut().push("d");
    expect_that!(msg.repeated_string(), elements_are![eq("a"), eq("b"), eq("d")]);
    msg.repeated_string_mut().resize(0, "");
    expect_true!(msg.repeated_string().is_empty());
    msg.repeated_string_mut().resize(1, "e");
    expect_that!(msg.repeated_string(), elements_are![eq("e")]);

    msg.repeated_bytes_mut().push(b"x");
    msg.repeated_bytes_mut().push(b"y");
    msg.repeated_bytes_mut().push(b"z");
    msg.repeated_bytes_mut().resize(4, b"q");
    expect_that!(
        msg.repeated_bytes().iter().collect::<Vec<_>>(),
        elements_are![eq(b"x"), eq(b"y"), eq(b"z"), eq(b"q")]
    );
    msg.repeated_bytes_mut().resize(2, b"");
    expect_that!(
        msg.repeated_bytes().iter().collect::<Vec<_>>(),
        elements_are![eq(b"x"), eq(b"y")]
    );
    msg.repeated_bytes_mut().push(b"w");
    expect_that!(
        msg.repeated_bytes().iter().collect::<Vec<_>>(),
        elements_are![eq(b"x"), eq(b"y"), eq(b"w")]
    );
    msg.repeated_bytes_mut().resize(0, b"");
    expect_true!(msg.repeated_bytes().is_empty());
    msg.repeated_bytes_mut().resize(1, b"v");
    expect_that!(msg.repeated_bytes().iter().collect::<Vec<_>>(), elements_are![eq(b"v")]);

    msg.repeated_nested_message_mut().push_default().set_bb(10);
    msg.repeated_nested_message_mut().push_default().set_bb(20);
    msg.repeated_nested_message_mut().push_default().set_bb(30);
    let mut fill_msg = NestedMessage::new();
    fill_msg.set_bb(99);
    msg.repeated_nested_message_mut().resize(3, fill_msg.as_view());
    expect_eq!(msg.repeated_nested_message().len(), 3);
    msg.repeated_nested_message_mut().resize(5, fill_msg.as_view());
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 10),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 20),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 30),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 99),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 99),
        ]
    );
    msg.repeated_nested_message_mut().resize(2, NestedMessage::default());
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 10),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 20),
        ]
    );
    msg.repeated_nested_message_mut().push_default().set_bb(40);
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 10),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 20),
            predicate(|m: protobuf::View<NestedMessage>| m.bb() == 40),
        ]
    );
    msg.repeated_nested_message_mut().resize(0, NestedMessage::default());
    expect_true!(msg.repeated_nested_message().is_empty());
    fill_msg.set_bb(50);
    msg.repeated_nested_message_mut().resize(1, fill_msg);
    expect_that!(
        msg.repeated_nested_message(),
        elements_are![predicate(|m: protobuf::View<NestedMessage>| m.bb() == 50)]
    );
}
